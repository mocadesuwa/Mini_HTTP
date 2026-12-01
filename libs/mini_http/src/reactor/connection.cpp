#include "mini_http/reactor/connection.h"
#include "mini_http/http/http_parser.h"
#include "mini_http/reactor/event_loop.h"
#include "mini_http/static_file/http_handler.h"
#include "mini_http/http/http_response.h"
#include "mini_http/runtime/logger.h"

#include <unistd.h>
#include <sys/socket.h>
#include <cerrno>
#include <cstring>
#include <iostream>
#include <utility>
#include <cstdio>
#include <string>

namespace mini_http {

ReadResult read_request(
    int client_fd, ConnectionState &connection, HttpRequest &request) {

    const HttpParser parser;

    std::string& request_bytes = connection.request_bytes;

    std::size_t consumed_bytes = 0;

    char buffer[4096];

    while (true) {

        const ParseResult result =
            parser.parse_request(request_bytes, request, consumed_bytes);

        if(result == ParseResult::Complete) {
            request_bytes.erase(0, consumed_bytes);
            return ReadResult::Complete;
        }

        if(result == ParseResult::BadRequest) {
            return ReadResult::BadRequest;
        }

        ssize_t n = recv(
            client_fd,
            buffer,
            sizeof(buffer),
            MSG_DONTWAIT);

        if(n > 0) {
            connection.io_idle_since = std::chrono::steady_clock::now();

            request_bytes.append(buffer, static_cast<std::size_t>(n));
            continue;
        }

        if(n == 0) {
            if(request_bytes.empty()) {
                return ReadResult::PeerClosed;
            }

            return ReadResult::BadRequest;
        }

        if(errno == EINTR) {
            continue;
        }

        if(errno == EAGAIN || errno == EWOULDBLOCK) {
            return ReadResult::WouldBlock;
        }

        const int error_code = errno;

        log(LogLevel::Error,
            std::string("recv failed: ") + std::strerror(error_code));

        return ReadResult::IoError;
    }

}

WriteResult flush_response(
    int client_fd, ConnectionState &connection) {

    while(connection.sent_bytes < connection.response_bytes.size()) {
        const ssize_t n = send(
            client_fd,
            connection.response_bytes.data() + connection.sent_bytes,
            connection.response_bytes.size() - connection.sent_bytes,
            MSG_NOSIGNAL | MSG_DONTWAIT);

        if(n > 0) {
            connection.io_idle_since = std::chrono::steady_clock::now();


            connection.sent_bytes += static_cast<std::size_t>(n);
            continue;
        }

        if(n < 0) {
            if(errno == EINTR) {
                continue;
            }

            if(errno == EAGAIN || errno == EWOULDBLOCK) {
                return WriteResult::WouldBlock;
            }
        }
        return WriteResult::IoError;
    }

    return WriteResult::Complete;
}


Connection::Connection(int client_fd, std::uint64_t id)
    : client_fd_(client_fd), id_(id) {
}

Connection::~Connection() {
    if(client_fd_ >= 0) {
        close(client_fd_);
    }
}

int Connection::fd() const noexcept {
    return client_fd_;
}

std::uint64_t Connection::id() const noexcept {
    return id_;
}

bool Connection::processing() const noexcept {
    return processing_;
}

ConnectionState& Connection::state() noexcept {
    return state_;
}

ReadResult Connection::read_request(HttpRequest& request) {
    return mini_http::read_request(client_fd_, state_, request);
}

WriteResult Connection::flush_response() {
    return mini_http::flush_response(client_fd_, state_);
}

bool Connection::has_response() const noexcept {
    return !state_.response_bytes.empty();
}

void Connection::set_response(std::string bytes) {
    state_.response_bytes = std::move(bytes);
    state_.sent_bytes = 0;
}

namespace  {

bool watch_writable(EventLoop& event_loop, int client_fd) {
    if(!event_loop.modify_fd(client_fd, EPOLLOUT)) {
        const int error_code = errno;

        log(LogLevel::Error,
            std::string("epoll_ctl MOD write failed: ") + std::strerror(error_code));
        return false;
    }

    return true;
}

} // inner namespace

bool Connection::start_response(
    EventLoop& event_loop, std::string bytes, bool keep_alive) {
    keep_alive_ = keep_alive;
    return start_part(event_loop, std::move(bytes));
}

bool Connection::start_download(EventLoop& loop, std::string headers,
                                std::shared_ptr<FileBody> file, SubmitRead submit) {
    download_ = send_file(loop, std::move(headers), std::move(file), std::move(submit));
    return download_.resume();
}

DownloadTask Connection::send_file(EventLoop& loop, std::string headers,
                                   std::shared_ptr<FileBody> file, SubmitRead submit) {
    if(!start_part(loop, std::move(headers))) co_return false;
    co_await std::suspend_always{}; // handle_event 确认整个响应头写完后恢复。

    while(file->remaining() > 0) {
        std::string{}.swap(state_.response_bytes);
        processing_ = true;
        if(!loop.modify_fd(client_fd_, 0) || !submit(file)) co_return false;
        co_await std::suspend_always{}; // file_chunk_ready 已将结果移入发送缓冲区。

        processing_ = false;
        state_.io_idle_since = std::chrono::steady_clock::now();
        if(!watch_writable(loop, client_fd_)) co_return false;
        co_await std::suspend_always{}; // 部分写入继续等 EPOLLOUT，整段写完才恢复。
    }
    co_return true;
}

bool Connection::file_chunk_ready(std::string bytes) {
    if(!download_ || !processing_ || bytes.empty()) return false;
    set_response(std::move(bytes));
    return download_.resume();
}

bool Connection::start_part(EventLoop& event_loop, std::string bytes) {
    set_response(std::move(bytes));
    // 业务完成，连接开始准备发送
    processing_ = false;
    state_.io_idle_since = std::chrono::steady_clock::now();
    return watch_writable(event_loop, client_fd_);
}

ConnectionAction Connection::handle_event(EventLoop& event_loop, HttpRequest& request) {
    if(processing_) {
        return ConnectionAction::Keep;
    }

    if(has_response()) {
        const WriteResult write_result =
            flush_response();

        if(write_result == WriteResult::WouldBlock) {
            return ConnectionAction::Keep;
        }

        if(write_result == WriteResult::IoError) {
            log(LogLevel::Error,
                std::string("Failed to send response"));
            return ConnectionAction::Close;
        }

        if(download_) {
            if(!download_.resume()) return ConnectionAction::Close;
            if(!download_.done()) return ConnectionAction::Keep;
            download_ = DownloadTask{};
        }

        if(!keep_alive_) {
            return ConnectionAction::Close;
        }

        std::string{}.swap(state_.response_bytes);
        state_.sent_bytes = 0;

        if(!event_loop.modify_fd(client_fd_, EPOLLIN)) {
            const int error_code = errno;

            log(LogLevel::Error,
                std::string("epoll_ctl MOD read failed: ") + std::strerror(error_code));
            return ConnectionAction::Close;
        }

    }

    const ReadResult result = read_request(request);

    switch(result) {
        case ReadResult::Complete: {
            keep_alive_ = should_keep_alive(request);
            processing_ = true;
            return ConnectionAction::RequestReady;
        }

        case ReadResult::WouldBlock:
            return ConnectionAction::Keep;

        case ReadResult::PeerClosed:
            break;

        case ReadResult::BadRequest: {
            HttpResponse response;
            response.status_code = 400;
            response.body = "Bad request\n";

            if(start_response(event_loop, response.serialize())) {
                return ConnectionAction::Keep;
            }
            break;
        }

        case ReadResult::IoError:
            log(LogLevel::Error,
                std::string("Failed to read request"));
            break;
    }

    return ConnectionAction::Close;
}

bool Connection::idle_timed_out(
    std::chrono::steady_clock::time_point now,
    std::chrono::seconds idle_timeout) const noexcept {

    if(processing_ == true) {
        return false;
    }

    std::chrono::seconds time_diff = std::chrono::duration_cast<std::chrono::seconds>(
        now - state_.io_idle_since);

    return time_diff >= idle_timeout;
}

ConnectionAction Connection::begin_shutdown() noexcept {
    keep_alive_ = false;

    if(processing_ || has_response()) {
        return ConnectionAction::Keep;
    }

    return ConnectionAction::Close;
}

} // namespace
#pragma once

#include <coroutine>
#include <utility>

namespace mini_http {

// 连接独占协程帧。只有 I/O 线程恢复它，连接销毁时也一并销毁挂起的帧。
class DownloadTask {
public:
    struct promise_type {
        bool succeeded = false;

        DownloadTask get_return_object() noexcept {
            return DownloadTask{std::coroutine_handle<promise_type>::from_promise(*this)};
        }
        std::suspend_always initial_suspend() noexcept { return {}; }
        std::suspend_always final_suspend() noexcept { return {}; }
        void return_value(bool ok) noexcept { succeeded = ok; }
        void unhandled_exception() noexcept { succeeded = false; }
    };

    using Handle = std::coroutine_handle<promise_type>;
    explicit DownloadTask(Handle handle = {}) noexcept : handle_(handle) {}
    DownloadTask(const DownloadTask&) = delete;
    DownloadTask& operator=(const DownloadTask&) = delete;
    DownloadTask(DownloadTask&& other) noexcept : handle_(std::exchange(other.handle_, {})) {}
    DownloadTask& operator=(DownloadTask&& other) noexcept {
        std::swap(handle_, other.handle_);
        return *this;
    }
    ~DownloadTask() { if(handle_) handle_.destroy(); }

    explicit operator bool() const noexcept { return static_cast<bool>(handle_); }
    bool done() const noexcept { return handle_.done(); }
    bool resume() {
        handle_.resume();
        return !done() || handle_.promise().succeeded;
    }

private:
    Handle handle_;
};

} // namespace mini_http

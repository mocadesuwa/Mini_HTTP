#include "mini_http/static_file/file_body.h"

#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <stdexcept>
#include <system_error>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace mini_http {

namespace {
int file_error_status(int error) {
    if(error == ENOENT || error == ENOTDIR) return 404;
    if(error == EPERM || error == EACCES) return 403;
    return 500;
}
} // namespace

int FileBody::open(const std::filesystem::path& path, std::shared_ptr<FileBody>& result) {
    // Reject special files before opening them, then verify the opened object as well.
    struct stat info{};
    if(stat(path.c_str(), &info) < 0) return file_error_status(errno);
    if(!S_ISREG(info.st_mode)) return 403;

    std::shared_ptr<FileBody> file(new FileBody);
    file->fd_ = ::open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if(file->fd_ < 0) return file_error_status(errno);
    if(fstat(file->fd_, &info) < 0) return 500;
    if(!S_ISREG(info.st_mode)) return 403;

    file->remaining_ = info.st_size;
    result = std::move(file);
    return 200;
}

FileBody::~FileBody() {
    if(fd_ >= 0) ::close(fd_);
}

std::string FileBody::read_chunk() {
    std::string bytes(std::min<std::uint64_t>(remaining_, chunk_size), '\0');
    std::size_t filled = 0;
    while(filled < bytes.size()) {
        const auto n = ::read(fd_, bytes.data() + filled, bytes.size() - filled);
        if(n == 0) throw std::runtime_error("unexpected EOF in static file");
        if(n < 0) {
            if(errno == EINTR) continue;
            throw std::system_error(errno, std::generic_category(), "read static file");
        }
        filled += static_cast<std::size_t>(n);
    }
    remaining_ -= filled;
    return bytes;
}

} // namespace mini_http

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace mini_http {

// Passed between the connection and one worker. Only the worker advances the fd.
class FileBody {
public:
    static constexpr std::size_t chunk_size = 64 * 1024;
    static int open(const std::filesystem::path& path, std::shared_ptr<FileBody>& result);
    ~FileBody();
    FileBody(const FileBody&) = delete;
    FileBody& operator=(const FileBody&) = delete;

    std::uint64_t remaining() const noexcept { return remaining_; }
    std::string read_chunk();

private:
    FileBody() = default;
    int fd_{-1};
    std::uint64_t remaining_{0};
};

} // namespace mini_http

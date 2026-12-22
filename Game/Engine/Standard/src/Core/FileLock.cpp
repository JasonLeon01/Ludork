#include <FileLock.hpp>
#include <FileOperations.hpp>

#include <cerrno>
#include <chrono>
#include <stdexcept>
#include <system_error>
#include <thread>

#if defined(_WIN32)
#include "WindowsFileStatus.hpp"
#elif defined(__EMSCRIPTEN__)
#include <BackgroundTask.hpp>
#include <set>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace ludork::standard {

#ifdef __EMSCRIPTEN__
namespace {
std::set<std::filesystem::path> webLocks;
}
#endif

FileLock::FileLock(const std::filesystem::path& path,
                   const std::atomic<bool>& stop) {
    const auto status = inspectFile(path, "Cannot inspect lock file");
    if (std::filesystem::exists(status) &&
        !std::filesystem::is_regular_file(status)) {
        throw std::runtime_error("Invalid lock file");
    }
#ifdef __EMSCRIPTEN__
    webKey_ = std::filesystem::absolute(path).lexically_normal();
#endif
    while (!stop.load()) {
#if defined(__EMSCRIPTEN__)
        if (webLocks.insert(webKey_).second) {
            handle_ = 0;
            return;
        }
#elif defined(_WIN32)
        HANDLE file = CreateFileW(
            path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
            FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            std::error_code inspectionError;
            if (detail::windowsFileType(file, inspectionError) !=
                std::filesystem::file_type::regular) {
                CloseHandle(file);
                if (inspectionError) {
                    throw std::filesystem::filesystem_error(
                        "Cannot inspect lock file", path, inspectionError);
                }
                throw std::runtime_error("Invalid lock file");
            }
            handle_ = reinterpret_cast<std::intptr_t>(file);
            return;
        }
        const DWORD error = GetLastError();
        if (error != ERROR_SHARING_VIOLATION && error != ERROR_LOCK_VIOLATION) {
            throw std::system_error(static_cast<int>(error),
                                    std::system_category(), "Cannot lock file");
        }
#else
        const int file = ::open(
            path.c_str(), O_CREAT | O_RDWR | O_NOFOLLOW | O_CLOEXEC, 0600);
        if (file == -1) {
            if (errno == EINTR) {
                continue;
            }
            throw std::system_error(errno, std::generic_category(),
                                    "Cannot open lock file");
        }
        if (::flock(file, LOCK_EX | LOCK_NB) == 0) {
            handle_ = file;
            return;
        }
        const int error = errno;
        ::close(file);
        if (error != EWOULDBLOCK && error != EAGAIN && error != EINTR) {
            throw std::system_error(error, std::generic_category(),
                                    "Cannot lock file");
        }
#endif
#ifdef __EMSCRIPTEN__
        BackgroundTask::poll();
        BackgroundTask::yield();
#else
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
#endif
    }
    throw std::runtime_error("File lock acquisition was cancelled");
}

FileLock::~FileLock() {
    if (handle_ != -1) {
#if defined(__EMSCRIPTEN__)
        webLocks.erase(webKey_);
#elif defined(_WIN32)
        CloseHandle(reinterpret_cast<HANDLE>(handle_));
#else
        ::flock(static_cast<int>(handle_), LOCK_UN);
        ::close(static_cast<int>(handle_));
#endif
    }
}

}  // namespace ludork::standard

#include <FileOperations.hpp>

#include <string>

#if defined(_WIN32)
#include "WindowsFileStatus.hpp"
#include <LudorkGenerated/FileReplaceConstants.hpp>
#include <algorithm>
#include <chrono>
#include <thread>
#endif

namespace ludork::standard {
namespace {

#if defined(_WIN32)
std::filesystem::file_type entryType(DWORD attributes) noexcept {
    return (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0
               ? std::filesystem::file_type::directory
               : std::filesystem::file_type::regular;
}

std::filesystem::file_type inspectWindowsFile(const std::filesystem::path& path,
                                              std::error_code& error) {
    const DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        error.assign(static_cast<int>(GetLastError()), std::system_category());
        return std::filesystem::file_type::none;
    }
    if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0) {
        return entryType(attributes);
    }
    HANDLE file = CreateFileW(
        path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        error.assign(static_cast<int>(GetLastError()), std::system_category());
        return std::filesystem::file_type::none;
    }
    const auto type = detail::windowsFileType(file, error);
    CloseHandle(file);
    return type;
}

bool shouldRetry(const std::error_code& error) {
    const auto& codes = generated::files::WindowsRetryErrors;
    return error == std::errc::permission_denied ||
           error == std::errc::operation_not_permitted ||
           (error.category() == std::system_category() &&
            std::find(codes.begin(), codes.end(), error.value()) !=
                codes.end());
}
#endif

template <typename Operation>
std::error_code retryFileOperation(FileOperationOptions options,
                                   const Operation& operation) {
    const auto cancelled = [&] {
        return options.stop && options.stop->load();
    };
#if defined(_WIN32)
    using Clock = std::chrono::steady_clock;
    using std::chrono::milliseconds;
    const auto deadline =
        options.retry
            ? Clock::now() + milliseconds(generated::files::RetryMilliseconds)
            : Clock::time_point{};
    auto delay = milliseconds(generated::files::InitialDelayMilliseconds);
    const auto maximum =
        milliseconds(generated::files::MaximumDelayMilliseconds);
#endif
    while (!cancelled()) {
        std::error_code error;
        operation(error);
#if defined(_WIN32)
        if (!error || !options.retry || !shouldRetry(error)) {
            return error;
        }
        const auto now = Clock::now();
        if (now >= deadline) {
            return error;
        }
        const auto wake = std::min(deadline, now + delay);
        while (Clock::now() < wake && !cancelled()) {
            std::this_thread::sleep_until(
                std::min(wake, Clock::now() + milliseconds(10)));
        }
        delay = std::min(delay * 2, maximum);
#else
        return error;
#endif
    }
    return std::make_error_code(std::errc::operation_canceled);
}

}  // namespace

#if defined(_WIN32)
std::filesystem::file_type detail::windowsFileType(
    HANDLE file, std::error_code& error) noexcept {
    FILE_ATTRIBUTE_TAG_INFO info{};
    if (!GetFileInformationByHandleEx(file, FileAttributeTagInfo, &info,
                                      sizeof(info))) {
        error.assign(static_cast<int>(GetLastError()), std::system_category());
        return std::filesystem::file_type::none;
    }
    error.clear();
    if ((info.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        if (!info.ReparseTag) {
            error.assign(ERROR_INVALID_REPARSE_DATA, std::system_category());
            return std::filesystem::file_type::none;
        }
        if (IsReparseTagNameSurrogate(info.ReparseTag)) {
            return std::filesystem::file_type::symlink;
        }
    }
    return entryType(info.FileAttributes);
}
#endif

std::filesystem::file_status inspectFile(const std::filesystem::path& path,
                                         std::string_view inspectionError) {
    std::error_code error;
#if defined(_WIN32)
    const std::filesystem::file_status status(inspectWindowsFile(path, error));
    const bool missing = error.value() == ERROR_FILE_NOT_FOUND ||
                         error.value() == ERROR_PATH_NOT_FOUND;
#else
    const auto status = std::filesystem::symlink_status(path, error);
    const bool missing = error == std::errc::no_such_file_or_directory;
#endif
    if (!error) {
        return status;
    }
    if (missing) {
        return std::filesystem::file_status(
            std::filesystem::file_type::not_found);
    }
    throw std::filesystem::filesystem_error(std::string(inspectionError), path,
                                            error);
}

std::error_code replaceFile(const std::filesystem::path& source,
                            const std::filesystem::path& destination,
                            FileOperationOptions options) {
    return retryFileOperation(options, [&](std::error_code& error) {
#if defined(_WIN32)
        if (!MoveFileExW(source.c_str(), destination.c_str(),
                         MOVEFILE_REPLACE_EXISTING)) {
            error.assign(static_cast<int>(GetLastError()),
                         std::system_category());
        }
#else
        std::filesystem::rename(source, destination, error);
#endif
    });
}

bool removePhysicalFile(const std::filesystem::path& path,
                        std::error_code& error, FileOperationOptions options) {
    bool removed = false;
    error = retryFileOperation(options, [&](std::error_code& result) {
        removed = std::filesystem::remove(path, result);
    });
    return removed;
}

}  // namespace ludork::standard

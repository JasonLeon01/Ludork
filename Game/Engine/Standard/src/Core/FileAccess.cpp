#include <FileAccess.hpp>
#include "FileRead.hpp"

#include <BackgroundTask.hpp>
#include <FileBatchData.hpp>
#include <ReadOnlyFileProvider.hpp>
#include <Utf8Path.hpp>

#include <array>
#include <cerrno>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace ludork::standard {
namespace {

using detail::FileReadStatus;

template <typename Buffer>
FileReadStatus readPhysical(
    const std::filesystem::path& path, Buffer& bytes, std::error_code& error,
    const std::atomic_bool* cancelled = nullptr,
    std::optional<std::uintmax_t> expectedSize = std::nullopt) {
    errno = 0;
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        error = errno ? std::error_code(errno, std::generic_category())
                      : std::make_error_code(std::errc::io_error);
        return FileReadStatus::OpenFailed;
    }
    if (expectedSize && *expectedSize <= bytes.max_size()) {
        bytes.reserve(static_cast<std::size_t>(*expectedSize));
    }
    std::array<char, 64 * 1024> chunk;
    while (input) {
        if (cancelled) {
            BackgroundTask::yield();
            if (cancelled->load(std::memory_order_relaxed)) {
                bytes.clear();
                return FileReadStatus::Cancelled;
            }
        }
        input.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
        const auto count = input.gcount();
        if (count > 0) {
            bytes.insert(bytes.end(), chunk.data(), chunk.data() + count);
        }
    }
    if (!input.eof() || input.bad() ||
        (expectedSize && bytes.size() != *expectedSize)) {
        bytes.clear();
        error = std::make_error_code(std::errc::io_error);
        return FileReadStatus::ReadFailed;
    }
    return FileReadStatus::Complete;
}

}  // namespace

std::vector<std::uint8_t> readPhysicalFile(const std::filesystem::path& path,
                                           std::string_view group) {
    std::vector<std::uint8_t> bytes;
    std::error_code error;
    const auto status =
        readPhysical(path, bytes, error, fileBatchReadCancellation());
    if (status == FileReadStatus::Cancelled) {
        throw detail::FileReadError(status, {}, "File batch read cancelled");
    }
    if (status != FileReadStatus::Complete) {
        throw detail::FileReadError(
            status, error,
            std::string(status == FileReadStatus::OpenFailed
                            ? "Failed to open "
                            : "Failed to read ") +
                std::string(group) + " file: " + pathToUtf8(path));
    }
    return bytes;
}

std::string readPhysicalFileBytes(const std::filesystem::path& path,
                                  std::string_view openFailure,
                                  std::string_view readFailure) {
    std::string bytes;
    std::error_code error;
    const auto status = readPhysical(path, bytes, error);
    if (status != FileReadStatus::Complete) {
        throw std::runtime_error(
            std::string(status == FileReadStatus::OpenFailed ? openFailure
                                                             : readFailure) +
            pathToUtf8(path));
    }
    return bytes;
}

bool fileExists(const std::filesystem::path& path) {
    const ReadOnlyFileStatus status = readOnlyFileStatus(path);
    if (status.handled) {
        return status.type == ReadOnlyFileType::Regular;
    }
    std::error_code error;
    return std::filesystem::is_regular_file(path, error) && !error;
}

detail::FileRead detail::readFile(const std::filesystem::path& path,
                                  const std::atomic_bool* cancelled,
                                  std::optional<std::uintmax_t> expectedSize) {
    FileRead result;
    const ReadOnlyFileStatus status = readOnlyFileStatus(path);
    if (!status.handled) {
        result.status = readPhysical(path, result.bytes, result.error,
                                     cancelled, expectedSize);
    } else if (status.type != ReadOnlyFileType::Regular) {
        result.status = FileReadStatus::OpenFailed;
        result.error =
            std::make_error_code(status.type == ReadOnlyFileType::Missing
                                     ? std::errc::no_such_file_or_directory
                                     : std::errc::is_a_directory);
    } else {
        const auto bytes = readOnlyFileBytes(path);
        if (cancelled && cancelled->load(std::memory_order_relaxed)) {
            result.status = FileReadStatus::Cancelled;
            return result;
        }
        if (expectedSize && bytes.size() != *expectedSize) {
            result.status = FileReadStatus::ReadFailed;
            result.error = std::make_error_code(std::errc::io_error);
            return result;
        }
        result.bytes.assign(bytes.begin(), bytes.end());
    }
    return result;
}

std::string readFileBytes(const std::filesystem::path& path) {
    auto result = detail::readFile(path, nullptr, std::nullopt);
    if (result.status != FileReadStatus::Complete) {
        throw std::runtime_error(
            std::string(result.status == FileReadStatus::OpenFailed
                            ? "Failed to open data file: "
                            : "Failed to read data file: ") +
            pathToUtf8(path));
    }
    return std::move(result.bytes);
}

}  // namespace ludork::standard

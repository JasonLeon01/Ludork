#pragma once

#include <StandardApi.hpp>

#include <atomic>
#include <filesystem>
#include <string_view>
#include <system_error>

namespace ludork::standard {

[[nodiscard]] LUDORK_STANDARD_API std::filesystem::file_status inspectFile(
    const std::filesystem::path& path, std::string_view inspectionError);

struct FileOperationOptions {
    bool retry = false;
    const std::atomic_bool* stop = nullptr;
};

[[nodiscard]] LUDORK_STANDARD_API std::error_code replaceFile(
    const std::filesystem::path& source,
    const std::filesystem::path& destination,
    FileOperationOptions options = {});
LUDORK_STANDARD_API bool removePhysicalFile(const std::filesystem::path& path,
                                            std::error_code& error,
                                            FileOperationOptions options = {});

}  // namespace ludork::standard

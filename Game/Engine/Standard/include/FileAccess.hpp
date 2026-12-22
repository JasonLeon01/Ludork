#pragma once

#include <StandardApi.hpp>

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace ludork::standard {

LUDORK_STANDARD_API std::vector<std::uint8_t> readPhysicalFile(
    const std::filesystem::path& path, std::string_view group);
LUDORK_STANDARD_API std::string readPhysicalFileBytes(
    const std::filesystem::path& path, std::string_view openFailure,
    std::string_view readFailure);

LUDORK_STANDARD_API double physicalModificationTime(
    const std::filesystem::path& path, std::string_view failurePrefix);
LUDORK_STANDARD_API bool fileExists(const std::filesystem::path& path);
LUDORK_STANDARD_API std::string readFileBytes(
    const std::filesystem::path& path);

}  // namespace ludork::standard

#pragma once

#include <StandardApi.hpp>
#include <filesystem>

namespace ludork::standard {

LUDORK_STANDARD_API void restoreStorage(const std::filesystem::path& directory);
LUDORK_STANDARD_API void persistStorage(const std::filesystem::path& path);
/// Flush changed files or retry a failed full browser-storage sync.
LUDORK_STANDARD_API void persistStorageIfChanged(
    const std::filesystem::path& path, bool changed);

}  // namespace ludork::standard

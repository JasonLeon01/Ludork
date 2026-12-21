#pragma once

#include <FileReadError.hpp>

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>

namespace ludork::standard::detail {

struct FileRead {
    std::string bytes;
    FileReadStatus status = FileReadStatus::Complete;
    std::error_code error;
};

FileRead readFile(const std::filesystem::path& path,
                  const std::atomic_bool* cancelled,
                  std::optional<std::uintmax_t> expectedSize);

}  // namespace ludork::standard::detail

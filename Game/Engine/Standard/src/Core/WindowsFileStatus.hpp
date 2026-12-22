#pragma once

#include <filesystem>
#include <system_error>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace ludork::standard::detail {

[[nodiscard]] std::filesystem::file_type windowsFileType(
    HANDLE file, std::error_code& error) noexcept;

}  // namespace ludork::standard::detail

#pragma once

#include <StandardApi.hpp>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>

namespace ludork::standard {
[[nodiscard]] LUDORK_STANDARD_API std::array<std::uint8_t, 32> sha256Digest(
    std::initializer_list<std::string_view> parts);
[[nodiscard]] LUDORK_STANDARD_API std::string sha256(std::string_view value);
}  // namespace ludork::standard

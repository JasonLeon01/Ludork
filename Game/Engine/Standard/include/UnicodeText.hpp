#pragma once

#include <StandardApi.hpp>

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace ludork::standard::unicode {

struct Utf8Codepoint {
    std::size_t offset;
    std::size_t length;
    char32_t value;
};

LUDORK_STANDARD_API Utf8Codepoint decodeUtf8Codepoint(
    std::string_view text, std::size_t offset, std::string_view name = {});
LUDORK_STANDARD_API void appendUtf8(std::string& target, char32_t codepoint);
LUDORK_STANDARD_API bool isValidUtf8(std::string_view text) noexcept;
LUDORK_STANDARD_API void validateUtf8(std::string_view text);
LUDORK_STANDARD_API void validateUtf8(std::string_view text,
                                      std::string_view name);
LUDORK_STANDARD_API std::vector<std::size_t> graphemeOffsets(
    std::string_view text);
LUDORK_STANDARD_API std::size_t graphemeLength(std::string_view text);
LUDORK_STANDARD_API std::string stripWhitespace(std::string_view text);
LUDORK_STANDARD_API std::string sanitizeSingleLine(std::string_view text);

}  // namespace ludork::standard::unicode

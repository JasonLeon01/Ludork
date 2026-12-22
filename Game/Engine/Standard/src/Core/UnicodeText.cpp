#include <UnicodeText.hpp>

#include <utf8proc.h>

#include <algorithm>
#include <stdexcept>

namespace ludork::standard::unicode {
namespace {

std::size_t tryDecode(std::string_view text, std::size_t offset,
                      utf8proc_int32_t& codepoint) noexcept {
    if (offset >= text.size()) {
        return 0;
    }
    const std::size_t available =
        std::min<std::size_t>(text.size() - offset, 4);
    const utf8proc_ssize_t count = utf8proc_iterate(
        reinterpret_cast<const utf8proc_uint8_t*>(text.data() + offset),
        static_cast<utf8proc_ssize_t>(available), &codepoint);
    return count > 0 ? static_cast<std::size_t>(count) : 0;
}

std::size_t decode(std::string_view text, std::size_t offset,
                   utf8proc_int32_t& codepoint) {
    const std::size_t count = tryDecode(text, offset, codepoint);
    if (count == 0) {
        throw std::invalid_argument("Text must contain valid UTF-8");
    }
    return count;
}

[[noreturn]] void throwInvalidUtf8(std::string_view text, std::size_t offset,
                                   std::string_view name) {
    if (offset >= text.size()) {
        throw std::invalid_argument(std::string(name.empty() ? "Text" : name) +
                                    " contains truncated UTF-8");
    }
    const auto lead = static_cast<unsigned char>(text[offset]);
    const std::size_t length =
        lead >= 0xC2 && lead <= 0xF4 ? utf8proc_utf8class[lead] : 0;
    const bool truncated = length > text.size() - offset;
    if (name.empty()) {
        throw std::invalid_argument(truncated ? "Text contains truncated UTF-8"
                                              : "Text contains invalid UTF-8");
    }
    if (!truncated) {
        for (std::size_t index = 1; index < length; ++index) {
            if ((static_cast<unsigned char>(text[offset + index]) & 0xC0) !=
                0x80) {
                offset += index;
                break;
            }
        }
    }
    throw std::invalid_argument(std::string(name) +
                                " contains invalid UTF-8 at byte " +
                                std::to_string(offset + 1));
}

std::size_t firstInvalidUtf8(std::string_view text) noexcept {
    std::size_t offset = 0;
    while (offset < text.size()) {
        utf8proc_int32_t codepoint = 0;
        const std::size_t length = tryDecode(text, offset, codepoint);
        if (length == 0) {
            return offset;
        }
        offset += length;
    }
    return std::string_view::npos;
}

bool whitespace(utf8proc_int32_t codepoint) {
    return (codepoint >= 0x09 && codepoint <= 0x0D) || codepoint == 0x20 ||
           codepoint == 0x85 || codepoint == 0xA0 || codepoint == 0x1680 ||
           (codepoint >= 0x2000 && codepoint <= 0x200A) ||
           codepoint == 0x2028 || codepoint == 0x2029 || codepoint == 0x202F ||
           codepoint == 0x205F || codepoint == 0x3000;
}

}  // namespace

Utf8Codepoint decodeUtf8Codepoint(std::string_view text, std::size_t offset,
                                  std::string_view name) {
    utf8proc_int32_t codepoint = 0;
    const std::size_t length = tryDecode(text, offset, codepoint);
    if (length == 0) {
        throwInvalidUtf8(text, offset, name);
    }
    return {offset, length, static_cast<char32_t>(codepoint)};
}

void appendUtf8(std::string& target, char32_t codepoint) {
    const auto value = static_cast<utf8proc_int32_t>(codepoint);
    if (!utf8proc_codepoint_valid(value)) {
        throw std::invalid_argument("Invalid Unicode scalar value");
    }
    utf8proc_uint8_t bytes[4];
    const auto length = utf8proc_encode_char(value, bytes);
    target.append(reinterpret_cast<const char*>(bytes),
                  static_cast<std::size_t>(length));
}

bool isValidUtf8(std::string_view text) noexcept {
    return firstInvalidUtf8(text) == std::string_view::npos;
}

void validateUtf8(std::string_view text) {
    if (!isValidUtf8(text)) {
        throw std::invalid_argument("Text must contain valid UTF-8");
    }
}

void validateUtf8(std::string_view text, std::string_view name) {
    const std::size_t offset = firstInvalidUtf8(text);
    if (offset != std::string_view::npos) {
        throwInvalidUtf8(text, offset, name);
    }
}

std::vector<std::size_t> graphemeOffsets(std::string_view text) {
    std::vector<std::size_t> offsets{0};
    std::size_t offset = 0;
    utf8proc_int32_t previous = 0;
    utf8proc_int32_t state = 0;
    while (offset < text.size()) {
        utf8proc_int32_t codepoint = 0;
        const std::size_t length = decode(text, offset, codepoint);
        if (offset != 0 &&
            utf8proc_grapheme_break_stateful(previous, codepoint, &state)) {
            offsets.push_back(offset);
        }
        previous = codepoint;
        offset += length;
    }
    if (!text.empty()) {
        offsets.push_back(text.size());
    }
    return offsets;
}

std::size_t graphemeLength(std::string_view text) {
    return graphemeOffsets(text).size() - 1;
}

std::string stripWhitespace(std::string_view text) {
    std::size_t start = text.size();
    std::size_t end = 0;
    std::size_t offset = 0;
    while (offset < text.size()) {
        utf8proc_int32_t codepoint = 0;
        const std::size_t length = decode(text, offset, codepoint);
        if (!whitespace(codepoint)) {
            if (start == text.size()) {
                start = offset;
            }
            end = offset + length;
        }
        offset += length;
    }
    return end == 0 ? std::string{}
                    : std::string(text.substr(start, end - start));
}

std::string sanitizeSingleLine(std::string_view text) {
    std::string result;
    std::size_t offset = 0;
    bool previousCarriageReturn = false;
    while (offset < text.size()) {
        utf8proc_int32_t codepoint = 0;
        const std::size_t length = decode(text, offset, codepoint);
        if (codepoint == 0x09 || codepoint == 0x0A || codepoint == 0x0D ||
            codepoint == 0x85 || codepoint == 0x2028 || codepoint == 0x2029) {
            if (codepoint != 0x0A || !previousCarriageReturn) {
                result.push_back(' ');
            }
        } else if (utf8proc_category(codepoint) != UTF8PROC_CATEGORY_CC) {
            result.append(text.substr(offset, length));
        }
        previousCarriageReturn = codepoint == 0x0D;
        offset += length;
    }
    return result;
}

}  // namespace ludork::standard::unicode

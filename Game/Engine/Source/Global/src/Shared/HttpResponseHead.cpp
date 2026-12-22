#include <LudorkGenerated/ServerConfig.hpp>

#if defined(LUDORK_SERVER_AVAILABLE) && !defined(__EMSCRIPTEN__)
#include <HttpResponseHead.hpp>
#include <StringUtils.hpp>

#include <algorithm>
#include <charconv>
#include <stdexcept>

namespace ludork::global {
namespace {

std::string_view takeLine(std::string_view& head) {
    const auto end = head.find("\r\n");
    const auto line = head.substr(0, end);
    if (std::any_of(line.begin(), line.end(), [](unsigned char byte) {
            return (byte < 0x20 && byte != '\t') || byte == 0x7f;
        })) {
        throw std::runtime_error(
            "Invalid control character in HTTP response headers.");
    }
    head.remove_prefix(end == std::string_view::npos ? head.size() : end + 2);
    return line;
}

bool isFieldNameCharacter(char byte) {
    constexpr std::string_view punctuation = "!#$%&'*+-.^_`|~";
    return (byte >= 'A' && byte <= 'Z') || (byte >= 'a' && byte <= 'z') ||
           (byte >= '0' && byte <= '9') ||
           punctuation.find(byte) != std::string_view::npos;
}

}  // namespace

std::optional<HttpResponseHead> HttpResponseHead::parse(
    std::string_view bytes) {
    constexpr std::string_view delimiter = "\r\n\r\n";
    const auto end = bytes.find(delimiter);
    if (end == std::string_view::npos &&
        bytes.size() < MaxHeaderSize + delimiter.size()) {
        return std::nullopt;
    }
    if (end > MaxHeaderSize) {
        throw std::runtime_error("HTTP headers are too large.");
    }
    auto head = bytes.substr(0, end);
    const auto line = takeLine(head);
    if ((!line.starts_with("HTTP/1.0 ") && !line.starts_with("HTTP/1.1 ")) ||
        line.size() < 12 || (line.size() > 12 && line[12] != ' ')) {
        throw std::runtime_error("Invalid HTTP status line.");
    }
    unsigned status = 0;
    const auto parsed =
        std::from_chars(line.data() + 9, line.data() + 12, status);
    if (parsed.ec != std::errc{} || parsed.ptr != line.data() + 12 ||
        status < 100 || status > 599) {
        throw std::runtime_error("Invalid HTTP status.");
    }
    HttpResponseHead result{line.substr(0, 8),
                            static_cast<int>(status),
                            end + delimiter.size(),
                            {}};
    while (!head.empty()) {
        const auto field = takeLine(head);
        const auto colon = field.find(':');
        const auto name = field.substr(0, colon);
        if (colon == std::string_view::npos || name.empty() ||
            !std::all_of(name.begin(), name.end(), isFieldNameCharacter)) {
            throw std::runtime_error("Invalid HTTP header name.");
        }
        result.fields.push_back(
            {standard::asciiLowercase(name),
             standard::asciiTrim(field.substr(colon + 1), " \t")});
    }
    return result;
}

}  // namespace ludork::global
#endif

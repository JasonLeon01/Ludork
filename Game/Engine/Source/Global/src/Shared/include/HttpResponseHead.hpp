#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ludork::global {

struct HttpResponseHead {
    static constexpr std::size_t MaxHeaderSize = 16 * 1024;

    struct Field {
        std::string name;
        std::string_view value;
    };

    static std::optional<HttpResponseHead> parse(std::string_view bytes);

    std::string_view version;
    int status;
    std::size_t bodyStart;
    std::vector<Field> fields;
};

}  // namespace ludork::global

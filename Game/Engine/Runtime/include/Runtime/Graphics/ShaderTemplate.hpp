#pragma once

#include <RuntimeApi.hpp>

#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>

namespace ludork::runtime::graphics {

LUDORK_RUNTIME_API std::string expandShader(
    std::string_view source,
    std::initializer_list<std::pair<std::string_view, std::string_view>>
        replacements);

}  // namespace ludork::runtime::graphics

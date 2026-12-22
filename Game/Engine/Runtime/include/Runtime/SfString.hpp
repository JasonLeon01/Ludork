#pragma once

#include <SFML/System/String.hpp>
#include <SFML/System/Utf.hpp>

#include <iterator>
#include <string>
#include <string_view>

namespace ludork::runtime {

inline sf::String toSfString(std::string_view value) {
    return sf::String::fromUtf8(value.begin(), value.end());
}

inline std::string fromSfString(const sf::String& value) {
    std::string result;
    result.reserve(value.getSize());
    sf::Utf32::toUtf8(value.begin(), value.end(), std::back_inserter(result));
    return result;
}

}  // namespace ludork::runtime

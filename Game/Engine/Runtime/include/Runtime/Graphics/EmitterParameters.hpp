#pragma once

#include <SFML/Graphics/Color.hpp>
#include <SFML/System/Vector2.hpp>
#include <string>
#include <unordered_map>
#include <variant>

namespace ludork::runtime::graphics {

using EmitterParameterValue = std::variant<float, sf::Color, sf::Vector2f>;
using EmitterParameters =
    std::unordered_map<std::string, EmitterParameterValue>;

}  // namespace ludork::runtime::graphics

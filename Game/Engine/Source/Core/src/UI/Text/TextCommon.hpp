#pragma once

#include <UI/TextGradientConfig.hpp>

#include <SFML/Graphics/Color.hpp>

namespace ludork::engine::text_detail {

unsigned int scaledCharacterSize(unsigned int characterSize);
void validateGradient(const TextGradientConfig& gradient);
sf::Color modulateColour(const sf::Color& baseColour,
                         const sf::Color& factorColour);

}  // namespace ludork::engine::text_detail

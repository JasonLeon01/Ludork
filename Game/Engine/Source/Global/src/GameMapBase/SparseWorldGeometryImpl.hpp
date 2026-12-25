#pragma once

#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>
#include <optional>
#include <vector>

namespace ludork::global::game_map_base_impl {

std::vector<sf::FloatRect> coveredCameraBounds(
    const std::vector<sf::IntRect>& regions, float cellSize);
std::optional<sf::Vector2f> coveredCameraPosition(
    const std::vector<sf::FloatRect>& bounds, sf::Vector2f target,
    sf::Vector2f viewSize, float cellSize);

bool rectContains(const sf::IntRect& rect, const sf::Vector2i& position);
bool rectsIntersect(const sf::IntRect& left, const sf::IntRect& right);

}  // namespace ludork::global::game_map_base_impl

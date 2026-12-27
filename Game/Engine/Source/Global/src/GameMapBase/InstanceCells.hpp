#pragma once

#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>

namespace ludork::global::game_map_base_impl {

sf::Vector2i instanceCell(sf::Vector2f point);
sf::IntRect instanceFootprint(sf::FloatRect bounds, sf::Vector2u size = {});

template <class Visit>
void forEachCell(sf::IntRect cells, Visit visit) {
    for (int y = cells.position.y; y < cells.position.y + cells.size.y; ++y) {
        for (int x = cells.position.x; x < cells.position.x + cells.size.x;
             ++x) {
            visit(sf::Vector2i{x, y});
        }
    }
}

}  // namespace ludork::global::game_map_base_impl

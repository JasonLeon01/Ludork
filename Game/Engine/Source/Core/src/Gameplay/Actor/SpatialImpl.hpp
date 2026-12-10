#pragma once

#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>

#include <vector>

namespace ludork::engine::actor_impl {

struct SpatialImpl {
    sf::Vector2f position;
    sf::FloatRect globalBounds;
    std::vector<sf::Vector2i> occupiedCells;

    void syncBounds(const sf::Vector2f& worldPosition,
                    const sf::FloatRect& bounds, int cellSize);
    std::vector<sf::Vector2i> occupiedCellsAtMapPosition(
        const sf::Vector2i& target, int cellSize) const;

private:
    int cachedCellSize_ = 0;
};

sf::Vector2i mapCell(const sf::Vector2f& mapPosition);

}  // namespace ludork::engine::actor_impl

#include "SpatialImpl.hpp"

#include <cmath>

namespace ludork::engine::actor_impl {

namespace {

constexpr float OccupiedCellBoundaryInset = 1e-9f;

bool boundsIntersectCell(const sf::Vector2f& boundsPosition,
                         const sf::Vector2f& boundsSize, float cellX,
                         float cellY, float cellSize) {
    const float boundsRight = boundsPosition.x + boundsSize.x;
    const float boundsBottom = boundsPosition.y + boundsSize.y;
    const float cellRight = cellX + cellSize;
    const float cellBottom = cellY + cellSize;
    return boundsPosition.x < cellRight && boundsRight > cellX &&
           boundsPosition.y < cellBottom && boundsBottom > cellY;
}

void fillOccupiedCells(std::vector<sf::Vector2i>& cells,
                       const sf::FloatRect& bounds,
                       const sf::Vector2i& fallback, int cellSize) {
    cells.clear();
    if (bounds.size.x <= 0.0f || bounds.size.y <= 0.0f) {
        cells.push_back(fallback);
        return;
    }
    const float size = static_cast<float>(cellSize);
    const int minX = static_cast<int>(std::floor(bounds.position.x / size));
    const int minY = static_cast<int>(std::floor(bounds.position.y / size));
    const int maxX = static_cast<int>(std::floor(
        (bounds.position.x + bounds.size.x - OccupiedCellBoundaryInset) /
        size));
    const int maxY = static_cast<int>(std::floor(
        (bounds.position.y + bounds.size.y - OccupiedCellBoundaryInset) /
        size));
    for (int cellY = minY; cellY <= maxY; ++cellY) {
        for (int cellX = minX; cellX <= maxX; ++cellX) {
            if (boundsIntersectCell(bounds.position, bounds.size,
                                    static_cast<float>(cellX) * size,
                                    static_cast<float>(cellY) * size, size)) {
                cells.emplace_back(cellX, cellY);
            }
        }
    }
    if (cells.empty()) {
        cells.push_back(fallback);
    }
}

}  // namespace

void SpatialImpl::syncBounds(const sf::Vector2f& worldPosition,
                             const sf::FloatRect& bounds, int cellSize) {
    if (cachedCellSize_ == cellSize && position == worldPosition &&
        globalBounds == bounds) {
        return;
    }
    position = worldPosition;
    globalBounds = bounds;
    cachedCellSize_ = cellSize;
    fillOccupiedCells(occupiedCells, bounds,
                      mapCell(position / static_cast<float>(cellSize)),
                      cellSize);
}

std::vector<sf::Vector2i> SpatialImpl::occupiedCellsAtMapPosition(
    const sf::Vector2i& target, int cellSize) const {
    sf::FloatRect bounds = globalBounds;
    bounds.position +=
        sf::Vector2f(target) * static_cast<float>(cellSize) - position;
    std::vector<sf::Vector2i> cells;
    fillOccupiedCells(cells, bounds, target, cellSize);
    return cells;
}

sf::Vector2i mapCell(const sf::Vector2f& mapPosition) {
    return {static_cast<int>(std::floor(mapPosition.x)),
            static_cast<int>(std::floor(mapPosition.y))};
}

}  // namespace ludork::engine::actor_impl

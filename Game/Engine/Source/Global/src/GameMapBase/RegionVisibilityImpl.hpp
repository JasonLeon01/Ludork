#pragma once

#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/Transform.hpp>
#include <SFML/System/Vector2.hpp>
#include <functional>
#include <optional>
#include <vector>

namespace ludork::global::game_map_base_impl {

class RegionVisibilityImpl {
public:
    using SameTiles = std::function<bool(sf::Vector2i, sf::Vector2i)>;
    void rebuild(const std::vector<std::vector<bool>>& passable,
                 const SameTiles& sameTiles);
    bool setObserver(std::optional<sf::Vector2i> position);
    bool isCellVisible(const sf::Vector2i& position) const;
    bool isActorVisible(const sf::Vector2i& position,
                        const sf::FloatRect& bounds,
                        const sf::Transform& transform, int cellSize) const;
    sf::Vector2i displaySource(const sf::Vector2i& position) const;

private:
    int decorationOwner(sf::Vector2i position) const;
    bool contains(const sf::Vector2i& position) const;

    std::vector<std::vector<int>> regions_;
    std::vector<std::vector<std::optional<sf::Vector2i>>> replacementSources_;
    std::vector<std::vector<int>> decorationOwners_;
    int observerRegion_ = -1;
};

}  // namespace ludork::global::game_map_base_impl

#pragma once
#include <SFML/Graphics/Rect.hpp>
#include <memory>
#include <span>
#include <vector>
#include <cstdint>
#include <utility>

namespace ludork::engine {
struct TileOcclusion {
    using Spans = std::vector<sf::IntRect>;
    struct Area {
        sf::IntRect bounds;
        std::span<const sf::IntRect> spans;
    };

    struct Chunk {
        struct Cell {
            int tile = -1;
            int pool = -1;
            std::uint8_t mask = 0;
            std::uint8_t alpha = 0;
            bool operator==(const Cell&) const = default;
        };
        sf::IntRect bounds;
        std::vector<Cell> cells;
        Spans occupied;
        Spans timed;
        std::vector<std::pair<std::size_t, Spans>> animated;
    };

    std::vector<std::shared_ptr<const Chunk>> chunks;
    std::vector<Area> timed;
    std::vector<std::vector<Area>> animated;
};
}  // namespace ludork::engine

#pragma once

#include <EngineRuntimeApi.hpp>
#include <SFML/Graphics/Rect.hpp>

#include <cstddef>
#include <memory>
#include <vector>

namespace sf {
class Texture;
}

namespace ludork::engine {

class LUDORK_ENGINE_API AutoTileAtlas {
public:
    struct Frame {
        std::shared_ptr<const sf::Texture> texture;
        sf::IntRect rectangle;
    };

    /// Opt a loader-owned, immutable texture into sharing. The returned handle
    /// owns its atlases.
    static std::shared_ptr<sf::Texture> manage(
        std::shared_ptr<sf::Texture> source);
    /// Validate the source and reserve its layout. GPU work starts in
    /// prepareNextPage or frame.
    static std::shared_ptr<AutoTileAtlas> acquire(
        const std::shared_ptr<sf::Texture>& source, int cellSize,
        int frameCount);
    /// Capture each mutable source once for this layer. Geometry requests the
    /// pages it uses.
    static std::vector<std::shared_ptr<AutoTileAtlas>> forLayer(
        std::size_t poolSize, int cellSize,
        const std::vector<std::shared_ptr<sf::Texture>>& sources,
        const std::vector<int>& frameCounts);
    ~AutoTileAtlas();

    bool isReady() const;
    std::size_t nextPageBytes() const;
    /// Compose at most one page on the render thread and return whether all
    /// pages are ready.
    bool prepareNextPage();
    const Frame& frame(int mask, int animationFrame);

private:
    class Impl;
    explicit AutoTileAtlas(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

}  // namespace ludork::engine

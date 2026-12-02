#pragma once

#include <EngineRuntimeApi.hpp>
#include <SFML/Graphics/Rect.hpp>

#include <cstddef>
#include <memory>
#include <vector>

namespace sf {
class Image;
class Texture;
}  // namespace sf

namespace ludork::engine {

class LUDORK_ENGINE_API AutoTileAtlas {
public:
    struct Layout {
        int page;
        sf::IntRect rectangle;
    };
    struct Frame {
        std::shared_ptr<const sf::Texture> texture;
        sf::IntRect rectangle;
    };

    /// Compose all animation pages from decoded pixels without a graphics
    /// context.
    static std::shared_ptr<AutoTileAtlas> compose(const sf::Image& image,
                                                  int cellSize);
    /// Opt a loader-owned, immutable texture into sharing. The returned handle
    /// owns its atlases.
    static std::shared_ptr<sf::Texture> manage(
        std::shared_ptr<sf::Texture> source,
        std::shared_ptr<AutoTileAtlas> composed = {});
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
    std::size_t pendingPixelBytes() const;
    Layout layout(int mask, int animationFrame) const;
    /// Upload or render at most one page and return whether all pages are
    /// ready.
    bool prepareNextPage();
    const Frame& frame(int mask, int animationFrame);

private:
    class Impl;
    explicit AutoTileAtlas(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

}  // namespace ludork::engine

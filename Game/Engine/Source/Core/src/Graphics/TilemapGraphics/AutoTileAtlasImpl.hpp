#pragma once

#include <Graphics/AutoTileAtlas.hpp>
#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/Graphics/Vertex.hpp>

#include <array>
#include <atomic>
#include <map>
#include <mutex>
#include <span>
#include <unordered_map>
#include <vector>

namespace sf {
class Shader;
}

namespace ludork::engine {

class AutoTileAtlas::Impl {
public:
    struct Patterns {
        std::vector<std::array<int, 4>> cells;
        std::array<int, 256> index{};
    };

    struct ManagedSource {
        std::shared_ptr<sf::Texture> source;
        std::map<std::pair<int, int>, std::shared_ptr<AutoTileAtlas>> atlases;
    };

    struct Registry {
        std::mutex mutex;
        std::unordered_map<const sf::Texture*, std::weak_ptr<ManagedSource>>
            sources;
        std::size_t insertions = 0;
    };

    Impl(sf::Vector2u sourceSize, int cellSize, int frameCount, bool managed);
    static const Patterns& patterns();
    static Registry& registry();
    int pagePatternCount(int page) const;
    sf::Vector2u pageSize(int page) const;
    sf::IntRect patternRectangle(int index) const;
    template <typename Function>
    void forEachQuadrant(int page, Function&& visit) const;
    void composePage(const sf::Image& image, int page);
    std::shared_ptr<const sf::Texture> snapshotSource();
    std::shared_ptr<const sf::Texture> renderPixels(
        sf::Vector2u size, std::span<const sf::Vertex> vertices);
    void buildPage(int page);

    std::shared_ptr<const sf::Texture> source;
    std::shared_ptr<sf::Shader> srgbShader;
    const int cellSize;
    const int frameCount;
    const bool managed;
    int columns = 0;
    int pageCapacity = 0;
    int pagesPerFrame = 0;
    int pageCount = 0;
    std::vector<sf::Image> pixels;
    std::size_t pixelBytes = 0;
    std::vector<Frame> frames;
    std::mutex prepareMutex;
    std::vector<std::atomic<bool>> prepared;
    std::atomic<int> nextPage{0};
};

}  // namespace ludork::engine

#include <Graphics/AutoTileAtlas.hpp>
#include <CoreShared/AutoTileAtlasShader.hpp>
#include "AutoTileAtlasImpl.hpp"
#include "ChunkBuilder.hpp"
#include "Pattern.hpp"

#include <SFML/Graphics/RenderTexture.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace ludork::engine {

AutoTileAtlas::Impl::Registry& AutoTileAtlas::Impl::registry() {
    static Registry registry;
    return registry;
}

std::shared_ptr<sf::Texture> AutoTileAtlas::manage(
    std::shared_ptr<sf::Texture> source) {
    if (!source) {
        return nullptr;
    }
    auto& registry = Impl::registry();
    const std::lock_guard lock(registry.mutex);
    if (auto cached = registry.sources.find(source.get());
        cached != registry.sources.end()) {
        if (auto entry = cached->second.lock()) {
            return {std::move(entry), source.get()};
        }
    }
    if (++registry.insertions == 64) {
        std::erase_if(registry.sources, [](const auto& entry) {
            return entry.second.expired();
        });
        registry.insertions = 0;
    }
    auto entry = std::make_shared<Impl::ManagedSource>();
    entry->source = std::move(source);
    sf::Texture* texture = entry->source.get();
    registry.sources[texture] = entry;
    return {std::move(entry), texture};
}

std::shared_ptr<AutoTileAtlas> AutoTileAtlas::acquire(
    const std::shared_ptr<sf::Texture>& source, int cellSize, int frameCount) {
    if (!source) {
        throw std::invalid_argument("Autotile source texture must not be null");
    }
    frameCount = std::max(1, frameCount);
    auto& registry = Impl::registry();
    const std::lock_guard lock(registry.mutex);
    if (auto cached = registry.sources.find(source.get());
        cached != registry.sources.end()) {
        auto entry = cached->second.lock();
        if (entry && !entry.owner_before(source) &&
            !source.owner_before(entry)) {
            const auto key = std::pair{cellSize, frameCount};
            if (const auto found = entry->atlases.find(key);
                found != entry->atlases.end()) {
                return found->second;
            }
            auto atlas = std::shared_ptr<AutoTileAtlas>(
                new AutoTileAtlas(std::make_unique<Impl>(
                    entry->source, cellSize, frameCount, true)));
            entry->atlases.emplace(key, atlas);
            return atlas;
        }
    }
    return std::shared_ptr<AutoTileAtlas>(new AutoTileAtlas(
        std::make_unique<Impl>(source, cellSize, frameCount, false)));
}

AutoTileAtlas::AutoTileAtlas(std::unique_ptr<Impl> impl)
    : impl_(std::move(impl)) {}

AutoTileAtlas::~AutoTileAtlas() = default;

std::vector<std::shared_ptr<AutoTileAtlas>> AutoTileAtlas::forLayer(
    std::size_t poolSize, int cellSize,
    const std::vector<std::shared_ptr<sf::Texture>>& sources,
    const std::vector<int>& frameCounts) {
    struct Snapshot {
        std::shared_ptr<const sf::Texture> texture;
        std::map<int, std::shared_ptr<AutoTileAtlas>> atlases;
    };
    std::unordered_map<const sf::Texture*, Snapshot> snapshots;
    std::vector<std::shared_ptr<AutoTileAtlas>> atlases(poolSize);
    for (std::size_t index = 0; index < std::min(poolSize, sources.size());
         ++index) {
        const auto& source = sources[index];
        if (!source) {
            continue;
        }
        const int count =
            index < frameCounts.size() ? std::max(1, frameCounts[index]) : 1;
        auto atlas = acquire(source, cellSize, count);
        if (!atlas->impl_->managed) {
            auto& snapshot = snapshots[source.get()];
            auto [cached, inserted] =
                snapshot.atlases.try_emplace(count, atlas);
            if (inserted) {
                if (!snapshot.texture) {
                    snapshot.texture = atlas->impl_->snapshotSource();
                }
                atlas->impl_->source = snapshot.texture;
            } else {
                atlas = cached->second;
            }
        }
        atlases[index] = std::move(atlas);
    }
    return atlases;
}

const AutoTileAtlas::Impl::Patterns& AutoTileAtlas::Impl::patterns() {
    static const Patterns result = [] {
        Patterns result;
        for (int mask = 0; mask < 256; ++mask) {
            const auto pattern =
                tilemap_graphics_impl::composeCellPattern(mask);
            const auto found =
                std::find(result.cells.begin(), result.cells.end(), pattern);
            result.index[mask] = static_cast<int>(found - result.cells.begin());
            if (found == result.cells.end()) {
                result.cells.push_back(pattern);
            }
        }
        return result;
    }();
    return result;
}

AutoTileAtlas::Impl::Impl(const std::shared_ptr<sf::Texture>& texture, int cell,
                          int animations, bool isManaged)
    : source(texture),
      cellSize(cell),
      frameCount(animations),
      managed(isManaged) {
    if (cellSize <= 0 || cellSize % 2 != 0) {
        throw std::invalid_argument(
            "Autotile atlas requires a positive even cell size");
    }
    const sf::Vector2u size = source->getSize();
    if (size.x / static_cast<unsigned>(cellSize) / 3 <
            static_cast<unsigned>(frameCount) ||
        size.y / static_cast<unsigned>(cellSize) < 4) {
        throw std::invalid_argument(
            "Autotile source does not contain its declared animation frames");
    }
    const int maxColumns = static_cast<int>(sf::Texture::getMaximumSize() /
                                            static_cast<unsigned>(cellSize));
    if (maxColumns == 0) {
        throw std::runtime_error(
            "Autotile cell exceeds the maximum texture size");
    }
    const int count = static_cast<int>(patterns().cells.size());
    constexpr int MaximumPageSide = 256;
    columns = std::min(
        {maxColumns, std::max(1, MaximumPageSide / cellSize),
         static_cast<int>(std::ceil(std::sqrt(static_cast<double>(count))))});
    pageCapacity = std::min(count, columns * columns);
    pagesPerFrame = (count + pageCapacity - 1) / pageCapacity;
    pageCount = pagesPerFrame * frameCount;
    frames.resize(static_cast<std::size_t>(frameCount) * count);
    prepared = std::vector<std::atomic<bool>>(pageCount);
}

int AutoTileAtlas::Impl::pagePatternCount(int page) const {
    return std::min(pageCapacity, static_cast<int>(patterns().cells.size()) -
                                      (page % pagesPerFrame) * pageCapacity);
}

sf::Vector2u AutoTileAtlas::Impl::pageSize(int page) const {
    const int count = pagePatternCount(page);
    return {static_cast<unsigned>(std::min(count, columns) * cellSize),
            static_cast<unsigned>((count + columns - 1) / columns * cellSize)};
}

std::shared_ptr<const sf::Texture> AutoTileAtlas::Impl::snapshotSource() {
    const auto size = source->getSize();
    const auto positions = tilemap_graphics_impl::rectangleVertices(
        0, 0, static_cast<float>(size.x), static_cast<float>(size.y));
    std::array<sf::Vertex, 6> vertices;
    for (std::size_t i = 0; i < vertices.size(); ++i) {
        vertices[i] = {positions[i], sf::Color::White, positions[i]};
    }
    auto snapshot = renderPixels(size, vertices);
    srgbShader.reset();
    return snapshot;
}

std::shared_ptr<const sf::Texture> AutoTileAtlas::Impl::renderPixels(
    sf::Vector2u size, std::span<const sf::Vertex> vertices) {
    auto target = std::make_shared<sf::RenderTexture>(size);
    target->clear(sf::Color::Transparent);
    sf::RenderStates states(sf::BlendNone);
    states.texture = source.get();
    if (source->isSrgb()) {
        if (!srgbShader) {
            srgbShader = runtime::graphics::ShaderCache::load(
                shaders::autoTileAtlasSrgbProgram());
        }
        states.shader = srgbShader.get();
    }
    target->draw(vertices.data(), vertices.size(), sf::PrimitiveType::Triangles,
                 states);
    target->display();
    return {target, &target->getTexture()};
}

void AutoTileAtlas::Impl::buildPage(int page) {
    const auto& patterns = Impl::patterns().cells;
    const int animation = page / pagesPerFrame;
    const int first = (page % pagesPerFrame) * pageCapacity;
    const int count = pagePatternCount(page);
    const int half = cellSize / 2;
    std::vector<sf::Vertex> vertices;
    vertices.reserve(static_cast<std::size_t>(count) * 24);
    for (int index = 0; index < count; ++index) {
        const int x = index % columns * cellSize;
        const int y = index / columns * cellSize;
        for (int quadrant = 0; quadrant < 4; ++quadrant) {
            const int cell = patterns[first + index][quadrant] - 1;
            const int dx = quadrant % 2 * half;
            const int dy = quadrant / 2 * half;
            const int sx = (animation * 3 + cell % 3) * cellSize + dx;
            const int sy = cell / 3 * cellSize + dy;
            const auto positions = tilemap_graphics_impl::rectangleVertices(
                x + dx, y + dy, x + dx + half, y + dy + half);
            const auto texCoords = tilemap_graphics_impl::rectangleVertices(
                sx, sy, sx + half, sy + half);
            for (std::size_t vertex = 0; vertex < positions.size(); ++vertex) {
                vertices.push_back(
                    {positions[vertex], sf::Color::White, texCoords[vertex]});
            }
        }
    }
    const auto texture = renderPixels(pageSize(page), vertices);
    for (int index = 0; index < count; ++index) {
        frames[animation * patterns.size() + first + index] = {
            texture,
            {{index % columns * cellSize, index / columns * cellSize},
             {cellSize, cellSize}}};
    }
    prepared[page].store(true, std::memory_order_release);
    if (nextPage.load(std::memory_order_relaxed) == page) {
        int next = page + 1;
        while (next < pageCount &&
               prepared[next].load(std::memory_order_relaxed)) {
            ++next;
        }
        if (next == pageCount) {
            source.reset();
            srgbShader.reset();
        }
        nextPage.store(next, std::memory_order_release);
    }
}

bool AutoTileAtlas::isReady() const {
    return impl_->nextPage.load(std::memory_order_acquire) == impl_->pageCount;
}

std::size_t AutoTileAtlas::nextPageBytes() const {
    const int page = impl_->nextPage.load(std::memory_order_acquire);
    if (page == impl_->pageCount) {
        return 0;
    }
    const sf::Vector2u size = impl_->pageSize(page);
    return static_cast<std::size_t>(size.x) * size.y * 4;
}

bool AutoTileAtlas::prepareNextPage() {
    const std::lock_guard lock(impl_->prepareMutex);
    const int page = impl_->nextPage.load(std::memory_order_relaxed);
    if (page == impl_->pageCount) {
        return true;
    }
    impl_->buildPage(page);
    return impl_->nextPage.load(std::memory_order_relaxed) == impl_->pageCount;
}

const AutoTileAtlas::Frame& AutoTileAtlas::frame(int mask, int animationFrame) {
    const int animation = animationFrame % impl_->frameCount;
    const auto& patterns = Impl::patterns();
    const int pattern = patterns.index[mask & 255];
    const auto& result =
        impl_->frames.at(animation * patterns.cells.size() + pattern);
    if (!isReady()) {
        const int page =
            animation * impl_->pagesPerFrame + pattern / impl_->pageCapacity;
        if (!impl_->prepared[page].load(std::memory_order_acquire)) {
            const std::lock_guard lock(impl_->prepareMutex);
            if (!impl_->prepared[page].load(std::memory_order_relaxed)) {
                impl_->buildPage(page);
            }
        }
    }
    return result;
}

}  // namespace ludork::engine

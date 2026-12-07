#include <Graphics/AutoTileAtlas.hpp>
#include <Runtime/Graphics/BuiltinShaders.hpp>
#include <BatchWorkerPool.hpp>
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
    std::shared_ptr<sf::Texture> source,
    std::shared_ptr<AutoTileAtlas> composed) {
    if (!source) {
        return nullptr;
    }
    auto& registry = Impl::registry();
    const std::lock_guard lock(registry.mutex);
    if (++registry.insertions == 64) {
        std::erase_if(registry.sources, [](const auto& entry) {
            return entry.second.expired();
        });
        registry.insertions = 0;
    }
    sf::Texture* texture = source.get();
    auto& cached = registry.sources[texture];
    auto entry = cached.lock();
    if (!entry) {
        entry = std::make_shared<Impl::ManagedSource>();
        entry->source = std::move(source);
        cached = entry;
    }
    if (composed) {
        const auto key =
            std::pair{composed->impl_->cellSize, composed->impl_->frameCount};
        entry->atlases.try_emplace(key, std::move(composed));
    }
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
            auto impl = std::make_unique<Impl>(source->getSize(), cellSize,
                                               frameCount, true);
            impl->source = entry->source;
            auto atlas = std::shared_ptr<AutoTileAtlas>(
                new AutoTileAtlas(std::move(impl)));
            entry->atlases.emplace(key, atlas);
            return atlas;
        }
    }
    auto impl =
        std::make_unique<Impl>(source->getSize(), cellSize, frameCount, false);
    impl->source = source;
    return std::shared_ptr<AutoTileAtlas>(new AutoTileAtlas(std::move(impl)));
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

AutoTileAtlas::Impl::Impl(sf::Vector2u size, int cell, int animations,
                          bool isManaged)
    : cellSize(cell), frameCount(animations), managed(isManaged) {
    if (cellSize <= 0 || cellSize % 2 != 0) {
        throw std::invalid_argument(
            "Autotile atlas requires a positive even cell size");
    }
    if (size.x / static_cast<unsigned>(cellSize) / 3 <
            static_cast<unsigned>(frameCount) ||
        size.y / static_cast<unsigned>(cellSize) < 4) {
        throw std::invalid_argument(
            "Autotile source does not contain its declared animation frames");
    }
    const int count = static_cast<int>(patterns().cells.size());
    constexpr int MaximumPageSide = 256;
    columns = std::min(
        std::max(1, MaximumPageSide / cellSize),
        static_cast<int>(std::ceil(std::sqrt(static_cast<double>(count)))));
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
            using runtime::graphics::BuiltinShaders;
            srgbShader =
                runtime::graphics::ShaderCache::load(BuiltinShaders::program(
                    BuiltinShaders::Kind::AutoTileAtlasSrgb));
        }
        states.shader = srgbShader.get();
    }
    target->draw(vertices.data(), vertices.size(), sf::PrimitiveType::Triangles,
                 states);
    target->display();
    return {target, &target->getTexture()};
}

sf::IntRect AutoTileAtlas::Impl::patternRectangle(int index) const {
    return {{index % columns * cellSize, index / columns * cellSize},
            {cellSize, cellSize}};
}

template <typename Function>
void AutoTileAtlas::Impl::forEachQuadrant(int page, Function&& visit) const {
    const auto& patterns = Impl::patterns().cells;
    const int animation = page / pagesPerFrame;
    const int first = (page % pagesPerFrame) * pageCapacity;
    const int count = pagePatternCount(page);
    const int half = cellSize / 2;
    for (int index = 0; index < count; ++index) {
        const auto origin = patternRectangle(index).position;
        for (int quadrant = 0; quadrant < 4; ++quadrant) {
            const int cell = patterns[first + index][quadrant] - 1;
            const int dx = quadrant % 2 * half;
            const int dy = quadrant / 2 * half;
            const int sx = (animation * 3 + cell % 3) * cellSize + dx;
            const int sy = cell / 3 * cellSize + dy;
            visit(origin + sf::Vector2i(dx, dy),
                  sf::IntRect({sx, sy}, {half, half}));
        }
    }
}

void AutoTileAtlas::Impl::composePage(const sf::Image& image, int page) {
    sf::Image result(pageSize(page), sf::Color::Transparent);
    forEachQuadrant(page, [&](sf::Vector2i destination,
                              sf::IntRect sourceRect) {
        if (!result.copy(image, sf::Vector2u(destination), sourceRect, false)) {
            throw std::runtime_error("Failed to copy autotile quadrant");
        }
    });
    pixels[page] = std::move(result);
}

std::shared_ptr<AutoTileAtlas> AutoTileAtlas::compose(const sf::Image& image,
                                                      int cellSize) {
    const auto size = image.getSize();
    const int frames =
        cellSize > 0
            ? static_cast<int>(size.x / static_cast<unsigned>(cellSize) / 3)
            : 0;
    auto impl =
        std::make_unique<Impl>(size, cellSize, std::max(1, frames), true);
    impl->pixels.resize(impl->pageCount);
    const auto composePage = [&](std::size_t page) {
        impl->composePage(image, static_cast<int>(page));
    };
    ludork::standard::BatchWorkerPool{}.run(impl->pixels.size(), composePage);
    for (const sf::Image& page : impl->pixels) {
        impl->pixelBytes +=
            static_cast<std::size_t>(page.getSize().x) * page.getSize().y * 4;
    }
    return std::shared_ptr<AutoTileAtlas>(new AutoTileAtlas(std::move(impl)));
}

void AutoTileAtlas::Impl::buildPage(int page) {
    std::shared_ptr<const sf::Texture> texture;
    if (!pixels.empty()) {
        const auto size = pixels[page].getSize();
        texture = std::make_shared<sf::Texture>(pixels[page]);
        pixels[page] = {};
        pixelBytes -= static_cast<std::size_t>(size.x) * size.y * 4;
    } else {
        std::vector<sf::Vertex> vertices;
        vertices.reserve(static_cast<std::size_t>(pagePatternCount(page)) * 24);
        forEachQuadrant(page, [&](sf::Vector2i dst, sf::IntRect sourceRect) {
            const auto src = sourceRect.position;
            const auto size = sourceRect.size;
            const auto positions = tilemap_graphics_impl::rectangleVertices(
                dst.x, dst.y, dst.x + size.x, dst.y + size.y);
            const auto coords = tilemap_graphics_impl::rectangleVertices(
                src.x, src.y, src.x + size.x, src.y + size.y);
            for (std::size_t i = 0; i < positions.size(); ++i) {
                vertices.push_back({positions[i], sf::Color::White, coords[i]});
            }
        });
        texture = renderPixels(pageSize(page), vertices);
    }
    const int animation = page / pagesPerFrame;
    const int first = (page % pagesPerFrame) * pageCapacity;
    const int count = pagePatternCount(page);
    for (int index = 0; index < count; ++index) {
        frames[animation * patterns().cells.size() + first + index] = {
            texture, patternRectangle(index)};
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
            pixels.clear();
        }
        nextPage.store(next, std::memory_order_release);
    }
}

bool AutoTileAtlas::isReady() const {
    return impl_->nextPage.load(std::memory_order_acquire) == impl_->pageCount;
}

std::size_t AutoTileAtlas::pendingPixelBytes() const {
    const std::lock_guard lock(impl_->prepareMutex);
    return impl_->pixelBytes;
}

AutoTileAtlas::Layout AutoTileAtlas::layout(int mask,
                                            int animationFrame) const {
    const int pattern = Impl::patterns().index[mask & 255];
    const int page = animationFrame % impl_->frameCount * impl_->pagesPerFrame +
                     pattern / impl_->pageCapacity;
    return {page, impl_->patternRectangle(pattern % impl_->pageCapacity)};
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

#include "MapRendererImpl.hpp"

#include <EngineState.hpp>
#include <Utils/Render.hpp>

#include <algorithm>
#include <cmath>
#include <tuple>

void MapRenderer::Impl::updateReflectionLayers(const Scene& scene) {
    constexpr float cell = static_cast<float>(EngineState::CellSize);
    bool changed = false;
    for (auto& [_, layer] : reflectionLayers_) {
        layer.used = false;
    }
    for (const auto& region : scene.regions) {
        if (!region.tilemap) {
            continue;
        }
        for (const auto& name : scene.layerOrder) {
            const auto layer = region.tilemap->getLayer(name);
            if (!layer || !layer->getVisible()) {
                continue;
            }
            auto& cached = reflectionLayers_[{layer.get(), region.cellOrigin.x,
                                              region.cellOrigin.y}];
            cached.used = true;
            const auto material = layer->getLayerMaterial();
            sf::Transform transform;
            transform.translate(sf::Vector2f(region.cellOrigin) * cell);
            transform *= layer->getTransform();
            if (!cached.layer.expired() && cached.material == material &&
                cached.transform == transform &&
                cached.geometryRevision == layer->getGeometryRevision()) {
                continue;
            }
            changed = true;
            cached.layer = layer;
            cached.material = material;
            cached.transform = transform;
            cached.geometryRevision = layer->getGeometryRevision();
            cached.strips.clear();
            for (const auto& segment :
                 layer->reflectionSegments(material.get())) {
                const sf::FloatRect bounds = transform.transformRect(
                    {{segment.x * cell, segment.top * cell},
                     {cell, (segment.bottom - segment.top) * cell}});
                cached.strips.push_back({segment, bounds, 0.f});
            }
        }
    }
    const auto removed = std::erase_if(reflectionLayers_, [](const auto& item) {
        return !item.second.used;
    });
    if (!changed && !removed) {
        return;
    }

    std::map<std::tuple<std::string, bool, float, float>,
             std::vector<ReflectionStrip*>>
        columns;
    for (auto& [_, cached] : reflectionLayers_) {
        const auto& name = cached.layer.lock()->getName();
        for (auto& strip : cached.strips) {
            columns[{name, strip.cells.upwards, strip.bounds.position.x,
                     strip.bounds.size.x}]
                .push_back(&strip);
        }
    }
    for (auto& [_, column] : columns) {
        std::sort(column.begin(), column.end(),
                  [](const auto* a, const auto* b) {
                      return a->bounds.position.y < b->bounds.position.y;
                  });
        auto first = column.begin();
        while (first != column.end()) {
            const float top = (*first)->bounds.position.y;
            float bottom = top + (*first)->bounds.size.y;
            auto last = first + 1;
            while (last != column.end() &&
                   (*last)->bounds.position.y <= bottom) {
                bottom = std::max(bottom, (*last)->bounds.position.y +
                                              (*last)->bounds.size.y);
                ++last;
            }
            const float axis = (*first)->cells.upwards ? bottom : top;
            for (; first != last; ++first) {
                (*first)->axis = axis;
            }
        }
    }
}

TileLayerGraphics::ReflectionLookup MapRenderer::Impl::reflectionLookup(
    const TileLayer& layer, sf::Vector2i origin,
    const ReflectionKey* capture) const {
    if (capture && layer.maximumMaterialOffset() == sf::Vector2f{}) {
        return {};
    }
    const auto found = reflectionLayers_.find({&layer, origin.x, origin.y});
    if (found == reflectionLayers_.end() || found->second.strips.empty()) {
        return {};
    }
    return [this, capture, &strips = found->second.strips](
               sf::Vector2i pos, bool upwards) -> const ReflectionPages* {
        const auto strip = std::upper_bound(
            strips.begin(), strips.end(), std::tie(pos.x, upwards, pos.y),
            [](const auto& key, const ReflectionStrip& entry) {
                const auto& cells = entry.cells;
                return key < std::tie(cells.x, cells.upwards, cells.bottom);
            });
        if (strip == strips.end() || strip->cells.x != pos.x ||
            strip->cells.upwards != upwards || strip->cells.top > pos.y) {
            return nullptr;
        }
        const ReflectionKey key{strip->cells.upwards, strip->axis};
        if (capture && *capture != key) {
            return nullptr;
        }
        const auto plane = reflectionPlanes_.find(key);
        return plane == reflectionPlanes_.end() ? nullptr
                                                : &plane->second.pages;
    };
}

void MapRenderer::Impl::captureReflections(const Scene& scene, const View& view,
                                           const Options& options) {
    updateReflectionLayers(scene);
    reflectionPlanes_.clear();
    const auto camera = nativeView(view);
    const sf::FloatRect visible =
        camera.getInverseTransform().transformRect({{-1.f, -1.f}, {2.f, 2.f}});
    const auto request =
        [&](ReflectionKey key,
            const sf::FloatRect& bounds) -> const ReflectionPages* {
        const auto clipped = visible.findIntersection(bounds);
        if (!clipped || !intersectsCamera(bounds, camera.getTransform())) {
            return nullptr;
        }
        auto& plane = reflectionPlanes_[key];
        auto& area = plane.bounds;
        if (area.size.x == 0) {
            area = *clipped;
        } else {
            const auto first =
                sf::Vector2f(std::min(area.position.x, clipped->position.x),
                             std::min(area.position.y, clipped->position.y));
            const auto a = area.position + area.size;
            const auto b = clipped->position + clipped->size;
            area = {
                first,
                sf::Vector2f(std::max(a.x, b.x), std::max(a.y, b.y)) - first};
        }
        return &plane.pages;
    };
    for (auto& entry : preparedSprites_) {
        if (entry.inView && entry.analysis.mayReflect &&
            entry.sprite->presentationOpacity > 0.f && entry.sprite->colour.a) {
            entry.reflections = request(entry.plane(), entry.worldBounds);
        }
    }
    for (const auto& [_, cached] : reflectionLayers_) {
        if (cached.strips.empty()) {
            continue;
        }
        const auto offset = cached.layer.lock()->maximumMaterialOffset();
        const auto margin =
            cached.transform.transformRect({-offset, 2.f * offset}).size * 0.5f;
        const auto local = cached.transform.getInverse().transformRect(
            {visible.position - margin, visible.size + 2.f * margin});
        constexpr float cell = static_cast<float>(EngineState::CellSize);
        const auto first = std::lower_bound(
            cached.strips.begin(), cached.strips.end(), local.position.x,
            [](const ReflectionStrip& strip, float left) {
                return (strip.cells.x + 1) * cell <= left;
            });
        for (auto it = first;
             it != cached.strips.end() &&
             it->cells.x * cell < local.position.x + local.size.x;
             ++it) {
            if (it->cells.bottom * cell <= local.position.y ||
                it->cells.top * cell >= local.position.y + local.size.y) {
                continue;
            }
            request(
                {it->cells.upwards, it->axis},
                {it->bounds.position - margin, it->bounds.size + 2.f * margin});
        }
    }
    if (reflectionPlanes_.empty()) {
        return;
    }
    const auto scale =
        sf::Vector2f(view.pixelSize).componentWiseDiv(view.worldRect.size);
    const unsigned int limit = std::min(2048u, sf::Texture::getMaximumSize());
    std::size_t next = 0;
    materialPass_ = ludork::engine::materials::MaterialCompiler::Pass::Source;
    for (auto& [key, plane] : reflectionPlanes_) {
        const float axis = key.axis;
        const auto start = plane.bounds.position.componentWiseMul(scale);
        const auto end =
            (plane.bounds.position + plane.bounds.size).componentWiseMul(scale);
        const sf::Vector2f origin{std::floor(start.x), std::floor(start.y)};
        const auto extent = [&](float length) {
            return std::max(1u, static_cast<unsigned int>(
                                    std::ceil(length / 16.f))) *
                   16u;
        };
        const sf::Vector2u pixels{extent(end.x - origin.x),
                                  extent(end.y - origin.y)};
        for (unsigned int y = 0; y < pixels.y; y += limit) {
            for (unsigned int x = 0; x < pixels.x; x += limit) {
                const sf::Vector2u size{std::min(limit, pixels.x - x),
                                        std::min(limit, pixels.y - y)};
                const sf::Vector2u pixelOrigin{x, y};
                const auto minimum = (origin + sf::Vector2f(pixelOrigin))
                                         .componentWiseDiv(scale);
                const auto maximum = (origin + sf::Vector2f(pixelOrigin + size))
                                         .componentWiseDiv(scale);
                const auto extentWorld = maximum - minimum;
                if (next == reflectionTargets_.size()) {
                    reflectionTargets_.emplace_back();
                }
                auto& page = reflectionTargets_[next++];
                auto& buffer = target(page.colour, size);
                const auto centre = minimum + extentWorld * .5f;
                buffer.setView(sf::View({centre.x, 2.f * axis - centre.y},
                                        {extentWorld.x, -extentWorld.y}));
                buffer.clear(sf::Color::Transparent);
                drawContent(scene, buffer, canvasRenderStates(), options, {},
                            &key, &page);
                buffer.display();
                plane.pages.push_back(
                    {&buffer.getTexture(), minimum, maximum, axis});
                ++statistics_.reflectionPasses;
            }
        }
    }
    reflectionTargets_.resize(next);
}

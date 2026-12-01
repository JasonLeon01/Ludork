#include "MapRendererImpl.hpp"

#include <EngineState.hpp>

#include <algorithm>
#include <utility>

void MapRenderer::reuseLayerOcclusion(const Tilemap& previous,
                                      const Tilemap& next,
                                      sf::Vector2i cellOrigin) {
    auto& occlusion = impl_->layerOcclusion_;
    for (const std::string& name : next.getLayerNameList()) {
        const auto before = previous.getLayer(name);
        const auto after = next.getLayer(name);
        if (!before || !after || before == after) {
            continue;
        }
        const auto from =
            occlusion.find({before.get(), cellOrigin.x, cellOrigin.y});
        const auto to =
            std::make_tuple(after.get(), cellOrigin.x, cellOrigin.y);
        if (from == occlusion.end() || from->second.layer.expired() ||
            occlusion.contains(to) ||
            !before->hasSameOcclusionResources(*after)) {
            continue;
        }
        // Matching resources give tile and autotile indices the same meaning in
        // both display grids. The next pass can compare their occupied cells.
        auto entry = occlusion.extract(from);
        entry.key() = to;
        entry.mapped().layer = after;
        occlusion.insert(std::move(entry));
    }
}

sf::FloatRect MapRenderer::Impl::LayerOcclusion::worldBounds(
    const sf::IntRect& cells) const {
    const float cell = static_cast<float>(EngineState::CellSize);
    return transform.transformRect(
        {sf::Vector2f(cells.position) * cell - displacement,
         sf::Vector2f(cells.size) * cell + 2.0f * displacement});
}

bool MapRenderer::Impl::StaticLightCache::intersects(
    const sf::FloatRect& bounds) const {
    if (!valid) {
        return false;
    }
    const sf::Vector2f end = bounds.position + bounds.size;
    const sf::Vector2f closest{
        std::clamp(light.position.x, bounds.position.x, end.x),
        std::clamp(light.position.y, bounds.position.y, end.y)};
    // Fine DDA samples a world pixel centre from the nearest mask texel.
    const float radius = light.radius + 1.0f + 1.0f / maskDensity;
    return (light.position - closest).lengthSquared() <= radius * radius;
}

bool MapRenderer::Impl::hasCachedOcclusion(const sf::FloatRect& bounds) const {
    return (transmissionValid_ && transmissionRect_.findIntersection(bounds)) ||
           std::any_of(lightCaches_.begin(), lightCaches_.end(),
                       [&bounds](const StaticLightCache& cache) {
                           return cache.intersects(bounds);
                       });
}

void MapRenderer::Impl::invalidateOcclusion(const sf::FloatRect& bounds) {
    if (transmissionValid_ && transmissionRect_.findIntersection(bounds)) {
        transmissionValid_ = false;
    }
    for (StaticLightCache& cache : lightCaches_) {
        if (cache.intersects(bounds)) {
            cache.valid = false;
        }
    }
}

void MapRenderer::Impl::invalidateArea(
    const LayerOcclusion& layer,
    const TileLayerGraphics::Occlusion::Area& area) {
    if (hasCachedOcclusion(layer.worldBounds(area.bounds))) {
        for (const sf::IntRect& span : area.spans) {
            invalidateOcclusion(layer.worldBounds(span));
        }
    }
}

void MapRenderer::Impl::invalidateLayer(const LayerOcclusion& layer) {
    if (layer.geometry) {
        for (const auto& chunk : layer.geometry->chunks) {
            if (chunk) {
                invalidateArea(layer, {chunk->bounds, chunk->occupied});
            }
        }
    }
}

void MapRenderer::Impl::invalidateChangedCells(
    const LayerOcclusion& layer, const TileLayerGraphics::Occlusion& next) {
    for (std::size_t i = 0; i < next.chunks.size(); ++i) {
        const auto& before = layer.geometry->chunks[i];
        const auto& after = next.chunks[i];
        if (before == after) {
            continue;
        }
        if (!before || !after) {
            const auto& chunk = before ? before : after;
            invalidateArea(layer, {chunk->bounds, chunk->occupied});
            continue;
        }
        const sf::IntRect& bounds = after->bounds;
        if (!hasCachedOcclusion(layer.worldBounds(bounds))) {
            continue;
        }
        for (int y = 0; y < bounds.size.y; ++y) {
            const std::size_t row = static_cast<std::size_t>(y) * bounds.size.x;
            int first = 0;
            for (int x = 0; x <= bounds.size.x; ++x) {
                if (x < bounds.size.x &&
                    before->cells[row + x] != after->cells[row + x]) {
                    continue;
                }
                if (x > first) {
                    invalidateOcclusion(layer.worldBounds(
                        {{bounds.position.x + first, bounds.position.y + y},
                         {x - first, 1}}));
                }
                first = x + 1;
            }
        }
    }
}

void MapRenderer::Impl::updateOcclusion(const Scene& scene, float time) {
    const float cell = static_cast<float>(EngineState::CellSize);
    for (const Region& region : scene.regions) {
        if (!region.tilemap) {
            continue;
        }
        for (const std::string& name : scene.layerOrder) {
            const auto layer = region.tilemap->getLayer(name);
            if (!layer || !layer->getVisible()) {
                continue;
            }
            layer->setAnimationTime(time);
            const auto geometry = layer->getOcclusion();
            const auto material = layer->getLayerMaterial();
            sf::Transform transform;
            transform.translate(sf::Vector2f(region.cellOrigin) * cell);
            transform *= layer->getTransform();
            LayerOcclusion& state = layerOcclusion_[{
                layer.get(), region.cellOrigin.x, region.cellOrigin.y}];
            const auto& frames = layer->getOcclusionFrames();
            if (state.layer.expired() || state.material != material ||
                state.transform != transform ||
                state.revision != region.revision) {
                invalidateLayer(state);
                state.layer = layer;
                state.geometry = geometry;
                state.material = material;
                state.transform = transform;
                state.displacement = layer->maximumMaterialOffset();
                state.revision = region.revision;
                state.frames = frames;
                invalidateLayer(state);
            } else {
                if (state.geometry != geometry) {
                    invalidateChangedCells(state, *geometry);
                    state.geometry = geometry;
                }
                if (occlusionTime_ != time) {
                    for (const auto& area : geometry->timed) {
                        invalidateArea(state, area);
                    }
                }
                for (std::size_t pool = 0; pool < frames.size(); ++pool) {
                    if (state.frames[pool] != frames[pool]) {
                        for (const auto& area : geometry->animated[pool]) {
                            invalidateArea(state, area);
                        }
                        state.frames[pool] = frames[pool];
                    }
                }
            }
            ++state.uses;
        }
    }
    for (auto entry = layerOcclusion_.begin();
         entry != layerOcclusion_.end();) {
        LayerOcclusion& state = entry->second;
        if (state.uses == 0) {
            invalidateLayer(state);
            entry = layerOcclusion_.erase(entry);
        } else {
            if (state.previousUses && state.previousUses != state.uses) {
                invalidateLayer(state);
            }
            state.previousUses = std::exchange(state.uses, 0);
            ++entry;
        }
    }
    occlusionTime_ = time;
}

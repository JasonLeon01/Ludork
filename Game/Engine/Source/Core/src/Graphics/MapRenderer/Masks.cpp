#include "MapRendererImpl.hpp"

#include <EngineState.hpp>
#include <Utils/Render.hpp>

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

void MapRenderer::Impl::drawSpriteMask(const Sprite& sprite,
                                       sf::RenderTarget& target,
                                       bool transmission) {
    if (!sprite.texture || !sprite.visible || !sprite.affectsLighting) {
        return;
    }
    const auto resource =
        sprite.materialResource
            ? sprite.materialResource
            : ludork::engine::materials::MaterialResource::load(
                  sprite.material);
    auto context = materialContext_;
    context.textureSize = sprite.texture->getSize();
    context.textureRect = sprite.textureRect;
    context.worldTransform = sprite.transform;
    context.targetSize = target.getSize();
    context.lighting = false;
    context.reflection = false;
    const auto program = materialPrograms_.bind(
        *resource, sprite.materialParameters, nullptr, {},
        transmission
            ? ludork::engine::materials::MaterialCompiler::Pass::Transmission
            : ludork::engine::materials::MaterialCompiler::Pass::Surface,
        context);
    sf::Sprite drawable(*sprite.texture, sprite.textureRect);
    drawable.setColor(sprite.colour);
    sf::RenderStates states = transmission ? sf::RenderStates(sf::BlendMultiply)
                                           : canvasRenderStates();
    states.shader = program.get();
    states.transform = sprite.transform;
    target.draw(drawable, states);
}

void MapRenderer::Impl::renderMasks(const Scene& scene, const View& view) {
    sf::RenderTexture& surface = target(surface_, view.pixelSize);
    surface.setView(nativeView(view));
    surface.clear(sf::Color::Transparent);
    const std::vector<const Region*> regions = orderedRegions(scene);
    std::set<int> priorities{0};
    for (const Region* region : regions) {
        priorities.insert(region->priority);
    }
    const sf::RenderStates surfaceStates = canvasRenderStates();
    for (const std::string& name : scene.layerOrder) {
        for (const int priority : priorities) {
            for (const Region* region : regions) {
                const std::shared_ptr<TileLayer> layer =
                    region->tilemap->getLayer(name);
                if (region->priority != priority || !layer ||
                    !layer->getVisible()) {
                    continue;
                }
                sf::RenderStates states = surfaceStates;
                states.transform.translate(
                    sf::Vector2f(region->cellOrigin) *
                    static_cast<float>(EngineState::CellSize));
                layer->setAnimationTime(materialContext_.time);
                layer->drawMaterialPass(
                    surface, states, materialPrograms_,
                    ludork::engine::materials::MaterialCompiler::Pass::Surface,
                    materialContext_);
            }
            const ludork::engine::materials::MaterialResource* batchMaterial =
                nullptr;
            const sf::Texture* batchTexture = nullptr;
            spriteBatchVertices_.clear();
            const auto flush = [&]() {
                if (batchMaterial != nullptr && batchTexture != nullptr &&
                    !spriteBatchVertices_.empty()) {
                    flushSpriteBatch(surface, surfaceStates, *batchMaterial,
                                     *batchTexture,
                                     ludork::engine::materials::
                                         MaterialCompiler::Pass::Surface,
                                     materialContext_.time, true);
                }
                batchMaterial = nullptr;
                batchTexture = nullptr;
            };
            for (const PreparedSprite& prepared : preparedSprites_) {
                const Sprite& sprite = *prepared.sprite;
                if (prepared.priority != priority || sprite.layer != name ||
                    !prepared.layerVisible || !sprite.texture ||
                    !sprite.visible || !sprite.affectsLighting) {
                    continue;
                }
                const bool batchable = sprite.materialParameters.empty() &&
                                       prepared.resource != nullptr &&
                                       materialPrograms_.canBatchSprites(
                                           *prepared.resource,
                                           ludork::engine::materials::
                                               MaterialCompiler::Pass::Surface);
                if (batchable) {
                    if (batchMaterial != prepared.resource.get() ||
                        batchTexture != sprite.texture.get()) {
                        flush();
                        batchMaterial = prepared.resource.get();
                        batchTexture = sprite.texture.get();
                    }
                    appendSpriteQuad(spriteBatchVertices_, sprite,
                                     sprite.colour);
                    continue;
                }
                flush();
                drawSpriteMask(sprite, surface, false);
            }
            flush();
        }
    }
    surface.display();
}

void MapRenderer::Impl::renderTransmission(const Scene& scene,
                                           const sf::FloatRect& required,
                                           float density) {
    const float cell = static_cast<float>(EngineState::CellSize);
    const bool covers =
        transmission_ && transmissionDensity_ == density &&
        required.position.x >= transmissionRect_.position.x &&
        required.position.y >= transmissionRect_.position.y &&
        required.position.x + required.size.x <=
            transmissionRect_.position.x + transmissionRect_.size.x &&
        required.position.y + required.size.y <=
            transmissionRect_.position.y + transmissionRect_.size.y;
    if (covers && transmissionValid_) {
        return;
    }
    transmissionValid_ = false;
    sf::FloatRect rect = transmissionRect_;
    sf::Vector2u pixels;
    if (covers) {
        pixels = transmission_->getSize();
    } else {
        const double maximum = sf::Texture::getMaximumSize();
        const auto axis = [cell, density, maximum](float start, float extent) {
            const double first =
                std::floor(static_cast<double>(start) * density);
            const double end =
                std::ceil((static_cast<double>(start) + extent) * density);
            const double padding = std::min(
                std::ceil(static_cast<double>(cell) * density),
                std::max(0.0, std::floor((maximum - (end - first)) * 0.5)));
            return std::pair{static_cast<float>((first - padding) / density),
                             static_cast<unsigned int>(std::clamp(
                                 end - first + padding * 2.0, 1.0, maximum))};
        };
        const auto [left, width] = axis(required.position.x, required.size.x);
        const auto [top, height] = axis(required.position.y, required.size.y);
        pixels = {width, height};
        rect = {{left, top}, sf::Vector2f(pixels) / density};
    }
    const sf::Vector2i origin{
        static_cast<int>(std::floor(rect.position.x / cell)),
        static_cast<int>(std::floor(rect.position.y / cell))};
    const sf::Vector2i end{
        static_cast<int>(std::ceil((rect.position.x + rect.size.x) / cell)),
        static_cast<int>(std::ceil((rect.position.y + rect.size.y) / cell))};
    const sf::Vector2u cells(end - origin);
    sf::RenderTexture& transmission = target(transmission_, pixels);
    transmission.setView(nativeView({rect, sf::degrees(0.0f), pixels}));
    transmission.clear(sf::Color::White);
    prepareOccupancy(cells);
    for (const Region& region : scene.regions) {
        if (!region.tilemap) {
            continue;
        }
        for (const std::string& name : scene.layerOrder) {
            const auto layer = region.tilemap->getLayer(name);
            const auto found = layerOcclusion_.find(
                {layer.get(), region.cellOrigin.x, region.cellOrigin.y});
            if (found == layerOcclusion_.end()) {
                continue;
            }
            const LayerOcclusion& state = found->second;
            bool draws = false;
            for (const auto& chunk : state.geometry->chunks) {
                if (!chunk ||
                    !state.worldBounds(chunk->bounds).findIntersection(rect)) {
                    continue;
                }
                for (const sf::IntRect& span : chunk->occupied) {
                    const auto clipped =
                        state.worldBounds(span).findIntersection(rect);
                    if (clipped) {
                        const sf::Vector2f last =
                            clipped->position + clipped->size;
                        const sf::Vector2i firstCell{
                            static_cast<int>(
                                std::floor(clipped->position.x / cell)),
                            static_cast<int>(
                                std::floor(clipped->position.y / cell))};
                        const sf::Vector2i lastCell{
                            static_cast<int>(std::ceil(last.x / cell)),
                            static_cast<int>(std::ceil(last.y / cell))};
                        fillOccupancy(
                            {firstCell - origin, lastCell - firstCell});
                        draws = true;
                    }
                }
            }
            if (draws) {
                sf::RenderStates states(sf::BlendMultiply);
                states.transform.translate(sf::Vector2f(region.cellOrigin) *
                                           cell);
                auto context = materialContext_;
                context.worldView = rect;
                context.viewRotation = 0.0f;
                layer->drawMaterialPass(
                    transmission, states, materialPrograms_,
                    ludork::engine::materials::MaterialCompiler::Pass::
                        Transmission,
                    context);
            }
        }
    }
    transmission.display();
    const sf::Vector2u packed = occupancyTextureSize(cells);
    if (!occupancy_ || occupancy_->getSize() != packed) {
        occupancy_ = createOccupancyTexture(packed);
    }
    occupancy_->update(occupancyPixels_.data());
    transmissionRect_ = rect;
    transmissionCells_ = {origin, sf::Vector2i(cells)};
    transmissionDensity_ = density;
    transmissionValid_ = true;
}

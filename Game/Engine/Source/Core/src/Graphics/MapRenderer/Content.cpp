#include "MapRendererImpl.hpp"

#include <EngineState.hpp>
#include <Runtime/Graphics/ScopedSceneLighting.hpp>
#include <Utils/Render.hpp>

#include <algorithm>
#include <cmath>
#include <set>

void MapRenderer::Impl::appendSpriteQuad(std::vector<sf::Vertex>& vertices,
                                         const Sprite& sprite, sf::Color tint) {
    const sf::Vector2f texPos(
        static_cast<float>(sprite.textureRect.position.x),
        static_cast<float>(sprite.textureRect.position.y));
    const sf::Vector2f texSize(static_cast<float>(sprite.textureRect.size.x),
                               static_cast<float>(sprite.textureRect.size.y));
    const sf::Vector2f absSize(std::abs(texSize.x), std::abs(texSize.y));
    const sf::Vector2f p0 = sprite.transform.transformPoint({0.0f, 0.0f});
    const sf::Vector2f p1 = sprite.transform.transformPoint({0.0f, absSize.y});
    const sf::Vector2f p2 = sprite.transform.transformPoint({absSize.x, 0.0f});
    const sf::Vector2f p3 = sprite.transform.transformPoint(absSize);
    const sf::Vector2f t0 = texPos;
    const sf::Vector2f t1 = texPos + sf::Vector2f{0.0f, texSize.y};
    const sf::Vector2f t2 = texPos + sf::Vector2f{texSize.x, 0.0f};
    const sf::Vector2f t3 = texPos + texSize;
    vertices.push_back({p0, tint, t0});
    vertices.push_back({p1, tint, t1});
    vertices.push_back({p2, tint, t2});
    vertices.push_back({p2, tint, t2});
    vertices.push_back({p1, tint, t1});
    vertices.push_back({p3, tint, t3});
}

void MapRenderer::Impl::flushSpriteBatch(
    sf::RenderTarget& target, const sf::RenderStates& baseStates,
    const ludork::engine::materials::MaterialResource& resource,
    const sf::Texture& texture,
    ludork::engine::materials::MaterialCompiler::Pass pass, float time,
    bool maskPass) {
    if (spriteBatchVertices_.empty()) {
        return;
    }
    auto context = materialContext_;
    context.time = time;
    context.textureSize = texture.getSize();
    context.textureRect = {{0, 0}, sf::Vector2i(texture.getSize())};
    context.targetSize = target.getSize();
    context.worldTransform = baseStates.transform;
    if (maskPass) {
        context.lighting = false;
        context.reflection = false;
    }
    static const RuntimeData::Map emptyParameters;
    const auto program = materialPrograms_.bind(
        resource, emptyParameters, nullptr, emptyParameters, pass, context);
    sf::RenderStates batchStates = baseStates;
    batchStates.texture = &texture;
    batchStates.coordinateType = sf::CoordinateType::Pixels;
    batchStates.shader = program.get();
    target.draw(spriteBatchVertices_.data(), spriteBatchVertices_.size(),
                sf::PrimitiveType::Triangles, batchStates);
    spriteBatchVertices_.clear();
}

void MapRenderer::Impl::drawSprite(const Sprite& value,
                                   sf::RenderTarget& target,
                                   const sf::RenderStates& states, float time) {
    if (!value.visible || !value.texture || value.presentationOpacity <= 0.0f) {
        return;
    }
    sf::Sprite sprite(*value.texture, value.textureRect);
    sf::Color tint = value.colour;
    tint.a = static_cast<std::uint8_t>(
        std::clamp(tint.a * value.presentationOpacity, 0.0f, 255.0f));
    sprite.setColor(tint);
    sf::RenderStates spriteStates = states;
    spriteStates.transform.combine(value.transform);
    const auto resource =
        value.materialResource
            ? value.materialResource
            : ludork::engine::materials::MaterialResource::load(value.material);
    auto context = materialContext_;
    context.time = time;
    context.textureSize = value.texture->getSize();
    context.textureRect = value.textureRect;
    context.targetSize = target.getSize();
    context.worldTransform = spriteStates.transform;
    const auto program =
        materialPrograms_.bind(*resource, value.materialParameters, nullptr, {},
                               materialPass_, context);
    spriteStates.shader = program.get();
    target.draw(sprite, spriteStates);
}

void MapRenderer::Impl::drawContent(const Scene& scene,
                                    sf::RenderTarget& target,
                                    const sf::RenderStates& states,
                                    const Options& options,
                                    const DrawHooks& hooks) {
    const bool ownsPrepared = !preparedSpritesValid_;
    struct PreparedScope {
        bool active;
        bool& valid;
        ~PreparedScope() {
            if (active) {
                valid = false;
            }
        }
    } preparedScope{ownsPrepared, preparedSpritesValid_};
    if (ownsPrepared) {
        prepareSprites(scene);
    }
    ludork::runtime::graphics::SceneLightingContext lightingContext;
    lightingContext.ambientLight = materialContext_.ambientLight;
    lightingContext.directLight = materialContext_.directLight;
    lightingContext.targetSize = target.getSize();
    lightingContext.worldView = materialContext_.worldView;
    lightingContext.viewRotation = materialContext_.viewRotation;
    lightingContext.enabled = materialContext_.lighting;
    const ludork::runtime::graphics::ScopedSceneLighting lightingScope(
        lightingContext);
    const std::vector<const Region*> regions = orderedRegions(scene);
    std::set<int> priorities{0};
    for (const Region* region : regions) {
        priorities.insert(region->priority);
    }
    const bool hasAnyHooks =
        static_cast<bool>(hooks.beforeSprite || hooks.afterSprite);
    for (const std::string& name : scene.layerOrder) {
        const float opacity =
            options.activeLayer.empty() || options.activeLayer == name
                ? 1.0f
                : std::clamp(options.inactiveLayerOpacity, 0.0f, 1.0f);
        sf::RenderTarget* destination = &target;
        if (opacity < 1.0f) {
            sf::RenderTexture& buffer =
                Impl::target(layerEffect_, target.getSize());
            buffer.setView(target.getView());
            buffer.clear(sf::Color::Transparent);
            destination = &buffer;
        }
        for (const int priority : priorities) {
            for (const Region* region : regions) {
                if (region->priority != priority) {
                    continue;
                }
                const std::shared_ptr<TileLayer> layer =
                    region->tilemap->getLayer(name);
                if (!layer || !layer->getVisible()) {
                    continue;
                }
                layer->setAnimationTime(options.time);
                sf::RenderStates layerStates = states;
                layerStates.transform.translate(
                    sf::Vector2f(region->cellOrigin) *
                    static_cast<float>(EngineState::CellSize));
                layer->drawMaterialPass(*destination, layerStates,
                                        materialPrograms_, materialPass_,
                                        materialContext_);
            }
            const ludork::engine::materials::MaterialResource* batchMaterial =
                nullptr;
            const sf::Texture* batchTexture = nullptr;
            spriteBatchVertices_.clear();
            const auto flush = [&]() {
                if (batchMaterial != nullptr && batchTexture != nullptr &&
                    !spriteBatchVertices_.empty()) {
                    flushSpriteBatch(*destination, states, *batchMaterial,
                                     *batchTexture, materialPass_, options.time,
                                     false);
                }
                batchMaterial = nullptr;
                batchTexture = nullptr;
            };
            for (const PreparedSprite& prepared : preparedSprites_) {
                const Sprite& sprite = *prepared.sprite;
                if (prepared.priority != priority || sprite.layer != name ||
                    !prepared.layerVisible) {
                    continue;
                }
                const bool needsHooks =
                    hasAnyHooks &&
                    (!hooks.hasSpriteHooks || hooks.hasSpriteHooks(sprite.id));
                const bool drawable = sprite.visible &&
                                      sprite.texture != nullptr &&
                                      sprite.presentationOpacity > 0.0f;
                if (!drawable) {
                    if (needsHooks) {
                        flush();
                        if (hooks.beforeSprite) {
                            hooks.beforeSprite(sprite.id, *destination, states);
                        }
                        if (hooks.afterSprite) {
                            hooks.afterSprite(sprite.id, *destination, states);
                        }
                    }
                    continue;
                }
                const bool batchable = !needsHooks &&
                                       sprite.materialParameters.empty() &&
                                       prepared.resource != nullptr &&
                                       materialPrograms_.canBatchSprites(
                                           *prepared.resource, materialPass_);
                if (batchable) {
                    if (batchMaterial != prepared.resource.get() ||
                        batchTexture != sprite.texture.get()) {
                        flush();
                        batchMaterial = prepared.resource.get();
                        batchTexture = sprite.texture.get();
                    }
                    sf::Color tint = sprite.colour;
                    tint.a = static_cast<std::uint8_t>(std::clamp(
                        tint.a * sprite.presentationOpacity, 0.0f, 255.0f));
                    appendSpriteQuad(spriteBatchVertices_, sprite, tint);
                    continue;
                }
                flush();
                if (needsHooks && hooks.beforeSprite) {
                    hooks.beforeSprite(sprite.id, *destination, states);
                }
                drawSprite(sprite, *destination, states, options.time);
                if (needsHooks && hooks.afterSprite) {
                    hooks.afterSprite(sprite.id, *destination, states);
                }
            }
            flush();
        }
        if (hooks.afterLayer) {
            hooks.afterLayer(name, *destination, states);
        }
        if (opacity < 1.0f) {
            layerEffect_->display();
            sf::Sprite image(layerEffect_->getTexture());
            const std::uint8_t alpha =
                static_cast<std::uint8_t>(opacity * 255.0f);
            image.setColor({alpha, alpha, alpha, alpha});
            const sf::View previous = target.getView();
            target.setView(target.getDefaultView());
            target.draw(image, premultipliedRenderStates());
            target.setView(previous);
        }
    }
}

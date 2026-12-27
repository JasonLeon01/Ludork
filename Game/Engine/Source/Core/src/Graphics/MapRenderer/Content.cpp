#include "MapRendererImpl.hpp"

#include <Direction.hpp>
#include <EngineState.hpp>
#include <Graphics/InstancedSpriteBatch.hpp>
#include <Runtime/Graphics/ScopedSceneLighting.hpp>
#include <Utils/Render.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <set>
#include <span>

namespace {

std::optional<int> mirroredCharacterRow(const MapRenderer::Sprite& sprite) {
    constexpr int upRow = static_cast<int>(Direction::UP);
    const auto& rect = sprite.textureRect;
    const int height = rect.size.y;
    if (!sprite.isCharacter || !sprite.texture || height <= 0 ||
        height > std::numeric_limits<int>::max() / upRow ||
        static_cast<unsigned int>(height) >
            sprite.texture->getSize().y / (upRow + 1u)) {
        return std::nullopt;
    }
    const int up = upRow * height;
    if (rect.position.y == 0 || rect.position.y == up) {
        return up - rect.position.y;
    }
    return std::nullopt;
}

}  // namespace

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
    const PreparedSprite& batch,
    ludork::engine::materials::MaterialCompiler::Pass pass, float time) {
    if (spriteBatchVertices_.empty()) {
        return;
    }
    auto context = materialContext_;
    context.time = time;
    context.surfaceProperties = batch.surfaceProperties;
    context.textureSize = batch.sprite->texture->getSize();
    context.textureRect = {{0, 0}, sf::Vector2i(context.textureSize)};
    context.targetSize = target.getSize();
    context.worldTransform = baseStates.transform;
    const auto program = materialPrograms_.bind(
        *batch.resource, batch.parameters, pass, context);
    sf::RenderStates batchStates = baseStates;
    batchStates.texture = batch.sprite->texture.get();
    batchStates.coordinateType = sf::CoordinateType::Pixels;
    batchStates.shader = program.get();
    target.draw(spriteBatchVertices_.data(), spriteBatchVertices_.size(),
                sf::PrimitiveType::Triangles, batchStates);
    spriteBatchVertices_.clear();
}

void MapRenderer::Impl::drawSprite(const Sprite& value,
                                   sf::RenderTarget& target,
                                   const sf::RenderStates& states, float time,
                                   const ReflectionPages* pages) {
    if (!value.visible || !value.texture || value.textureRect.size.x == 0 ||
        value.textureRect.size.y == 0 || value.presentationOpacity <= 0.0f ||
        value.surfaceProperties.opacity <= 0.0f) {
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
    context.surfaceProperties = value.surfaceProperties;
    context.textureSize = value.texture->getSize();
    context.textureRect = value.textureRect;
    context.targetSize = target.getSize();
    context.worldTransform = spriteStates.transform;
    const auto draw = [&] {
        const auto program = materialPrograms_.bind(
            *resource, value.materialParameters, materialPass_, context);
        spriteStates.shader = program.get();
        target.draw(sprite, spriteStates);
    };
    if (!pages) {
        draw();
        return;
    }
    for (const auto& page : *pages) {
        page.bind(context);
        draw();
    }
}

void MapRenderer::Impl::drawInstances(const Sprite& sprite,
                                      sf::RenderTarget& target,
                                      const sf::RenderStates& states,
                                      float time) {
    auto context = materialContext_;
    context.time = time;
    context.surfaceProperties = sprite.surfaceProperties;
    const auto& cover = sprite.instanceCover;
    context.tint = cover ? cover->tint : sprite.colour;
    context.tint.a = static_cast<std::uint8_t>(
        std::clamp(context.tint.a * sprite.presentationOpacity, 0.0f, 255.0f));
    sf::RenderStates instanceStates = states;
    instanceStates.transform.combine(sprite.transform);
    const auto slots = cover ? std::span<const std::size_t>(cover->slots)
                             : std::span<const std::size_t>{};
    sprite.instances->draw(target, instanceStates, materialPrograms_, context,
                           slots, cover ? cover->alpha : 255);
}

void MapRenderer::Impl::drawContent(const Scene& scene,
                                    sf::RenderTarget& target,
                                    const sf::RenderStates& states,
                                    const Options& options,
                                    const DrawHooks& hooks,
                                    const ReflectionKey* capture,
                                    ReflectionTarget* reflectionTarget) {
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
        prepareSprites(
            scene, target.getView().getTransform() * states.transform, hooks);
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
    std::optional<sf::FloatRect> ambientView;
    const auto prepareAmbient = [&](const sf::View& source) {
        const sf::FloatRect projection{source.getCenter(), source.getSize()};
        if (reflectionTarget && !uniformAmbientActive_ &&
            ambientView != projection) {
            setReflectionAmbient(*reflectionTarget, source, scene.ambientLight,
                                 regions);
            ambientView = projection;
        }
    };
    std::set<int> priorities{0};
    for (const Region* region : regions) {
        priorities.insert(region->priority);
    }
    const bool mirror = capture && capture->upwards;
    sf::View reflectedActors;
    if (mirror) {
        const auto& background = target.getView();
        const auto centre = background.getCenter();
        reflectedActors.setCenter({centre.x, 2.f * capture->axis - centre.y});
        reflectedActors.setSize(
            {background.getSize().x, -background.getSize().y});
    }
    std::vector<std::size_t> mirrorSprites;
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
            prepareAmbient(target.getView());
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
                layer->drawMaterialPass(
                    *destination, layerStates, materialPrograms_, materialPass_,
                    materialContext_,
                    ownsPrepared || reflectionPlanes_.empty()
                        ? TileLayerGraphics::ReflectionLookup{}
                        : reflectionLookup(*layer, region->cellOrigin,
                                           capture));
            }
            const auto& indices = spriteIndices(name, priority);
            if (!mirror) {
                drawSprites(indices, *destination, states, options, hooks,
                            capture);
                continue;
            }
            mirrorSprites.clear();
            for (const auto index : indices) {
                const auto& entry = preparedSprites_[index];
                if (!entry.resource ||
                    entry.sprite->presentationOpacity <= 0.f ||
                    entry.bottom() < capture->axis ||
                    (entry.analysis.mayReflect && entry.plane() == *capture)) {
                    continue;
                }
                auto projected = entry.worldBounds;
                projected.position.y += 2.f * (capture->axis - entry.bottom());
                if (intersectsCamera(projected,
                                     reflectedActors.getTransform())) {
                    mirrorSprites.push_back(index);
                }
            }
            if (mirrorSprites.empty()) {
                continue;
            }
            const auto bottom = [&](std::size_t index) {
                return preparedSprites_[index].bottom();
            };
            std::stable_sort(mirrorSprites.begin(), mirrorSprites.end(),
                             [&](std::size_t a, std::size_t b) {
                                 return bottom(a) > bottom(b);
                             });
            const sf::View previous = destination->getView();
            std::span<const std::size_t> remaining(mirrorSprites);
            while (!remaining.empty()) {
                const float feet = bottom(remaining.front());
                std::size_t count = 1;
                while (count < remaining.size() &&
                       bottom(remaining[count]) == feet) {
                    ++count;
                }
                // Shift the view so lighting still samples the original world
                // position.
                sf::View actorView = reflectedActors;
                actorView.move({0.f, 2.f * (feet - capture->axis)});
                destination->setView(actorView);
                prepareAmbient(actorView);
                drawSprites(remaining.first(count), *destination, states,
                            options, hooks, capture);
                remaining = remaining.subspan(count);
            }
            destination->setView(previous);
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

void MapRenderer::Impl::drawSprites(std::span<const std::size_t> indices,
                                    sf::RenderTarget& target,
                                    const sf::RenderStates& states,
                                    const Options& options,
                                    const DrawHooks& hooks,
                                    const ReflectionKey* capture) {
    if (indices.empty()) {
        return;
    }
    const auto clip = target.getView().getTransform() * states.transform;
    const bool hasAnyHooks =
        static_cast<bool>(hooks.beforeSprite || hooks.afterSprite);
    const PreparedSprite* batch = nullptr;
    spriteBatchVertices_.clear();
    const auto flush = [&]() {
        if (batch) {
            flushSpriteBatch(target, states, *batch, materialPass_,
                             options.time);
            batch = nullptr;
        }
    };
    for (const std::size_t index : indices) {
        const PreparedSprite& prepared = preparedSprites_[index];
        const auto* pages = capture ? nullptr : prepared.reflections;
        std::optional<Sprite> reflected;
        if (capture && !capture->upwards &&
            (!prepared.resource ||
             !intersectsCamera(prepared.worldBounds, clip) ||
             (prepared.analysis.mayReflect && prepared.plane() == *capture))) {
            continue;
        }
        if (capture && capture->upwards) {
            if (const auto row = mirroredCharacterRow(*prepared.sprite)) {
                reflected.emplace(*prepared.sprite).textureRect.position.y =
                    *row;
            }
        }
        const Sprite& sprite = reflected ? *reflected : *prepared.sprite;
        const bool needsHooks =
            hasAnyHooks &&
            (!hooks.hasSpriteHooks || hooks.hasSpriteHooks(sprite.id));
        const bool hasOpacity = sprite.presentationOpacity > 0.0f &&
                                sprite.surfaceProperties.opacity > 0.0f;
        const bool drawable = hasOpacity && (capture || prepared.inView);
        const bool instances = hasOpacity && !capture && sprite.instances;
        if (!drawable && !needsHooks && !instances) {
            continue;
        }
        const bool batchable = drawable && !instances && !needsHooks &&
                               !pages && prepared.resource != nullptr &&
                               materialPrograms_.canBatchSprites(
                                   *prepared.resource, materialPass_);
        if (batchable) {
            if (!batch || batch->sprite->texture != sprite.texture ||
                !batch->matchesMaterial(sprite, prepared.resource.get())) {
                flush();
                batch = &prepared;
            }
            sf::Color tint = sprite.colour;
            tint.a = static_cast<std::uint8_t>(
                std::clamp(tint.a * sprite.presentationOpacity, 0.0f, 255.0f));
            appendSpriteQuad(spriteBatchVertices_, sprite, tint);
            continue;
        }
        flush();
        if (needsHooks && hooks.beforeSprite) {
            hooks.beforeSprite(sprite.id, target, states);
        }
        if (drawable) {
            drawSprite(sprite, target, states, options.time, pages);
        }
        if (instances) {
            drawInstances(sprite, target, states, options.time);
        }
        if (needsHooks && hooks.afterSprite) {
            hooks.afterSprite(sprite.id, target, states);
        }
    }
    flush();
}

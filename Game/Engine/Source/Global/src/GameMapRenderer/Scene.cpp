#include "GameMapRendererImpl.hpp"

#include <Fog/FogController.hpp>
#include <Gameplay/Character.hpp>
#include <Gameplay/Components/EmitterComponent.hpp>
#include <Gameplay/Components/InstancedSpriteComponent.hpp>
#include <Emitters/Emitter.hpp>
#include <Panorama/PanoramaController.hpp>
#include <Graphics.hpp>

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <unordered_map>

namespace {

using InstanceCover = MapRenderer::Sprite::InstanceCover;
using InstanceCovers =
    std::unordered_map<const Actor*, std::shared_ptr<InstanceCover>>;

InstanceCovers instanceCovers(GameMapBase& map, const Actor& player,
                              std::uint8_t alpha) {
    InstanceCovers result;
    if (!player.getSpriteTexture()) {
        return result;
    }
    for (const auto& hit :
         map.getInstanceHitsInRect(player.getGlobalBounds())) {
        if (hit.actor.get() == &player || !hit.component) {
            continue;
        }
        const auto slot = hit.component->instanceIndex(hit.instanceId);
        if (!slot) {
            continue;
        }
        auto& cover = result[hit.actor.get()];
        if (!cover) {
            cover = std::make_shared<InstanceCover>();
            cover->alpha = alpha;
        }
        cover->slots.push_back(*slot);
    }
    for (auto& [actor, cover] : result) {
        std::sort(cover->slots.begin(), cover->slots.end());
    }
    return result;
}

}  // namespace

MapRenderer::Sprite GameMapRendererImpl::actorSprite(
    const std::shared_ptr<Actor>& actor, const std::string& layer,
    int alpha) const {
    MapRenderer::Sprite sprite;
    sprite.id = static_cast<std::uint64_t>(
        reinterpret_cast<std::uintptr_t>(actor.get()));
    sprite.layer = layer;
    sprite.texture = actor->getSpriteTexture();
    if (const auto component = actor->getInstancedSpriteComponent()) {
        sprite.instances = component->drawableBatch();
    }
    sprite.textureRect = actor->getTextureRect();
    sprite.isCharacter = ludork::Cast<Character>(actor.get()) != nullptr;
    sprite.transform = actor->getTransform();
    sprite.surfaceProperties = *actor->getSurfaceProperties();
    sprite.material = actor->getMaterial();
    sprite.colour = {255, 255, 255,
                     static_cast<std::uint8_t>(std::clamp(alpha, 0, 255))};
    sprite.materialParameters = actor->getMaterialParameters();
    sprite.materialResource = actor->getMaterialResource();
    return sprite;
}

GameMapRendererImpl::FrameScope::FrameScope(GameMapRendererImpl& renderer)
    : owner(renderer) {
    if (owner.frameActive) {
        throw std::logic_error("Cannot re-enter an active map renderer");
    }
    owner.frameActive = true;
}

GameMapRendererImpl::FrameScope::~FrameScope() {
    owner.sampledCells.clear();
    owner.scene.sprites.clear();
    owner.actorOwners.clear();
    owner.frameActive = false;
}

void GameMapRendererImpl::buildScene(bool applyCover, int materialRevision) {
    // A per-layer script filter can change the map between two queries.
    auto* cells = map.getHideDisconnectedRegions() && !actorVisibilityFilter
                      ? &sampledCells
                      : nullptr;
    prepareVisibleLayers(cells);
    scene.lights.clear();
    scene.ambientLight = sf::Color::White;
    scene.panorama.reset();
    scene.fog = {};
    scene.cellSize = map.getSize();
    scene.layerOrder = layerNames;
    scene.regions = map.getRenderRegions();
    const bool world = !scene.regions.empty();
    if (!world) {
        scene.regions.push_back({"", {}, tilemap});
    }
    spriteHookIds.clear();
    hasActorDistortion = false;
    if (previewSpritesInstalled) {
        refreshPreviewVisibility();
        for (std::size_t index = 0; index < previewSprites.size(); ++index) {
            const PreviewState& entry = previewSprites[index];
            MapRenderer::Sprite sprite;
            sprite.id = index;
            sprite.layer = entry.data.layer;
            sprite.texture = entry.data.texture;
            if (entry.data.instancedSpriteComp) {
                sprite.instances =
                    entry.data.instancedSpriteComp->drawableBatch();
            }
            sprite.textureRect = entry.data.rect;
            sprite.transform = entry.transform;
            sprite.surfaceProperties = entry.data.surfaceProperties;
            sprite.material = entry.data.material;
            sprite.materialParameters = entry.data.materialParameters;
            sprite.materialResource = entry.materialResource;
            sprite.visible = entry.visibleOnMap;
            scene.sprites.push_back(std::move(sprite));
        }
        return;
    }
    const int playerLayer = applyCover && !world ? playerLayerIndex() : -1;
    sf::Vector2i playerPosition;
    if (applyCover && !world &&
        preparePlayerCover(playerLayer, materialRevision, playerPosition,
                           cells)) {
        for (std::size_t index = 0; index < layerNames.size(); ++index) {
            const std::shared_ptr<TileLayer> layer =
                tilemap->getLayer(layerNames[index]);
            if (layer && layer->getVisible()) {
                applyPlayerCover(*layer, static_cast<int>(index), playerLayer,
                                 playerPosition);
            }
        }
    }
    const std::shared_ptr<Actor>& player = map.getPlayerActorForRenderer();
    const ActorDict& actors = map.getMaterialActorsForRenderer();
    std::optional<InstanceCovers> covered;
    for (std::size_t index = 0; index < layerNames.size(); ++index) {
        const std::string& name = layerNames[index];
        const auto found = actors.find(name);
        if (found == actors.end()) {
            continue;
        }
        if (!world) {
            const auto layer = sourceTilemap->getLayer(name);
            if (layer && !layer->getVisible()) {
                continue;
            }
        }
        for (const std::shared_ptr<Actor>& actor : found->second) {
            if (!actor || !map.checkActorVisibility(*actor, cells) ||
                (actorVisibilityFilter &&
                 !actorVisibilityFilter(*actor, name))) {
                continue;
            }
            MapRenderer::Sprite sprite = actorSprite(actor, name, 255);
            if (coverAlpha < 255 && playerLayer >= 0 &&
                static_cast<int>(index) > playerLayer && player &&
                actor != player) {
                const bool coverMain = actor->intersects(*player);
                if (sprite.instances) {
                    if (!covered) {
                        covered = instanceCovers(map, *player, coverAlpha);
                    }
                    const auto entry = covered->find(actor.get());
                    if (entry != covered->end()) {
                        sprite.instanceCover = entry->second;
                    } else if (coverMain) {
                        // Keep an uncovered group independent of the faded
                        // body.
                        sprite.instanceCover =
                            std::make_shared<InstanceCover>();
                    }
                }
                if (coverMain) {
                    sprite.colour.a = coverAlpha;
                }
            }
            const bool hiddenByEffect =
                effectHiddenActors.contains(actor.get());
            if (hiddenByEffect) {
                sprite.presentationOpacity = 0.0f;
            } else if (const auto& emitters = actor->getEmitterComponents();
                       !emitters.empty() || actor->getBillboardComponent()) {
                spriteHookIds.insert(sprite.id);
                if (!hasActorDistortion) {
                    hasActorDistortion = std::any_of(
                        emitters.begin(), emitters.end(),
                        [&actor](const auto& component) {
                            const auto* emitter =
                                component->drawableEmitter(*actor);
                            return emitter && emitter->hasDistortion();
                        });
                }
            }
            actorOwners.emplace(sprite.id, actor);
            if (const auto& light = actor->getLightComponent();
                light && light->lightRadius > 0.0f) {
                const sf::FloatRect bounds = actor->getLocalBounds();
                const sf::Vector2f local =
                    bounds.position + bounds.size * 0.5f + light->lightOffset;
                scene.lights.push_back(
                    {actor->getTransform().transformPoint(local),
                     light->lightColour, light->lightRadius, 1.0f, sprite.id});
            }
            scene.sprites.push_back(std::move(sprite));
        }
    }
}

void GameMapRendererImpl::drawContent(
    sf::RenderTarget& target, const sf::RenderStates& states, bool applyCover,
    float time, int materialRevision,
    const std::function<void(const std::string&, sf::RenderTarget&,
                             const sf::RenderStates&)>& effects) {
    const FrameScope frame{*this};
    buildScene(applyCover, materialRevision);
    MapRenderer::Options options;
    options.time = time;
    renderer.drawContent(scene, target, states, options, drawHooks(effects));
}

MapRenderer::DrawHooks GameMapRendererImpl::drawHooks(
    const std::function<void(const std::string&, sf::RenderTarget&,
                             const sf::RenderStates&)>& effects) {
    MapRenderer::DrawHooks hooks;
    if (!spriteHookIds.empty()) {
        hooks.hasSpriteHooks = [this](std::uint64_t id) {
            return spriteHookIds.contains(id);
        };
        hooks.beforeSprite = [this](std::uint64_t id, sf::RenderTarget& output,
                                    const sf::RenderStates& drawStates) {
            const auto found = actorOwners.find(id);
            if (found != actorOwners.end() &&
                !effectHiddenActors.contains(found->second.get())) {
                found->second->drawEmitter(output, drawStates, true);
            }
        };
        hooks.afterSprite = [this](std::uint64_t id, sf::RenderTarget& output,
                                   const sf::RenderStates& drawStates) {
            const auto found = actorOwners.find(id);
            if (found != actorOwners.end() &&
                !effectHiddenActors.contains(found->second.get())) {
                found->second->drawEmitter(output, drawStates, false);
                found->second->drawBillboard(output, drawStates);
            }
        };
    }
    hooks.afterLayer = effects;
    return hooks;
}

void GameMapRendererImpl::drawActor(sf::RenderTarget& target,
                                    const sf::RenderStates& states,
                                    const std::shared_ptr<Actor>& actor,
                                    int alpha, float time) {
    if (actor && map.isActorVisibleOnMap(*actor)) {
        renderer.drawSprite(actorSprite(actor, "", alpha), target, states,
                            time);
    }
}

MapRenderer::View GameMapRendererImpl::renderView() const {
    if (!camera || !camera->getViewPosition() || !camera->getViewSize() ||
        !camera->getRenderTexture()) {
        throw std::logic_error("Map composition requires a live camera");
    }
    return {{*camera->getViewPosition(), *camera->getViewSize()},
            camera->getViewRotation(),
            camera->getRenderTexture()->getSize()};
}

void GameMapRendererImpl::renderFrame(
    const sf::Color& ambient, float time, bool applyPlayerCover,
    int materialRevision,
    const std::function<void(const std::string&, sf::RenderTarget&,
                             const sf::RenderStates&)>& effects,
    const std::function<void()>& overlays) {
    const FrameScope frame{*this};
    buildScene(applyPlayerCover, materialRevision);
    scene.ambientLight = ambient;
    scene.panorama = PanoramaController::getTexture();
    if (fogController) {
        fogController->applyToScene(scene);
    }
    MapRenderer::Options options;
    options.lighting = MapRenderer::LightingMode::Lit;
    options.time = time;
    options.lightingScale = Graphics::getLightingRenderScale();
    const MapRenderer::View view = renderView();
    const auto canvas = camera->getRenderTexture();
    const sf::View saved = canvas->getView();
    const sf::Texture* overlayTexture = nullptr;
    if (overlays) {
        const bool drewOverlay = camera->withLazyRenderTarget(
            [this, &view, &saved]() -> std::shared_ptr<sf::RenderTexture> {
                if (!overlay || overlay->getSize() != view.pixelSize) {
                    overlay =
                        std::make_shared<sf::RenderTexture>(view.pixelSize);
                }
                overlay->setView(saved);
                overlay->clear(sf::Color::Transparent);
                return overlay;
            },
            overlays);
        if (drewOverlay && overlay) {
            overlay->display();
            overlayTexture = &overlay->getTexture();
        }
    }
    auto& distortion = camera->beginDistortion(view);
    auto hooks = drawHooks(effects);
    if (hasActorDistortion) {
        hooks.drawDistortion = [this, &distortion](std::uint64_t id,
                                                   const sf::View& world,
                                                   float opacity) {
            const auto found = actorOwners.find(id);
            if (found == actorOwners.end() ||
                effectHiddenActors.contains(found->second.get())) {
                return;
            }
            const auto& actor = *found->second;
            for (const auto& component : actor.getEmitterComponents()) {
                if (auto* emitter = component->drawableEmitter(actor)) {
                    emitter->drawDistortion(
                        distortion, world,
                        opacity * actor.getColor().a / 255.f);
                }
            }
        };
    }
    renderer.renderTo(*canvas, scene, view, options, hooks, overlayTexture);
    canvas->setView(saved);
    sf::View world(view.worldRect);
    world.setRotation(view.rotation);
    map.drawOneShotDistortion(distortion, world);
}

void GameMapRendererImpl::prewarm(const sf::Color& ambient, float time) {
    const FrameScope frame{*this};
    buildScene(false, 0);
    scene.ambientLight = ambient;
    scene.panorama = PanoramaController::getTexture();
    if (fogController) {
        fogController->applyToScene(scene);
    }
    MapRenderer::Options options;
    options.lighting = MapRenderer::LightingMode::Lit;
    options.time = time;
    options.lightingScale = Graphics::getLightingRenderScale();
    renderer.render(scene, renderView(), options);
}

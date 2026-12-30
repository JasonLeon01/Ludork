#include <Direction.hpp>
#include "GameMapBase/ActorRegistryImpl.hpp"
#include "GameMapBase/RegionVisibilityImpl.hpp"
#include "GameMapBase/OccupancyIndexImpl.hpp"
#include "GameMapBase/SparseWorldImpl.hpp"
#include "GameMapBase/GridPointHash.hpp"
#include "GameMapBase/InstanceCells.hpp"
#include <Gameplay/InstanceCollisionProvider.hpp>
#include <Gameplay/InstanceOccupancyProvider.hpp>
#include <Gameplay/InstancedSpriteHit.hpp>
#include <Gameplay/ActorMapService.hpp>
#include <Gameplay/TileLayer.hpp>
#include <Gameplay/Tilemap/Tilemap.hpp>
#include <GameMapBase.hpp>
#include <Utils/Render.hpp>
#include <BatchWorkerPool.hpp>
#include <Camera.hpp>
#include <Cast.hpp>
#include <Graphics.hpp>
#include <FileWorkers.hpp>
#include <Gameplay/ActorRenderCapabilities.hpp>
#include <Emitters/Emitter.hpp>
#include <Emitters/EmitterResource.hpp>
#include <Emitters/EmitterScheduler.hpp>
#include <Runtime/RuntimeObject.hpp>

#include <Gameplay/Actor.hpp>
#include <EngineState.hpp>

#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RenderTexture.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace {

namespace grid = ludork::global::game_map_base_impl;
constexpr float cellSize = static_cast<float>(EngineState::CellSize);

std::vector<std::string> topFirstLayerNames(const Tilemap& tilemap) {
    auto names = tilemap.getLayerNameList();
    std::reverse(names.begin(), names.end());
    return names;
}

std::shared_ptr<Actor> ownerOf(Actor& actor) {
    auto owner = actor.runtimeOwner();
    if (!owner) {
        owner = actor.weak_from_this().lock();
    }
    if (!owner) {
        throw std::logic_error("Sprite instance has no active owner");
    }
    return std::shared_ptr<Actor>(std::move(owner), &actor);
}

void requireFinite(sf::Vector2f point) {
    if (!std::isfinite(point.x) || !std::isfinite(point.y)) {
        throw std::invalid_argument(
            "Sprite instance query coordinates must be finite");
    }
}

sf::Vector2i hitCell(sf::Vector2f point, sf::FloatRect bounds) {
    const auto cells = grid::instanceFootprint(bounds);
    const auto cell = grid::instanceCell(point);
    if (cells == sf::IntRect{}) {
        return cell;
    }
    return {std::clamp(cell.x, cells.position.x,
                       cells.position.x + cells.size.x - 1),
            std::clamp(cell.y, cells.position.y,
                       cells.position.y + cells.size.y - 1)};
}

std::vector<sf::Vector2i> interactionCells(
    const Actor& actor, std::optional<sf::Vector2i> position) {
    std::vector<sf::Vector2i> result;
    if (!actor.isInstanceOnly()) {
        result = position ? actor.getOccupiedMapCellsAtMapPosition(*position)
                          : actor.getOccupiedMapCells();
    }
    const auto& occupancy = actor.instanceOccupancy();
    if (!occupancy) {
        return result;
    }
    std::unordered_set<IntPair, grid::GridPointHash> seen;
    for (const auto cell : result) {
        seen.emplace(cell.x, cell.y);
    }
    const auto delta =
        position ? sf::Vector2f(*position) * cellSize - actor.getPosition()
                 : sf::Vector2f{};
    const auto& transform = actor.getTransform();
    const auto count = occupancy->instanceIds().size();
    seen.reserve(result.size() + count);
    result.reserve(result.size() + count);
    for (std::size_t index = 0; index < count; ++index) {
        auto bounds = occupancy->instanceBoundsAt(index, transform);
        bounds.position += delta;
        grid::forEachCell(grid::instanceFootprint(bounds),
                          [&](sf::Vector2i cell) {
                              if (seen.emplace(cell.x, cell.y).second) {
                                  result.push_back(cell);
                              }
                          });
    }
    return result;
}

void appendContactHit(std::vector<InstancedSpriteHit>& hits, Actor& actor,
                      int id, sf::Vector2i cell, bool blocking) {
    const auto& collision = actor.instanceCollision();
    if (!collision) {
        return;
    }
    const sf::FloatRect tile(sf::Vector2f(cell) * cellSize,
                             {cellSize, cellSize});
    const auto intersection =
        collision->getInstanceBounds(id).findIntersection(tile);
    hits.push_back({ownerOf(actor), collision, id, cell, blocking,
                    intersection.value_or(tile).getCenter()});
}

void appendQueryHit(std::vector<InstancedSpriteHit>& hits, Actor& actor, int id,
                    sf::Vector2f point, sf::FloatRect bounds) {
    if (const auto& collision = actor.instanceCollision()) {
        hits.push_back({ownerOf(actor), collision, id, hitCell(point, bounds),
                        actor.getCollisionEnabled(), point});
    }
}

const AutoTileCell& autoTileCellAt(const AutoTileGrid& grid,
                                   sf::Vector2i cell) {
    static const AutoTileCell empty;
    if (static_cast<std::size_t>(cell.y) >= grid.size() ||
        static_cast<std::size_t>(cell.x) >= grid[cell.y].size()) {
        return empty;
    }
    return grid[cell.y][cell.x];
}

template <typename Handler>
void withInvalidatedOccupancy(bool& dirty, Handler&& handler) {
    struct InvalidateOnExit {
        bool& dirty;
        ~InvalidateOnExit() {
            dirty = true;
        }
    };
    dirty = true;
    const InvalidateOnExit guard{dirty};
    std::forward<Handler>(handler)();
}

bool isEligibleOccupant(Actor* actor, const Actor* excludedActor,
                        const std::unordered_set<Actor*>* descendants) {
    return actor != excludedActor &&
           (descendants == nullptr || !descendants->contains(actor)) &&
           !actor->isDestroyed() && actor->isVisibleInHierarchy();
}

float materialValueToFloat(const std::variant<bool, float>& value) {
    return std::visit(
        [](const auto& item) -> float {
            using Value = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<Value, bool>) {
                return item ? 1.0f : 0.0f;
            } else {
                return item;
            }
        },
        value);
}

}  // namespace

GameMapBase::GameMapBase()
    : regionVisibility_(
          std::make_unique<
              ludork::global::game_map_base_impl::RegionVisibilityImpl>()),
      sparseWorld_(std::make_unique<
                   ludork::global::game_map_base_impl::SparseWorldImpl>()),
      occupancy_(std::make_unique<
                 ludork::global::game_map_base_impl::OccupancyIndexImpl>()),
      actorRegistry_(std::make_unique<
                     ludork::global::game_map_base_impl::ActorRegistryImpl>()) {
}

GameMapBase::~GameMapBase() {
    releaseRenderResources();
}

std::tuple<float, std::vector<AnimationTimeTag>> GameMapBase::playParticleOnce(
    const std::string& particleKey, const sf::Vector2f& worldPosition,
    const std::optional<ludork::runtime::graphics::EmitterParameters>&
        parameters,
    const std::optional<sf::Vector2f>& sourcePosition) {
    if (particleKey.empty()) {
        return {};
    }
    if (!std::isfinite(worldPosition.x) || !std::isfinite(worldPosition.y)) {
        throw std::invalid_argument("Particle world position must be finite");
    }
    EmitterConfiguration configuration =
        ludork::engine::emitters::loadEmitterConfiguration(particleKey);
    float direction = 0;
    if (sourcePosition) {
        const auto delta = worldPosition - *sourcePosition;
        if (!std::isfinite(delta.x) || !std::isfinite(delta.y)) {
            throw std::invalid_argument(
                "Particle attack direction must be finite");
        }
        if (delta != sf::Vector2f{}) {
            direction = delta.angle().asDegrees();
        }
    }
    for (auto& sound : configuration.soundTracks) {
        sound.loopPeriod = 0;
    }
    float duration = 0.0f;
    for (EmitterTrack& track : configuration.tracks) {
        if (track.ribbon &&
            track.ribbon->type ==
                ludork::runtime::graphics::EmitterRibbon::Type::Arc) {
            track.rotationOffset += direction;
        }
        track.loop = false;
        track.prewarm = false;
        if (track.enabled && !track.subEmitter) {
            duration = std::max(duration, track.delay + track.duration);
        }
    }
    auto emitter = std::make_shared<Emitter>();
    emitter->setConfiguration(configuration);
    if (parameters) {
        emitter->setParameters(*parameters);
    }
    if (duration == 0.0f) {
        return {};
    }
    sf::Transform transform;
    transform.translate(worldPosition);
    oneShotParticles_.push_back({emitter, transform});
    return {duration, emitter->getAllTimeTags()};
}

void GameMapBase::drawOneShotDistortion(
    ludork::runtime::graphics::GpuDistortionPass& pass,
    const sf::View& view) const {
    for (const OneShotParticle& particle : oneShotParticles_) {
        particle.emitter->drawDistortion(pass, view);
    }
}

void GameMapBase::_drawOneShotParticles(const Camera& camera) {
    if (oneShotParticles_.empty()) {
        return;
    }
    sf::RenderTexture* canvas = Graphics::getCanvas();
    if (canvas == nullptr) {
        return;
    }
    sf::RenderStates states = canvasRenderStates();
    states.transform = camera.getTransform();
    if (const auto viewport = camera.getViewport()) {
        states.transform.translate(viewport->size * .5f);
        states.transform.rotate(-camera.getViewRotation());
        states.transform.translate(-viewport->getCenter());
    }
    for (const OneShotParticle& particle : oneShotParticles_) {
        particle.emitter->draw(*canvas, states);
    }
}

void GameMapBase::collectEmitters(EmitterScheduler& scheduler) {
    std::erase_if(oneShotParticles_, [](const OneShotParticle& particle) {
        return !particle.emitter->isPlaying();
    });
    for (const OneShotParticle& particle : oneShotParticles_) {
        scheduler.registerEmitter(particle.emitter, particle.transform);
    }
    for (const auto& [_, actors] : actorRegistry_->materialActors()) {
        for (const ActorPtr& actor : actors) {
            if (actor != nullptr) {
                for (const auto& effect :
                     std::as_const(*actor).renderCapabilities().effects) {
                    effect->collect(*actor, scheduler);
                }
            }
        }
    }
}

void GameMapBase::releaseRenderResources() noexcept {
    oneShotParticles_.clear();
    actorRegistry_->releaseRenderResources(*this);
}

void GameMapBase::releaseBillboards() noexcept {
    actorRegistry_->releaseBillboards(*this);
}

void GameMapBase::_updateBillboards(
    float deltaTime, const Camera& camera,
    std::function<bool(Actor&, const std::string&)> layerVisible) {
    const ActorPtr& player = actorRegistry_->playerActor();
    const sf::Transform clipTransform =
        camera.getView().getTransform() * camera.getRenderStates().transform;
    std::unordered_map<Actor*, bool> presentationVisible;
    for (const auto& [layerName, actors] : actorRegistry_->materialActors()) {
        for (const ActorPtr& actor : actors) {
            if (!actor || !std::as_const(*actor).renderCapabilities().overlay) {
                continue;
            }
            bool& visible = presentationVisible[actor.get()];
            visible = visible || (isActorVisibleOnMap(*actor) &&
                                  layerVisible(*actor, layerName) &&
                                  intersectsCamera(actor->getGlobalBounds(),
                                                   clipTransform));
        }
    }
    for (const auto& [actor, visible] : presentationVisible) {
        const auto& overlay =
            std::as_const(*actor).renderCapabilities().overlay;
        const float range = std::max(0.0f, overlay->displayRange());
        bool inRange = false;
        if (player && !player->isDestroyed() && isActorLayerVisible(*player)) {
            const sf::Vector2f distance =
                actor->getPosition() - player->getPosition();
            inRange = distance.lengthSquared() <= range * range;
        }
        overlay->update(*actor, deltaTime, visible, inRange);
    }
}

const ActorDict& GameMapBase::getMaterialActorsForRenderer() const {
    return actorRegistry_->materialActors();
}

std::vector<MapRenderer::Region> GameMapBase::getRenderRegions() const {
    std::vector<MapRenderer::Region> result;
    const auto& regions = sparseWorld_->regions();
    for (std::size_t index = 0; index < regions.size(); ++index) {
        const auto& region = regions[index];
        if (region.tilemap) {
            result.push_back(
                {std::to_string(index), region.rect.position, region.tilemap});
        }
    }
    return result;
}

const ActorPtr& GameMapBase::getPlayerActorForRenderer() const {
    return actorRegistry_->playerActor();
}

void GameMapBase::setTilemap(std::shared_ptr<Tilemap> tilemap) {
    tilemap_ = std::move(tilemap);
    terrainLayerRevision_.reset();
    terrainLayers_.clear();
    visibilityDirty_ = true;
    tilePassableGrid_.clear();
    terrainPassabilityDirty_ = true;
}

std::shared_ptr<sf::Texture> GameMapBase::generateDataFromMap(
    const sf::Vector2u& size,
    const std::vector<std::vector<std::variant<bool, float>>>& materialMap,
    bool smooth) {
    int dataLen = size.x * size.y * 4;
    std::vector<std::uint8_t> pixelData(dataLen);
    for (int y = 0; y < size.y; ++y) {
        for (int x = 0; x < size.x; ++x) {
            int index = (y * size.x + x) * 4;
            pixelData[index] =
                std::uint8_t(materialValueToFloat(materialMap[y][x]) * 255.0f);
            pixelData[index + 1] = pixelData[index];
            pixelData[index + 2] = pixelData[index];
            pixelData[index + 3] = 255;
        }
    }

    sf::Image img(size, pixelData.data());
    std::shared_ptr<sf::Texture> texture = std::make_shared<sf::Texture>();
    if (!texture->loadFromImage(img)) {
        throw std::runtime_error(
            "Failed to load texture from image at method generateDataFromMap");
    }
    texture->setSmooth(smooth);
    return texture;
}

void GameMapBase::syncActorsRef(const ActorDict& actors) {
    actorRegistry_->syncActorsRef(actors, *occupancy_, sparseWorld_->size());
    actorOccupancyDirty_ = false;
}

void GameMapBase::syncMaterialActorsRef(const ActorDict& actors) {
    actorRegistry_->syncMaterialActorsRef(actors, *this);
}

bool GameMapBase::registerLayerActor(ActorPtr actor, const std::string& layer) {
    return actorRegistry_->registerLayerActor(std::move(actor), layer);
}

std::optional<std::string> GameMapBase::getRegisteredActorLayer(
    Actor& actor) const {
    return actorRegistry_->getRegisteredActorLayer(actor);
}

void GameMapBase::beginActorBatch() {
    actorRegistry_->beginActorBatch();
}

void GameMapBase::endActorBatch() {
    actorRegistry_->endActorBatch();
}

void GameMapBase::flushActorChanges() {
    actorRegistry_->flushActorChanges();
}

void GameMapBase::withDeferredActorViewSync(std::function<void()> handler) {
    actorRegistry_->withDeferredActorViewSync([this, &handler]() {
        withInvalidatedOccupancy(actorOccupancyDirty_, handler);
    });
}

void GameMapBase::drainActorLifecycle(
    std::function<void(Actor&)> createHandler) {
    const auto wrapHandler = [this](std::function<void(Actor&)> handler) {
        return [this, handler = std::move(handler)](Actor& actor) {
            withInvalidatedOccupancy(actorOccupancyDirty_, [&]() {
                handler(actor);
            });
        };
    };
    actorRegistry_->drainActorLifecycle(wrapHandler(std::move(createHandler)),
                                        wrapHandler([](Actor& actor) {
                                            actor.attachComponents();
                                        }));
}

std::shared_ptr<GameMapBase> GameMapBase::sharedMapOwner() {
    std::shared_ptr<RuntimeObject> stableOwner = runtimeOwner();
    if (!stableOwner) {
        stableOwner = weak_from_this().lock();
    }
    if (!stableOwner) {
        throw std::logic_error("Game map has no stable shared owner");
    }
    return std::shared_ptr<GameMapBase>(std::move(stableOwner), this);
}

void GameMapBase::syncActorViews(const ActorDict& actors) {
    actorRegistry_->syncActorViews(actors, sharedMapOwner(), *occupancy_,
                                   sparseWorld_->size());
    actorOccupancyDirty_ = false;
}

void GameMapBase::forgetActors(const std::vector<ActorPtr>& actors) {
    actorRegistry_->forgetActors(actors, *this, *occupancy_,
                                 sparseWorld_->size());
}

void GameMapBase::updateActors(float deltaTime) {
    actorRegistry_->updateActors(deltaTime);
}

void GameMapBase::lateUpdateActors(float deltaTime) {
    actorRegistry_->lateUpdateActors(deltaTime);
}

void GameMapBase::fixedUpdateActors(float fixedDelta) {
    actorRegistry_->fixedUpdateActors(fixedDelta);
}

bool GameMapBase::isActorLayerVisible(const Actor& actor) const {
    if (!tilemap_ || sparseWorld_->size()) {
        return true;
    }
    const auto& layers = actorRegistry_->actorLayers();
    const auto found = layers.find(const_cast<Actor*>(&actor));
    if (found == layers.end()) {
        return true;
    }
    const auto layer = tilemap_->getLayer(found->second);
    return !layer || layer->getVisible();
}

void GameMapBase::updateActorList() {
    actorRegistry_->markViewsDirty();
    invalidateActorOccupancyCache();
    actorRegistry_->flushActorChanges();
}

void GameMapBase::destroyActor(Actor& actor) {
    occupancy_->unregisterActorOccupancy(actor, sparseWorld_->size());
    withInvalidatedOccupancy(actorOccupancyDirty_, [&]() {
        actorRegistry_->destroyActor(actor);
    });
}

void GameMapBase::setActorListUpdater(std::function<void()> updater) {
    actorRegistry_->setActorListUpdater(std::move(updater));
}

void GameMapBase::setActorDestroyer(std::function<void(Actor&)> destroyer) {
    actorRegistry_->setActorDestroyer(std::move(destroyer));
}

void GameMapBase::setPlayerActor(ActorPtr actor) {
    actorRegistry_->setPlayerActor(std::move(actor));
}

GameMapBase::PathTransitionQuery GameMapBase::createPathTransitionQuery(
    std::shared_ptr<Actor> actor, const sf::Vector2i& start,
    const sf::Vector2i& goal,
    const std::vector<std::shared_ptr<Actor>>& additionalBlockers,
    const std::vector<std::shared_ptr<Actor>>& instanceBlockers) {
    if (!actor) {
        throw std::invalid_argument("Path transition query requires an actor");
    }
    std::vector<std::string> layerNames;
    const auto size = ensureTerrainPassabilityCache(&layerNames);
    refreshActorOccupancyCache();
    PathBlockers blockers;
    for (const auto& blocker : additionalBlockers) {
        blockers.emplace(blocker.get(), PathBlocker{blocker, false});
    }
    for (const auto& blocker : instanceBlockers) {
        if (blocker && blocker->instanceCollision()) {
            blockers.emplace(blocker.get(), PathBlocker{blocker, true});
        }
    }
    return [map = sharedMapOwner(), actor = std::move(actor), start, goal, size,
            layerNames = std::move(layerNames), blockers = std::move(blockers)](
               int fromX, int fromY, int toX, int toY) {
        return map->transitionPassableForActor({fromX, fromY}, {toX, toY},
                                               start, goal, size, *actor,
                                               layerNames, blockers);
    };
}

bool GameMapBase::transitionPassableForActor(
    const sf::Vector2i& from, const sf::Vector2i& to, const sf::Vector2i& start,
    const sf::Vector2i& goal, const sf::Vector2u& size,
    const Actor& movingActor, const std::vector<std::string>& layerNames,
    const PathBlockers& additionalBlockers) {
    const std::vector<sf::Vector2i> cells =
        getInteractionCells(movingActor, to);
    if (cells.empty()) {
        return passableForActor(to, start, goal, nullptr, layerNames,
                                additionalBlockers) &&
               directionPassableForActor(from, to, cells, movingActor);
    }
    for (const sf::Vector2i& cell : cells) {
        if (cell.x < 0 || cell.y < 0 ||
            static_cast<unsigned int>(cell.x) >= size.x ||
            static_cast<unsigned int>(cell.y) >= size.y ||
            !passableForActor(cell, start, goal, &movingActor, layerNames,
                              additionalBlockers)) {
            return false;
        }
    }
    return directionPassableForActor(from, to, cells, movingActor);
}

bool GameMapBase::directionPassableForActor(
    const sf::Vector2i& fromPosition, const sf::Vector2i& toPosition,
    const std::vector<sf::Vector2i>& toCells, const Actor& movingActor) const {
    const sf::Vector2i delta = toPosition - fromPosition;
    int direction = -1;
    if (delta == sf::Vector2i(0, 1)) {
        direction = static_cast<int>(Direction::DOWN);
    } else if (delta == sf::Vector2i(0, -1)) {
        direction = static_cast<int>(Direction::UP);
    } else if (delta == sf::Vector2i(1, 0)) {
        direction = static_cast<int>(Direction::RIGHT);
    } else if (delta == sf::Vector2i(-1, 0)) {
        direction = static_cast<int>(Direction::LEFT);
    }
    if (direction < 0) {
        return true;
    }
    const std::vector<sf::Vector2i> fromCells =
        getInteractionCells(movingActor, fromPosition);
    std::unordered_set<IntPair,
                       ludork::global::game_map_base_impl::GridPointHash>
        fromCellSet;
    fromCellSet.reserve(fromCells.size());
    for (const sf::Vector2i& cell : fromCells) {
        fromCellSet.emplace(cell.x, cell.y);
    }
    for (const sf::Vector2i& cell : toCells) {
        if (fromCellSet.contains({cell.x, cell.y})) {
            continue;
        }
        const sf::Vector2i previous(cell.x - delta.x, cell.y - delta.y);
        if (!isDirectionPassable(previous, cell, direction)) {
            return false;
        }
    }
    return true;
}

bool GameMapBase::isDirectionPassable(const sf::Vector2i& fromPosition,
                                      const sf::Vector2i& toPosition,
                                      int direction) const {
    if (sparseWorld_->size().has_value()) {
        return sparseWorld_->isSparseWorldDirectionPassable(
            fromPosition, toPosition, direction);
    }
    const int opposite = oppositeDirection(direction);
    bool fromFound = false;
    bool toFound = false;
    for (const auto& state : terrainLayers_) {
        const auto& layer = state.layer;
        if (!state.visible) {
            continue;
        }
        if (!fromFound && layer->get(fromPosition).has_value()) {
            if (!layer->isDirectionPassable(fromPosition, direction)) {
                return false;
            }
            fromFound = true;
        }
        if (!toFound && layer->get(toPosition).has_value()) {
            if (!layer->isDirectionPassable(toPosition, opposite)) {
                return false;
            }
            toFound = true;
        }
        if (fromFound && toFound) {
            break;
        }
    }
    return true;
}

void GameMapBase::configureSparseWorld(
    const sf::Vector2u& size, const std::vector<std::string>& layerOrder,
    const std::vector<sf::IntRect>& regionRects) {
    if (hideDisconnectedRegions_) {
        throw std::invalid_argument(
            "Disconnected-region hiding requires an ordinary tile map");
    }
    sparseWorld_->configureSparseWorld(size, layerOrder, regionRects);
    terrainLayerRevision_.reset();
    resetActorOccupancyCache();
    tilePassableGrid_.clear();
    terrainPassabilityDirty_ = true;
}

void GameMapBase::setSparseWorldRegion(int regionIndex,
                                       std::shared_ptr<Tilemap> tilemap,
                                       bool actorsReady) {
    sparseWorld_->setSparseWorldRegion(regionIndex, std::move(tilemap),
                                       actorsReady);
}

void GameMapBase::setSparseWorldRegionActorsReady(int regionIndex) {
    sparseWorld_->setSparseWorldRegionActorsReady(regionIndex);
}

void GameMapBase::detachSparseWorldRegion(int regionIndex) {
    sparseWorld_->detachSparseWorldRegion(regionIndex);
}

void GameMapBase::setSparseWorldPreparedRect(std::optional<sf::IntRect> rect) {
    sparseWorld_->setSparseWorldPreparedRect(rect);
}

bool GameMapBase::isSparseWorldCellReady(const sf::Vector2i& position) const {
    return sparseWorld_->isSparseWorldCellReady(position);
}

bool GameMapBase::isSparseWorldGameplayPositionReady(
    const sf::Vector2i& position) const {
    return sparseWorld_->isSparseWorldGameplayPositionReady(position);
}

std::optional<int> GameMapBase::getSparseWorldRegionIndexAt(
    const sf::Vector2i& position) const {
    return sparseWorld_->getSparseWorldRegionIndexAt(position);
}

std::optional<sf::Vector2f> GameMapBase::sparseWorldCameraPosition(
    sf::Vector2f target, sf::Vector2f viewSize) const {
    return sparseWorld_->sparseWorldCameraPosition(target, viewSize);
}

void GameMapBase::clearSparseWorld() {
    sparseWorld_->clearSparseWorld();
    terrainLayerRevision_.reset();
    resetActorOccupancyCache();
    tilePassableGrid_.clear();
    terrainPassabilityDirty_ = true;
}

std::size_t GameMapBase::getSparseOccupancyPageCount() const {
    return occupancy_->getSparseOccupancyPageCount();
}

std::vector<std::vector<bool>> GameMapBase::rebuildPassabilityCache(
    const sf::Vector2u& size) {
    if (!sparseWorld_->size()) {
        refreshTerrainLayers(TerrainQuery::LayersOnly);
    }
    rebuildTerrainPassabilityCache(size);
    refreshActorOccupancyCache();
    return tilePassableGrid_;
}

void GameMapBase::rebuildTerrainPassabilityCache(const sf::Vector2u& size) {
    if (sparseWorld_->size().has_value()) {
        tilePassableGrid_.clear();
        terrainPassabilityDirty_ = false;
        return;
    }
    std::vector<std::vector<bool>> tilePassableGrid(size.y);
    const auto computeRows = [&](std::size_t beginY, std::size_t endY) {
        for (std::size_t y = beginY; y < endY; ++y) {
            auto& row = tilePassableGrid[y];
            row.resize(size.x);
            for (unsigned int x = 0; x < size.x; ++x) {
                row[x] = terrainPassableAt(
                    {static_cast<int>(x), static_cast<int>(y)});
            }
        }
    };
    const bool pureNativeLayers =
        std::all_of(terrainLayers_.begin(), terrainLayers_.end(),
                    [](const TerrainLayerState& state) {
                        return !state.visible || state.layer == nullptr ||
                               state.layer->ludorkDynamicTypeKey() ==
                                   ludork::detail::CastTypeKey<TileLayer>();
                    });
    if (pureNativeLayers &&
        static_cast<std::size_t>(size.x) * static_cast<std::size_t>(size.y) >=
            4096U &&
        ludork::standard::fileWorkerCount() > 1) {
        ludork::standard::BatchWorkerPool{}.runRanges(size.y, 16, computeRows);
    } else {
        computeRows(0, size.y);
    }
    tilePassableGrid_ = std::move(tilePassableGrid);
    terrainPassabilityDirty_ = false;
}

void GameMapBase::invalidatePassabilityCache() {
    visibilityDirty_ = true;
    terrainPassabilityDirty_ = true;
}

void GameMapBase::invalidateActorOccupancyCache() {
    actorOccupancyDirty_ = true;
}

sf::Vector2u GameMapBase::getSize() const {
    if (sparseWorld_->size().has_value()) {
        return *sparseWorld_->size();
    }
    return tilemap_ == nullptr ? sf::Vector2u{} : tilemap_->getSize();
}

std::vector<sf::Vector2i> GameMapBase::getInteractionCells(
    const Actor& actor, const sf::Vector2i& position) const {
    return interactionCells(actor, position);
}

std::vector<sf::Vector2i> GameMapBase::currentInteractionCells(
    const Actor& actor) const {
    return interactionCells(actor, std::nullopt);
}

bool GameMapBase::hasInstancedSprites() {
    ensureActorOccupancyCache();
    return occupancy_->hasInstances();
}

bool GameMapBase::hasInstanceAtCell(Actor& actor, const sf::Vector2i& cell) {
    ensureActorOccupancyCache();
    return actor.instanceCollision() &&
           !occupancy_->instancesAtCell(&actor, cell).empty();
}

std::vector<InstancedSpriteHit> GameMapBase::getInstanceCollisions(
    Actor& actor, const sf::Vector2i& position) {
    if (!actor.getCollisionEnabled() || !actor.isVisibleInHierarchy() ||
        !hasInstancedSprites()) {
        return {};
    }
    return instanceContacts(actor, getInteractionCells(actor, position), true);
}

std::vector<InstancedSpriteHit> GameMapBase::getInstanceOverlaps(Actor& actor) {
    if (!actor.isVisibleInHierarchy() || !hasInstancedSprites()) {
        return {};
    }
    return instanceContacts(actor, currentInteractionCells(actor), false);
}

std::vector<InstancedSpriteHit> GameMapBase::getInstanceContactsInRect(
    Actor& actor, const sf::FloatRect& rect, bool blocking) {
    if (!actor.isVisibleInHierarchy() ||
        (blocking && !actor.getCollisionEnabled()) || !hasInstancedSprites()) {
        return {};
    }
    std::vector<sf::Vector2i> cells;
    grid::forEachCell(grid::instanceFootprint(rect, getSize()),
                      [&](sf::Vector2i cell) {
                          cells.push_back(cell);
                      });
    return instanceContacts(actor, cells, blocking);
}

std::vector<InstancedSpriteHit> GameMapBase::instanceContacts(
    Actor& actor, const std::vector<sf::Vector2i>& cells, bool blocking) {
    std::vector<InstancedSpriteHit> result;
    std::unordered_map<Actor*, std::unordered_set<int>> seen;
    for (const auto cell : cells) {
        const auto actors = blocking ? getCollisionAt(cell.x, cell.y, actor)
                                     : getOverlapsAt(cell.x, cell.y, actor);
        for (Actor* other : actors) {
            const auto& ids = occupancy_->instancesAtCell(other, cell);
            for (std::size_t i = 0; i < ids.size(); ++i) {
                const int id = ids[blocking ? ids.size() - 1 - i : i];
                if (seen[other].insert(id).second) {
                    appendContactHit(result, *other, id, cell, blocking);
                }
            }
        }
    }
    return result;
}

void GameMapBase::sortInstanceHits(
    std::vector<InstancedSpriteHit>& hits) const {
    if (hits.size() < 2) {
        return;
    }
    const auto layers = getTopFirstLayerNames();
    std::sort(hits.begin(), hits.end(),
              [&](const InstancedSpriteHit& a, const InstancedSpriteHit& b) {
                  if (a.actor == b.actor) {
                      return a.instanceIndex() > b.instanceIndex();
                  }
                  const int left = getActorLayerIndex(a.actor.get(), layers);
                  const int right = getActorLayerIndex(b.actor.get(), layers);
                  return left != right
                             ? left < right
                             : occupancy_->actorOrder(a.actor.get()) >
                                   occupancy_->actorOrder(b.actor.get());
              });
}

std::vector<InstancedSpriteHit> GameMapBase::getInstanceHitsAt(
    const sf::Vector2i& cell) {
    const auto size = getSize();
    if (cell.x < 0 || cell.y < 0 || static_cast<unsigned>(cell.x) >= size.x ||
        static_cast<unsigned>(cell.y) >= size.y) {
        return getInstanceHitsInRect(
            {sf::Vector2f(cell) * cellSize, {cellSize, cellSize}});
    }
    ensureActorOccupancyCache();
    std::vector<InstancedSpriteHit> result;
    const auto* actors =
        occupancy_->findActorsAtCell(cell.x, cell.y, sparseWorld_->size());
    if (!actors) {
        return result;
    }
    for (Actor* actor : *actors) {
        if (!isActorVisibleOnMap(*actor)) {
            continue;
        }
        for (int id : occupancy_->instancesAtCell(actor, cell)) {
            appendContactHit(result, *actor, id, cell,
                             actor->getCollisionEnabled());
        }
    }
    sortInstanceHits(result);
    return result;
}

std::vector<InstancedSpriteHit> GameMapBase::queryInstances(
    sf::Vector2f minimum, sf::Vector2f maximum,
    const std::function<std::optional<sf::Vector2f>(sf::FloatRect)>&
        intersect) {
    requireFinite(minimum);
    requireFinite(maximum);
    ensureActorOccupancyCache();
    std::vector<InstancedSpriteHit> result;
    occupancy_->visitInstanceCandidates(
        minimum, maximum, sparseWorld_->size(), getSize(), nullptr,
        [&](Actor& actor, int id, const sf::FloatRect& bounds) {
            const auto point = intersect(bounds);
            if (point && isActorVisibleOnMap(actor)) {
                appendQueryHit(result, actor, id, *point, bounds);
            }
        });
    sortInstanceHits(result);
    return result;
}

std::optional<InstancedSpriteHit> GameMapBase::pickInstance(
    const sf::Vector2f& point) {
    auto hits = queryInstances(
        point, point, [&](sf::FloatRect bounds) -> std::optional<sf::Vector2f> {
            if (bounds.contains(point)) {
                return point;
            }
            return std::nullopt;
        });
    if (hits.empty()) {
        return std::nullopt;
    }
    return hits.front();
}

std::vector<InstancedSpriteHit> GameMapBase::getInstanceHitsInRect(
    const sf::FloatRect& rect) {
    requireFinite(rect.position);
    requireFinite(rect.size);
    if (rect.size.x < 0.f || rect.size.y < 0.f) {
        throw std::invalid_argument(
            "Sprite instance query rectangle dimensions must be non-negative");
    }
    if (rect.size.x == 0.f || rect.size.y == 0.f) {
        return {};
    }
    return queryInstances(
        rect.position, rect.position + rect.size,
        [&](sf::FloatRect bounds) -> std::optional<sf::Vector2f> {
            if (const auto contact = rect.findIntersection(bounds)) {
                return contact->getCenter();
            }
            return std::nullopt;
        });
}

std::vector<InstancedSpriteHit> GameMapBase::getInstanceHitsInCircle(
    const sf::Vector2f& center, float radius) {
    if (!std::isfinite(radius) || radius < 0.f) {
        throw std::invalid_argument(
            "Sprite instance query radius must be finite and non-negative");
    }
    const sf::Vector2f extent(radius, radius);
    return queryInstances(
        center - extent, center + extent,
        [&](sf::FloatRect bounds) -> std::optional<sf::Vector2f> {
            const sf::Vector2f nearest(
                std::clamp(center.x, bounds.position.x,
                           bounds.position.x + bounds.size.x),
                std::clamp(center.y, bounds.position.y,
                           bounds.position.y + bounds.size.y));
            if ((nearest - center).lengthSquared() <= radius * radius) {
                return nearest;
            }
            return std::nullopt;
        });
}

std::vector<InstancedSpriteHit> GameMapBase::getInstanceHitsOverlappingActor(
    const Actor& actor) {
    if (actor.isDestroyed() || !actor.isVisibleInHierarchy()) {
        return {};
    }
    ensureActorOccupancyCache();
    std::vector<InstancedSpriteHit> result;
    std::unordered_map<Actor*, std::unordered_set<int>> seen;
    sf::FloatRect source;
    const auto& worldSize = sparseWorld_->size();
    const auto mapSize = getSize();
    const grid::OccupancyIndexImpl::InstanceVisitor visit =
        [&](Actor& target, int id, const sf::FloatRect& bounds) {
            const auto contact = bounds.findIntersection(source);
            if (!contact || !seen[&target].insert(id).second ||
                !isActorVisibleOnMap(target)) {
                return;
            }
            const auto point = contact->getCenter();
            appendQueryHit(result, target, id, point, bounds);
        };
    const auto intersect = [&](const sf::FloatRect& rect) {
        if (rect.size.x <= 0.f || rect.size.y <= 0.f || rect == source) {
            return;
        }
        source = rect;
        occupancy_->visitInstanceCandidates(rect.position,
                                            rect.position + rect.size,
                                            worldSize, mapSize, &actor, visit);
    };
    if (!actor.isInstanceOnly()) {
        intersect(actor.getGlobalBounds());
    }
    if (const auto& occupancy = actor.instanceOccupancy()) {
        const auto& transform = actor.getTransform();
        const auto count = occupancy->instanceIds().size();
        for (std::size_t i = 0; i < count; ++i) {
            intersect(occupancy->instanceBoundsAt(i, transform));
        }
    }
    sortInstanceHits(result);
    return result;
}

std::optional<InstancedSpriteHit> GameMapBase::traceInstanceSegment(
    const sf::Vector2f& start, const sf::Vector2f& end) {
    requireFinite(start);
    requireFinite(end);
    const auto hits = queryInstances(
        {std::min(start.x, end.x), std::min(start.y, end.y)},
        {std::max(start.x, end.x), std::max(start.y, end.y)},
        [&](sf::FloatRect bounds) -> std::optional<sf::Vector2f> {
            if (const auto time =
                    spriteInstanceSegmentHit(start, end, bounds)) {
                return start + (end - start) * *time;
            }
            return std::nullopt;
        });
    if (hits.empty()) {
        return std::nullopt;
    }
    return *std::min_element(
        hits.begin(), hits.end(),
        [&](const InstancedSpriteHit& a, const InstancedSpriteHit& b) {
            return (a.point - start).lengthSquared() <
                   (b.point - start).lengthSquared();
        });
}

bool GameMapBase::isPassable(const Actor& actor,
                             const sf::Vector2i& position) const {
    if (!actor.getCollisionEnabled() || !actor.isVisibleInHierarchy()) {
        return true;
    }
    const sf::Vector2u size = ensureTerrainPassabilityCache();
    const std::vector<sf::Vector2i> occupied =
        getInteractionCells(actor, position);
    GameMapBase* self = const_cast<GameMapBase*>(this);
    for (const sf::Vector2i& cell : occupied) {
        if (cell.x < 0 || cell.y < 0 || cell.x >= static_cast<int>(size.x) ||
            cell.y >= static_cast<int>(size.y)) {
            return false;
        }
        const bool tilePassable =
            sparseWorld_->size().has_value()
                ? sparseWorld_->isSparseWorldTilePassable(cell)
                : tilePassableGrid_[static_cast<std::size_t>(cell.y)]
                                   [static_cast<std::size_t>(cell.x)];
        if (!tilePassable) {
            return false;
        }
    }
    if (!directionPassableForActor(actor.getMapCell(), position, occupied,
                                   actor)) {
        return false;
    }
    for (const sf::Vector2i& cell : occupied) {
        if (!self->getCollisionAt(cell.x, cell.y, const_cast<Actor&>(actor))
                 .empty()) {
            return false;
        }
    }
    return true;
}

std::vector<Actor*> GameMapBase::getCollision(Actor& actor,
                                              const sf::Vector2i& position) {
    if (!actor.getCollisionEnabled() || !actor.isVisibleInHierarchy()) {
        return {};
    }
    ensureActorOccupancyCache();
    std::vector<Actor*> result;
    std::unordered_set<Actor*> seen;
    for (const sf::Vector2i& cell : getInteractionCells(actor, position)) {
        for (Actor* other : getCollisionAt(cell.x, cell.y, actor)) {
            if (seen.insert(other).second) {
                result.push_back(other);
            }
        }
    }
    return result;
}

std::vector<Actor*> GameMapBase::getOverlaps(Actor& actor) {
    if (!actor.isVisibleInHierarchy()) {
        return {};
    }
    ensureActorOccupancyCache();
    std::vector<Actor*> result;
    std::unordered_set<Actor*> seen;
    for (const sf::Vector2i& cell : currentInteractionCells(actor)) {
        for (Actor* other : getOverlapsAt(cell.x, cell.y, actor)) {
            if (seen.insert(other).second) {
                result.push_back(other);
            }
        }
    }
    return result;
}

std::optional<std::string> GameMapBase::getTopMaterial(
    const sf::Vector2i& position) const {
    if (sparseWorld_->size().has_value()) {
        return sparseWorld_->getSparseWorldTopMaterial(position,
                                                       *actorRegistry_);
    }
    for (const std::string& layerName : getTopFirstLayerNames()) {
        const std::shared_ptr<TileLayer> layer = tilemap_->getLayer(layerName);
        if (layer == nullptr || !layer->getVisible()) {
            continue;
        }
        auto actorLayerIt = actorRegistry_->materialActors().find(layerName);
        if (actorLayerIt != actorRegistry_->materialActors().end()) {
            for (const ActorPtr& actor : actorLayerIt->second) {
                if (actor && !actor->isDestroyed() &&
                    actor->isVisibleInHierarchy() &&
                    actor.get() != actorRegistry_->playerActor().get() &&
                    actor->getMapCell() == position) {
                    return actor->getMaterial();
                }
            }
        }
        const std::optional<std::string> material =
            layer->getMaterial(position);
        if (material.has_value()) {
            return material;
        }
    }
    return std::nullopt;
}

std::vector<Actor*> GameMapBase::getActorsAt(int x, int y) {
    ensureActorOccupancyCache();
    const std::vector<Actor*>* actors =
        occupancy_->findActorsAtCell(x, y, sparseWorld_->size());
    if (actors == nullptr) {
        return {};
    }
    std::vector<Actor*> result;
    for (Actor* actor : *actors) {
        if (!actor->isDestroyed() && actor->isVisibleInHierarchy()) {
            result.push_back(actor);
        }
    }
    return result;
}

std::vector<Actor*> GameMapBase::getActorsInRange(int x, int y, int radius) {
    return getActorsInRangeImpl(x, y, radius, nullptr);
}

std::vector<Actor*> GameMapBase::getActorsInRangeExcluding(
    int x, int y, int radius, Actor& excludedActor) {
    return getActorsInRangeImpl(x, y, radius, &excludedActor);
}

std::vector<Actor*> GameMapBase::getActorsInRangeImpl(
    int x, int y, int radius, const Actor* excludedActor) {
    ensureActorOccupancyCache();
    return occupancy_->getActorsInRangeImpl(x, y, radius, excludedActor,
                                            sparseWorld_->size());
}

std::vector<Actor*> GameMapBase::getCollisionAt(int x, int y,
                                                Actor& selfActor) {
    if (!selfActor.getCollisionEnabled() || !selfActor.isVisibleInHierarchy()) {
        return {};
    }
    ensureActorOccupancyCache();
    const std::vector<Actor*>* actorsAtCell =
        occupancy_->findActorsAtCell(x, y, sparseWorld_->size());
    if (actorsAtCell == nullptr) {
        return {};
    }
    const auto layerNames = getTopFirstLayerNames();
    const int topmostLayerIndex =
        getTopmostOccupantLayerIndex(*actorsAtCell, &selfActor, layerNames);
    if (topmostLayerIndex == std::numeric_limits<int>::max()) {
        return {};
    }
    const auto& descendantActors = selfActor.getDescendantActors();
    std::vector<Actor*> result;
    for (auto actorIt = actorsAtCell->rbegin(); actorIt != actorsAtCell->rend();
         ++actorIt) {
        Actor* otherActor = *actorIt;
        if (!isTopmostOccupant(otherActor, &selfActor, &descendantActors,
                               topmostLayerIndex, layerNames)) {
            continue;
        }
        if (!otherActor->getCollisionEnabled()) {
            continue;
        }
        result.push_back(otherActor);
    }
    return result;
}

std::vector<Actor*> GameMapBase::getOverlapsAt(int x, int y, Actor& selfActor) {
    if (!selfActor.isVisibleInHierarchy()) {
        return {};
    }
    ensureActorOccupancyCache();
    const std::vector<Actor*>* actorsAtCell =
        occupancy_->findActorsAtCell(x, y, sparseWorld_->size());
    if (actorsAtCell == nullptr) {
        return {};
    }
    const auto layerNames = getTopFirstLayerNames();
    const int topmostLayerIndex =
        getTopmostOccupantLayerIndex(*actorsAtCell, &selfActor, layerNames);
    if (topmostLayerIndex == std::numeric_limits<int>::max()) {
        return {};
    }
    const auto& descendantActors = selfActor.getDescendantActors();
    std::vector<Actor*> result;
    for (Actor* otherActor : *actorsAtCell) {
        if (!isTopmostOccupant(otherActor, &selfActor, &descendantActors,
                               topmostLayerIndex, layerNames)) {
            continue;
        }
        result.push_back(otherActor);
    }
    return result;
}

bool GameMapBase::passableForActor(const sf::Vector2i& cell,
                                   const sf::Vector2i& start,
                                   const sf::Vector2i& goal,
                                   const Actor* excludedActor,
                                   const std::vector<std::string>& layerNames,
                                   const PathBlockers& additionalBlockers) {
    if (cell == start || cell == goal) {
        return true;
    }
    const std::vector<Actor*>* actorsAtCell =
        occupancy_->findActorsAtCell(cell.x, cell.y, sparseWorld_->size());
    if (actorsAtCell != nullptr) {
        const int topmostLayerIndex = getTopmostOccupantLayerIndex(
            *actorsAtCell, excludedActor, layerNames);
        const std::unordered_set<Actor*>* descendantActors = nullptr;
        if (excludedActor != nullptr) {
            descendantActors = &excludedActor->getDescendantActors();
        }
        if (topmostLayerIndex != std::numeric_limits<int>::max()) {
            for (Actor* actor : *actorsAtCell) {
                if (!isTopmostOccupant(actor, excludedActor, descendantActors,
                                       topmostLayerIndex, layerNames)) {
                    continue;
                }
                const auto extra = additionalBlockers.find(actor);
                if (actor->getCollisionEnabled() ||
                    (extra != additionalBlockers.end() &&
                     (!extra->second.instancesOnly ||
                      !occupancy_->instancesAtCell(actor, cell).empty()))) {
                    return false;
                }
            }
        }
    }
    if (sparseWorld_->size().has_value()) {
        return sparseWorld_->isSparseWorldTilePassable(cell);
    }
    if (cell.y >= 0 &&
        static_cast<std::size_t>(cell.y) < tilePassableGrid_.size()) {
        const auto& row = tilePassableGrid_[cell.y];
        if (cell.x >= 0 && static_cast<std::size_t>(cell.x) < row.size()) {
            return row[cell.x];
        }
    }
    return terrainPassableAt(cell);
}

bool GameMapBase::terrainPassableAt(const sf::Vector2i& position) const {
    for (const auto& state : terrainLayers_) {
        const auto& layer = state.layer;
        if (!state.visible || !layer->hasContent(position)) {
            continue;
        }
        return layer->isPassable(position);
    }
    return true;
}

int GameMapBase::getActorLayerIndex(
    const Actor* actor, const std::vector<std::string>& layerNames) const {
    if (actor == nullptr) {
        return std::numeric_limits<int>::max();
    }
    auto layerIt =
        actorRegistry_->actorLayers().find(const_cast<Actor*>(actor));
    if (layerIt == actorRegistry_->actorLayers().end()) {
        return std::numeric_limits<int>::max();
    }
    const auto layerIndexIt =
        std::find(layerNames.begin(), layerNames.end(), layerIt->second);
    if (layerIndexIt == layerNames.end()) {
        return std::numeric_limits<int>::max();
    }
    return static_cast<int>(layerIndexIt - layerNames.begin());
}

bool GameMapBase::isTopmostOccupant(
    Actor* actor, const Actor* excludedActor,
    const std::unordered_set<Actor*>* descendants, int topmostLayerIndex,
    const std::vector<std::string>& layerNames) const {
    return isEligibleOccupant(actor, excludedActor, descendants) &&
           getActorLayerIndex(actor, layerNames) == topmostLayerIndex;
}

int GameMapBase::getTopmostOccupantLayerIndex(
    const std::vector<Actor*>& actorsAtCell, const Actor* selfActor,
    const std::vector<std::string>& layerNames) const {
    const std::unordered_set<Actor*>* descendantActors = nullptr;
    if (selfActor != nullptr) {
        descendantActors = &selfActor->getDescendantActors();
    }
    int topmostLayerIndex = std::numeric_limits<int>::max();
    for (Actor* actor : actorsAtCell) {
        if (!isEligibleOccupant(actor, selfActor, descendantActors)) {
            continue;
        }
        const int layerIndex = getActorLayerIndex(actor, layerNames);
        if (layerIndex < topmostLayerIndex) {
            topmostLayerIndex = layerIndex;
        }
    }
    return topmostLayerIndex;
}

void GameMapBase::updateActorOccupancy(Actor& actor) {
    ensureActorOccupancyCache();
    occupancy_->updateActorOccupancy(actor, sparseWorld_->size());
}

sf::Vector2u GameMapBase::ensureTerrainPassabilityCache(
    std::vector<std::string>* outTopFirstNames) const {
    if (sparseWorld_->size().has_value()) {
        if (outTopFirstNames) {
            *outTopFirstNames = getTopFirstLayerNames();
        }
        if (terrainPassabilityDirty_) {
            auto* self = const_cast<GameMapBase*>(this);
            self->rebuildTerrainPassabilityCache(*sparseWorld_->size());
        }
        return getSize();
    }
    const auto size =
        refreshTerrainLayers(TerrainQuery::Passability, outTopFirstNames);
    const bool wrongHeight = tilePassableGrid_.size() != size.y;
    const bool wrongWidth = !tilePassableGrid_.empty() &&
                            tilePassableGrid_.front().size() != size.x;
    if (terrainPassabilityDirty_ || wrongHeight || wrongWidth) {
        auto* self = const_cast<GameMapBase*>(this);
        self->rebuildTerrainPassabilityCache(size);
    }
    return size;
}

void GameMapBase::ensureActorOccupancyCache() const {
    if (actorOccupancyDirty_) {
        const_cast<GameMapBase*>(this)->refreshActorOccupancyCache();
    }
}

void GameMapBase::refreshActorOccupancyCache() {
    occupancy_->refreshActors(sparseWorld_->size());
    actorOccupancyDirty_ = false;
}

void GameMapBase::resetActorOccupancyCache() {
    occupancy_->clearActorOccupancy();
    actorRegistry_->syncActorOccupancy(*occupancy_, sparseWorld_->size());
    actorOccupancyDirty_ = false;
}

std::vector<std::string> GameMapBase::getTopFirstLayerNames() const {
    if (sparseWorld_->size().has_value()) {
        std::vector<std::string> layerNames = sparseWorld_->layerOrder();
        std::reverse(layerNames.begin(), layerNames.end());
        return layerNames;
    }
    if (!tilemap_) {
        return {};
    }
    return topFirstLayerNames(*tilemap_);
}

void GameMapBase::setHideDisconnectedRegions(bool enabled) {
    if (enabled && sparseWorld_->size().has_value()) {
        throw std::invalid_argument(
            "Disconnected-region hiding requires an ordinary tile map");
    }
    if (hideDisconnectedRegions_ != enabled) {
        hideDisconnectedRegions_ = enabled;
        visibilityDirty_ = true;
        ++visibilityRevision_;
    }
}

bool GameMapBase::getHideDisconnectedRegions() const {
    return hideDisconnectedRegions_;
}

void GameMapBase::setVisibilityObserver(std::optional<sf::Vector2i> position) {
    visibilityObserver_ = position;
}

sf::Vector2u GameMapBase::refreshTerrainLayers(
    TerrainQuery query, std::vector<std::string>* outTopFirstNames) const {
    // A virtual getter may replace the map. Retry a single handoff, but
    // never let a pair of getters keep switching maps indefinitely.
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (const auto size =
                tryRefreshTerrainLayers(query, outTopFirstNames)) {
            return *size;
        }
    }
    throw std::logic_error(
        "Tilemap changed repeatedly while reading terrain layers");
}

std::optional<sf::Vector2u> GameMapBase::tryRefreshTerrainLayers(
    TerrainQuery query, std::vector<std::string>* outTopFirstNames) const {
    const auto needsSize = [this, query](
                               const std::vector<TerrainLayerState>* pending =
                                   nullptr) {
        return query == TerrainQuery::Passability ||
               (query == TerrainQuery::Visibility && hideDisconnectedRegions_ &&
                (visibilityDirty_ || (pending && *pending != terrainLayers_)));
    };
    if (!tilemap_) {
        if (outTopFirstNames) {
            outTopFirstNames->clear();
        }
        return needsSize() ? getSize() : sf::Vector2u{};
    }
    const auto revision = tilemap_->getTerrainRevision();
    if (terrainLayerRevision_ == revision) {
        if (outTopFirstNames) {
            *outTopFirstNames = topFirstLayerNames(*tilemap_);
        }
        if (!needsSize()) {
            return sf::Vector2u{};
        }
        const auto source = tilemap_;
        const auto size = getSize();
        if (source != tilemap_ || !terrainLayerRevision_) {
            return std::nullopt;
        }
        return size;
    }
    // Keep the source alive until all getters return. Even rebinding the
    // same tilemap clears the previous snapshot during a callback.
    const auto source = tilemap_;
    auto names = topFirstLayerNames(*source);
    if (source != tilemap_) {
        return std::nullopt;
    }
    bool cacheable =
        !sparseWorld_->size() && source->ludorkDynamicTypeKey() ==
                                     ludork::detail::CastTypeKey<Tilemap>();
    std::vector<TerrainLayerState> layers;
    layers.reserve(names.size());
    for (const auto& name : names) {
        const auto layer = source->getLayer(name);
        if (source != tilemap_) {
            return std::nullopt;
        }
        cacheable = cacheable && layer &&
                    layer->ludorkDynamicTypeKey() ==
                        ludork::detail::CastTypeKey<TileLayer>();
        layers.push_back({layer, layer && layer->getVisible(),
                          layer ? layer->getContentRevision() : 0});
        if (source != tilemap_) {
            return std::nullopt;
        }
    }
    const auto size = needsSize(&layers) ? getSize() : sf::Vector2u{};
    if (source != tilemap_) {
        return std::nullopt;
    }
    if (layers != terrainLayers_) {
        terrainLayers_ = std::move(layers);
        terrainPassabilityDirty_ = true;
        visibilityDirty_ = true;
    }
    terrainLayerRevision_ = cacheable ? std::optional{revision} : std::nullopt;
    if (outTopFirstNames) {
        *outTopFirstNames = std::move(names);
    }
    return size;
}

sf::Vector2i GameMapBase::visibilityCell(const Actor& actor,
                                         VisibilityCells* cells) {
    if (!cells) {
        return actor.getMapCell();
    }
    const auto [it, inserted] = cells->try_emplace(&actor);
    if (inserted) {
        it->second = actor.getMapCell();
    }
    return it->second;
}

void GameMapBase::ensureVisibilityCache(VisibilityCells* cells) const {
    const auto size = refreshTerrainLayers(TerrainQuery::Visibility);
    if (visibilityDirty_) {
        if (hideDisconnectedRegions_) {
            auto* self = const_cast<GameMapBase*>(this);
            self->rebuildTerrainPassabilityCache(size);
            const auto sameTiles = [this](sf::Vector2i a, sf::Vector2i b) {
                // Cover copies the whole layer stack. Match both ordinary
                // tiles and autotile assignments, including overlays.
                for (const auto& state : terrainLayers_) {
                    if (!state.visible || !state.layer) {
                        continue;
                    }
                    if (state.layer->get(a) != state.layer->get(b)) {
                        return false;
                    }
                    const auto& grid = state.layer->getAutoTiles();
                    if (grid.empty()) {
                        continue;
                    }
                    if (autoTileCellAt(grid, a) != autoTileCellAt(grid, b)) {
                        return false;
                    }
                }
                return true;
            };
            regionVisibility_->rebuild(tilePassableGrid_, sameTiles);
        }
        visibilityDirty_ = false;
        ++visibilityRevision_;
    }
    if (!hideDisconnectedRegions_) {
        return;
    }
    auto observer = visibilityObserver_;
    if (!observer) {
        const auto& player = getPlayerActorForRenderer();
        if (player && !player->isDestroyed() && isActorLayerVisible(*player)) {
            observer = visibilityCell(*player, cells);
        }
    }
    if (regionVisibility_->setObserver(observer)) {
        ++visibilityRevision_;
    }
}

bool GameMapBase::isCellVisible(const sf::Vector2i& position) const {
    if (!hideDisconnectedRegions_) {
        return true;
    }
    ensureVisibilityCache();
    return regionVisibility_->isCellVisible(position);
}

bool GameMapBase::isActorVisibleOnMap(const Actor& actor) const {
    return checkActorVisibility(actor, nullptr);
}

bool GameMapBase::checkActorVisibility(const Actor& actor,
                                       VisibilityCells* cells) const {
    if (actor.isDestroyed() || !actor.isVisibleInHierarchy()) {
        return false;
    }
    if (!hideDisconnectedRegions_) {
        return true;
    }
    std::shared_ptr<Actor> parent;
    for (const Actor* current = &actor; current != nullptr;
         current = parent.get()) {
        const auto cell = visibilityCell(*current, cells);
        const auto bounds = current->getLocalBounds();
        const auto& transform = current->getTransform();
        const bool visible =
            cells ? isSpriteInVisibleRegion(cell, bounds, transform)
                  : isSpriteVisibleOnMap(cell, bounds, transform);
        if (!visible) {
            return false;
        }
        parent = current->getParent();
    }
    return true;
}

bool GameMapBase::isSpriteVisibleOnMap(const sf::Vector2i& position,
                                       const sf::FloatRect& bounds,
                                       const sf::Transform& transform) const {
    if (!hideDisconnectedRegions_) {
        return true;
    }
    ensureVisibilityCache();
    return isSpriteInVisibleRegion(position, bounds, transform);
}

bool GameMapBase::isSpriteInVisibleRegion(
    const sf::Vector2i& position, const sf::FloatRect& bounds,
    const sf::Transform& transform) const {
    return regionVisibility_->isActorVisible(position, bounds, transform,
                                             EngineState::CellSize);
}

std::size_t GameMapBase::getVisibilityRevision() const {
    ensureVisibilityCache();
    return visibilityRevision_;
}

std::vector<std::vector<sf::Vector2i>> GameMapBase::getDisplayTileSources()
    const {
    ensureVisibilityCache();
    return displayTileSources();
}

std::vector<std::vector<sf::Vector2i>> GameMapBase::displayTileSources() const {
    const sf::Vector2u size = getSize();
    std::vector<std::vector<sf::Vector2i>> sources(
        size.y, std::vector<sf::Vector2i>(size.x));
    const auto computeRows = [&](std::size_t beginY, std::size_t endY) {
        for (std::size_t y = beginY; y < endY; ++y) {
            auto& row = sources[y];
            for (unsigned int x = 0; x < size.x; ++x) {
                const sf::Vector2i position{static_cast<int>(x),
                                            static_cast<int>(y)};
                row[x] = hideDisconnectedRegions_
                             ? regionVisibility_->displaySource(position)
                             : position;
            }
        }
    };
    if (static_cast<std::size_t>(size.x) * static_cast<std::size_t>(size.y) >=
            4096U &&
        ludork::standard::fileWorkerCount() > 1) {
        ludork::standard::BatchWorkerPool{}.runRanges(size.y, 16, computeRows);
    } else {
        computeRows(0, size.y);
    }
    return sources;
}

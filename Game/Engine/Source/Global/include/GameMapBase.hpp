#pragma once

#include <Graphics/MapRenderer.hpp>
#include <Graphics/AnimationTimeTag.hpp>
#include <Gameplay/ActorMapService.hpp>
#include <Gameplay/InstancedSpriteHit.hpp>
#include <Gameplay/TileLayer.hpp>
#include <Gameplay/Tilemap/Tilemap.hpp>

#include <CoreMinimal.hpp>
#include <Gameplay/Actor.hpp>
#include <Light.hpp>
#include <Runtime/Graphics/EmitterParameters.hpp>
#include <optional>
#include <tuple>
#include <unordered_map>

using ActorPtr = std::shared_ptr<Actor>;
using ActorDict = std::unordered_map<std::string, std::vector<ActorPtr>>;
using IntPair = std::pair<int, int>;

class Emitter;
class EmitterScheduler;
class Camera;

namespace ludork::runtime::graphics {
class GpuDistortionPass;
}

namespace ludork::global::game_map_base_impl {
class ActorRegistryImpl;
class OccupancyIndexImpl;
class SparseWorldImpl;
class RegionVisibilityImpl;
}  // namespace ludork::global::game_map_base_impl

////////////////////////////////////////////////////////////
/// \brief Native game map base for material queries and navigation
///
////////////////////////////////////////////////////////////
BIND_CLASS()
class GameMapBase : public ActorMapService {
public:
    LUDORK_CAST_DERIVED(GameMapBase, ActorMapService)

    using PathTransitionQuery = std::function<bool(int, int, int, int)>;

    BIND_INIT()
    GameMapBase();

    ~GameMapBase() override;

    std::optional<sf::Vector2f> sparseWorldCameraPosition(
        sf::Vector2f target, sf::Vector2f viewSize) const;

    void collectEmitters(EmitterScheduler& scheduler);
    void drawOneShotDistortion(
        ludork::runtime::graphics::GpuDistortionPass& pass,
        const sf::View& view) const;
    void releaseRenderResources() noexcept;

    /// Play one cycle at a fixed world position. Return the emission duration
    /// in seconds and the resource's time tags in chronological order.
    BIND_METHOD(metadata_parameters = {particleKey = {enum = "Enums.Particle",
                                                      valueType = "string"}},
                defaults = {nil, nil}, returns = "duration,timeTags")
    std::tuple<float, std::vector<AnimationTimeTag>> playParticleOnce(
        const std::string& particleKey, const sf::Vector2f& worldPosition,
        const std::optional<ludork::runtime::graphics::EmitterParameters>&
            parameters = std::nullopt,
        const std::optional<sf::Vector2f>& sourcePosition = std::nullopt);

    BIND_METHOD(metadata = false)
    void _drawOneShotParticles(const Camera& camera);

    BIND_METHOD(metadata = false)
    void releaseBillboards() noexcept;

    BIND_METHOD(metadata = false)
    void _updateBillboards(
        float deltaTime, const Camera& camera,
        std::function<bool(Actor&, const std::string&)> layerVisible);

    ////////////////////////////////////////////////////////////
    /// \brief Build a greyscale texture from a material map
    ///
    /// - \param size Output texture size
    /// - \param materialMap Material values in range `[0, 1]`
    /// - \param smooth Whether smoothing should be enabled
    ///
    /// - \return Shared texture resource
    ///
    ////////////////////////////////////////////////////////////
    BIND_METHOD()
    std::shared_ptr<sf::Texture> generateDataFromMap(
        const sf::Vector2u& size,
        const std::vector<std::vector<std::variant<bool, float>>>& materialMap,
        bool smooth = false);

    /// Build a synchronous adjacent-cell query using this map's terrain and
    /// occupancy.
    BIND_METHOD(name = "_createPathTransitionQuery", metadata = false)
    PathTransitionQuery createPathTransitionQuery(
        std::shared_ptr<Actor> actor, const sf::Vector2i& start,
        const sf::Vector2i& goal,
        const std::vector<std::shared_ptr<Actor>>& additionalBlockers,
        const std::vector<std::shared_ptr<Actor>>& instanceBlockers);

    ////////////////////////////////////////////////////////////
    /// \brief Recompute tile passability and actor occupancy caches
    ///
    /// - \param size Grid dimensions
    ///
    /// - \return Tile passability grid
    ///
    ////////////////////////////////////////////////////////////
    BIND_METHOD()
    std::vector<std::vector<bool>> rebuildPassabilityCache(
        const sf::Vector2u& size);

    BIND_METHOD(metadata = false)
    void invalidatePassabilityCache();

    BIND_METHOD(name = "_invalidateActorOccupancyCache", metadata = false)
    void invalidateActorOccupancyCache();

    ////////////////////////////////////////////////////////////
    /// \brief Refresh one actor's occupancy without rebuilding tile passability
    ///
    /// Updates an active actor's cached cells only when its footprint changes.
    /// Use this after an actor changes map position or bounds.
    ///
    /// - \param actor Actor whose occupancy should be refreshed
    ///
    ////////////////////////////////////////////////////////////
    BIND_METHOD()
    void updateActorOccupancy(Actor& actor) override;

    BIND_METHOD(metadata = false)
    sf::Vector2u getSize() const override;
    bool isPassable(const Actor& actor,
                    const sf::Vector2i& position) const override;
    std::vector<Actor*> getCollision(Actor& actor,
                                     const sf::Vector2i& position) override;
    std::vector<Actor*> getOverlaps(Actor& actor) override;
    BIND_METHOD(returns = "hits")
    std::vector<InstancedSpriteHit> getInstanceCollisions(
        Actor& actor, const sf::Vector2i& position) override;
    BIND_METHOD(returns = "hits")
    std::vector<InstancedSpriteHit> getInstanceOverlaps(Actor& actor) override;
    BIND_METHOD(Pure = true, returns = "hits")
    std::vector<InstancedSpriteHit> getInstanceHitsAt(const sf::Vector2i& cell);
    BIND_METHOD(Pure = true, returns = "hit")
    std::optional<InstancedSpriteHit> pickInstance(const sf::Vector2f& point);
    BIND_METHOD(Pure = true, returns = "hits")
    std::vector<InstancedSpriteHit> getInstanceHitsInRect(
        const sf::FloatRect& rect);
    BIND_METHOD(Pure = true, returns = "hits")
    std::vector<InstancedSpriteHit> getInstanceHitsInCircle(
        const sf::Vector2f& center, float radius);
    BIND_METHOD(Pure = true, returns = "hits")
    std::vector<InstancedSpriteHit> getInstanceHitsOverlappingActor(
        const Actor& actor);
    BIND_METHOD(Pure = true, returns = "hit")
    std::optional<InstancedSpriteHit> traceInstanceSegment(
        const sf::Vector2f& start, const sf::Vector2f& end);
    BIND_METHOD(metadata = false)
    bool hasInstancedSprites();
    BIND_METHOD(name = "_hasInstanceAtCell", metadata = false)
    bool hasInstanceAtCell(Actor& actor, const sf::Vector2i& cell);
    BIND_METHOD(name = "_getInteractionCells", metadata = false)
    std::vector<sf::Vector2i> getInteractionCells(
        const Actor& actor, const sf::Vector2i& position) const;
    BIND_METHOD(name = "_getInstanceContactsInRect", metadata = false)
    std::vector<InstancedSpriteHit> getInstanceContactsInRect(
        Actor& actor, const sf::FloatRect& rect, bool blocking);
    std::optional<std::string> getTopMaterial(
        const sf::Vector2i& position) const override;
    void updateActorList() override;
    void destroyActor(Actor& actor) override;
    bool isActorLayerVisible(const Actor& actor) const override;

    ////////////////////////////////////////////////////////////
    /// \brief Get actors cached at one map position
    ///
    /// - \param x Tile X coordinate
    /// - \param y Tile Y coordinate
    ///
    /// - \return Actors at the requested position
    ///
    ////////////////////////////////////////////////////////////
    BIND_METHOD()
    std::vector<Actor*> getActorsAt(int x, int y);

    ////////////////////////////////////////////////////////////
    /// \brief Get actors cached inside a square tile range
    ///
    /// - \param x Centre tile X coordinate
    /// - \param y Centre tile Y coordinate
    /// - \param radius Range radius in tiles
    ///
    /// - \return Actors inside the requested range
    ///
    ////////////////////////////////////////////////////////////
    BIND_METHOD()
    std::vector<Actor*> getActorsInRange(int x, int y, int radius);

    BIND_METHOD(metadata = false)
    std::vector<Actor*> getActorsInRangeExcluding(int x, int y, int radius,
                                                  Actor& excludedActor);

    ////////////////////////////////////////////////////////////
    /// \brief Get colliding actors cached at one map position
    ///
    /// - \param x Tile X coordinate
    /// - \param y Tile Y coordinate
    /// - \param selfActor Actor excluded from the result
    ///
    /// - \return Colliding actors on the topmost occupied layer, ordered from
    /// visually topmost to bottommost
    ///
    ////////////////////////////////////////////////////////////
    BIND_METHOD()
    std::vector<Actor*> getCollisionAt(int x, int y, Actor& selfActor);

    ////////////////////////////////////////////////////////////
    /// \brief Get overlapping actors cached at one map position
    ///
    /// - \param x Tile X coordinate
    /// - \param y Tile Y coordinate
    /// - \param selfActor Actor excluded from the result
    ///
    /// - \return Overlapping actors at the requested position
    ///
    ////////////////////////////////////////////////////////////
    BIND_METHOD()
    std::vector<Actor*> getOverlapsAt(int x, int y, Actor& selfActor);

    ////////////////////////////////////////////////////////////
    /// \brief Set the native tilemap used by material and passability queries
    ///
    /// - \param tilemap Tilemap to retain
    ///
    ////////////////////////////////////////////////////////////
    BIND_METHOD()
    void setTilemap(std::shared_ptr<Tilemap> tilemap);

    BIND_METHOD(metadata = false)
    void configureSparseWorld(const sf::Vector2u& size,
                              const std::vector<std::string>& layerOrder,
                              const std::vector<sf::IntRect>& regionRects);

    BIND_METHOD(metadata = false)
    void setSparseWorldRegion(int regionIndex, std::shared_ptr<Tilemap> tilemap,
                              bool actorsReady);

    BIND_METHOD(metadata = false)
    void setSparseWorldRegionActorsReady(int regionIndex);

    BIND_METHOD(metadata = false)
    void detachSparseWorldRegion(int regionIndex);

    BIND_METHOD(metadata = false)
    void setSparseWorldPreparedRect(std::optional<sf::IntRect> rect);

    BIND_METHOD(metadata = false)
    bool isSparseWorldCellReady(const sf::Vector2i& position) const;

    BIND_METHOD(metadata = false)
    bool isSparseWorldGameplayPositionReady(const sf::Vector2i& position) const;

    BIND_METHOD(metadata = false)
    std::optional<int> getSparseWorldRegionIndexAt(
        const sf::Vector2i& position) const;

    BIND_METHOD(metadata = false)
    void clearSparseWorld();

    BIND_METHOD(metadata = false)
    std::size_t getSparseOccupancyPageCount() const;

    ////////////////////////////////////////////////////////////
    /// \brief Synchronise cached actor pointers from typed actor lists
    ///
    /// - \param actors Layer name to actor list mapping
    ///
    ////////////////////////////////////////////////////////////
    BIND_METHOD()
    void syncActorsRef(const ActorDict& actors);

    BIND_METHOD(metadata = false)
    void syncMaterialActorsRef(const ActorDict& actors);

    BIND_METHOD(metadata = false)
    void setActorListUpdater(std::function<void()> updater);

    BIND_METHOD(metadata = false)
    void setActorDestroyer(std::function<void(Actor&)> destroyer);

    BIND_METHOD(metadata = false)
    void setPlayerActor(ActorPtr actor = nullptr);

    BIND_METHOD(name = "_registerLayerActor", metadata = false)
    bool registerLayerActor(ActorPtr actor, const std::string& layer);

    BIND_METHOD(name = "_getRegisteredActorLayer", metadata = false)
    std::optional<std::string> getRegisteredActorLayer(Actor& actor) const;

    BIND_METHOD(metadata = false)
    void beginActorBatch();

    BIND_METHOD(metadata = false)
    void endActorBatch();

    BIND_METHOD(name = "_flushActorChanges", metadata = false)
    void flushActorChanges();

    BIND_METHOD(name = "_withDeferredActorViewSync", metadata = false)
    void withDeferredActorViewSync(std::function<void()> handler);

    BIND_METHOD(name = "_drainActorLifecycle", metadata = false)
    void drainActorLifecycle(std::function<void(Actor&)> createHandler);

    BIND_METHOD(name = "_syncActorViews", metadata = false)
    void syncActorViews(const ActorDict& actors);

    BIND_METHOD(name = "_forgetActors", metadata = false)
    void forgetActors(const std::vector<ActorPtr>& actors);

    BIND_METHOD(name = "_updateActors", metadata = false)
    void updateActors(float deltaTime);

    BIND_METHOD(name = "_lateUpdateActors", metadata = false)
    void lateUpdateActors(float deltaTime);

    BIND_METHOD(name = "_fixedUpdateActors", metadata = false)
    void fixedUpdateActors(float fixedDelta);

    /// \brief Enable tile-only disconnected-region hiding on ordinary maps.
    BIND_METHOD()
    void setHideDisconnectedRegions(bool enabled);

    /// \brief Override the observation cell for previews; nil follows the
    /// player.
    BIND_METHOD(defaults = {nil})
    void setVisibilityObserver(
        std::optional<sf::Vector2i> position = std::nullopt);

    /// \brief Query current map presentation without changing gameplay
    /// visibility.
    BIND_METHOD(Pure = true)
    bool isCellVisible(const sf::Vector2i& position) const;

    /// \brief Include the actor's own visibility and every ancestor's map cell.
    BIND_METHOD(Pure = true)
    bool isActorVisibleOnMap(const Actor& actor) const;

    bool isSpriteVisibleOnMap(const sf::Vector2i& position,
                              const sf::FloatRect& bounds,
                              const sf::Transform& transform) const;

    /// \brief Revision of terrain and the observed connected region, refreshed
    /// on query.
    BIND_METHOD(Pure = true)
    std::size_t getVisibilityRevision() const;

    BIND_METHOD(metadata = false)
    bool getHideDisconnectedRegions() const;
    std::vector<std::vector<sf::Vector2i>> getDisplayTileSources() const;

    const ActorDict& getMaterialActorsForRenderer() const;
    std::vector<MapRenderer::Region> getRenderRegions() const;

    const ActorPtr& getPlayerActorForRenderer() const;

private:
    friend class GameMapRendererImpl;

    using VisibilityCells = std::unordered_map<const Actor*, sf::Vector2i>;
    static sf::Vector2i visibilityCell(const Actor& actor,
                                       VisibilityCells* cells);
    bool checkActorVisibility(const Actor& actor, VisibilityCells* cells) const;
    bool isSpriteInVisibleRegion(const sf::Vector2i& position,
                                 const sf::FloatRect& bounds,
                                 const sf::Transform& transform) const;
    std::vector<std::vector<sf::Vector2i>> displayTileSources() const;

    struct OneShotParticle {
        std::shared_ptr<Emitter> emitter;
        sf::Transform transform;
    };
    std::vector<OneShotParticle> oneShotParticles_;

    struct PathBlocker {
        std::shared_ptr<Actor> actor;
        bool instancesOnly;
    };
    using PathBlockers = std::unordered_map<const Actor*, PathBlocker>;
    std::vector<sf::Vector2i> currentInteractionCells(const Actor& actor) const;
    std::vector<InstancedSpriteHit> instanceContacts(
        Actor& actor, const std::vector<sf::Vector2i>& cells, bool blocking);
    std::vector<InstancedSpriteHit> queryInstances(
        sf::Vector2f minimum, sf::Vector2f maximum,
        const std::function<std::optional<sf::Vector2f>(sf::FloatRect)>&
            intersect);
    void sortInstanceHits(std::vector<InstancedSpriteHit>& hits) const;

    std::shared_ptr<GameMapBase> sharedMapOwner();
    bool passableForActor(const sf::Vector2i& cell, const sf::Vector2i& start,
                          const sf::Vector2i& goal, const Actor* excludedActor,
                          const std::vector<std::string>& layerNames,
                          const PathBlockers& additionalBlockers);

    std::vector<Actor*> getActorsInRangeImpl(int x, int y, int radius,
                                             const Actor* excludedActor);

    bool transitionPassableForActor(const sf::Vector2i& from,
                                    const sf::Vector2i& to,
                                    const sf::Vector2i& start,
                                    const sf::Vector2i& goal,
                                    const sf::Vector2u& size,
                                    const Actor& movingActor,
                                    const std::vector<std::string>& layerNames,
                                    const PathBlockers& additionalBlockers);

    bool directionPassableForActor(const sf::Vector2i& fromPosition,
                                   const sf::Vector2i& toPosition,
                                   const std::vector<sf::Vector2i>& toCells,
                                   const Actor& movingActor) const;

    bool isDirectionPassable(const sf::Vector2i& fromPosition,
                             const sf::Vector2i& toPosition,
                             int direction) const;

    enum class TerrainQuery {
        LayersOnly,
        Passability,
        Visibility
    };

    void rebuildTerrainPassabilityCache(const sf::Vector2u& size);
    sf::Vector2u ensureTerrainPassabilityCache(
        std::vector<std::string>* outTopFirstNames = nullptr) const;
    sf::Vector2u refreshTerrainLayers(
        TerrainQuery query,
        std::vector<std::string>* outTopFirstNames = nullptr) const;
    std::optional<sf::Vector2u> tryRefreshTerrainLayers(
        TerrainQuery query, std::vector<std::string>* outTopFirstNames) const;
    bool terrainPassableAt(const sf::Vector2i& position) const;
    void ensureActorOccupancyCache() const;
    void refreshActorOccupancyCache();
    void resetActorOccupancyCache();

    ////////////////////////////////////////////////////////////
    /// \brief Return layer names in top-first order
    ///
    /// - \return Reversed tilemap layer name list
    ///
    ////////////////////////////////////////////////////////////
    std::vector<std::string> getTopFirstLayerNames() const;

    ////////////////////////////////////////////////////////////
    /// \brief Query dynamic material property at one map position
    ///
    /// - \param pos Tile position
    /// - \param propertyName Material property name
    /// - \param invalidValue Fallback value
    ///
    /// - \return Property value or `invalidValue`
    ///
    ////////////////////////////////////////////////////////////

    ////////////////////////////////////////////////////////////
    /// \brief Resolve an actor's layer index in top-first layer order
    ///
    /// - \param actor Actor to query
    ///
    /// - \return Layer index, or a large value when unknown
    ///
    ////////////////////////////////////////////////////////////
    int getActorLayerIndex(const Actor* actor,
                           const std::vector<std::string>& layerNames) const;

    ////////////////////////////////////////////////////////////
    /// \brief Resolve the topmost occupant layer index at one cell
    ///
    /// - \param actorsAtCell Actors cached at the cell
    /// - \param selfActor Actor excluded from the lookup, or `nullptr` to
    /// consider all occupants
    ///
    /// - \return Topmost layer index, or a large value when empty
    ///
    ////////////////////////////////////////////////////////////
    int getTopmostOccupantLayerIndex(
        const std::vector<Actor*>& actorsAtCell, const Actor* selfActor,
        const std::vector<std::string>& layerNames) const;

    bool isTopmostOccupant(Actor* actor, const Actor* excludedActor,
                           const std::unordered_set<Actor*>* descendants,
                           int topmostLayerIndex,
                           const std::vector<std::string>& layerNames) const;

    struct TerrainLayerState {
        std::shared_ptr<TileLayer> layer;
        bool visible = false;
        std::size_t revision = 0;
        bool operator==(const TerrainLayerState&) const = default;
    };
    void ensureVisibilityCache(VisibilityCells* cells = nullptr) const;
    std::unique_ptr<ludork::global::game_map_base_impl::RegionVisibilityImpl>
        regionVisibility_;
    bool hideDisconnectedRegions_ = false;
    std::optional<sf::Vector2i> visibilityObserver_;
    mutable bool visibilityDirty_ = true;
    mutable std::size_t visibilityRevision_ = 0;
    mutable std::optional<Tilemap::TerrainRevision> terrainLayerRevision_;
    mutable std::vector<TerrainLayerState> terrainLayers_;

    std::shared_ptr<Tilemap> tilemap_;
    std::unique_ptr<ludork::global::game_map_base_impl::SparseWorldImpl>
        sparseWorld_;
    std::vector<std::vector<bool>> tilePassableGrid_;
    mutable bool terrainPassabilityDirty_ = true;
    bool actorOccupancyDirty_ = true;
    std::unique_ptr<ludork::global::game_map_base_impl::OccupancyIndexImpl>
        occupancy_;
    std::unique_ptr<ludork::global::game_map_base_impl::ActorRegistryImpl>
        actorRegistry_;
};

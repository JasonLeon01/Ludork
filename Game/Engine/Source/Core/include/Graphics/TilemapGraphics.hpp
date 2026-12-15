#pragma once

#include <CoreMinimal.hpp>

#include <EngineRuntimeApi.hpp>
#include <Graphics/Materials/MaterialProgramCache.hpp>
#include <General/TileLayerData.hpp>

#include <atomic>
#include <functional>
#include <Graphics/TileOcclusion.hpp>

namespace ludork::engine {
class AutoTileAtlas;
}
namespace ludork::engine::tilemap_graphics_impl {
struct TileChunk;
struct ChunkMeshImpl;
}  // namespace ludork::engine::tilemap_graphics_impl

////////////////////////////////////////////////////////////
/// \brief GPU-accelerated tile layer renderer using vertex arrays
///
/// Renders both static tile-id grids and RPG Maker XP-style autotile
/// grids. Geometry is stored in 32x32-cell chunks so draw submission can
/// skip chunks outside the current render-target view. The autotile atlas
/// composes a complete cell from the 8-direction neighbour mask. Materials
/// with vertex displacement keep the four-quadrant mesh.
///
////////////////////////////////////////////////////////////
BIND_CLASS()
class LUDORK_ENGINE_API TileLayerGraphics : public sf::Drawable,
                                            public sf::Transformable {
public:
    LUDORK_CAST_ROOT(TileLayerGraphics)

    using Occlusion = ludork::engine::TileOcclusion;
    using ReflectionPages = std::vector<
        ludork::engine::materials::MaterialProgramCache::ReflectionPage>;
    using ReflectionLookup =
        std::function<const ReflectionPages*(sf::Vector2i, bool upwards)>;

    struct ReflectionSegment {
        int x, top, bottom;
        bool upwards;
    };

    ////////////////////////////////////////////////////////////
    /// \brief Construct a tile layer graphics object
    ///
    /// - \param width Tile count on X axis
    /// - \param height Tile count on Y axis
    /// - \param tileSize Tile size in pixels
    /// - \param texture Tileset texture
    /// - \param data Tile layer data object
    /// - \param autoTileTextures Per-autotile-pool texture owners
    /// - \param autoTileFrameCounts Per-autotile-pool animation frame counts
    /// - \param deferred Defer geometry construction to `buildNextChunk`
    ///
    ////////////////////////////////////////////////////////////
    BIND_INIT(defaults = {false})
    TileLayerGraphics(
        int width, int height, int tileSize,
        std::shared_ptr<sf::Texture> texture, const TileLayerData& data,
        const std::vector<std::shared_ptr<sf::Texture>>& autoTileTextures,
        const std::vector<int>& autoTileFrameCounts, bool deferred = false);

    ////////////////////////////////////////////////////////////
    /// \brief Destructor
    ///
    ////////////////////////////////////////////////////////////
    ~TileLayerGraphics();

    TileLayerGraphics(const TileLayerGraphics&) = delete;
    TileLayerGraphics& operator=(const TileLayerGraphics&) = delete;

    ////////////////////////////////////////////////////////////
    /// \brief Set the colour tint of a specific tile
    ///
    /// - \param x Tile X coordinate
    /// - \param y Tile Y coordinate
    /// - \param color Tint colour to apply
    ///
    ////////////////////////////////////////////////////////////
    BIND_METHOD()
    void setTileColor(int x, int y, sf::Color color);

    ////////////////////////////////////////////////////////////
    /// \brief Reset a tile colour to its material opacity value
    ///
    /// - \param x Tile X coordinate
    /// - \param y Tile Y coordinate
    ///
    ////////////////////////////////////////////////////////////
    BIND_METHOD()
    void resetTileColor(int x, int y);

    ////////////////////////////////////////////////////////////
    /// \brief Flood fill connected valid tiles with a colour overlay
    ///
    /// - \param startX Seed tile X coordinate
    /// - \param startY Seed tile Y coordinate
    /// - \param color Fill colour
    ///
    /// - \return List of affected tile coordinates
    ///
    ////////////////////////////////////////////////////////////
    BIND_METHOD()
    std::vector<sf::Vector2i> floodFillTransparent(int startX, int startY,
                                                   sf::Color color);

    ////////////////////////////////////////////////////////////
    /// \brief Return the static tile index at a position
    ///
    /// - \param position Grid position
    ///
    /// - \return Tile index, or `std::nullopt`
    ////////////////////////////////////////////////////////////
    BIND_METHOD(Pure = true)
    std::optional<int> get(const sf::Vector2i& position) const;

    ////////////////////////////////////////////////////////////
    /// \brief Return the autotile entry at a position
    ///
    /// - \param position Grid position
    ///
    /// - \return Autotile entry, or `std::nullopt`
    ////////////////////////////////////////////////////////////
    BIND_METHOD(Pure = true)
    std::optional<AutoTile> getAutoTileAt(const sf::Vector2i& position) const;

    ////////////////////////////////////////////////////////////
    /// \brief Check whether one cell is passable
    ///
    /// - \param position Grid position
    ///
    /// - \return `true` if passable
    ////////////////////////////////////////////////////////////
    BIND_METHOD(Pure = true)
    bool isPassable(const sf::Vector2i& position) const;

    ////////////////////////////////////////////////////////////
    /// \brief Return the material at a position
    ///
    /// - \param position Grid position
    ///
    /// - \return Material, or `std::nullopt`
    ////////////////////////////////////////////////////////////
    BIND_METHOD(Pure = true)
    std::optional<std::string> getMaterial(const sf::Vector2i& position) const;

    BIND_METHOD(Pure = true)
    int getTilesetTileCount() const;

    void drawMaterial(
        sf::RenderTarget& target, sf::RenderStates states,
        ludork::engine::materials::MaterialProgramCache& programs,
        const ludork::engine::materials::MaterialResource* layer,
        ludork::engine::materials::MaterialCompiler::Pass pass,
        ludork::engine::materials::MaterialProgramCache::Context context,
        const ReflectionLookup& reflections = {}) const;
    bool mayBlockLight(const sf::Vector2i& position) const;
    const std::vector<int>& getOcclusionFrames() const;
    std::vector<ReflectionSegment> reflectionSegments(
        const ludork::engine::materials::MaterialResource* layer) const;
    std::size_t getGeometryRevision() const {
        return geometryRevision_;
    }
    sf::Vector2f maximumMaterialOffset() const;

    ////////////////////////////////////////////////////////////
    /// \brief Advance autotile animation by an elapsed time
    ///
    /// Animation frames advance once per `frameInterval` seconds. Visible
    /// batches select their atlas pages when drawn.
    ///
    /// - \param deltaTime Elapsed time in seconds
    /// - \param frameInterval Seconds between two animation frames
    ///
    ////////////////////////////////////////////////////////////
    BIND_METHOD()
    void updateAutoTileAnimation(float deltaTime, float frameInterval);

    void setAnimationTime(float seconds, float frameInterval = 0.5f);

    ////////////////////////////////////////////////////////////
    /// \brief Return the unique chunks submitted by the latest draw
    ///
    /// - \return Submitted 32x32-cell chunk count
    ////////////////////////////////////////////////////////////
    BIND_METHOD(metadata = false)
    int getLastVisibleChunkCount() const;

    ////////////////////////////////////////////////////////////
    /// \brief Build the next 32x32-cell geometry chunk
    ///
    /// - \return `true` when every chunk is complete
    ////////////////////////////////////////////////////////////
    BIND_METHOD(metadata = false)
    bool buildNextChunk();

    ////////////////////////////////////////////////////////////
    /// \brief Build one geometry chunk by zero-based chunk coordinates
    ///
    /// - \param chunkX Chunk column
    /// - \param chunkY Chunk row
    /// - \return `true` when every chunk is complete
    ////////////////////////////////////////////////////////////
    BIND_METHOD(metadata = false)
    bool buildChunk(int chunkX, int chunkY);

    ////////////////////////////////////////////////////////////
    /// \brief Build a batch of geometry chunks by zero-based chunk coordinates
    ///
    /// - \param chunkCoords Chunk coordinates to build
    /// - \return `true` when every chunk is complete
    ////////////////////////////////////////////////////////////
    BIND_METHOD(metadata = false)
    bool buildChunks(const std::vector<sf::Vector2i>& chunkCoords);

    /// Queue a private snapshot of a chunk. Higher priority is serviced first.
    BIND_METHOD(metadata = false)
    void requestChunkBuild(int chunkX, int chunkY, int priority);
    /// Publish a complete snapshot on the owning thread. Return the chunk's
    /// readiness.
    BIND_METHOD(metadata = false)
    bool publishChunkBuild(int chunkX, int chunkY, bool wait);
    BIND_METHOD(metadata = false)
    void cancelChunkBuilds();

    ////////////////////////////////////////////////////////////
    /// \brief Check whether one geometry chunk is complete
    ///
    /// - \param chunkX Chunk column
    /// - \param chunkY Chunk row
    /// - \return `true` when the chunk is complete
    ////////////////////////////////////////////////////////////
    BIND_METHOD(metadata = false)
    bool isChunkBuilt(int chunkX, int chunkY) const;

    bool isCellBuilt(const sf::Vector2i& position) const;

    ////////////////////////////////////////////////////////////
    /// \brief Check whether deferred geometry construction is complete
    ///
    /// - \return `true` when every chunk is complete
    ////////////////////////////////////////////////////////////
    BIND_METHOD(metadata = false)
    bool isBuildComplete() const;

    std::size_t getDrawRevision() const;
    std::size_t getOcclusionRevision() const;

protected:
    TileLayerGraphics(
        int width, int height, int tileSize,
        std::shared_ptr<sf::Texture> texture, const TileLayerData& data,
        const std::vector<std::shared_ptr<sf::Texture>>& autoTileTextures,
        const std::vector<int>& autoTileFrameCounts, bool deferred,
        const TileLayerGraphics* displaySource, TileGrid tiles,
        AutoTileGrid autoTiles);
    void prepareOcclusionMaterial(
        std::shared_ptr<const ludork::engine::materials::MaterialResource>
            layer) const;
    std::shared_ptr<const Occlusion> getPreparedOcclusion() const;
    bool hasTileContent(const sf::Vector2i& position) const;
    void buildAllChunks();
    void buildDisplayChunks(
        const TileLayerGraphics& source,
        const std::vector<std::vector<sf::Vector2i>>& sources);
    void copyAutoTileAnimation(const TileLayerGraphics& source);

    void writePendingBlock(int x, int y, const TileGrid& tileBlock,
                           const AutoTileGrid& autoTileBlock);

    void updateGraphicsBlock(int x, int y, const TileGrid& tileBlock,
                             const AutoTileGrid& autoTileBlock);

    virtual void draw(sf::RenderTarget& target,
                      sf::RenderStates states) const override;

private:
    friend class MapRenderer;
    bool hasSameOcclusionResources(const TileLayerGraphics& other) const;
    using MaterialAnalyses = std::unordered_map<
        const ludork::engine::materials::MaterialResource*,
        ludork::engine::materials::MaterialCompiler::Analysis>;
    MaterialAnalyses& analysesForLayer(
        const ludork::engine::materials::MaterialResource* layer) const;
    static ludork::engine::materials::MaterialCompiler::Analysis
    materialAnalysis(
        MaterialAnalyses& analyses,
        const ludork::engine::materials::MaterialResource& material,
        const ludork::engine::materials::MaterialResource* layer);
    struct Impl;
    std::unique_ptr<Impl> impl_;
    static constexpr int ChunkSize = 32;
    std::size_t checkedChunkIndex(int x, int y) const;
    void invalidateChunkBuilds(int x, int y, int width, int height);
    std::shared_ptr<ludork::engine::tilemap_graphics_impl::ChunkMeshImpl>
    captureChunk(std::size_t index, const TileLayerGraphics* source,
                 const std::vector<std::vector<sf::Vector2i>>* sources) const;
    void commitChunk(std::size_t index,
                     ludork::engine::tilemap_graphics_impl::TileChunk chunk,
                     std::shared_ptr<const Occlusion::Chunk> geometry);
    const MaterialAnalyses& prepareChunkAnalyses(
        const ludork::engine::tilemap_graphics_impl::TileChunk& chunk,
        const ludork::engine::materials::MaterialResource* layer) const;
    void buildChunkIndices(
        const std::vector<std::size_t>& chunkIndices,
        const TileLayerGraphics* maskSource = nullptr,
        const std::vector<std::vector<sf::Vector2i>>* maskSources = nullptr);
    ludork::engine::tilemap_graphics_impl::TileChunk* tintTileVertices(
        int x, int y, sf::Color color);
    void prepareChunkOcclusion(
        const ludork::engine::tilemap_graphics_impl::TileChunk& chunk);
    ////////////////////////////////////////////////////////////
    /// \brief Create the fixed-size chunk index for this layer
    ///
    ////////////////////////////////////////////////////////////
    void initChunks();

    ////////////////////////////////////////////////////////////
    /// \brief Check whether a grid position is inside this layer
    ///
    /// - \param position Grid position
    ///
    /// - \return `true` if the position is valid
    ////////////////////////////////////////////////////////////
    bool inBounds(const sf::Vector2i& position) const;

    ////////////////////////////////////////////////////////////
    /// \brief Return an autotile pool index at a position
    ///
    /// - \param position Grid position
    ///
    /// - \return Pool index, or `std::nullopt`
    ////////////////////////////////////////////////////////////
    std::optional<int> getAutoTileIndex(const sf::Vector2i& position) const;

    ////////////////////////////////////////////////////////////
    /// \brief Return the chunk containing a tile position
    ///
    /// - \param x Tile X coordinate
    /// - \param y Tile Y coordinate
    ///
    /// - \return Owning chunk
    ////////////////////////////////////////////////////////////
    ludork::engine::tilemap_graphics_impl::TileChunk& getChunk(int x, int y);

    std::shared_ptr<sf::Texture> texture_;
    sf::Vector2f size_;
    int tileSize_;
    int chunkColumns_ = 0;
    int chunkRows_ = 0;
    std::vector<ludork::engine::tilemap_graphics_impl::TileChunk> chunks_;
    mutable std::atomic<int> lastVisibleChunkCount_{0};
    std::size_t nextBuildChunk_ = 0;
    std::size_t builtChunkCount_ = 0;
    std::vector<bool> builtChunks_;
    bool buildComplete_ = false;
    std::size_t drawRevision_ = 0;
    std::size_t geometryRevision_ = 0;
    std::size_t occlusionRevision_ = 0;
    mutable std::shared_ptr<const Occlusion> occlusion_;
    mutable std::shared_ptr<const ludork::engine::materials::MaterialResource>
        occlusionMaterial_;
    mutable MaterialAnalyses baseAnalyses_;
    mutable MaterialAnalyses layerAnalyses_;
    mutable std::string analysedLayerPath_;
    mutable std::string analysedLayerSignature_;
    mutable bool analysedLayerPreview_ = false;
    mutable std::vector<std::shared_ptr<const Occlusion::Chunk>>
        preparedOcclusionChunks_;
    std::vector<std::vector<std::optional<int>>> tiles_;
    std::vector<bool> passable_;
    std::unordered_map<int, std::string> materials_;
    std::unordered_map<
        int, std::shared_ptr<const ludork::engine::materials::MaterialResource>>
        materialResources_;
    std::unordered_map<int, bool> tileMayBlockLight_;
    bool defaultMayBlockLight_ = false;
    bool hasAnyLightBlockingMaterial_ = false;
    std::shared_ptr<const ludork::engine::materials::MaterialResource>
        defaultMaterial_;
    sf::Vector2f maximumMaterialOffset_;
    mutable ludork::engine::materials::MaterialProgramCache materialPrograms_;

    AutoTileGrid autoTiles_;
    std::vector<AutoTile> autoTilePool_;
    std::vector<std::shared_ptr<sf::Texture>> autoTileTextures_;
    std::vector<
        std::shared_ptr<const ludork::engine::materials::MaterialResource>>
        autoTileMaterials_;
    std::vector<bool> autoTileMayBlockLight_;
    std::vector<std::shared_ptr<ludork::engine::AutoTileAtlas>>
        autoTileAtlases_;
    std::vector<int> autoTileFrameCounts_;
    std::vector<int> autoTileCurrentFrames_;
    float autoTileAnimationAccum_;
};

#pragma once
#include "ChunkState.hpp"
#include <Graphics/TileOcclusion.hpp>
#include <Graphics/Materials/MaterialCompiler.hpp>
#include <General/TileLayerData.hpp>
#include <Graphics/AutoTileAtlas.hpp>
#include <array>

namespace ludork::engine::tilemap_graphics_impl {

struct ChunkMeshImpl {
    using Analysis = materials::MaterialCompiler::Analysis;
    using Material = std::shared_ptr<const materials::MaterialResource>;
    using Analyses =
        std::unordered_map<const materials::MaterialResource*, Analysis>;
    struct Resources {
        int tileSize = 0;
        Analyses baseAnalyses;
        Material defaultMaterial;
        std::unordered_map<int, Material> materials;
        std::unordered_map<int, bool> blocksLight;
        bool defaultBlocks = false;
        std::vector<bool> passable;
        std::vector<bool> autoPassable;
        std::vector<Material> autoMaterials;
        std::vector<bool> autoBlocks;
        std::vector<int> frameCounts;
        std::vector<
            std::shared_ptr<const std::array<AutoTileAtlas::Layout, 256>>>
            layouts;
    };
    std::shared_ptr<const Resources> resources;
    Material layer;
    Analyses analyses;
    bool prepareOcclusion = false;
    std::vector<std::optional<int>> tileIds;
    int tileCount = 0;
    AutoTileGrid neighbourhood;
    std::vector<std::uint8_t> displayMasks;
    TileChunk chunk;
    std::shared_ptr<const TileOcclusion::Chunk> occlusion;

    void build();
    static std::shared_ptr<const TileOcclusion::Chunk> buildOcclusion(
        const TileChunk& chunk, int tileSize,
        const std::vector<int>& frameCounts, const Analyses& analyses);
    static int divisions(const materials::MaterialResource& base,
                         const materials::MaterialResource* layer);
    static void buildAutoTileVertices(const TileChunk::AutoTileBatch& batch,
                                      int tileSize, int divisions);

private:
    void buildStaticChunk();
    void buildAutoTileChunk();
    void buildAutoTileBatch(std::size_t pool);
};
}  // namespace ludork::engine::tilemap_graphics_impl

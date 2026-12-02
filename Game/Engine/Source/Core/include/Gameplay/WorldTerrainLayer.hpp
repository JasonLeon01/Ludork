#pragma once

#include <CoreMinimal.hpp>
#include <EngineRuntimeApi.hpp>
#include <General/TileLayerData.hpp>
#include <Runtime/RuntimeData.hpp>
#include <Runtime/RuntimeObject.hpp>

#include <array>
#include <atomic>
#include <optional>
#include <vector>

class TileLayer;

BIND_CLASS(metadata = false)
class LUDORK_ENGINE_API WorldTerrainLayer : public RuntimeObject {
public:
    LUDORK_CAST_DERIVED(WorldTerrainLayer, RuntimeObject)
    WorldTerrainLayer(const RuntimeData::Map& layer, int width, int height,
                      const std::atomic_bool& cancelled);

    BIND_METHOD(metadata = false)
    static int getBlockSize();

    BIND_METHOD(metadata = false)
    const std::vector<std::string>& getAutoTileKeys() const;

    BIND_METHOD(metadata = false)
    void setAutoTilePool(const std::vector<std::string>& keys);

    BIND_METHOD(metadata = false)
    void setOverride(int x, int y, std::optional<int> tile,
                     std::optional<int> autoTile);

    BIND_METHOD(metadata = false)
    void writeBlock(int x, int y);

    BIND_METHOD(metadata = false, nonnull_return = true)
    std::shared_ptr<TileLayer> createTileLayer(
        const TileLayerData& metadata, std::shared_ptr<sf::Texture> texture,
        const std::vector<std::shared_ptr<sf::Texture>>& autoTileTextures,
        const std::vector<int>& frameCounts);

private:
    struct Grids {
        TileGrid tiles;
        AutoTileGrid autoTiles;
        Grids(int width, int height);
    };
    struct Cell {
        std::optional<int> tile;
        int autoTile = -1;
        bool overridden = false;
        bool invalidTile = false;
    };
    struct Block {
        int width = 0;
        int height = 0;
        std::vector<Cell> cells;
        std::vector<std::string> keys;
        std::vector<int> keyIndices;
    };

    static constexpr int BlockSize = 8;
    std::size_t blockIndex(int x, int y) const;
    int width_;
    int height_;
    int columns_;
    int poolSize_ = 0;
    std::weak_ptr<TileLayer> target_;
    std::optional<Grids> logical_;
    std::optional<Grids> graphics_;
    std::array<std::optional<Grids>, 4> scratch_;
    std::vector<Block> blocks_;
    std::vector<std::string> keys_;
    std::vector<int> poolIndices_;
};

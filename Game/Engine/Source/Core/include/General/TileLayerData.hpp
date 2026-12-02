#pragma once

#include <CoreMinimal.hpp>
#include <EngineRuntimeApi.hpp>

#include <General/AutoTile.hpp>
#include <General/Tileset.hpp>

using TileGrid = std::vector<std::vector<std::optional<int>>>;
using AutoTileCell = std::optional<std::variant<int, std::string>>;
using AutoTileGrid = std::vector<std::vector<AutoTileCell>>;

////////////////////////////////////////////////////////////
/// \brief Tile layer data object.
///
/// Stores one layer's static tiles, autotile assignments and autotile
/// lookup pool. Runtime layers use integer autotile pool indices; editor
/// preview data may temporarily store autotile keys as strings.
////////////////////////////////////////////////////////////
BIND_CLASS(copyable = true)
struct LUDORK_ENGINE_API TileLayerData {
    BIND_PROPERTY()
    std::string layerName = "";  ///< Layer name

    BIND_PROPERTY()
    Tileset layerTileset = Tileset();  ///< Tileset used by this layer

    BIND_PROPERTY()
    TileGrid tiles;  ///< Static tile grid (`std::nullopt` for empty cells)

    BIND_PROPERTY()
    AutoTileGrid autoTiles;  ///< Autotile grid (`std::nullopt` for empty cells)

    BIND_PROPERTY()
    std::vector<AutoTile>
        autoTilePool;  ///< Autotile entries referenced by `autoTiles`

    BIND_PROPERTY()
    std::vector<std::string>
        autoTileKeys;  ///< Data keys matching `autoTilePool`

    BIND_PROPERTY()
    std::string layerTilesetKey = "";  ///< Editor-side tileset data key

    BIND_PROPERTY(meta(PathRoot = "Data", PathVars = "Data/Materials",
                       PathFilter = "*.json"))
    std::string material = "";  ///< Material data resource path

    ////////////////////////////////////////////////////////////
    /// \brief Construct layer data
    ///
    /// - \param layerName Layer name
    /// - \param layerTileset Tileset used by this layer
    /// - \param tiles Static tile grid
    /// - \param autoTiles Autotile assignment grid
    /// - \param autoTilePool Autotile lookup pool
    /// - \param autoTileKeys Autotile data keys matching the pool
    /// - \param material Material data resource path
    ////////////////////////////////////////////////////////////
    BIND_INIT()
    TileLayerData(
        std::string layerName = "", Tileset layerTileset = Tileset(),
        TileGrid tiles = TileGrid(), AutoTileGrid autoTiles = AutoTileGrid(),
        std::vector<AutoTile> autoTilePool = std::vector<AutoTile>(),
        std::vector<std::string> autoTileKeys = std::vector<std::string>(),
        std::string material = "");

    ////////////////////////////////////////////////////////////
    /// \brief Construct preallocated layer data for incremental writes
    ///
    /// - \param layerName Layer name
    /// - \param layerTileset Tileset used by this layer
    /// - \param width Grid width in cells
    /// - \param height Grid height in cells
    /// - \param autoTilePool Autotile lookup pool
    /// - \param autoTileKeys Autotile data keys matching the pool
    /// - \param material Material data resource path
    ////////////////////////////////////////////////////////////
    BIND_INIT()
    TileLayerData(
        std::string layerName, Tileset layerTileset, int width, int height,
        std::vector<AutoTile> autoTilePool = std::vector<AutoTile>(),
        std::vector<std::string> autoTileKeys = std::vector<std::string>(),
        std::string material = "");

    ////////////////////////////////////////////////////////////
    /// \brief Replace one rectangular block in both preallocated grids
    ///
    /// - \param x Zero-based destination column
    /// - \param y Zero-based destination row
    /// - \param tileBlock Static-tile block
    /// - \param autoTileBlock Autotile block with the same dimensions
    ////////////////////////////////////////////////////////////
    BIND_METHOD(metadata = false)
    void writeBlock(int x, int y, const TileGrid& tileBlock,
                    const AutoTileGrid& autoTileBlock);

    void validateBlock(int x, int y, const TileGrid& tileBlock,
                       const AutoTileGrid& autoTileBlock) const;

private:
    friend class TileLayer;
    void copyValidatedBlock(int x, int y, const TileGrid& tileBlock,
                            const AutoTileGrid& autoTileBlock);
};

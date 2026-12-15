#pragma once

#include <SFML/Graphics/VertexArray.hpp>
#include <SFML/Graphics/VertexBuffer.hpp>
#include <General/SurfaceProperties.hpp>
#include <Graphics/Materials/MaterialResource.hpp>
#include <SFML/Graphics/Texture.hpp>

#include <memory>
#include <cstdint>
#include <utility>
#include <vector>

namespace ludork::engine::tilemap_graphics_impl {

struct TileMaterial {
    std::shared_ptr<const materials::MaterialResource> resource;
    SurfaceProperties surfaceProperties;
    RuntimeData::Map parameters;
};

struct TileChunk {
    struct MaterialRun {
        std::size_t firstCell = 0;
        std::size_t cellCount = 0;
        std::shared_ptr<const TileMaterial> material;
        int atlasPage = -1;
        sf::FloatRect bounds;
        bool mayBlockLight = false;
    };
    struct AutoTileBatch {
        struct Cell {
            sf::Vector2i position;
            int mask;
            sf::Vector2i textureOrigin;
        };
        std::vector<Cell> cells;
        std::vector<MaterialRun> runs;
        mutable sf::VertexArray vertices{sf::PrimitiveType::Triangles};
        mutable std::unique_ptr<sf::VertexBuffer> buffer;
        mutable bool bufferDirty = true;
    };
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    std::unique_ptr<sf::VertexArray> vertexArray;
    std::vector<int> tileVertexOffsets;
    int textureColumns = 0;
    std::vector<uint8_t> terrainFlags;
    mutable std::unique_ptr<sf::VertexBuffer> vertexBuffer;
    mutable bool vertexBufferDirty = true;
    std::vector<MaterialRun> materialRuns;
    std::vector<AutoTileBatch> autoTiles;
};

struct ChunkRange {
    int firstX = 0;
    int firstY = 0;
    int lastX = -1;
    int lastY = -1;
};

}  // namespace ludork::engine::tilemap_graphics_impl

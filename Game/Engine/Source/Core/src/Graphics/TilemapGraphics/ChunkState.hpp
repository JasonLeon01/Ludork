#pragma once

#include <SFML/Graphics/VertexArray.hpp>
#include <SFML/Graphics/VertexBuffer.hpp>
#include <Graphics/Materials/MaterialResource.hpp>
#include <SFML/Graphics/Texture.hpp>

#include <memory>
#include <utility>
#include <vector>

namespace ludork::engine::tilemap_graphics_impl {

struct TileChunk {
    struct MaterialRun {
        std::size_t first = 0;
        std::size_t count = 0;
        std::shared_ptr<const ludork::engine::materials::MaterialResource>
            material;
        std::shared_ptr<const sf::Texture> texture;
        sf::FloatRect bounds;
        bool mayBlockLight = false;
    };
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    std::unique_ptr<sf::VertexArray> vertexArray;
    std::vector<int> tileVertexOffsets;
    mutable std::unique_ptr<sf::VertexBuffer> vertexBuffer;
    mutable bool vertexBufferDirty = true;
    std::vector<std::unique_ptr<sf::VertexArray>> autoTileVertexArrays;
    mutable std::vector<std::unique_ptr<sf::VertexBuffer>>
        autoTileVertexBuffers;
    mutable std::vector<bool> autoTileBufferDirty;
    std::vector<std::vector<std::pair<int, int>>> autoTileCells;
    std::vector<std::vector<int>> autoTileMasks;
    std::vector<MaterialRun> materialRuns;
    std::vector<std::vector<MaterialRun>> autoTileMaterialRuns;
};

struct ChunkRange {
    int firstX = 0;
    int firstY = 0;
    int lastX = -1;
    int lastY = -1;
};

}  // namespace ludork::engine::tilemap_graphics_impl

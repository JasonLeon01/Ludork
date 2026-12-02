#include "ChunkMeshImpl.hpp"
#include "ChunkBuilder.hpp"
#include <algorithm>
#ifdef __EMSCRIPTEN__
#include <BackgroundTask.hpp>
#endif
namespace ludork::engine::tilemap_graphics_impl {
namespace {
sf::FloatRect combinedBounds(const sf::FloatRect& left,
                             const sf::FloatRect& right) {
    const sf::Vector2f minimum{std::min(left.position.x, right.position.x),
                               std::min(left.position.y, right.position.y)};
    const sf::Vector2f maximum{std::max(left.position.x + left.size.x,
                                        right.position.x + right.size.x),
                               std::max(left.position.y + left.size.y,
                                        right.position.y + right.size.y)};
    return {minimum, maximum - minimum};
}
void appendCell(std::vector<sf::IntRect>& spans, int x, int y) {
    if (!spans.empty() && spans.back().position.y == y &&
        spans.back().position.x + spans.back().size.x == x) {
        ++spans.back().size.x;
    } else {
        spans.push_back({{x, y}, {1, 1}});
    }
}

}  // namespace

int ChunkMeshImpl::divisions(
    const ludork::engine::materials::MaterialResource& base,
    const ludork::engine::materials::MaterialResource* layer) {
    const bool displaced =
        base.maximumVertexOffset() != sf::Vector2f{} ||
        (layer && layer->maximumVertexOffset() != sf::Vector2f{});
    return displaced ? 2 : 1;
}

void ChunkMeshImpl::buildAutoTileVertices(const TileChunk::AutoTileBatch& batch,
                                          int tileSize, int divisions) {
    const auto corners =
        ludork::engine::tilemap_graphics_impl::rectangleVertices(
            0, 0, tileSize / divisions, tileSize / divisions);
    batch.vertices.resize(batch.cells.size() * divisions * divisions *
                          corners.size());
    std::size_t index = 0;
    for (const auto& cell : batch.cells) {
        for (int row = 0; row < divisions; ++row) {
            for (int column = 0; column < divisions; ++column) {
                const sf::Vector2i offset{column * (tileSize / divisions),
                                          row * (tileSize / divisions)};
                const sf::Vector2f position(cell.position * tileSize + offset);
                const sf::Vector2f texCoords(cell.textureOrigin + offset);
                for (const auto& corner : corners) {
                    batch.vertices[index++] = {position + corner,
                                               sf::Color::White,
                                               texCoords + corner};
                }
            }
        }
    }
    batch.bufferDirty = true;
}

void ChunkMeshImpl::buildStaticChunk() {
    chunk.tileVertexOffsets.assign(
        static_cast<std::size_t>(std::max(0, chunk.width * chunk.height)), -1);
    if (chunk.textureColumns <= 0) {
        return;
    }
    const int tileSize = resources->tileSize;
    struct CellEntry {
        int x = 0;
        int y = 0;
        int tileNumber = 0;
    };
    struct MaterialGroup {
        std::shared_ptr<const ludork::engine::materials::MaterialResource>
            material;
        bool mayBlockLight = false;
        std::vector<CellEntry> cells;
    };
    std::vector<MaterialGroup> groups;
    std::size_t totalCells = 0;
    for (int y = chunk.y; y < chunk.y + chunk.height; ++y) {
        for (int x = chunk.x; x < chunk.x + chunk.width; ++x) {
            const std::optional<int>& tileNumberValue =
                tileIds[(y - chunk.y) * chunk.width + x - chunk.x];
            if (!tileNumberValue.has_value()) {
                continue;
            }
            const int tileNumber = *tileNumberValue;
            if (tileNumber < 0 || tileNumber >= tileCount) {
                continue;
            }
            const auto resource = resources->materials.find(tileNumber);
            const auto& selected = resource == resources->materials.end()
                                       ? resources->defaultMaterial
                                       : resource->second;
            const auto blockIt = resources->blocksLight.find(tileNumber);
            const bool blocks = blockIt == resources->blocksLight.end()
                                    ? resources->defaultBlocks
                                    : blockIt->second;
            auto group = std::find_if(groups.begin(), groups.end(),
                                      [&selected](const MaterialGroup& item) {
                                          return item.material == selected;
                                      });
            if (group == groups.end()) {
                groups.push_back({selected, blocks, {}});
                group = std::prev(groups.end());
            }
            group->cells.push_back({x, y, tileNumber});
            ++totalCells;
        }
    }
    if (totalCells == 0) {
        return;
    }
    chunk.vertexArray = std::make_unique<sf::VertexArray>(
        sf::PrimitiveType::Triangles, totalCells * 6);
    chunk.materialRuns.reserve(groups.size());
    std::size_t cursor = 0;
    for (const MaterialGroup& group : groups) {
        const std::size_t runStart = cursor;
        sf::FloatRect runBounds;
        bool hasBounds = false;
        for (const CellEntry& cell : group.cells) {
            const int textureX = cell.tileNumber % chunk.textureColumns;
            const int textureY = cell.tileNumber / chunk.textureColumns;
            const auto positions =
                ludork::engine::tilemap_graphics_impl::rectangleVertices(
                    cell.x * tileSize, cell.y * tileSize,
                    (cell.x + 1) * tileSize, (cell.y + 1) * tileSize);
            const auto textureCoordinates =
                ludork::engine::tilemap_graphics_impl::rectangleVertices(
                    textureX * tileSize, textureY * tileSize,
                    (textureX + 1) * tileSize, (textureY + 1) * tileSize);
            const sf::FloatRect cellBounds{
                {static_cast<float>(cell.x * tileSize),
                 static_cast<float>(cell.y * tileSize)},
                sf::Vector2f(tileSize, tileSize)};
            runBounds =
                hasBounds ? combinedBounds(runBounds, cellBounds) : cellBounds;
            hasBounds = true;
            const int localIndex =
                (cell.y - chunk.y) * chunk.width + (cell.x - chunk.x);
            chunk.tileVertexOffsets[static_cast<std::size_t>(localIndex)] =
                static_cast<int>(cursor);
            for (int vertex = 0; vertex < 6; ++vertex) {
                (*chunk.vertexArray)[cursor + vertex].position =
                    positions[vertex];
                (*chunk.vertexArray)[cursor + vertex].texCoords =
                    textureCoordinates[vertex];
                (*chunk.vertexArray)[cursor + vertex].color = sf::Color::White;
            }
            cursor += 6;
        }
        chunk.materialRuns.push_back({runStart / 6, (cursor - runStart) / 6,
                                      group.material, -1, runBounds,
                                      group.mayBlockLight});
    }
}

void ChunkMeshImpl::buildAutoTileChunk() {
    const auto poolSize = resources->layouts.size();
    chunk.autoTiles.resize(poolSize);
    if (!poolSize) {
        return;
    }
    for (int y = chunk.y; y < chunk.y + chunk.height; ++y) {
        for (int x = chunk.x; x < chunk.x + chunk.width; ++x) {
            const int nx = x - chunk.x + 1;
            const int ny = y - chunk.y + 1;
            const auto pool = autoTileIndexAt(neighbourhood, nx, ny);
            if (!pool || *pool < 0 ||
                static_cast<std::size_t>(*pool) >= poolSize ||
                !resources->layouts[*pool]) {
                continue;
            }
            const int mask =
                displayMasks.empty()
                    ? autoTileMask(neighbourhood, nx, ny, *pool)
                    : displayMasks[(ny - 1) * chunk.width + nx - 1];
            chunk.autoTiles[*pool].cells.push_back({{x, y}, mask, {}});
        }
    }
    for (std::size_t pool = 0; pool < poolSize; ++pool) {
        buildAutoTileBatch(pool);
    }
}

void ChunkMeshImpl::buildAutoTileBatch(std::size_t pool) {
    const int tileSize = resources->tileSize;
    auto& batch = chunk.autoTiles[pool];
    if (batch.cells.empty()) {
        return;
    }
    const auto& material = resources->autoMaterials[pool];
    for (std::size_t index = 0; index < batch.cells.size(); ++index) {
        auto& cell = batch.cells[index];
        // Every animation frame uses the same page layout and cell coordinates.
        const auto& frame = (*resources->layouts[pool])[cell.mask];
        cell.textureOrigin = frame.rectangle.position;
        const sf::FloatRect bounds{sf::Vector2f(cell.position * tileSize),
                                   sf::Vector2f(tileSize, tileSize)};
        if (!batch.runs.empty() && batch.runs.back().atlasPage == frame.page) {
            auto& run = batch.runs.back();
            ++run.cellCount;
            run.bounds = combinedBounds(run.bounds, bounds);
        } else {
            batch.runs.push_back({index, 1, material, frame.page, bounds,
                                  resources->autoBlocks[pool]});
        }
    }
    buildAutoTileVertices(batch, tileSize, divisions(*material, layer.get()));
}

std::shared_ptr<const TileOcclusion::Chunk> ChunkMeshImpl::buildOcclusion(
    const TileChunk& chunk, int tileSize, const std::vector<int>& frameCounts,
    const Analyses& analyses) {
    using Occlusion = TileOcclusion;
    std::shared_ptr<Occlusion::Chunk> result;
    std::vector<bool> timed;
    const auto cellAt = [&](int x, int y,
                            bool variesWithTime) -> Occlusion::Chunk::Cell& {
        if (!result) {
            result = std::make_shared<Occlusion::Chunk>();
            result->bounds = {{chunk.x, chunk.y}, {chunk.width, chunk.height}};
            result->cells.resize(static_cast<std::size_t>(chunk.width) *
                                 chunk.height);
            timed.resize(result->cells.size());
        }
        const std::size_t index =
            static_cast<std::size_t>(y - chunk.y) * chunk.width + x - chunk.x;
        if (variesWithTime) {
            timed[index] = true;
        }
        return result->cells[index];
    };
    for (const auto& run : chunk.materialRuns) {
        const auto analysis = analyses.at(run.material.get());
        if (!analysis.mayBlockLight) {
            continue;
        }
        for (std::size_t i = run.firstCell; i < run.firstCell + run.cellCount;
             ++i) {
            const sf::Vertex& vertex = (*chunk.vertexArray)[i * 6];
            if (vertex.color.a == 0) {
                continue;
            }
            const int x = static_cast<int>(vertex.position.x / tileSize);
            const int y = static_cast<int>(vertex.position.y / tileSize);
            auto& cell = cellAt(x, y, analysis.occlusionTimeDependent);
            const int column = static_cast<int>(vertex.texCoords.x / tileSize);
            const int row = static_cast<int>(vertex.texCoords.y / tileSize);
            cell.tile = row * chunk.textureColumns + column;
            cell.alpha = vertex.color.a;
        }
    }
    for (std::size_t pool = 0; pool < chunk.autoTiles.size(); ++pool) {
        if (chunk.autoTiles[pool].runs.empty()) {
            continue;
        }
        const auto analysis =
            analyses.at(chunk.autoTiles[pool].runs.front().material.get());
        if (!analysis.mayBlockLight) {
            continue;
        }
        Occlusion::Spans spans;
        for (const auto& autoTile : chunk.autoTiles[pool].cells) {
            const auto [x, y] = autoTile.position;
            auto& cell = cellAt(x, y, analysis.occlusionTimeDependent);
            cell.pool = static_cast<int>(pool);
            cell.mask = static_cast<std::uint8_t>(autoTile.mask);
            if (pool < frameCounts.size() && frameCounts[pool] > 1) {
                appendCell(spans, x, y);
            }
        }
        if (!spans.empty()) {
            result->animated.emplace_back(pool, std::move(spans));
        }
    }
    if (result) {
        for (int y = 0; y < chunk.height; ++y) {
            for (int x = 0; x < chunk.width; ++x) {
                const std::size_t index =
                    static_cast<std::size_t>(y) * chunk.width + x;
                const Occlusion::Chunk::Cell& cell = result->cells[index];
                if (cell.tile >= 0 || cell.pool >= 0) {
                    appendCell(result->occupied, chunk.x + x, chunk.y + y);
                }
                if (timed[index]) {
                    appendCell(result->timed, chunk.x + x, chunk.y + y);
                }
            }
        }
    }
    return result;
}

void ChunkMeshImpl::build() {
    buildStaticChunk();
#ifdef __EMSCRIPTEN__
    if (ludork::standard::BackgroundTask::isInTask()) {
        ludork::standard::BackgroundTask::yield();
    }
#endif
    buildAutoTileChunk();
    chunk.terrainFlags.reserve(tileIds.size());
    for (int y = 0; y < chunk.height; ++y) {
        for (int x = 0; x < chunk.width; ++x) {
            const auto tile = tileIds[y * chunk.width + x];
            const auto pool = autoTileIndexAt(neighbourhood, x + 1, y + 1);
            const bool hasAuto = pool && *pool >= 0 &&
                                 static_cast<std::size_t>(*pool) <
                                     resources->autoPassable.size();
            const bool passable =
                hasAuto ? resources->autoPassable[*pool]
                        : !tile || (*tile >= 0 &&
                                    static_cast<std::size_t>(*tile) <
                                        resources->passable.size() &&
                                    resources->passable[*tile]);
            chunk.terrainFlags.push_back((tile || hasAuto ? 1 : 0) |
                                         (passable ? 2 : 0));
        }
    }
    if (prepareOcclusion) {
        occlusion = buildOcclusion(
            chunk, resources->tileSize, resources->frameCounts,
            layer->path().empty() ? resources->baseAnalyses : analyses);
    }
}
}  // namespace ludork::engine::tilemap_graphics_impl

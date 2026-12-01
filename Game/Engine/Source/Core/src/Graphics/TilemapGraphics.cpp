#include <Graphics/TilemapGraphics.hpp>
#include "TilemapGraphics/ChunkBuilder.hpp"
#include <Graphics/AutoTileAtlas.hpp>
#include <stdexcept>
#include "TilemapGraphics/Pattern.hpp"
#include "TilemapGraphics/RenderImpl.hpp"
#include <SFML/Graphics/PrimitiveType.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

using ludork::engine::tilemap_graphics_impl::ChunkRange;
using ludork::engine::tilemap_graphics_impl::composeCellPattern;
using ludork::engine::tilemap_graphics_impl::TileChunk;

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

TileLayerGraphics::TileLayerGraphics(
    int width, int height, int tileSize, std::shared_ptr<sf::Texture> texture,
    const TileLayerData& data,
    const std::vector<std::shared_ptr<sf::Texture>>& autoTileTextures,
    const std::vector<int>& autoTileFrameCounts, bool deferred)
    : TileLayerGraphics(width, height, tileSize, std::move(texture), data,
                        autoTileTextures, autoTileFrameCounts, deferred,
                        nullptr) {}

TileLayerGraphics::TileLayerGraphics(
    int width, int height, int tileSize, std::shared_ptr<sf::Texture> texture,
    const TileLayerData& data,
    const std::vector<std::shared_ptr<sf::Texture>>& autoTileTextures,
    const std::vector<int>& autoTileFrameCounts, bool deferred,
    const TileLayerGraphics* displaySource)
    : texture_(std::move(texture)),
      size_(static_cast<float>(width), static_cast<float>(height)),
      tileSize_(tileSize),
      tiles_(data.tiles),
      passable_(data.layerTileset.passable),
      materials_(data.layerTileset.materials),
      autoTiles_(data.autoTiles),
      autoTilePool_(data.autoTilePool),
      autoTileTextures_(autoTileTextures),
      autoTileFrameCounts_(autoTileFrameCounts),
      autoTileAnimationAccum_(0.0f) {
    defaultMaterial_ =
        ludork::engine::materials::MaterialResource::defaultMaterial();
    defaultMayBlockLight_ =
        materialAnalysis(baseAnalyses_, *defaultMaterial_, nullptr)
            .mayBlockLight;
    hasAnyLightBlockingMaterial_ = defaultMayBlockLight_;
    for (const auto& [index, path] : materials_) {
        if (index < 0 || index >= getTilesetTileCount() || path.empty()) {
            throw std::invalid_argument(
                "Tileset material reference is outside the texture or empty");
        }
        const auto resource =
            ludork::engine::materials::MaterialResource::load(path);
        materialResources_.emplace(index, resource);
        const bool blocks =
            materialAnalysis(baseAnalyses_, *resource, nullptr).mayBlockLight;
        tileMayBlockLight_.emplace(index, blocks);
        hasAnyLightBlockingMaterial_ = hasAnyLightBlockingMaterial_ || blocks;
        maximumMaterialOffset_.x = std::max(maximumMaterialOffset_.x,
                                            resource->maximumVertexOffset().x);
        maximumMaterialOffset_.y = std::max(maximumMaterialOffset_.y,
                                            resource->maximumVertexOffset().y);
    }
    for (std::size_t index = 0; index < autoTilePool_.size(); ++index) {
        const auto resource = ludork::engine::materials::MaterialResource::load(
            autoTilePool_[index].material);
        autoTileMaterials_.push_back(resource);
        const bool blocks =
            materialAnalysis(baseAnalyses_, *resource, nullptr).mayBlockLight;
        autoTileMayBlockLight_.push_back(blocks);
        hasAnyLightBlockingMaterial_ = hasAnyLightBlockingMaterial_ || blocks;
        maximumMaterialOffset_.x = std::max(maximumMaterialOffset_.x,
                                            resource->maximumVertexOffset().x);
        maximumMaterialOffset_.y = std::max(maximumMaterialOffset_.y,
                                            resource->maximumVertexOffset().y);
    }
    if (displaySource) {
        autoTileAtlases_ = displaySource->autoTileAtlases_;
        autoTileCurrentFrames_ = displaySource->autoTileCurrentFrames_;
        autoTileAnimationAccum_ = displaySource->autoTileAnimationAccum_;
    } else {
        autoTileAtlases_ = ludork::engine::AutoTileAtlas::forLayer(
            autoTilePool_.size(), tileSize_, autoTileTextures_,
            autoTileFrameCounts_);
        autoTileCurrentFrames_.assign(autoTileTextures_.size(), 0);
    }
    initChunks();
    if (deferred) {
        buildComplete_ = chunks_.empty();
    } else {
        buildAllChunks();
    }
}

TileLayerGraphics::~TileLayerGraphics() = default;

void TileLayerGraphics::initChunks() {
    const int width = static_cast<int>(size_.x);
    const int height = static_cast<int>(size_.y);
    chunkColumns_ = width > 0 ? (width + ChunkSize - 1) / ChunkSize : 0;
    chunkRows_ = height > 0 ? (height + ChunkSize - 1) / ChunkSize : 0;
    chunks_ = ludork::engine::tilemap_graphics_impl::createChunks(width, height,
                                                                  ChunkSize);
    builtChunks_.assign(chunks_.size(), false);
}

TileChunk& TileLayerGraphics::getChunk(int x, int y) {
    return chunks_[ludork::engine::tilemap_graphics_impl::chunkIndex(
        x / ChunkSize, y / ChunkSize, chunkColumns_)];
}

void TileLayerGraphics::setTileColor(int x, int y, sf::Color color) {
    if (const TileChunk* changed = tintTileVertices(x, y, color)) {
        prepareChunkOcclusion(*changed);
    }
}

TileChunk* TileLayerGraphics::tintTileVertices(int x, int y, sf::Color color) {
    int width = static_cast<int>(size_.x);
    if (x < 0 || x >= width || y < 0 || y >= static_cast<int>(size_.y)) {
        return nullptr;
    }

    if (!tiles_[y][x].has_value()) {
        return nullptr;
    }

    TileChunk& chunk = getChunk(x, y);
    if (chunk.vertexArray == nullptr) {
        return nullptr;
    }
    const int localIndex = (y - chunk.y) * chunk.width + (x - chunk.x);
    if (localIndex < 0 ||
        localIndex >= static_cast<int>(chunk.tileVertexOffsets.size())) {
        return nullptr;
    }
    const int start = chunk.tileVertexOffsets[localIndex];
    if (start < 0 || static_cast<std::size_t>(start + 6) >
                         chunk.vertexArray->getVertexCount()) {
        return nullptr;
    }
    if ((*chunk.vertexArray)[start].color == color) {
        return nullptr;
    }
    ++drawRevision_;
    const bool alphaChanged = (*chunk.vertexArray)[start].color.a != color.a;
    if (mayBlockLight({x, y})) {
        ++occlusionRevision_;
    }
    for (int i = 0; i < 6; ++i) {
        (*chunk.vertexArray)[start + i].color = color;
    }
    chunk.vertexBufferDirty = true;
    return alphaChanged && !preparedOcclusionChunks_.empty() ? &chunk : nullptr;
}

void TileLayerGraphics::resetTileColor(int x, int y) {
    int width = static_cast<int>(size_.x);
    if (x < 0 || x >= width || y < 0 || y >= static_cast<int>(size_.y)) {
        return;
    }

    if (!tiles_[y][x].has_value()) {
        return;
    }

    setTileColor(x, y, sf::Color::White);
}

std::vector<sf::Vector2i> TileLayerGraphics::floodFillTransparent(
    int startX, int startY, sf::Color color) {
    std::vector<sf::Vector2i> processedTiles;
    int width = static_cast<int>(size_.x);
    int height = static_cast<int>(size_.y);

    if (startX < 0 || startX >= width || startY < 0 || startY >= height) {
        return processedTiles;
    }

    if (!tiles_[startY][startX].has_value()) {
        return processedTiles;
    }

    std::vector<std::pair<int, int>> stack;
    stack.push_back({startX, startY});

    std::vector<bool> changedChunks(chunks_.size(), false);
    std::vector<bool> visited(width * height, false);
    visited[startY * width + startX] = true;

    while (!stack.empty()) {
        std::pair<int, int> current = stack.back();
        stack.pop_back();

        int cx = current.first;
        int cy = current.second;

        if (const TileChunk* changed = tintTileVertices(cx, cy, color)) {
            changedChunks[changed - chunks_.data()] = true;
        }
        processedTiles.push_back({cx, cy});

        int dx[] = {0, 0, -1, 1};
        int dy[] = {-1, 1, 0, 0};

        for (int i = 0; i < 4; ++i) {
            int nx = cx + dx[i];
            int ny = cy + dy[i];

            if (nx >= 0 && nx < width && ny >= 0 && ny < height) {
                int idx = ny * width + nx;
                if (tiles_[ny][nx].has_value() && !visited[idx]) {
                    visited[idx] = true;
                    stack.push_back({nx, ny});
                }
            }
        }
    }
    for (std::size_t i = 0; i < changedChunks.size(); ++i) {
        if (changedChunks[i]) {
            prepareChunkOcclusion(chunks_[i]);
        }
    }
    return processedTiles;
}

bool TileLayerGraphics::inBounds(const sf::Vector2i& position) const {
    return position.x >= 0 && position.y >= 0 &&
           position.x < static_cast<int>(size_.x) &&
           position.y < static_cast<int>(size_.y);
}

std::optional<int> TileLayerGraphics::getAutoTileIndex(
    const sf::Vector2i& position) const {
    if (!inBounds(position)) {
        return std::nullopt;
    }
    auto index = ludork::engine::tilemap_graphics_impl::autoTileIndexAt(
        autoTiles_, position.x, position.y);
    if (!index.has_value()) {
        return std::nullopt;
    }
    if (index.value() < 0 ||
        index.value() >= static_cast<int>(autoTilePool_.size())) {
        return std::nullopt;
    }
    return index;
}

std::optional<int> TileLayerGraphics::get(const sf::Vector2i& position) const {
    if (!inBounds(position)) {
        return std::nullopt;
    }
    if (position.y >= static_cast<int>(tiles_.size())) {
        return std::nullopt;
    }
    const auto& row = tiles_[position.y];
    if (position.x >= static_cast<int>(row.size())) {
        return std::nullopt;
    }
    return row[position.x];
}

std::optional<AutoTile> TileLayerGraphics::getAutoTileAt(
    const sf::Vector2i& position) const {
    auto index = getAutoTileIndex(position);
    if (!index.has_value()) {
        return std::nullopt;
    }
    return autoTilePool_[index.value()];
}

bool TileLayerGraphics::isPassable(const sf::Vector2i& position) const {
    if (!inBounds(position)) {
        return false;
    }
    auto autoTile = getAutoTileAt(position);
    if (autoTile.has_value()) {
        return autoTile.value().passable;
    }
    auto tileNumber = get(position);
    if (!tileNumber.has_value()) {
        return true;
    }
    int index = tileNumber.value();
    if (index < 0 || index >= static_cast<int>(passable_.size())) {
        return false;
    }
    return passable_[index];
}

std::optional<std::string> TileLayerGraphics::getMaterial(
    const sf::Vector2i& position) const {
    if (!inBounds(position)) {
        return std::nullopt;
    }
    auto autoTile = getAutoTileAt(position);
    if (autoTile.has_value()) {
        return autoTile.value().material;
    }
    auto tileNumber = get(position);
    if (!tileNumber.has_value()) {
        return std::nullopt;
    }
    const int index = tileNumber.value();
    if (index < 0 || index >= getTilesetTileCount()) {
        return std::nullopt;
    }
    const auto found = materials_.find(index);
    return found == materials_.end() ? std::string{} : found->second;
}

int TileLayerGraphics::getTilesetTileCount() const {
    return texture_ && tileSize_ > 0
               ? static_cast<int>(texture_->getSize().x / tileSize_ *
                                  (texture_->getSize().y / tileSize_))
               : 0;
}

bool TileLayerGraphics::mayBlockLight(const sf::Vector2i& position) const {
    if (!inBounds(position)) {
        return false;
    }
    if (const auto autoIndex = getAutoTileIndex(position);
        autoIndex.has_value()) {
        return *autoIndex >= 0 &&
               static_cast<std::size_t>(*autoIndex) <
                   autoTileMayBlockLight_.size() &&
               autoTileMayBlockLight_[static_cast<std::size_t>(*autoIndex)];
    }
    const auto tileNumber = get(position);
    if (!tileNumber.has_value()) {
        return false;
    }
    const int index = *tileNumber;
    if (index < 0 || index >= getTilesetTileCount()) {
        return false;
    }
    const auto found = tileMayBlockLight_.find(index);
    return found == tileMayBlockLight_.end() ? defaultMayBlockLight_
                                             : found->second;
}

const std::vector<int>& TileLayerGraphics::getOcclusionFrames() const {
    return autoTileCurrentFrames_;
}

bool TileLayerGraphics::hasSameOcclusionResources(
    const TileLayerGraphics& other) const {
    return size_ == other.size_ && tileSize_ == other.tileSize_ &&
           texture_ == other.texture_ &&
           defaultMaterial_ == other.defaultMaterial_ &&
           materialResources_ == other.materialResources_ &&
           autoTileAtlases_ == other.autoTileAtlases_ &&
           autoTileTextures_ == other.autoTileTextures_ &&
           autoTileFrameCounts_ == other.autoTileFrameCounts_ &&
           autoTileMaterials_ == other.autoTileMaterials_;
}

TileLayerGraphics::MaterialAnalyses& TileLayerGraphics::analysesForLayer(
    const ludork::engine::materials::MaterialResource* layer) const {
    if (!layer || layer->path().empty()) {
        return baseAnalyses_;
    }
    const bool preview = layer->definition() != nullptr;
    if (analysedLayerPath_ != layer->path() ||
        analysedLayerSignature_ != layer->signature() ||
        analysedLayerPreview_ != preview) {
        layerAnalyses_.clear();
        analysedLayerPath_ = layer->path();
        analysedLayerSignature_ = layer->signature();
        analysedLayerPreview_ = preview;
    }
    return layerAnalyses_;
}

ludork::engine::materials::MaterialCompiler::Analysis
TileLayerGraphics::materialAnalysis(
    MaterialAnalyses& analyses,
    const ludork::engine::materials::MaterialResource& material,
    const ludork::engine::materials::MaterialResource* layer) {
    const auto found = analyses.find(&material);
    if (found != analyses.end()) {
        return found->second;
    }
    const auto result =
        ludork::engine::materials::MaterialCompiler::analyse(material, layer);
    analyses.emplace(&material, result);
    return result;
}

std::shared_ptr<const TileLayerGraphics::Occlusion::Chunk>
TileLayerGraphics::buildOcclusionChunk(
    const ludork::engine::tilemap_graphics_impl::TileChunk& chunk,
    const ludork::engine::materials::MaterialResource& layer) const {
    if (layer.path().empty() && !hasAnyLightBlockingMaterial_) {
        return {};
    }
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
    auto& analyses = analysesForLayer(&layer);
    for (const auto& run : chunk.materialRuns) {
        const auto analysis = materialAnalysis(analyses, *run.material, &layer);
        if (!analysis.mayBlockLight) {
            continue;
        }
        for (std::size_t i = run.first; i < run.first + run.count; i += 6) {
            const sf::Vertex& vertex = (*chunk.vertexArray)[i];
            if (vertex.color.a == 0) {
                continue;
            }
            const int x = static_cast<int>(vertex.position.x / tileSize_);
            const int y = static_cast<int>(vertex.position.y / tileSize_);
            auto& cell = cellAt(x, y, analysis.occlusionTimeDependent);
            cell.tile = *tiles_[y][x];
            cell.alpha = vertex.color.a;
        }
    }
    for (std::size_t pool = 0; pool < chunk.autoTileMaterialRuns.size();
         ++pool) {
        if (chunk.autoTileMaterialRuns[pool].empty()) {
            continue;
        }
        const auto analysis =
            materialAnalysis(analyses, *autoTileMaterials_[pool], &layer);
        if (!analysis.mayBlockLight) {
            continue;
        }
        Occlusion::Spans spans;
        const auto& positions = chunk.autoTileCells[pool];
        for (std::size_t i = 0; i < positions.size(); ++i) {
            const auto [x, y] = positions[i];
            auto& cell = cellAt(x, y, analysis.occlusionTimeDependent);
            cell.pool = static_cast<int>(pool);
            cell.mask = static_cast<std::uint8_t>(chunk.autoTileMasks[pool][i]);
            if (pool < autoTileFrameCounts_.size() &&
                autoTileFrameCounts_[pool] > 1) {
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

void TileLayerGraphics::prepareChunkOcclusion(const TileChunk& chunk) {
    if (!preparedOcclusionChunks_.empty()) {
        auto& previous = preparedOcclusionChunks_[&chunk - chunks_.data()];
        auto geometry = buildOcclusionChunk(chunk, *occlusionMaterial_);
        if (previous || geometry) {
            previous = std::move(geometry);
            occlusion_.reset();
        }
    }
}

void TileLayerGraphics::prepareOcclusionMaterial(
    std::shared_ptr<const ludork::engine::materials::MaterialResource> layer)
    const {
    if (occlusionMaterial_ == layer) {
        return;
    }
    std::vector<std::shared_ptr<const Occlusion::Chunk>> prepared;
    if (!layer->path().empty() || hasAnyLightBlockingMaterial_) {
        prepared.resize(chunks_.size());
        if (builtChunkCount_) {
            for (std::size_t i = 0; i < chunks_.size(); ++i) {
                if (builtChunks_[i]) {
                    prepared[i] = buildOcclusionChunk(chunks_[i], *layer);
                }
            }
        }
    }
    preparedOcclusionChunks_ = std::move(prepared);
    occlusionMaterial_ = std::move(layer);
    occlusion_.reset();
}

std::shared_ptr<const TileLayerGraphics::Occlusion>
TileLayerGraphics::getPreparedOcclusion() const {
    if (!occlusion_) {
        auto result = std::make_shared<Occlusion>();
        result->chunks = preparedOcclusionChunks_;
        result->animated.resize(autoTileCurrentFrames_.size());
        for (const auto& geometry : result->chunks) {
            if (geometry) {
                if (!geometry->timed.empty()) {
                    result->timed.push_back(
                        {geometry->bounds, geometry->timed});
                }
                for (const auto& [pool, spans] : geometry->animated) {
                    result->animated[pool].push_back({geometry->bounds, spans});
                }
            }
        }
        occlusion_ = std::move(result);
    }
    return occlusion_;
}

sf::Vector2f TileLayerGraphics::maximumMaterialOffset() const {
    return maximumMaterialOffset_;
}

bool TileLayerGraphics::hasReflectiveMaterial(
    const ludork::engine::materials::MaterialResource* layer,
    const sf::FloatRect& bounds) const {
    const sf::Vector2f offset =
        maximumMaterialOffset_ +
        (layer ? layer->maximumVertexOffset() : sf::Vector2f{});
    const sf::FloatRect expanded{bounds.position - offset,
                                 bounds.size + offset * 2.0f};
    auto& analyses = analysesForLayer(layer);
    const auto reflects = [layer, &analyses, &expanded](const auto& runs) {
        return std::any_of(
            runs.begin(), runs.end(),
            [layer, &analyses, &expanded](const auto& run) {
                return run.bounds.findIntersection(expanded).has_value() &&
                       materialAnalysis(analyses, *run.material, layer)
                           .mayReflect;
            });
    };
    for (const auto& chunk : chunks_) {
        if (!sf::FloatRect(
                 sf::Vector2f(chunk.x, chunk.y) * static_cast<float>(tileSize_),
                 sf::Vector2f(chunk.width, chunk.height) *
                     static_cast<float>(tileSize_))
                 .findIntersection(expanded)) {
            continue;
        }
        if (reflects(chunk.materialRuns)) {
            return true;
        }
        for (const auto& runs : chunk.autoTileMaterialRuns) {
            if (reflects(runs)) {
                return true;
            }
        }
    }
    return false;
}

void TileLayerGraphics::updateAutoTileAnimation(float deltaTime,
                                                float frameInterval) {
    if (autoTileTextures_.empty() || frameInterval <= 0.0f) {
        return;
    }
    autoTileAnimationAccum_ += deltaTime;
    if (autoTileAnimationAccum_ < frameInterval) {
        return;
    }
    int steps = static_cast<int>(autoTileAnimationAccum_ / frameInterval);
    autoTileAnimationAccum_ -= steps * frameInterval;
    for (std::size_t i = 0; i < autoTileTextures_.size(); ++i) {
        int frameCount =
            i < autoTileFrameCounts_.size() ? autoTileFrameCounts_[i] : 1;
        if (frameCount <= 1) {
            continue;
        }
        int previous = autoTileCurrentFrames_[i];
        int next = (previous + steps) % frameCount;
        if (next != previous) {
            ++drawRevision_;
            if (i < autoTileMayBlockLight_.size() &&
                autoTileMayBlockLight_[i]) {
                ++occlusionRevision_;
            }
            autoTileCurrentFrames_[i] = next;
            refreshAutoTileTexCoords(static_cast<int>(i));
        }
    }
}

void TileLayerGraphics::setAnimationTime(float seconds, float frameInterval) {
    if (!std::isfinite(seconds) || !std::isfinite(frameInterval) ||
        frameInterval <= 0.0f) {
        throw std::invalid_argument(
            "Tile animation time must be finite and interval positive");
    }
    const double steps =
        std::floor(static_cast<double>(seconds) / frameInterval);
    for (std::size_t index = 0; index < autoTileCurrentFrames_.size();
         ++index) {
        const int count = index < autoTileFrameCounts_.size()
                              ? autoTileFrameCounts_[index]
                              : 1;
        if (count <= 1) {
            continue;
        }
        const int frame =
            static_cast<int>(std::fmod(std::fmod(steps, count) + count, count));
        if (autoTileCurrentFrames_[index] != frame) {
            ++drawRevision_;
            if (index < autoTileMayBlockLight_.size() &&
                autoTileMayBlockLight_[index]) {
                ++occlusionRevision_;
            }
            autoTileCurrentFrames_[index] = frame;
            refreshAutoTileTexCoords(static_cast<int>(index));
        }
    }
}

void TileLayerGraphics::updateGraphicsBlock(int x, int y,
                                            const TileGrid& tileBlock,
                                            const AutoTileGrid& autoTileBlock) {
    if (tileBlock.empty() || tileBlock.front().empty()) {
        return;
    }
    ++drawRevision_;
    ++occlusionRevision_;
    for (std::size_t row = 0; row < tileBlock.size(); ++row) {
        std::copy(tileBlock[row].begin(), tileBlock[row].end(),
                  tiles_[y + row].begin() + x);
        std::copy(autoTileBlock[row].begin(), autoTileBlock[row].end(),
                  autoTiles_[y + row].begin() + x);
    }
    const int firstX = std::max(0, x - 1) / ChunkSize;
    const int firstY = std::max(0, y - 1) / ChunkSize;
    const int lastX = std::min(static_cast<int>(size_.x) - 1,
                               x + static_cast<int>(tileBlock.front().size())) /
                      ChunkSize;
    const int lastY = std::min(static_cast<int>(size_.y) - 1,
                               y + static_cast<int>(tileBlock.size())) /
                      ChunkSize;
    for (int chunkY = firstY; chunkY <= lastY; ++chunkY) {
        for (int chunkX = firstX; chunkX <= lastX; ++chunkX) {
            const std::size_t index =
                ludork::engine::tilemap_graphics_impl::chunkIndex(
                    chunkX, chunkY, chunkColumns_);
            if (!builtChunks_[index]) {
                continue;
            }
            TileChunk& chunk = chunks_[index];
            chunk.vertexArray.reset();
            buildStaticChunk(chunk);
            buildAutoTileChunk(chunk);
            prepareChunkOcclusion(chunk);
        }
    }
}

void TileLayerGraphics::copyDisplayAutoTileMasks(
    const TileLayerGraphics& source,
    const std::vector<std::vector<sf::Vector2i>>& sources) {
    for (TileChunk& chunk : chunks_) {
        for (std::size_t pool = 0; pool < chunk.autoTileCells.size(); ++pool) {
            for (std::size_t cell = 0; cell < chunk.autoTileCells[pool].size();
                 ++cell) {
                const auto [x, y] = chunk.autoTileCells[pool][cell];
                const sf::Vector2i origin = sources[y][x];
                chunk.autoTileMasks[pool][cell] =
                    ludork::engine::tilemap_graphics_impl::autoTileMask(
                        source.autoTiles_, origin.x, origin.y,
                        static_cast<int>(pool));
            }
            refreshAutoTileTexCoords(chunk, static_cast<int>(pool));
        }
        prepareChunkOcclusion(chunk);
    }
}

void TileLayerGraphics::copyAutoTileAnimation(const TileLayerGraphics& source) {
    autoTileAnimationAccum_ = source.autoTileAnimationAccum_;
    for (std::size_t pool = 0; pool < autoTileCurrentFrames_.size(); ++pool) {
        if (autoTileCurrentFrames_[pool] !=
            source.autoTileCurrentFrames_[pool]) {
            ++drawRevision_;
            if (pool < autoTileMayBlockLight_.size() &&
                autoTileMayBlockLight_[pool]) {
                ++occlusionRevision_;
            }
            autoTileCurrentFrames_[pool] = source.autoTileCurrentFrames_[pool];
            refreshAutoTileTexCoords(static_cast<int>(pool));
        }
    }
}

int TileLayerGraphics::getLastVisibleChunkCount() const {
    return lastVisibleChunkCount_.load(std::memory_order_relaxed);
}

void TileLayerGraphics::draw(sf::RenderTarget& target,
                             sf::RenderStates states) const {
    ludork::engine::materials::MaterialProgramCache::Context context;
    drawMaterial(target, states, materialPrograms_, nullptr,
                 ludork::engine::materials::MaterialCompiler::Pass::Color,
                 context);
}

void TileLayerGraphics::drawMaterial(
    sf::RenderTarget& target, sf::RenderStates states,
    ludork::engine::materials::MaterialProgramCache& programs,
    const ludork::engine::materials::MaterialResource* layer,
    ludork::engine::materials::MaterialCompiler::Pass pass,
    ludork::engine::materials::MaterialProgramCache::Context context) const {
    lastVisibleChunkCount_.store(0, std::memory_order_relaxed);
    states.transform *= getTransform();
    if (chunkColumns_ == 0 || chunkRows_ == 0 || tileSize_ <= 0) {
        return;
    }
    auto visible = ludork::engine::tilemap_graphics_impl::localViewBounds(
        target, states.transform);
    const sf::Vector2f offset =
        maximumMaterialOffset_ +
        (layer ? layer->maximumVertexOffset() : sf::Vector2f{});
    visible.left -= offset.x;
    visible.right += offset.x;
    visible.top -= offset.y;
    visible.bottom += offset.y;
    const ChunkRange range =
        ludork::engine::tilemap_graphics_impl::visibleChunkRange(
            visible, size_, tileSize_, ChunkSize, chunkColumns_, chunkRows_);
    context.tile = true;
    context.cellSize = static_cast<float>(tileSize_);
    context.worldTransform = states.transform;
    context.targetSize = target.getSize();
    const bool transmissionPass =
        pass == ludork::engine::materials::MaterialCompiler::Pass::Transmission;
    const bool hasLayerMaterial = layer != nullptr && !layer->path().empty();
    auto& analyses = analysesForLayer(layer);
    const bool useVertexBuffers = sf::VertexBuffer::isAvailable();
    const auto ensureBuffer =
        [useVertexBuffers](std::unique_ptr<sf::VertexBuffer>& buffer,
                           bool& dirty, const sf::VertexArray& vertices,
                           sf::VertexBuffer::Usage usage) -> sf::VertexBuffer* {
        if (!useVertexBuffers || vertices.getVertexCount() == 0) {
            return nullptr;
        }
        const std::size_t count = vertices.getVertexCount();
        if (!buffer || buffer->getVertexCount() != count) {
            buffer = std::make_unique<sf::VertexBuffer>(
                sf::PrimitiveType::Triangles, usage);
            if (!buffer->create(count)) {
                buffer.reset();
                return nullptr;
            }
            dirty = true;
        }
        if (dirty) {
            if (!buffer->update(&vertices[0], count, 0)) {
                buffer.reset();
                return nullptr;
            }
            dirty = false;
        }
        return buffer.get();
    };
    const auto drawRuns = [&](const sf::VertexArray& vertices,
                              sf::VertexBuffer* buffer,
                              const std::vector<TileChunk::MaterialRun>& runs) {
        for (const auto& run : runs) {
            if (transmissionPass) {
                const bool blocks =
                    hasLayerMaterial
                        ? materialAnalysis(analyses, *run.material, layer)
                              .mayBlockLight
                        : run.mayBlockLight;
                if (!blocks) {
                    continue;
                }
            }
            context.textureSize = run.texture->getSize();
            const auto program =
                programs.bind(*run.material, {}, layer, {}, pass, context);
            sf::RenderStates drawStates = states;
            drawStates.shader = program.get();
            drawStates.texture = run.texture.get();
            if (buffer != nullptr) {
                target.draw(*buffer, run.first, run.count, drawStates);
            } else {
                target.draw(&vertices[run.first], run.count,
                            sf::PrimitiveType::Triangles, drawStates);
            }
        }
    };
    int submitted = 0;
    for (int y = range.firstY; y <= range.lastY; ++y) {
        for (int x = range.firstX; x <= range.lastX; ++x) {
            const auto& chunk =
                chunks_[ludork::engine::tilemap_graphics_impl::chunkIndex(
                    x, y, chunkColumns_)];
            if (chunk.vertexArray && !chunk.materialRuns.empty()) {
                sf::VertexBuffer* buffer = ensureBuffer(
                    chunk.vertexBuffer, chunk.vertexBufferDirty,
                    *chunk.vertexArray, sf::VertexBuffer::Usage::Static);
                drawRuns(*chunk.vertexArray, buffer, chunk.materialRuns);
            }
            if (!chunk.materialRuns.empty() ||
                std::any_of(chunk.autoTileMaterialRuns.begin(),
                            chunk.autoTileMaterialRuns.end(),
                            [](const auto& runs) {
                                return !runs.empty();
                            })) {
                ++submitted;
            }
        }
    }
    for (std::size_t pool = 0; pool < autoTileTextures_.size(); ++pool) {
        for (int y = range.firstY; y <= range.lastY; ++y) {
            for (int x = range.firstX; x <= range.lastX; ++x) {
                const auto& chunk =
                    chunks_[ludork::engine::tilemap_graphics_impl::chunkIndex(
                        x, y, chunkColumns_)];
                if (pool < chunk.autoTileVertexArrays.size() &&
                    chunk.autoTileVertexArrays[pool] &&
                    !chunk.autoTileMaterialRuns[pool].empty()) {
                    if (chunk.autoTileVertexBuffers.size() <
                        chunk.autoTileVertexArrays.size()) {
                        chunk.autoTileVertexBuffers.resize(
                            chunk.autoTileVertexArrays.size());
                    }
                    if (chunk.autoTileBufferDirty.size() <
                        chunk.autoTileVertexArrays.size()) {
                        chunk.autoTileBufferDirty.resize(
                            chunk.autoTileVertexArrays.size(), true);
                    }
                    bool dirty = chunk.autoTileBufferDirty[pool];
                    sf::VertexBuffer* buffer =
                        ensureBuffer(chunk.autoTileVertexBuffers[pool], dirty,
                                     *chunk.autoTileVertexArrays[pool],
                                     sf::VertexBuffer::Usage::Dynamic);
                    chunk.autoTileBufferDirty[pool] = dirty;
                    drawRuns(*chunk.autoTileVertexArrays[pool], buffer,
                             chunk.autoTileMaterialRuns[pool]);
                }
            }
        }
    }
    lastVisibleChunkCount_.store(submitted, std::memory_order_relaxed);
}

void TileLayerGraphics::buildAllChunks() {
    while (!buildNextChunk()) {}
}

bool TileLayerGraphics::buildNextChunk() {
    if (buildComplete_) {
        return true;
    }
    while (nextBuildChunk_ < builtChunks_.size() &&
           builtChunks_[nextBuildChunk_]) {
        ++nextBuildChunk_;
    }
    if (nextBuildChunk_ >= chunks_.size()) {
        buildComplete_ = true;
        return true;
    }
    const int chunkX = static_cast<int>(
        nextBuildChunk_ % static_cast<std::size_t>(chunkColumns_));
    const int chunkY = static_cast<int>(
        nextBuildChunk_ / static_cast<std::size_t>(chunkColumns_));
    return buildChunk(chunkX, chunkY);
}

bool TileLayerGraphics::buildChunk(int chunkX, int chunkY) {
    if (chunkX < 0 || chunkX >= chunkColumns_ || chunkY < 0 ||
        chunkY >= chunkRows_) {
        throw std::out_of_range(
            "Tile layer chunk coordinates are out of range");
    }
    const std::size_t index = ludork::engine::tilemap_graphics_impl::chunkIndex(
        chunkX, chunkY, chunkColumns_);
    if (builtChunks_[index]) {
        return buildComplete_;
    }
    TileChunk& chunk = chunks_[index];
    buildStaticChunk(chunk);
    buildAutoTileChunk(chunk);
    prepareChunkOcclusion(chunk);
    builtChunks_[index] = true;
    ++builtChunkCount_;
    ++drawRevision_;
    ++occlusionRevision_;
    while (nextBuildChunk_ < builtChunks_.size() &&
           builtChunks_[nextBuildChunk_]) {
        ++nextBuildChunk_;
    }
    buildComplete_ = builtChunkCount_ == chunks_.size();
    return buildComplete_;
}

bool TileLayerGraphics::isChunkBuilt(int chunkX, int chunkY) const {
    if (chunkX < 0 || chunkX >= chunkColumns_ || chunkY < 0 ||
        chunkY >= chunkRows_) {
        throw std::out_of_range(
            "Tile layer chunk coordinates are out of range");
    }
    const std::size_t index = ludork::engine::tilemap_graphics_impl::chunkIndex(
        chunkX, chunkY, chunkColumns_);
    return builtChunks_[index];
}

bool TileLayerGraphics::isCellBuilt(const sf::Vector2i& position) const {
    if (!inBounds(position)) {
        return false;
    }
    return isChunkBuilt(position.x / ChunkSize, position.y / ChunkSize);
}

bool TileLayerGraphics::isBuildComplete() const {
    return buildComplete_;
}

std::size_t TileLayerGraphics::getDrawRevision() const {
    return drawRevision_;
}

std::size_t TileLayerGraphics::getOcclusionRevision() const {
    return occlusionRevision_;
}

void TileLayerGraphics::writePendingBlock(int x, int y,
                                          const TileGrid& tileBlock,
                                          const AutoTileGrid& autoTileBlock) {
    if (tileBlock.empty() || tileBlock.front().empty()) {
        return;
    }
    const int blockWidth = static_cast<int>(tileBlock.front().size());
    const int blockHeight = static_cast<int>(tileBlock.size());
    const int firstChunkX = x / ChunkSize;
    const int firstChunkY = y / ChunkSize;
    const int lastChunkX = (x + blockWidth - 1) / ChunkSize;
    const int lastChunkY = (y + blockHeight - 1) / ChunkSize;
    for (int chunkY = firstChunkY; chunkY <= lastChunkY; ++chunkY) {
        for (int chunkX = firstChunkX; chunkX <= lastChunkX; ++chunkX) {
            const std::size_t index =
                ludork::engine::tilemap_graphics_impl::chunkIndex(
                    chunkX, chunkY, chunkColumns_);
            if (builtChunks_[index]) {
                throw std::logic_error(
                    "Tile layer block overlaps an already built chunk");
            }
        }
    }
    const std::size_t destinationX = static_cast<std::size_t>(x);
    const std::size_t destinationY = static_cast<std::size_t>(y);
    for (std::size_t row = 0; row < tileBlock.size(); ++row) {
        std::copy(tileBlock[row].begin(), tileBlock[row].end(),
                  tiles_[destinationY + row].begin() + destinationX);
        std::copy(autoTileBlock[row].begin(), autoTileBlock[row].end(),
                  autoTiles_[destinationY + row].begin() + destinationX);
    }
}

void TileLayerGraphics::buildStaticChunk(TileChunk& chunk) {
    chunk.materialRuns.clear();
    chunk.vertexArray.reset();
    chunk.vertexBuffer.reset();
    chunk.vertexBufferDirty = true;
    chunk.tileVertexOffsets.assign(
        static_cast<std::size_t>(std::max(0, chunk.width * chunk.height)), -1);
    if (texture_ == nullptr || tileSize_ <= 0) {
        return;
    }
    const int columns = static_cast<int>(texture_->getSize().x) / tileSize_;
    if (columns <= 0) {
        return;
    }
    const int tileCountLimit = getTilesetTileCount();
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
            const std::optional<int>& tileNumberValue = tiles_[y][x];
            if (!tileNumberValue.has_value()) {
                continue;
            }
            const int tileNumber = *tileNumberValue;
            if (tileNumber < 0 || tileNumber >= tileCountLimit) {
                continue;
            }
            const auto resource = materialResources_.find(tileNumber);
            const auto& selected = resource == materialResources_.end()
                                       ? defaultMaterial_
                                       : resource->second;
            const auto blockIt = tileMayBlockLight_.find(tileNumber);
            const bool blocks = blockIt == tileMayBlockLight_.end()
                                    ? defaultMayBlockLight_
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
            const int textureX = cell.tileNumber % columns;
            const int textureY = cell.tileNumber / columns;
            const auto positions =
                ludork::engine::tilemap_graphics_impl::rectangleVertices(
                    cell.x * tileSize_, cell.y * tileSize_,
                    (cell.x + 1) * tileSize_, (cell.y + 1) * tileSize_);
            const auto textureCoordinates =
                ludork::engine::tilemap_graphics_impl::rectangleVertices(
                    textureX * tileSize_, textureY * tileSize_,
                    (textureX + 1) * tileSize_, (textureY + 1) * tileSize_);
            const sf::FloatRect cellBounds{
                {static_cast<float>(cell.x * tileSize_),
                 static_cast<float>(cell.y * tileSize_)},
                sf::Vector2f(tileSize_, tileSize_)};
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
        chunk.materialRuns.push_back({runStart, cursor - runStart,
                                      group.material, texture_, runBounds,
                                      group.mayBlockLight});
    }
}

void TileLayerGraphics::buildAutoTileChunk(TileChunk& chunk) {
    const std::size_t poolSize = autoTileTextures_.size();
    chunk.autoTileVertexArrays.clear();
    chunk.autoTileVertexArrays.resize(poolSize);
    chunk.autoTileVertexBuffers.clear();
    chunk.autoTileVertexBuffers.resize(poolSize);
    chunk.autoTileBufferDirty.assign(poolSize, true);
    chunk.autoTileMaterialRuns.assign(poolSize, {});
    chunk.autoTileCells.assign(poolSize, {});
    chunk.autoTileMasks.assign(poolSize, {});
    if (poolSize == 0 || autoTiles_.empty()) {
        return;
    }
    for (int y = chunk.y; y < chunk.y + chunk.height; ++y) {
        for (int x = chunk.x; x < chunk.x + chunk.width; ++x) {
            const std::optional<int> poolIndexValue =
                getAutoTileIndex(sf::Vector2i(x, y));
            if (!poolIndexValue.has_value()) {
                continue;
            }
            const int poolIndex = *poolIndexValue;
            if (poolIndex < 0 || poolIndex >= static_cast<int>(poolSize)) {
                continue;
            }
            const int mask =
                ludork::engine::tilemap_graphics_impl::autoTileMask(
                    autoTiles_, x, y, poolIndex);
            chunk.autoTileCells[poolIndex].push_back({x, y});
            chunk.autoTileMasks[poolIndex].push_back(mask);
        }
    }
    for (std::size_t poolIndex = 0; poolIndex < poolSize; ++poolIndex) {
        const std::size_t cellCount = chunk.autoTileCells[poolIndex].size();
        if (cellCount == 0) {
            continue;
        }
        chunk.autoTileVertexArrays[poolIndex] =
            std::make_unique<sf::VertexArray>(sf::PrimitiveType::Triangles,
                                              cellCount * 4 * 6);
        for (std::size_t cell = 0; cell < cellCount; ++cell) {
            const int cellX = chunk.autoTileCells[poolIndex][cell].first;
            const int cellY = chunk.autoTileCells[poolIndex][cell].second;
            const int half = tileSize_ / 2;
            for (int quadrant = 0; quadrant < 4; ++quadrant) {
                const int quadrantX = quadrant % 2;
                const int quadrantY = quadrant / 2;
                const float left =
                    static_cast<float>(cellX * tileSize_ + quadrantX * half);
                const float top =
                    static_cast<float>(cellY * tileSize_ + quadrantY * half);
                const float right = left + static_cast<float>(half);
                const float bottom = top + static_cast<float>(half);
                const std::size_t base = (cell * 4 + quadrant) * 6;
                sf::VertexArray& vertices =
                    *chunk.autoTileVertexArrays[poolIndex];
                const auto positions =
                    ludork::engine::tilemap_graphics_impl::rectangleVertices(
                        left, top, right, bottom);
                for (std::size_t vertex = 0; vertex < positions.size();
                     ++vertex) {
                    vertices[base + vertex].position = positions[vertex];
                }
            }
        }
        refreshAutoTileTexCoords(chunk, static_cast<int>(poolIndex));
    }
}

void TileLayerGraphics::refreshAutoTileTexCoords(int poolIndex) {
    if (poolIndex < 0 ||
        poolIndex >= static_cast<int>(autoTileTextures_.size())) {
        return;
    }
    for (TileChunk& chunk : chunks_) {
        refreshAutoTileTexCoords(chunk, poolIndex);
    }
}

void TileLayerGraphics::refreshAutoTileTexCoords(TileChunk& chunk,
                                                 int poolIndex) {
    if (poolIndex < 0 ||
        poolIndex >= static_cast<int>(chunk.autoTileVertexArrays.size())) {
        return;
    }
    sf::VertexArray* vertices = chunk.autoTileVertexArrays[poolIndex].get();
    if (vertices == nullptr) {
        return;
    }
    const int half = tileSize_ / 2;
    int frameCount = poolIndex < static_cast<int>(autoTileFrameCounts_.size())
                         ? autoTileFrameCounts_[poolIndex]
                         : 1;
    if (frameCount <= 0) {
        frameCount = 1;
    }
    const int frame = autoTileCurrentFrames_[poolIndex] % frameCount;
    if (!autoTileAtlases_[poolIndex]) {
        return;
    }
    auto& runs = chunk.autoTileMaterialRuns[poolIndex];
    runs.clear();
    const bool blocksLight =
        static_cast<std::size_t>(poolIndex) < autoTileMayBlockLight_.size() &&
        autoTileMayBlockLight_[static_cast<std::size_t>(poolIndex)];
    const std::vector<int>& masks = chunk.autoTileMasks[poolIndex];
    for (std::size_t cell = 0; cell < masks.size(); ++cell) {
        const auto& atlasFrame =
            autoTileAtlases_[poolIndex]->frame(masks[cell], frame);
        const auto& cellPosition = chunk.autoTileCells[poolIndex][cell];
        const sf::FloatRect cellBounds{
            sf::Vector2f(cellPosition.first, cellPosition.second) *
                static_cast<float>(tileSize_),
            sf::Vector2f(tileSize_, tileSize_)};
        if (!runs.empty() && runs.back().texture == atlasFrame.texture) {
            runs.back().count += 24;
            runs.back().bounds = combinedBounds(runs.back().bounds, cellBounds);
        } else {
            runs.push_back({cell * 24, 24, autoTileMaterials_[poolIndex],
                            atlasFrame.texture, cellBounds, blocksLight});
        }
        for (int quadrant = 0; quadrant < 4; ++quadrant) {
            const int sourceX =
                atlasFrame.rectangle.position.x + quadrant % 2 * half;
            const int sourceY =
                atlasFrame.rectangle.position.y + quadrant / 2 * half;
            const float left = static_cast<float>(sourceX);
            const float top = static_cast<float>(sourceY);
            const float right = left + static_cast<float>(half);
            const float bottom = top + static_cast<float>(half);
            const std::size_t base = (cell * 4 + quadrant) * 6;
            const auto coordinates =
                ludork::engine::tilemap_graphics_impl::rectangleVertices(
                    left, top, right, bottom);
            for (std::size_t vertex = 0; vertex < coordinates.size();
                 ++vertex) {
                (*vertices)[base + vertex].texCoords = coordinates[vertex];
            }
        }
    }
    if (static_cast<std::size_t>(poolIndex) <
        chunk.autoTileBufferDirty.size()) {
        chunk.autoTileBufferDirty[static_cast<std::size_t>(poolIndex)] = true;
    }
}

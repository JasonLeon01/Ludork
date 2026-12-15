#include <BatchWorkerPool.hpp>
#include <FileWorkers.hpp>
#include <Graphics/AutoTileAtlas.hpp>
#include <Graphics/TilemapGraphics.hpp>
#include <Runtime/RuntimeDataReader.hpp>
#include "TilemapGraphics/ChunkBuilder.hpp"
#include "TilemapGraphics/ChunkMeshImpl.hpp"
#include "TileLayerGraphicsImpl.hpp"
#include "TilemapGraphics/RenderImpl.hpp"
#include <SFML/Graphics/PrimitiveType.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <variant>

using ludork::engine::tilemap_graphics_impl::ChunkMeshImpl;
using ludork::engine::tilemap_graphics_impl::ChunkRange;
using ludork::engine::tilemap_graphics_impl::TileChunk;
using ludork::engine::tilemap_graphics_impl::TileMaterial;

namespace {

template <typename T>
const T& tileValue(const std::unordered_map<int, T>& entries, int index) {
    static const T empty{};
    const auto found = entries.find(index);
    return found == entries.end() ? empty : found->second;
}

auto materialKey(const TileMaterial& material) {
    namespace reader = ludork::runtime::value_reader;
    const auto& surface = material.surfaceProperties;
    std::vector<std::variant<float, bool, std::string>> values;
    // Use declaration order and shader precision, including inherited defaults.
    for (const auto& parameter : material.resource->parameters()) {
        const auto* overrideValue =
            reader::findValue(material.parameters, parameter.id);
        const auto& value =
            overrideValue ? *overrideValue : parameter.defaultValue;
        if (const auto* array = value.getIf<RuntimeData::Array>()) {
            for (const auto& component : *array) {
                values.emplace_back(
                    reader::requireFloat(component, parameter.id));
            }
        } else if (const auto* texture = value.getIf<std::string>()) {
            values.emplace_back(*texture);
        } else if (const auto* flag = value.getIf<bool>()) {
            values.emplace_back(*flag);
        } else {
            values.emplace_back(reader::requireFloat(value, parameter.id));
        }
    }
    return std::tuple{material.resource,      surface.hue,
                      surface.opacity,        surface.lightBlock,
                      surface.lightingWeight, std::move(values)};
}

bool sameMaterial(const ChunkMeshImpl::Material& left,
                  const ChunkMeshImpl::Material& right) {
    return left == right || materialKey(*left) == materialKey(*right);
}

}  // namespace

TileLayerGraphics::TileLayerGraphics(
    int width, int height, int tileSize, std::shared_ptr<sf::Texture> texture,
    const TileLayerData& data,
    const std::vector<std::shared_ptr<sf::Texture>>& autoTileTextures,
    const std::vector<int>& autoTileFrameCounts, bool deferred)
    : TileLayerGraphics(width, height, tileSize, std::move(texture), data,
                        autoTileTextures, autoTileFrameCounts, deferred,
                        nullptr, data.tiles, data.autoTiles) {}

TileLayerGraphics::TileLayerGraphics(
    int width, int height, int tileSize, std::shared_ptr<sf::Texture> texture,
    const TileLayerData& data,
    const std::vector<std::shared_ptr<sf::Texture>>& autoTileTextures,
    const std::vector<int>& autoTileFrameCounts, bool deferred,
    const TileLayerGraphics* displaySource, TileGrid tiles,
    AutoTileGrid autoTiles)
    : impl_(std::make_unique<Impl>()),
      texture_(std::move(texture)),
      size_(static_cast<float>(width), static_cast<float>(height)),
      tileSize_(tileSize),
      tiles_(std::move(tiles)),
      passable_(data.layerTileset.passable),
      autoTiles_(std::move(autoTiles)),
      autoTilePool_(data.autoTilePool),
      autoTileTextures_(autoTileTextures),
      autoTileFrameCounts_(autoTileFrameCounts),
      autoTileAnimationAccum_(0.0f) {
    if (displaySource) {
        impl_->resources = displaySource->impl_->resources;
        hasAnyLightBlockingMaterial_ =
            displaySource->hasAnyLightBlockingMaterial_;
        maximumMaterialOffset_ = displaySource->maximumMaterialOffset_;
        baseAnalyses_ = displaySource->baseAnalyses_;
        autoTileAtlases_ = displaySource->autoTileAtlases_;
        autoTileCurrentFrames_ = displaySource->autoTileCurrentFrames_;
        autoTileAnimationAccum_ = displaySource->autoTileAnimationAccum_;
    } else {
        auto resources = std::make_shared<ChunkMeshImpl::Resources>();
        std::map<decltype(materialKey(TileMaterial{})), ChunkMeshImpl::Material>
            instances;
        const auto instance = [&](const std::string& path,
                                  const SurfaceProperties& surface,
                                  const RuntimeData::Map& parameters) {
            surface.validate();
            const auto resource =
                ludork::engine::materials::MaterialResource::load(path);
            resource->validateParameters(parameters);
            TileMaterial material{resource, surface, parameters};
            auto [it, inserted] = instances.try_emplace(materialKey(material));
            if (inserted) {
                it->second =
                    std::make_shared<const TileMaterial>(std::move(material));
                const auto analysis =
                    materialAnalysis(baseAnalyses_, *it->second, nullptr);
                hasAnyLightBlockingMaterial_ |= analysis.mayBlockLight;
                const auto maximum = resource->maximumVertexOffset();
                maximumMaterialOffset_.x =
                    std::max(maximumMaterialOffset_.x, maximum.x);
                maximumMaterialOffset_.y =
                    std::max(maximumMaterialOffset_.y, maximum.y);
            }
            return it->second;
        };
        resources->defaultMaterial = instance({}, {}, {});
        const auto& tileset = data.layerTileset;
        for (const auto& [index, path] : tileset.materials) {
            if (path.empty()) {
                throw std::invalid_argument(
                    "Tileset material paths must not be empty");
            }
            resources->materials.try_emplace(index);
        }
        for (const auto& [index, _] : tileset.surfaceProperties) {
            resources->materials.try_emplace(index);
        }
        for (const auto& [index, _] : tileset.materialParameters) {
            resources->materials.try_emplace(index);
        }
        for (auto& [index, material] : resources->materials) {
            if (index < 0 || index >= getTilesetTileCount()) {
                throw std::invalid_argument(
                    "Tileset material is outside the texture: " +
                    std::to_string(index));
            }
            material = instance(tileValue(tileset.materials, index),
                                tileValue(tileset.surfaceProperties, index),
                                tileValue(tileset.materialParameters, index));
        }
        std::erase_if(resources->materials, [&](const auto& entry) {
            return entry.second == resources->defaultMaterial;
        });
        for (const auto& tile : autoTilePool_) {
            resources->autoMaterials.push_back(
                instance(tile.material, tile.surfaceProperties,
                         tile.materialParameters));
            resources->autoPassable.push_back(tile.passable);
        }
        autoTileAtlases_ = ludork::engine::AutoTileAtlas::forLayer(
            autoTilePool_.size(), tileSize_, autoTileTextures_,
            autoTileFrameCounts_);
        autoTileCurrentFrames_.assign(autoTileTextures_.size(), 0);
        resources->tileSize = tileSize_;
        resources->passable = passable_;
        resources->baseAnalyses = baseAnalyses_;
        resources->frameCounts = autoTileFrameCounts_;
        for (const auto& atlas : autoTileAtlases_) {
            if (!atlas) {
                resources->layouts.emplace_back();
                continue;
            }
            auto layouts = std::make_shared<
                std::array<ludork::engine::AutoTileAtlas::Layout, 256>>();
            for (int mask = 0; mask < 256; ++mask) {
                (*layouts)[mask] = atlas->layout(mask, 0);
            }
            resources->layouts.push_back(std::move(layouts));
        }
        impl_->resources = std::move(resources);
    }
    initChunks();
    if (deferred) {
        buildComplete_ = chunks_.empty();
    } else {
        buildAllChunks();
    }
}

TileLayerGraphics::~TileLayerGraphics() {
    cancelChunkBuilds();
}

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

bool TileLayerGraphics::hasTileContent(const sf::Vector2i& position) const {
    if (!inBounds(position)) {
        return false;
    }
    const auto& chunk =
        chunks_[ludork::engine::tilemap_graphics_impl::chunkIndex(
            position.x / ChunkSize, position.y / ChunkSize, chunkColumns_)];
    if (!chunk.terrainFlags.empty()) {
        return (chunk.terrainFlags[(position.y - chunk.y) * chunk.width +
                                   position.x - chunk.x] &
                1U) != 0;
    }
    return get(position).has_value() || getAutoTileIndex(position).has_value();
}

bool TileLayerGraphics::isPassable(const sf::Vector2i& position) const {
    if (!inBounds(position)) {
        return false;
    }
    const auto& chunk =
        chunks_[ludork::engine::tilemap_graphics_impl::chunkIndex(
            position.x / ChunkSize, position.y / ChunkSize, chunkColumns_)];
    if (!chunk.terrainFlags.empty()) {
        return (chunk.terrainFlags[(position.y - chunk.y) * chunk.width +
                                   position.x - chunk.x] &
                2U) != 0;
    }
    if (const auto index = getAutoTileIndex(position)) {
        return autoTilePool_[*index].passable;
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
    if (const auto index = getAutoTileIndex(position)) {
        return autoTilePool_[*index].material;
    }
    auto tileNumber = get(position);
    if (!tileNumber.has_value()) {
        return std::nullopt;
    }
    const int index = tileNumber.value();
    if (index < 0 || index >= getTilesetTileCount()) {
        return std::nullopt;
    }
    return impl_->resources->materialAt(index)->resource->path();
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
        return impl_->resources->autoTileMayBlockLight(*autoIndex);
    }
    const auto tileNumber = get(position);
    if (!tileNumber.has_value()) {
        return false;
    }
    const int index = *tileNumber;
    if (index < 0 || index >= getTilesetTileCount()) {
        return false;
    }
    return baseAnalyses_.at(impl_->resources->materialAt(index).get())
        .mayBlockLight;
}

const std::vector<int>& TileLayerGraphics::getOcclusionFrames() const {
    return autoTileCurrentFrames_;
}

bool TileLayerGraphics::hasSameOcclusionResources(
    const TileLayerGraphics& other) const {
    if (size_ != other.size_ || tileSize_ != other.tileSize_ ||
        texture_ != other.texture_ ||
        autoTileAtlases_ != other.autoTileAtlases_ ||
        autoTileTextures_ != other.autoTileTextures_ ||
        autoTileFrameCounts_ != other.autoTileFrameCounts_) {
        return false;
    }
    const auto& left = *impl_->resources;
    const auto& right = *other.impl_->resources;
    return &left == &right ||
           (sameMaterial(left.defaultMaterial, right.defaultMaterial) &&
            left.materials.size() == right.materials.size() &&
            std::all_of(left.materials.begin(), left.materials.end(),
                        [&right](const auto& item) {
                            const auto found = right.materials.find(item.first);
                            return found != right.materials.end() &&
                                   sameMaterial(item.second, found->second);
                        }) &&
            std::equal(left.autoMaterials.begin(), left.autoMaterials.end(),
                       right.autoMaterials.begin(), right.autoMaterials.end(),
                       sameMaterial));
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

const TileLayerGraphics::MaterialAnalyses&
TileLayerGraphics::prepareChunkAnalyses(
    const TileChunk& chunk,
    const ludork::engine::materials::MaterialResource* layer) const {
    auto& analyses = analysesForLayer(layer);
    for (const auto& run : chunk.materialRuns) {
        materialAnalysis(analyses, *run.material, layer);
    }
    for (const auto& batch : chunk.autoTiles) {
        if (!batch.runs.empty()) {
            materialAnalysis(analyses, *batch.runs.front().material, layer);
        }
    }
    return analyses;
}

ludork::engine::materials::MaterialCompiler::Analysis
TileLayerGraphics::materialAnalysis(
    MaterialAnalyses& analyses, const TileMaterial& material,
    const ludork::engine::materials::MaterialResource* layer) {
    const auto found = analyses.find(&material);
    if (found != analyses.end()) {
        return found->second;
    }
    const auto result = ludork::engine::materials::MaterialCompiler::analyse(
        *material.resource, material.parameters, layer, {},
        material.surfaceProperties);
    analyses.emplace(&material, result);
    return result;
}

void TileLayerGraphics::prepareChunkOcclusion(const TileChunk& chunk) {
    if (!preparedOcclusionChunks_.empty()) {
        auto& previous = preparedOcclusionChunks_[&chunk - chunks_.data()];
        auto geometry = ChunkMeshImpl::buildOcclusion(
            chunk, tileSize_, autoTileFrameCounts_,
            prepareChunkAnalyses(chunk, occlusionMaterial_.get()));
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
            std::vector<std::size_t> builtIndices;
            builtIndices.reserve(builtChunkCount_);
            for (std::size_t i = 0; i < chunks_.size(); ++i) {
                if (builtChunks_[i]) {
                    builtIndices.push_back(i);
                }
            }
            for (const auto index : builtIndices) {
                prepareChunkAnalyses(chunks_[index], layer.get());
            }
            const auto& analyses = analysesForLayer(layer.get());
            impl_->pool.run(builtIndices.size(), [&](std::size_t i) {
                const auto index = builtIndices[i];
                prepared[index] = ChunkMeshImpl::buildOcclusion(
                    chunks_[index], tileSize_, autoTileFrameCounts_, analyses);
            });
        }
    }
    impl_->cancelAll();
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

std::vector<TileLayerGraphics::ReflectionSegment>
TileLayerGraphics::reflectionSegments(
    const ludork::engine::materials::MaterialResource* layer) const {
    auto& analyses = analysesForLayer(layer);
    std::vector<ReflectionSegment> cells;
    const auto collect = [&](const auto& runs, const auto& positionAt) {
        for (const auto& run : runs) {
            const auto analysis =
                materialAnalysis(analyses, *run.material, layer);
            if (!analysis.mayReflect) {
                continue;
            }
            for (std::size_t i = run.firstCell;
                 i < run.firstCell + run.cellCount; ++i) {
                const sf::Vector2i pos = positionAt(i);
                cells.push_back(
                    {pos.x, pos.y, pos.y + 1, analysis.reflectUpwards});
            }
        }
    };
    for (const auto& chunk : chunks_) {
        collect(chunk.materialRuns, [&](std::size_t i) {
            return sf::Vector2i((*chunk.vertexArray)[i * 6].position) /
                   tileSize_;
        });
        for (const auto& batch : chunk.autoTiles) {
            collect(batch.runs, [&](std::size_t i) {
                return batch.cells[i].position;
            });
        }
    }
    std::sort(cells.begin(), cells.end(), [](const auto& a, const auto& b) {
        return std::tie(a.x, a.upwards, a.top) <
               std::tie(b.x, b.upwards, b.top);
    });
    std::vector<ReflectionSegment> segments;
    for (const auto& cell : cells) {
        if (!segments.empty() && segments.back().x == cell.x &&
            segments.back().upwards == cell.upwards &&
            cell.top <= segments.back().bottom) {
            segments.back().bottom =
                std::max(segments.back().bottom, cell.bottom);
        } else {
            segments.push_back(cell);
        }
    }
    return segments;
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
            if (impl_->resources->autoTileMayBlockLight(i)) {
                ++occlusionRevision_;
            }
            autoTileCurrentFrames_[i] = next;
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
            if (impl_->resources->autoTileMayBlockLight(index)) {
                ++occlusionRevision_;
            }
            autoTileCurrentFrames_[index] = frame;
        }
    }
}

void TileLayerGraphics::Impl::cancel(std::size_t index) {
    auto found = pending.find(index);
    if (found != pending.end()) {
        found->second.task->cancel();
        pending.erase(found);
    }
}

void TileLayerGraphics::Impl::cancelAll() {
    for (const auto& [_, request] : pending) {
        request.task->cancel();
    }
    pending.clear();
}

void TileLayerGraphics::cancelChunkBuilds() {
    impl_->cancelAll();
}

std::size_t TileLayerGraphics::checkedChunkIndex(int x, int y) const {
    if (x < 0 || x >= chunkColumns_ || y < 0 || y >= chunkRows_) {
        throw std::out_of_range(
            "Tile layer chunk coordinates are out of range");
    }
    return ludork::engine::tilemap_graphics_impl::chunkIndex(x, y,
                                                             chunkColumns_);
}

void TileLayerGraphics::invalidateChunkBuilds(int x, int y, int width,
                                              int height) {
    if (impl_->pending.empty()) {
        return;
    }
    const int right = std::min(int(size_.x) - 1, x + width) / ChunkSize;
    const int bottom = std::min(int(size_.y) - 1, y + height) / ChunkSize;
    for (int cy = std::max(0, y - 1) / ChunkSize; cy <= bottom; ++cy) {
        for (int cx = std::max(0, x - 1) / ChunkSize; cx <= right; ++cx) {
            impl_->cancel(ludork::engine::tilemap_graphics_impl::chunkIndex(
                cx, cy, chunkColumns_));
        }
    }
}

std::shared_ptr<ChunkMeshImpl> TileLayerGraphics::captureChunk(
    std::size_t index, const TileLayerGraphics* source,
    const std::vector<std::vector<sf::Vector2i>>* sources) const {
    auto mesh = std::make_shared<ChunkMeshImpl>();
    mesh->resources = impl_->resources;
    mesh->layer = occlusionMaterial_;
    mesh->chunk.textureColumns =
        texture_ && tileSize_ > 0 ? int(texture_->getSize().x) / tileSize_ : 0;
    mesh->tileCount = getTilesetTileCount();
    mesh->prepareOcclusion = !preparedOcclusionChunks_.empty();
    const bool collectAnalyses =
        mesh->prepareOcclusion && !mesh->layer->path().empty();
    TileChunk& out = mesh->chunk;
    const TileChunk& bounds = chunks_[index];
    out.x = bounds.x;
    out.y = bounds.y;
    out.width = bounds.width;
    out.height = bounds.height;
    mesh->tileIds.reserve(out.width * out.height);
    if (!autoTileAtlases_.empty()) {
        mesh->neighbourhood.resize(out.height + 2);
        const int x0 = std::max(0, out.x - 1);
        for (int dy = -1; dy <= out.height; ++dy) {
            auto& row = mesh->neighbourhood[dy + 1];
            row.resize(out.width + 2);
            const int y = dy + out.y;
            if (y < 0 || y >= static_cast<int>(autoTiles_.size())) {
                continue;
            }
            const auto& raw = autoTiles_[y];
            const int end =
                std::min(static_cast<int>(raw.size()), out.x + out.width + 1);
            if (end > x0) {
                std::copy(raw.begin() + x0, raw.begin() + end,
                          row.begin() + (x0 - out.x + 1));
            }
        }
    }
    auto& analyses = analysesForLayer(mesh->layer.get());
    const auto remember = [&](const ChunkMeshImpl::Material& material) {
        if (!mesh->analyses.contains(material.get())) {
            mesh->analyses.emplace(
                material.get(),
                materialAnalysis(analyses, *material, mesh->layer.get()));
        }
    };
    for (int y = out.y; y < out.y + out.height; ++y) {
        if (static_cast<std::size_t>(y) < tiles_.size() &&
            static_cast<std::size_t>(out.x + out.width) <= tiles_[y].size()) {
            mesh->tileIds.insert(mesh->tileIds.end(), tiles_[y].begin() + out.x,
                                 tiles_[y].begin() + out.x + out.width);
        } else {
            for (int x = out.x; x < out.x + out.width; ++x) {
                mesh->tileIds.push_back(get({x, y}));
            }
        }
        if (!sources && !collectAnalyses) {
            continue;
        }
        for (int x = out.x; x < out.x + out.width; ++x) {
            const auto pool = getAutoTileIndex({x, y});
            if (sources) {
                const auto origin = (*sources)[y][x];
                mesh->displayMasks.push_back(
                    pool ? ludork::engine::tilemap_graphics_impl::autoTileMask(
                               source->autoTiles_, origin.x, origin.y, *pool)
                         : 0);
            }
            if (collectAnalyses) {
                if (pool &&
                    static_cast<std::size_t>(*pool) < autoTileAtlases_.size() &&
                    autoTileAtlases_[*pool]) {
                    remember(mesh->resources->autoMaterials[*pool]);
                }
                const auto tile =
                    mesh->tileIds[(y - out.y) * out.width + x - out.x];
                if (tile && *tile >= 0 && *tile < mesh->tileCount) {
                    remember(mesh->resources->materialAt(*tile));
                }
            }
        }
    }
    return mesh;
}

void TileLayerGraphics::commitChunk(
    std::size_t index, TileChunk chunk,
    std::shared_ptr<const Occlusion::Chunk> geometry) {
    chunks_[index] = std::move(chunk);
    ++geometryRevision_;
    if (!preparedOcclusionChunks_.empty()) {
        auto& previous = preparedOcclusionChunks_[index];
        if (previous || geometry) {
            previous = std::move(geometry);
            occlusion_.reset();
        }
    }
    if (!builtChunks_[index]) {
        builtChunks_[index] = true;
        ++builtChunkCount_;
        ++drawRevision_;
        ++occlusionRevision_;
        while (nextBuildChunk_ < builtChunks_.size() &&
               builtChunks_[nextBuildChunk_]) {
            ++nextBuildChunk_;
        }
        buildComplete_ = builtChunkCount_ == chunks_.size();
    }
}

void TileLayerGraphics::requestChunkBuild(int x, int y, int priority) {
    const auto index = checkedChunkIndex(x, y);
    if (builtChunks_[index]) {
        return;
    }
    if (const auto found = impl_->pending.find(index);
        found != impl_->pending.end()) {
        found->second.task->prioritise(priority);
        return;
    }
    auto mesh = captureChunk(index, nullptr, nullptr);
    auto task = impl_->pool.submit(priority, [weak = std::weak_ptr(mesh)] {
        if (auto snapshot = weak.lock()) {
            snapshot->build();
        }
    });
    impl_->pending.emplace(
        index, Impl::PendingChunk{std::move(mesh), std::move(task)});
}

bool TileLayerGraphics::publishChunkBuild(int x, int y, bool wait) {
    const auto index = checkedChunkIndex(x, y);
    if (builtChunks_[index]) {
        return true;
    }
    const auto found = impl_->pending.find(index);
    if (found == impl_->pending.end() ||
        (!wait && !found->second.task->ready())) {
        return false;
    }
    auto request = std::move(found->second);
    impl_->pending.erase(found);
    request.task->wait();
    commitChunk(index, std::move(request.mesh->chunk),
                std::move(request.mesh->occlusion));
    return true;
}

void TileLayerGraphics::buildChunkIndices(
    const std::vector<std::size_t>& indices, const TileLayerGraphics* source,
    const std::vector<std::vector<sf::Vector2i>>* sources) {
    struct Result {
        TileChunk chunk;
        std::shared_ptr<const Occlusion::Chunk> occlusion;
    };
    std::vector<Result> results;
    results.reserve(indices.size());
    const std::size_t batchSize = ludork::standard::fileWorkerCount();
    for (std::size_t begin = 0; begin < indices.size();) {
        const auto count = std::min(batchSize, indices.size() - begin);
        std::vector<std::shared_ptr<ChunkMeshImpl>> batch;
        batch.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            const auto index = indices[begin + i];
            impl_->cancel(index);
            batch.push_back(captureChunk(index, source, sources));
        }
        impl_->pool.run(count, [&](std::size_t i) {
            batch[i]->build();
        });
        for (const auto& mesh : batch) {
            results.push_back(
                {std::move(mesh->chunk), std::move(mesh->occlusion)});
        }
        begin += count;
    }
    for (std::size_t i = 0; i < indices.size(); ++i) {
        commitChunk(indices[i], std::move(results[i].chunk),
                    std::move(results[i].occlusion));
    }
}

void TileLayerGraphics::updateGraphicsBlock(int x, int y,
                                            const TileGrid& tileBlock,
                                            const AutoTileGrid& autoTileBlock) {
    if (tileBlock.empty() || tileBlock.front().empty()) {
        return;
    }
    invalidateChunkBuilds(x, y, static_cast<int>(tileBlock.front().size()),
                          static_cast<int>(tileBlock.size()));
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
    std::vector<std::size_t> affected;
    for (int chunkY = firstY; chunkY <= lastY; ++chunkY) {
        for (int chunkX = firstX; chunkX <= lastX; ++chunkX) {
            const std::size_t index =
                ludork::engine::tilemap_graphics_impl::chunkIndex(
                    chunkX, chunkY, chunkColumns_);
            if (builtChunks_[index]) {
                affected.push_back(index);
            }
        }
    }
    buildChunkIndices(affected);
}

void TileLayerGraphics::buildDisplayChunks(
    const TileLayerGraphics& source,
    const std::vector<std::vector<sf::Vector2i>>& sources) {
    if (chunks_.empty()) {
        buildComplete_ = true;
        return;
    }
    std::vector<std::size_t> indices(chunks_.size());
    for (std::size_t i = 0; i < chunks_.size(); ++i) {
        indices[i] = i;
    }
    buildChunkIndices(indices, &source, &sources);
}

void TileLayerGraphics::copyAutoTileAnimation(const TileLayerGraphics& source) {
    autoTileAnimationAccum_ = source.autoTileAnimationAccum_;
    for (std::size_t pool = 0; pool < autoTileCurrentFrames_.size(); ++pool) {
        if (autoTileCurrentFrames_[pool] !=
            source.autoTileCurrentFrames_[pool]) {
            ++drawRevision_;
            if (impl_->resources->autoTileMayBlockLight(pool)) {
                ++occlusionRevision_;
            }
            autoTileCurrentFrames_[pool] = source.autoTileCurrentFrames_[pool];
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
    ludork::engine::materials::MaterialProgramCache::Context context,
    const ReflectionLookup& reflections) const {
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
                              const std::vector<TileChunk::MaterialRun>& runs,
                              std::size_t verticesPerCell,
                              const auto& textureForRun) {
        for (const auto& run : runs) {
            ludork::engine::materials::MaterialCompiler::Analysis analysis;
            if (reflections || (transmissionPass && hasLayerMaterial)) {
                analysis = materialAnalysis(analyses, *run.material, layer);
            }
            if (transmissionPass) {
                const bool blocks = hasLayerMaterial ? analysis.mayBlockLight
                                                     : run.mayBlockLight;
                if (!blocks) {
                    continue;
                }
            }
            const sf::Texture& texture = textureForRun(run);
            context.textureSize = texture.getSize();
            context.surfaceProperties = run.material->surfaceProperties;
            const auto draw = [&](std::size_t firstCell, std::size_t cellCount,
                                  const ReflectionPages* pages) {
                if (pages && pass == ludork::engine::materials::
                                         MaterialCompiler::Pass::Source) {
                    return;
                }
                const auto submit = [&](const auto& drawContext) {
                    const auto program = programs.bind(
                        *run.material->resource, run.material->parameters,
                        layer, {}, pass, drawContext);
                    sf::RenderStates drawStates = states;
                    drawStates.shader = program.get();
                    drawStates.texture = &texture;
                    const auto first = firstCell * verticesPerCell;
                    const auto count = cellCount * verticesPerCell;
                    if (buffer != nullptr) {
                        target.draw(*buffer, first, count, drawStates);
                    } else {
                        target.draw(&vertices[first], count,
                                    sf::PrimitiveType::Triangles, drawStates);
                    }
                };
                if (!pages) {
                    submit(context);
                    return;
                }
                auto pageContext = context;
                for (const auto& page : *pages) {
                    page.bind(pageContext);
                    submit(pageContext);
                }
            };
            if (!reflections || !analysis.mayReflect) {
                draw(run.firstCell, run.cellCount, nullptr);
                continue;
            }
            const auto pagesAt = [&](std::size_t i) {
                return reflections(
                    sf::Vector2i(vertices[i * verticesPerCell].position) /
                        tileSize_,
                    analysis.reflectUpwards);
            };
            const auto end = run.firstCell + run.cellCount;
            std::size_t first = run.firstCell;
            const auto* pages = pagesAt(first);
            for (std::size_t i = first + 1; i < end; ++i) {
                const auto* next = pagesAt(i);
                if (next != pages) {
                    draw(first, i - first, pages);
                    first = i;
                    pages = next;
                }
            }
            draw(first, end - first, pages);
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
                drawRuns(*chunk.vertexArray, buffer, chunk.materialRuns, 6,
                         [this](const auto&) -> const sf::Texture& {
                             return *texture_;
                         });
            }
            if (!chunk.materialRuns.empty() ||
                std::any_of(chunk.autoTiles.begin(), chunk.autoTiles.end(),
                            [](const auto& batch) {
                                return !batch.runs.empty();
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
                if (pool >= chunk.autoTiles.size() ||
                    chunk.autoTiles[pool].runs.empty()) {
                    continue;
                }
                const auto& batch = chunk.autoTiles[pool];
                const int divisions = ChunkMeshImpl::divisions(
                    *impl_->resources->autoMaterials[pool]->resource, layer);
                const std::size_t verticesPerCell = 6 * divisions * divisions;
                if (batch.vertices.getVertexCount() !=
                    batch.cells.size() * verticesPerCell) {
                    ChunkMeshImpl::buildAutoTileVertices(batch, tileSize_,
                                                         divisions);
                }
                sf::VertexBuffer* buffer = ensureBuffer(
                    batch.buffer, batch.bufferDirty, batch.vertices,
                    sf::VertexBuffer::Usage::Static);
                drawRuns(batch.vertices, buffer, batch.runs, verticesPerCell,
                         [&](const auto& run) -> const sf::Texture& {
                             const int frame = autoTileCurrentFrames_[pool];
                             return *autoTileAtlases_[pool]
                                         ->frame(
                                             batch.cells[run.firstCell].mask,
                                             frame)
                                         .texture;
                         });
            }
        }
    }
    lastVisibleChunkCount_.store(submitted, std::memory_order_relaxed);
}

void TileLayerGraphics::buildAllChunks() {
    if (buildComplete_) {
        return;
    }
    std::vector<std::size_t> pending;
    pending.reserve(chunks_.size() - builtChunkCount_);
    for (std::size_t index = 0; index < chunks_.size(); ++index) {
        if (!builtChunks_[index]) {
            pending.push_back(index);
        }
    }
    if (pending.empty()) {
        buildComplete_ = true;
        return;
    }
    buildChunkIndices(pending);
}

bool TileLayerGraphics::buildChunks(
    const std::vector<sf::Vector2i>& chunkCoords) {
    if (chunkCoords.empty()) {
        return buildComplete_;
    }
    std::vector<std::uint8_t> seen(chunks_.size(), 0);
    std::vector<std::size_t> pending;
    pending.reserve(chunkCoords.size());
    for (const sf::Vector2i& coord : chunkCoords) {
        if (coord.x < 0 || coord.x >= chunkColumns_ || coord.y < 0 ||
            coord.y >= chunkRows_) {
            throw std::out_of_range(
                "Tile layer chunk coordinates are out of range");
        }
        const std::size_t index =
            ludork::engine::tilemap_graphics_impl::chunkIndex(coord.x, coord.y,
                                                              chunkColumns_);
        if (!builtChunks_[index] && seen[index] == 0) {
            seen[index] = 1;
            pending.push_back(index);
        }
    }
    buildChunkIndices(pending);
    return buildComplete_;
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
    const auto index = checkedChunkIndex(chunkX, chunkY);
    if (!builtChunks_[index] && !publishChunkBuild(chunkX, chunkY, true)) {
        buildChunkIndices({index});
    }
    return buildComplete_;
}

bool TileLayerGraphics::isChunkBuilt(int chunkX, int chunkY) const {
    return builtChunks_[checkedChunkIndex(chunkX, chunkY)];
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
    invalidateChunkBuilds(x, y, blockWidth, blockHeight);
    const std::size_t destinationX = static_cast<std::size_t>(x);
    const std::size_t destinationY = static_cast<std::size_t>(y);
    for (std::size_t row = 0; row < tileBlock.size(); ++row) {
        std::copy(tileBlock[row].begin(), tileBlock[row].end(),
                  tiles_[destinationY + row].begin() + destinationX);
        std::copy(autoTileBlock[row].begin(), autoTileBlock[row].end(),
                  autoTiles_[destinationY + row].begin() + destinationX);
    }
}

#include <Gameplay/TileLayer.hpp>

#include <BatchWorkerPool.hpp>
#include <EngineState.hpp>
#include <FileWorkers.hpp>
#include <Utils/Inner.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <utility>

TileLayer::TileLayer(
    const TileLayerData& data, std::shared_ptr<sf::Texture> texture,
    const std::vector<std::shared_ptr<sf::Texture>>& autoTileTextures,
    const std::vector<int>& autoTileFrameCounts, bool visible, bool deferred)
    : TileLayer(data, std::move(texture), autoTileTextures, autoTileFrameCounts,
                visible, deferred, nullptr) {}

TileLayer::TileLayer(
    const TileLayerData& data, std::shared_ptr<sf::Texture> texture,
    const std::vector<std::shared_ptr<sf::Texture>>& autoTileTextures,
    const std::vector<int>& autoTileFrameCounts, bool visible, bool deferred,
    const TileLayer* displaySource)
    : TileLayer(data, data.tiles, data.autoTiles, std::move(texture),
                autoTileTextures, autoTileFrameCounts, visible, deferred,
                displaySource) {}

TileLayer::TileLayer(
    TileLayerData data, TileGrid graphicsTiles, AutoTileGrid graphicsAutoTiles,
    std::shared_ptr<sf::Texture> texture,
    const std::vector<std::shared_ptr<sf::Texture>>& autoTileTextures,
    const std::vector<int>& autoTileFrameCounts, bool visible, bool deferred,
    const TileLayer* displaySource)
    : TileLayerGraphics(layerWidth(data), layerHeight(data),
                        EngineState::CellSize, requireTexture(texture), data,
                        normalizeAutoTileTextures(data, autoTileTextures),
                        normalizeFrameCounts(data, autoTileFrameCounts), true,
                        displaySource, std::move(graphicsTiles),
                        std::move(graphicsAutoTiles)),
      visible(visible),
      material(data.material),
      data_(std::move(data)),
      width_(layerWidth(data_)),
      height_(layerHeight(data_)),
      texture_(std::move(texture)),
      autoTileTextures_(normalizeAutoTileTextures(data_, autoTileTextures)),
      autoTileFrameCounts_(normalizeFrameCounts(data_, autoTileFrameCounts)) {
    getLayerMaterial();
    if (!deferred) {
        buildAllChunks();
    }
}

TileLayer::~TileLayer() = default;

const std::string& TileLayer::getName() const {
    return data_.layerName;
}

const TileGrid& TileLayer::getTiles() const {
    return data_.tiles;
}

const AutoTileGrid& TileLayer::getAutoTiles() const {
    return data_.autoTiles;
}

const std::vector<AutoTile>& TileLayer::getAutoTilePool() const {
    return data_.autoTilePool;
}

std::optional<std::string> TileLayer::getAutoTileKey(int poolIndex) const {
    if (poolIndex < 0 ||
        poolIndex >= static_cast<int>(data_.autoTileKeys.size())) {
        return std::nullopt;
    }
    return data_.autoTileKeys[static_cast<std::size_t>(poolIndex)];
}

TileLayerData TileLayer::getData() const {
    TileLayerData result = data_;
    result.material = material;
    return result;
}

void TileLayer::writeBlock(int x, int y, const TileGrid& tileBlock,
                           const AutoTileGrid& autoTileBlock) {
    data_.validateBlock(x, y, tileBlock, autoTileBlock);
    writeValidatedBlock(x, y, tileBlock, autoTileBlock);
}

void TileLayer::writeValidatedBlock(int x, int y, const TileGrid& tileBlock,
                                    const AutoTileGrid& autoTileBlock) {
    writePendingBlock(x, y, tileBlock, autoTileBlock);
    data_.copyValidatedBlock(x, y, tileBlock, autoTileBlock);
    invalidateContent();
}

void TileLayer::updateBlock(int x, int y, const TileGrid& tileBlock,
                            const AutoTileGrid& autoTileBlock) {
    data_.validateBlock(x, y, tileBlock, autoTileBlock);
    updateGraphicsBlock(x, y, tileBlock, autoTileBlock);
    data_.copyValidatedBlock(x, y, tileBlock, autoTileBlock);
    invalidateContent();
}

void TileLayer::setAnimationTime(float seconds, float frameInterval) {
    TileLayerGraphics::setAnimationTime(seconds, frameInterval);
    materialTime_ = seconds;
}

void TileLayer::invalidateContent() {
    ++contentRevision_;
}

std::vector<std::shared_ptr<sf::Texture>> TileLayer::getAutoTileTextures()
    const {
    return autoTileTextures_;
}

std::vector<int> TileLayer::getAutoTileFrameCounts() const {
    return autoTileFrameCounts_;
}

std::shared_ptr<TileLayer> TileLayer::rebuild(
    const TileLayerData& data,
    const std::vector<std::shared_ptr<sf::Texture>>& autoTileTextures,
    const std::vector<int>& autoTileFrameCounts) const {
    return std::make_shared<TileLayer>(data, texture_, autoTileTextures,
                                       autoTileFrameCounts, visible);
}

std::size_t TileLayer::getContentRevision() const {
    return contentRevision_;
}

std::shared_ptr<TileLayer> TileLayer::createDisplayLayer(
    const std::vector<std::vector<sf::Vector2i>>& sources) const {
    if (sources.size() != static_cast<std::size_t>(height_)) {
        throw std::invalid_argument(
            "Display source grid height must match the layer");
    }
    for (int y = 0; y < height_; ++y) {
        if (sources[static_cast<std::size_t>(y)].size() !=
            static_cast<std::size_t>(width_)) {
            throw std::invalid_argument(
                "Display source grid width must match the layer");
        }
    }
    TileLayerData displayData = data_;
    displayData.autoTiles.assign(height_, std::vector<AutoTileCell>(width_));
    const auto remapRows = [&](std::size_t beginY, std::size_t endY) {
        for (std::size_t y = beginY; y < endY; ++y) {
            const auto& sourceRow = sources[y];
            auto& tileRow = displayData.tiles[y];
            auto& autoTileRow = displayData.autoTiles[y];
            for (int x = 0; x < width_; ++x) {
                const sf::Vector2i source =
                    sourceRow[static_cast<std::size_t>(x)];
                if (source == sf::Vector2i{-1, -1}) {
                    tileRow[static_cast<std::size_t>(x)] = std::nullopt;
                    continue;
                }
                if (source.x < 0 || source.y < 0 || source.x >= width_ ||
                    source.y >= height_) {
                    throw std::invalid_argument(
                        "Display source cell is outside the layer");
                }
                tileRow[static_cast<std::size_t>(x)] =
                    data_.tiles[static_cast<std::size_t>(source.y)]
                               [static_cast<std::size_t>(source.x)];
                if (source.y < static_cast<int>(data_.autoTiles.size()) &&
                    source.x <
                        static_cast<int>(
                            data_.autoTiles[static_cast<std::size_t>(source.y)]
                                .size())) {
                    autoTileRow[static_cast<std::size_t>(x)] =
                        data_.autoTiles[static_cast<std::size_t>(source.y)]
                                       [static_cast<std::size_t>(source.x)];
                }
            }
        }
    };
    if (static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_) >=
            4096U &&
        ludork::standard::fileWorkerCount() > 1) {
        ludork::standard::BatchWorkerPool{}.runRanges(
            static_cast<std::size_t>(height_), 16, remapRows);
    } else {
        remapRows(0, static_cast<std::size_t>(height_));
    }
    auto result = std::shared_ptr<TileLayer>(
        new TileLayer(displayData, texture_, autoTileTextures_,
                      autoTileFrameCounts_, visible, true, this));
    result->buildDisplayChunks(*this, sources);
    result->syncDisplayAnimation(*this);
    return result;
}

void TileLayer::syncDisplayAnimation(const TileLayer& source) {
    copyAutoTileAnimation(source);
    materialTime_ = source.materialTime_;
}

bool TileLayer::getVisible() const {
    return visible;
}

void TileLayer::setVisible(bool value) {
    visible = value;
}

bool TileLayer::hasContent(const sf::Vector2i& position) const {
    return hasTileContent(position);
}

bool TileLayer::isDirectionPassable(const sf::Vector2i& position,
                                    int directionIndex) const {
    const std::optional<int> tile = get(position);
    if (!tile.has_value()) {
        return true;
    }
    if (directionIndex < 0 || directionIndex >= 4) {
        return false;
    }
    const std::size_t tileIndex = static_cast<std::size_t>(*tile);
    if (tileIndex >= data_.layerTileset.dir4.size()) {
        return true;
    }
    const auto& directions = data_.layerTileset.dir4[tileIndex];
    if (directions.size() != 4) {
        return true;
    }
    return directions[static_cast<std::size_t>(directionIndex)];
}

std::shared_ptr<const ludork::engine::materials::MaterialResource>
TileLayer::getLayerMaterial() const {
    if (cachedLayerMaterial_ != nullptr &&
        cachedLayerMaterialPath_ == material) {
        return cachedLayerMaterial_;
    }
    const auto resource =
        ludork::engine::materials::MaterialResource::load(material);
    prepareOcclusionMaterial(resource);
    cachedLayerMaterial_ = resource;
    cachedLayerMaterialPath_ = material;
    return cachedLayerMaterial_;
}

void TileLayer::drawMaterialPass(
    sf::RenderTarget& target, sf::RenderStates states,
    ludork::engine::materials::MaterialProgramCache& programs,
    ludork::engine::materials::MaterialCompiler::Pass pass,
    ludork::engine::materials::MaterialProgramCache::Context context) const {
    context.time = materialTime_;
    const auto layer = getLayerMaterial();
    TileLayerGraphics::drawMaterial(target, states, programs, layer.get(), pass,
                                    context);
}

bool TileLayer::hasReflectiveMaterial(const sf::FloatRect& bounds) const {
    const auto layer = getLayerMaterial();
    return TileLayerGraphics::hasReflectiveMaterial(
        layer.get(), getInverseTransform().transformRect(bounds));
}

std::shared_ptr<const TileLayerGraphics::Occlusion> TileLayer::getOcclusion()
    const {
    getLayerMaterial();
    return getPreparedOcclusion();
}

sf::Vector2f TileLayer::maximumMaterialOffset() const {
    return TileLayerGraphics::maximumMaterialOffset() +
           getLayerMaterial()->maximumVertexOffset();
}

void TileLayer::draw(sf::RenderTarget& target, sf::RenderStates states) const {
    drawMaterialPass(target, states, materialPrograms_,
                     ludork::engine::materials::MaterialCompiler::Pass::Color,
                     {});
}

sf::Vector2u TileLayer::getGridSize() const {
    return {static_cast<unsigned int>(std::max(0, width_)),
            static_cast<unsigned int>(std::max(0, height_))};
}

bool TileLayer::isCellBuilt(const sf::Vector2i& position) const {
    return TileLayerGraphics::isCellBuilt(position);
}

int TileLayer::layerWidth(const TileLayerData& data) {
    return data.tiles.empty() ? 0 : static_cast<int>(data.tiles.front().size());
}

int TileLayer::layerHeight(const TileLayerData& data) {
    return static_cast<int>(data.tiles.size());
}

const std::shared_ptr<sf::Texture>& TileLayer::requireTexture(
    const std::shared_ptr<sf::Texture>& texture) {
    if (texture == nullptr) {
        throw std::invalid_argument("TileLayer texture must not be null");
    }
    return texture;
}

std::vector<std::shared_ptr<sf::Texture>> TileLayer::normalizeAutoTileTextures(
    const TileLayerData& data,
    const std::vector<std::shared_ptr<sf::Texture>>& textures) {
    std::vector<std::shared_ptr<sf::Texture>> result = textures;
    result.resize(data.autoTilePool.size());
    return result;
}

std::vector<int> TileLayer::normalizeFrameCounts(
    const TileLayerData& data, const std::vector<int>& frameCounts) {
    std::vector<int> result = frameCounts;
    result.resize(data.autoTilePool.size(), 1);
    for (int& frameCount : result) {
        if (frameCount <= 0) {
            frameCount = 1;
        }
    }
    return result;
}

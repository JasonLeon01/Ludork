#include <Gameplay/WorldTerrainLayer.hpp>

#include <BatchWorkerPool.hpp>
#include <Gameplay/TileLayer.hpp>
#include <Runtime/RuntimeDataReader.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <unordered_map>

namespace {

std::optional<int> tileInteger(const RuntimeData& cell) {
    constexpr int minimum = std::numeric_limits<int>::min();
    constexpr int maximum = std::numeric_limits<int>::max();
    if (const auto integer = cell.getIf<std::int64_t>()) {
        if (*integer >= minimum && *integer <= maximum) {
            return static_cast<int>(*integer);
        }
    } else if (const auto number = cell.getIf<double>()) {
        if (*number >= minimum && *number <= maximum &&
            std::trunc(*number) == *number) {
            return static_cast<int>(*number);
        }
    }
    return {};
}

}  // namespace

WorldTerrainLayer::Grids::Grids(int width, int height)
    : tiles(height, std::vector<std::optional<int>>(width)),
      autoTiles(height, std::vector<AutoTileCell>(width)) {}

WorldTerrainLayer::WorldTerrainLayer(const RuntimeData::Map& layer, int width,
                                     int height,
                                     const std::atomic_bool& cancelled)
    : width_(width),
      height_(height),
      columns_(width > 0 ? 1 + (width - 1) / BlockSize : 0) {
    namespace reader = ludork::runtime::value_reader;
    if (width < 0 || height < 0) {
        throw std::invalid_argument(
            "World terrain dimensions must not be negative");
    }
    const auto& rows = reader::requireArray(
        reader::requireValue(layer, "tiles", "Map layer"), "Map tile grid");
    if (rows.size() < static_cast<std::size_t>(height)) {
        throw std::invalid_argument("Map tile grid row is missing");
    }
    const auto* autoValue = reader::findValue(layer, "autoTiles");
    const auto* autoRows =
        autoValue && !autoValue->isNil()
            ? &reader::requireArray(*autoValue, "Map autotile grid")
            : nullptr;
    const int blockRows = height > 0 ? 1 + (height - 1) / BlockSize : 0;
    blocks_.resize(static_cast<std::size_t>(columns_) * blockRows);
    logical_.emplace(0, height);
    graphics_.emplace(0, height);
    if (width && height) {
        for (int i = 0; i < 4; ++i) {
            const int w = i & 1 ? width % BlockSize : BlockSize;
            const int h = i & 2 ? height % BlockSize : BlockSize;
            if (w && h && w <= width && h <= height) {
                scratch_[i].emplace(w, h);
            }
        }
    }
    ludork::standard::BatchWorkerPool{}.run(blocks_.size(), [&](std::size_t i) {
        if (cancelled.load(std::memory_order_relaxed)) {
            return;
        }
        Block& block = blocks_[i];
        const int left = static_cast<int>(i % columns_) * BlockSize;
        const int top = static_cast<int>(i / columns_) * BlockSize;
        block.width = std::min(BlockSize, width - left);
        block.height = std::min(BlockSize, height - top);
        block.cells.resize(block.width * block.height);
        for (int dy = 0; dy < block.height; ++dy) {
            const auto y = static_cast<std::size_t>(top + dy);
            if (left == 0) {
                logical_->tiles[y].resize(width);
                logical_->autoTiles[y].resize(width);
                graphics_->tiles[y].resize(width);
                graphics_->autoTiles[y].resize(width);
            }
            const auto& row =
                reader::requireArray(rows[y], "Map tile grid row");
            const auto* autoRow =
                autoRows && y < autoRows->size()
                    ? (*autoRows)[y].getIf<RuntimeData::Array>()
                    : nullptr;
            for (int dx = 0; dx < block.width; ++dx) {
                const auto x = static_cast<std::size_t>(left + dx);
                Cell& cell = block.cells[dy * block.width + dx];
                if (x < row.size() && !row[x].isNil()) {
                    cell.tile = tileInteger(row[x]);
                    cell.invalidTile = !cell.tile;
                }
                if (!autoRow || x >= autoRow->size()) {
                    continue;
                }
                const auto& entry = (*autoRow)[x];
                if (const auto key = entry.getIf<std::string>();
                    key && !key->empty()) {
                    const auto found =
                        std::find(block.keys.begin(), block.keys.end(), *key);
                    cell.autoTile =
                        -2 - static_cast<int>(found - block.keys.begin());
                    if (found == block.keys.end()) {
                        block.keys.push_back(*key);
                    }
                } else if (const auto id = tileInteger(entry); id && *id >= 0) {
                    cell.autoTile = *id;
                }
            }
        }
    });
    std::unordered_map<std::string, int> indices;
    for (auto& block : blocks_) {
        if (cancelled.load(std::memory_order_relaxed)) {
            return;
        }
        for (const auto& key : block.keys) {
            const auto [it, inserted] =
                indices.try_emplace(key, static_cast<int>(keys_.size()));
            if (inserted) {
                keys_.push_back(key);
            }
            block.keyIndices.push_back(it->second);
        }
        std::vector<std::string>{}.swap(block.keys);
    }
}

std::size_t WorldTerrainLayer::blockIndex(int x, int y) const {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) {
        throw std::out_of_range("World terrain cell is outside the layer");
    }
    return static_cast<std::size_t>(y / BlockSize) * columns_ + x / BlockSize;
}

int WorldTerrainLayer::getBlockSize() {
    return BlockSize;
}

const std::vector<std::string>& WorldTerrainLayer::getAutoTileKeys() const {
    return keys_;
}

void WorldTerrainLayer::setAutoTilePool(const std::vector<std::string>& keys) {
    poolSize_ = static_cast<int>(keys.size());
    std::unordered_map<std::string, int> indices;
    for (int i = 0; i < poolSize_; ++i) {
        indices.emplace(keys[i], i);
    }
    poolIndices_.clear();
    for (const auto& key : keys_) {
        const auto it = indices.find(key);
        poolIndices_.push_back(it == indices.end() ? -1 : it->second);
    }
}

void WorldTerrainLayer::setOverride(int x, int y, std::optional<int> tile,
                                    std::optional<int> autoTile) {
    Block& block = blocks_[blockIndex(x, y)];
    if (block.cells.empty()) {
        throw std::logic_error("World terrain block was already published");
    }
    Cell& cell = block.cells[(y % BlockSize) * block.width + (x % BlockSize)];
    if ((tile && autoTile) ||
        (autoTile && (*autoTile < 0 || *autoTile >= poolSize_))) {
        throw std::invalid_argument(
            "World terrain override must name one valid tile or autotile");
    }
    cell.invalidTile = false;
    cell.tile = tile;
    cell.autoTile = autoTile.value_or(-1);
    cell.overridden = true;
}

void WorldTerrainLayer::writeBlock(int x, int y) {
    const auto layer = target_.lock();
    if (!layer) {
        throw std::logic_error(
            "World terrain block requires its destination layer");
    }
    Block& block = blocks_[blockIndex(x, y)];
    if (x % BlockSize || y % BlockSize || poolIndices_.size() != keys_.size()) {
        throw std::invalid_argument(
            "World terrain block or pool has not been prepared");
    }
    if (block.cells.empty()) {
        throw std::logic_error("World terrain block was already published");
    }
    auto& scratch = *scratch_[(block.width < BlockSize ? 1 : 0) +
                              (block.height < BlockSize ? 2 : 0)];
    const int tileCount = layer->getTilesetTileCount();
    for (int dy = 0; dy < block.height; ++dy) {
        for (int dx = 0; dx < block.width; ++dx) {
            const Cell& cell = block.cells[dy * block.width + dx];
            if (cell.invalidTile) {
                throw std::invalid_argument("Map tile ID must be an integer");
            }
            if (cell.overridden && cell.tile &&
                (*cell.tile < 0 || *cell.tile >= tileCount)) {
                throw std::out_of_range(
                    "Tile ID " + std::to_string(*cell.tile) +
                    " is out of range for layer '" + layer->getName() + "'");
            }
            scratch.tiles[dy][dx] = cell.tile;
            const int index =
                cell.autoTile < -1
                    ? poolIndices_[block.keyIndices[-2 - cell.autoTile]]
                    : cell.autoTile;
            if (index >= 0 && index < poolSize_) {
                scratch.autoTiles[dy][dx] = index;
            } else {
                scratch.autoTiles[dy][dx].reset();
            }
        }
    }
    layer->writeValidatedBlock(x, y, scratch.tiles, scratch.autoTiles);
    std::vector<Cell>{}.swap(block.cells);
    std::vector<int>{}.swap(block.keyIndices);
}

std::shared_ptr<TileLayer> WorldTerrainLayer::createTileLayer(
    const TileLayerData& metadata, std::shared_ptr<sf::Texture> texture,
    const std::vector<std::shared_ptr<sf::Texture>>& autoTileTextures,
    const std::vector<int>& frameCounts) {
    if (!logical_ || !graphics_) {
        throw std::logic_error(
            "World terrain layer storage was already consumed");
    }
    if (!metadata.tiles.empty() || !metadata.autoTiles.empty()) {
        throw std::invalid_argument(
            "World terrain layer metadata requires empty tile grids");
    }
    TileLayerData data = metadata;
    data.tiles = std::move(logical_->tiles);
    data.autoTiles = std::move(logical_->autoTiles);
    Grids graphics = std::move(*graphics_);
    graphics_.reset();
    logical_.reset();
    auto result = std::shared_ptr<TileLayer>(
        new TileLayer(std::move(data), std::move(graphics.tiles),
                      std::move(graphics.autoTiles), std::move(texture),
                      autoTileTextures, frameCounts, true, true, nullptr));
    target_ = result;
    return result;
}

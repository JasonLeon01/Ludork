#include "GameMapRendererImpl.hpp"

void GameMapRendererImpl::prepareVisibleLayers(
    GameMapBase::VisibilityCells* cells) {
    map.ensureVisibilityCache(cells);
    const std::size_t revision = map.visibilityRevision_;
    if (displayVisibilityRevision != revision) {
        resetTransparentTiles();
        const auto previous = tilemap;
        if (map.getHideDisconnectedRegions()) {
            const auto sources = map.displayTileSources();
            std::vector<std::shared_ptr<TileLayer>> layers;
            for (const std::string& name : layerNames) {
                if (const auto layer = sourceTilemap->getLayer(name)) {
                    layers.push_back(layer->createDisplayLayer(sources));
                }
            }
            tilemap = std::make_shared<Tilemap>(layers);
        } else {
            tilemap = sourceTilemap;
        }
        if (tilemap != previous) {
            renderer.reuseLayerOcclusion(*previous, *tilemap, {});
        }
        displayVisibilityRevision = revision;
    }
    if (tilemap != sourceTilemap) {
        for (const std::string& name : layerNames) {
            const auto source = sourceTilemap->getLayer(name);
            const auto display = tilemap->getLayer(name);
            if (source && display) {
                display->syncDisplayAnimation(*source);
            }
        }
    }
}

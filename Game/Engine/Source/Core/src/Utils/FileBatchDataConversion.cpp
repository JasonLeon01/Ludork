#include "FileBatchDataConversion.hpp"

#include <Gameplay/WorldTerrainLayer.hpp>
#include <Runtime/Data.hpp>
#include <Runtime/FileBatchDocument.hpp>
#include <Runtime/RuntimeDataReader.hpp>
#include <Runtime/StructuredArchive.hpp>

#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>

namespace ludork::engine {

standard::FileBatchParsedData parseFileBatchDataDocument(
    const std::string& content, bool binary, const std::string& layout,
    const std::atomic_bool& cancelled) {
    if (!layout.empty() && layout != "worldTerrain" &&
        layout != "mapDisplayName") {
        throw std::invalid_argument("Unknown file batch data layout: " +
                                    layout);
    }
    RuntimeData value = runtime::parseDataPayload(content, binary);
    std::optional<runtime::FileBatchDocument::ObjectField> objects;
    if (layout == "mapDisplayName") {
        const runtime::StructuredArchive::Reader fields(
            runtime::StructuredArchive::read<RuntimeMapView>(value, "Map data"),
            "Map data");
        const auto* type = fields.findAs<std::string>("type");
        const auto* title = fields.findAs<std::string>(
            type && *type == "worldMap" ? "worldName" : "mapName");
        return std::make_shared<runtime::FileBatchDocument>(
            RuntimeData(title ? *title : std::string{}));
    }
    if (layout == "worldTerrain") {
        namespace reader = ludork::runtime::value_reader;
        auto root = value.getMutableIf<RuntimeData::Map>();
        if (!root) {
            throw std::invalid_argument("World region must be an object");
        }
        const int width = runtime::StructuredArchive::read<int>(
            reader::requireValue(*root, "width", "World region"),
            "World region width");
        const int height = runtime::StructuredArchive::read<int>(
            reader::requireValue(*root, "height", "World region"),
            "World region height");
        auto layersField = root->find("layers");
        auto layers =
            layersField == root->end()
                ? nullptr
                : layersField->second.getMutableIf<RuntimeData::Map>();
        if (!layers) {
            throw std::invalid_argument("Map layers must be an object");
        }
        objects.emplace();
        objects->name = "terrain";
        for (auto& [key, descriptor] : *layers) {
            if (cancelled.load(std::memory_order_relaxed)) {
                break;
            }
            auto fields = descriptor.getMutableIf<RuntimeData::Map>();
            if (!fields) {
                throw std::invalid_argument("Map layer must be an object");
            }
            objects->values.emplace(
                key, std::make_shared<WorldTerrainLayer>(*fields, width, height,
                                                         cancelled));
            fields->at("tiles") = RuntimeData(RuntimeData::Array{});
            fields->erase("autoTiles");
        }
    }
    return std::make_shared<runtime::FileBatchDocument>(std::move(value),
                                                        std::move(objects));
}

standard::FileBatchDataConversion beginFileBatchDataConversion(
    lua_State* state, const standard::FileBatchParsedData& parsedData) {
    if (!parsedData) {
        throw std::invalid_argument("file batch data document is invalid");
    }
    return parsedData->begin(state);
}

standard::FileBatchDataStepResult stepFileBatchDataConversion(
    lua_State* state, const standard::FileBatchDataConversion& conversion,
    std::size_t maximumNodes, double maximumMilliseconds) {
    if (!conversion) {
        throw std::invalid_argument(
            "file batch data conversion state is invalid");
    }
    return conversion->step(state, maximumNodes, maximumMilliseconds);
}

standard::FileBatchDataDisposal clearFileBatchDataConversion(
    standard::FileBatchDataConversion& conversion) {
    standard::FileBatchDataDisposal document;
    if (conversion) {
        document = conversion->clear();
    }
    conversion.reset();
    return document;
}

}  // namespace ludork::engine

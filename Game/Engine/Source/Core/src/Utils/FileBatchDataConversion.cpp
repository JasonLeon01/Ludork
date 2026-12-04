#include "FileBatchDataConversion.hpp"

#include <Gameplay/WorldTerrainLayer.hpp>
#include <Runtime/Data.hpp>
#include <Runtime/FileBatchDocument.hpp>
#include <Runtime/Json.hpp>
#include <Runtime/RuntimeDataReader.hpp>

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
    RuntimeData value =
        binary ? parseBinaryData(content) : parseJSONText(content);
    std::optional<runtime::FileBatchDocument::ObjectField> objects;
    if (layout == "mapDisplayName") {
        const auto* root = value.getIf<RuntimeData::Map>();
        if (!root) {
            throw std::invalid_argument("Map data must be an object");
        }
        const auto type = root->find("type");
        const auto* name =
            type == root->end() ? nullptr : type->second.getIf<std::string>();
        auto field =
            root->find(name && *name == "worldMap" ? "worldName" : "mapName");
        const auto* title =
            field == root->end() ? nullptr : field->second.getIf<std::string>();
        return std::make_shared<runtime::FileBatchDocument>(
            RuntimeData(title ? *title : std::string{}));
    }
    if (layout == "worldTerrain") {
        namespace reader = ludork::runtime::value_reader;
        auto root = value.getMutableIf<RuntimeData::Map>();
        if (!root) {
            throw std::invalid_argument("World region must be an object");
        }
        const int width = reader::requireInt(
            reader::requireValue(*root, "width", "World region"),
            "World region width");
        const int height = reader::requireInt(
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

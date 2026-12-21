#include <Graphics/Materials/MaterialDefinition.hpp>
#include "MaterialSchema.hpp"

#include <Runtime/RuntimeDataReader.hpp>
#include <Runtime/StructuredArchive.hpp>

#include <stdexcept>
#include <unordered_set>

namespace ludork::engine::materials {

std::shared_ptr<const MaterialDefinition> MaterialDefinition::fromData(
    const RuntimeData& data) {
    namespace reader = ludork::runtime::value_reader;
    using ludork::runtime::StructuredArchive;
    const auto& root = reader::requireMap(data, "material");
    const auto& graph = reader::requireMap(
        reader::requireValue(root, "graph", "material"), "material.graph");
    const StructuredArchive::Reader graphFields(graph, "material.graph");
    std::shared_ptr<MaterialDefinition> result =
        std::make_shared<MaterialDefinition>();
    result->data_ = data;
    result->output_ = graphFields.required<std::string>("output");
    std::unordered_set<std::string> nodeIds;
    std::unordered_set<std::string> nodeTypes;
    for (const RuntimeData& definition : schema::nodeDefinitions()) {
        nodeTypes.insert(*definition.getIf<RuntimeData::Map>()
                              ->at("type")
                              .getIf<std::string>());
    }
    for (const RuntimeData& entry : reader::requireArray(
             reader::requireValue(graph, "nodes", "material.graph"),
             "material.graph.nodes")) {
        const StructuredArchive::Reader fields(
            reader::requireMap(entry, "material node"), "material node");
        Node node;
        node.id = fields.required<std::string>("id");
        node.type = fields.required<std::string>("type");
        if (node.id.empty() || !nodeIds.insert(node.id).second) {
            throw std::invalid_argument(
                "Material node ID must be non-empty and unique: " + node.id);
        }
        if (!nodeTypes.contains(node.type)) {
            throw std::invalid_argument("Unknown material node type: " +
                                        node.type);
        }
        fields.optional("inputs", node.inputs);
        fields.optional("properties", node.properties);
        result->nodes_.push_back(std::move(node));
    }
    return result;
}

const RuntimeData& MaterialDefinition::data() const {
    return data_;
}

const std::vector<MaterialDefinition::Node>& MaterialDefinition::nodes() const {
    return nodes_;
}

const std::string& MaterialDefinition::output() const {
    return output_;
}

}  // namespace ludork::engine::materials

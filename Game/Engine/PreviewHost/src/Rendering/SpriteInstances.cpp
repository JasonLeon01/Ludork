#include "SpriteInstances.hpp"

#include <Graphics/InstancedSpriteBatch.hpp>
#include <Graphics/Materials/MaterialResource.hpp>
#include <Graphics/SpriteInstance.hpp>
#include <Runtime/AssetPath.hpp>
#include <Runtime/Graphics/StructuredTypes.hpp>
#include <Runtime/RuntimeDataReader.hpp>
#include <Runtime/StructuredArchive.hpp>

#include <algorithm>
#include <stdexcept>
#include <utility>
#include <vector>

namespace ludork::preview_host {

std::shared_ptr<InstancedSpriteBatch> previewSpriteInstances(
    const RuntimeData::Map& visual, const sf::IntRect& hostFrame,
    const std::function<std::shared_ptr<sf::Texture>(const std::string&)>&
        loadTexture,
    std::shared_ptr<InstancedSpriteBatch> batch,
    std::vector<SpriteInstance>* animated) {
    namespace reader = runtime::value_reader;
    using runtime::StructuredArchive;
    constexpr auto name = "instancedSpriteComp";
    const auto* value = reader::findValue(visual, name);
    if (!value || value->isNil()) {
        return nullptr;
    }
    const auto& fields = reader::requireMap(*value, name);
    const StructuredArchive::Reader component(fields, name);
    const auto& entries =
        reader::requireArray(reader::requireValue(fields, "instances", name),
                             "instancedSpriteComp.instances");
    const auto path = component.required<std::string>("texture");
    if (path.empty() || entries.empty()) {
        return nullptr;
    }
    static_cast<void>(runtime::AssetPath::parse(path));
    auto texture = loadTexture(path);
    if (!texture) {
        throw std::invalid_argument("Could not load sprite atlas: " + path);
    }
    auto material = engine::materials::MaterialResource::load(
        component.valueOr<std::string>("material", {}));
    auto parameters =
        component.valueOr<RuntimeData::Map>("materialParameters", {});
    material->validateParameters(parameters);
    std::vector<SpriteInstance> instances;
    instances.reserve(entries.size());
    for (const auto& entry : entries) {
        const auto source = StructuredArchive::elementPath(
            "instancedSpriteComp.instances", instances.size());
        const StructuredArchive::Reader input(reader::requireMap(entry, source),
                                              source);
        auto& item = instances.emplace_back();
        input.optional("textureRect", item.textureRect);
        input.optional("position", item.position);
        input.optional("origin", item.origin);
        input.optional("scale", item.scale);
        input.optional("rotation", item.rotation);
        input.optional("color", item.color);
        input.optional("visible", item.visible);
        item.validate(texture.get());
    }
    const StructuredArchive::Reader owner(visual, "Actor preview");
    const int columns = owner.valueOr<int>("frameCount", 1);
    const int start = owner.valueOr<int>("frameStartX", hostFrame.position.x);
    const int width = hostFrame.size.x;
    const int atlasWidth = static_cast<int>(texture->getSize().x);
    const bool aligned =
        columns > 1 && width > 0 && atlasWidth % width == 0 &&
        atlasWidth / width == columns && start % width == 0 &&
        hostFrame.position.x >= 0 &&
        hostFrame.position.x <= atlasWidth - width &&
        std::all_of(instances.begin(), instances.end(),
                    [&](const SpriteInstance& part) {
                        return part.textureRect.size == hostFrame.size &&
                               part.textureRect.position.x == start;
                    });
    if (aligned) {
        for (auto& part : instances) {
            part.textureRect.position.x = hostFrame.position.x;
        }
    }
    if (!batch) {
        batch = std::make_shared<InstancedSpriteBatch>();
    }
    batch->texture = std::move(texture);
    batch->materialResource = std::move(material);
    batch->materialParameters = std::move(parameters);
    batch->reset(instances);
    if (animated && aligned) {
        *animated = std::move(instances);
    }
    return batch;
}

}  // namespace ludork::preview_host

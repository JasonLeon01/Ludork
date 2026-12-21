#include <General/SurfaceProperties.hpp>
#include <UI/TextGradientConfig.hpp>
#include "UiControlPropertyCodec.hpp"

#include <Runtime/Graphics/StructuredTypes.hpp>
#include <Runtime/Json.hpp>

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace ui_control_adapter_detail {
namespace {

using ludork::runtime::StructuredArchive;

UiControlPropertyValue propertyValue(const RuntimeData& value,
                                     std::string_view type,
                                     const std::string& source) {
    if (type == "sf.IntRect" && value.isNil()) {
        return std::monostate{};
    }
    if (type == "Dict[string, any]") {
        return StructuredArchive::read<RuntimeData::Map>(value, source);
    }
    if (type == "Engine.SurfaceProperties") {
        return StructuredArchive::read<SurfaceProperties>(value, source);
    }
    if (type == "bool") {
        return StructuredArchive::read<bool>(value, source);
    }
    if (type == "int") {
        return static_cast<std::int64_t>(
            StructuredArchive::read<int>(value, source));
    }
    if (type == "float") {
        return static_cast<double>(
            StructuredArchive::read<float>(value, source));
    }
    if (type == "Engine.ImageDrawAs") {
        const std::string name =
            StructuredArchive::read<std::string>(value, source);
        if (name == "Image") {
            return Image::DrawAs::Image;
        }
        if (name == "Tile") {
            return Image::DrawAs::Tile;
        }
        throw std::invalid_argument(source + " must be Image or Tile");
    }
    if (type == "string" || type == "sf.Text.LineAlignment" ||
        type == "Engine.TextGradientDirection") {
        return StructuredArchive::read<std::string>(value, source);
    }
    if (type == "string[]") {
        return StructuredArchive::read<std::vector<std::string>>(value, source);
    }
    if (type == "sf.Vector2f") {
        return StructuredArchive::read<sf::Vector2f>(value, source);
    }
    if (type == "sf.Vector2u") {
        return StructuredArchive::read<sf::Vector2u>(value, source);
    }
    if (type == "sf.IntRect") {
        return StructuredArchive::read<sf::IntRect>(value, source);
    }
    if (type == "sf.Color") {
        using Channels = ludork::runtime::StructuredCodec<sf::Color>::Channels;
        return StructuredArchive::read<sf::Color>(value, source,
                                                  Channels::RgbOrRgba);
    }
    throw std::logic_error("Unsupported UI property schema: " +
                           std::string(type));
}

}  // namespace

RuntimeData parsePropertyDefault(const UiControlPropertyDescriptor& property,
                                 const std::string& source) {
    RuntimeData value;
    try {
        value = parseJSONText(std::string(property.defaultJson));
        static_cast<void>(propertyValue(value, property.type, source));
    } catch (const std::exception& error) {
        throw std::invalid_argument(source + ": " + error.what());
    }
    if (property.type == "sf.Color" &&
        value.getIf<RuntimeData::Array>()->size() != 4) {
        throw std::invalid_argument(source +
                                    " must contain four colour channels");
    }
    if (property.type == "sf.Text.LineAlignment") {
        const std::string& text = *value.getIf<std::string>();
        if (text != "default" && text != "left" && text != "center" &&
            text != "right") {
            throw std::invalid_argument(source +
                                        " has an unknown text alignment");
        }
    }
    if (property.type == "Engine.TextGradientDirection") {
        const std::string& text = *value.getIf<std::string>();
        if (text != TextGradientConfig::VERTICAL &&
            text != TextGradientConfig::HORIZONTAL) {
            throw std::invalid_argument(source +
                                        " has an unknown gradient direction");
        }
    }
    return value;
}

UiControlProperties parseProperties(
    const UiControlAdapterDescriptor& descriptor,
    const RuntimeData::Map& properties, const std::string& source) {
    UiControlProperties result;
    result.reserve(properties.size());
    for (const auto& [name, value] : properties) {
        const auto property = std::find_if(
            descriptor.properties.begin(), descriptor.properties.end(),
            [&name = name](const UiControlPropertyDescriptor& candidate) {
                return candidate.id == name;
            });
        if (property == descriptor.properties.end()) {
            throw std::invalid_argument(source + " has unknown UI property " +
                                        name);
        }
        result.emplace(
            name, propertyValue(value, property->type, source + "." + name));
    }
    return result;
}

}  // namespace ui_control_adapter_detail

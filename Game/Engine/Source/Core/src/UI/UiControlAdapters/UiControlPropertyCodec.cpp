#include <General/SurfaceProperties.hpp>
#include <UI/TextGradientConfig.hpp>
#include "UiControlPropertyCodec.hpp"

#include <Runtime/RuntimeDataReader.hpp>
#include <Runtime/Json.hpp>

#include <algorithm>
#include <cstdint>
#include <stdexcept>

namespace ui_control_adapter_detail {
namespace {

const RuntimeData::Array& arrayValue(const RuntimeData& value,
                                     const std::string& source,
                                     std::size_t length) {
    const RuntimeData::Array& result =
        ludork::runtime::value_reader::requireArray(value, source);
    if (result.size() != length) {
        throw std::invalid_argument(source + " must contain " +
                                    std::to_string(length) + " values");
    }
    return result;
}

UiControlPropertyValue propertyValue(const RuntimeData& value,
                                     std::string_view type,
                                     const std::string& source) {
    if (type == "sf.IntRect" && value.isNil()) {
        return std::monostate{};
    }
    if (type == "Dict[string, any]") {
        return ludork::runtime::value_reader::requireMap(value, source);
    }
    if (type == "Engine.SurfaceProperties") {
        return SurfaceProperties::fromData(
            ludork::runtime::value_reader::requireMap(value, source));
    }
    if (type == "bool") {
        return ludork::runtime::value_reader::requireBool(value, source);
    }
    if (type == "int") {
        return static_cast<std::int64_t>(
            ludork::runtime::value_reader::requireInt(value, source));
    }
    if (type == "float") {
        return static_cast<double>(
            ludork::runtime::value_reader::requireFloat(value, source));
    }
    if (type == "Engine.ImageDrawAs") {
        const std::string& name =
            ludork::runtime::value_reader::requireString(value, source);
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
        return ludork::runtime::value_reader::requireString(value, source);
    }
    if (type == "string[]") {
        const RuntimeData::Array& values =
            ludork::runtime::value_reader::requireArray(value, source);
        std::vector<std::string> result;
        result.reserve(values.size());
        for (std::size_t index = 0; index < values.size(); ++index) {
            result.push_back(ludork::runtime::value_reader::requireString(
                values[index], source + "[" + std::to_string(index) + "]"));
        }
        return result;
    }
    if (type == "sf.Vector2f") {
        const RuntimeData::Array& values = arrayValue(value, source, 2);
        return sf::Vector2f{ludork::runtime::value_reader::requireFloat(
                                values[0], source + "[0]"),
                            ludork::runtime::value_reader::requireFloat(
                                values[1], source + "[1]")};
    }
    if (type == "sf.Vector2u") {
        const RuntimeData::Array& values = arrayValue(value, source, 2);
        return sf::Vector2u{ludork::runtime::value_reader::requireUnsigned(
                                values[0], source + "[0]"),
                            ludork::runtime::value_reader::requireUnsigned(
                                values[1], source + "[1]")};
    }
    if (type == "sf.IntRect") {
        const RuntimeData::Array& values = arrayValue(value, source, 4);
        return sf::IntRect{{ludork::runtime::value_reader::requireInt(
                                values[0], source + "[0]"),
                            ludork::runtime::value_reader::requireInt(
                                values[1], source + "[1]")},
                           {ludork::runtime::value_reader::requireInt(
                                values[2], source + "[2]"),
                            ludork::runtime::value_reader::requireInt(
                                values[3], source + "[3]")}};
    }
    if (type == "sf.Color") {
        const RuntimeData::Array& values =
            ludork::runtime::value_reader::requireArray(value, source);
        if (values.size() != 3 && values.size() != 4) {
            throw std::invalid_argument(
                source + " must contain three or four integer channels");
        }
        auto channel = [&](std::size_t index) {
            const int number = ludork::runtime::value_reader::requireInt(
                values[index], source + "[" + std::to_string(index) + "]");
            if (number < 0 || number > 255) {
                throw std::invalid_argument(
                    source + " channels must be between 0 and 255");
            }
            return static_cast<std::uint8_t>(number);
        };
        return sf::Color{channel(0), channel(1), channel(2),
                         values.size() == 4 ? channel(3) : std::uint8_t{255}};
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

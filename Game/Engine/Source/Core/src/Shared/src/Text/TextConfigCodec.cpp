#include <LudorkGenerated/ResourceFileConstants.hpp>
#include <LudorkGenerated/UiLimits.hpp>
#include "TextConfigCodecImpl.hpp"
#include <CoreShared/TextConfigCodec.hpp>
#include <Runtime/AssetInputStream.hpp>
#include <UI/PlainTextConfig.hpp>
#include <UI/RichText.hpp>
#include <UI/TextGlowConfig.hpp>
#include <UI/TextGradientConfig.hpp>
#include <UI/TextOutlineConfig.hpp>
#include <UI/TextStyle.hpp>

#include <Runtime/AssetStore.hpp>
#include <Runtime/RuntimeDataReader.hpp>
#include <Runtime/StructuredArchive.hpp>
#include <UI/UIState.hpp>
#include <UI/UiVector4CurveResource.hpp>
#include <Runtime/Data.hpp>

#include <Utf8Path.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <unordered_set>

namespace ludork::engine::text_config {

namespace {

using ludork::runtime::StructuredArchive;
using ludork::runtime::value_reader::findValue;
using ludork::runtime::value_reader::requireArray;
using ludork::runtime::value_reader::requireMap;

[[noreturn]] void configError(const std::string& source,
                              const std::string& message) {
    throw std::invalid_argument(message + " in text config " + source);
}

void onlyFields(const RuntimeData::Map& value,
                std::initializer_list<std::string_view> fields,
                const std::string& source) {
    for (const auto& [key, _] : value) {
        if (std::find(fields.begin(), fields.end(), key) == fields.end()) {
            configError(source, "Unknown field " + key);
        }
    }
}

const RuntimeData& required(const RuntimeData::Map& value,
                            const std::string& field,
                            const std::string& source) {
    const auto result = findValue(value, field);
    if (!result) {
        configError(source, "Missing " + field);
    }
    return *result;
}

std::string stringValue(const RuntimeData& value, const std::string& source,
                        bool allowEmpty) {
    std::string result = StructuredArchive::read<std::string>(value, source);
    if (!allowEmpty && result.empty()) {
        configError(source, "Expected a non-empty string");
    }
    return result;
}

double numberValue(const RuntimeData& value, const std::string& source,
                   double minimum, double maximum) {
    const double result = StructuredArchive::read<double>(value, source);
    if (result < minimum) {
        configError(source, "Expected a number greater than or equal to " +
                                std::to_string(minimum));
    }
    if (result > maximum) {
        configError(source, "Expected a number less than or equal to " +
                                std::to_string(maximum));
    }
    return result;
}

std::int64_t integerValue(const RuntimeData& value, const std::string& source,
                          std::int64_t minimum, std::int64_t maximum) {
    const double result = StructuredArchive::read<double>(value, source);
    if (std::floor(result) != result || result < static_cast<double>(minimum) ||
        result > static_cast<double>(maximum)) {
        configError(source, "Expected an integer between " +
                                std::to_string(minimum) + " and " +
                                std::to_string(maximum));
    }
    return static_cast<std::int64_t>(result);
}

sf::Color colorValue(const RuntimeData& value, const std::string& source) {
    const RuntimeData::Array& channels = requireArray(value, source);
    if (channels.size() != 3 && channels.size() != 4) {
        configError(source, "Expected three or four colour channels");
    }
    const auto channel = [&](std::size_t index) {
        return static_cast<std::uint8_t>(integerValue(
            channels[index], source + "[" + std::to_string(index + 1) + "]", 0,
            255));
    };
    return {channel(0), channel(1), channel(2),
            channels.size() == 4 ? channel(3) : std::uint8_t{255}};
}

template <typename Style>
void readStyleFlags(const RuntimeData& value, const std::string& source,
                    bool requireAll, Style& result) {
    const auto& flags = requireMap(value, source);
    onlyFields(flags, {"bold", "italic", "underlined", "strikeThrough"},
               source);
    const StructuredArchive::Reader reader(flags, source);
    const auto read = [&](const std::string& name, auto& target) {
        bool setting;
        if (reader.optional(name, setting)) {
            target = setting;
        } else if (requireAll) {
            configError(source, "Missing " + name);
        }
    };
    read("bold", result.bold);
    read("italic", result.italic);
    read("underlined", result.underlined);
    read("strikeThrough", result.strikeThrough);
}

std::uint32_t plainStyle(const RuntimeData& value, const std::string& source) {
    StyleFlags flags;
    readStyleFlags(value, source, true, flags);
    std::uint32_t result = sf::Text::Regular;
    if (flags.bold) {
        result |= sf::Text::Bold;
    }
    if (flags.italic) {
        result |= sf::Text::Italic;
    }
    if (flags.underlined) {
        result |= sf::Text::Underlined;
    }
    if (flags.strikeThrough) {
        result |= sf::Text::StrikeThrough;
    }
    return result;
}

TextOutlineConfig outlineValue(const RuntimeData& value,
                               const std::string& source) {
    const RuntimeData::Map& map = requireMap(value, source);
    onlyFields(map, {"color", "thickness"}, source);
    return {
        .color = colorValue(required(map, "color", source), source + ".color"),
        .thickness = static_cast<float>(numberValue(
            required(map, "thickness", source), source + ".thickness",
            MinimumOutlineThickness, MaximumOutlineThickness)),
    };
}

TextGlowConfig glowValue(const RuntimeData& value, const std::string& source) {
    const RuntimeData::Map& map = requireMap(value, source);
    onlyFields(map, {"enabled", "color", "radius", "intensity"}, source);
    return {
        .enabled = StructuredArchive::read<bool>(
            required(map, "enabled", source), source + ".enabled"),
        .color = colorValue(required(map, "color", source), source + ".color"),
        .radius = static_cast<float>(
            numberValue(required(map, "radius", source), source + ".radius",
                        MinimumGlowRadius, MaximumGlowRadius)),
        .intensity = static_cast<float>(numberValue(
            required(map, "intensity", source), source + ".intensity",
            MinimumGlowIntensity, MaximumGlowIntensity)),
    };
}

TextGradientConfig gradientValue(const RuntimeData& value,
                                 const std::string& source) {
    const RuntimeData::Map& map = requireMap(value, source);
    onlyFields(map, {"enabled", "direction", "curve"}, source);
    TextGradientConfig result;
    result.enabled = StructuredArchive::read<bool>(
        required(map, "enabled", source), source + ".enabled");
    result.direction = stringValue(required(map, "direction", source),
                                   source + ".direction", false);
    if (result.direction != TextGradientConfig::HORIZONTAL &&
        result.direction != TextGradientConfig::VERTICAL) {
        configError(source + ".direction",
                    "Invalid gradient direction " + result.direction);
    }
    const std::string curveName =
        stringValue(required(map, "curve", source), source + ".curve", true);
    if (!curveName.empty()) {
        result.curve = loadUiVector4CurveResource(curveName);
    } else if (result.enabled) {
        configError(source + ".curve", "Enabled gradient requires a curve");
    }
    return result;
}

std::shared_ptr<TextStyle> richStyle(const RuntimeData& value,
                                     const std::string& source,
                                     bool requireAll) {
    const RuntimeData::Map& map = requireMap(value, source);
    onlyFields(map,
               {"characterSize", "style", "fillColor", "letterSpacing",
                "lineSpacing", "outline"},
               source);
    std::shared_ptr<TextStyle> result = std::make_shared<TextStyle>();
    if (const auto characterSize = findValue(map, "characterSize")) {
        result->characterSize = static_cast<unsigned int>(
            integerValue(*characterSize, source + ".characterSize",
                         MinimumCharacterSize, MaximumCharacterSize));
    } else if (requireAll) {
        configError(source, "Missing characterSize");
    }
    if (const auto style = findValue(map, "style")) {
        readStyleFlags(*style, source + ".style", requireAll, *result);
    } else if (requireAll) {
        configError(source, "Missing style");
    }
    if (const auto fillColor = findValue(map, "fillColor")) {
        result->fillColor = colorValue(*fillColor, source + ".fillColor");
    } else if (requireAll) {
        configError(source, "Missing fillColor");
    }
    if (const auto spacing = findValue(map, "letterSpacing")) {
        result->letterSpacing =
            static_cast<float>(numberValue(*spacing, source + ".letterSpacing",
                                           MinimumSpacing, MaximumSpacing));
    } else if (requireAll) {
        configError(source, "Missing letterSpacing");
    }
    if (const auto spacing = findValue(map, "lineSpacing")) {
        result->lineSpacing = static_cast<float>(numberValue(
            *spacing, source + ".lineSpacing", MinimumSpacing, MaximumSpacing));
    } else if (requireAll) {
        configError(source, "Missing lineSpacing");
    }
    if (const auto outline = findValue(map, "outline")) {
        const RuntimeData::Map& outlineMap =
            requireMap(*outline, source + ".outline");
        onlyFields(outlineMap, {"color", "thickness"}, source + ".outline");
        if (const auto color = findValue(outlineMap, "color")) {
            result->outlineColor =
                colorValue(*color, source + ".outline.color");
        } else if (requireAll) {
            configError(source + ".outline", "Missing colour");
        }
        if (const auto thickness = findValue(outlineMap, "thickness")) {
            result->outlineThickness = static_cast<float>(
                numberValue(*thickness, source + ".outline.thickness",
                            MinimumOutlineThickness, MaximumOutlineThickness));
        } else if (requireAll) {
            configError(source + ".outline", "Missing thickness");
        }
    } else if (requireAll) {
        configError(source, "Missing outline");
    }
    return result;
}

std::filesystem::path safeRelativePath(const std::string& value) {
    std::filesystem::path relative =
        ludork::standard::pathFromUtf8(value).lexically_normal();
    if (relative.is_absolute()) {
        throw std::invalid_argument("UI resource path must be relative: " +
                                    value);
    }
    for (const std::filesystem::path& part : relative) {
        if (part == "..") {
            throw std::invalid_argument(
                "UI resource path cannot traverse parent directories: " +
                value);
        }
    }
    return relative;
}

RuntimeData loadConfigData(const std::string& textConfigKey) {
    std::filesystem::path relative = safeRelativePath(textConfigKey);
    if (relative.extension().empty()) {
        relative += ludork::generated::resources::DataExtension;
    }
    const std::filesystem::path path =
        std::filesystem::path(".") / "Data" / "TextConfigs" / relative;
    RuntimeData data(loadData(path));
    requireMap(data, ludork::standard::pathToUtf8(path));
    return data;
}

}  // namespace

std::shared_ptr<sf::Font> loadFont(const std::string& fontKey,
                                   const std::string& source) {
    if (fontKey.empty()) {
        if (defaultFont == nullptr) {
            throw std::runtime_error(
                "Default font is unavailable for UI text config " + source);
        }
        return defaultFont;
    }
    std::shared_ptr<FontResource> owner = std::make_shared<FontResource>();
    owner->stream = ludork::runtime::assetStore().open(fontKey);
    if (!owner->font.openFromStream(*owner->stream)) {
        throw std::runtime_error("Failed to load UI font: " + fontKey);
    }
    return std::shared_ptr<sf::Font>(owner, &owner->font);
}

sf::Text::LineAlignment parseLineAlignment(const std::string& value,
                                           const std::string& source) {
    if (value == "default") {
        return sf::Text::LineAlignment::Default;
    }
    if (value == "left") {
        return sf::Text::LineAlignment::Left;
    }
    if (value == "center") {
        return sf::Text::LineAlignment::Center;
    }
    if (value == "right") {
        return sf::Text::LineAlignment::Right;
    }
    configError(source, "Invalid line alignment " + value);
}

std::shared_ptr<PlainTextConfig> buildPlain(const RuntimeData::Map& data,
                                            const std::string& sourceName) {
    onlyFields(data,
               {"type", "name", "font", "characterSize", "style", "slantAngle",
                "fillColor", "letterSpacing", "lineSpacing", "lineAlignment",
                "outline", "glow", "gradient"},
               sourceName);
    const std::string type = stringValue(required(data, "type", sourceName),
                                         sourceName + ".type", false);
    if (type != "plainTextConfig") {
        configError(sourceName + ".type", "Expected plainTextConfig");
    }
    std::shared_ptr<PlainTextConfig> result =
        std::make_shared<PlainTextConfig>();
    result->type = type;
    result->name = stringValue(required(data, "name", sourceName),
                               sourceName + ".name", true);
    result->font = loadFont(stringValue(required(data, "font", sourceName),
                                        sourceName + ".font", true),
                            sourceName + ".font");
    result->characterSize = static_cast<unsigned int>(
        integerValue(required(data, "characterSize", sourceName),
                     sourceName + ".characterSize", MinimumCharacterSize,
                     MaximumCharacterSize));
    result->style =
        plainStyle(required(data, "style", sourceName), sourceName + ".style");
    if (const auto angle = findValue(data, "slantAngle")) {
        result->slantAngle = static_cast<float>(
            numberValue(*angle, sourceName + ".slantAngle", MinimumSlantAngle,
                        MaximumSlantAngle));
    }
    result->fillColor = colorValue(required(data, "fillColor", sourceName),
                                   sourceName + ".fillColor");
    result->letterSpacing = static_cast<float>(numberValue(
        required(data, "letterSpacing", sourceName),
        sourceName + ".letterSpacing", MinimumSpacing, MaximumSpacing));
    result->lineSpacing = static_cast<float>(numberValue(
        required(data, "lineSpacing", sourceName), sourceName + ".lineSpacing",
        MinimumSpacing, MaximumSpacing));
    result->lineAlignment = parseLineAlignment(
        stringValue(required(data, "lineAlignment", sourceName),
                    sourceName + ".lineAlignment", false),
        sourceName + ".lineAlignment");
    result->outline = outlineValue(required(data, "outline", sourceName),
                                   sourceName + ".outline");
    result->glow =
        glowValue(required(data, "glow", sourceName), sourceName + ".glow");
    result->gradient = gradientValue(required(data, "gradient", sourceName),
                                     sourceName + ".gradient");
    return result;
}

std::shared_ptr<RichText::RichTextConfig> buildRich(
    const RuntimeData::Map& data, const std::string& sourceName) {
    onlyFields(data,
               {"type", "name", "font", "lineAlignment", "defaultStyle",
                "styleOrder", "styles", "glow", "gradient"},
               sourceName);
    const std::string type = stringValue(required(data, "type", sourceName),
                                         sourceName + ".type", false);
    if (type != "richTextConfig") {
        configError(sourceName + ".type", "Expected richTextConfig");
    }
    std::shared_ptr<RichText::RichTextConfig> result =
        std::make_shared<RichText::RichTextConfig>();
    result->type = type;
    result->name = stringValue(required(data, "name", sourceName),
                               sourceName + ".name", true);
    result->font = loadFont(stringValue(required(data, "font", sourceName),
                                        sourceName + ".font", true),
                            sourceName + ".font");
    result->lineAlignment = parseLineAlignment(
        stringValue(required(data, "lineAlignment", sourceName),
                    sourceName + ".lineAlignment", false),
        sourceName + ".lineAlignment");
    result->defaultStyle = richStyle(required(data, "defaultStyle", sourceName),
                                     sourceName + ".defaultStyle", true);

    const RuntimeData::Array& order = requireArray(
        required(data, "styleOrder", sourceName), sourceName + ".styleOrder");
    const RuntimeData::Map& styles = requireMap(
        required(data, "styles", sourceName), sourceName + ".styles");
    std::unordered_set<std::string> orderedStyles;
    result->styleOrder.reserve(order.size());
    for (std::size_t index = 0; index < order.size(); ++index) {
        const std::string styleName = stringValue(
            order[index],
            sourceName + ".styleOrder[" + std::to_string(index + 1) + "]",
            false);
        if (styleName == "default" ||
            styleName.find('#') != std::string::npos) {
            configError(sourceName + ".styleOrder",
                        "Reserved rich text style name " + styleName);
        }
        if (!orderedStyles.insert(styleName).second) {
            configError(sourceName + ".styleOrder",
                        "Duplicate rich text style " + styleName);
        }
        const auto style = findValue(styles, styleName);
        if (!style) {
            configError(sourceName + ".styles",
                        "Missing rich text style " + styleName);
        }
        result->styleOrder.push_back(styleName);
        result->styles.emplace(
            styleName,
            richStyle(*style, sourceName + ".styles." + styleName, false));
    }
    for (const auto& [styleName, _] : styles) {
        if (!orderedStyles.contains(styleName)) {
            configError(sourceName + ".styles", "Rich text style " + styleName +
                                                    " is not listed in "
                                                    "styleOrder");
        }
    }
    result->glow =
        glowValue(required(data, "glow", sourceName), sourceName + ".glow");
    result->gradient = gradientValue(required(data, "gradient", sourceName),
                                     sourceName + ".gradient");
    return result;
}

std::shared_ptr<PlainTextConfig> loadPlain(const std::string& textConfigKey) {
    const RuntimeData data = loadConfigData(textConfigKey);
    return buildPlain(requireMap(data, textConfigKey), textConfigKey);
}

std::shared_ptr<RichText::RichTextConfig> loadRich(
    const std::string& textConfigKey) {
    const RuntimeData data = loadConfigData(textConfigKey);
    return buildRich(requireMap(data, textConfigKey), textConfigKey);
}

}  // namespace ludork::engine::text_config

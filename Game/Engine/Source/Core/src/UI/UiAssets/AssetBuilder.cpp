#include "AssetBuilder.hpp"

#include <Runtime/RuntimeDataReader.hpp>
#include <Runtime/StructuredArchive.hpp>
#include <UI/UiControlAdapterRegistry.hpp>

#include <stdexcept>

namespace ludork::engine::ui_asset_runtime_impl {
namespace {

constexpr const char* ProjectControlPrefix = "Project:";

using ludork::runtime::value_reader::findValue;
using ludork::runtime::value_reader::requireMap;

}  // namespace

bool isProjectControl(const std::string& controlId) {
    return controlId.starts_with(ProjectControlPrefix);
}

std::string nestedAssetKey(const std::string& controlId) {
    const std::size_t prefixLength =
        std::char_traits<char>::length(ProjectControlPrefix);
    if (!isProjectControl(controlId) || controlId.size() == prefixLength) {
        throw std::invalid_argument("Invalid project UI control id: " +
                                    controlId);
    }
    return controlId.substr(prefixLength);
}

sf::Vector2f parseDesignSize(const RuntimeData::Map& asset,
                             const std::string& source) {
    const std::string path = source + ".designSize";
    const auto& size = requireMap(
        runtime::value_reader::requireValue(asset, "designSize", source), path);
    const auto width = findValue(size, "width");
    const auto height = findValue(size, "height");
    if (!width || !height) {
        throw std::invalid_argument(path + " requires width and height");
    }
    const sf::Vector2f result{
        runtime::StructuredArchive::read<float>(*width, path + ".width"),
        runtime::StructuredArchive::read<float>(*height, path + ".height")};
    if (result.x <= 0.0f || result.y <= 0.0f) {
        throw std::invalid_argument(source + ".designSize must be positive");
    }
    return result;
}

RuntimeData::Map effectiveProperties(const RuntimeData::Map& node,
                                     const RuntimeData::Map& properties,
                                     const std::string& controlId,
                                     bool designMode,
                                     const std::string& source) {
    RuntimeData::Map result = properties;
    if (!designMode) {
        return result;
    }
    const auto editorValue = findValue(node, "editor");
    if (!editorValue) {
        return result;
    }
    const RuntimeData::Map& editor =
        requireMap(*editorValue, source + ".editor");
    const auto previewText = findValue(editor, "previewText");
    if (!previewText) {
        return result;
    }
    const UiControlAdapterRegistry& registry =
        UiControlAdapterRegistry::instance();
    const bool supportsText = registry.supportsProperty(controlId, "text");
    if (!supportsText && !registry.supportsProperty(controlId, "previewText")) {
        throw std::invalid_argument(
            source + ".editor.previewText is only valid on text controls");
    }
    result.insert_or_assign(
        supportsText ? "text" : "previewText",
        RuntimeData(runtime::StructuredArchive::read<std::string>(
            *previewText, source + ".editor.previewText")));
    return result;
}

}  // namespace ludork::engine::ui_asset_runtime_impl

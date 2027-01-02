#include "PreviewResources.hpp"
#include "PreviewFontResource.hpp"

#include <Runtime/AssetStore.hpp>
#include <Runtime/Data.hpp>
#include <LudorkGenerated/ResourceFileConstants.hpp>
#include <Runtime/StructuredArchive.hpp>
#include <UI/UIState.hpp>

#include <filesystem>
#include <limits>
#include <stdexcept>
namespace ludork::preview_host {
namespace {

std::filesystem::path systemConfigPath() {
    return std::string(ludork::generated::resources::DataPathPrefix) +
           "Configs/System" + ludork::generated::resources::DataExtension;
}

}  // namespace

void configureUiResources() {
    const RuntimeData configValue = loadData(systemConfigPath());
    const runtime::StructuredArchive::Reader config(
        runtime::value_reader::requireMap(configValue,
                                          "Data/Configs/System.json"),
        "System config");
    const auto fontNames =
        config.record("fonts").required<RuntimeArrayView>("value");
    if (fontNames.empty()) {
        throw std::invalid_argument(
            "System config must declare at least one font");
    }
    const auto fontName = runtime::StructuredArchive::read<std::string>(
        fontNames.front(), "System config.fonts.value[0]");
    std::shared_ptr<PreviewFontResource> owner =
        std::make_shared<PreviewFontResource>();
    owner->stream = ludork::runtime::assetStore().open(fontName);
    if (!owner->font.openFromStream(*owner->stream)) {
        throw std::runtime_error("Failed to load preview font: " + fontName);
    }
    const std::int64_t size =
        config.record("fontSize").required<std::int64_t>("value");
    if (size <= 0 || size > std::numeric_limits<int>::max()) {
        throw std::invalid_argument(
            "System config fontSize must be a positive integer");
    }
    setDefaultFont(std::shared_ptr<sf::Font>(owner, &owner->font));
    defaultFontSize = static_cast<int>(size);
    defaultWindowskinName =
        config.record("windowskinName").required<std::string>("value");
}

sf::Vector2f previewGameSize() {
    const RuntimeData configValue = loadData(systemConfigPath());
    const runtime::StructuredArchive::Reader config(
        runtime::value_reader::requireMap(configValue, "System config"),
        "System config");
    const auto size =
        config.record("gameSize").required<RuntimeArrayView>("value");
    if (size.size() != 2) {
        throw std::invalid_argument(
            "System config.gameSize requires two dimensions");
    }
    const float width =
        runtime::StructuredArchive::read<float>(size[0], "gameSize.width");
    const float height =
        runtime::StructuredArchive::read<float>(size[1], "gameSize.height");
    if (width <= 0 || height <= 0) {
        throw std::invalid_argument("System config.gameSize must be positive");
    }
    return {width, height};
}

}  // namespace ludork::preview_host

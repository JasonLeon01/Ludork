#pragma once

#include <CoreMinimal.hpp>

#include <GlobalRuntimeApi.hpp>
#include <Manager/TextureLoadRequest.hpp>
#include <Manager/TextureLoadingStatistics.hpp>

BIND_CLASS(meta(StaticOnly = true))
class LUDORK_GLOBAL_API TextureManager {
public:
    using Statistics = TextureLoadingStatistics;

    BIND_METHOD(defaults = {false, nil, false},
                meta(PathVars = {filePath = "/Game/Assets"},
                     PathFilter = {filePath = "*.png *.jpg *.bmp *.jpeg"},
                     RectRangeVars = {area = "filePath"}))
    static std::shared_ptr<sf::Texture> load(
        const std::string& filePath, bool sRGB = false,
        std::optional<sf::IntRect> area = std::nullopt, bool smooth = false);

    /// Request a texture without waiting for file reading, decoding or upload.
    BIND_METHOD(metadata = false, defaults = {false, nil, false, 0},
                nonnull_return = true)
    static std::shared_ptr<TextureLoadRequest> request(
        const std::string& filePath, bool sRGB = false,
        std::optional<sf::IntRect> area = std::nullopt, bool smooth = false,
        int priority = 0);

    /// Prepare an RPG Maker XP autotile source and its drawable atlas pages.
    BIND_METHOD(metadata = false, defaults = {0}, nonnull_return = true)
    static std::shared_ptr<TextureLoadRequest> requestAutoTile(
        const std::string& filePath, int priority = 0);

    BIND_METHOD()
    static std::size_t getMemory();

    /// Return the resource path associated with a cached texture, or nil for
    /// textures created outside this manager.
    BIND_METHOD(metadata = false)
    static std::optional<std::string> getPath(
        const std::shared_ptr<sf::Texture>& texture);

    static void initialize();
    static void shutdown() noexcept;
    static bool hasReadyUploads();
    static void pumpUploads();
    static Statistics getStatistics();
    static void clear() noexcept;
};

#pragma once

#include <CoreMinimal.hpp>

#include <EngineRuntimeApi.hpp>
#include <Graphics/GraphicsCachePlan.hpp>
#include <Graphics/Materials/MaterialCacheRequest.hpp>
#include <Graphics/Shaders/ShaderCacheRequest.hpp>
#include <vector>

BIND_FUNCTION(name = "setAppName")
void setAppName(const std::string& value);

BIND_FUNCTION(name = "getAppName")
const std::string& getAppName();

BIND_FUNCTION(name = "warnOnce")
LUDORK_ENGINE_API void warnOnce(const std::string& key,
                                const std::string& message);

BIND_FUNCTION(name = "getUserDataPath")
std::string getUserDataPath(
    const std::optional<std::string>& appNameOverride = std::nullopt);

/// Prepare generated material programs in the current application's user data.
BIND_FUNCTION(name = "prepareMaterialCache", metadata = false,
              nonnull_return = true)
std::shared_ptr<ludork::engine::materials::MaterialCacheRequest>
prepareMaterialCache();

/// Plan material export and shader compilation together before displaying
/// startup progress.
BIND_FUNCTION(name = "planGraphicsCaches", metadata = false,
              nonnull_return = true)
std::shared_ptr<ludork::engine::GraphicsCachePlan> planGraphicsCaches();

/// Translate and prepare all game shader programs after material generation.
BIND_FUNCTION(name = "prepareShaderCache", metadata = false,
              nonnull_return = true)
std::shared_ptr<ludork::engine::shaders::ShaderCacheRequest> prepareShaderCache(
    const std::vector<std::vector<std::string>>& additionalPrograms = {});

BIND_FUNCTION(name = "getSavePath")
std::string getSavePath(
    const std::optional<std::string>& appNameOverride = std::nullopt);

BIND_FUNCTION(name = "getMainConfigPath")
std::string getMainConfigPath(
    const std::optional<std::string>& appNameOverride = std::nullopt);

BIND_FUNCTION(name = "getAnimationSourceRoot")
std::string getAnimationSourceRoot();

BIND_FUNCTION(name = "getAnimationCacheRoot")
std::string getAnimationCacheRoot(
    const std::optional<std::string>& appNameOverride = std::nullopt);

/// Hash an animation definition and the contents of its referenced frame
/// images.
BIND_FUNCTION(name = "getAnimationCacheFingerprint", metadata = false)
std::string getAnimationCacheFingerprint(
    const std::string& sourcePath, const std::vector<std::string>& frameAssets);

BIND_FUNCTION(name = "assetExists", metadata = false)
bool assetExists(const std::string& assetPath);

BIND_FUNCTION(name = "assetModificationTime", metadata = false)
double assetModificationTime(const std::string& assetPath);

BIND_FUNCTION(name = "filterDataClassParams")
RuntimeValue::Map filterDataClassParams(const RuntimeValue::Map& params,
                                        const RuntimeValue& type);

BIND_FUNCTION(name = "ApplyStringMappingFormat")
RuntimeValue applyStringMappingFormat(const RuntimeValue& value,
                                      const RuntimeValue::Map& values);

LUDORK_ENGINE_API void shutdownInner() noexcept;

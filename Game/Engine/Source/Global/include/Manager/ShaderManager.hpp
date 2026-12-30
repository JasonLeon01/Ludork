#pragma once

#include <CoreMinimal.hpp>

#include <GlobalRuntimeApi.hpp>

BIND_CLASS(meta(StaticOnly = true))
class LUDORK_GLOBAL_API ShaderManager {
public:
    struct Impl;

    BIND_METHOD(defaults = {nil})
    static std::shared_ptr<sf::Shader> load(
        const std::string& shaderPath,
        std::optional<sf::Shader::Type> shaderType = std::nullopt);

    BIND_METHOD()
    static std::shared_ptr<sf::Shader> loadFull(const std::string& vertPath,
                                                const std::string& fragPath);

    BIND_METHOD()
    static std::shared_ptr<sf::Shader> loadFullShaderWithGeo(
        const std::string& vertPath, const std::string& geoPath,
        const std::string& fragPath);

    BIND_METHOD()
    static std::size_t getMemory();

    static void clear() noexcept;
};

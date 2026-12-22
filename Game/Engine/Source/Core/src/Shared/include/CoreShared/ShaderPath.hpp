#pragma once

#include <Runtime/Graphics/ShaderTranslator.hpp>
#include <Utils/ShaderLoader.hpp>

#include <optional>
#include <string>
#include <string_view>

namespace ludork::engine::shaders {

struct ShaderPath {
    std::string logical;
    std::string source;
    std::string encrypted;
    sf::Shader::Type type;

    static std::optional<ShaderPath> classify(const std::string& path);
    static ShaderPath requested(const std::string& path);
    std::string_view stem() const;
};

runtime::graphics::ShaderTranslator::Stage shaderStage(sf::Shader::Type type);
ShaderLoader::ShaderSourceResult readShaderSource(const ShaderPath& path);

}  // namespace ludork::engine::shaders

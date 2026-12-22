#include <CoreShared/ShaderPath.hpp>

#include <LudorkGenerated/ResourceFileConstants.hpp>
#include <Runtime/AssetPath.hpp>
#include <StringUtils.hpp>

#include <stdexcept>
#include <utility>

namespace ludork::engine::shaders {
namespace {

sf::Shader::Type shaderType(generated::resources::ShaderStage stage) {
    using generated::resources::ShaderStage;
    switch (stage) {
        case ShaderStage::Vertex:
            return sf::Shader::Type::Vertex;
        case ShaderStage::Geometry:
            return sf::Shader::Type::Geometry;
        case ShaderStage::Fragment:
            return sf::Shader::Type::Fragment;
    }
    throw std::invalid_argument("Invalid shader stage");
}

}  // namespace

std::optional<ShaderPath> ShaderPath::classify(const std::string& path) {
    const auto dot = path.find_last_of("./");
    if (dot == std::string::npos || dot == 0 || path[dot] != '.' ||
        path[dot - 1] == '/') {
        return std::nullopt;
    }
    const auto suffix =
        standard::asciiLowercase(std::string_view(path).substr(dot));
    for (const auto& extension : generated::resources::ShaderExtensions) {
        if (suffix == extension.source || suffix == extension.encrypted) {
            const auto logical = path.substr(0, dot).append(extension.source);
            return ShaderPath{
                logical, suffix == extension.source ? path : logical,
                suffix == extension.encrypted
                    ? path
                    : path.substr(0, dot).append(extension.encrypted),
                shaderType(extension.stage)};
        }
    }
    return std::nullopt;
}

ShaderPath ShaderPath::requested(const std::string& path) {
    static_cast<void>(runtime::AssetPath::parse(path));
    auto shader = classify(path);
    if (!shader) {
        throw std::invalid_argument(
            "Shader asset path must use .frag, .vert, or .geom: " + path);
    }
    if (path == shader->encrypted) {
        throw std::invalid_argument(
            "Shader asset path must use .frag, .vert, or .geom rather than "
            "an encrypted extension: " +
            path);
    }
    return std::move(*shader);
}

std::string_view ShaderPath::stem() const {
    return std::string_view(logical).substr(0, logical.rfind('.'));
}

runtime::graphics::ShaderTranslator::Stage shaderStage(sf::Shader::Type type) {
    using Stage = runtime::graphics::ShaderTranslator::Stage;
    switch (type) {
        case sf::Shader::Type::Vertex:
            return Stage::Vertex;
        case sf::Shader::Type::Geometry:
            return Stage::Geometry;
        case sf::Shader::Type::Fragment:
            return Stage::Fragment;
    }
    throw std::invalid_argument("Invalid shader type");
}

}  // namespace ludork::engine::shaders

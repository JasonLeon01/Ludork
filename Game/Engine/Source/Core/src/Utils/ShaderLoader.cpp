#include <Utils/ShaderLoader.hpp>
#include <Runtime/Graphics/ShaderCache.hpp>
#include <Runtime/Graphics/SceneLighting.hpp>
#include <SFML/Graphics/GraphicsBackend.hpp>
#include <Sha256.hpp>
#include <CoreShared/ShaderPath.hpp>

#include <EncryptedPayload.hpp>
#include <Runtime/AssetStore.hpp>

#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include <utility>

namespace shaders = ludork::engine::shaders;

ShaderLoader::ShaderSourceResult shaders::readShaderSource(
    const ShaderPath& path) {
    try {
        const auto input = ludork::runtime::assetStore().readFirst(
            {path.source, path.encrypted});
        if (!input) {
            return {{}, path.source, "Shader file not found: " + path.source};
        }
        const auto& bytes = input->bytes;
        std::string source;
        if (input->path == path.encrypted) {
            try {
                source = ludork::standard::decodeEncryptedPayload(
                    bytes, ludork::standard::shaderFormat(), input->path);
            } catch (const std::runtime_error& error) {
                return {{}, input->path, error.what()};
            }
        } else {
            source.assign(bytes.begin(), bytes.end());
        }
        constexpr std::string_view marker = "// LUDORK_SCENE_LIGHTING";
        const auto position = source.find(marker);
        if (position != std::string::npos) {
            source.replace(position, marker.size(),
                           ludork::runtime::graphics::sceneLightingGlsl());
        }
        return {
            std::move(source),
            input->path,
            {},
            ludork::standard::sha256(std::string_view(
                reinterpret_cast<const char*>(bytes.data()), bytes.size()))};
    } catch (const std::exception& error) {
        return {{},
                path.source,
                "Shader file could not be read: " + path.source + " (" +
                    error.what() + ")"};
    }
}

namespace {

ShaderLoadResult loadProgram(
    const std::vector<std::pair<std::string, sf::Shader::Type>>& stages) {
    ludork::runtime::graphics::ShaderCache::Program program;
    try {
        const auto device = sf::rhi::getDevice();
        const bool preview =
            device && device->backend() == sf::GraphicsBackend::OpenGL;
        for (const auto& [path, type] : stages) {
            const auto shader = shaders::ShaderPath::requested(path);
            const auto stage = shaders::shaderStage(type);
            std::string text;
            if (preview) {
                auto source = shaders::readShaderSource(shader);
                if (!source) {
                    return {nullptr, {}, source.resolvedPath, source.error};
                }
                text = std::move(source.source);
            }
            program.source.stages.push_back(
                {stage, std::move(text), shader.logical});
        }
        return {ludork::runtime::graphics::ShaderCache::instantiate(program),
                {},
                stages.front().first,
                {}};
    } catch (const std::exception& error) {
        return {nullptr, {}, stages.front().first, error.what()};
    }
}

}  // namespace

ShaderLoader::ShaderSourceResult ShaderLoader::readSource(
    const std::string& shaderPath) {
    return shaders::readShaderSource(
        shaders::ShaderPath::requested(shaderPath));
}

std::optional<sf::Shader::Type> ShaderLoader::inferType(
    const std::string& shaderPath) {
    return shaders::ShaderPath::requested(shaderPath).type;
}

ShaderLoadResult ShaderLoader::load(
    const std::string& shaderPath, std::optional<sf::Shader::Type> shaderType) {
    return loadProgram(
        {{shaderPath, shaderType.value_or(inferType(shaderPath).value())}});
}

ShaderLoadResult ShaderLoader::load(const std::string& vertexPath,
                                    const std::string& fragmentPath) {
    return loadProgram({{vertexPath, sf::Shader::Type::Vertex},
                        {fragmentPath, sf::Shader::Type::Fragment}});
}

ShaderLoadResult ShaderLoader::load(const std::string& vertexPath,
                                    const std::string& geometryPath,
                                    const std::string& fragmentPath) {
    return loadProgram({{vertexPath, sf::Shader::Type::Vertex},
                        {geometryPath, sf::Shader::Type::Geometry},
                        {fragmentPath, sf::Shader::Type::Fragment}});
}

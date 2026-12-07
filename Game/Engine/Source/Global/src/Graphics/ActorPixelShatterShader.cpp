#include <Graphics/ActorPixelShatterShader.hpp>

#include <Runtime/ConcurrentResourceCache.hpp>
#include <Runtime/Graphics/BuiltinShaders.hpp>
#include <Runtime/Graphics/SceneLighting.hpp>

#include <stdexcept>

namespace {

ludork::runtime::ConcurrentResourceCache<sf::Shader>& shatterShaders() {
    static ludork::runtime::ConcurrentResourceCache<sf::Shader> cache;
    return cache;
}

}  // namespace

std::shared_ptr<sf::Shader> ActorPixelShatterShader::load() {
    return shatterShaders().getOrLoad("ActorPixelShatter", []() {
        using ludork::runtime::graphics::BuiltinShaders;
        return ludork::runtime::graphics::ShaderCache::instantiate(
            BuiltinShaders::program(BuiltinShaders::Kind::ActorPixelShatter));
    });
}

void ActorPixelShatterShader::bindLighting(
    const std::shared_ptr<sf::Shader>& shader) {
    if (!shader) {
        throw std::invalid_argument("Actor pixel shatter requires a shader");
    }
    ludork::runtime::graphics::bindSceneLighting(*shader);
}

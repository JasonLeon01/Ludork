#include <UI/TextEffectResources.hpp>

#include <Runtime/ConcurrentResourceCache.hpp>
#include <Runtime/Graphics/BuiltinShaders.hpp>

#include <SFML/Graphics/Shader.hpp>

#include <cstdint>
#include <iostream>
#include <mutex>
#include <exception>
#include <unordered_set>

namespace ludork::engine::text_effects {

namespace {

struct TextEffectResourceState {
    ludork::runtime::ConcurrentResourceCache<sf::Shader> shaders;
    std::mutex mutex;
    std::unordered_set<std::string> failedShaders;
    std::unordered_set<std::string> warnings;
    std::uint64_t generation = 0;
};

TextEffectResourceState& resourceState() {
    static TextEffectResourceState state;
    return state;
}

}  // namespace

void warnOnce(const std::string& key, const std::string& message) {
    TextEffectResourceState& state = resourceState();
    bool inserted;
    {
        const std::lock_guard<std::mutex> lock(state.mutex);
        inserted = state.warnings.insert(key).second;
    }
    if (inserted) {
        std::cerr << message << '\n';
    }
}

std::shared_ptr<sf::Shader> loadShader() {
    TextEffectResourceState& state = resourceState();
    if (!sf::Shader::isAvailable()) {
        warnOnce("Text.shaderUnavailable",
                 "Text effects are disabled because shaders are unavailable");
        return nullptr;
    }
    using runtime::graphics::BuiltinShaders;
    const auto& program =
        BuiltinShaders::program(BuiltinShaders::Kind::TextEffects);
    const auto& path = program.source.stages.front().name;
    std::uint64_t generation;
    {
        const std::lock_guard<std::mutex> lock(state.mutex);
        if (state.failedShaders.contains(path)) {
            return nullptr;
        }
        generation = state.generation;
    }
    try {
        return state.shaders.getOrLoad(path, [&]() {
            return runtime::graphics::ShaderCache::instantiate(program);
        });
    } catch (const std::exception& error) {
        bool activeGeneration;
        {
            const std::lock_guard<std::mutex> lock(state.mutex);
            activeGeneration = state.generation == generation;
            if (activeGeneration) {
                state.failedShaders.insert(path);
            }
        }
        if (activeGeneration) {
            warnOnce("Text.shaderLoad:" + path, error.what());
        }
        return nullptr;
    }
}

void clearResources() noexcept {
    TextEffectResourceState& state = resourceState();
    const std::lock_guard<std::mutex> lock(state.mutex);
    ++state.generation;
    state.shaders.clear();
    state.failedShaders.clear();
    state.warnings.clear();
}

}  // namespace ludork::engine::text_effects

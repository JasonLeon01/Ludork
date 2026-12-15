#pragma once

#include <Graphics/Materials/MaterialProgramCache.hpp>
#include <Runtime/AssetStore.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace ludork::engine::materials {

class MaterialProgramCache::Impl {
public:
    struct TextureBinding {
        const sf::Texture* pointer = nullptr;
        unsigned int nativeHandle = 0;

        bool operator==(const TextureBinding& other) const = default;
    };

    struct CachedParameter {
        using Value =
            std::variant<std::monostate, bool, float, sf::Vector2f,
                         sf::Vector3f, sf::Glsl::Vec4, TextureBinding>;
        bool active = false;
        std::size_t parameterIndex = 0;
        Value cachedValue;
    };

    struct ContextState {
        bool initialized = false;
        float time = 0.0f;
        sf::Vector2f textureSize;
        sf::Glsl::Vec4 textureRect;
        float tile = 0.0f;
        float cellSize = 0.0f;
        sf::Glsl::Vec4 tint;
        SurfaceProperties surfaceProperties;
        std::array<float, 16> worldTransform{};
        std::array<float, 16> worldToLightUV{};
        sf::Vector2f targetSize;
        sf::Glsl::Vec4 reflectionBounds;
        float reflectionAxis = 0.0f;
        float lighting = 0.0f;
        float reflection = 0.0f;
        float premultipliedSource = 0.0f;
        sf::Vector3f uniformAmbient{1.0f, 1.0f, 1.0f};
        float useAmbientTexture = 1.0f;
        TextureBinding ambientLight;
        TextureBinding directLight;
        TextureBinding reflectionSource;
    };

    struct ActiveContextUniforms {
        bool texture = false;
        bool time = false;
        bool textureSize = false;
        bool textureRect = false;
        bool tile = false;
        bool cellSize = false;
        bool tint = false;
        bool hue = false;
        bool opacity = false;
        bool lightBlock = false;
        bool lightingWeight = false;
        bool worldTransform = false;
        bool worldToLightUV = false;
        bool targetSize = false;
        bool reflectionBounds = false;
        bool reflectionAxis = false;
        bool lighting = false;
        bool reflection = false;
        bool premultipliedSource = false;
        bool uniformAmbient = false;
        bool useAmbientTexture = false;
        bool ambientLight = false;
        bool directLight = false;
        bool reflectionSource = false;
    };

    struct Program {
        std::shared_ptr<sf::Shader> shader;
        MaterialCompiler::Sources sources;
        std::unordered_set<std::string> activeUniforms;
        ActiveContextUniforms activeContext;
        std::vector<CachedParameter> cachedParameters;
        ContextState contextState;
        std::string materialSignature;
        std::string layerSignature;
    };

    struct ProgramPointerKey {
        const MaterialResource* material = nullptr;
        const MaterialResource* layer = nullptr;
        std::uint8_t pass = 0;
        bool preview = false;

        bool operator==(const ProgramPointerKey& other) const = default;
    };

    struct ProgramPointerKeyHash {
        std::size_t operator()(const ProgramPointerKey& key) const noexcept {
            std::size_t seed =
                std::hash<const MaterialResource*>{}(key.material);
            seed ^= std::hash<const MaterialResource*>{}(key.layer) +
                    0x9e3779b9u + (seed << 6) + (seed >> 2);
            seed ^= std::hash<std::uint8_t>{}(key.pass) + 0x9e3779b9u +
                    (seed << 6) + (seed >> 2);
            seed ^= std::hash<bool>{}(key.preview) + 0x9e3779b9u + (seed << 6) +
                    (seed >> 2);
            return seed;
        }
    };

    struct TextureEntry {
        std::shared_ptr<sf::Texture> texture;
        std::optional<ludork::runtime::AssetStore::AssetStat> stat;
    };

    Program& program(const MaterialResource& material,
                     const MaterialResource* layer,
                     MaterialCompiler::Pass pass);
    std::shared_ptr<sf::Texture> texture(const std::string& path);
    void parameters(Program& program, const MaterialResource& material,
                    const RuntimeData::Map& overrides,
                    const MaterialResource* layer,
                    const RuntimeData::Map& layerOverrides);
    void context(Program& program, const Context& context);

    static TextureBinding textureBinding(const sf::Texture& value) {
        return {&value, value.getNativeHandle()};
    }
    static bool equalsCachedValue(const CachedParameter::Value& left,
                                  const CachedParameter::Value& right);

    std::unordered_map<std::string, Program> programs;
    std::unordered_map<ProgramPointerKey, Program*, ProgramPointerKeyHash>
        programPointers;
    std::uint64_t bindCount = 0;
    std::unordered_map<std::string, TextureEntry> textures;
    std::shared_ptr<sf::Texture> defaultTexture;
};

}  // namespace ludork::engine::materials

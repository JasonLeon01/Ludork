#pragma once

#include <EngineRuntimeApi.hpp>
#include <General/SurfaceProperties.hpp>
#include <Graphics/Materials/MaterialCompiler.hpp>
#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/Shader.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/Graphics/Transform.hpp>

#include <memory>
#include <cstdint>

namespace ludork::engine::materials {

class LUDORK_ENGINE_API MaterialProgramCache {
public:
    struct Context {
        sf::Vector2u textureSize{1, 1};
        sf::IntRect textureRect{{0, 0}, {1, 1}};
        sf::Color tint = sf::Color::White;
        SurfaceProperties surfaceProperties;
        float time = 0.0f;
        bool tile = false;
        float cellSize = 32.0f;
        sf::Transform worldTransform;
        sf::Vector2u targetSize{1, 1};
        sf::FloatRect worldView{{0.0f, 0.0f}, {1.0f, 1.0f}};
        float viewRotation = 0.0f;
        const sf::Texture* ambientLight = nullptr;
        const sf::Texture* directLight = nullptr;
        const sf::Texture* reflectionSource = nullptr;
        sf::Vector2f reflectionMin{};
        sf::Vector2f reflectionMax{};
        float reflectionAxis = 0.0f;
        sf::Vector3f uniformAmbient{1.0f, 1.0f, 1.0f};
        bool useAmbientTexture = true;
        bool lighting = false;
        bool reflection = false;
        bool premultipliedSource = false;
        sf::Transform worldToLightUV;
    };

    struct ReflectionPage {
        const sf::Texture* source = nullptr;
        sf::Vector2f minimum{};
        sf::Vector2f maximum{};
        float axis = 0.0f;

        void bind(Context& context) const {
            context.reflection = true;
            context.reflectionSource = source;
            context.reflectionMin = minimum;
            context.reflectionMax = maximum;
            context.reflectionAxis = axis;
        }
    };

    MaterialProgramCache();
    ~MaterialProgramCache();
    MaterialProgramCache(const MaterialProgramCache&) = delete;
    MaterialProgramCache& operator=(const MaterialProgramCache&) = delete;

    std::shared_ptr<sf::Shader> bind(const MaterialResource& material,
                                     const RuntimeData::Map& parameters,
                                     const MaterialResource* layer,
                                     const RuntimeData::Map& layerParameters,
                                     MaterialCompiler::Pass pass,
                                     const Context& context);
    bool canBatchSprites(const MaterialResource& material,
                         MaterialCompiler::Pass pass);
    void clear();
    std::uint64_t bindCount() const;

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace ludork::engine::materials

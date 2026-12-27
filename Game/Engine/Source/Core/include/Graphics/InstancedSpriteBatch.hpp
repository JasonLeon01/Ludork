#pragma once

#include <EngineRuntimeApi.hpp>
#include <Graphics/Materials/MaterialProgramCache.hpp>
#include <Graphics/SpriteInstance.hpp>
#include <Runtime/RuntimeData.hpp>
#include <SFML/Graphics/RenderStates.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/Graphics/Transform.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

LUDORK_ENGINE_API sf::Transform spriteInstanceTransform(
    const SpriteInstance& instance);

class LUDORK_ENGINE_API InstancedSpriteBatch {
public:
    struct Statistics {
        std::size_t drawCalls = 0;
        std::size_t uploadedVertices = 0;
        std::size_t uploadedTexels = 0;
    };

    InstancedSpriteBatch();
    ~InstancedSpriteBatch();
    InstancedSpriteBatch(const InstancedSpriteBatch&) = delete;
    InstancedSpriteBatch& operator=(const InstancedSpriteBatch&) = delete;

    std::shared_ptr<sf::Texture> texture;
    std::shared_ptr<const ludork::engine::materials::MaterialResource>
        materialResource;
    RuntimeData::Map materialParameters;

    void reset(std::span<const SpriteInstance> instances);
    void resize(std::size_t count);
    void update(std::size_t first, std::span<const SpriteInstance> changed);
    sf::FloatRect localBounds() const;
    const Statistics& statistics() const noexcept;

    void draw(sf::RenderTarget& target, sf::RenderStates states,
              ludork::engine::materials::MaterialProgramCache& programs,
              ludork::engine::materials::MaterialProgramCache::Context context,
              std::span<const std::size_t> coveredSlots = {},
              std::uint8_t coverAlpha = 255);

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

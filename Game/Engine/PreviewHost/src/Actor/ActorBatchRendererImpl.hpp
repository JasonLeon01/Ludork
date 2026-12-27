#pragma once

#include "Actor/ActorBatchRenderer.hpp"

#include <General/SurfaceProperties.hpp>
#include <Graphics/Materials/MaterialProgramCache.hpp>
#include <Graphics/InstancedSpriteBatch.hpp>

#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Graphics/Shader.hpp>
#include <SFML/Graphics/Texture.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace ludork::preview_host::actor_batch_detail {

struct FileStamp {
    bool exists = false;
    std::uint64_t size = 0;
    double modified = 0.0;

    bool operator==(const FileStamp&) const = default;
};

struct ActorVisualRequest {
    std::string id;
    std::string texturePath;
    sf::IntRect textureRect;
    std::string material;
    RuntimeData::Map materialParameters;
    SurfaceProperties surfaceProperties;
};

}  // namespace ludork::preview_host::actor_batch_detail

namespace ludork::preview_host {

struct ActorBatchRenderer::Impl {
    void reset(const std::filesystem::path& projectPath);
    RuntimeData render(const RuntimeData::Map& request, FrameFiles& frameFiles);

private:
    static constexpr unsigned int maximumAtlasSize = 2048;
    static constexpr unsigned int atlasGutter = 1;

    struct PackedActorVisual {
        actor_batch_detail::ActorVisualRequest visual;
        std::size_t page = 0;
        sf::Vector2u position;
        sf::Vector2i offset;
        sf::Vector2u frameSize;
        float scale = 1.f;
        std::shared_ptr<InstancedSpriteBatch> instances;
        std::shared_ptr<const ludork::engine::materials::MaterialResource>
            material;
        bool materialError = false;
        std::string error;
    };

    struct AtlasLayout {
        sf::Vector2u size;
        std::vector<std::size_t> visualIndices;
    };

    struct TextureCacheEntry {
        actor_batch_detail::FileStamp stamp;
        std::shared_ptr<sf::Texture> texture;
        std::string error;
    };

    PackedActorVisual parseVisual(const RuntimeData& value, std::size_t index,
                                  unsigned int limit);
    std::vector<AtlasLayout> pack(std::vector<PackedActorVisual>& visuals,
                                  unsigned int limit) const;
    std::vector<std::uint8_t> renderPage(
        const AtlasLayout& layout, std::vector<PackedActorVisual>& visuals,
        std::size_t pageIndex, float time);
    sf::RenderTexture& pageBuffer(const sf::Vector2u& size,
                                  std::size_t pageIndex);
    void renderVisual(sf::RenderTexture& target, PackedActorVisual& packed,
                      float time, sf::BlendMode blend);
    const TextureCacheEntry& loadTexture(const std::string& path);
    sf::Shader& requireErrorShader();
    void drawError(sf::RenderTexture& target, const sf::Texture& texture,
                   const sf::IntRect& rect, const sf::Transform& transform,
                   sf::BlendMode blend);

    std::unordered_map<std::string, TextureCacheEntry> textures_;
    ludork::engine::materials::MaterialProgramCache materials_;
    std::vector<std::unique_ptr<sf::RenderTexture>> pageBuffers_;
    std::shared_ptr<sf::Shader> errorShader_;
};

}  // namespace ludork::preview_host

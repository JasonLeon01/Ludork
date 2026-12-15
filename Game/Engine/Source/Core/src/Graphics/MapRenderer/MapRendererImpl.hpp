#pragma once

#include <Graphics/MapRenderer.hpp>
#include <Gameplay/TileLayer.hpp>
#include <Gameplay/Tilemap/Tilemap.hpp>
#include <Runtime/Graphics/BuiltinShaders.hpp>

#include <compare>
#include <map>
#include <span>
#include <tuple>
#include <unordered_map>

class MapRenderer::Impl {
public:
    struct StaticLightCache {
        Light light;
        bool valid = false;
        float maskDensity = 0.0f;
        std::uint64_t lastUse = 0;
        std::unique_ptr<sf::RenderTexture> texture;

        bool matches(const Light& value, sf::Vector2u size) const;
        bool intersects(const sf::FloatRect& bounds) const;
    };

    struct LayerOcclusion {
        std::weak_ptr<TileLayer> layer;
        std::shared_ptr<const TileLayerGraphics::Occlusion> geometry;
        std::shared_ptr<const ludork::engine::materials::MaterialResource>
            material;
        sf::Transform transform;
        sf::Vector2f displacement;
        std::vector<int> frames;
        std::uint64_t revision = 0;
        std::size_t uses = 0;
        std::size_t previousUses = 0;

        sf::FloatRect worldBounds(const sf::IntRect& cells) const;
    };

    struct DynamicLightTexture {
        std::shared_ptr<sf::RenderTexture> transmission;
        std::shared_ptr<sf::Texture> occupancy;
    };

    struct DynamicLightCache {
        sf::Vector2u size;
        std::uint64_t lastUse = 0;
        DynamicLightTexture texture;
    };

    struct ReflectionKey {
        bool upwards;
        float axis;
        auto operator<=>(const ReflectionKey&) const = default;
    };
    using ReflectionPages = TileLayerGraphics::ReflectionPages;
    struct ReflectionPlane {
        sf::FloatRect bounds;
        ReflectionPages pages;
    };
    struct ReflectionTarget {
        std::unique_ptr<sf::RenderTexture> colour;
        std::unique_ptr<sf::RenderTexture> ambient;
    };
    struct ReflectionStrip {
        TileLayerGraphics::ReflectionSegment cells;
        sf::FloatRect bounds;
        float axis;
    };
    struct ReflectionLayer {
        std::weak_ptr<TileLayer> layer;
        std::shared_ptr<const ludork::engine::materials::MaterialResource>
            material;
        sf::Transform transform;
        std::size_t geometryRevision = 0;
        std::vector<ReflectionStrip> strips;
        bool used = false;
    };
    struct PreparedSprite {
        const Sprite* sprite = nullptr;
        std::shared_ptr<const ludork::engine::materials::MaterialResource>
            resource;
        RuntimeData::Map parameters;
        SurfaceProperties surfaceProperties;
        ludork::engine::materials::MaterialCompiler::Analysis analysis;
        sf::FloatRect worldBounds;
        sf::FloatRect frameBounds;
        const ReflectionPages* reflections = nullptr;
        bool inView = false;
        bool matchesMaterial(
            const Sprite& value,
            const ludork::engine::materials::MaterialResource* material) const;
        float bottom() const {
            return frameBounds.position.y + frameBounds.size.y;
        }
        ReflectionKey plane() const {
            const bool up = analysis.reflectUpwards;
            return {up, up ? bottom() : frameBounds.position.y};
        }
    };

    const sf::RenderTexture& render(const Scene& scene, const View& view,
                                    const Options& options,
                                    const DrawHooks& hooks,
                                    const sf::Texture* overlay);
    void renderTo(sf::RenderTexture& output, const Scene& scene,
                  const View& view, const Options& options,
                  const DrawHooks& hooks, const sf::Texture* overlay);
    void prepareSprites(const Scene& scene, const sf::Transform& clipTransform,
                        const DrawHooks& hooks);
    const std::vector<std::size_t>& spriteIndices(const std::string& layer,
                                                  int priority) const;
    void drawContent(const Scene& scene, sf::RenderTarget& target,
                     const sf::RenderStates& states, const Options& options,
                     const DrawHooks& hooks,
                     const ReflectionKey* capture = nullptr,
                     ReflectionTarget* reflectionTarget = nullptr);
    void drawSprites(std::span<const std::size_t> indices,
                     sf::RenderTarget& target, const sf::RenderStates& states,
                     const Options& options, const DrawHooks& hooks,
                     const ReflectionKey* capture);
    void drawSprite(const Sprite& sprite, sf::RenderTarget& target,
                    const sf::RenderStates& states, float time,
                    const ReflectionPages* pages = nullptr);
    void flushSpriteBatch(
        sf::RenderTarget& target, const sf::RenderStates& baseStates,
        const PreparedSprite& batch,
        ludork::engine::materials::MaterialCompiler::Pass pass, float time);
    static void appendSpriteQuad(std::vector<sf::Vertex>& vertices,
                                 const Sprite& sprite, sf::Color tint);
    static std::vector<sf::Vertex> buildLightDisc(sf::Vector2f center,
                                                  float radius);
    void updateReflectionLayers(const Scene& scene);
    void captureReflections(const Scene& scene, const View& view,
                            const Options& options);
    TileLayerGraphics::ReflectionLookup reflectionLookup(
        const TileLayer& layer, sf::Vector2i origin,
        const ReflectionKey* capture) const;
    void renderLighting(const Scene& scene, const View& view,
                        const Options& options);
    void updateOcclusion(const Scene& scene, float time);
    bool hasCachedOcclusion(const sf::FloatRect& bounds) const;
    void invalidateOcclusion(const sf::FloatRect& worldBounds);
    void invalidateArea(const LayerOcclusion& layer,
                        const TileLayerGraphics::Occlusion::Area& area);
    void invalidateLayer(const LayerOcclusion& layer);
    void invalidateChangedCells(const LayerOcclusion& layer,
                                const TileLayerGraphics::Occlusion& next);
    void renderTransmission(const Scene& scene, const sf::FloatRect& required,
                            float density);
    void drawSpriteTransmission(const Sprite& sprite, sf::RenderTarget& target);
    void drawPanorama(sf::RenderTarget& destination, const Scene& scene,
                      const View& view, const Options& options);
    void renderAmbient(const Scene& scene, const View& view,
                       const Options& options);
    static sf::Color ambientTint(sf::Color value);
    static void drawRegionAmbient(sf::RenderTexture& texture,
                                  const sf::View& view, sf::Color base,
                                  const std::vector<const Region*>& regions);
    void setReflectionAmbient(ReflectionTarget& page, const sf::View& view,
                              sf::Color base,
                              const std::vector<const Region*>& regions);
    const sf::Texture& ambientTexture() const;
    const sf::Texture& fogNoiseTexture();
    void drawFog(sf::RenderTarget& destination, const MapFogSettings& settings,
                 const sf::FloatRect& bounds,
                 const sf::Transform& clipTransform, const View& view,
                 const Options& options);
    using ShaderKind = ludork::runtime::graphics::BuiltinShaders::Kind;
    std::shared_ptr<sf::Shader> shader(ShaderKind kind);
    sf::RenderTexture& target(std::unique_ptr<sf::RenderTexture>& value,
                              sf::Vector2u size);
    std::vector<std::size_t> prepareLightCaches(
        const std::vector<Light>& lights,
        const std::vector<sf::Vector2u>& sizes);
    DynamicLightTexture dynamicLightTexture(sf::Vector2u size,
                                            bool transmission);
    void trimDynamicLightingCache();
    static sf::Vector2u occupancyTextureSize(sf::Vector2u cells);
    void prepareOccupancy(sf::Vector2u size);
    void fillOccupancy(const sf::IntRect& bounds);
    std::shared_ptr<sf::Texture> createOccupancyTexture(sf::Vector2u size);
    static sf::View nativeView(const View& view);
    static sf::Vector3f colour(const sf::Color& value, bool alpha);
    static void setViewUniforms(sf::Shader& shader, const Scene& scene,
                                const View& view);
    static bool layerVisible(const Scene& scene, const Sprite& sprite);
    static std::vector<const Region*> orderedRegions(const Scene& scene);
    static void validate(const Scene& scene, const View& view,
                         const Options& options);

    Statistics statistics_;
    std::map<std::tuple<const TileLayer*, int, int>, ReflectionLayer>
        reflectionLayers_;
    std::map<ReflectionKey, ReflectionPlane> reflectionPlanes_;
    std::vector<ReflectionTarget> reflectionTargets_;
    std::unique_ptr<sf::RenderTexture> output_;
    std::unique_ptr<sf::RenderTexture> ambient_;
    std::unique_ptr<sf::RenderTexture> transmission_;
    std::unique_ptr<sf::RenderTexture> directLight_;

    std::unique_ptr<sf::RenderTexture> layerEffect_;
    std::unique_ptr<sf::RenderTexture> fogHalfTarget_;
    std::unique_ptr<sf::Texture> uniformAmbientTexture_;
    sf::Color uniformAmbientColor_{0, 0, 0, 0};
    bool uniformAmbientActive_ = false;
    sf::Vector3f uniformAmbientRgb_{1.0f, 1.0f, 1.0f};
    std::unique_ptr<sf::Texture> fogNoiseTexture_;
    std::vector<PreparedSprite> preparedSprites_;
    std::unordered_map<std::string,
                       std::unordered_map<int, std::vector<std::size_t>>>
        spriteGroups_;
    bool preparedSpritesValid_ = false;
    std::vector<sf::Vertex> spriteBatchVertices_;
    std::unordered_map<ShaderKind, std::shared_ptr<sf::Shader>> shaders_;
    ludork::engine::materials::MaterialProgramCache materialPrograms_;
    ludork::engine::materials::MaterialProgramCache::Context materialContext_;
    ludork::engine::materials::MaterialCompiler::Pass materialPass_ =
        ludork::engine::materials::MaterialCompiler::Pass::Color;
    void drawOverlay(const sf::Texture& overlay, sf::RenderTarget& target,
                     const View& view);

    std::vector<StaticLightCache> lightCaches_;
    std::vector<DynamicLightCache> dynamicLightCaches_;
    std::uint64_t lightingCacheUse_ = 0;
    std::uint64_t dynamicLightingCacheBytes_ = 0;
    std::vector<std::uint8_t> occupancyPixels_;
    sf::Vector2u occupancyPixelSize_;
    std::size_t occupancyRowBytes_ = 0;
    std::shared_ptr<sf::Texture> occupancy_;
    std::map<std::tuple<const TileLayer*, int, int>, LayerOcclusion>
        layerOcclusion_;
    float occlusionTime_ = 0.0f;
    sf::FloatRect transmissionRect_;
    sf::IntRect transmissionCells_;
    float transmissionDensity_ = 0.0f;
    bool transmissionValid_ = false;
};

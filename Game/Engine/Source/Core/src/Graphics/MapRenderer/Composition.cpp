#include "MapRendererImpl.hpp"

#include <EngineState.hpp>
#include <Runtime/Graphics/ScopedSceneLighting.hpp>
#include <Utils/Render.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace {

constexpr unsigned int FogNoiseSize = 128;

sf::FloatRect regionBounds(const MapRenderer::Region& region) {
    constexpr float cell = static_cast<float>(EngineState::CellSize);
    return {sf::Vector2f(region.cellOrigin) * cell,
            sf::Vector2f(region.tilemap->getSize()) * cell};
}

bool sameParameters(const RuntimeData::Map& left,
                    const RuntimeData::Map& right) {
    return left.size() == right.size() &&
           std::all_of(left.begin(), left.end(), [&right](const auto& entry) {
               const auto found = right.find(entry.first);
               return found != right.end() &&
                      entry.second.equals(found->second);
           });
}

RuntimeData::Map snapshotParameters(const RuntimeData::Map& parameters) {
    RuntimeData::Map snapshot;
    snapshot.reserve(parameters.size());
    for (const auto& [id, value] : parameters) {
        // A native caller may retain writable vector or colour components.
        const auto* components = value.getIf<RuntimeData::Array>();
        snapshot.emplace(id, components ? RuntimeData(*components) : value);
    }
    return snapshot;
}

std::uint32_t fogHash(std::uint32_t x, std::uint32_t y, std::uint32_t seed) {
    std::uint32_t h = x * 374761393u + y * 668265263u + seed * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

float fogTileNoise(float x, float y, int period, std::uint32_t seed) {
    const int x0 = static_cast<int>(std::floor(x));
    const int y0 = static_cast<int>(std::floor(y));
    const float fx = x - static_cast<float>(x0);
    const float fy = y - static_cast<float>(y0);
    const float sx = fx * fx * (3.0f - 2.0f * fx);
    const float sy = fy * fy * (3.0f - 2.0f * fy);
    const auto sample = [&](int ix, int iy) {
        const std::uint32_t wx =
            static_cast<std::uint32_t>(((ix % period) + period) % period);
        const std::uint32_t wy =
            static_cast<std::uint32_t>(((iy % period) + period) % period);
        return static_cast<float>(fogHash(wx, wy, seed) & 0xFFFFu) / 65535.0f;
    };
    const float n00 = sample(x0, y0);
    const float n10 = sample(x0 + 1, y0);
    const float n01 = sample(x0, y0 + 1);
    const float n11 = sample(x0 + 1, y0 + 1);
    const float nx0 = n00 + (n10 - n00) * sx;
    const float nx1 = n01 + (n11 - n01) * sx;
    return nx0 + (nx1 - nx0) * sy;
}

}  // namespace

bool MapRenderer::Impl::PreparedSprite::matchesMaterial(
    const Sprite& value,
    const ludork::engine::materials::MaterialResource* material) const {
    return resource.get() == material &&
           surfaceProperties == value.surfaceProperties &&
           sameParameters(parameters, value.materialParameters);
}

void MapRenderer::Impl::prepareSprites(const Scene& scene,
                                       const sf::Transform& clipTransform,
                                       const DrawHooks& hooks) {
    std::unordered_map<std::string, int> regionPriorities;
    regionPriorities.reserve(scene.regions.size());
    for (const Region& region : scene.regions) {
        if (region.tilemap) {
            regionPriorities.emplace(region.id, region.priority);
        }
    }
    spriteGroups_.clear();
    std::unordered_map<std::string, std::unordered_map<std::string, bool>>
        visibility;
    preparedSprites_.resize(scene.sprites.size());
    for (std::size_t index = 0; index < scene.sprites.size(); ++index) {
        const Sprite& sprite = scene.sprites[index];
        PreparedSprite& entry = preparedSprites_[index];
        entry.sprite = &sprite;
        bool visibleLayer = false;
        if (sprite.visible) {
            auto [found, inserted] =
                visibility[sprite.layer].try_emplace(sprite.regionId, false);
            if (inserted) {
                found->second = layerVisible(scene, sprite);
            }
            visibleLayer = found->second;
        }
        entry.inView = false;
        entry.reflections = nullptr;
        if (sprite.texture && sprite.textureRect.size.x != 0 &&
            sprite.textureRect.size.y != 0 && visibleLayer) {
            const auto resource =
                sprite.materialResource
                    ? sprite.materialResource
                    : ludork::engine::materials::MaterialResource::load(
                          sprite.material);
            if (!entry.matchesMaterial(sprite, resource.get())) {
                const auto analysis =
                    ludork::engine::materials::MaterialCompiler::analyse(
                        *resource, sprite.materialParameters,
                        sprite.surfaceProperties);
                entry.parameters =
                    snapshotParameters(sprite.materialParameters);
                entry.surfaceProperties = sprite.surfaceProperties;
                entry.analysis = analysis;
                entry.resource = resource;
            }
            const sf::Vector2f offset = entry.resource->maximumVertexOffset();
            const sf::Vector2f size(std::abs(sprite.textureRect.size.x),
                                    std::abs(sprite.textureRect.size.y));
            entry.frameBounds = sprite.transform.transformRect({{}, size});
            entry.worldBounds = offset == sf::Vector2f{}
                                    ? entry.frameBounds
                                    : sprite.transform.transformRect(
                                          {-offset, size + offset * 2.0f});
            entry.inView = intersectsCamera(entry.worldBounds, clipTransform);
        } else {
            entry.resource.reset();
            entry.parameters.clear();
        }
        if (visibleLayer &&
            (entry.resource || sprite.instances || hooks.beforeSprite ||
             hooks.afterSprite || hooks.drawDistortion)) {
            const auto found = regionPriorities.find(sprite.regionId);
            const int priority =
                found == regionPriorities.end() ? 0 : found->second;
            spriteGroups_[sprite.layer][priority].push_back(index);
        }
    }
    preparedSpritesValid_ = true;
}

const std::vector<std::size_t>& MapRenderer::Impl::spriteIndices(
    const std::string& layer, int priority) const {
    const auto groups = spriteGroups_.find(layer);
    if (groups != spriteGroups_.end()) {
        const auto group = groups->second.find(priority);
        if (group != groups->second.end()) {
            return group->second;
        }
    }
    static const std::vector<std::size_t> empty;
    return empty;
}

void MapRenderer::Impl::drawOverlay(const sf::Texture& overlay,
                                    sf::RenderTarget& destination,
                                    const View& view) {
    Sprite sprite;
    sprite.texture = std::shared_ptr<sf::Texture>(
        const_cast<sf::Texture*>(&overlay), [](sf::Texture*) {});
    sprite.textureRect = {{0, 0}, sf::Vector2i(overlay.getSize())};
    sf::Transformable transform;
    transform.setOrigin(sf::Vector2f(overlay.getSize()) * 0.5f);
    transform.setPosition(view.worldRect.position + view.worldRect.size * 0.5f);
    transform.setScale(
        view.worldRect.size.componentWiseDiv(sf::Vector2f(overlay.getSize())));
    transform.setRotation(view.rotation);
    sprite.transform = transform.getTransform();
    const auto saved = materialContext_;
    materialContext_.premultipliedSource = true;
    drawSprite(sprite, destination, canvasRenderStates(),
               materialContext_.time);
    materialContext_ = saved;
}

const sf::RenderTexture& MapRenderer::Impl::render(const Scene& scene,
                                                   const View& view,
                                                   const Options& options,
                                                   const DrawHooks& hooks,
                                                   const sf::Texture* overlay) {
    validate(scene, view, options);
    sf::RenderTexture& output = target(output_, view.pixelSize);
    renderTo(output, scene, view, options, hooks, overlay);
    return output;
}

void MapRenderer::Impl::renderTo(sf::RenderTexture& output, const Scene& scene,
                                 const View& view, const Options& options,
                                 const DrawHooks& hooks,
                                 const sf::Texture* overlay) {
    validate(scene, view, options);
    struct PreparedScope {
        bool& valid;
        ~PreparedScope() {
            valid = false;
        }
    } preparedScope{preparedSpritesValid_};
    const sf::Transform clipTransform = nativeView(view).getTransform();
    prepareSprites(scene, clipTransform, hooks);
    statistics_ = {};
    const std::uint64_t materialDraws = materialPrograms_.bindCount();
    materialContext_ = {};
    materialContext_.time = options.time;
    materialContext_.worldView = view.worldRect;
    materialContext_.viewRotation = view.rotation.asDegrees();
    materialContext_.cellSize = static_cast<float>(EngineState::CellSize);
    materialContext_.targetSize = view.pixelSize;
    renderAmbient(scene, view, options);
    renderLighting(scene, view, options);
    materialContext_.lighting = options.lighting == LightingMode::Lit;
    materialContext_.ambientLight = &ambientTexture();
    materialContext_.useAmbientTexture = !uniformAmbientActive_;
    materialContext_.uniformAmbient = uniformAmbientRgb_;
    materialContext_.directLight = &directLight_->getTexture();
    materialContext_.worldToLightUV =
        sf::Transform().translate({0.5f, 0.5f}).scale({0.5f, 0.5f}) *
        clipTransform;
    const auto mainContext = materialContext_;
    captureReflections(scene, view, options);
    materialContext_ = mainContext;
    output.setView(output.getDefaultView());
    output.clear(sf::Color::Transparent);
    if (options.showPanorama && scene.panorama) {
        drawPanorama(output, scene, view, options);
    }
    output.setView(nativeView(view));
    materialPass_ = ludork::engine::materials::MaterialCompiler::Pass::Color;
    drawContent(scene, output, canvasRenderStates(), options, hooks);
    if (overlay) {
        drawOverlay(*overlay, output, view);
    }
    output.setView(output.getDefaultView());
    if (options.showFog) {
        drawFog(output, scene.fog,
                {{0.0f, 0.0f},
                 sf::Vector2f(scene.cellSize) *
                     static_cast<float>(EngineState::CellSize)},
                clipTransform, view, options);
        for (const Region& region : scene.regions) {
            if (region.fog && region.tilemap) {
                drawFog(output, *region.fog,
                        {sf::Vector2f(region.cellOrigin) *
                             static_cast<float>(EngineState::CellSize),
                         sf::Vector2f(region.tilemap->getSize()) *
                             static_cast<float>(EngineState::CellSize)},
                        clipTransform, view, options);
            }
        }
    }
    output.display();
    if (hooks.drawDistortion) {
        const sf::View world = nativeView(view);
        for (const auto& layer : scene.layerOrder) {
            const auto found = spriteGroups_.find(layer);
            if (found == spriteGroups_.end()) {
                continue;
            }
            const float opacity =
                options.activeLayer.empty() || options.activeLayer == layer
                    ? 1.f
                    : std::clamp(options.inactiveLayerOpacity, 0.f, 1.f);
            if (opacity <= 0.f) {
                continue;
            }
            for (const auto& [priority, indices] : found->second) {
                for (const auto index : indices) {
                    const Sprite& sprite = scene.sprites[index];
                    if (!hooks.hasSpriteHooks ||
                        hooks.hasSpriteHooks(sprite.id)) {
                        const float weight =
                            opacity *
                            std::clamp(sprite.presentationOpacity, 0.f, 1.f) *
                            sprite.surfaceProperties.opacity * sprite.colour.a /
                            255.f;
                        if (weight > 0.f) {
                            hooks.drawDistortion(sprite.id, world, weight);
                        }
                    }
                }
            }
        }
    }
    statistics_.materialDrawCalls =
        materialPrograms_.bindCount() - materialDraws;
    for (const auto* texture :
         {output_.get(), ambient_.get(), transmission_.get(),
          directLight_.get(), layerEffect_.get(), fogHalfTarget_.get()}) {
        if (texture) {
            ++statistics_.residentRenderTextures;
        }
    }
    for (const auto& page : reflectionTargets_) {
        statistics_.residentRenderTextures +=
            (page.colour ? 1u : 0u) + (page.ambient ? 1u : 0u);
    }
    for (const auto& cache : lightCaches_) {
        if (cache.texture) {
            ++statistics_.residentRenderTextures;
        }
    }
    for (const DynamicLightCache& cache : dynamicLightCaches_) {
        if (cache.texture.transmission) {
            ++statistics_.residentRenderTextures;
        }
    }
    statistics_.dynamicLightingCacheBytes = dynamicLightingCacheBytes_;
    materialContext_ = {};
}

void MapRenderer::Impl::drawPanorama(sf::RenderTarget& destination,
                                     const Scene& scene, const View& view,
                                     const Options&) {
    const sf::Vector2f textureSize(scene.panorama->getSize());
    if (textureSize.x <= 0.0f || textureSize.y <= 0.0f) {
        return;
    }
    const sf::Vector2f logicalSize = view.worldRect.size;
    const float cover =
        std::max(logicalSize.x / textureSize.x, logicalSize.y / textureSize.y);
    const sf::Vector2f overflow = textureSize * cover - logicalSize;
    const sf::Vector2f mapSize = sf::Vector2f(scene.cellSize) *
                                 static_cast<float>(EngineState::CellSize);
    const auto scroll = [](float position, float total, float visible) {
        return total <= visible
                   ? 0.5f
                   : std::clamp(position / (total - visible), 0.0f, 1.0f);
    };
    const sf::Vector2f pixelScale =
        sf::Vector2f(view.pixelSize).componentWiseDiv(logicalSize);
    sf::Sprite panorama(*scene.panorama);
    panorama.setScale(pixelScale * cover);
    panorama.setPosition(
        {-overflow.x *
             scroll(view.worldRect.position.x, mapSize.x, logicalSize.x) *
             pixelScale.x,
         -overflow.y *
             scroll(view.worldRect.position.y, mapSize.y, logicalSize.y) *
             pixelScale.y});
    sf::RenderStates states;
    const std::shared_ptr<sf::Shader> effect = shader(ShaderKind::MapPanorama);
    effect->setUniform("texture", sf::Shader::CurrentTexture);
    effect->setUniform("ambientLight", ambientTexture());
    effect->setUniform("pixelSize", sf::Vector2f(view.pixelSize));
    states.shader = effect.get();
    destination.draw(panorama, states);
}

const sf::Texture& MapRenderer::Impl::fogNoiseTexture() {
    if (!fogNoiseTexture_) {
        sf::Image image({FogNoiseSize, FogNoiseSize}, sf::Color::Black);
        for (unsigned int y = 0; y < FogNoiseSize; ++y) {
            for (unsigned int x = 0; x < FogNoiseSize; ++x) {
                const float u =
                    static_cast<float>(x) / static_cast<float>(FogNoiseSize);
                const float v =
                    static_cast<float>(y) / static_cast<float>(FogNoiseSize);
                const float r = fogTileNoise(u * 16.0f, v * 16.0f, 16, 17u);
                const float g = fogTileNoise(u * 16.0f, v * 16.0f, 16, 73u);
                image.setPixel({x, y},
                               sf::Color(static_cast<std::uint8_t>(r * 255.0f),
                                         static_cast<std::uint8_t>(g * 255.0f),
                                         255u, 255u));
            }
        }
        fogNoiseTexture_ = std::make_unique<sf::Texture>(image);
        fogNoiseTexture_->setRepeated(true);
        fogNoiseTexture_->setSmooth(true);
    }
    return *fogNoiseTexture_;
}

void MapRenderer::Impl::drawFog(sf::RenderTarget& destination,
                                const MapFogSettings& settings,
                                const sf::FloatRect& bounds,
                                const sf::Transform& clipTransform,
                                const View& view, const Options& options) {
    if (!settings.enabled || settings.density <= 0.0f) {
        return;
    }
    if (!std::isfinite(settings.density) || settings.density < 0.0f ||
        settings.density > 1.0f || !std::isfinite(settings.scale) ||
        settings.scale <= 0.0f || !std::isfinite(settings.velocity.x) ||
        !std::isfinite(settings.velocity.y) ||
        !std::isfinite(settings.turbulence) || settings.turbulence < 0.0f ||
        settings.turbulence > 1.0f) {
        throw std::invalid_argument(
            "Map fog requires finite density and turbulence in [0, 1], "
            "positive scale and finite velocity");
    }
    if (!intersectsCamera(bounds, clipTransform)) {
        return;
    }
    const bool halfResolution =
        view.pixelSize.x >= 512 && view.pixelSize.y >= 512;
    const sf::Vector2u fogPixelSize =
        halfResolution
            ? sf::Vector2u{std::max(1u, (view.pixelSize.x + 1u) / 2u),
                           std::max(1u, (view.pixelSize.y + 1u) / 2u)}
            : view.pixelSize;
    const std::shared_ptr<sf::Shader> fog = shader(ShaderKind::MapFog);
    fog->setUniform("screenSize", view.worldRect.size);
    fog->setUniform("viewPos", view.worldRect.position);
    const float angle = view.rotation.asRadians();
    fog->setUniform("viewSinCos",
                    sf::Vector2f(std::sin(angle), std::cos(angle)));
    fog->setUniform("pixelSize", sf::Vector2f(fogPixelSize));
    fog->setUniform("regionOrigin", bounds.position);
    fog->setUniform("regionSize", bounds.size);
    fog->setUniform("fogColour", sf::Glsl::Vec4(settings.colour));
    fog->setUniform("density", settings.density);
    fog->setUniform("noiseScale", settings.scale);
    fog->setUniform("velocity", settings.velocity);
    fog->setUniform("turbulence", settings.turbulence);
    fog->setUniform("seed", static_cast<float>(settings.seed));
    fog->setUniform("time", options.time);
    fog->setUniform("lit", options.lighting == LightingMode::Lit ? 1.0f : 0.0f);
    fog->setUniform("ambientLight", ambientTexture());
    fog->setUniform("directLight", directLight_->getTexture());
    fog->setUniform("fogNoise", fogNoiseTexture());
    sf::RectangleShape rectangle{sf::Vector2f(fogPixelSize)};
    sf::RenderStates states = canvasRenderStates();
    states.shader = fog.get();
    if (!halfResolution) {
        destination.draw(rectangle, states);
        return;
    }
    sf::RenderTexture& fogTarget = target(fogHalfTarget_, fogPixelSize);
    fogTarget.setSmooth(true);
    fogTarget.setView(fogTarget.getDefaultView());
    fogTarget.clear(sf::Color::Transparent);
    fogTarget.draw(rectangle, states);
    fogTarget.display();
    sf::Sprite upscaled(fogTarget.getTexture());
    upscaled.setScale(sf::Vector2f(view.pixelSize)
                          .componentWiseDiv(sf::Vector2f(fogPixelSize)));
    destination.draw(upscaled, premultipliedRenderStates());
}

const sf::Texture& MapRenderer::Impl::ambientTexture() const {
    if (uniformAmbientActive_ && uniformAmbientTexture_) {
        return *uniformAmbientTexture_;
    }
    return ambient_->getTexture();
}

void MapRenderer::Impl::renderAmbient(const Scene& scene, const View& view,
                                      const Options& options) {
    bool hasRegionAmbient = false;
    if (options.lighting == LightingMode::Lit) {
        for (const Region& region : scene.regions) {
            if (region.tilemap && region.ambientLight) {
                hasRegionAmbient = true;
                break;
            }
        }
    }
    uniformAmbientRgb_ = options.lighting == LightingMode::Lit
                             ? colour(scene.ambientLight, true)
                             : sf::Vector3f{1.0f, 1.0f, 1.0f};
    if (!hasRegionAmbient) {
        const sf::Color texColor = options.lighting == LightingMode::Lit
                                       ? ambientTint(scene.ambientLight)
                                       : sf::Color::White;
        if (!uniformAmbientTexture_) {
            uniformAmbientTexture_ =
                std::make_unique<sf::Texture>(sf::Image({1, 1}, texColor));
            uniformAmbientColor_ = texColor;
        } else if (uniformAmbientColor_ != texColor) {
            const std::uint8_t pixel[4] = {texColor.r, texColor.g, texColor.b,
                                           texColor.a};
            uniformAmbientTexture_->update(pixel);
            uniformAmbientColor_ = texColor;
        }
        uniformAmbientActive_ = true;
        return;
    }
    uniformAmbientActive_ = false;
    drawRegionAmbient(target(ambient_, view.pixelSize), nativeView(view),
                      scene.ambientLight, orderedRegions(scene));
}

sf::Color MapRenderer::Impl::ambientTint(sf::Color value) {
    const sf::Vector3f channels = colour(value, true);
    return sf::Color(static_cast<std::uint8_t>(channels.x * 255.0f),
                     static_cast<std::uint8_t>(channels.y * 255.0f),
                     static_cast<std::uint8_t>(channels.z * 255.0f), 255);
}

void MapRenderer::Impl::drawRegionAmbient(
    sf::RenderTexture& texture, const sf::View& view, sf::Color base,
    const std::vector<const Region*>& regions) {
    texture.setView(view);
    texture.clear(ambientTint(base));
    for (const Region* region : regions) {
        if (!region->ambientLight) {
            continue;
        }
        const auto bounds = regionBounds(*region);
        sf::RectangleShape rectangle(bounds.size);
        rectangle.setPosition(bounds.position);
        rectangle.setFillColor(ambientTint(*region->ambientLight));
        texture.draw(rectangle, sf::RenderStates(sf::BlendNone));
    }
    texture.display();
}

void MapRenderer::Impl::setReflectionAmbient(
    ReflectionTarget& page, const sf::View& view, sf::Color base,
    const std::vector<const Region*>& regions) {
    const auto size = view.getSize();
    const sf::Vector2f span{std::abs(size.x), std::abs(size.y)};
    const sf::FloatRect source{view.getCenter() - span * .5f, span};
    for (auto it = regions.rbegin(); it != regions.rend(); ++it) {
        const auto& region = **it;
        if (!region.ambientLight) {
            continue;
        }
        const auto overlap = regionBounds(region).findIntersection(source);
        if (!overlap) {
            continue;
        }
        if (*overlap == source) {
            base = *region.ambientLight;
            break;
        }
        auto& texture = target(page.ambient, page.colour->getSize());
        drawRegionAmbient(texture, view, base, regions);
        materialContext_.ambientLight = &texture.getTexture();
        materialContext_.useAmbientTexture = true;
        return;
    }
    materialContext_.useAmbientTexture = false;
    materialContext_.uniformAmbient = colour(ambientTint(base), false);
}

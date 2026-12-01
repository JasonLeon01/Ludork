#include "MapRendererImpl.hpp"

#include <EngineState.hpp>
#include <LudorkGenerated/LightingConstants.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace {

sf::FloatRect lightBounds(const MapRenderer::Light& light) {
    const sf::Vector2f radius{light.radius, light.radius};
    return {light.position - radius, radius * 2.0f};
}

sf::FloatRect combinedBounds(const sf::FloatRect& left,
                             const sf::FloatRect& right) {
    const sf::Vector2f minimum{std::min(left.position.x, right.position.x),
                               std::min(left.position.y, right.position.y)};
    const sf::Vector2f leftEnd = left.position + left.size;
    const sf::Vector2f rightEnd = right.position + right.size;
    const sf::Vector2f maximum{std::max(leftEnd.x, rightEnd.x),
                               std::max(leftEnd.y, rightEnd.y)};
    return {minimum, maximum - minimum};
}

}  // namespace

std::vector<sf::Vertex> MapRenderer::Impl::buildLightDisc(sf::Vector2f center,
                                                          float radius) {
    constexpr int Segments = 16;
    constexpr float TwoPi = 2.0f * std::numbers::pi_v<float>;
    const float outerRadius = radius / std::cos(std::numbers::pi_v<float> /
                                                static_cast<float>(Segments)) +
                              1.0f;
    std::vector<sf::Vertex> vertices;
    vertices.reserve(static_cast<std::size_t>(Segments) + 2u);
    vertices.push_back({center, sf::Color::White, {}});
    for (int i = 0; i <= Segments; ++i) {
        const float angle = TwoPi * static_cast<float>(i % Segments) /
                            static_cast<float>(Segments);
        vertices.push_back({{center.x + std::cos(angle) * outerRadius,
                             center.y + std::sin(angle) * outerRadius},
                            sf::Color::White,
                            {}});
    }
    return vertices;
}

void MapRenderer::Impl::renderLighting(const Scene& scene, const View& view,
                                       const Options& options) {
    trimDynamicLightingCache();
    const sf::Vector2u lightSize(
        static_cast<unsigned int>(std::max(
            1.0f, std::ceil(view.pixelSize.x * options.lightingScale))),
        static_cast<unsigned int>(std::max(
            1.0f, std::ceil(view.pixelSize.y * options.lightingScale))));
    sf::RenderTexture& direct = target(directLight_, lightSize);
    direct.setSmooth(options.lightingScale < 1.0f);
    direct.setView(nativeView(view));
    direct.clear(sf::Color::Black);
    if (options.lighting != LightingMode::Lit) {
        direct.display();
        return;
    }
    const sf::Vector2f centre =
        view.worldRect.position + view.worldRect.size * 0.5f;
    const float viewRadius = view.worldRect.size.length() * 0.5f;
    std::vector<Light> lights;
    for (const Light& light : scene.lights) {
        if (std::isfinite(light.position.x) &&
            std::isfinite(light.position.y) && std::isfinite(light.radius) &&
            std::isfinite(light.intensity) && light.radius > 0.0f &&
            light.intensity > 0.0f &&
            (light.position - centre).lengthSquared() <
                (light.radius + viewRadius) * (light.radius + viewRadius)) {
            lights.push_back(light);
        }
    }
    std::stable_sort(lights.begin(), lights.end(),
                     [&centre](const Light& left, const Light& right) {
                         return (left.position - centre).lengthSquared() <
                                (right.position - centre).lengthSquared();
                     });
    if (lights.size() > static_cast<std::size_t>(
                            ludork::generated::lighting::MaximumShaderLights)) {
        lights.resize(ludork::generated::lighting::MaximumShaderLights);
    }
    if (lights.empty()) {
        direct.display();
        return;
    }
    struct Occluder {
        const Sprite* sprite;
        sf::FloatRect bounds;
    };
    std::vector<Occluder> occluders;
    occluders.reserve(preparedSprites_.size());
    for (const PreparedSprite& prepared : preparedSprites_) {
        const Sprite& sprite = *prepared.sprite;
        if (!prepared.resource || !sprite.affectsLighting ||
            !prepared.analysis.mayBlockLight) {
            continue;
        }
        occluders.push_back({&sprite, prepared.worldBounds});
    }
    updateOcclusion(scene, options.time);
    const std::shared_ptr<sf::Shader> pass =
        shader("/Game/Assets/Shaders/Global/LightPass.frag");
    const float cell = static_cast<float>(EngineState::CellSize);
    const float pixelDensity =
        std::min(
            {1.0f, static_cast<float>(view.pixelSize.x) / view.worldRect.size.x,
             static_cast<float>(view.pixelSize.y) / view.worldRect.size.y}) *
        options.lightingScale;
    const float maxPixels = static_cast<float>(sf::Texture::getMaximumSize());
    std::vector<sf::Vector2u> cacheSizes;
    cacheSizes.reserve(lights.size());
    for (const Light& light : lights) {
        const unsigned int pixels = static_cast<unsigned int>(std::clamp(
            std::ceil(light.radius * 2.0f * pixelDensity), 1.0f, maxPixels));
        cacheSizes.emplace_back(pixels, pixels);
    }
    const std::vector<std::size_t> cacheIndices =
        prepareLightCaches(lights, cacheSizes);
    struct TransmissionBatch {
        std::size_t first;
        sf::FloatRect bounds;
        float density;
    };
    std::vector<TransmissionBatch> batches;
    for (std::size_t index = 0; index < lights.size(); ++index) {
        const Light& light = lights[index];
        sf::FloatRect bounds = lightBounds(light);
        bounds.position -= sf::Vector2f{cell, cell};
        bounds.size += sf::Vector2f{2 * cell, 2 * cell};
        const float density =
            std::min({1.0f, pixelDensity, (maxPixels - 2.0f) / bounds.size.x});
        auto& cache = lightCaches_[cacheIndices[index]];
        if (cache.valid && cache.matches(light, cacheSizes[index]) &&
            cache.maskDensity == density) {
            continue;
        }
        cache.valid = false;
        cache.maskDensity = density;
        if (!batches.empty() && batches.back().density == density) {
            const sf::FloatRect combined =
                combinedBounds(batches.back().bounds, bounds);
            const double span = std::max(combined.size.x, combined.size.y);
            if (span * density + 2.0 <= maxPixels &&
                span / cell + 4.0 <= maxPixels) {
                batches.back().bounds = combined;
                continue;
            }
        }
        batches.push_back({index, bounds, density});
    }
    const auto clearLightSamplers = [&] {
        pass->setUniform("cachedStaticLight", transmission_->getTexture());
        pass->setUniform("dynamicTransmission", transmission_->getTexture());
        pass->setUniform("dynamicOccupancy", *occupancy_);
    };
    const auto bindTransmission = [&] {
        pass->setUniform("staticTransmission", transmission_->getTexture());
        pass->setUniform("staticOccupancy", *occupancy_);
        pass->setUniform("staticTextureOrigin", transmissionRect_.position);
        pass->setUniform("staticTextureSize", transmissionRect_.size);
        pass->setUniform("staticOccupancyOrigin",
                         sf::Vector2f(transmissionCells_.position));
        pass->setUniform("staticOccupancySize",
                         sf::Vector2f(transmissionCells_.size));
        clearLightSamplers();
    };
    if (!batches.empty()) {
        renderTransmission(scene, batches.front().bounds,
                           batches.front().density);
    }
    bindTransmission();
    pass->setUniform("staticViewMode", 1.0f);
    pass->setUniform("mapViewOffset", sf::Vector2f{});
    std::size_t nextBatch = 1;
    sf::RenderStates states(sf::BlendAdd);
    states.shader = pass.get();
    for (std::size_t index = 0; index < lights.size(); ++index) {
        if (nextBatch < batches.size() && batches[nextBatch].first == index) {
            renderTransmission(scene, batches[nextBatch].bounds,
                               batches[nextBatch].density);
            bindTransmission();
            ++nextBatch;
        }
        const Light& light = lights[index];
        const float diameter = light.radius * 2.0f;
        const sf::Vector2u cacheSize = cacheSizes[index];
        const sf::FloatRect lightRect = lightBounds(light);
        View lightView{lightRect, sf::degrees(0.0f), cacheSize};
        const std::vector<sf::Vertex> disc =
            buildLightDisc(light.position, light.radius);
        pass->setUniform("lightPos", light.position);
        pass->setUniform("lightColor", colour(light.colour, false));
        pass->setUniform("lightRadius", light.radius);
        pass->setUniform("lightIntensity", light.intensity);
        StaticLightCache& cache = lightCaches_[cacheIndices[index]];
        if (!cache.valid) {
            sf::RenderTexture& buffer = target(cache.texture, cacheSize);
            buffer.setView(nativeView(lightView));
            buffer.clear(sf::Color::Black);
            setViewUniforms(*pass, scene, lightView);
            pass->setUniform("targetPixelScale",
                             sf::Vector2f(cacheSize) / diameter);
            pass->setUniform("useCachedStaticLight", 0.0f);
            pass->setUniform("traceStatic", 1.0f);
            pass->setUniform("traceDynamic", 0.0f);
            buffer.draw(disc.data(), disc.size(),
                        sf::PrimitiveType::TriangleFan, states);
            buffer.display();
            ++statistics_.staticLightRedraws;
            cache.light = light;
            cache.valid = true;
        }
        const bool hasOccluders = std::any_of(
            occluders.begin(), occluders.end(),
            [&light, &lightRect](const Occluder& occluder) {
                return (!light.emitterId ||
                        *light.emitterId != occluder.sprite->id) &&
                       occluder.bounds.findIntersection(lightRect).has_value();
            });
        const sf::Vector2i occupancyOrigin(
            static_cast<int>(std::floor(lightRect.position.x / cell)),
            static_cast<int>(std::floor(lightRect.position.y / cell)));
        const auto occupancyExtent =
            static_cast<unsigned int>(std::ceil(diameter / cell)) + 1u;
        const sf::Vector2u occupancySize{occupancyExtent, occupancyExtent};
        DynamicLightTexture dynamicTextures;
        if (hasOccluders) {
            dynamicTextures.transmission =
                dynamicLightTexture(cacheSize, true).transmission;
            dynamicTextures.occupancy =
                dynamicLightTexture(occupancyTextureSize(occupancySize), false)
                    .occupancy;
            sf::RenderTexture& dynamic = *dynamicTextures.transmission;
            dynamic.setView(nativeView(lightView));
            dynamic.clear(sf::Color::White);
            prepareOccupancy(occupancySize);
            for (const Occluder& occluder : occluders) {
                const Sprite& sprite = *occluder.sprite;
                if (light.emitterId && *light.emitterId == sprite.id) {
                    continue;
                }
                const sf::FloatRect& bounds = occluder.bounds;
                if (!bounds.findIntersection(lightRect)) {
                    continue;
                }
                drawSpriteMask(sprite, dynamic, true);
                const int left = std::max(
                    0, static_cast<int>(std::floor(bounds.position.x / cell)) -
                           occupancyOrigin.x);
                const int top = std::max(
                    0, static_cast<int>(std::floor(bounds.position.y / cell)) -
                           occupancyOrigin.y);
                const int right = std::min(
                    static_cast<int>(occupancySize.x),
                    static_cast<int>(
                        std::ceil((bounds.position.x + bounds.size.x) / cell)) -
                        occupancyOrigin.x);
                const int bottom = std::min(
                    static_cast<int>(occupancySize.y),
                    static_cast<int>(
                        std::ceil((bounds.position.y + bounds.size.y) / cell)) -
                        occupancyOrigin.y);
                fillOccupancy({{left, top}, {right - left, bottom - top}});
            }
            dynamic.display();
            dynamicTextures.occupancy->update(occupancyPixels_.data());
        }
        setViewUniforms(*pass, scene, view);
        pass->setUniform(
            "targetPixelScale",
            sf::Vector2f(lightSize).componentWiseDiv(view.worldRect.size));
        pass->setUniform("cachedStaticLight", cache.texture->getTexture());
        pass->setUniform("useCachedStaticLight", 1.0f);
        pass->setUniform("traceStatic", 0.0f);
        pass->setUniform("traceDynamic", hasOccluders ? 1.0f : 0.0f);
        pass->setUniform("dynamicTransmission",
                         hasOccluders
                             ? dynamicTextures.transmission->getTexture()
                             : transmission_->getTexture());
        pass->setUniform("dynamicMaskOrigin", lightRect.position);
        pass->setUniform("dynamicMaskSize", lightRect.size);
        pass->setUniform("dynamicOccupancy", hasOccluders
                                                 ? *dynamicTextures.occupancy
                                                 : *occupancy_);
        pass->setUniform("dynamicOccupancyOrigin",
                         sf::Vector2f(occupancyOrigin));
        pass->setUniform("dynamicOccupancySize", sf::Vector2f(occupancySize));
        direct.draw(disc.data(), disc.size(), sf::PrimitiveType::TriangleFan,
                    states);
        clearLightSamplers();
        dynamicTextures = {};
        trimDynamicLightingCache();
    }
    direct.display();
}

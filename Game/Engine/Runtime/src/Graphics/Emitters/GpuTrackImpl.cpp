#include "GpuParticleLayout.hpp"
#include "GpuParticleRandom.hpp"
#include "GpuTrackImpl.hpp"
#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/Glsl.hpp>
#include <Runtime/AssetStore.hpp>
#include <Runtime/AssetInputStream.hpp>
#include <Runtime/ConcurrentResourceCache.hpp>
#include <Runtime/Graphics/EmitterForceField.hpp>
#include <Runtime/Graphics/EmitterTrackParameters.hpp>
#include <Runtime/Graphics/GpuEmitterCurveLayout.hpp>
#include <Runtime/Graphics/GpuEmitterShaders.hpp>
#include <Runtime/Graphics/SceneLighting.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace ludork::runtime::graphics {
namespace {
std::shared_ptr<sf::Texture> particleTexture(const std::string& path) {
    static ludork::runtime::ConcurrentResourceCache<sf::Texture> cache;
    return cache.getOrLoad(path, [&path]() {
        if (path.empty()) {
            return std::make_shared<sf::Texture>(
                sf::Image({1, 1}, sf::Color::Transparent));
        }
        auto stream = ludork::runtime::assetStore().open(path);
        auto texture = std::make_shared<sf::Texture>();
        if (!texture->loadFromStream(*stream)) {
            throw std::runtime_error("Cannot load particle texture: " + path);
        }
        return texture;
    });
}
sf::Transform withoutScale(const sf::Transform& source) {
    const float* m = source.getMatrix();
    const float x = std::hypot(m[0], m[1]);
    const float y = std::hypot(m[4], m[5]);
    return sf::Transform(x > 0 ? m[0] / x : 1, y > 0 ? m[4] / y : 0, m[12],
                         x > 0 ? m[1] / x : 0, y > 0 ? m[5] / y : 1, m[13], 0,
                         0, 1);
}
}  // namespace

GpuTrackImpl::GpuTrackImpl(const GpuEmitterConfiguration::Track& data,
                           std::shared_ptr<GpuResourcesImpl> gpu)
    : definition(data),
      resources(std::move(gpu)),
      texture(particleTexture(data.texture)),
      trackUniforms_{{
          {static_cast<float>(data.capacity), data.resident ? 1.f : 0.f,
           data.loop ? 1.f : 0.f, data.world ? 1.f : 0.f},
          {static_cast<float>(data.shape), data.radius, data.innerRadius,
           data.direction},
          {data.spread, data.damping, data.radialAcceleration,
           data.tangentialAcceleration},
          {data.lifetime.x, data.lifetime.y, data.speed.x, data.speed.y},
          {data.sizeMin.x, data.sizeMin.y, data.sizeMax.x, data.sizeMax.y},
          {data.rotation.x, data.rotation.y, data.angularVelocity.x,
           data.angularVelocity.y},
          {data.extent.x, data.extent.y, data.gravity.x, data.gravity.y},
          data.colourMin,
          data.colourMax,
          {0.f,
           data.alignment != EmitterTrackParameters::Alignment::Free ? 1.f
                                                                     : 0.f,
           data.hasDrag ? 1.f : 0.f, 0.f},
      }} {
    if (data.forceFields.size() > EmitterTrackParameters::MaximumForceFields) {
        throw std::invalid_argument("Too many particle force fields: " +
                                    data.name);
    }
    std::size_t slot = gpu_particle_layout::FieldStart;
    for (std::size_t index = 0; index < data.forceFields.size(); ++index) {
        const auto& field = data.forceFields[index];
        if (!field.enabled) {
            continue;
        }
        const float type = static_cast<float>(field.type);
        auto& values = trackUniforms_[slot];
        auto& options = trackUniforms_[slot + 1];
        using Type = EmitterForceField::Type;
        switch (field.type) {
            case Type::Attraction:
            case Type::Vortex:
                values = {type, field.centre.x, field.centre.y, field.strength};
                options = {
                    field.radius, field.falloff,
                    field.targetSpace == EmitterForceField::TargetSpace::World
                        ? 1.f
                        : 0.f,
                    0.f};
                break;
            case Type::Noise:
            case Type::Curl:
                hasNoise_ = true;
                values = {type, field.noiseScale, field.noiseSpeed,
                          field.strength};
                options[0] = static_cast<float>(index);
                break;
            case Type::Sine: {
                const float angle = sf::degrees(field.direction).asRadians();
                values = {type, std::cos(angle) * field.amplitude,
                          std::sin(angle) * field.amplitude,
                          field.frequency * 2.f * std::numbers::pi_v<float>};
                options = {sf::degrees(field.phase).asRadians(),
                           field.randomPhase ? 1.f : 0.f,
                           static_cast<float>(index), 0.f};
                break;
            }
        }
        ++trackUniforms_[9][0];
        slot += gpu_particle_layout::FieldStride;
    }
    for (unsigned char character : definition.name) {
        seedSalt_ = (seedSalt_ ^ character) * NameHashPrime;
    }
    seedSalt_ %= gpu_particle_random::SeedModulus;
    resources->reserveIndices(definition.capacity);
    const std::size_t stateBytes =
        static_cast<std::size_t>(definition.capacity) *
        gpu_particle_layout::StateStrideBytes;
    for (auto& buffer : buffers) {
        buffer = resources->device->createBuffer(stateBytes,
                                                 sf::rhi::BufferUsage::Dynamic);
        if (!buffer) {
            throw std::runtime_error("Cannot allocate GPU particle state");
        }
    }
    curves = resources->device->createFloatTexture(
        {emitter_curve_layout::SampleCount,
         emitter_curve_layout::TextureRowCount},
        definition.curveSamples.data());
    if (!curves) {
        throw std::runtime_error("Cannot create GPU particle curve texture");
    }
    const sf::Vector2u size = texture->getSize();
    if (definition.textureRect.size.x == 0 &&
        definition.textureRect.size.y == 0) {
        definition.textureRect = {
            {0, 0}, {static_cast<int>(size.x), static_cast<int>(size.y)}};
    }
    if (definition.textureRect.size.x <= 0 ||
        definition.textureRect.size.y <= 0 ||
        static_cast<std::int64_t>(definition.textureRect.position.x) +
                definition.textureRect.size.x >
            static_cast<int>(size.x) ||
        static_cast<std::int64_t>(definition.textureRect.position.y) +
                definition.textureRect.size.y >
            static_cast<int>(size.y)) {
        throw std::invalid_argument("Particle textureRect exceeds texture: " +
                                    data.name);
    }
    reset();
}

GpuTrackImpl::~GpuTrackImpl() = default;

void GpuTrackImpl::setVector2Parameter(const std::string& name,
                                       std::optional<sf::Vector2f> value) {
    std::size_t slot = gpu_particle_layout::FieldStart;
    for (const auto& field : definition.forceFields) {
        if (!field.enabled) {
            continue;
        }
        if (field.targetParameter == name &&
            (field.type == EmitterForceField::Type::Attraction ||
             field.type == EmitterForceField::Type::Vortex)) {
            const sf::Vector2f centre = value.value_or(field.centre);
            trackUniforms_[slot][1] = centre.x;
            trackUniforms_[slot][2] = centre.y;
        }
        slot += gpu_particle_layout::FieldStride;
    }
}

sf::Transform GpuTrackImpl::transform(const sf::Transform& host,
                                      sf::Vector2f& shapeScale) const {
    sf::Transform local;
    local.translate(definition.offset);
    local.rotate(sf::degrees(definition.rotationOffset));
    local.scale(definition.scale);
    shapeScale = {1, 1};
    if (definition.scaleMode == EmitterTrackParameters::ScaleMode::Local) {
        return withoutScale(host) * local;
    }
    const sf::Transform full = host * local;
    if (definition.scaleMode == EmitterTrackParameters::ScaleMode::Shape) {
        const float* matrix = full.getMatrix();
        shapeScale = {std::hypot(matrix[0], matrix[1]),
                      std::hypot(matrix[4], matrix[5])};
        return withoutScale(full);
    }
    return full;
}
void GpuTrackImpl::reset() {
    births = 0;
    credit = 0;
    pending = 0;
    initializedResident = false;
    lastBirth = 0;
    warmTime = 0;
    warmEnd =
        definition.prewarm && definition.loop
            ? std::ceil(std::max(definition.duration, definition.lifetime.y) /
                        definition.duration) *
                  definition.duration
            : 0;
    simulate(0, 0, 0, {}, sf::Transform::Identity, 1, false, true);
}
void GpuTrackImpl::simulate(float time, float delta, int count,
                            const sf::Vector2f& motion,
                            const sf::Transform& host, int seed, bool draining,
                            bool resetState) {
    sf::Shader& program = *resources->updateShader;
    resources->updateProgram->setSampler("uCurves", curves);
    const std::uint64_t baseSeed = static_cast<std::uint64_t>(seed) + seedSalt_;
    if (hasNoise_) {
        trackUniforms_[9][3] =
            static_cast<float>(baseSeed % gpu_particle_random::SeedModulus);
        program.setUniform("uFieldTime", time);
    }
    if (resources->boundTrackUniforms != trackUniforms_) {
        resources->updateProgram->setUniform(
            "uTrack", sf::rhi::UniformType::Vec4, trackUniforms_.data(),
            trackUniforms_.size());
        resources->boundTrackUniforms = trackUniforms_;
    }
    program.setUniform("uDelta", delta);
    program.setUniform("uReset", resetState ? 1.f : 0.f);
    program.setUniform(
        "uSeed", static_cast<float>((baseSeed + (births / definition.capacity) *
                                                    GenerationStride) %
                                    gpu_particle_random::SeedModulus));
    program.setUniform("uBirthStart",
                       static_cast<float>(births % definition.capacity));
    program.setUniform("uBirthCount", static_cast<float>(std::min(
                                          count, definition.capacity)));
    program.setUniform("uDraining", draining ? 1.f : 0.f);
    program.setUniform("uMotion", motion);
    sf::Vector2f shapeScale;
    const sf::Transform pose = transform(host, shapeScale);
    program.setUniform("uShapeScale", shapeScale);
    program.setUniform("uHost", sf::Glsl::Mat4(pose.getMatrix()));
    if (!resources->device->transformVertices(
            resources->updateProgram,
            {{buffers[input], 0}, {resources->indices, 0}},
            static_cast<std::size_t>(definition.capacity),
            buffers[1 - input])) {
        throw std::runtime_error("GPU particle simulation submission failed");
    }
    input = 1 - input;
    births += static_cast<std::uint64_t>(std::min(count, definition.capacity));
}
void GpuTrackImpl::step(float previous, float current, float delta,
                        float distance, const sf::Vector2f& motion,
                        const sf::Transform& host, int seed, bool draining) {
    int count = pending;
    pending = 0;
    const float from = previous - definition.delay;
    const float to = current - definition.delay;
    if (!draining && to >= 0) {
        if (definition.resident) {
            if (!initializedResident) {
                count += definition.count;
                initializedResident = true;
            }
        } else {
            const float activeTime =
                definition.loop
                    ? std::max(0.f, to) - std::max(0.f, from)
                    : std::clamp(to, 0.f, definition.duration) -
                          std::clamp(from, 0.f, definition.duration);
            if (activeTime > 0) {
                credit += static_cast<double>(activeTime) * definition.rate +
                          static_cast<double>(distance) *
                              definition.distanceRate * activeTime / delta;
                const double generated = std::floor(credit);
                count += static_cast<int>(std::min(
                    generated, static_cast<double>(definition.capacity)));
                credit -= generated;
            }
            for (const EmitterBurst& burst : definition.bursts) {
                const auto eventsBefore = [&](double time) {
                    const double cycles = definition.loop
                                              ? std::floor(std::max(0.0, time) /
                                                           definition.duration)
                                              : 0;
                    const double within =
                        definition.loop
                            ? std::max(0.0, time) - cycles * definition.duration
                            : std::clamp(
                                  time, 0.0,
                                  static_cast<double>(definition.duration));
                    const auto events = [&](double end) {
                        return burst.interval > 0
                                   ? std::clamp(
                                         std::ceil((end - burst.time) /
                                                   burst.interval),
                                         0.0, static_cast<double>(burst.cycles))
                                   : (end > burst.time ? 1.0 : 0.0);
                    };
                    return cycles * events(definition.duration) +
                           events(within);
                };
                const double emitted =
                    std::max(0.0, eventsBefore(to) - eventsBefore(from));
                count = static_cast<int>(
                    std::min(static_cast<double>(definition.capacity),
                             count + emitted * burst.count));
            }
        }
    }
    count = std::min(count, definition.capacity);
    if (count > 0) {
        lastBirth = current;
    }
    simulate(warmEnd > 0 ? current : warmTime + current, delta, count, motion,
             host, seed, draining, false);
}
void GpuTrackImpl::draw(sf::RenderTarget& target,
                        const sf::RenderStates& states,
                        const sf::Transform& host, const sf::Color& colour) {
    sf::Shader& program = *resources->drawShader;
    program.setUniform("uTint", sf::Glsl::Vec4(colour));
    resources->drawProgram->setSampler("uImage", sf::rhi::getTexture(*texture));
    resources->drawProgram->setSampler("uCurves", curves);
    const sf::Transform projection =
        target.getView().getTransform() * states.transform;
    sf::Vector2f unused;
    const sf::Transform pose = transform(host, unused);
    program.setUniform("uProjection", sf::Glsl::Mat4(projection.getMatrix()));
    program.setUniform("uHost", sf::Glsl::Mat4(pose.getMatrix()));
    const SceneLightingContext* lighting = currentSceneLighting();
    const bool lit = lighting && lighting->enabled;
    program.setUniform("sceneLightingEnabled", lit ? 1.0f : 0.0f);
    program.setUniform("sceneTargetSize", sf::Vector2f(target.getSize()));
    if (lit) {
        resources->drawProgram->setSampler(
            "sceneAmbientLight", sf::rhi::getTexture(*lighting->ambientLight));
        resources->drawProgram->setSampler(
            "sceneDirectLight", sf::rhi::getTexture(*lighting->directLight));
    }
    program.setUniform("uWorld", definition.world ? 1.f : 0.f);
    program.setUniform(
        "uAlignment",
        sf::Glsl::Vec3(static_cast<float>(definition.alignment),
                       definition.stretchFactor, definition.maxStretch));
    program.setUniform("uRandomColour", definition.randomColour ? 1.f : 0.f);
    using Blend = EmitterTrackParameters::BlendMode;
    program.setUniform(
        "uPremultiply",
        sf::Vector2f(definition.blend == Blend::Premultiplied ? 1.f : 0.f,
                     definition.blend == Blend::Multiply ||
                             definition.blend == Blend::Screen
                         ? 1.f
                         : 0.f));
    program.setUniform(
        "uFrameOptions",
        sf::Vector2f(
            definition.frameMode == EmitterTrackParameters::FrameMode::Lifetime
                ? 1.f
                : 0.f,
            definition.frameBlend && definition.frameCount > 1 ? 1.f : 0.f));
    program.setUniform("uFrameRate", definition.frameRate);
    program.setUniform("uFrameCount",
                       static_cast<float>(definition.frameCount));
    program.setUniform("uFrameLoop", definition.frameLoop ? 1.f : 0.f);
    program.setUniform("uRandomFrame", definition.randomStartFrame ? 1.f : 0.f);
    program.setUniform("uGrid",
                       sf::Vector2f(static_cast<float>(definition.columns),
                                    static_cast<float>(definition.rows)));
    const sf::Vector2u size = texture->getSize();
    const auto& rect = definition.textureRect;
    program.setUniform(
        "uRect", sf::Glsl::Vec4(static_cast<float>(rect.position.x) / size.x,
                                static_cast<float>(rect.position.y) / size.y,
                                static_cast<float>(rect.size.x) / size.x,
                                static_cast<float>(rect.size.y) / size.y));
    const auto nativeTarget = sf::rhi::getRenderTarget(target);
    if (!nativeTarget) {
        throw std::runtime_error("GPU Emitter render target is unavailable");
    }
    sf::rhi::DrawSettings settings;
    settings.shader = resources->drawProgram;
    settings.blendMode = GpuEmitterShaders::blendMode(definition.blend);
    if (!nativeTarget->commands().drawVertices(
            sf::rhi::getTargetState(target),
            {{buffers[input], 0}, {resources->corners, 0}}, 0,
            gpu_particle_layout::QuadVertexCount,
            static_cast<std::size_t>(definition.capacity),
            sf::PrimitiveType::Triangles, settings)) {
        throw std::runtime_error("GPU particle drawing submission failed");
    }
}
}  // namespace ludork::runtime::graphics

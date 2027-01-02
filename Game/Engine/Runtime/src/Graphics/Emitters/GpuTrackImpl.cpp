#include "GpuParticleLayout.hpp"
#include "GpuParticleRandom.hpp"
#include "GpuTrackImpl.hpp"
#include "GpuRibbonImpl.hpp"
#include <Hash.hpp>
#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RHI/Device.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/Glsl.hpp>
#include <Runtime/AssetStore.hpp>
#include <Runtime/AssetInputStream.hpp>
#include <Runtime/ConcurrentResourceCache.hpp>
#include <Runtime/Graphics/EmitterBurst.hpp>
#include <Runtime/Graphics/EmitterDistortion.hpp>
#include <Runtime/Graphics/EmitterForceField.hpp>
#include <Runtime/Graphics/EmitterSubEmitter.hpp>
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
double burstEventsBefore(const EmitterBurst& burst, double end) {
    return burst.interval > 0
               ? std::clamp(std::ceil((end - burst.time) / burst.interval), 0.0,
                            static_cast<double>(burst.cycles))
               : (end > burst.time ? 1.0 : 0.0);
}

thread_local std::weak_ptr<GpuEmitterBackend::SceneTextures> sceneTextures;

std::shared_ptr<sf::Texture> particleTexture(const std::string& path) {
    static thread_local ludork::runtime::ConcurrentResourceCache<sf::Texture>
        cache;
    static thread_local std::weak_ptr<sf::rhi::Device> textureDevice;
    const auto device = sf::rhi::getDevice();
    if (device != textureDevice.lock()) {
        cache.clear();
        if (const auto scene = sceneTextures.lock()) {
            scene->recent.clear();
            scene->pixels = 0;
        }
        textureDevice = device;
    }
    auto result = cache.getOrLoad(path, [&path]() {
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
    if (const auto scene = sceneTextures.lock()) {
        scene->retain(result);
    }
    return result;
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

std::shared_ptr<GpuEmitterBackend::SceneTextures>
GpuEmitterBackend::retainSceneTextures() {
    auto current = sceneTextures.lock();
    if (!current) {
        current = std::make_shared<SceneTextures>();
        sceneTextures = current;
    }
    return current;
}

void GpuEmitterBackend::SceneTextures::retain(
    const std::shared_ptr<sf::Texture>& texture) {
    // The weak texture cache still owns lookup. Keep a bounded working set
    // between map teardown and the next use by a track in this scene.
    constexpr std::uint64_t maxPixels = 32 * 1024 * 1024 / 4;
    constexpr std::size_t maxCount = 16;
    const auto pixelCount = [](const sf::Texture& image) {
        const auto size = image.getSize();
        return static_cast<std::uint64_t>(size.x) * size.y;
    };
    const auto size = pixelCount(*texture);
    if (size > maxPixels) {
        return;
    }
    const auto found = std::find(recent.begin(), recent.end(), texture);
    if (found != recent.end()) {
        std::rotate(found, found + 1, recent.end());
        return;
    }
    while (recent.size() >= maxCount || pixels + size > maxPixels) {
        pixels -= pixelCount(*recent.front());
        recent.pop_front();
    }
    recent.push_back(texture);
    pixels += size;
}

GpuTrackImpl::GpuTrackImpl(const GpuEmitterConfiguration::Track& data,
                           std::shared_ptr<GpuResourcesImpl> gpu)
    : definition(data),
      resources(std::move(gpu)),
      texture(particleTexture(data.texture)),
      trackUniforms_{{
          {static_cast<float>(data.capacity),
           data.resident && !data.subEmitter ? 1.f : 0.f, data.loop ? 1.f : 0.f,
           data.world ? 1.f : 0.f},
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
      }},
      seedSalt_(standard::fnv1a32(data.name) %
                gpu_particle_random::SeedModulus) {
    if (const auto& effect = data.distortion;
        effect && effect->enabled && effect->strength != 0 &&
        effect->axisScale != sf::Vector2f{} && data.colourMax[3] > 0) {
        namespace layout = emitter_curve_layout;
        constexpr auto channel =
            layout::DragRow * layout::ComponentsPerTexel + 1;
        for (std::size_t i = 0; i < layout::SampleCount; ++i) {
            if (data.curveSamples[layout::sampleIndex(channel, i)] != 0) {
                distortionAvailable_ = true;
                break;
            }
        }
    }
    if (data.ribbon) {
        ribbon_ = std::make_unique<GpuRibbonImpl>(definition);
    } else {
        prepareParticles();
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

void GpuTrackImpl::prepareParticles() {
    const auto& data = definition;
    if (!data.loop && !data.resident && !data.subEmitter) {
        double events = 0;
        for (const auto& burst : data.bursts) {
            if (burst.count > 0) {
                events += burstEventsBefore(burst, data.duration);
            }
        }
        singleBurst_ = events == 1;
    }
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
    resources->reserveIndices(definition.capacity);
    const std::size_t stateBytes =
        static_cast<std::size_t>(definition.capacity) *
        gpu_particle_layout::StateStrideBytes;
    if (data.subEmitter) {
        resources->prepareChildUpdate();
    }
    buffers.resize(data.subEmitter ? data.subEmitter->count : 1);
    for (auto& group : buffers) {
        for (auto& buffer : group) {
            buffer = resources->device->createBuffer(
                stateBytes, sf::rhi::BufferUsage::Dynamic);
            if (!buffer) {
                throw std::runtime_error("Cannot allocate GPU particle state");
            }
        }
    }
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
    distortionActive_ = false;
    births = 0;
    credit = 0;
    burstCredit_ = 0;
    lastSpawnCount_ = 0;
    pending = 0;
    initializedResident = false;
    lastBirth = 0;
    warmTime = 0;
    if (ribbon_) {
        ribbon_->reset();
        return;
    }
    warmEnd =
        !definition.subEmitter && definition.prewarm && definition.loop
            ? std::ceil(std::max(definition.duration, definition.lifetime.y) /
                        definition.duration) *
                  definition.duration
            : 0;
    simulate(0, 0, 0, {}, sf::Transform::Identity, 1, false, true);
}
void GpuTrackImpl::simulate(float time, float delta, int count,
                            const sf::Vector2f& motion,
                            const sf::Transform& host, int seed, bool draining,
                            bool resetState, const GpuTrackImpl* parent) {
    auto& update = parent ? resources->childUpdate : resources->update;
    sf::Shader& program = *update.shader;
    update.program->setSampler("uCurves", curves);
    const std::uint64_t baseSeed = static_cast<std::uint64_t>(seed) + seedSalt_;
    if (hasNoise_) {
        trackUniforms_[9][3] =
            static_cast<float>(baseSeed % gpu_particle_random::SeedModulus);
        program.setUniform("uFieldTime", time);
    }
    if (update.boundTrackUniforms != trackUniforms_) {
        update.program->setUniform("uTrack", sf::rhi::UniformType::Vec4,
                                   trackUniforms_.data(),
                                   trackUniforms_.size());
        update.boundTrackUniforms = trackUniforms_;
    }
    program.setUniform("uDelta", delta);
    program.setUniform("uReset", resetState ? 1.f : 0.f);
    lastSpawnCount_ = std::min(count, definition.capacity);
    const std::uint64_t start =
        parent ? parent->births - parent->lastSpawnCount_ : births;
    program.setUniform("uBirthStart",
                       static_cast<float>(start % definition.capacity));
    program.setUniform(
        "uBirthCount",
        static_cast<float>(parent ? parent->lastSpawnCount_ : lastSpawnCount_));
    sf::Vector2f shapeScale;
    const sf::Transform pose = transform(host, shapeScale);
    program.setUniform("uShapeScale", shapeScale);
    program.setUniform("uHost", sf::Glsl::Mat4(pose.getMatrix()));
    std::vector<sf::rhi::VertexBufferBinding> bindings(parent ? 4 : 2);
    bindings[1].buffer = resources->indices;
    if (parent) {
        bindings[2].buffer = parent->buffers.front()[1 - parent->input];
        bindings[3].buffer = parent->buffers.front()[parent->input];
        sf::Vector2f unused;
        sf::Transform transfer = parent->definition.world
                                     ? sf::Transform::Identity
                                     : parent->transform(host, unused);
        bool validTransform = true;
        if (!definition.world) {
            const float* m = pose.getMatrix();
            validTransform = m[0] * m[5] != m[1] * m[4];
            if (validTransform) {
                transfer = pose.getInverse() * transfer;
            }
        }
        program.setUniform("uParentTransformValid", validTransform ? 1.f : 0.f);
        program.setUniform("uParentToChild",
                           sf::Glsl::Mat4(transfer.getMatrix()));
        program.setUniform("uOnDeath", definition.subEmitter->event ==
                                               EmitterSubEmitter::Event::Death
                                           ? 1.f
                                           : 0.f);
    } else {
        program.setUniform("uMotion", motion);
    }
    program.setUniform("uDraining", draining ? 1.f : 0.f);
    for (std::size_t group = 0; group < buffers.size(); ++group) {
        const std::uint64_t salt =
            parent ? group * GroupStride
                   : (births / definition.capacity) * GenerationStride;
        program.setUniform(
            "uSeed", static_cast<float>((baseSeed + salt) %
                                        gpu_particle_random::SeedModulus));
        bindings[0].buffer = buffers[group][input];
        if (!resources->device->transformVertices(
                update.program, bindings,
                static_cast<std::size_t>(definition.capacity),
                buffers[group][1 - input])) {
            throw std::runtime_error(
                "GPU particle simulation submission failed");
        }
    }
    input = 1 - input;
    births += static_cast<std::uint64_t>(lastSpawnCount_);
}

void GpuTrackImpl::stepRibbon(float previous, float current,
                              const sf::Transform& host, int seed,
                              bool draining) {
    sf::Vector2f shapeScale;
    const auto pose = transform(host, shapeScale);
    ribbon_->step(previous, current, pose, shapeScale,
                  static_cast<std::uint32_t>(seed) + seedSalt_, draining);
    distortionActive_ = distortionAvailable_ && ribbon_->drawable() &&
                        definition.ribbon->distortionWidth > 0.f;
}

sf::Vector2f GpuTrackImpl::ribbonOrigin(const sf::Transform& host) const {
    sf::Vector2f unused;
    return transform(host, unused).transformPoint({});
}

void GpuTrackImpl::breakTrail() {
    if (ribbon_) {
        ribbon_->breakTrail();
    }
}

sf::Transform GpuTrackImpl::interpolateHost(const sf::Transform& from,
                                            const sf::Transform& to,
                                            float progress) {
    if (progress >= 1.f || from == to) {
        return to;
    }
    if (progress <= 0.f) {
        return from;
    }
    const float* a = from.getMatrix();
    const float* b = to.getMatrix();
    const auto interpolateAxis = [&](int index) {
        const sf::Vector2f first{a[index], a[index + 1]};
        const sf::Vector2f last{b[index], b[index + 1]};
        const float firstLength = first.length();
        const float lastLength = last.length();
        if (firstLength == 0 || lastLength == 0 || first == last) {
            return first + (last - first) * progress;
        }
        return first.rotatedBy(first.angleTo(last) * progress) *
               (std::lerp(firstLength, lastLength, progress) / firstLength);
    };
    const auto x = interpolateAxis(0);
    const auto y = interpolateAxis(4);
    return {x.x, y.x, std::lerp(a[12], b[12], progress),
            x.y, y.y, std::lerp(a[13], b[13], progress),
            0,   0,   1};
}

std::size_t GpuTrackImpl::ribbonPointCount() const {
    return ribbon_ ? ribbon_->pointCount() : 0;
}

void GpuTrackImpl::drawRibbonGuides(sf::RenderTarget& target,
                                    const sf::Transform& host) {
    if (ribbon_) {
        sf::Vector2f unused;
        ribbon_->drawGuides(target, transform(host, unused), sizeScale);
    }
}

float GpuTrackImpl::simulationTime(float current) const {
    return warmEnd > 0 ? current : warmTime + current;
}

void GpuTrackImpl::stepChild(const GpuTrackImpl& parent, float time,
                             float delta, const sf::Transform& host, int seed,
                             bool draining) {
    if (delta > 0.f) {
        if (distortionAvailable_) {
            // Death events can arrive one fixed step after the last parent
            // lifetime.
            const float delay =
                definition.subEmitter->event == EmitterSubEmitter::Event::Death
                    ? parent.definition.lifetime.y + delta
                    : 0.f;
            distortionActive_ =
                parent.births > 0 &&
                time < parent.lastBirth + delay + definition.lifetime.y;
        }
        simulate(parent.simulationTime(time), delta, 0, {}, host, seed,
                 draining, false, &parent);
    }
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
        } else if (emissionScale > 0.f) {
            const auto addParticles = [&](double generated) {
                count = static_cast<int>(
                    std::min(static_cast<double>(definition.capacity),
                             count + generated));
            };
            const auto accrue = [&](double& balance, double amount) {
                balance += amount * emissionScale;
                const double generated = std::floor(balance);
                addParticles(generated);
                balance -= generated;
            };
            const float end =
                definition.loop ? to : std::min(to, definition.duration);
            const float start = std::max(from, 0.f);
            if (end > start) {
                const double fraction =
                    start == from && end == to
                        ? 1.0
                        : std::min(1.0,
                                   (static_cast<double>(end) - start) / delta);
                accrue(credit, (static_cast<double>(delta) * definition.rate +
                                static_cast<double>(distance) *
                                    definition.distanceRate) *
                                   fraction);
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
                    return cycles *
                               burstEventsBefore(burst, definition.duration) +
                           burstEventsBefore(burst, within);
                };
                const double amount =
                    (eventsBefore(to) - eventsBefore(from)) * burst.count;
                if (amount <= 0) {
                    continue;
                }
                if (singleBurst_) {
                    addParticles(
                        std::max(1.0, std::round(amount * emissionScale)));
                } else {
                    accrue(burstCredit_, amount);
                }
            }
        }
    }
    count = std::min(count, definition.capacity);
    // GPU-only Resident recycling can produce a birth on any step until
    // draining.
    if (count > 0 ||
        (definition.resident && definition.loop && !draining && births > 0)) {
        lastBirth = current;
    }
    if (distortionAvailable_) {
        distortionActive_ = (births > 0 || count > 0) &&
                            current < lastBirth + definition.lifetime.y;
    }
    simulate(simulationTime(current), delta, count, motion, host, seed,
             draining, false);
}
void GpuTrackImpl::draw(sf::RenderTarget& target,
                        const sf::RenderStates& states,
                        const sf::Transform& host, const sf::Color& colour) {
    if (sizeScale == 0.f || (ribbon_ && !ribbon_->drawable())) {
        return;
    }
    drawGeometry(target, states, host, colour, false);
}

bool GpuTrackImpl::hasDistortion() const {
    return distortionActive_ && sizeScale > 0.f && distortionScale > 0.f &&
           parameterColour.a != 0;
}

void GpuTrackImpl::drawDistortion(sf::RenderTarget& target,
                                  const sf::RenderStates& states,
                                  const sf::Transform& host,
                                  const sf::Color& colour) {
    if (!hasDistortion() || !colour.a) {
        return;
    }
    if (definition.distortion->type == EmitterDistortion::Type::Texture &&
        !distortionTexture_) {
        distortionTexture_ = particleTexture(definition.distortion->texture);
    }
    drawGeometry(target, states, host, colour, true);
}

void GpuTrackImpl::configureSprite(sf::Shader& program,
                                   const sf::Transform& pose) const {
    program.setUniform("uHost", sf::Glsl::Mat4(pose.getMatrix()));
    program.setUniform("uWorld", definition.world ? 1.f : 0.f);
    program.setUniform(
        "uAlignment",
        sf::Glsl::Vec4(static_cast<float>(definition.alignment),
                       definition.stretchFactor * sizeScale,
                       definition.maxStretch * sizeScale, sizeScale));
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
}

void GpuTrackImpl::drawGeometry(sf::RenderTarget& target,
                                const sf::RenderStates& states,
                                const sf::Transform& host,
                                const sf::Color& colour, bool distortion) {
    const auto& pass = resources->drawProgram(ribbon_ != nullptr, distortion);
    sf::Shader& program = *pass.shader;
    sf::Glsl::Vec4 tint(colour);
    if (parameterColour != sf::Color::White) {
        const sf::Glsl::Vec4 multiplier(parameterColour);
        tint.x *= multiplier.x;
        tint.y *= multiplier.y;
        tint.z *= multiplier.z;
        tint.w *= multiplier.w;
    }
    program.setUniform("uTint", tint);
    const auto& image =
        distortion && distortionTexture_ ? distortionTexture_ : texture;
    pass.program->setSampler("uImage", sf::rhi::getTexture(*image));
    pass.program->setSampler("uCurves", curves);
    sf::Transform projection =
        target.getView().getTransform() * states.transform;
    sf::Vector2f unused;
    const sf::Transform pose = transform(host, unused);
    if (ribbon_) {
        projection *= ribbon_->drawTransform(pose);
        ribbon_->configure(program, sizeScale, distortion);
    } else {
        configureSprite(program, pose);
    }
    program.setUniform("uProjection", sf::Glsl::Mat4(projection.getMatrix()));
    program.setUniform("uRandomColour", definition.randomColour ? 1.f : 0.f);
    if (distortion) {
        const auto& effect = *definition.distortion;
        const auto size = target.getView().getSize();
        program.setUniform("uScreenAxes", effect.followRotation
                                              ? sf::Vector2f(size.x, -size.y)
                                              : sf::Vector2f{});
        program.setUniform(
            "uStrength",
            effect.axisScale * (effect.strength * distortionScale /
                                gpu_particle_layout::DistortionRange));
        program.setUniform(
            "uDistortion",
            sf::Glsl::Vec3(static_cast<float>(effect.type), effect.noiseScale,
                           effect.noiseSpeed));
        program.setUniform("uRect", sf::Glsl::Vec4(0.f, 0.f, 1.f, 1.f));
    } else {
        const SceneLightingContext* lighting = currentSceneLighting();
        const bool lit = lighting && lighting->enabled;
        program.setUniform("sceneLightingEnabled", lit ? 1.0f : 0.0f);
        program.setUniform("sceneTargetSize", sf::Vector2f(target.getSize()));
        if (lit) {
            pass.program->setSampler(
                "sceneAmbientLight",
                sf::rhi::getTexture(*lighting->ambientLight));
            pass.program->setSampler(
                "sceneDirectLight",
                sf::rhi::getTexture(*lighting->directLight));
        }
        const sf::Vector2u size = texture->getSize();
        const auto& rect = definition.textureRect;
        program.setUniform(
            "uRect",
            sf::Glsl::Vec4(static_cast<float>(rect.position.x) / size.x,
                           static_cast<float>(rect.position.y) / size.y,
                           static_cast<float>(rect.size.x) / size.x,
                           static_cast<float>(rect.size.y) / size.y));
        using Blend = EmitterTrackParameters::BlendMode;
        program.setUniform(
            "uPremultiply",
            sf::Vector2f(definition.blend == Blend::Premultiplied ? 1.f : 0.f,
                         definition.blend == Blend::Multiply ||
                                 definition.blend == Blend::Screen
                             ? 1.f
                             : 0.f));
    }
    const auto nativeTarget = sf::rhi::getRenderTarget(target);
    if (!nativeTarget) {
        throw std::runtime_error("GPU Emitter render target is unavailable");
    }
    sf::rhi::DrawSettings settings;
    settings.shader = pass.program;
    settings.blendMode = distortion
                             ? GpuEmitterShaders::distortionBlendMode()
                             : GpuEmitterShaders::blendMode(definition.blend);
    const auto state = sf::rhi::getTargetState(target);
    if (ribbon_) {
        ribbon_->draw(*resources->device, *nativeTarget, state, settings,
                      sizeScale);
        return;
    }
    std::vector<sf::rhi::VertexBufferBinding> bindings(2);
    bindings[1].buffer = resources->corners;
    for (const auto& group : buffers) {
        bindings[0].buffer = group[input];
        if (!nativeTarget->commands().drawVertices(
                state, bindings, 0, gpu_particle_layout::QuadVertexCount,
                static_cast<std::size_t>(definition.capacity),
                sf::PrimitiveType::Triangles, settings)) {
            throw std::runtime_error("GPU particle drawing submission failed");
        }
    }
}
}  // namespace ludork::runtime::graphics

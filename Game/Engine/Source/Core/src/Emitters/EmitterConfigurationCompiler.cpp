#include "EmitterConfigurationCompiler.hpp"
#include "EmitterCurveChannels.hpp"

#include <Curve.hpp>
#include <Runtime/AssetPath.hpp>
#include <Runtime/Graphics/EmitterDistortion.hpp>
#include <Runtime/Graphics/EmitterForceField.hpp>
#include <Runtime/Graphics/EmitterRibbon.hpp>
#include <UnicodeText.hpp>
#include <unordered_set>
#include <Runtime/Graphics/EmitterSubEmitter.hpp>
#include <Runtime/Graphics/EmitterTrackParameters.hpp>
#include <Runtime/Graphics/GpuEmitterCurveLayout.hpp>
#include <Vector4Curve.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <unordered_map>
#include <stdexcept>
#include <string>
#include <utility>

namespace ludork::engine::emitters {
namespace {
constexpr int MaximumTrackCapacity = 1000000;
constexpr int MaximumTextureGridDimension = 4096;
constexpr int MaximumBurstCount = 1000000;
constexpr int MaximumBurstCycles = 10000;
constexpr int MaximumSimulationRate = 240;
constexpr int MaximumSeed = 16777215;

void requireRange(int value, int minimum, int maximum, const char* name) {
    if (value < minimum || value > maximum) {
        throw std::invalid_argument(std::string("particle.") + name +
                                    " is outside its supported range");
    }
}

using ludork::runtime::graphics::EmitterForceField;
using ludork::runtime::graphics::EmitterRibbon;
using ludork::runtime::graphics::EmitterTrackParameters;
using CompiledTrack = ludork::runtime::graphics::GpuEmitterConfiguration::Track;
namespace layout = ludork::runtime::graphics::emitter_curve_layout;

template <class Enum>
void validateEnum(Enum value, Enum last, const char* name) {
    requireRange(static_cast<int>(value), 0, static_cast<int>(last), name);
}

void validateForces(const EmitterTrackParameters& track) {
    if (track.forceFields.size() > EmitterTrackParameters::MaximumForceFields) {
        throw std::invalid_argument("Particle force field limit exceeded: " +
                                    track.name);
    }
    std::size_t noiseCount = 0;
    for (const auto& field : track.forceFields) {
        using Type = EmitterForceField::Type;
        validateEnum(field.type, Type::Sine, "forceFields.type");
        validateEnum(field.targetSpace, EmitterForceField::TargetSpace::World,
                     "forceFields.targetSpace");
        if ((field.type == Type::Noise || field.type == Type::Curl) &&
            ++noiseCount > EmitterTrackParameters::MaximumNoiseFields) {
            throw std::invalid_argument("Particle Noise/Curl limit exceeded: " +
                                        track.name);
        }
        for (float value :
             {field.centre.x, field.centre.y, field.strength, field.radius,
              field.falloff, field.noiseScale, field.noiseSpeed,
              field.direction, field.amplitude, field.frequency, field.phase}) {
            if (!std::isfinite(value)) {
                throw std::invalid_argument(
                    "Particle force field values must be finite: " +
                    track.name);
            }
        }
        if (field.radius < 0 || field.falloff < 0 || field.noiseScale <= 0 ||
            field.amplitude < 0 || field.frequency < 0) {
            throw std::invalid_argument("Invalid particle force field range: " +
                                        track.name);
        }
    }
}

void validateRibbon(const EmitterTrackParameters& track) {
    const auto& ribbon = *track.ribbon;
    validateEnum(ribbon.type, EmitterRibbon::Type::Trail, "ribbon.type");
    validateEnum(ribbon.uvMode, EmitterRibbon::UvMode::Repeat, "ribbon.uvMode");
    requireRange(ribbon.maxPoints, EmitterRibbon::MinimumPoints,
                 EmitterRibbon::MaximumPoints, "ribbon.maxPoints");
    for (float value :
         {ribbon.radius, ribbon.startAngle, ribbon.endAngle, ribbon.width,
          ribbon.tailTime, ribbon.softness, ribbon.distortionWidth,
          ribbon.minDistance, ribbon.maxInterval, ribbon.breakDistance,
          ribbon.repeatLength}) {
        if (!std::isfinite(value)) {
            throw std::invalid_argument("Non-finite ribbon settings: " +
                                        track.name);
        }
    }
    if (track.resident || track.subEmitter || track.prewarm ||
        ribbon.radius <= 0 || ribbon.width <= 0 || ribbon.tailTime <= 0 ||
        ribbon.softness < 0 || ribbon.softness > .5f ||
        ribbon.distortionWidth <= 0 || ribbon.minDistance < 0 ||
        ribbon.maxInterval <= 0 || ribbon.breakDistance < 0 ||
        ribbon.repeatLength <= 0) {
        throw std::invalid_argument("Invalid ribbon settings: " + track.name);
    }
    for (const auto& colour : {ribbon.innerColour, ribbon.outerColour}) {
        for (const float component : colour) {
            if (!(component >= 0 && component <= 1)) {
                throw std::invalid_argument("Invalid ribbon edge colour: " +
                                            track.name);
            }
        }
    }
}

void validateTrackParameters(const EmitterTrackParameters& track) {
    validateEnum(track.scaleMode, EmitterTrack::ScaleMode::Shape, "scaleMode");
    validateEnum(track.shape, EmitterTrack::Shape::Ring, "shape");
    validateEnum(track.blend, EmitterTrack::BlendMode::Screen, "blend");
    validateEnum(track.frameMode, EmitterTrack::FrameMode::Lifetime,
                 "frameMode");
    validateEnum(track.alignment, EmitterTrack::Alignment::VelocityY,
                 "alignment");
    validateEnum(track.colourMode, EmitterTrack::ColourMode::RandomGradient,
                 "colourMode");
    if (track.ribbon) {
        validateRibbon(track);
    } else {
        validateForces(track);
    }
    if (const auto& distortion = track.distortion) {
        using Type = ludork::runtime::graphics::EmitterDistortion::Type;
        validateEnum(distortion->type, Type::Texture, "distortion.type");
        if (!std::isfinite(distortion->strength) ||
            !std::isfinite(distortion->axisScale.x) ||
            !std::isfinite(distortion->axisScale.y) ||
            !std::isfinite(distortion->noiseScale) ||
            distortion->noiseScale <= 0 ||
            !std::isfinite(distortion->noiseSpeed)) {
            throw std::invalid_argument(
                "Invalid particle distortion settings: " + track.name);
        }
        if (distortion->enabled && distortion->type == Type::Texture) {
            if (distortion->texture.empty()) {
                throw std::invalid_argument(
                    "Missing particle distortion texture: " + track.name);
            }
            (void)ludork::runtime::AssetPath::parse(distortion->texture);
        }
    }
    requireRange(track.capacity, 1, MaximumTrackCapacity, "capacity");
    requireRange(track.count, 0, track.capacity, "count");
    requireRange(track.columns, 1, MaximumTextureGridDimension, "columns");
    requireRange(track.rows, 1, MaximumTextureGridDimension, "rows");
    requireRange(track.frameCount, 1, track.columns * track.rows, "frameCount");

    for (float value : {track.delay,
                        track.duration,
                        track.rate,
                        track.distanceRate,
                        track.extent.x,
                        track.extent.y,
                        track.radius,
                        track.innerRadius,
                        track.direction,
                        track.spread,
                        track.lifetime.x,
                        track.lifetime.y,
                        track.speed.x,
                        track.speed.y,
                        track.sizeMin.x,
                        track.sizeMin.y,
                        track.sizeMax.x,
                        track.sizeMax.y,
                        track.rotation.x,
                        track.rotation.y,
                        track.angularVelocity.x,
                        track.angularVelocity.y,
                        track.gravity.x,
                        track.gravity.y,
                        track.radialAcceleration,
                        track.tangentialAcceleration,
                        track.damping,
                        track.stretchFactor,
                        track.maxStretch,
                        track.frameRate,
                        track.offset.x,
                        track.offset.y,
                        track.rotationOffset,
                        track.scale.x,
                        track.scale.y}) {
        if (!std::isfinite(value)) {
            throw std::invalid_argument(
                "Particle track values must be finite: " + track.name);
        }
    }

    for (std::size_t index = 0; index < track.colourMin.size(); ++index) {
        if (!std::isfinite(track.colourMin[index]) ||
            !std::isfinite(track.colourMax[index]) ||
            track.colourMin[index] < 0 || track.colourMax[index] > 1 ||
            track.colourMin[index] > track.colourMax[index]) {
            throw std::invalid_argument("Invalid particle colour range: " +
                                        track.name);
        }
    }

    const sf::IntRect& rect = track.textureRect;
    if (rect.position.x < 0 || rect.position.y < 0 || rect.size.x < 0 ||
        rect.size.y < 0 || ((rect.size.x == 0) != (rect.size.y == 0))) {
        throw std::invalid_argument("Invalid particle textureRect: " +
                                    track.name);
    }

    if (track.duration <= 0 || track.delay < 0 || track.rate < 0 ||
        track.stretchFactor < 0 || track.maxStretch < 0 ||
        track.distanceRate < 0 || track.damping < 0 || track.radius < 0 ||
        track.innerRadius < 0 ||
        (track.shape ==
             ludork::runtime::graphics::EmitterTrackParameters::Shape::Ring &&
         track.innerRadius > track.radius) ||
        track.lifetime.x <= 0 || track.lifetime.y < track.lifetime.x ||
        track.speed.x > track.speed.y || track.sizeMin.x < 0 ||
        track.sizeMin.y < 0 || track.sizeMax.x < track.sizeMin.x ||
        track.sizeMax.y < track.sizeMin.y || track.frameRate < 0 ||
        track.rotation.x > track.rotation.y ||
        track.angularVelocity.x > track.angularVelocity.y ||
        track.extent.x < 0 || track.extent.y < 0 || track.spread < 0) {
        throw std::invalid_argument("Invalid particle track range: " +
                                    track.name);
    }

    if (track.ribbon) {
        return;
    }
    for (const ludork::runtime::graphics::EmitterBurst& burst : track.bursts) {
        requireRange(burst.count, 0, MaximumBurstCount, "burst.count");
        requireRange(burst.cycles, 1, MaximumBurstCycles, "burst.cycles");
        if (!std::isfinite(burst.time) || !std::isfinite(burst.interval) ||
            burst.time < 0 || burst.time >= track.duration ||
            burst.interval < 0 || (burst.cycles > 1 && burst.interval <= 0)) {
            throw std::invalid_argument("Invalid particle burst: " +
                                        track.name);
        }
    }
}

bool validCurveValue(float value, bool) {
    return std::isfinite(value);
}

bool validCurveValue(const std::array<float, 4>& value, bool tangent) {
    return std::all_of(value.begin(), value.end(), [tangent](float component) {
        return std::isfinite(component) &&
               (tangent || (component >= 0 && component <= 1));
    });
}

template <class Data>
void validateCurve(const Data& curve, const char* channel) {
    if (!validCurveValue(curve.defaultValue, false)) {
        throw std::invalid_argument(
            std::string("Invalid particle curve default: ") + channel);
    }
    for (const auto& key : curve.keys) {
        if (!validCurveValue(key.value, false) ||
            !validCurveValue(key.arriveTangent, true) ||
            !validCurveValue(key.leaveTangent, true)) {
            throw std::invalid_argument(
                std::string("Invalid particle curve value: ") + channel);
        }
        if (!std::isfinite(key.time) || key.time < 0 || key.time > 1) {
            throw std::invalid_argument(
                std::string(
                    "Particle curve time must be normalised to [0,1]: ") +
                channel);
        }
    }
}

float sampleTime(std::size_t sample) {
    return static_cast<float>(sample) /
           static_cast<float>(layout::SampleCount - 1);
}

void bakeScalar(CompiledTrack& track, std::size_t row, std::size_t component,
                const char* name, const Curve::CurveData& data) {
    validateCurve(data, name);
    const Curve curve(data);
    for (std::size_t sample = 0; sample < layout::SampleCount; ++sample) {
        const float value = curve.evaluate(sampleTime(sample));
        if (!std::isfinite(value)) {
            throw std::invalid_argument(
                std::string("Particle curve sample must be finite: ") + name);
        }
        track.curveSamples[layout::sampleIndex(
            row * layout::ComponentsPerTexel + component, sample)] = value;
    }
}

void bakeGradient(CompiledTrack& track, std::size_t row, const char* name,
                  const Vector4CurveData& data) {
    validateCurve(data, name);
    const Vector4Curve curve(data);
    for (std::size_t sample = 0; sample < layout::SampleCount; ++sample) {
        const auto value = curve.evaluate(sampleTime(sample));
        const auto index =
            layout::sampleIndex(row * layout::ComponentsPerTexel, sample);
        for (std::size_t component = 0; component < value.size(); ++component) {
            if (!std::isfinite(value[component])) {
                throw std::invalid_argument(
                    std::string("Particle gradient sample must be finite: ") +
                    name);
            }
            track.curveSamples[index + component] =
                std::clamp(value[component], 0.f, 1.f);
        }
    }
}

void bakeCurves(CompiledTrack& track, const EmitterCurves& curves) {
    if (track.ribbon) {
        bakeScalar(track, layout::DragRow, 2, "width", curves.width);
        if (track.ribbon->type == EmitterRibbon::Type::Arc) {
            bakeScalar(track, layout::DragRow, 3, "progress", curves.progress);
        }
    } else {
        for (std::size_t i = 0; i < transformChannels.size(); ++i) {
            const auto& [name, member] = transformChannels[i];
            bakeScalar(track, layout::TransformRow, i, name, curves.*member);
        }
        track.hasDrag =
            !curves.drag.keys.empty() || curves.drag.defaultValue != 0;
        if (track.hasDrag) {
            bakeScalar(track, layout::DragRow, 0, "drag", curves.drag);
        }
    }
    if (track.distortion) {
        if (track.distortion->enabled) {
            bakeScalar(track, layout::DragRow, 1, "distortion",
                       curves.distortion);
        } else {
            validateCurve(curves.distortion, "distortion");
        }
    }

    if (track.colourMode == EmitterTrack::ColourMode::Gradient) {
        bakeGradient(track, layout::ColourRow, "gradient", curves.gradient);
    } else if (track.colourMode == EmitterTrack::ColourMode::RandomGradient) {
        track.randomColour = true;
        bakeGradient(track, layout::ColourRow, "gradientMin",
                     curves.gradientMin);
        bakeGradient(track, layout::ColourMaxRow, "gradientMax",
                     curves.gradientMax);
    } else {
        for (std::size_t i = 0; i < colourChannels.size(); ++i) {
            const auto& channel = colourChannels[i];
            bakeScalar(track, layout::ColourRow, i, channel.name,
                       curves.*channel.value);
        }
        for (std::size_t i = 0; i < colourChannels.size(); ++i) {
            const auto& channel = colourChannels[i];
            if (const auto& maximum = curves.*channel.maximum) {
                if (!track.randomColour) {
                    constexpr auto rowSize =
                        layout::SampleCount * layout::ComponentsPerTexel;
                    std::copy_n(track.curveSamples.begin() +
                                    layout::ColourRow * rowSize,
                                rowSize,
                                track.curveSamples.begin() +
                                    layout::ColourMaxRow * rowSize);
                    track.randomColour = true;
                }
                bakeScalar(track, layout::ColourMaxRow, i, channel.maximumName,
                           *maximum);
            }
        }
    }
}

}  // namespace

ludork::runtime::graphics::GpuEmitterConfiguration compileEmitterConfiguration(
    const EmitterConfiguration& configuration) {
    requireRange(configuration.simulationRate, 1, MaximumSimulationRate,
                 "simulationRate");
    requireRange(configuration.seed, 0, MaximumSeed, "seed");

    ludork::runtime::graphics::GpuEmitterConfiguration result;
    result.simulationRate = configuration.simulationRate;
    result.seed = configuration.seed;
    result.tracks.reserve(configuration.tracks.size());
    std::unordered_map<std::string, const EmitterTrack*> sources;
    for (const EmitterTrack& track : configuration.tracks) {
        if (!sources.emplace(track.name, &track).second) {
            throw std::invalid_argument("Duplicate particle track: " +
                                        track.name);
        }
        validateTrackParameters(track);
    }
    std::unordered_set<std::string> soundNames;
    for (const auto& track : configuration.soundTracks) {
        if (ludork::standard::unicode::stripWhitespace(track.name).empty() ||
            sources.contains(track.name) ||
            !soundNames.insert(track.name).second ||
            !std::isfinite(track.loopPeriod) ||
            (track.loopPeriod != 0 && track.loopPeriod < .001f)) {
            throw std::invalid_argument(
                "Invalid particle sound track name or period: " + track.name);
        }
        for (const auto& event : track.events) {
            if (!std::isfinite(event.time) || event.time < 0 ||
                (track.loopPeriod > 0 && event.time >= track.loopPeriod) ||
                event.asset.empty()) {
                throw std::invalid_argument("Invalid particle sound event: " +
                                            track.name);
            }
            (void)ludork::runtime::AssetPath::parse(event.asset);
        }
    }
    if (std::any_of(configuration.soundTracks.begin(),
                    configuration.soundTracks.end(),
                    [](const auto& sound) {
                        return sound.enabled && !sound.events.empty();
                    }) &&
        std::none_of(configuration.tracks.begin(), configuration.tracks.end(),
                     [](const auto& track) {
                         return track.enabled && !track.subEmitter;
                     })) {
        throw std::invalid_argument(
            "Particle sound events require at least one enabled visual parent "
            "track");
    }
    for (const EmitterTrack& track : configuration.tracks) {
        ludork::runtime::graphics::GpuEmitterConfiguration::Track compiled;
        static_cast<EmitterTrackParameters&>(compiled) = track;
        if (track.ribbon) {
            compiled.world =
                track.world || track.ribbon->type == EmitterRibbon::Type::Trail;
            compiled.bursts.clear();
            compiled.forceFields.clear();
            compiled.emissionParameter.clear();
        }
        if (const auto& trigger = track.subEmitter) {
            const auto found = sources.find(trigger->sourceTrack);
            if (track.resident || trigger->sourceTrack.empty() ||
                found == sources.end() || found->second->subEmitter ||
                found->second->ribbon) {
                throw std::invalid_argument(
                    "Invalid particle sub-emitter source or mode: " +
                    track.name);
            }
            validateEnum(
                trigger->event,
                ludork::runtime::graphics::EmitterSubEmitter::Event::Death,
                "subEmitter.event");
            requireRange(trigger->count, 1, 8, "subEmitter.count");
            const auto& parent = *found->second;
            if (parent.capacity > MaximumTrackCapacity / trigger->count) {
                throw std::invalid_argument(
                    "Particle sub-emitter capacity exceeds 1000000: " +
                    track.name);
            }
            compiled.capacity = parent.capacity;
            compiled.enabled = track.enabled && parent.enabled;
            compiled.loop = false;
            compiled.prewarm = false;
        }
        bakeCurves(compiled, track.curves);
        result.tracks.push_back(std::move(compiled));
    }
    return result;
}

}  // namespace ludork::engine::emitters

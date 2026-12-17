#include <Emitters/EmitterResource.hpp>
#include "EmitterCurveChannels.hpp"
#include <Curve.hpp>
#include <Runtime/Graphics/EmitterDistortion.hpp>
#include <Runtime/Graphics/EmitterForceField.hpp>
#include <Runtime/Graphics/EmitterRibbon.hpp>
#include <Runtime/Graphics/EmitterSubEmitter.hpp>
#include <Vector4CurveData.hpp>
#include <LudorkGenerated/ResourceFileConstants.hpp>
#include <utility>
#include <Runtime/Data.hpp>
#include <Runtime/RuntimeDataReader.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace ludork::engine::emitters {
namespace {
using ludork::runtime::graphics::EmitterForceField;
namespace reader = ludork::runtime::value_reader;
float number(const RuntimeData::Map& map, const std::string& key,
             float fallback) {
    const RuntimeData* value =
        ludork::runtime::value_reader::findValue(map, key);
    return value == nullptr ? fallback
                            : ludork::runtime::value_reader::requireFloat(
                                  *value, "particle." + key);
}
int integer(const RuntimeData::Map& map, const std::string& key, int fallback) {
    const RuntimeData* value =
        ludork::runtime::value_reader::findValue(map, key);
    return value == nullptr ? fallback
                            : ludork::runtime::value_reader::requireInt(
                                  *value, "particle." + key);
}
bool boolean(const RuntimeData::Map& map, const std::string& key,
             bool fallback) {
    const RuntimeData* value =
        ludork::runtime::value_reader::findValue(map, key);
    return value == nullptr ? fallback
                            : ludork::runtime::value_reader::requireBool(
                                  *value, "particle." + key);
}
std::string string(const RuntimeData::Map& map, const std::string& key,
                   const std::string& fallback) {
    const RuntimeData* value =
        ludork::runtime::value_reader::findValue(map, key);
    return value == nullptr ? fallback
                            : ludork::runtime::value_reader::requireString(
                                  *value, "particle." + key);
}
template <typename Value>
Value choice(const RuntimeData::Map& map, const std::string& key,
             std::initializer_list<std::pair<const char*, Value>> choices,
             Value fallback) {
    const RuntimeData* input =
        ludork::runtime::value_reader::findValue(map, key);
    if (input == nullptr) {
        return fallback;
    }
    const std::string value =
        ludork::runtime::value_reader::requireString(*input, "particle." + key);
    for (const auto& [name, selected] : choices) {
        if (value == name) {
            return selected;
        }
    }
    throw std::invalid_argument("Unsupported particle." + key + ": " + value);
}
template <std::size_t N>
std::array<float, N> vector(const RuntimeData::Map& map, const std::string& key,
                            const std::array<float, N>& fallback) {
    const RuntimeData* value =
        ludork::runtime::value_reader::findValue(map, key);
    if (value == nullptr) {
        return fallback;
    }
    const RuntimeData::Array& array =
        ludork::runtime::value_reader::requireArray(*value, "particle." + key);
    if (array.size() != N) {
        throw std::invalid_argument("Invalid particle vector: " + key);
    }
    std::array<float, N> result;
    for (std::size_t index = 0; index < N; ++index) {
        result[index] = ludork::runtime::value_reader::requireFloat(
            array[index], "particle." + key);
    }
    return result;
}
sf::Vector2f vector2(const RuntimeData::Map& map, const std::string& key,
                     sf::Vector2f fallback) {
    const auto result = vector<2>(map, key, {fallback.x, fallback.y});
    return {result[0], result[1]};
}
std::array<float, 4> colour(const RuntimeData::Map& map, const std::string& key,
                            const std::array<float, 4>& fallback) {
    if (ludork::runtime::value_reader::findValue(map, key) == nullptr) {
        return fallback;
    }
    std::array<float, 4> result = vector<4>(map, key, fallback);
    for (float& component : result) {
        component /= 255;
    }
    return result;
}
float curveValue(const RuntimeData::Map& map, const std::string& key,
                 float fallback) {
    return number(map, key, fallback);
}
std::array<float, 4> curveValue(const RuntimeData::Map& map,
                                const std::string& key,
                                const std::array<float, 4>& fallback) {
    return vector<4>(map, key, fallback);
}
template <typename Data>
void readCurve(const RuntimeData& input, Data& result) {
    RuntimeData data = input;
    if (const std::string* key = data.getIf<std::string>()) {
        data = loadData(
            std::string(ludork::generated::resources::DataPathPrefix) +
            "Curves/" + *key + ludork::generated::resources::DataExtension);
    }
    const RuntimeData::Map& map =
        ludork::runtime::value_reader::requireMap(data, "particle.curve");
    if (string(map, "type", result.type) != result.type) {
        throw std::invalid_argument("Particle curve must have type " +
                                    result.type);
    }
    result.keys.clear();
    const auto fallback = result.defaultValue;
    result.name = string(map, "name", result.name);
    result.defaultValue = curveValue(map, "defaultValue", fallback);
    result.preInfinity = string(map, "preInfinity", result.preInfinity);
    result.postInfinity = string(map, "postInfinity", result.postInfinity);
    if (const RuntimeData* keys =
            ludork::runtime::value_reader::findValue(map, "keys")) {
        for (const RuntimeData& entry :
             ludork::runtime::value_reader::requireArray(
                 *keys, "particle.curve.keys")) {
            const RuntimeData::Map& key =
                ludork::runtime::value_reader::requireMap(entry,
                                                          "particle.curve.key");
            auto& item = result.keys.emplace_back();
            item.time = number(key, "time", item.time);
            item.value = curveValue(key, "value", fallback);
            item.interpolation =
                string(key, "interpolation", item.interpolation);
            item.arriveTangent =
                curveValue(key, "arriveTangent", item.arriveTangent);
            item.leaveTangent =
                curveValue(key, "leaveTangent", item.leaveTangent);
        }
    }
}

void readCurves(const RuntimeData::Map& values, EmitterTrack& track) {
    EmitterCurves& curves = track.curves;
    const auto read = [&](const char* name, auto& curve) {
        if (const RuntimeData* value = reader::findValue(values, name)) {
            readCurve(*value, curve);
        }
    };
    if (track.ribbon) {
        read("width", curves.width);
        if (track.ribbon->type ==
            ludork::runtime::graphics::EmitterRibbon::Type::Arc) {
            read("progress", curves.progress);
        }
    } else {
        for (const auto& [name, member] : transformChannels) {
            read(name, curves.*member);
        }
        read("drag", curves.drag);
    }
    if (track.distortion && track.distortion->enabled) {
        read("distortion", curves.distortion);
    }
    switch (track.colourMode) {
        case EmitterTrack::ColourMode::Channels:
            for (const auto& channel : colourChannels) {
                read(channel.name, curves.*channel.value);
                if (const auto* value =
                        reader::findValue(values, channel.maximumName)) {
                    auto& maximum = (curves.*channel.maximum).emplace();
                    maximum.defaultValue = 1;
                    readCurve(*value, maximum);
                }
            }
            break;
        case EmitterTrack::ColourMode::Gradient:
            read("gradient", curves.gradient);
            break;
        case EmitterTrack::ColourMode::RandomGradient:
            read("gradientMin", curves.gradientMin);
            read("gradientMax", curves.gradientMax);
            break;
    }
}

using ludork::runtime::graphics::EmitterRibbon;

EmitterRibbon readRibbon(const RuntimeData& value) {
    const auto& map = reader::requireMap(value, "particle.ribbon");
    EmitterRibbon result;
    using Type = EmitterRibbon::Type;
    using UvMode = EmitterRibbon::UvMode;
    result.type = choice<Type>(
        map, "type", {{"arc", Type::Arc}, {"trail", Type::Trail}}, result.type);
    result.uvMode = choice<UvMode>(
        map, "uvMode",
        {{"stretch", UvMode::Stretch}, {"repeat", UvMode::Repeat}},
        result.uvMode);
    result.maxPoints = integer(map, "maxPoints", result.maxPoints);
    result.radius = number(map, "radius", result.radius);
    result.startAngle = number(map, "startAngle", result.startAngle);
    result.endAngle = number(map, "endAngle", result.endAngle);
    result.width = number(map, "width", result.width);
    result.tailTime = number(map, "tailTime", result.tailTime);
    result.softness = number(map, "softness", result.softness);
    result.distortionWidth =
        number(map, "distortionWidth", result.distortionWidth);
    result.minDistance = number(map, "minDistance", result.minDistance);
    result.maxInterval = number(map, "maxInterval", result.maxInterval);
    result.breakDistance = number(map, "breakDistance", result.breakDistance);
    result.repeatLength = number(map, "repeatLength", result.repeatLength);
    result.innerColour = colour(map, "innerColour", result.innerColour);
    result.outerColour = colour(map, "outerColour", result.outerColour);
    return result;
}

ludork::runtime::graphics::EmitterDistortion readDistortion(
    const RuntimeData& value) {
    const auto& map = reader::requireMap(value, "particle.distortion");
    ludork::runtime::graphics::EmitterDistortion result;
    using Type = ludork::runtime::graphics::EmitterDistortion::Type;
    result.enabled = boolean(map, "enabled", result.enabled);
    result.type = choice<Type>(map, "type",
                               {{"directional", Type::Directional},
                                {"radial", Type::Radial},
                                {"noise", Type::Noise},
                                {"texture", Type::Texture}},
                               result.type);
    result.strength = number(map, "strength", result.strength);
    result.axisScale = vector2(map, "axisScale", result.axisScale);
    result.followRotation =
        boolean(map, "followRotation", result.followRotation);
    result.distortionOnly =
        boolean(map, "distortionOnly", result.distortionOnly);
    result.strengthParameter =
        string(map, "strengthParameter", result.strengthParameter);
    result.texture = string(map, "texture", result.texture);
    result.noiseScale = number(map, "noiseScale", result.noiseScale);
    result.noiseSpeed = number(map, "noiseSpeed", result.noiseSpeed);
    return result;
}

EmitterForceField readForceField(const RuntimeData& value) {
    const auto& map = reader::requireMap(value, "particle.forceField");
    EmitterForceField field;
    using Type = EmitterForceField::Type;
    using Space = EmitterForceField::TargetSpace;
    field.type = choice<Type>(map, "type",
                              {{"attraction", Type::Attraction},
                               {"vortex", Type::Vortex},
                               {"noise", Type::Noise},
                               {"curl", Type::Curl},
                               {"sine", Type::Sine}},
                              field.type);
    field.enabled = boolean(map, "enabled", field.enabled);
    field.centre = vector2(map, "centre", field.centre);
    field.targetSpace =
        choice<Space>(map, "targetSpace",
                      {{"emitter", Space::Emitter}, {"world", Space::World}},
                      field.targetSpace);
    field.targetParameter =
        string(map, "targetParameter", field.targetParameter);
    field.strength = number(map, "strength", field.strength);
    field.radius = number(map, "radius", field.radius);
    field.falloff = number(map, "falloff", field.falloff);
    field.noiseScale = number(map, "noiseScale", field.noiseScale);
    field.noiseSpeed = number(map, "noiseSpeed", field.noiseSpeed);
    field.direction = number(map, "direction", field.direction);
    field.amplitude = number(map, "amplitude", field.amplitude);
    field.frequency = number(map, "frequency", field.frequency);
    field.phase = number(map, "phase", field.phase);
    field.randomPhase = boolean(map, "randomPhase", field.randomPhase);
    return field;
}
}  // namespace

EmitterConfiguration loadEmitterConfiguration(const std::string& resourceKey) {
    if (resourceKey.empty() || resourceKey.front() == '/' ||
        resourceKey.find("..") != std::string::npos ||
        resourceKey.find('\\') != std::string::npos) {
        throw std::invalid_argument("Invalid particle resource key: " +
                                    resourceKey);
    }
    return parseEmitterConfiguration(
        loadData(std::string(ludork::generated::resources::DataPathPrefix) +
                 "Particles/" + resourceKey +
                 ludork::generated::resources::DataExtension));
}

EmitterConfiguration parseEmitterConfiguration(const RuntimeData& data) {
    const RuntimeData::Map& root =
        ludork::runtime::value_reader::requireMap(data, "particle");
    if (string(root, "type", "") != "particle") {
        throw std::invalid_argument("Emitter resource type must be particle");
    }
    EmitterConfiguration result;
    result.name = string(root, "name", result.name);
    result.simulationRate =
        integer(root, "simulationRate", result.simulationRate);
    result.seed = integer(root, "seed", result.seed);
    if (const RuntimeData* tags =
            ludork::runtime::value_reader::findValue(root, "timeTags")) {
        for (const RuntimeData& entry :
             reader::requireArray(*tags, "particle.timeTags")) {
            const auto& tag = reader::requireMap(entry, "particle.timeTag");
            result.timeTags.push_back({
                reader::requireString(
                    reader::requireValue(tag, "tag", "particle.timeTag"),
                    "particle.timeTag.tag"),
                reader::requireFloat(
                    reader::requireValue(tag, "time", "particle.timeTag"),
                    "particle.timeTag.time"),
            });
        }
    }
    if (const auto* sounds = reader::findValue(root, "soundTracks")) {
        for (const auto& item :
             reader::requireArray(*sounds, "particle.soundTracks")) {
            const auto& map = reader::requireMap(item, "particle.soundTrack");
            auto& sound = result.soundTracks.emplace_back();
            sound.name = string(map, "name", {});
            sound.enabled = boolean(map, "enabled", sound.enabled);
            sound.loopPeriod = number(map, "loopPeriod", sound.loopPeriod);
            const auto* events = reader::findValue(map, "events");
            if (!events) {
                continue;
            }
            for (const auto& event :
                 reader::requireArray(*events, "particle.soundTrack.events")) {
                const auto& fields =
                    reader::requireMap(event, "particle.soundTrack.event");
                sound.events.push_back(
                    {number(fields, "time", 0), string(fields, "asset", {})});
            }
        }
    }
    const RuntimeData* tracks =
        ludork::runtime::value_reader::findValue(root, "tracks");
    if (tracks == nullptr) {
        return result;
    }
    for (const RuntimeData& entry : ludork::runtime::value_reader::requireArray(
             *tracks, "particle.tracks")) {
        const RuntimeData::Map& map =
            ludork::runtime::value_reader::requireMap(entry, "particle.track");
        EmitterTrack track;
        track.name = string(map, "name", track.name);
        track.texture = string(map, "texture", track.texture);
        track.enabled = boolean(map, "enabled", track.enabled);
        track.resident =
            choice<bool>(map, "mode", {{"emission", false}, {"resident", true}},
                         track.resident);
        track.colourParameter = string(map, "colourParameter", "");
        track.sizeParameter = string(map, "sizeParameter", "");
        track.emissionParameter = string(map, "emissionParameter", "");
        if (const auto* input = reader::findValue(map, "subEmitter")) {
            const auto& trigger =
                reader::requireMap(*input, "particle.subEmitter");
            using Event = ludork::runtime::graphics::EmitterSubEmitter::Event;
            auto& child = track.subEmitter.emplace();
            child.sourceTrack = reader::requireString(
                reader::requireValue(trigger, "sourceTrack",
                                     "particle.subEmitter"),
                "particle.subEmitter.sourceTrack");
            reader::requireValue(trigger, "event", "particle.subEmitter");
            child.event = choice<Event>(
                trigger, "event",
                {{"birth", Event::Birth}, {"death", Event::Death}},
                child.event);
            child.count = integer(trigger, "count", child.count);
        }
        track.world = choice<bool>(
            map, "space", {{"local", false}, {"world", true}}, track.world);
        using Blend = EmitterTrack::BlendMode;
        using Alignment = EmitterTrack::Alignment;
        using Frame = EmitterTrack::FrameMode;
        using Colour = EmitterTrack::ColourMode;
        track.blend = choice<Blend>(map, "blend",
                                    {{"alpha", Blend::Alpha},
                                     {"add", Blend::Add},
                                     {"premultiplied", Blend::Premultiplied},
                                     {"multiply", Blend::Multiply},
                                     {"screen", Blend::Screen}},
                                    track.blend);
        track.sortOrder = integer(map, "sortOrder", track.sortOrder);
        if (const auto* ribbon = reader::findValue(map, "ribbon")) {
            track.ribbon = readRibbon(*ribbon);
        }
        if (const auto* distortion = reader::findValue(map, "distortion")) {
            track.distortion = readDistortion(*distortion);
        }
        track.alignment =
            choice<Alignment>(map, "alignment",
                              {{"free", Alignment::Free},
                               {"velocityX", Alignment::VelocityX},
                               {"velocityY", Alignment::VelocityY}},
                              track.alignment);
        track.stretchFactor = number(map, "stretchFactor", track.stretchFactor);
        track.maxStretch = number(map, "maxStretch", track.maxStretch);
        track.frameMode = choice<Frame>(
            map, "frameMode",
            {{"rate", Frame::Rate}, {"lifetime", Frame::Lifetime}},
            track.frameMode);
        track.frameBlend = boolean(map, "frameBlend", track.frameBlend);
        track.colourMode =
            choice<Colour>(map, "colourMode",
                           {{"channels", Colour::Channels},
                            {"gradient", Colour::Gradient},
                            {"randomGradient", Colour::RandomGradient}},
                           track.colourMode);
        track.scaleMode = choice<EmitterTrack::ScaleMode>(
            map, "scaleMode",
            {{"hierarchy", EmitterTrack::ScaleMode::Hierarchy},
             {"local", EmitterTrack::ScaleMode::Local},
             {"shape", EmitterTrack::ScaleMode::Shape}},
            track.scaleMode);
        track.shape = choice<EmitterTrack::Shape>(
            map, "shape",
            {{"point", EmitterTrack::Shape::Point},
             {"line", EmitterTrack::Shape::Line},
             {"rectangle", EmitterTrack::Shape::Rectangle},
             {"disk", EmitterTrack::Shape::Disk},
             {"ring", EmitterTrack::Shape::Ring}},
            track.shape);
        track.loop = boolean(map, "loop", track.loop);
        track.prewarm = boolean(map, "prewarm", track.prewarm);
        track.capacity = integer(map, "capacity", track.capacity);
        track.count =
            integer(map, "count", std::min(track.count, track.capacity));
        track.delay = number(map, "delay", track.delay);
        track.duration = number(map, "duration", track.duration);
        track.rate = number(map, "rate", track.rate);
        track.distanceRate = number(map, "distanceRate", track.distanceRate);
        track.extent = vector2(map, "extent", track.extent);
        track.radius = number(map, "radius", track.radius);
        track.innerRadius = number(map, "innerRadius", track.innerRadius);
        track.direction = number(map, "direction", track.direction);
        track.spread = number(map, "spread", track.spread);
        track.lifetime = vector2(map, "lifetime", track.lifetime);
        track.speed = vector2(map, "speed", track.speed);
        track.sizeMin = vector2(map, "sizeMin", track.sizeMin);
        track.sizeMax = vector2(map, "sizeMax", track.sizeMax);
        track.rotation = vector2(map, "rotation", track.rotation);
        track.angularVelocity =
            vector2(map, "angularVelocity", track.angularVelocity);
        track.colourMin = colour(map, "colourMin", track.colourMin);
        track.colourMax = colour(map, "colourMax", track.colourMax);
        track.gravity = vector2(map, "gravity", track.gravity);
        track.radialAcceleration =
            number(map, "radialAcceleration", track.radialAcceleration);
        track.tangentialAcceleration =
            number(map, "tangentialAcceleration", track.tangentialAcceleration);
        track.damping = number(map, "damping", track.damping);
        if (const auto* fields = reader::findValue(map, "forceFields")) {
            for (const auto& field :
                 reader::requireArray(*fields, "particle.forceFields")) {
                track.forceFields.push_back(readForceField(field));
            }
        }
        const auto rect =
            vector<4>(map, "textureRect",
                      {static_cast<float>(track.textureRect.position.x),
                       static_cast<float>(track.textureRect.position.y),
                       static_cast<float>(track.textureRect.size.x),
                       static_cast<float>(track.textureRect.size.y)});
        for (float component : rect) {
            if (component < 0 ||
                static_cast<double>(component) >
                    std::numeric_limits<int>::max() ||
                component != std::floor(component)) {
                throw std::invalid_argument("Invalid particle textureRect");
            }
        }
        track.textureRect = {
            {static_cast<int>(rect[0]), static_cast<int>(rect[1])},
            {static_cast<int>(rect[2]), static_cast<int>(rect[3])}};
        track.columns = integer(map, "columns", track.columns);
        track.rows = integer(map, "rows", track.rows);
        track.frameCount = integer(map, "frameCount", track.frameCount);
        track.frameRate = number(map, "frameRate", track.frameRate);
        track.randomStartFrame =
            boolean(map, "randomStartFrame", track.randomStartFrame);
        track.frameLoop = boolean(map, "frameLoop", track.frameLoop);
        track.offset = vector2(map, "offset", track.offset);
        track.rotationOffset =
            number(map, "rotationOffset", track.rotationOffset);
        track.scale = vector2(map, "scale", track.scale);
        if (const RuntimeData* curves =
                ludork::runtime::value_reader::findValue(map, "curves")) {
            const auto& values = ludork::runtime::value_reader::requireMap(
                *curves, "particle.curves");
            readCurves(values, track);
        }
        if (const RuntimeData* bursts =
                ludork::runtime::value_reader::findValue(map, "bursts")) {
            for (const RuntimeData& value :
                 ludork::runtime::value_reader::requireArray(
                     *bursts, "particle.bursts")) {
                const auto& item = ludork::runtime::value_reader::requireMap(
                    value, "particle.burst");
                ludork::runtime::graphics::EmitterBurst burst;
                burst.time = number(item, "time", burst.time);
                burst.count = integer(item, "count", burst.count);
                burst.cycles = integer(item, "cycles", burst.cycles);
                burst.interval = number(item, "interval", burst.interval);
                track.bursts.push_back(burst);
            }
        }
        result.tracks.push_back(std::move(track));
    }
    return result;
}
}  // namespace ludork::engine::emitters

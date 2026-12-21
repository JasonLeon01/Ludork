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
#include <Runtime/Graphics/StructuredTypes.hpp>
#include <algorithm>
#include <array>
#include <type_traits>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace ludork::engine::emitters {
namespace {
using ludork::runtime::graphics::EmitterForceField;
namespace reader = ludork::runtime::value_reader;
using runtime::StructuredArchive;
using Reader = StructuredArchive::Reader;

template <typename Value>
Value choice(const Reader& archive, const std::string& key,
             std::initializer_list<std::pair<const char*, Value>> choices,
             Value fallback) {
    std::string value;
    if (!archive.optional(key, value)) {
        return fallback;
    }
    for (const auto& [name, selected] : choices) {
        if (value == name) {
            return selected;
        }
    }
    throw std::invalid_argument("Unsupported particle." + key + ": " + value);
}
template <typename T>
bool readVector(const Reader& archive, const std::string& key, T& value) {
    const auto input = archive.find(key);
    if (!input) {
        return false;
    }
    constexpr std::size_t width = std::is_same_v<T, sf::Vector2f> ? 2 : 4;
    if (const auto components = input->array();
        components && components->size() != width) {
        throw std::invalid_argument("Invalid particle vector: " + key);
    }
    const std::string source = "particle." + key;
    value = StructuredArchive::read<T>(*input, source, "", source);
    return true;
}

void readColour(const Reader& archive, const std::string& key,
                std::array<float, 4>& value) {
    if (readVector(archive, key, value)) {
        for (float& component : value) {
            component /= 255;
        }
    }
}

void readCurveValue(const Reader& archive, const std::string& key,
                    float& value) {
    archive.optional(key, value);
}

void readCurveValue(const Reader& archive, const std::string& key,
                    std::array<float, 4>& value) {
    readVector(archive, key, value);
}

template <typename Data>
void readCurve(const RuntimeData& input, Data& result) {
    RuntimeData data = input;
    if (const std::string* key = data.getIf<std::string>()) {
        data = loadData(
            std::string(ludork::generated::resources::DataPathPrefix) +
            "Curves/" + *key + ludork::generated::resources::DataExtension);
    }
    const Reader curve(reader::requireMap(data, "particle.curve"), "particle");
    if (curve.valueOr("type", result.type) != result.type) {
        throw std::invalid_argument("Particle curve must have type " +
                                    result.type);
    }
    result.keys.clear();
    const auto fallback = result.defaultValue;
    curve.optional("name", result.name);
    readCurveValue(curve, "defaultValue", result.defaultValue);
    curve.optional("preInfinity", result.preInfinity);
    curve.optional("postInfinity", result.postInfinity);
    if (const auto keys = curve.find("keys")) {
        const auto entries = StructuredArchive::read<RuntimeArrayView>(
            *keys, "particle.curve.keys");
        result.keys.reserve(entries.size());
        for (const auto entry : entries) {
            const Reader key(reader::requireMap(entry, "particle.curve.key"),
                             "particle");
            auto& item = result.keys.emplace_back();
            key.optional("time", item.time);
            item.value = fallback;
            readCurveValue(key, "value", item.value);
            key.optional("interpolation", item.interpolation);
            readCurveValue(key, "arriveTangent", item.arriveTangent);
            readCurveValue(key, "leaveTangent", item.leaveTangent);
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
    if (track.distortion) {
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
    const Reader archive(reader::requireMap(value, "particle.ribbon"),
                         "particle");
    EmitterRibbon result;
    using Type = EmitterRibbon::Type;
    using UvMode = EmitterRibbon::UvMode;
    result.type =
        choice<Type>(archive, "type",
                     {{"arc", Type::Arc}, {"trail", Type::Trail}}, result.type);
    result.uvMode = choice<UvMode>(
        archive, "uvMode",
        {{"stretch", UvMode::Stretch}, {"repeat", UvMode::Repeat}},
        result.uvMode);
    archive.optional("maxPoints", result.maxPoints);
    archive.optional("radius", result.radius);
    archive.optional("startAngle", result.startAngle);
    archive.optional("endAngle", result.endAngle);
    archive.optional("width", result.width);
    archive.optional("tailTime", result.tailTime);
    archive.optional("softness", result.softness);
    archive.optional("distortionWidth", result.distortionWidth);
    archive.optional("minDistance", result.minDistance);
    archive.optional("maxInterval", result.maxInterval);
    archive.optional("breakDistance", result.breakDistance);
    archive.optional("repeatLength", result.repeatLength);
    readColour(archive, "innerColour", result.innerColour);
    readColour(archive, "outerColour", result.outerColour);
    return result;
}

ludork::runtime::graphics::EmitterDistortion readDistortion(
    const RuntimeData& value) {
    const Reader archive(reader::requireMap(value, "particle.distortion"),
                         "particle");
    ludork::runtime::graphics::EmitterDistortion result;
    using Type = ludork::runtime::graphics::EmitterDistortion::Type;
    archive.optional("enabled", result.enabled);
    result.type = choice<Type>(archive, "type",
                               {{"directional", Type::Directional},
                                {"radial", Type::Radial},
                                {"noise", Type::Noise},
                                {"texture", Type::Texture}},
                               result.type);
    archive.optional("strength", result.strength);
    readVector(archive, "axisScale", result.axisScale);
    archive.optional("followRotation", result.followRotation);
    archive.optional("distortionOnly", result.distortionOnly);
    archive.optional("strengthParameter", result.strengthParameter);
    archive.optional("texture", result.texture);
    archive.optional("noiseScale", result.noiseScale);
    archive.optional("noiseSpeed", result.noiseSpeed);
    return result;
}

EmitterForceField readForceField(const RuntimeData& value) {
    const Reader archive(reader::requireMap(value, "particle.forceField"),
                         "particle");
    EmitterForceField field;
    using Type = EmitterForceField::Type;
    using Space = EmitterForceField::TargetSpace;
    field.type = choice<Type>(archive, "type",
                              {{"attraction", Type::Attraction},
                               {"vortex", Type::Vortex},
                               {"noise", Type::Noise},
                               {"curl", Type::Curl},
                               {"sine", Type::Sine}},
                              field.type);
    archive.optional("enabled", field.enabled);
    readVector(archive, "centre", field.centre);
    field.targetSpace =
        choice<Space>(archive, "targetSpace",
                      {{"emitter", Space::Emitter}, {"world", Space::World}},
                      field.targetSpace);
    archive.optional("targetParameter", field.targetParameter);
    archive.optional("strength", field.strength);
    archive.optional("radius", field.radius);
    archive.optional("falloff", field.falloff);
    archive.optional("noiseScale", field.noiseScale);
    archive.optional("noiseSpeed", field.noiseSpeed);
    archive.optional("direction", field.direction);
    archive.optional("amplitude", field.amplitude);
    archive.optional("frequency", field.frequency);
    archive.optional("phase", field.phase);
    archive.optional("randomPhase", field.randomPhase);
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
    const RuntimeData::Map& root = reader::requireMap(data, "particle");
    const Reader particle(root, "particle");
    if (particle.valueOr<std::string>("type", {}) != "particle") {
        throw std::invalid_argument("Emitter resource type must be particle");
    }
    EmitterConfiguration result;
    particle.optional("name", result.name);
    particle.optional("simulationRate", result.simulationRate);
    particle.optional("seed", result.seed);
    if (const RuntimeData* tags = reader::findValue(root, "timeTags")) {
        for (const RuntimeData& entry :
             reader::requireArray(*tags, "particle.timeTags")) {
            const Reader tag(reader::requireMap(entry, "particle.timeTag"),
                             "particle.timeTag");
            result.timeTags.push_back({tag.required<std::string>("tag"),
                                       tag.required<float>("time")});
        }
    }
    if (const auto* sounds = reader::findValue(root, "soundTracks")) {
        for (const auto& item :
             reader::requireArray(*sounds, "particle.soundTracks")) {
            const auto& map = reader::requireMap(item, "particle.soundTrack");
            const Reader archive(map, "particle");
            auto& sound = result.soundTracks.emplace_back();
            archive.optional("name", sound.name);
            archive.optional("enabled", sound.enabled);
            archive.optional("loopPeriod", sound.loopPeriod);
            const auto* events = reader::findValue(map, "events");
            if (!events) {
                continue;
            }
            for (const auto& event :
                 reader::requireArray(*events, "particle.soundTrack.events")) {
                const auto& fields =
                    reader::requireMap(event, "particle.soundTrack.event");
                const Reader eventFields(fields, "particle");
                auto& soundEvent = sound.events.emplace_back();
                eventFields.optional("time", soundEvent.time);
                eventFields.optional("asset", soundEvent.asset);
            }
        }
    }
    const RuntimeData* tracks = reader::findValue(root, "tracks");
    if (tracks == nullptr) {
        return result;
    }
    for (const RuntimeData& entry :
         reader::requireArray(*tracks, "particle.tracks")) {
        const RuntimeData::Map& map =
            reader::requireMap(entry, "particle.track");
        const Reader archive(map, "particle");
        EmitterTrack track;
        archive.optional("name", track.name);
        archive.optional("texture", track.texture);
        archive.optional("enabled", track.enabled);
        track.resident = choice<bool>(archive, "mode",
                                      {{"emission", false}, {"resident", true}},
                                      track.resident);
        archive.optional("colourParameter", track.colourParameter);
        archive.optional("sizeParameter", track.sizeParameter);
        archive.optional("emissionParameter", track.emissionParameter);
        if (const auto* input = reader::findValue(map, "subEmitter")) {
            const auto& trigger =
                reader::requireMap(*input, "particle.subEmitter");
            using Event = ludork::runtime::graphics::EmitterSubEmitter::Event;
            auto& child = track.subEmitter.emplace();
            child.sourceTrack = Reader(trigger, "particle.subEmitter")
                                    .required<std::string>("sourceTrack");
            reader::requireValue(trigger, "event", "particle.subEmitter");
            const Reader subEmitter(trigger, "particle");
            child.event = choice<Event>(
                subEmitter, "event",
                {{"birth", Event::Birth}, {"death", Event::Death}},
                child.event);
            subEmitter.optional("count", child.count);
        }
        track.world = choice<bool>(
            archive, "space", {{"local", false}, {"world", true}}, track.world);
        using Blend = EmitterTrack::BlendMode;
        using Alignment = EmitterTrack::Alignment;
        using Frame = EmitterTrack::FrameMode;
        using Colour = EmitterTrack::ColourMode;
        track.blend = choice<Blend>(archive, "blend",
                                    {{"alpha", Blend::Alpha},
                                     {"add", Blend::Add},
                                     {"premultiplied", Blend::Premultiplied},
                                     {"multiply", Blend::Multiply},
                                     {"screen", Blend::Screen}},
                                    track.blend);
        archive.optional("sortOrder", track.sortOrder);
        if (const auto* ribbon = reader::findValue(map, "ribbon")) {
            track.ribbon = readRibbon(*ribbon);
        }
        if (const auto* distortion = reader::findValue(map, "distortion")) {
            track.distortion = readDistortion(*distortion);
        }
        track.alignment =
            choice<Alignment>(archive, "alignment",
                              {{"free", Alignment::Free},
                               {"velocityX", Alignment::VelocityX},
                               {"velocityY", Alignment::VelocityY}},
                              track.alignment);
        archive.optional("stretchFactor", track.stretchFactor);
        archive.optional("maxStretch", track.maxStretch);
        track.frameMode = choice<Frame>(
            archive, "frameMode",
            {{"rate", Frame::Rate}, {"lifetime", Frame::Lifetime}},
            track.frameMode);
        archive.optional("frameBlend", track.frameBlend);
        track.colourMode =
            choice<Colour>(archive, "colourMode",
                           {{"channels", Colour::Channels},
                            {"gradient", Colour::Gradient},
                            {"randomGradient", Colour::RandomGradient}},
                           track.colourMode);
        track.scaleMode = choice<EmitterTrack::ScaleMode>(
            archive, "scaleMode",
            {{"hierarchy", EmitterTrack::ScaleMode::Hierarchy},
             {"local", EmitterTrack::ScaleMode::Local},
             {"shape", EmitterTrack::ScaleMode::Shape}},
            track.scaleMode);
        track.shape = choice<EmitterTrack::Shape>(
            archive, "shape",
            {{"point", EmitterTrack::Shape::Point},
             {"line", EmitterTrack::Shape::Line},
             {"rectangle", EmitterTrack::Shape::Rectangle},
             {"disk", EmitterTrack::Shape::Disk},
             {"ring", EmitterTrack::Shape::Ring}},
            track.shape);
        archive.optional("loop", track.loop);
        archive.optional("prewarm", track.prewarm);
        archive.optional("capacity", track.capacity);
        track.count =
            archive.valueOr("count", std::min(track.count, track.capacity));
        archive.optional("delay", track.delay);
        archive.optional("duration", track.duration);
        archive.optional("rate", track.rate);
        archive.optional("distanceRate", track.distanceRate);
        readVector(archive, "extent", track.extent);
        archive.optional("radius", track.radius);
        archive.optional("innerRadius", track.innerRadius);
        archive.optional("direction", track.direction);
        archive.optional("spread", track.spread);
        readVector(archive, "lifetime", track.lifetime);
        readVector(archive, "speed", track.speed);
        readVector(archive, "sizeMin", track.sizeMin);
        readVector(archive, "sizeMax", track.sizeMax);
        readVector(archive, "rotation", track.rotation);
        readVector(archive, "angularVelocity", track.angularVelocity);
        readColour(archive, "colourMin", track.colourMin);
        readColour(archive, "colourMax", track.colourMax);
        readVector(archive, "gravity", track.gravity);
        archive.optional("radialAcceleration", track.radialAcceleration);
        archive.optional("tangentialAcceleration",
                         track.tangentialAcceleration);
        archive.optional("damping", track.damping);
        if (const auto* fields = reader::findValue(map, "forceFields")) {
            for (const auto& field :
                 reader::requireArray(*fields, "particle.forceFields")) {
                track.forceFields.push_back(readForceField(field));
            }
        }
        std::array<float, 4> rect;
        if (readVector(archive, "textureRect", rect)) {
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
        }
        archive.optional("columns", track.columns);
        archive.optional("rows", track.rows);
        archive.optional("frameCount", track.frameCount);
        archive.optional("frameRate", track.frameRate);
        archive.optional("randomStartFrame", track.randomStartFrame);
        archive.optional("frameLoop", track.frameLoop);
        readVector(archive, "offset", track.offset);
        archive.optional("rotationOffset", track.rotationOffset);
        readVector(archive, "scale", track.scale);
        if (const RuntimeData* curves = reader::findValue(map, "curves")) {
            const auto& values = reader::requireMap(*curves, "particle.curves");
            readCurves(values, track);
        }
        if (const RuntimeData* bursts = reader::findValue(map, "bursts")) {
            for (const RuntimeData& value :
                 reader::requireArray(*bursts, "particle.bursts")) {
                const auto& item = reader::requireMap(value, "particle.burst");
                const Reader burstFields(item, "particle");
                ludork::runtime::graphics::EmitterBurst burst;
                burstFields.optional("time", burst.time);
                burstFields.optional("count", burst.count);
                burstFields.optional("cycles", burst.cycles);
                burstFields.optional("interval", burst.interval);
                track.bursts.push_back(burst);
            }
        }
        result.tracks.push_back(std::move(track));
    }
    return result;
}
}  // namespace ludork::engine::emitters

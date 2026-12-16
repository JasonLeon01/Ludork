#pragma once

#include <LudorkRuntimeBinding/Annotations.hpp>
#include <RuntimeApi.hpp>
#include <SFML/System/Vector2.hpp>
#include <string>

namespace ludork::runtime::graphics {

BIND_CLASS(copyable = true, table_init = true, metadata = false)
struct LUDORK_RUNTIME_API EmitterForceField {
    BIND_ENUM(name = "EmitterForceFieldType")
    enum class Type : int {
        Attraction = 0,
        Vortex = 1,
        Noise = 2,
        Curl = 3,
        Sine = 4
    };

    BIND_ENUM(name = "EmitterTargetSpace")
    enum class TargetSpace : int {
        Emitter = 0,
        World = 1
    };

    BIND_PROPERTY()
    Type type = Type::Attraction;

    BIND_PROPERTY()
    bool enabled = true;

    BIND_PROPERTY()
    sf::Vector2f centre;

    BIND_PROPERTY()
    TargetSpace targetSpace = TargetSpace::Emitter;

    BIND_PROPERTY()
    std::string targetParameter;

    BIND_PROPERTY()
    float strength = 0;

    BIND_PROPERTY()
    float radius = 0;

    BIND_PROPERTY()
    float falloff = 1;

    BIND_PROPERTY()
    float noiseScale = 64;

    BIND_PROPERTY()
    float noiseSpeed = 1;

    BIND_PROPERTY()
    float direction = 0;

    BIND_PROPERTY()
    float amplitude = 0;

    BIND_PROPERTY()
    float frequency = 1;

    BIND_PROPERTY()
    float phase = 0;

    BIND_PROPERTY()
    bool randomPhase = false;
};

}  // namespace ludork::runtime::graphics

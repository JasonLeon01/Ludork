#pragma once

#include <LudorkRuntimeBinding/Annotations.hpp>
#include <RuntimeApi.hpp>
#include <SFML/System/Vector2.hpp>
#include <string>

namespace ludork::runtime::graphics {

BIND_CLASS(copyable = true, table_init = true, metadata = false)
struct LUDORK_RUNTIME_API EmitterDistortion {
    BIND_ENUM(name = "EmitterDistortionType")
    enum class Type : int {
        Directional = 0,
        Radial = 1,
        Noise = 2,
        Texture = 3
    };

    BIND_PROPERTY()
    bool enabled = false;

    BIND_PROPERTY()
    Type type = Type::Directional;

    BIND_PROPERTY()
    float strength = 4;

    BIND_PROPERTY()
    sf::Vector2f axisScale{1, 1};

    BIND_PROPERTY()
    bool followRotation = true;

    BIND_PROPERTY()
    bool distortionOnly = false;

    BIND_PROPERTY()
    std::string strengthParameter;

    BIND_PROPERTY()
    std::string texture;

    BIND_PROPERTY()
    float noiseScale = 2;

    BIND_PROPERTY()
    float noiseSpeed = 1;
};

}  // namespace ludork::runtime::graphics

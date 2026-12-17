#pragma once

#include <LudorkRuntimeBinding/Annotations.hpp>
#include <RuntimeApi.hpp>
#include <Runtime/Graphics/EmitterBurst.hpp>
#include <Runtime/Graphics/EmitterDistortion.hpp>
#include <Runtime/Graphics/EmitterForceField.hpp>
#include <Runtime/Graphics/EmitterRibbon.hpp>
#include <Runtime/Graphics/EmitterSubEmitter.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace ludork::runtime::graphics {

BIND_CLASS(copyable = true, table_init = true, metadata = false)
struct LUDORK_RUNTIME_API EmitterTrackParameters {
    static constexpr std::size_t MaximumForceFields = 8;
    static constexpr std::size_t MaximumNoiseFields = 2;

    BIND_ENUM(name = "EmitterBlendMode")
    enum class BlendMode : int {
        Alpha = 0,
        Add = 1,
        Premultiplied = 2,
        Multiply = 3,
        Screen = 4
    };

    BIND_ENUM(name = "EmitterAlignment")
    enum class Alignment : int {
        Free = 0,
        VelocityX = 1,
        VelocityY = 2
    };

    BIND_ENUM(name = "EmitterFrameMode")
    enum class FrameMode : int {
        Rate = 0,
        Lifetime = 1
    };

    BIND_ENUM(name = "EmitterColourMode")
    enum class ColourMode : int {
        Channels = 0,
        Gradient = 1,
        RandomGradient = 2
    };

    BIND_ENUM(name = "EmitterScaleMode")
    enum class ScaleMode : int {
        Hierarchy = 0,
        Local = 1,
        Shape = 2
    };

    BIND_ENUM(name = "EmitterShape")
    enum class Shape : int {
        Point = 0,
        Line = 1,
        Rectangle = 2,
        Disk = 3,
        Ring = 4
    };

    BIND_PROPERTY()
    std::string name = "Track";

    BIND_PROPERTY()
    std::string texture;

    BIND_PROPERTY()
    bool enabled = true;

    BIND_PROPERTY()
    bool resident = false;

    BIND_PROPERTY()
    std::optional<EmitterSubEmitter> subEmitter;

    BIND_PROPERTY()
    std::optional<EmitterRibbon> ribbon;

    BIND_PROPERTY()
    std::optional<EmitterDistortion> distortion;

    BIND_PROPERTY()
    std::string colourParameter;

    BIND_PROPERTY()
    std::string sizeParameter;

    BIND_PROPERTY()
    std::string emissionParameter;

    BIND_PROPERTY()
    bool loop = true;

    BIND_PROPERTY()
    bool prewarm = false;

    BIND_PROPERTY()
    bool world = false;

    BIND_PROPERTY()
    BlendMode blend = BlendMode::Alpha;

    BIND_PROPERTY()
    int sortOrder = 0;

    BIND_PROPERTY()
    Alignment alignment = Alignment::Free;

    BIND_PROPERTY()
    float stretchFactor = 0;

    BIND_PROPERTY()
    float maxStretch = 0;

    BIND_PROPERTY()
    ColourMode colourMode = ColourMode::Channels;

    BIND_PROPERTY()
    ScaleMode scaleMode = ScaleMode::Hierarchy;

    BIND_PROPERTY()
    int capacity = 1024;

    BIND_PROPERTY()
    int count = 32;

    BIND_PROPERTY()
    float delay = 0;

    BIND_PROPERTY()
    float duration = 2;

    BIND_PROPERTY()
    float rate = 30;

    BIND_PROPERTY()
    float distanceRate = 0;

    BIND_PROPERTY()
    std::vector<EmitterBurst> bursts;

    BIND_PROPERTY()
    Shape shape = Shape::Point;

    BIND_PROPERTY()
    sf::Vector2f extent{32, 32};

    BIND_PROPERTY()
    float radius = 16;

    BIND_PROPERTY()
    float innerRadius = 8;

    BIND_PROPERTY()
    float direction = -90;

    BIND_PROPERTY()
    float spread = 30;

    BIND_PROPERTY()
    sf::Vector2f lifetime{1, 2};

    BIND_PROPERTY()
    sf::Vector2f speed{20, 40};

    BIND_PROPERTY()
    sf::Vector2f sizeMin{8, 8};

    BIND_PROPERTY()
    sf::Vector2f sizeMax{16, 16};

    BIND_PROPERTY()
    sf::Vector2f rotation{0, 360};

    BIND_PROPERTY()
    sf::Vector2f angularVelocity{0, 0};

    BIND_PROPERTY()
    std::array<float, 4> colourMin{1, 1, 1, 1};

    BIND_PROPERTY()
    std::array<float, 4> colourMax{1, 1, 1, 1};

    BIND_PROPERTY()
    sf::Vector2f gravity{0, 0};

    BIND_PROPERTY()
    float radialAcceleration = 0;

    BIND_PROPERTY()
    float tangentialAcceleration = 0;

    BIND_PROPERTY()
    float damping = 0;

    BIND_PROPERTY()
    std::vector<EmitterForceField> forceFields;

    BIND_PROPERTY()
    sf::IntRect textureRect;

    BIND_PROPERTY()
    int columns = 1;

    BIND_PROPERTY()
    int rows = 1;

    BIND_PROPERTY()
    int frameCount = 1;

    BIND_PROPERTY()
    float frameRate = 0;

    BIND_PROPERTY()
    FrameMode frameMode = FrameMode::Rate;

    BIND_PROPERTY()
    bool frameBlend = false;

    BIND_PROPERTY()
    bool randomStartFrame = false;

    BIND_PROPERTY()
    bool frameLoop = true;

    BIND_PROPERTY()
    sf::Vector2f offset;

    BIND_PROPERTY()
    float rotationOffset = 0;

    BIND_PROPERTY()
    sf::Vector2f scale{1, 1};
};

}  // namespace ludork::runtime::graphics

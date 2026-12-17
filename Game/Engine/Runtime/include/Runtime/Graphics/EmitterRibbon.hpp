#pragma once

#include <LudorkRuntimeBinding/Annotations.hpp>
#include <RuntimeApi.hpp>
#include <array>

namespace ludork::runtime::graphics {

BIND_CLASS(copyable = true, table_init = true, metadata = false)
struct LUDORK_RUNTIME_API EmitterRibbon {
    static constexpr int MinimumPoints = 2;
    static constexpr int MaximumPoints = 4096;

    BIND_ENUM(name = "EmitterRibbonType")
    enum class Type : int {
        Arc = 0,
        Trail = 1
    };

    BIND_ENUM(name = "EmitterRibbonUvMode")
    enum class UvMode : int {
        Stretch = 0,
        Repeat = 1
    };

    BIND_PROPERTY()
    Type type = Type::Arc;

    BIND_PROPERTY()
    UvMode uvMode = UvMode::Stretch;

    BIND_PROPERTY()
    int maxPoints = 64;

    BIND_PROPERTY()
    float radius = 32;

    BIND_PROPERTY()
    float startAngle = -65;

    BIND_PROPERTY()
    float endAngle = 65;

    BIND_PROPERTY()
    float width = 12;

    BIND_PROPERTY()
    float tailTime = .12f;

    BIND_PROPERTY()
    float softness = .2f;

    BIND_PROPERTY()
    float distortionWidth = 1;

    BIND_PROPERTY()
    float minDistance = 2;

    BIND_PROPERTY()
    float maxInterval = .05f;

    BIND_PROPERTY()
    float breakDistance = 128;

    BIND_PROPERTY()
    float repeatLength = 32;

    BIND_PROPERTY()
    std::array<float, 4> innerColour{1, 1, 1, 1};

    BIND_PROPERTY()
    std::array<float, 4> outerColour{1, 1, 1, 1};
};

}  // namespace ludork::runtime::graphics

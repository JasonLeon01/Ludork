#pragma once

#include <Emitters/EmitterCurves.hpp>
#include <array>

namespace ludork::engine::emitters {

struct EmitterCurveChannel {
    const char* name;
    Curve::CurveData EmitterCurves::* value;
};

struct EmitterColourChannel {
    const char* name;
    Curve::CurveData EmitterCurves::* value;
    const char* maximumName;
    std::optional<Curve::CurveData> EmitterCurves::* maximum;
};

inline constexpr std::array<EmitterCurveChannel, 4> transformChannels{{
    {"speed", &EmitterCurves::speed},
    {"sizeX", &EmitterCurves::sizeX},
    {"sizeY", &EmitterCurves::sizeY},
    {"rotation", &EmitterCurves::rotation},
}};

inline constexpr std::array<EmitterColourChannel, 4> colourChannels{{
    {"red", &EmitterCurves::red, "redMax", &EmitterCurves::redMax},
    {"green", &EmitterCurves::green, "greenMax", &EmitterCurves::greenMax},
    {"blue", &EmitterCurves::blue, "blueMax", &EmitterCurves::blueMax},
    {"alpha", &EmitterCurves::alpha, "alphaMax", &EmitterCurves::alphaMax},
}};

}  // namespace ludork::engine::emitters

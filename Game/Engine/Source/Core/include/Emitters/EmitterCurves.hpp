#pragma once

#include <Curve.hpp>
#include <EngineRuntimeApi.hpp>
#include <Vector4CurveData.hpp>
#include <optional>

BIND_CLASS(copyable = true, table_init = true, metadata = false)
struct LUDORK_ENGINE_API EmitterCurves {
    EmitterCurves();

    BIND_PROPERTY()
    Curve::CurveData speed;

    BIND_PROPERTY()
    Curve::CurveData sizeX;

    BIND_PROPERTY()
    Curve::CurveData sizeY;

    BIND_PROPERTY()
    Curve::CurveData rotation;

    BIND_PROPERTY()
    Curve::CurveData red;

    BIND_PROPERTY()
    Curve::CurveData green;

    BIND_PROPERTY()
    Curve::CurveData blue;

    BIND_PROPERTY()
    Curve::CurveData alpha;

    BIND_PROPERTY()
    std::optional<Curve::CurveData> redMax;

    BIND_PROPERTY()
    std::optional<Curve::CurveData> greenMax;

    BIND_PROPERTY()
    std::optional<Curve::CurveData> blueMax;

    BIND_PROPERTY()
    std::optional<Curve::CurveData> alphaMax;

    BIND_PROPERTY()
    Vector4CurveData gradient;

    BIND_PROPERTY()
    Vector4CurveData gradientMin;

    BIND_PROPERTY()
    Vector4CurveData gradientMax;

    BIND_PROPERTY()
    Curve::CurveData drag;

    BIND_PROPERTY()
    Curve::CurveData width;

    BIND_PROPERTY()
    Curve::CurveData progress;

    BIND_PROPERTY()
    Curve::CurveData distortion;
};

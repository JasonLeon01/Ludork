#pragma once

#include <Runtime/Graphics/EmitterTrackParameters.hpp>
#include <Runtime/Graphics/GpuEmitterCurveLayout.hpp>
#include <array>
#include <vector>

namespace ludork::runtime::graphics {

struct GpuEmitterConfiguration {
    struct Track : EmitterTrackParameters {
        bool hasDrag = false;
        bool randomColour = false;
        std::array<float, emitter_curve_layout::SampleValueCount>
            curveSamples{};
    };
    int simulationRate = 60;
    int seed = 1;
    std::vector<Track> tracks;
};

}  // namespace ludork::runtime::graphics

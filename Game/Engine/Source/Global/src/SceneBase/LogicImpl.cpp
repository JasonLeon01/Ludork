#include <SceneTiming.hpp>
#include "LogicImpl.hpp"

#include <algorithm>

namespace ludork::global::scene_base_impl {

double durationMilliseconds(std::chrono::steady_clock::duration duration) {
    return std::chrono::duration<double, std::milli>(duration).count();
}

float fixedStepForFrameRate(int frameRate) {
    return 1.0f / static_cast<float>(frameRate == 0
                                         ? scene_timing::DefaultLogicFrameRate
                                         : std::max(1, frameRate));
}

}  // namespace ludork::global::scene_base_impl

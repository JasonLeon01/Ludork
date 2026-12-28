#include <SceneTiming.hpp>
#include "LogicImpl.hpp"

#include <algorithm>

namespace ludork::global::scene_base_impl {

float fixedStepForFrameRate(int frameRate) {
    return 1.0f / static_cast<float>(frameRate == 0
                                         ? scene_timing::DefaultLogicFrameRate
                                         : std::max(1, frameRate));
}

}  // namespace ludork::global::scene_base_impl

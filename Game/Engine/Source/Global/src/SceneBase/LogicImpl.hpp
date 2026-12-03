#pragma once

#include <chrono>

namespace ludork::global::scene_base_impl {

double durationMilliseconds(std::chrono::steady_clock::duration duration);
float fixedStepForFrameRate(int frameRate);

}  // namespace ludork::global::scene_base_impl

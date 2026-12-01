#pragma once

#include <SFML/Config.hpp>
#include <chrono>

#if defined(SFML_SYSTEM_ANDROID) || defined(SFML_SYSTEM_HARMONY) || \
    defined(SFML_SYSTEM_IOS)
#define LUDORK_SCENE_LOGIC_ON_GAME_THREAD
#elif !defined(__EMSCRIPTEN__)
#define LUDORK_SCENE_LOGIC_WORKER
#endif

namespace ludork::global::scene_timing {

inline constexpr int DefaultLogicFrameRate = 60;
inline constexpr std::chrono::milliseconds MainWaitInterval{1};

}  // namespace ludork::global::scene_timing

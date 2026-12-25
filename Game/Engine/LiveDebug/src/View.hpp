#pragma once

#include "LuaValue.hpp"

namespace ludork::live_debug {
struct View {
    LuaValue gameMap, tilemap, player, region;
    int x{}, y{}, width{}, height{};
};
}  // namespace ludork::live_debug

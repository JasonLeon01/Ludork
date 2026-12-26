#pragma once

#include <LuaGlue/LuaGlue.hpp>

namespace ludork::standard::asyncio {

inline constexpr char TaskMarker[] = "__asyncioTask";

void initialize(lua_glue::StateView lua);
lua_glue::Table createTask(lua_State* state, bool required);
bool cancelTask(lua_State* state, lua_glue::Table& task);
int pushActiveTask(lua_State* state);
void update(lua_glue::StateView lua);
void excludePausedTime(double seconds) noexcept;
void shutdown(lua_glue::StateView lua) noexcept;

}  // namespace ludork::standard::asyncio

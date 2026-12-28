#pragma once

struct lua_State;

namespace ludork::standard::runtime {

void updateEditorBridge(lua_State* state);
void shutdownEditorBridge() noexcept;

}  // namespace ludork::standard::runtime

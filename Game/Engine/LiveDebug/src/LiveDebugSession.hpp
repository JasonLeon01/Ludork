#pragma once

#include "BlueprintDebugger.hpp"
#include "Snapshot.hpp"
#include "Tiles.hpp"
#include "View.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace ludork::live_debug {
class LiveDebugSession {
public:
    explicit LiveDebugSession(lua_State* state);
    ~LiveDebugSession();
    LuaValue handle(const LuaValue& request);
    bool waitingForStartup() const noexcept;
    void disconnect() noexcept;

private:
    View currentView();
    LuaValue response(std::string_view error = {}) const;
    LuaValue poll(const LuaValue& request, const View& view,
                  std::string_view action);
    lua_State* state_;
    Snapshot snapshot_;
    BlueprintDebugger debugger_;
    Tiles tiles_;
    LuaValue mapRef_;
    bool enabled_{};
    std::uint64_t generation_{};
    std::string context_{"0"};
    std::string mapKey_;
    std::string status_{"no_scene"};
};
}  // namespace ludork::live_debug

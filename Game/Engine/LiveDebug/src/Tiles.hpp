#pragma once

#include "LuaValue.hpp"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace ludork::live_debug {

struct View;

class Tiles {
public:
    explicit Tiles(lua_State* state);
    ~Tiles();
    Tiles(const Tiles&) = delete;
    Tiles& operator=(const Tiles&) = delete;

    LuaValue owner() const;
    void reset();
    void bind(const LuaValue& owner);
    std::pair<bool, LuaValue> collect(const View& view, bool forceFullMap);

private:
    static int notify(lua_State* state);
    void onTerrainChanged(lua_State* state);
    void detach();

    LuaValue ownerRef_;
    LuaValue subscription_;
    Tiles** listener_{};
    LuaValue layers_;
    LuaValue published_;
    LuaValue pending_;
    std::size_t pendingCount_{};
    std::vector<std::pair<std::string, bool>> layout_;
    int width_{};
    int height_{};
    bool needsFullMap_{true};
};

}  // namespace ludork::live_debug

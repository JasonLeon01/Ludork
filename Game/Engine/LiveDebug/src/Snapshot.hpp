#pragma once

#include "LuaValue.hpp"

#include <cstdint>
#include <string>

namespace ludork::live_debug {

struct View;

class Snapshot {
public:
    explicit Snapshot(lua_State* state);
    LuaValue actors(const View& view, const LuaValue& spriteRevisions);
    LuaValue map(const View& view, const LuaValue& actors) const;
    LuaValue findActor(const std::string& id, const View& view) const;
    LuaValue actorId(const LuaValue& actor);
    LuaValue lookup(const std::string& id) const;

private:
    LuaValue actorIds_;
    LuaValue actorsById_;
    LuaValue instanceSnapshots_;
    std::uint64_t nextActorId_{};
};

}  // namespace ludork::live_debug

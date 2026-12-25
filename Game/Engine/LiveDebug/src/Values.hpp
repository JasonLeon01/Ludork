#pragma once

#include "LuaValue.hpp"

#include <string>

namespace ludork::live_debug {

LuaValue readValues(const LuaValue& actor, const std::string& actorId);
void writeValue(const LuaValue& actor, const LuaValue& name,
                const LuaValue& value);

}  // namespace ludork::live_debug

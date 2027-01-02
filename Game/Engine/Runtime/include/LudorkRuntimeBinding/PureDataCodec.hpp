#pragma once

#include <JsonRuntimeProtocol.hpp>
#include <LuaError.hpp>
#include <LuaGlue/LuaGlue.hpp>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
}

#include <LudorkRuntimeBinding/ValueCodec.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <unordered_set>

namespace ludork::runtime::binding {

inline bool isPureDataNull(const lua_glue::Object& value) {
    if (isNil(value)) {
        return true;
    }
    lua_glue::StateView lua(value.lua_state());
    const lua_glue::Object sentinel = lua.registry().raw_get<lua_glue::Object>(
        ludork::standard::json_runtime::protocol::JSON_NULL_KEY);
    if (isNil(sentinel)) {
        return false;
    }
    auto pushedValue = lua_glue::PushGuard(value);
    auto pushedSentinel = lua_glue::PushGuard(sentinel);
    return lua_rawequal(value.lua_state(), pushedValue.index(),
                        pushedSentinel.index()) != 0;
}

template <typename Data>
Data readPureDataValueImpl(const lua_glue::Object& value,
                           std::unordered_set<const void*>& active) {
    if (isPureDataNull(value)) {
        return {};
    }
    switch (value.get_type()) {
        case lua_glue::Type::Boolean:
            return Data(value.as<bool>());
        case lua_glue::Type::Number: {
            auto pushed = lua_glue::PushGuard(value);
            if (lua_isinteger(value.lua_state(), pushed.index())) {
                return Data(static_cast<std::int64_t>(
                    lua_tointeger(value.lua_state(), pushed.index())));
            }
            const double number = value.as<double>();
            if (!std::isfinite(number)) {
                throw std::invalid_argument(
                    "Pure data requires finite numbers");
            }
            return Data(number);
        }
        case lua_glue::Type::String:
            return Data(value.as<std::string>());
        case lua_glue::Type::Table:
            break;
        default:
            throw std::invalid_argument(
                "Pure data cannot contain objects or functions");
    }
    auto pushed = lua_glue::PushGuard(value);
    lua_State* state = value.lua_state();
    const int tableIndex = pushed.index();
    bool jsonArray = false;
    if (lua_getmetatable(state, tableIndex)) {
        lua_glue::StateView lua(state);
        const lua_glue::Object metatable =
            lua_glue::Read<lua_glue::Object>(state, -1);
        lua_pop(state, 1);
        for (const char* key : {ludork::standard::json_runtime::protocol::
                                    JSON_ARRAY_METATABLE_KEY,
                                ludork::standard::json_runtime::protocol::
                                    JSON_EMPTY_ARRAY_METATABLE_KEY}) {
            const lua_glue::Object known =
                lua.registry().raw_get<lua_glue::Object>(key);
            auto pushedMetatable = lua_glue::PushGuard(metatable);
            auto pushedKnown = lua_glue::PushGuard(known);
            if (!isNil(known) && lua_rawequal(state, pushedMetatable.index(),
                                              pushedKnown.index())) {
                jsonArray = true;
            }
        }
        if (!jsonArray) {
            throw std::invalid_argument(
                "Pure data cannot contain object metatables");
        }
    }
    const void* identity = lua_topointer(state, tableIndex);
    if (!active.insert(identity).second) {
        throw std::invalid_argument("Pure data cannot contain cycles");
    }
    try {
        const lua_glue::Table table = value.as<lua_glue::Table>();
        const lua_glue::Object explicitLength =
            table.raw_get<lua_glue::Object>("n");
        bool hasOtherStringKey = false;
        for (const auto& entry : table) {
            if (entry.first.get_type() == lua_glue::Type::String &&
                entry.first.as<std::string>() != "n") {
                hasOtherStringKey = true;
            }
        }
        const bool hasLength = !isNil(explicitLength) && !hasOtherStringKey;
        std::size_t length = table.size();
        if (hasLength) {
            if (!explicitLength.is<std::size_t>()) {
                throw std::invalid_argument(
                    "Pure data array n must be a non-negative integer");
            }
            length = explicitLength.as<std::size_t>();
        }
        bool array = jsonArray || hasLength || length != 0;
        std::size_t count = 0;
        for (const auto& entry : table) {
            if (hasLength && entry.first.is<std::string>() &&
                entry.first.as<std::string>() == "n") {
                continue;
            }
            std::int64_t index = 0;
            if (!luaIntegerValue(entry.first, index) || index <= 0 ||
                static_cast<std::uint64_t>(index) > length) {
                array = false;
            }
            ++count;
        }
        if (((hasLength || jsonArray) && !array) ||
            (jsonArray && !hasLength && count != length)) {
            throw std::invalid_argument("Pure data array has an invalid key");
        }
        if (array && (hasLength || count == length)) {
            typename Data::Array result;
            result.reserve(length);
            for (std::size_t index = 1; index <= length; ++index) {
                result.push_back(readPureDataValueImpl<Data>(
                    table.raw_get<lua_glue::Object>(index), active));
            }
            active.erase(identity);
            return Data(std::move(result));
        }
        typename Data::Map result;
        for (const auto& entry : table) {
            if (entry.first.get_type() != lua_glue::Type::String) {
                throw std::invalid_argument(
                    "Pure data maps require string keys");
            }
            result.emplace(entry.first.as<std::string>(),
                           readPureDataValueImpl<Data>(entry.second, active));
        }
        active.erase(identity);
        return Data(std::move(result));
    } catch (...) {
        active.erase(identity);
        throw;
    }
}

template <typename Data>
Data readPureDataValue(const lua_glue::Object& value) {
    std::unordered_set<const void*> active;
    return readPureDataValueImpl<Data>(value, active);
}

template <typename Data>
bool canReadPureDataValue(const lua_glue::Object& value) {
    try {
        static_cast<void>(readPureDataValue<Data>(value));
        return true;
    } catch (const std::invalid_argument&) {
        return false;
    }
}

// The entire source tree is owned by the caller of the protected Lua
// function. Nested values therefore need no temporary registry references.
template <typename Data>
void pushPureDataValue(lua_State* state, const Data& value) {
    if (value.isNil()) {
        lua_pushnil(state);
    } else if (const auto* flag = value.template getIf<bool>()) {
        lua_pushboolean(state, *flag);
    } else if (const auto* integer = value.template getIf<std::int64_t>()) {
        lua_pushinteger(state, static_cast<lua_Integer>(*integer));
    } else if (const auto* number = value.template getIf<double>()) {
        lua_pushnumber(state, static_cast<lua_Number>(*number));
    } else if (const auto* text = value.template getIf<std::string>()) {
        lua_pushlstring(state, text->data(), text->size());
    } else if (const auto* items =
                   value.template getIf<typename Data::Array>()) {
        luaL_checkstack(state, 4, "Pure data array stack cannot grow");
        if (items->size() >
            static_cast<std::size_t>(std::numeric_limits<int>::max())) {
            throw std::length_error("Pure data array size overflow");
        }
        lua_createtable(state, static_cast<int>(items->size()), 1);
        lua_pushinteger(state, static_cast<lua_Integer>(items->size()));
        lua_setfield(state, -2, "n");
        lua_Integer index = 1;
        for (const auto& item : *items) {
            pushPureDataValue(state, item);
            lua_rawseti(state, -2, index++);
        }
    } else if (const auto* fields =
                   value.template getIf<typename Data::Map>()) {
        luaL_checkstack(state, 4, "Pure data map stack cannot grow");
        if (fields->size() >
            static_cast<std::size_t>(std::numeric_limits<int>::max())) {
            throw std::length_error("Pure data map size overflow");
        }
        lua_createtable(state, 0, static_cast<int>(fields->size()));
        for (const auto& [name, item] : *fields) {
            lua_pushlstring(state, name.data(), name.size());
            if (item.isNil()) {
                lua_pushstring(
                    state,
                    ludork::standard::json_runtime::protocol::JSON_NULL_KEY);
                if (lua_rawget(state, LUA_REGISTRYINDEX) == LUA_TNIL) {
                    throw std::runtime_error(
                        "JSON null sentinel is unavailable");
                }
            } else {
                pushPureDataValue(state, item);
            }
            lua_rawset(state, -3);
        }
    } else {
        throw std::invalid_argument("Unknown pure data value");
    }
}

template <typename Data>
lua_glue::Object writePureDataValue(lua_glue::StateView lua,
                                    const Data& value) {
    lua_State* state = lua.lua_state();
    lua_glue::detail::AccessScope execution(state);
    if (!execution.active() || !lua_checkstack(state, 4)) {
        throw std::runtime_error(
            "Pure data conversion requires an active Lua stack");
    }
    const lua_glue::StackGuard stack(state);
    lua_pushcfunction(state, [](lua_State* inner) {
        return ludork::standard::protectedLuaCallback(inner, [inner]() {
            pushPureDataValue(
                inner, *static_cast<const Data*>(lua_touserdata(inner, 1)));
            return 1;
        });
    });
    lua_pushlightuserdata(state, const_cast<Data*>(&value));
    lua_glue::ProtectedStackCall(state, 1, 1);
    return lua_glue::Object(state, -1);
}

}  // namespace ludork::runtime::binding

#pragma once

extern "C" {
#include <lua.h>
#include <lauxlib.h>
}

#include <concepts>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ludork::live_debug {

class LuaValue {
public:
    LuaValue() = default;
    LuaValue(const LuaValue& other);
    LuaValue(LuaValue&& other) noexcept;
    LuaValue& operator=(LuaValue other) noexcept;
    ~LuaValue();

    static LuaValue fromStack(lua_State* state, int index);
    static LuaValue fromThread(lua_State* state, int index, lua_State* main);
    static LuaValue table(lua_State* state);
    static LuaValue weakTable(lua_State* state, const char* mode);
    static LuaValue global(lua_State* state, std::string_view name);
    static LuaValue module(lua_State* state, std::string_view name);
    void push(lua_State* target) const;

    template <class T>
    static LuaValue of(lua_State* state, const T& value) {
        put(state, value);
        return take(state);
    }

    lua_State* state() const {
        return state_;
    }
    int type() const;
    bool isNil() const {
        return ref_ == LUA_REFNIL;
    }
    bool isInteger() const;
    bool truthy() const;
    bool boolean() const;
    bool operator==(const LuaValue& other) const;
    lua_Integer integer() const;
    lua_Number number() const;
    std::string string() const;
    std::string toString() const;
    std::size_t size() const;
    std::vector<std::pair<LuaValue, LuaValue>> entries(
        std::size_t limit = SIZE_MAX) const;
    std::vector<LuaValue> items() const;

    template <class K>
    LuaValue get(const K& key) const {
        return invoke(
            [](lua_State* state) {
                lua_gettable(state, 1);
                return 1;
            },
            *this, key);
    }
    template <class K>
    LuaValue rawGet(const K& key) const {
        return invoke(
            [](lua_State* state) {
                luaL_checktype(state, 1, LUA_TTABLE);
                lua_rawget(state, 1);
                return 1;
            },
            *this, key);
    }
    template <class K, class T>
    void set(const K& key, const T& value) const {
        invoke(
            [](lua_State* state) {
                lua_settable(state, 1);
                return 0;
            },
            *this, key, value);
    }
    template <class... Args>
    LuaValue call(const Args&... args) const {
        return invoke(*this, args...);
    }
    template <class... Args>
    LuaValue method(std::string_view name, const Args&... args) const {
        return get(name).call(*this, args...);
    }

private:
    void push() const {
        push(state_);
    }
    static LuaValue take(lua_State* state);
    static void checkCall(lua_State* state, int args, int results);
    static void put(lua_State* state, const LuaValue& v) {
        v.push(state);
    }
    static void put(lua_State* state, std::nullptr_t) {
        lua_pushnil(state);
    }
    static void put(lua_State* state, bool v) {
        lua_pushboolean(state, v);
    }
    static void put(lua_State* state, const char* v) {
        lua_pushstring(state, v);
    }
    static void put(lua_State* state, std::string_view v) {
        lua_pushlstring(state, v.data(), v.size());
    }
    static void put(lua_State* state, lua_CFunction v) {
        lua_pushcfunction(state, v);
    }
    template <std::integral T>
    static void put(lua_State* state, T v) {
        lua_pushinteger(state, static_cast<lua_Integer>(v));
    }
    template <std::floating_point T>
    static void put(lua_State* state, T v) {
        lua_pushnumber(state, v);
    }

    template <class F, class... Args>
    LuaValue invoke(const F& function, const Args&... args) const {
        if (!state_) {
            throw std::logic_error("Missing Lua state");
        }
        if constexpr (std::same_as<F, LuaValue>) {
            function.push(state_);
        } else {
            lua_pushcfunction(state_, function);
        }
        (put(state_, args), ...);
        checkCall(state_, sizeof...(Args), 1);
        return take(state_);
    }

    lua_State* state_{};
    int ref_{LUA_REFNIL};
};
}  // namespace ludork::live_debug

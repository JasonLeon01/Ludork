#include "Bindings.hpp"
#include "Runtime/Asyncio.hpp"

#include <AsyncOperationProtocol.hpp>
#include <LuaError.hpp>
#include <LuaGlue/LuaGlue.hpp>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
}

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace ludork::standard::binding {

namespace {

template <bool Required>
int createTask(lua_State* state) {
    return protectedLuaCallback(state, [&]() -> int {
        luaL_checktype(state, 1, LUA_TFUNCTION);
        asyncio::createTask(state, Required).push(state);
        return 1;
    });
}

int cancelTask(lua_State* state) {
    const int result = protectedLuaCallback(state, [&]() -> int {
        if (lua_type(state, 1) != LUA_TTABLE) {
            throw std::invalid_argument(
                "asyncio.cancel_task expects an asyncio task");
        }
        lua_glue::Table task = lua_glue::Read<lua_glue::Table>(state, 1);
        const lua_glue::Object marker =
            task.raw_get<lua_glue::Object>(asyncio::TaskMarker);
        if (!marker.is<bool>() || !marker.as<bool>()) {
            throw std::invalid_argument(
                "asyncio.cancel_task expects an asyncio task");
        }
        lua_pushboolean(state, asyncio::cancelTask(state, task));
        return 1;
    });
    const int active = asyncio::pushActiveTask(state);
    if (active != 0) {
        lua_getfield(state, active, "cancelled");
        const bool cancelled = lua_toboolean(state, -1) != 0;
        lua_pop(state, 2);
        if (cancelled) {
            return lua_yield(state, 0);
        }
    }
    return result;
}

int sleepTask(lua_State* state) {
    const double duration = std::max(0.0, luaL_checknumber(state, 1));
    if (lua_isyieldable(state) == 0 || asyncio::pushActiveTask(state) == 0) {
        return luaL_error(state,
                          "asyncio.sleep must be called from an asyncio task");
    }
    lua_pushnumber(state, duration);
    return lua_yield(state, 1);
}

int awaitResult(lua_State*, int, lua_KContext) {
    return 1;
}

int awaitOperation(lua_State* state) {
    if (lua_isyieldable(state) == 0) {
        return luaL_error(state,
                          "asyncio.await must be called from an asyncio task");
    }
    lua_settop(state, 1);
    const int task = asyncio::pushActiveTask(state);
    if (task == 0) {
        return luaL_error(state,
                          "asyncio.await must be called from an asyncio task");
    }
    lua_getfield(state, 1, "getStatus");
    lua_pushvalue(state, 1);
    lua_call(state, 1, 1);
    const char* status = lua_tostring(state, -1);
    if (status == nullptr) {
        return luaL_error(state,
                          "asyncio.await operation status must be a string");
    }
    if (std::strcmp(status, asyncio::operation_status::Completed) == 0) {
        lua_getfield(state, 1, "getResult");
        lua_pushvalue(state, 1);
        lua_call(state, 1, 1);
        return 1;
    }
    if (std::strcmp(status, asyncio::operation_status::Cancelled) == 0) {
        lua_pushboolean(state, true);
        lua_setfield(state, task, "cancelled");
        return lua_yield(state, 0);
    }
    if (std::strcmp(status, asyncio::operation_status::Pending) != 0) {
        return luaL_error(state,
                          "asyncio.await received an invalid operation status");
    }
    lua_pushvalue(state, 1);
    lua_setfield(state, task, "waiting");
    return lua_yieldk(state, 0, 0, awaitResult);
}

}  // namespace

void registerAsyncio(lua_glue::StateView lua) {
    asyncio::initialize(lua);
    lua_glue::Table module = lua.create_table();
    module.set_function("create_task", createTask<false>);
    module.set_function("create_required_task", createTask<true>);
    module.set_function("cancel_task", cancelTask);
    module.set_function("sleep", sleepTask);
    module.set_function("await", awaitOperation);
    lua["asyncio"] = std::move(module);
}

}  // namespace ludork::standard::binding

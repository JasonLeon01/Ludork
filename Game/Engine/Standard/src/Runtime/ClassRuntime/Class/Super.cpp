#include <LuaError.hpp>
#include "Class/ClassRuntimeInternals.hpp"
#include <ClassRuntimeProtocol.hpp>

#include "Detail/Hierarchy.hpp"
#include "Detail/LuaSupport.hpp"
#include "Detail/RuntimeState.hpp"
#include "Detail/TypeQueries.hpp"
#include "Instance/InstanceRuntime.hpp"
#include "Native/NativeRuntime.hpp"

#include <LuaGlue/LuaGlue.hpp>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
}

#include <cstddef>
#include <stdexcept>

namespace ludork::standard::class_runtime::detail {

namespace {

int rawField(lua_State* state, int table, const char* name) {
    table = lua_absindex(state, table);
    lua_pushstring(state, name);
    return lua_rawget(state, table);
}

int rawKey(lua_State* state, int key) {
    lua_pushvalue(state, key);
    return lua_rawget(state, -2);
}

void pushBoundSuperMethod(lua_State* state, int method, int receiver) {
    if (lua_rawgeti(state, 1, 4) != LUA_TTABLE) {
        lua_pop(state, 1);
        lua_newtable(state);
        lua_pushvalue(state, -1);
        lua_rawseti(state, 1, 4);
    }
    const int cache = lua_gettop(state);
    if (rawKey(state, 2) == LUA_TTABLE) {
        const int entry = lua_gettop(state);
        lua_rawgeti(state, entry, 1);
        lua_rawgeti(state, entry, 2);
        if (lua_rawequal(state, method, -2) &&
            lua_rawequal(state, receiver, -1) &&
            lua_rawgeti(state, entry, 3) == LUA_TFUNCTION) {
            return;
        }
    }
    lua_settop(state, cache);
    pushBoundMethod(state, method, receiver);
    const int wrapper = lua_gettop(state);
    lua_pushvalue(state, 2);
    lua_createtable(state, 3, 0);
    lua_pushvalue(state, method);
    lua_rawseti(state, -2, 1);
    lua_pushvalue(state, receiver);
    lua_rawseti(state, -2, 2);
    lua_pushvalue(state, wrapper);
    lua_rawseti(state, -2, 3);
    lua_rawset(state, cache);
}

int superProxyIndex(lua_State* state) {
    return ludork::standard::protectedLuaCallback(state, [state]() -> int {
        luaL_checkstack(state, 22, "Super lookup stack cannot grow");
        luaL_checktype(state, 1, LUA_TTABLE);
        luaL_checkany(state, 2);
        lua_rawgeti(state, 1, 1);
        const int self = lua_gettop(state);
        const lua_Integer start = lua_rawgeti(state, 1, 3) == LUA_TNUMBER
                                      ? lua_tointeger(state, -1)
                                      : 0;
        lua_pop(state, 1);
        if (start < 1 || lua_rawgeti(state, 1, 2) != LUA_TTABLE) {
            return luaL_error(state, "Invalid super proxy");
        }
        pushClassLookupMro(state, -1);
        const int mro = lua_gettop(state);
        const auto count = static_cast<lua_Integer>(lua_rawlen(state, mro));
        // Recheck the live order before reusing a bound function. Updating a
        // member already present in the class can bypass __newindex.
        for (lua_Integer index = start; index < count; ++index) {
            lua_settop(state, mro);
            if (lua_rawgeti(state, mro, index + 1) != LUA_TTABLE) {
                continue;
            }
            const int type = lua_gettop(state);
            if (rawField(state, type, protocol::CLASS_GETTERS_FIELD) ==
                    LUA_TTABLE &&
                rawKey(state, 2) == LUA_TFUNCTION) {
                lua_pushvalue(state, self);
                lua_call(state, 1, 1);
                return 1;
            }
            lua_settop(state, type);
            const bool native =
                !isClass(state, type) && lua_getmetatable(state, type) &&
                rawField(state, -1, protocol::CLASS_TYPE_FIELD) == LUA_TTABLE;
            const int info = lua_gettop(state);
            if (!native ||
                rawField(state, type, CLASS_BASE_METHODS_FIELD) != LUA_TTABLE ||
                rawKey(state, 2) == LUA_TNIL) {
                lua_settop(state, info);
                lua_pushvalue(state, 2);
                if (lua_rawget(state, type) == LUA_TNIL) {
                    if (!native) {
                        continue;
                    }
                    lua_pop(state, 1);
                    rawMember(lua_glue::StateView(state),
                              lua_glue::Table(state, type),
                              lua_glue::Object(state, 2))
                        .push(state);
                }
            }
            if (lua_isnil(state, -1)) {
                continue;
            }
            if (!lua_isfunction(state, -1)) {
                return 1;
            }
            const int method = lua_gettop(state);
            int receiver = self;
            if (native) {
                rawField(state, type, NATIVE_INITIALIZER_FIELD);
                const bool initializer = lua_rawequal(state, method, -1);
                lua_pop(state, 1);
                if (!initializer && lua_type(state, self) == LUA_TUSERDATA) {
                    if (lua_getiuservalue(state, self, 1) == LUA_TTABLE &&
                        rawField(state, -1, protocol::NATIVE_OBJECTS_FIELD) ==
                            LUA_TTABLE &&
                        rawField(state, info, "name") == LUA_TSTRING &&
                        lua_rawget(state, -2) == LUA_TUSERDATA) {
                        receiver = lua_gettop(state);
                    } else {
                        lua_settop(state, method);
                        ensureDefaultNativeObject(lua_glue::StateView(state),
                                                  lua_glue::Object(state, self),
                                                  lua_glue::Table(state, type))
                            .push(state);
                        if (lua_type(state, -1) == LUA_TUSERDATA) {
                            receiver = lua_gettop(state);
                        }
                    }
                }
            }
            pushBoundSuperMethod(state, method, receiver);
            return 1;
        }
        lua_pushnil(state);
        return 1;
    });
}

void pushWeakTable(lua_State* state, const char* mode) {
    lua_newtable(state);
    lua_createtable(state, 0, 1);
    lua_pushstring(state, mode);
    lua_setfield(state, -2, "__mode");
    lua_setmetatable(state, -2);
}

int pushSuperProxy(lua_State* state) {
    luaL_checkstack(state, 15, "Super proxy stack cannot grow");
    constexpr int current = 1, self = 2;
    if (lua_type(state, self) != LUA_TUSERDATA ||
        lua_getiuservalue(state, self, 1) != LUA_TTABLE ||
        rawField(state, -1, CLASS_FIELD) != LUA_TTABLE) {
        lua_settop(state, 2);
        actualClassOf(lua_glue::StateView(state), lua_glue::Object(state, self))
            .push(state);
        if (!lua_istable(state, -1)) {
            throw std::invalid_argument("super() requires a class instance");
        }
    }
    const int type = lua_gettop(state);
    pushClassLookupMro(state, type);
    const int mro = lua_gettop(state);
    if (rawField(state, LUA_REGISTRYINDEX, SUPER_PROXY_CACHE_KEY) !=
        LUA_TTABLE) {
        lua_pop(state, 1);
        pushWeakTable(state, "k");
        lua_pushstring(state, SUPER_PROXY_CACHE_KEY);
        lua_pushvalue(state, -2);
        lua_rawset(state, LUA_REGISTRYINDEX);
    }
    const int cache = lua_gettop(state);
    if (rawKey(state, self) != LUA_TTABLE) {
        lua_pop(state, 1);
        pushWeakTable(state, "v");
        lua_pushvalue(state, self);
        lua_pushvalue(state, -2);
        lua_rawset(state, cache);
    }
    const int instances = lua_gettop(state);
    if (rawKey(state, current) == LUA_TTABLE) {
        const int proxy = lua_gettop(state);
        if (lua_rawgeti(state, proxy, 1) != LUA_TNIL &&
            lua_rawequal(state, -1, self) &&
            lua_rawgeti(state, proxy, 2) == LUA_TTABLE &&
            lua_rawequal(state, -1, type) &&
            lua_rawgeti(state, proxy, 3) == LUA_TNUMBER &&
            lua_isinteger(state, -1) &&
            lua_rawgeti(state, mro, lua_tointeger(state, -1)) == LUA_TTABLE &&
            lua_rawequal(state, -1, current)) {
            lua_settop(state, proxy);
            return 1;
        }
    }
    lua_settop(state, instances);
    const auto count = static_cast<lua_Integer>(lua_rawlen(state, mro));
    for (lua_Integer index = 1; index <= count; ++index) {
        lua_rawgeti(state, mro, index);
        const bool match = lua_rawequal(state, -1, current);
        lua_pop(state, 1);
        if (!match) {
            continue;
        }
        lua_createtable(state, 4, 0);
        const int proxy = lua_gettop(state);
        lua_pushvalue(state, self);
        lua_rawseti(state, proxy, 1);
        lua_pushvalue(state, type);
        lua_rawseti(state, proxy, 2);
        lua_pushinteger(state, index);
        lua_rawseti(state, proxy, 3);
        if (rawField(state, LUA_REGISTRYINDEX, SUPER_PROXY_METATABLE_KEY) !=
            LUA_TTABLE) {
            lua_pop(state, 1);
            lua_createtable(state, 0, 1);
            lua_pushcfunction(state, superProxyIndex);
            lua_setfield(state, -2, "__index");
            lua_pushstring(state, SUPER_PROXY_METATABLE_KEY);
            lua_pushvalue(state, -2);
            lua_rawset(state, LUA_REGISTRYINDEX);
        }
        lua_setmetatable(state, proxy);
        lua_pushvalue(state, current);
        lua_pushvalue(state, proxy);
        lua_rawset(state, instances);
        return 1;
    }
    throw std::invalid_argument(
        "super() current class is not in the instance MRO");
}

bool inferSuperContext(lua_State* state, lua_glue::Table& currentClass,
                       lua_glue::Object& self) {
    lua_Debug record{};
    if (lua_getstack(state, 1, &record) == 0 ||
        lua_getinfo(state, "f", &record) == 0) {
        return false;
    }
    lua_glue::StateView lua(state);
    const lua_glue::Object caller = lua_glue::Read<lua_glue::Object>(state, -1);
    lua_pop(state, 1);
    const lua_glue::Object rawOwner = registryTable(lua, METHOD_OWNERS_KEY, "k")
                                          .raw_get<lua_glue::Object>(caller);
    if (!rawOwner.is<lua_glue::Table>()) {
        return false;
    }
    currentClass = rawOwner.as<lua_glue::Table>();
    if (lua_getlocal(state, &record, 1) == nullptr) {
        return false;
    }
    self = lua_glue::Read<lua_glue::Object>(state, -1);
    lua_pop(state, 1);
    return true;
}

}  // namespace

int superFunction(lua_State* state) {
    return ludork::standard::protectedLuaCallback(state, [&]() -> int {
        lua_glue::StateView lua(state);
        const int argumentCount = lua_gettop(state);
        if (argumentCount == 2) {
            if (!lua_istable(state, 1)) {
                throw std::invalid_argument(
                    "super() first argument must be a class");
            }
            return pushSuperProxy(state);
        }
        if (argumentCount != 0 && argumentCount != 1) {
            throw std::invalid_argument(
                "super() expects zero, one, or two arguments");
        }
        luaL_checkstack(state, 8, "Super inference stack cannot grow");
        {
            lua_glue::Table currentClass = lua.create_table();
            lua_glue::Object inferredSelf = nilObject(lua);
            if (!inferSuperContext(state, currentClass, inferredSelf)) {
                throw std::invalid_argument(
                    "super() could not determine the defining class");
            }
            currentClass.push(state);
            if (argumentCount == 1) {
                lua_insert(state, 1);
            } else {
                inferredSelf.push(state);
            }
        }
        return pushSuperProxy(state);
    });
}

}  // namespace ludork::standard::class_runtime::detail

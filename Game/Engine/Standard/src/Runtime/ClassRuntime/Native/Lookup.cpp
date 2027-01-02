#include "Native/NativeRuntime.hpp"
#include "Detail/RuntimeState.hpp"

#include "Detail/Hierarchy.hpp"
#include "Detail/LuaSupport.hpp"

#include <ClassRuntimeProtocol.hpp>
#include <LuaGlue/LuaGlue.hpp>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
}

namespace ludork::standard::class_runtime::detail {

lua_glue::Object nativeObjectForType(lua_glue::StateView lua,
                                     const lua_glue::Table& fields,
                                     const lua_glue::Table& nativeType) {
    const lua_glue::Object rawObjects =
        fields.raw_get<lua_glue::Object>(protocol::NATIVE_OBJECTS_FIELD);
    if (!rawObjects.is<lua_glue::Table>()) {
        return nilObject(lua);
    }
    return rawObjects.as<lua_glue::Table>().raw_get<lua_glue::Object>(
        nativeTypeName(lua, nativeType));
}

namespace {

int pushInstanceCache(lua_State* state, int fields, const char* name) {
    lua_pushstring(state, name);
    if (lua_rawget(state, fields) != LUA_TTABLE) {
        lua_pop(state, 1);
        lua_createtable(state, 0, 8);
        lua_pushstring(state, name);
        lua_pushvalue(state, -2);
        lua_rawset(state, fields);
    }
    return lua_gettop(state);
}

}  // namespace

void pushCachedNativeMethod(lua_State* state, int fields, int key, int method,
                            int nativeObject, int nativeType,
                            bool objectMember) {
    luaL_checkstack(state, 6, "Native method cache stack cannot grow");
    fields = lua_absindex(state, fields);
    key = lua_absindex(state, key);
    method = lua_absindex(state, method);
    nativeObject = lua_absindex(state, nativeObject);
    nativeType = lua_absindex(state, nativeType);
    const int cache =
        pushInstanceCache(state, fields, NATIVE_METHOD_CACHE_FIELD);
    lua_pushvalue(state, key);
    if (lua_rawget(state, cache) == LUA_TTABLE &&
        lua_rawgeti(state, cache + 1, 1) == LUA_TFUNCTION &&
        lua_rawequal(state, method, -1) &&
        lua_rawgeti(state, cache + 1, 2) == LUA_TUSERDATA &&
        lua_rawequal(state, nativeObject, -1) &&
        lua_rawgeti(state, cache + 1, 3) == LUA_TFUNCTION) {
        lua_copy(state, -1, cache);
        lua_settop(state, cache);
        return;
    }
    lua_settop(state, cache);
    pushWrappedNativeMethod(state, method, nativeObject);
    const int wrapper = lua_gettop(state);
    lua_pushvalue(state, key);
    lua_createtable(state, 5, 0);
    lua_pushvalue(state, method);
    lua_rawseti(state, -2, 1);
    lua_pushvalue(state, nativeObject);
    lua_rawseti(state, -2, 2);
    lua_pushvalue(state, wrapper);
    lua_rawseti(state, -2, 3);
    lua_pushvalue(state, nativeType);
    lua_rawseti(state, -2, 4);
    lua_pushboolean(state, objectMember);
    lua_rawseti(state, -2, 5);
    lua_rawset(state, cache);
    lua_remove(state, cache);
}

lua_glue::Object findCachedNativeMethod(lua_glue::StateView lua,
                                        lua_glue::Table fields,
                                        const lua_glue::Object& key) {
    const lua_glue::Object rawCache =
        fields.raw_get<lua_glue::Object>(NATIVE_METHOD_CACHE_FIELD);
    if (!rawCache.is<lua_glue::Table>()) {
        return nilObject(lua);
    }
    lua_glue::Table cache = rawCache.as<lua_glue::Table>();
    const lua_glue::Object rawEntry = cache.raw_get<lua_glue::Object>(key);
    if (!rawEntry.is<lua_glue::Table>()) {
        return nilObject(lua);
    }
    const lua_glue::Table entry = rawEntry.as<lua_glue::Table>();
    const lua_glue::Object method = entry.raw_get<lua_glue::Object>(1);
    const lua_glue::Object nativeObject = entry.raw_get<lua_glue::Object>(2);
    const lua_glue::Object wrapper = entry.raw_get<lua_glue::Object>(3);
    const lua_glue::Object rawNativeType = entry.raw_get<lua_glue::Object>(4);
    const lua_glue::Object rawObjectMember = entry.raw_get<lua_glue::Object>(5);
    if (!method.is<lua_glue::Function>() ||
        (nativeObject.get_type() != lua_glue::Type::Userdata) ||
        !wrapper.is<lua_glue::Function>() ||
        !rawNativeType.is<lua_glue::Table>() || !rawObjectMember.is<bool>()) {
        cache.raw_set(key, lua_glue::nil);
        return nilObject(lua);
    }
    lua_glue::Object current = nilObject(lua);
    if (rawObjectMember.as<bool>()) {
        current = protectedIndex(lua, nativeObject, key);
    } else {
        current = rawMember(lua, rawNativeType.as<lua_glue::Table>(), key);
    }
    if (current.is<lua_glue::Function>() && objectsRawEqual(current, method)) {
        return wrapper;
    }
    cache.raw_set(key, lua_glue::nil);
    return nilObject(lua);
}

void cacheFastIndex(lua_State* state, int fields, int classTable, int key,
                    FastIndexKind kind, int route) {
    luaL_checkstack(state, 5, "Instance lookup cache stack cannot grow");
    fields = lua_absindex(state, fields);
    classTable = lua_absindex(state, classTable);
    key = lua_absindex(state, key);
    route = lua_absindex(state, route);
    const int cache = pushInstanceCache(state, fields, FAST_INDEX_CACHE_FIELD);
    lua_pushvalue(state, key);
    lua_createtable(state, 3, 0);
    lua_pushinteger(state, static_cast<lua_Integer>(kind));
    lua_rawseti(state, -2, 1);
    lua_pushvalue(state, route);
    lua_rawseti(state, -2, 2);
    lua_pushstring(state, LOOKUP_VERSION_FIELD);
    lua_rawget(state, classTable);
    if (!lua_isinteger(state, -1)) {
        lua_pop(state, 1);
        lua_pushinteger(state, 0);
    }
    lua_rawseti(state, -2, 3);
    lua_rawset(state, cache);
    lua_pop(state, 1);
}

bool cacheFastClassOwner(lua_State* state, int fields, int classTable, int key,
                         const char* category, FastIndexKind kind) {
    luaL_checkstack(state, 8, "Class lookup cache stack cannot grow");
    fields = lua_absindex(state, fields);
    classTable = lua_absindex(state, classTable);
    key = lua_absindex(state, key);
    pushClassLookupOwners(state, classTable, category);
    lua_pushvalue(state, key);
    const bool found = lua_rawget(state, -2) == LUA_TTABLE;
    if (found) {
        cacheFastIndex(state, fields, classTable, key, kind, -1);
    }
    lua_pop(state, 2);
    return found;
}

}  // namespace ludork::standard::class_runtime::detail

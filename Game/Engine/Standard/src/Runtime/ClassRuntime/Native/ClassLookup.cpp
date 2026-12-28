#include "Native/NativeRuntime.hpp"

#include "Detail/Hierarchy.hpp"
#include "Detail/LuaSupport.hpp"
#include "Detail/RuntimeState.hpp"
#include "Detail/TypedFields.hpp"

#include <ClassRuntimeProtocol.hpp>
#include <LuaError.hpp>
#include <LuaGlue/LuaGlue.hpp>

extern "C" {
#include <lua.h>
}

#include <stdexcept>

namespace ludork::standard::class_runtime::detail {

namespace {

// Properties have already been checked. Only unwrap our own live __index.
bool pushFallbackIndex(lua_State* state, int metatable) {
    lua_pushliteral(state, "__index");
    if (lua_rawget(state, metatable) != LUA_TFUNCTION) {
        return false;
    }
    lua_pushstring(state, NATIVE_CLASS_GUARD_FIELD);
    lua_rawget(state, metatable);
    const bool guarded = lua_rawequal(state, -1, -2);
    lua_pop(state, 1);
    if (!guarded) {
        return true;
    }
    lua_pushstring(state, NATIVE_CLASS_INDEX_FIELD);
    const int original = lua_rawget(state, metatable);
    return original == LUA_TFUNCTION || original == LUA_TTABLE;
}

int fallbackIndexThunk(lua_State* state) {
    if (!lua_getmetatable(state, 1)) {
        return 0;
    }
    return pushFallbackIndex(state, lua_gettop(state)) ? 1 : 0;
}

int readFallbackTable(lua_State* state) {
    lua_gettable(state, 1);
    return 1;
}

bool pushFallbackResult(lua_State* state, int type, int key) {
    if (lua_istable(state, -1)) {
        lua_pushcfunction(state, readFallbackTable);
        lua_insert(state, -2);
    } else {
        lua_pushvalue(state, type);
    }
    lua_pushvalue(state, key);
    // A failed optional index lookup is a miss.
    return ludork::standard::protectedLuaCall(state, 2, 1) == LUA_OK &&
           !lua_isnil(state, -1);
}

bool pushPresentMember(lua_State* state, int ownerIndex, int keyIndex) {
    lua_pushvalue(state, keyIndex);
    lua_rawget(state, ownerIndex);
    if (lua_isnil(state, -1) && !isClass(state, ownerIndex)) {
        lua_pop(state, 1);
        rawMember(lua_glue::StateView(state),
                  lua_glue::Table(state, ownerIndex),
                  lua_glue::Object(state, keyIndex))
            .push(state);
    }
    return !lua_isnil(state, -1) ||
           hasExplicitNilField(state, ownerIndex, keyIndex);
}

}  // namespace

lua_glue::Object rawMember(lua_glue::StateView lua, const lua_glue::Table& type,
                           const lua_glue::Object& key) {
    lua_glue::Object result = type.raw_get<lua_glue::Object>(key);
    if ((result.valid() && result.get_type() != lua_glue::Type::Nil) ||
        isClass(type) || nativeClassProperty(lua, type, key, result)) {
        return result.valid() ? result : nilObject(lua);
    }
    lua_State* state = lua.lua_state();
    lua_glue::detail::AccessScope execution(state);
    if (!execution.active() || !lua_checkstack(state, 5)) {
        throw std::runtime_error(
            "Native member lookup requires an active Lua stack");
    }
    const lua_glue::StackGuard stack(state);
    type.push(state);
    const int owner = lua_gettop(state);
    key.push(state);
    const int name = lua_gettop(state);
    lua_pushcfunction(state, fallbackIndexThunk);
    lua_pushvalue(state, owner);
    lua_glue::ProtectedStackCall(state, 1, 1);
    if (!lua_isnil(state, -1) && pushFallbackResult(state, owner, name)) {
        return lua_glue::Object(state, -1);
    }
    return nilObject(lua);
}

bool pushUndeclaredNativeMember(lua_State* state, int type, int key) {
    type = lua_absindex(state, type);
    key = lua_absindex(state, key);
    if (!lua_getmetatable(state, type)) {
        return false;
    }
    const int metatable = lua_gettop(state);
    lua_pushstring(state, protocol::CLASS_TYPE_FIELD);
    if (lua_rawget(state, metatable) != LUA_TTABLE) {
        return false;
    }
    lua_pop(state, 1);
    // An earlier fallback may have installed a member on a later base.
    lua_pushvalue(state, key);
    if (lua_rawget(state, type) != LUA_TNIL) {
        return true;
    }
    lua_pop(state, 1);
    return pushFallbackIndex(state, metatable) &&
           pushFallbackResult(state, type, key);
}

void pushClassMember(lua_State* state, int classIndex, int keyIndex,
                     bool includeClass) {
    if (!lua_checkstack(state, 12)) {
        throw std::runtime_error("Class lookup stack cannot grow");
    }
    classIndex = lua_absindex(state, classIndex);
    keyIndex = lua_absindex(state, keyIndex);
    pushClassLookupOwners(state, classIndex,
                          includeClass ? "members" : "baseMembers");
    const int ownersIndex = lua_gettop(state);
    lua_pushvalue(state, keyIndex);
    lua_rawget(state, ownersIndex);
    if (lua_istable(state, -1)) {
        if (pushPresentMember(state, lua_gettop(state), keyIndex)) {
            lua_replace(state, ownersIndex);
            lua_settop(state, ownersIndex);
            return;
        }
        lua_pushvalue(state, keyIndex);
        lua_pushnil(state);
        lua_rawset(state, ownersIndex);
    }
    lua_settop(state, ownersIndex);
    pushClassLookupMro(state, classIndex);
    const int mroIndex = lua_gettop(state);
    for (lua_Integer index = includeClass ? 1 : 2;
         index <= static_cast<lua_Integer>(lua_rawlen(state, mroIndex));
         ++index) {
        lua_geti(state, mroIndex, index);
        const int ownerIndex = lua_gettop(state);
        if (lua_istable(state, ownerIndex) &&
            pushPresentMember(state, ownerIndex, keyIndex)) {
            lua_pushvalue(state, keyIndex);
            lua_pushvalue(state, ownerIndex);
            lua_rawset(state, ownersIndex);
            lua_replace(state, ownersIndex);
            lua_settop(state, ownersIndex);
            return;
        }
        lua_settop(state, mroIndex);
    }
    lua_settop(state, ownersIndex - 1);
    lua_pushnil(state);
}

}  // namespace ludork::standard::class_runtime::detail

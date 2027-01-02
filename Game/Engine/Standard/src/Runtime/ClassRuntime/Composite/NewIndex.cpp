#include <LuaError.hpp>
#include "Composite/CompositeRuntime.hpp"

#include "Detail/Hierarchy.hpp"
#include "Detail/RuntimeState.hpp"
#include "Detail/TypedFields.hpp"
#include "Native/NativeRuntime.hpp"

#include <ClassRuntimeProtocol.hpp>
#include <LuaGlue/LuaGlue.hpp>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
}

#include <stdexcept>

namespace ludork::standard::class_runtime::detail {

namespace {

// No native assignment or dirty replay is needed for a plain Lua field,
// even when the object's native base is still being constructed.
bool canWritePlainField(lua_State* state, int fields) {
    if (lua_type(state, 2) != LUA_TSTRING) {
        return false;
    }
    lua_pushstring(state, CLASS_FIELD);
    if (lua_rawget(state, fields) != LUA_TTABLE) {
        return false;
    }
    pushClassLookupMro(state, -1);
    const int mro = lua_gettop(state);
    const auto count = static_cast<lua_Integer>(lua_rawlen(state, mro));
    for (lua_Integer i = 1; i <= count; ++i) {
        lua_settop(state, mro);
        if (lua_rawgeti(state, mro, i) != LUA_TTABLE) {
            return false;
        }
        if (!isClass(state, -1)) {
            if (nativeDefinitionType(state, -1, 2) != LUA_TNIL) {
                return false;
            }
            continue;
        }
        lua_pushstring(state, protocol::CLASS_SETTERS_FIELD);
        if (lua_rawget(state, -2) == LUA_TTABLE) {
            lua_pushvalue(state, 2);
            if (lua_rawget(state, -2) != LUA_TNIL) {
                return false;
            }
        }
    }
    return true;
}

// A monitored field can run a getter before the write. Keep its old value
// alive outside this protected Lua frame until the callbacks have run.
int assignField(lua_State* state) {
    return ludork::standard::protectedLuaCallback(state, [state]() {
        luaL_checkstack(state, 16, "Composite assignment stack cannot grow");
        constexpr int target = 1, key = 2, value = 3, fields = 4;
        lua_pushstring(state, CLASS_FIELD);
        if (lua_rawget(state, fields) == LUA_TTABLE) {
            const int type = lua_gettop(state);
            pushClassSetter(state, type, key);
            if (lua_isfunction(state, -1)) {
                lua_pushvalue(state, target);
                lua_pushvalue(state, value);
                lua_call(state, 2, 0);
                clearExplicitNilField(state, target, key);
                cacheFastClassOwner(state, fields, type, key,
                                    protocol::CLASS_GETTERS_FIELD,
                                    FastIndexKind::Getter);
                return 0;
            }
            lua_pop(state, 1);
            if (setNativeMember(state, fields, type, key, value)) {
                clearExplicitNilField(state, target, key);
                return 0;
            }
        }
        lua_pushvalue(state, key);
        lua_pushvalue(state, value);
        lua_rawset(state, fields);
        clearExplicitNilField(state, target, key);
        return 0;
    });
}

void assignMonitored(lua_State* state, int fields, int entryIndex) {
    if (lua_isnil(state, 3)) {
        throw std::invalid_argument("Monitored fields cannot be assigned nil");
    }
    lua_glue::StateView lua(state);
    const lua_glue::Table entry(state, entryIndex);
    const lua_glue::Object value(state, 3);
    lua_glue::Object oldValue = compositeIndexSlow(
        lua_glue::Object(state, 1), lua_glue::Object(state, 2), state);
    if (!oldValue.valid() || oldValue.get_type() == lua_glue::Type::Nil) {
        oldValue = entry.raw_get<lua_glue::Object>("missing");
    }
    lua_pushcfunction(state, assignField);
    lua_pushvalue(state, 1);
    lua_pushvalue(state, 2);
    lua_pushvalue(state, 3);
    lua_pushvalue(state, fields);
    lua_glue::ProtectedStackCall(state, 4, 0);
    invokeMonitorCallbacks(lua, entry, oldValue, value);
}

}  // namespace

int compositeNewIndex(lua_State* state) {
    return ludork::standard::protectedLuaCallback(state, [&]() -> int {
        luaL_checkstack(state, 20, "Composite write stack cannot grow");
        luaL_checktype(state, 1, LUA_TUSERDATA);
        lua_settop(state, 3);
        if (lua_getiuservalue(state, 1, 1) != LUA_TTABLE) {
            lua_pop(state, 1);
            lua_newtable(state);
            lua_pushvalue(state, -1);
            lua_setiuservalue(state, 1, 1);
        }
        const int fieldsIndex = lua_absindex(state, -1);

        lua_getfield(state, fieldsIndex, NATIVE_CONSTRUCTION_FAILED_FIELD);
        const bool failed = lua_toboolean(state, -1) != 0;
        lua_pop(state, 1);
        if (failed) {
            throw std::invalid_argument("Class instance construction failed");
        }

        // Monitored writes need per-subscription dispatch and validation.
        lua_getfield(state, fieldsIndex, "__monitorCallbacks");
        if (lua_istable(state, -1)) {
            lua_pushvalue(state, 2);
            lua_rawget(state, -2);
            if (lua_istable(state, -1)) {
                assignMonitored(state, fieldsIndex, lua_gettop(state));
                return 0;
            }
            lua_pop(state, 1);
        }
        lua_pop(state, 1);

        lua_getfield(state, fieldsIndex, FAST_INDEX_CACHE_FIELD);
        if (lua_istable(state, -1)) {
            const int cacheIndex = lua_absindex(state, -1);
            lua_pushvalue(state, 2);
            lua_rawget(state, cacheIndex);
            if (lua_istable(state, -1)) {
                const int entryIndex = lua_absindex(state, -1);
                lua_getfield(state, fieldsIndex, CLASS_FIELD);
                lua_Integer currentVersion = 0;
                if (lua_istable(state, -1)) {
                    lua_getfield(state, -1, LOOKUP_VERSION_FIELD);
                    currentVersion =
                        lua_isinteger(state, -1) ? lua_tointeger(state, -1) : 0;
                    lua_pop(state, 1);
                }
                lua_pop(state, 1);
                lua_rawgeti(state, entryIndex, 3);
                const lua_Integer cachedVersion =
                    lua_isinteger(state, -1) ? lua_tointeger(state, -1) : -1;
                lua_pop(state, 1);
                if (currentVersion == cachedVersion) {
                    lua_rawgeti(state, entryIndex, 1);
                    const FastIndexKind kind = static_cast<FastIndexKind>(
                        lua_isinteger(state, -1) ? lua_tointeger(state, -1)
                                                 : 0);
                    lua_pop(state, 1);
                    if (kind == FastIndexKind::NativeMember) {
                        // Skip during initialisation (needs dirty
                        // tracking)
                        lua_getfield(state, fieldsIndex,
                                     NATIVE_INITIALIZING_FIELD);
                        const bool initializing = lua_toboolean(state, -1) != 0;
                        lua_pop(state, 1);
                        if (!initializing) {
                            lua_getfield(state, fieldsIndex,
                                         protocol::NATIVE_OBJECTS_FIELD);
                            if (lua_istable(state, -1)) {
                                const int objectsIdx = lua_absindex(state, -1);
                                lua_rawgeti(state, entryIndex, 2);
                                lua_rawget(state, objectsIdx);
                                if (lua_isuserdata(state, -1)) {
                                    lua_pushvalue(state, 2);
                                    lua_pushvalue(state, 3);
                                    lua_settable(state, -3);
                                    clearExplicitNilField(state, 1, 2);
                                    lua_settop(state, 0);
                                    return 0;
                                }
                                lua_pop(state, 1);
                            }
                            lua_pop(state, 1);
                        }
                        invalidateFastIndexEntry(state, cacheIndex);
                    } else if (kind == FastIndexKind::Getter) {
                        lua_rawgeti(state, entryIndex, 2);
                        if (lua_istable(state, -1)) {
                            lua_getfield(state, -1,
                                         protocol::CLASS_SETTERS_FIELD);
                            if (lua_istable(state, -1)) {
                                lua_pushvalue(state, 2);
                                lua_rawget(state, -2);
                                if (lua_isfunction(state, -1)) {
                                    lua_pushvalue(state, 1);
                                    lua_pushvalue(state, 3);
                                    if (ludork::standard::protectedLuaCall(
                                            state, 2, 0) != LUA_OK) {
                                        throw std::runtime_error(
                                            ludork::standard::luaErrorMessage(
                                                state, -1));
                                    }
                                    clearExplicitNilField(state, 1, 2);
                                    lua_settop(state, 0);
                                    return 0;
                                }
                                lua_pop(state, 1);
                            }
                            lua_pop(state, 1);
                        }
                        lua_pop(state, 1);
                    }
                } else {
                    invalidateFastIndexEntry(state, cacheIndex);
                }
            }
            lua_pop(state, 1);
        }
        lua_settop(state, fieldsIndex);
        if (canWritePlainField(state, fieldsIndex)) {
            lua_pushvalue(state, 2);
            lua_pushvalue(state, 3);
            lua_rawset(state, fieldsIndex);
            clearExplicitNilField(state, 1, 2);
            return 0;
        }
        lua_settop(state, fieldsIndex);
        return assignField(state);
    });
}

}  // namespace ludork::standard::class_runtime::detail

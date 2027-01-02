#include "Composite/CompositeRuntime.hpp"

#include "Detail/Hierarchy.hpp"
#include "Detail/RuntimeState.hpp"
#include "Detail/TypedFields.hpp"
#include "Instance/InstanceRuntime.hpp"
#include "Native/NativeRuntime.hpp"

#include <ClassRuntimeProtocol.hpp>
#include <LuaError.hpp>
#include <LuaGlue/LuaGlue.hpp>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
}

#include <cstddef>
#include <stdexcept>
#include <string_view>

namespace ludork::standard::class_runtime::detail {

namespace {

int returnTopValue(lua_State* state) {
    lua_replace(state, 1);
    lua_settop(state, 1);
    return 1;
}

lua_glue::Table createCompositeMetatable(lua_glue::StateView lua,
                                         const char* key, bool finalized) {
    lua_glue::Table registry = lua.registry();
    const lua_glue::Object rawMetatable =
        registry.raw_get<lua_glue::Object>(key);
    if (rawMetatable.is<lua_glue::Table>()) {
        return rawMetatable.as<lua_glue::Table>();
    }
    lua_glue::Table metatable = lua.create_table();
    metatable.raw_set(protocol::COMPOSITE_MARKER_FIELD, true);
    metatable.raw_set("__index", &compositeIndex);
    metatable.raw_set("__newindex", &compositeNewIndex);
    if (finalized) {
        metatable.raw_set("__gc", &classInstanceGc);
    }
    registry.raw_set(key, metatable);
    return metatable;
}

int rawField(lua_State* state, int table, const char* name) {
    table = lua_absindex(state, table);
    lua_pushstring(state, name);
    return lua_rawget(state, table);
}

void pushReceiver(lua_State* state, int fields, int name) {
    if (rawField(state, fields, protocol::NATIVE_OBJECTS_FIELD) == LUA_TTABLE) {
        lua_pushvalue(state, name);
        lua_rawget(state, -2);
        lua_remove(state, -2);
    } else {
        lua_pop(state, 1);
        lua_pushnil(state);
    }
}

void pushMethod(lua_State* state, int fields, int type, int owner, int method,
                int receiver, bool objectMember) {
    if (!objectMember) {
        rawField(state, owner, NATIVE_INITIALIZER_FIELD);
        const bool initializer = lua_rawequal(state, method, -1);
        lua_pop(state, 1);
        if (initializer) {
            receiver = 1;
        } else if (lua_type(state, receiver) != LUA_TUSERDATA) {
            ensureDefaultNativeObject(lua_glue::StateView(state),
                                      lua_glue::Object(state, 1),
                                      lua_glue::Table(state, owner))
                .push(state);
            receiver = lua_gettop(state);
        }
    }
    pushCachedNativeMethod(state, fields, 2, method, receiver, owner,
                           objectMember);
    cacheFastIndex(state, fields, type, 2, FastIndexKind::Value, -1);
}

// Check inherited native members only after the script override search.
// The first dynamic fallback can change the members of subsequent bases.
void pushInheritedMember(lua_State* state, int fields, int type, int mro,
                         bool undeclared) {
    const bool fallback = nativeFallbackMemberEligible(state, 2);
    const auto count = static_cast<lua_Integer>(lua_rawlen(state, mro));
    for (lua_Integer i = 2; i <= count; ++i) {
        lua_settop(state, mro);
        if (lua_rawgeti(state, mro, i) != LUA_TTABLE || isClass(state, -1)) {
            continue;
        }
        const int owner = lua_gettop(state);
        if (undeclared) {
            if (!pushUndeclaredNativeMember(state, owner, 2)) {
                continue;
            }
            if (lua_isfunction(state, -1)) {
                const int member = lua_gettop(state);
                nativeObjectForType(lua_glue::StateView(state),
                                    lua_glue::Table(state, fields),
                                    lua_glue::Table(state, owner))
                    .push(state);
                pushMethod(state, fields, type, owner, member,
                           lua_gettop(state), false);
            }
            return;
        }
        if (!lua_getmetatable(state, owner) ||
            rawField(state, -1, protocol::CLASS_TYPE_FIELD) != LUA_TTABLE) {
            continue;
        }
        const bool declared = lua_type(state, 2) == LUA_TSTRING &&
                              nativeTypeDeclaresProperty(state, owner, 2);
        if (!declared && !fallback) {
            continue;
        }
        if (rawField(state, -1, "name") != LUA_TSTRING) {
            throw std::runtime_error(
                "Native class is missing its qualified type name");
        }
        pushReceiver(state, fields, lua_gettop(state));
        const int receiver = lua_gettop(state);
        int nativeValue = 0;
        const int kind = nativeDefinitionType(state, owner, 2);
        if (lua_type(state, receiver) == LUA_TUSERDATA &&
            (kind == LUA_TFUNCTION || (declared && kind != LUA_TNIL))) {
            lua_pushvalue(state, 2);
            if (lua_gettable(state, receiver) != LUA_TFUNCTION) {
                return;
            }
            nativeValue = lua_gettop(state);
        }
        rawMember(lua_glue::StateView(state), lua_glue::Table(state, owner),
                  lua_glue::Object(state, 2))
            .push(state);
        if (!lua_isnil(state, -1)) {
            if (lua_isfunction(state, -1)) {
                pushMethod(state, fields, type, owner, lua_gettop(state),
                           receiver, false);
            }
            return;
        }
        if (nativeValue) {
            pushMethod(state, fields, type, owner, nativeValue, receiver, true);
            return;
        }
    }
    lua_pushnil(state);
}

void pushResolvedMember(lua_State* state, int fields) {
    luaL_checkstack(state, 24, "Composite lookup stack cannot grow");
    if (rawField(state, fields, CLASS_FIELD) != LUA_TTABLE) {
        lua_pushnil(state);
        return;
    }
    const int type = lua_gettop(state);
    if (lua_type(state, 2) == LUA_TSTRING) {
        std::size_t length = 0;
        const char* key = lua_tolstring(state, 2, &length);
        if (std::string_view(key, length) == "dispose") {
            instanceDisposeMethod(lua_glue::StateView(state),
                                  lua_glue::Table(state, type),
                                  lua_glue::Object(state, 2))
                .push(state);
            if (lua_isfunction(state, -1)) {
                cacheFastIndex(state, fields, type, 2, FastIndexKind::Value,
                               -1);
                return;
            }
            lua_pop(state, 1);
        }
    }
    pushClassGetter(state, type, 2);
    if (lua_isfunction(state, -1)) {
        cacheFastClassOwner(state, fields, type, 2,
                            protocol::CLASS_GETTERS_FIELD,
                            FastIndexKind::Getter);
        lua_pushvalue(state, 1);
        if (ludork::standard::protectedLuaCall(state, 1, 1) != LUA_OK) {
            throw std::runtime_error(
                ludork::standard::luaErrorMessage(state, -1));
        }
        return;
    }
    lua_pop(state, 1);
    pushClassLookupMro(state, type);
    const int mro = lua_gettop(state);
    // Gather the first script owner and first direct native method while
    // checking the full MRO for native properties, which take precedence.
    const bool fallback = nativeFallbackMemberEligible(state, 2);
    const bool stringKey = lua_type(state, 2) == LUA_TSTRING;
    bool undeclared = fallback && stringKey;
    const auto count = static_cast<lua_Integer>(lua_rawlen(state, mro));
    lua_pushnil(state);
    const int script = lua_gettop(state);
    int first = 0;
    int receiver = 0;
    int method = 0;
    for (lua_Integer i = 1; i <= count; ++i) {
        lua_settop(state, method ? method : script);
        if (lua_rawgeti(state, mro, i) != LUA_TTABLE) {
            continue;
        }
        const int owner = lua_gettop(state);
        if (isClass(state, owner)) {
            if (lua_isnil(state, script)) {
                lua_pushvalue(state, 2);
                if (lua_rawget(state, owner) != LUA_TNIL ||
                    hasExplicitNilField(state, owner, 2)) {
                    lua_copy(state, owner, script);
                    undeclared = false;
                }
            }
            continue;
        }
        if (i == 1 || !lua_getmetatable(state, owner) ||
            rawField(state, -1, protocol::CLASS_TYPE_FIELD) != LUA_TTABLE) {
            continue;
        }
        const bool isFirstNative = first == 0;
        if (isFirstNative) {
            first = owner;
        }
        const int kind = nativeDefinitionType(state, owner, 2);
        if (kind == LUA_TNIL) {
            if (undeclared && nativeTypeDeclaresProperty(state, owner, 2)) {
                undeclared = false;
            }
            continue;
        }
        undeclared = false;
        const bool declared =
            stringKey && nativeTypeDeclaresProperty(state, owner, 2);
        if (!declared && (!fallback || kind != LUA_TFUNCTION)) {
            continue;
        }
        if (rawField(state, -1, "name") != LUA_TSTRING) {
            throw std::runtime_error(
                "Native class is missing its qualified type name");
        }
        const int name = lua_gettop(state);
        pushReceiver(state, fields, name);
        if (declared && lua_type(state, -1) != LUA_TUSERDATA) {
            lua_pop(state, 1);
            ensureDefaultNativeObject(lua_glue::StateView(state),
                                      lua_glue::Object(state, 1),
                                      lua_glue::Table(state, owner))
                .push(state);
        }
        if (lua_type(state, -1) != LUA_TUSERDATA) {
            continue;
        }
        const int object = lua_gettop(state);
        lua_pushvalue(state, 2);
        if (lua_gettable(state, object) != LUA_TFUNCTION || declared) {
            cacheFastIndex(state, fields, type, 2, FastIndexKind::NativeMember,
                           name);
            return;
        }
        if (isFirstNative) {
            lua_pushvalue(state, 2);
            if (lua_rawget(state, owner) == LUA_TFUNCTION &&
                lua_rawequal(state, -1, -2)) {
                receiver = object;
                method = lua_gettop(state);
            }
        }
    }
    if (hasExplicitNilField(state, 1, 2)) {
        lua_pushnil(state);
        return;
    }
    if (lua_istable(state, script)) {
        cacheFastIndex(state, fields, type, 2, FastIndexKind::ScriptMember,
                       script);
        lua_pushvalue(state, 2);
        lua_rawget(state, script);
        return;
    }
    if (method) {
        pushMethod(state, fields, type, first, method, receiver, false);
        return;
    }
    if (rawField(state, fields, NATIVE_METHOD_CACHE_FIELD) == LUA_TTABLE) {
        lua_pushvalue(state, 2);
        if (lua_rawget(state, -2) == LUA_TTABLE) {
            findCachedNativeMethod(lua_glue::StateView(state),
                                   lua_glue::Table(state, fields),
                                   lua_glue::Object(state, 2))
                .push(state);
            if (lua_isfunction(state, -1)) {
                cacheFastIndex(state, fields, type, 2, FastIndexKind::Value,
                               -1);
                return;
            }
        }
    }
    pushInheritedMember(state, fields, type, mro, undeclared);
}

int readComposite(lua_State* state, bool useCache) {
    return ludork::standard::protectedLuaCallback(state, [&]() -> int {
        if (lua_type(state, 1) == LUA_TUSERDATA &&
            lua_getiuservalue(state, 1, 1) == LUA_TTABLE) {
            const int fieldsIndex = lua_absindex(state, -1);
            lua_getfield(state, fieldsIndex, NATIVE_CONSTRUCTION_FAILED_FIELD);
            const bool constructionFailed = lua_toboolean(state, -1) != 0;
            lua_pop(state, 1);
            if (constructionFailed) {
                throw std::invalid_argument(
                    "Class instance construction failed");
            }

            lua_pushvalue(state, 2);
            lua_rawget(state, fieldsIndex);
            if (!lua_isnil(state, -1)) {
                return returnTopValue(state);
            }
            lua_pop(state, 1);

            if (useCache &&
                lua_getfield(state, fieldsIndex, FAST_INDEX_CACHE_FIELD) ==
                    LUA_TTABLE) {
                const int cacheIndex = lua_absindex(state, -1);
                lua_pushvalue(state, 2);
                lua_rawget(state, cacheIndex);
                if (lua_istable(state, -1)) {
                    const int entryIndex = lua_absindex(state, -1);
                    lua_getfield(state, fieldsIndex, CLASS_FIELD);
                    if (lua_istable(state, -1)) {
                        lua_getfield(state, -1, LOOKUP_VERSION_FIELD);
                        const lua_Integer currentVersion =
                            lua_isinteger(state, -1) ? lua_tointeger(state, -1)
                                                     : 0;
                        lua_pop(state, 2);
                        lua_rawgeti(state, entryIndex, 3);
                        const lua_Integer cachedVersion =
                            lua_isinteger(state, -1) ? lua_tointeger(state, -1)
                                                     : -1;
                        lua_pop(state, 1);
                        if (currentVersion == cachedVersion) {
                            lua_rawgeti(state, entryIndex, 1);
                            const FastIndexKind kind =
                                static_cast<FastIndexKind>(
                                    lua_isinteger(state, -1)
                                        ? lua_tointeger(state, -1)
                                        : 0);
                            lua_pop(state, 1);
                            if ((kind == FastIndexKind::Value ||
                                 kind == FastIndexKind::ScriptMember) &&
                                hasExplicitNilField(state, 1, 2)) {
                                lua_pushnil(state);
                                return returnTopValue(state);
                            }
                            if (kind == FastIndexKind::Value) {
                                lua_rawgeti(state, entryIndex, 2);
                                if (!lua_isnil(state, -1)) {
                                    return returnTopValue(state);
                                }
                                lua_pop(state, 1);
                            } else if (kind == FastIndexKind::ScriptMember) {
                                lua_rawgeti(state, entryIndex, 2);
                                if (lua_istable(state, -1)) {
                                    lua_pushvalue(state, 2);
                                    lua_rawget(state, -2);
                                    if (!lua_isnil(state, -1) ||
                                        hasExplicitNilField(state, -2, 2)) {
                                        return returnTopValue(state);
                                    }
                                    lua_pop(state, 1);
                                }
                                lua_pop(state, 1);
                            } else if (kind == FastIndexKind::Getter) {
                                lua_rawgeti(state, entryIndex, 2);
                                if (lua_istable(state, -1)) {
                                    lua_getfield(state, -1,
                                                 protocol::CLASS_GETTERS_FIELD);
                                    if (lua_istable(state, -1)) {
                                        lua_pushvalue(state, 2);
                                        lua_rawget(state, -2);
                                        if (lua_isfunction(state, -1)) {
                                            lua_pushvalue(state, 1);
                                            if (ludork::standard::
                                                    protectedLuaCall(state, 1,
                                                                     1) !=
                                                LUA_OK) {
                                                throw std::runtime_error(
                                                    ludork::standard::
                                                        luaErrorMessage(state,
                                                                        -1));
                                            }
                                            return returnTopValue(state);
                                        }
                                        lua_pop(state, 1);
                                    }
                                    lua_pop(state, 1);
                                }
                                lua_pop(state, 1);
                            } else if (kind == FastIndexKind::NativeMember) {
                                lua_getfield(state, fieldsIndex,
                                             protocol::NATIVE_OBJECTS_FIELD);
                                if (lua_istable(state, -1)) {
                                    lua_rawgeti(state, entryIndex, 2);
                                    lua_rawget(state, -2);
                                    if (lua_isuserdata(state, -1)) {
                                        lua_pushvalue(state, 2);
                                        lua_gettable(state, -2);
                                        if (!lua_isnil(state, -1)) {
                                            return returnTopValue(state);
                                        }
                                        lua_pop(state, 1);
                                    }
                                    lua_pop(state, 1);
                                }
                                lua_pop(state, 1);
                            }
                        }
                    } else {
                        lua_pop(state, 1);
                    }
                    invalidateFastIndexEntry(state, cacheIndex);
                }
            }
            lua_settop(state, fieldsIndex);
            pushResolvedMember(state, fieldsIndex);
            return returnTopValue(state);
        }
        lua_pushnil(state);
        return 1;
    });
}

}  // namespace

void invalidateFastIndexEntry(lua_State* state, int cacheIndex) {
    lua_pushvalue(state, 2);
    lua_pushnil(state);
    lua_rawset(state, cacheIndex);
}

int compositeIndex(lua_State* state) {
    return readComposite(state, true);
}

lua_glue::Object compositeIndexSlow(lua_glue::Object target,
                                    lua_glue::Object key,
                                    lua_glue::ThisState state) {
    lua_glue::detail::AccessScope execution(state);
    if (!execution.active() || !lua_checkstack(state, 3)) {
        throw std::runtime_error("Composite lookup stack unavailable");
    }
    const lua_glue::StackGuard stack(state);
    lua_pushcfunction(state, [](lua_State* inner) {
        return readComposite(inner, false);
    });
    target.push(state);
    key.push(state);
    lua_glue::ProtectedStackCall(state, 2, 1);
    return lua_glue::Object(state, -1);
}

// ── Composite metatable creation
// ──────────────────────────────────────────────

lua_glue::Table compositeMetatable(lua_glue::StateView lua) {
    return createCompositeMetatable(lua, COMPOSITE_METATABLE_KEY, true);
}

lua_glue::Table constructingCompositeMetatable(lua_glue::StateView lua) {
    return createCompositeMetatable(lua, CONSTRUCTING_COMPOSITE_METATABLE_KEY,
                                    false);
}

}  // namespace ludork::standard::class_runtime::detail

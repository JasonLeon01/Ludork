#include "Native/NativeRuntime.hpp"

#include "Detail/ClassNativeInterop.hpp"
#include "Detail/Hierarchy.hpp"
#include "Detail/LuaSupport.hpp"
#include "Detail/RuntimeState.hpp"
#include "Detail/TypedFields.hpp"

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

// ── Native property write helpers
// ─────────────────────────────────────────────

int nativeDefinitionType(lua_State* state, int type, int key) {
    type = lua_absindex(state, type);
    key = lua_absindex(state, key);
    const int top = lua_gettop(state);
    lua_pushvalue(state, key);
    int kind = lua_rawget(state, type);
    if (kind == LUA_TNIL) {
        lua_pushstring(state, protocol::CLASS_GETTERS_FIELD);
        if (lua_rawget(state, type) == LUA_TTABLE) {
            lua_pushvalue(state, key);
            kind = lua_rawget(state, -2);
        }
    }
    lua_settop(state, top);
    return kind;
}

bool nativeFallbackMemberEligible(lua_State* state, int key) {
    if (lua_type(state, key) != LUA_TSTRING) {
        return true;
    }
    std::size_t length = 0;
    const char* name = lua_tolstring(state, key, &length);
    return nativeFallbackMemberEligible(std::string_view(name, length));
}

namespace {

bool assignMember(lua_State* state, int object, int type, int key, int value) {
    const int kind = nativeDefinitionType(state, type, key);
    if (kind == LUA_TNIL) {
        return false;
    }
    const bool declared = lua_type(state, key) == LUA_TSTRING &&
                          nativeTypeDeclaresProperty(state, type, key);
    if (!declared) {
        if (kind != LUA_TFUNCTION ||
            !nativeFallbackMemberEligible(state, key)) {
            return false;
        }
        lua_pushvalue(state, key);
        const int current = lua_gettable(state, object);
        lua_pop(state, 1);
        if (current == LUA_TFUNCTION) {
            return false;
        }
    }
    lua_pushvalue(state, key);
    lua_pushvalue(state, value);
    lua_settable(state, object);
    clearExplicitNilField(state, object, key);
    return true;
}

bool assignRootMember(lua_State* state, int mro, int object, int key,
                      int value) {
    const auto count = static_cast<lua_Integer>(lua_rawlen(state, mro));
    for (lua_Integer index = 1; index <= count; ++index) {
        const int type = lua_gettop(state) + 1;
        const bool assigned = lua_rawgeti(state, mro, index) == LUA_TTABLE &&
                              assignMember(state, object, type, key, value);
        lua_pop(state, 1);
        if (assigned) {
            return true;
        }
    }
    return false;
}

void markNativePropertyDirty(lua_State* state, int fields, int object,
                             int key) {
    lua_pushstring(state, NATIVE_INITIALIZING_FIELD);
    const bool initializing =
        lua_rawget(state, fields) == LUA_TBOOLEAN && lua_toboolean(state, -1);
    lua_pop(state, 1);
    if (!initializing) {
        return;
    }
    lua_pushstring(state, NATIVE_DIRTY_PROPERTIES_FIELD);
    if (lua_rawget(state, fields) != LUA_TTABLE) {
        lua_pop(state, 1);
        lua_newtable(state);
        lua_pushstring(state, NATIVE_DIRTY_PROPERTIES_FIELD);
        lua_pushvalue(state, -2);
        lua_rawset(state, fields);
    }
    const int dirty = lua_gettop(state);
    lua_pushvalue(state, object);
    if (lua_rawget(state, dirty) != LUA_TTABLE) {
        lua_pop(state, 1);
        lua_newtable(state);
        lua_pushvalue(state, object);
        lua_pushvalue(state, -2);
        lua_rawset(state, dirty);
    }
    lua_pushvalue(state, key);
    lua_pushboolean(state, true);
    lua_rawset(state, -3);
    lua_pop(state, 2);
}

bool assignClassMember(lua_State* state, int fields, int mro, int key,
                       int value, int cacheClass) {
    const int top = lua_gettop(state);
    lua_pushstring(state, protocol::NATIVE_OBJECTS_FIELD);
    if (lua_rawget(state, fields) != LUA_TTABLE) {
        lua_pop(state, 1);
        return false;
    }
    const int objects = lua_gettop(state);
    const auto count = static_cast<lua_Integer>(lua_rawlen(state, mro));
    for (lua_Integer index = 2; index <= count; ++index) {
        lua_settop(state, objects);
        if (lua_rawgeti(state, mro, index) != LUA_TTABLE ||
            isClass(state, -1)) {
            continue;
        }
        const int type = lua_gettop(state);
        if (!lua_getmetatable(state, type)) {
            continue;
        }
        lua_pushstring(state, protocol::CLASS_TYPE_FIELD);
        if (lua_rawget(state, -2) != LUA_TTABLE) {
            continue;
        }
        lua_pushliteral(state, "name");
        if (lua_rawget(state, -2) != LUA_TSTRING) {
            luaL_error(state,
                       "Native class is missing its qualified type name");
        }
        const int name = lua_gettop(state);
        lua_pushvalue(state, name);
        if (lua_rawget(state, objects) == LUA_TUSERDATA &&
            assignMember(state, lua_gettop(state), type, key, value)) {
            if (cacheClass != 0) {
                markNativePropertyDirty(state, fields, lua_gettop(state), key);
                cacheFastIndex(state, fields, cacheClass, key,
                               FastIndexKind::NativeMember, name);
            }
            lua_settop(state, top);
            return true;
        }
    }
    lua_settop(state, top);
    return false;
}

void appendKey(lua_State* state, int keys, int key) {
    lua_pushvalue(state, key);
    if (lua_rawget(state, keys) == LUA_TNIL) {
        lua_pushvalue(state, key);
        lua_pushboolean(state, true);
        lua_rawset(state, keys);
        lua_pushvalue(state, key);
        lua_rawseti(state, keys,
                    static_cast<lua_Integer>(lua_rawlen(state, keys)) + 1);
    }
    lua_pop(state, 1);
}

bool hasNativeFallback(lua_State* state, int nativeMro, int key) {
    const auto count = static_cast<lua_Integer>(lua_rawlen(state, nativeMro));
    for (lua_Integer i = 1; i <= count; ++i) {
        const bool found =
            lua_rawgeti(state, nativeMro, i) == LUA_TTABLE &&
            nativeDefinitionType(state, -1, key) == LUA_TFUNCTION;
        lua_pop(state, 1);
        if (found) {
            return true;
        }
    }
    return false;
}

// Cache only the ordered keys. Constructor writes, shadowed fields and live
// overrides can differ even between consecutive instances of the same class.
void pushDefaultKeys(lua_State* state, int cls, int mro, int nativeMro) {
    pushClassLookupOwners(state, cls, "nativeDefaultKeys");
    const int cache = lua_gettop(state);
    lua_pushvalue(state, nativeMro);
    if (lua_rawget(state, cache) == LUA_TTABLE) {
        lua_remove(state, cache);
        return;
    }
    lua_pop(state, 1);
    lua_newtable(state);
    const int keys = lua_gettop(state);
    const auto nativeCount =
        static_cast<lua_Integer>(lua_rawlen(state, nativeMro));
    for (lua_Integer i = 1; i <= nativeCount; ++i) {
        lua_settop(state, keys);
        if (lua_rawgeti(state, nativeMro, i) != LUA_TTABLE ||
            isClass(state, -1)) {
            continue;
        }
        lua_pushstring(state, protocol::NATIVE_PROPERTIES_FIELD);
        if (lua_rawget(state, -2) != LUA_TTABLE) {
            continue;
        }
        const int properties = lua_gettop(state);
        const auto count =
            static_cast<lua_Integer>(lua_rawlen(state, properties));
        for (lua_Integer j = 1; j <= count; ++j) {
            if (lua_rawgeti(state, properties, j) == LUA_TSTRING) {
                appendKey(state, keys, lua_gettop(state));
            }
            lua_pop(state, 1);
        }
    }
    const auto count =
        mro == nativeMro ? 0 : static_cast<lua_Integer>(lua_rawlen(state, mro));
    for (lua_Integer i = 1; i <= count; ++i) {
        lua_settop(state, keys);
        if (lua_rawgeti(state, mro, i) != LUA_TTABLE || !isClass(state, -1)) {
            continue;
        }
        lua_pushnil(state);
        while (lua_next(state, -2)) {
            lua_pop(state, 1);
            if (lua_type(state, -1) == LUA_TSTRING &&
                nativeFallbackMemberEligible(state, -1) &&
                hasNativeFallback(state, nativeMro, lua_gettop(state))) {
                appendKey(state, keys, lua_gettop(state));
            }
        }
    }
    lua_settop(state, keys);
    lua_pushvalue(state, nativeMro);
    lua_pushvalue(state, keys);
    lua_rawset(state, cache);
    lua_remove(state, cache);
}

int syncDefaultsThunk(lua_State* state) {
    luaL_checkstack(state, 20, "Native defaults stack cannot grow");
    constexpr int cls = 1, mro = 2, fields = 3, nativeMro = 4, object = 5,
                  written = 6;
    auto* snapshot =
        static_cast<NativeShadowSnapshot*>(lua_touserdata(state, 7));
    pushDefaultKeys(state, cls, mro, nativeMro);
    const int keys = lua_gettop(state);
    pushOverrideBases(state, mro, false);
    const int last = lua_gettop(state);
    const auto count = static_cast<lua_Integer>(lua_rawlen(state, keys));
    for (lua_Integer i = 1; i <= count; ++i) {
        lua_settop(state, last);
        lua_rawgeti(state, keys, i);
        const int key = lua_gettop(state);
        lua_pushvalue(state, key);
        const bool shadow = lua_rawget(state, fields) != LUA_TNIL;
        if (!shadow) {
            lua_pop(state, 1);
            if (lua_istable(state, written)) {
                lua_pushvalue(state, key);
                const bool skip = lua_rawget(state, written) == LUA_TBOOLEAN &&
                                  lua_toboolean(state, -1);
                lua_pop(state, 1);
                if (skip) {
                    continue;
                }
            }
            if (pushClassOverride(state, keys + 1, last, key) == LUA_TNIL) {
                continue;
            }
        }
        const int value = lua_gettop(state);
        if (assignRootMember(state, nativeMro, object, key, value) && shadow) {
            snapshot->emplace_back(lua_glue::Object(state, key),
                                   lua_glue::Object(state, value));
            lua_pushvalue(state, key);
            lua_pushnil(state);
            lua_rawset(state, fields);
        }
    }
    return 0;
}

int replayMemberThunk(lua_State* state) {
    luaL_checkstack(state, 16, "Native replay stack cannot grow");
    assignRootMember(state, 1, 2, 3, 4);
    return 0;
}

}  // namespace

bool setNativeMember(lua_State* state, int fields, int classTable, int key,
                     int value) {
    luaL_checkstack(state, 22, "Native assignment stack cannot grow");
    fields = lua_absindex(state, fields);
    classTable = lua_absindex(state, classTable);
    key = lua_absindex(state, key);
    value = lua_absindex(state, value);
    pushClassLookupMro(state, classTable);
    const bool assigned = assignClassMember(state, fields, lua_gettop(state),
                                            key, value, classTable);
    lua_pop(state, 1);
    return assigned;
}

void restoreNativeShadows(lua_glue::Table fields,
                          const NativeShadowSnapshot& snapshot) {
    for (auto iterator = snapshot.rbegin(); iterator != snapshot.rend();
         ++iterator) {
        fields.raw_set(iterator->first, iterator->second);
    }
}

void syncNativeRootDefaults(lua_glue::StateView lua,
                            const lua_glue::Table& classTable,
                            const lua_glue::Object& instance,
                            const lua_glue::Table& root,
                            const lua_glue::Object& nativeObject,
                            const lua_glue::Table& written,
                            NativeShadowSnapshot& shadowSnapshot) {
    lua_State* state = lua.lua_state();
    lua_glue::detail::AccessScope execution(state);
    if (!execution.active() || !lua_checkstack(state, 12)) {
        throw std::runtime_error("Native defaults require an active Lua stack");
    }
    lua_glue::StackGuard stack(state);
    lua_pushcfunction(
        state, +[](lua_State* inner) -> int {
            return ludork::standard::protectedLuaCallback(inner, [inner]() {
                return syncDefaultsThunk(inner);
            });
        });
    classTable.push(state);
    getMro(lua, classTable).push(state);
    class_native::getUserFields(lua, instance, false).push(state);
    getNativeMro(lua, root).push(state);
    nativeObject.push(state);
    if (written.valid()) {
        written.push(state);
    } else {
        lua_pushnil(state);
    }
    lua_pushlightuserdata(state, &shadowSnapshot);
    lua_glue::ProtectedStackCall(state, 7, 0);
}

void replayNativeDirtyProperties(lua_glue::StateView lua,
                                 const lua_glue::Table& fields,
                                 const lua_glue::Table& root,
                                 const lua_glue::Object& source,
                                 const lua_glue::Object& destination,
                                 const lua_glue::Table& assignments) {
    if ((source.get_type() != lua_glue::Type::Userdata) ||
        (destination.get_type() != lua_glue::Type::Userdata)) {
        return;
    }
    const lua_glue::Object rawDirty =
        fields.raw_get<lua_glue::Object>(NATIVE_DIRTY_PROPERTIES_FIELD);
    if (!rawDirty.is<lua_glue::Table>()) {
        return;
    }
    const lua_glue::Object rawProperties =
        rawDirty.as<lua_glue::Table>().raw_get<lua_glue::Object>(source);
    if (!rawProperties.is<lua_glue::Table>()) {
        return;
    }
    const lua_glue::Table nativeMro = getNativeMro(lua, root);
    for (const auto& entry : rawProperties.as<lua_glue::Table>()) {
        if (!entry.second.is<bool>() || !entry.second.as<bool>()) {
            continue;
        }
        const lua_glue::Object key = entry.first;
        // A method transfer handles this field, including whether a later
        // explicit table initialiser replaces it.
        if (assignments.valid() && assignments.raw_get<lua_glue::Object>(key)
                                       .is<lua_glue::Function>()) {
            continue;
        }
        const lua_glue::Object value = protectedIndex(lua, source, key);
        lua_State* state = lua.lua_state();
        lua_glue::detail::AccessScope execution(state);
        if (!execution.active() || !lua_checkstack(state, 6)) {
            throw std::runtime_error(
                "Native replay requires an active Lua stack");
        }
        lua_glue::StackGuard stack(state);
        lua_pushcfunction(state, replayMemberThunk);
        nativeMro.push(state);
        destination.push(state);
        key.push(state);
        value.push(state);
        lua_glue::ProtectedStackCall(state, 4, 0);
    }
}

void syncNativeClassDefaults(lua_glue::StateView lua,
                             const lua_glue::Table& classTable,
                             const lua_glue::Object& instance) {
    if (instance.get_type() != lua_glue::Type::Userdata) {
        return;
    }
    const lua_glue::Table fields =
        class_native::getUserFields(lua, instance, false);
    const lua_glue::Object nativeObjects =
        fields.raw_get<lua_glue::Object>(protocol::NATIVE_OBJECTS_FIELD);
    if (!nativeObjects.is<lua_glue::Table>() ||
        tableIsEmpty(nativeObjects.as<lua_glue::Table>())) {
        return;
    }
    lua_State* state = lua.lua_state();
    lua_glue::detail::AccessScope execution(state);
    if (!execution.active() || !lua_checkstack(state, 8)) {
        throw std::runtime_error(
            "Native class defaults require an active Lua stack");
    }
    const lua_glue::StackGuard stack(state);
    lua_pushcfunction(state, [](lua_State* inner) {
        luaL_checkstack(inner, 24, "Class defaults stack cannot grow");
        constexpr int cls = 1;
        constexpr int mro = 2;
        constexpr int fields = 3;
        pushDefaultKeys(inner, cls, mro, mro);
        const int keys = lua_gettop(inner);
        pushOverrideBases(inner, mro, false);
        const int last = lua_gettop(inner);
        const auto count = static_cast<lua_Integer>(lua_rawlen(inner, keys));
        for (lua_Integer i = 1; i <= count; ++i) {
            lua_settop(inner, last);
            lua_rawgeti(inner, keys, i);
            const int key = lua_gettop(inner);
            if (pushClassOverride(inner, keys + 1, last, key) != LUA_TNIL) {
                assignClassMember(inner, fields, mro, key, lua_gettop(inner),
                                  0);
            }
        }
        return 0;
    });
    classTable.push(state);
    getMro(lua, classTable).push(state);
    fields.push(state);
    lua_glue::ProtectedStackCall(state, 3, 0);
}

}  // namespace ludork::standard::class_runtime::detail

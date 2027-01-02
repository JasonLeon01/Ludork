#include <LuaError.hpp>
#include "Native/NativeRuntime.hpp"

#include "Detail/LuaSupport.hpp"
#include "Detail/RuntimeState.hpp"

#include <ClassRuntimeProtocol.hpp>
#include <LuaGlue/LuaGlue.hpp>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
}

#include <cstddef>
#include <stdexcept>
#include <string_view>

namespace ludork::standard::class_runtime::detail {

// Leave the actual type descriptor on the stack only on success. The
// predicate must accept the object and return a boolean, including for bases.
bool pushAcceptedNativeTypeInfo(lua_State* state, int nativeType, int value) {
    const int top = lua_gettop(state);
    value = lua_absindex(state, value);
    if (!lua_getmetatable(state, nativeType)) {
        return false;
    }
    lua_pushstring(state, protocol::CLASS_TYPE_FIELD);
    if (lua_rawget(state, -2) == LUA_TTABLE) {
        lua_pushliteral(state, "is");
        if (lua_rawget(state, -2) == LUA_TFUNCTION) {
            lua_pushvalue(state, value);
            if (lua_pcall(state, 1, 1, 0) == LUA_OK &&
                lua_isboolean(state, -1) && lua_toboolean(state, -1)) {
                lua_pop(state, 1);
                lua_remove(state, -2);
                return true;
            }
        }
    }
    lua_settop(state, top);
    return false;
}

bool nativeTypeAccepts(lua_glue::StateView lua,
                       const lua_glue::Table& nativeType,
                       const lua_glue::Object& value) {
    lua_State* state = lua.lua_state();
    lua_glue::detail::AccessScope execution(state);
    if (!execution.active() || !lua_checkstack(state, 4)) {
        throw std::runtime_error("Native type check stack unavailable");
    }
    const lua_glue::StackGuard stack(state);
    lua_pushcfunction(state, [](lua_State* inner) {
        luaL_checkstack(inner, 4, "Native type check stack cannot grow");
        return pushAcceptedNativeTypeInfo(inner, 1, 2) ? 1 : 0;
    });
    nativeType.push(state);
    value.push(state);
    lua_glue::ProtectedStackCall(state, 2, 1);
    return lua_istable(state, -1);
}

void registerMethodOwner(lua_glue::StateView lua,
                         const lua_glue::Table& classTable,
                         const lua_glue::Object& value) {
    if (!value.is<lua_glue::Function>()) {
        return;
    }
    registryTable(lua, METHOD_OWNERS_KEY, "k").raw_set(value, classTable);
}

namespace {

void* nativePointer(lua_State* state, int index,
                    std::string_view typeKey = {}) {
    const int absoluteIndex = lua_absindex(state, index);
    if (lua_type(state, absoluteIndex) != LUA_TUSERDATA ||
        lua_getmetatable(state, absoluteIndex) == 0) {
        return nullptr;
    }
    lua_pushstring(state, protocol::COMPOSITE_MARKER_FIELD);
    lua_rawget(state, -2);
    const bool composite = lua_toboolean(state, -1) != 0;
    lua_pop(state, 1);
    lua_pushstring(state, protocol::CLASS_TYPE_FIELD);
    lua_rawget(state, -2);
    const bool native = lua_istable(state, -1);
    lua_pop(state, 2);
    if (composite || !native) {
        return nullptr;
    }
    return lua_glue::NativePointer(state, absoluteIndex, typeKey);
}

bool pushCompositeNatives(lua_State* state, int index) {
    const int absoluteIndex = lua_absindex(state, index);
    if (lua_type(state, absoluteIndex) != LUA_TUSERDATA ||
        lua_getmetatable(state, absoluteIndex) == 0) {
        return false;
    }
    lua_pushstring(state, protocol::COMPOSITE_MARKER_FIELD);
    lua_rawget(state, -2);
    const bool composite = lua_toboolean(state, -1) != 0;
    lua_pop(state, 2);
    if (!composite) {
        return false;
    }
    if (lua_getiuservalue(state, absoluteIndex, 1) != LUA_TTABLE) {
        lua_pop(state, 1);
        return false;
    }
    lua_pushstring(state, protocol::NATIVE_OBJECTS_FIELD);
    lua_rawget(state, -2);
    lua_remove(state, -2);
    if (!lua_istable(state, -1)) {
        lua_pop(state, 1);
        return false;
    }
    return true;
}

void* resolveCompositePointer(lua_State* state, int index,
                              std::string_view typeKey) {
    lua_glue::StackGuard stack(state);
    if (!lua_checkstack(state, 6) || !pushCompositeNatives(state, index)) {
        return nullptr;
    }
    const int natives = lua_absindex(state, -1);
    lua_pushnil(state);
    while (lua_next(state, natives) != 0) {
        if (void* pointer = nativePointer(state, -1, typeKey)) {
            return pointer;
        }
        lua_pop(state, 1);
    }
    return nullptr;
}

std::shared_ptr<void> resolveCompositeOwner(lua_State* state, int index,
                                            std::string_view typeKey) {
    lua_glue::StackGuard stack(state);
    if (!lua_checkstack(state, 6) || !pushCompositeNatives(state, index)) {
        return {};
    }
    const int natives = lua_absindex(state, -1);
    lua_pushnil(state);
    while (lua_next(state, natives) != 0) {
        if (nativePointer(state, -1, typeKey) != nullptr) {
            return lua_glue::NativeSharedOwner(state, -1, typeKey);
        }
        lua_pop(state, 1);
    }
    return {};
}

int boundMethodCall(lua_State* state) {
    return ludork::standard::protectedLuaCallback(state, [&]() -> int {
        const int argumentCount = lua_gettop(state);
        lua_pushvalue(state, lua_upvalueindex(1));
        lua_insert(state, 1);
        lua_pushvalue(state, lua_upvalueindex(2));
        lua_insert(state, 2);
        if (ludork::standard::protectedLuaCall(state, argumentCount + 1,
                                               LUA_MULTRET) != LUA_OK) {
            throw std::runtime_error(
                ludork::standard::luaErrorMessage(state, -1));
        }
        restoreNativeOwners(state);
        return lua_gettop(state);
    });
}

int nativeMethodCall(lua_State* state) {
    return ludork::standard::protectedLuaCallback(state, [&]() -> int {
        const int argumentCount = lua_gettop(state);
        if (argumentCount == 0) {
            throw std::invalid_argument(
                "Native instance method requires a receiver");
        }
        lua_pushvalue(state, lua_upvalueindex(1));
        lua_insert(state, 1);
        lua_pushvalue(state, lua_upvalueindex(2));
        lua_replace(state, 2);
        if (ludork::standard::protectedLuaCall(state, argumentCount,
                                               LUA_MULTRET) != LUA_OK) {
            throw std::runtime_error(
                ludork::standard::luaErrorMessage(state, -1));
        }
        restoreNativeOwners(state);
        return lua_gettop(state);
    });
}

}  // namespace

void registerNativeInterop(lua_State* state) {
    lua_glue::RegisterExternalResolver(state, &resolveCompositePointer,
                                       &resolveCompositeOwner);
}

void registerNativePointerOwner(lua_glue::StateView lua,
                                const lua_glue::Object& nativeObject,
                                const lua_glue::Object& owner) {
    lua_State* state = lua.lua_state();
    nativeObject.push(lua.lua_state());
    void* pointer = nativePointer(state, -1);
    lua_pop(state, 1);
    if (pointer == nullptr) {
        return;
    }
    registryTable(lua, protocol::NATIVE_POINTER_OWNERS_REGISTRY_KEY, "v")
        .push(lua.lua_state());
    lua_pushlightuserdata(state, pointer);
    owner.push(lua.lua_state());
    lua_rawset(state, -3);
    lua_pop(state, 1);
}

void unregisterNativePointerOwner(lua_glue::StateView lua,
                                  const lua_glue::Object& nativeObject,
                                  const lua_glue::Object& owner) {
    lua_State* state = lua.lua_state();
    nativeObject.push(lua.lua_state());
    void* pointer = nativePointer(state, -1);
    lua_pop(state, 1);
    if (pointer == nullptr) {
        return;
    }
    lua_glue::Table owners =
        registryTable(lua, protocol::NATIVE_POINTER_OWNERS_REGISTRY_KEY, "v");
    owners.push(lua.lua_state());
    const int ownersIndex = lua_absindex(state, -1);
    lua_pushlightuserdata(state, pointer);
    lua_rawget(state, ownersIndex);
    owner.push(lua.lua_state());
    const bool matches = lua_rawequal(state, -1, -2) != 0;
    lua_pop(state, 2);
    if (!matches) {
        lua_pop(state, 1);
        return;
    }
    lua_pushlightuserdata(state, pointer);
    lua_pushnil(state);
    lua_rawset(state, ownersIndex);
    lua_pop(state, 1);
}

bool pushNativeOwner(lua_State* state, int nativeIndex) {
    nativeIndex = lua_absindex(state, nativeIndex);
    const auto lookup = [state](const char* name) {
        lua_pushstring(state, name);
        if (lua_rawget(state, LUA_REGISTRYINDEX) == LUA_TTABLE) {
            lua_insert(state, -2);
            if (lua_rawget(state, -2) != LUA_TNIL) {
                lua_remove(state, -2);
                return true;
            }
        }
        lua_pop(state, 2);
        return false;
    };
    lua_pushvalue(state, nativeIndex);
    if (lookup(NATIVE_OWNERS_KEY)) {
        return true;
    }
    void* pointer = nativePointer(state, nativeIndex);
    if (pointer == nullptr) {
        return false;
    }
    lua_pushlightuserdata(state, pointer);
    return lookup(protocol::NATIVE_POINTER_OWNERS_REGISTRY_KEY);
}

void restoreNativeOwners(lua_State* state) {
    const int resultCount = lua_gettop(state);
    if (resultCount != 0) {
        luaL_checkstack(state, 5, "Native result stack cannot grow");
    }
    for (int index = 1; index <= resultCount; ++index) {
        const int absoluteIndex = lua_absindex(state, index);
        if (lua_type(state, absoluteIndex) == LUA_TUSERDATA) {
            if (pushNativeOwner(state, absoluteIndex)) {
                lua_replace(state, absoluteIndex);
            }
        } else if (lua_type(state, absoluteIndex) == LUA_TTABLE) {
            const lua_Integer length =
                static_cast<lua_Integer>(lua_rawlen(state, absoluteIndex));
            for (lua_Integer itemIndex = 1; itemIndex <= length; ++itemIndex) {
                lua_rawgeti(state, absoluteIndex, itemIndex);
                const int valueIndex = lua_absindex(state, -1);
                if (lua_type(state, valueIndex) == LUA_TUSERDATA &&
                    pushNativeOwner(state, valueIndex)) {
                    lua_rawseti(state, absoluteIndex, itemIndex);
                }
                lua_pop(state, 1);
            }
        }
    }
}

void pushBoundMethod(lua_State* state, int method, int receiver) {
    receiver = lua_absindex(state, receiver);
    lua_pushvalue(state, method);
    lua_pushvalue(state, receiver);
    lua_pushcclosure(state, boundMethodCall, 2);
}

void pushWrappedNativeMethod(lua_State* state, int method, int nativeObject) {
    nativeObject = lua_absindex(state, nativeObject);
    lua_pushvalue(state, method);
    lua_pushvalue(state, nativeObject);
    lua_pushcclosure(state, nativeMethodCall, 2);
}

}  // namespace ludork::standard::class_runtime::detail

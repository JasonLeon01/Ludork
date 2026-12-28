#include <LuaError.hpp>
#include "Class/ClassRuntimeInternals.hpp"
#include <ClassRuntimeProtocol.hpp>

#include "Detail/ClassNativeInterop.hpp"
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

bool pushCachedSuperProxy(lua_State* state) {
    if (lua_type(state, 2) != LUA_TUSERDATA || !lua_checkstack(state, 12) ||
        rawField(state, LUA_REGISTRYINDEX, SUPER_PROXY_CACHE_KEY) !=
            LUA_TTABLE ||
        rawKey(state, 2) != LUA_TTABLE || rawKey(state, 1) != LUA_TTABLE) {
        return false;
    }
    const int proxy = lua_gettop(state);
    if (lua_rawgeti(state, proxy, 1) != LUA_TUSERDATA ||
        !lua_rawequal(state, -1, 2) ||
        lua_getiuservalue(state, 2, 1) != LUA_TTABLE ||
        rawField(state, -1, CLASS_FIELD) != LUA_TTABLE ||
        lua_rawgeti(state, proxy, 2) != LUA_TTABLE ||
        !lua_rawequal(state, -1, -2) ||
        rawField(state, -1, MRO_FIELD) != LUA_TTABLE ||
        lua_rawgeti(state, proxy, 3) != LUA_TNUMBER ||
        !lua_isinteger(state, -1)) {
        return false;
    }
    lua_rawgeti(state, -2, lua_tointeger(state, -1));
    if (!lua_rawequal(state, -1, 1)) {
        return false;
    }
    lua_settop(state, proxy);
    return true;
}

bool pushCachedNativeBaseMethod(lua_State* state) {
    if (!lua_istable(state, 1) || lua_rawgeti(state, 1, 4) != LUA_TTABLE ||
        rawKey(state, 2) != LUA_TTABLE || !lua_checkstack(state, 18)) {
        return false;
    }
    const int entry = lua_gettop(state);
    if (lua_rawgeti(state, 1, 1) != LUA_TUSERDATA ||
        lua_getiuservalue(state, -1, 1) != LUA_TTABLE ||
        rawField(state, -1, protocol::NATIVE_OBJECTS_FIELD) != LUA_TTABLE) {
        return false;
    }
    const int natives = lua_gettop(state);
    if (lua_rawgeti(state, 1, 3) != LUA_TNUMBER || !lua_isinteger(state, -1) ||
        lua_rawgeti(state, 1, 2) != LUA_TTABLE) {
        return false;
    }
    const lua_Integer start = lua_tointeger(state, -2);
    pushClassLookupMro(state, -1);
    const int mro = lua_gettop(state);
    const auto count = static_cast<lua_Integer>(lua_rawlen(state, mro));
    // Recheck the live lookup order. Replacing an existing field can bypass
    // __newindex.
    for (lua_Integer index = start; index > 0 && index < count; ++index) {
        lua_settop(state, mro);
        if (lua_rawgeti(state, mro, index + 1) != LUA_TTABLE) {
            return false;
        }
        const int type = lua_gettop(state);
        if (rawField(state, type, protocol::CLASS_GETTERS_FIELD) ==
                LUA_TTABLE &&
            rawKey(state, 2) == LUA_TFUNCTION) {
            return false;
        }
        lua_settop(state, type);
        if (isClass(state, type)) {
            if (rawKey(state, 2) != LUA_TNIL) {
                return false;
            }
            continue;
        }
        if (rawField(state, type, CLASS_BASE_METHODS_FIELD) != LUA_TTABLE ||
            rawKey(state, 2) != LUA_TFUNCTION ||
            lua_rawgeti(state, entry, 1) != LUA_TFUNCTION ||
            !lua_rawequal(state, -1, -2)) {
            return false;
        }
        rawField(state, type, NATIVE_INITIALIZER_FIELD);
        return !lua_rawequal(state, -1, -2) && lua_getmetatable(state, type) &&
               rawField(state, -1, protocol::CLASS_TYPE_FIELD) == LUA_TTABLE &&
               rawField(state, -1, "name") == LUA_TSTRING &&
               lua_rawget(state, natives) == LUA_TUSERDATA &&
               lua_rawgeti(state, entry, 2) == LUA_TUSERDATA &&
               lua_rawequal(state, -1, -2) &&
               lua_rawgeti(state, entry, 3) == LUA_TFUNCTION;
    }
    return false;
}

lua_glue::Object cachedBoundMethod(lua_glue::StateView lua,
                                   lua_glue::Table proxy,
                                   const lua_glue::Object& key,
                                   const lua_glue::Object& method,
                                   const lua_glue::Object& receiver) {
    lua_glue::Object rawCache = proxy.raw_get<lua_glue::Object>(4);
    lua_glue::Table cache = rawCache.is<lua_glue::Table>()
                                ? rawCache.as<lua_glue::Table>()
                                : lua.create_table();
    if (!rawCache.is<lua_glue::Table>()) {
        proxy.raw_set(4, cache);
    }
    const lua_glue::Object rawEntry = cache.raw_get<lua_glue::Object>(key);
    if (rawEntry.is<lua_glue::Table>()) {
        const lua_glue::Table entry = rawEntry.as<lua_glue::Table>();
        const lua_glue::Object cachedMethod =
            entry.raw_get<lua_glue::Object>(1);
        const lua_glue::Object cachedReceiver =
            entry.raw_get<lua_glue::Object>(2);
        const lua_glue::Object cachedWrapper =
            entry.raw_get<lua_glue::Object>(3);
        if (cachedWrapper.is<lua_glue::Function>() &&
            objectsRawEqual(cachedMethod, method) &&
            objectsRawEqual(cachedReceiver, receiver)) {
            return cachedWrapper;
        }
    }
    lua_glue::Table entry = lua.create_table();
    const lua_glue::Object wrapper = bindMethod(lua, method, receiver);
    entry.raw_set(1, method);
    entry.raw_set(2, receiver);
    entry.raw_set(3, wrapper);
    cache.raw_set(key, entry);
    return wrapper;
}

int superProxyIndex(lua_State* state) {
    return ludork::standard::protectedLuaCallback(state, [&]() -> int {
        if (pushCachedNativeBaseMethod(state)) {
            return 1;
        }
        lua_settop(state, 2);
        lua_glue::StateView lua(state);
        const lua_glue::Table proxy = lua_glue::Read<lua_glue::Table>(state, 1);
        const lua_glue::Object key = lua_glue::Read<lua_glue::Object>(state, 2);
        const lua_glue::Object self = proxy.raw_get<lua_glue::Object>(1);
        const lua_glue::Table actualClass = proxy.raw_get<lua_glue::Table>(2);
        const std::size_t currentIndex = proxy.raw_get<std::size_t>(3);
        const lua_glue::Table mro = getMro(lua, actualClass);
        for (std::size_t index = currentIndex + 1; index <= mro.size();
             ++index) {
            const lua_glue::Object rawType =
                mro.raw_get<lua_glue::Object>(index);
            if (!rawType.is<lua_glue::Table>()) {
                continue;
            }
            const lua_glue::Table type = rawType.as<lua_glue::Table>();
            const lua_glue::Object rawGetters =
                type.raw_get<lua_glue::Object>(protocol::CLASS_GETTERS_FIELD);
            if (rawGetters.is<lua_glue::Table>()) {
                const lua_glue::Object getter =
                    rawGetters.as<lua_glue::Table>().raw_get<lua_glue::Object>(
                        key);
                if (getter.is<lua_glue::Function>()) {
                    getter.push(state);
                    self.push(state);
                    if (ludork::standard::protectedLuaCall(state, 1, 1) !=
                        LUA_OK) {
                        throw std::runtime_error(
                            ludork::standard::luaErrorMessage(state, -1));
                    }
                    return 1;
                }
            }
            lua_glue::Object member = nilObject(lua);
            if (isNativeType(lua, type)) {
                const lua_glue::Object rawBaseMethods =
                    type.raw_get<lua_glue::Object>(CLASS_BASE_METHODS_FIELD);
                if (rawBaseMethods.is<lua_glue::Table>()) {
                    member = rawBaseMethods.as<lua_glue::Table>()
                                 .raw_get<lua_glue::Object>(key);
                }
            }
            if (!member.valid() || member.get_type() == lua_glue::Type::Nil) {
                member = rawMember(lua, type, key);
            }
            if (!member.valid() || member.get_type() == lua_glue::Type::Nil) {
                continue;
            }
            if (!member.is<lua_glue::Function>()) {
                member.push(state);
                return 1;
            }
            lua_glue::Object receiver = self;
            if (isNativeType(lua, type) && !isNativeInitializer(type, member)) {
                const lua_glue::Table fields =
                    class_native::getUserFields(lua, self, false);
                lua_glue::Object nativeObject =
                    nativeObjectForType(lua, fields, type);
                if ((nativeObject.get_type() != lua_glue::Type::Userdata)) {
                    nativeObject = ensureDefaultNativeObject(lua, self, type);
                }
                if ((nativeObject.get_type() == lua_glue::Type::Userdata)) {
                    receiver = nativeObject;
                }
            }
            cachedBoundMethod(lua, proxy, key, member, receiver).push(state);
            return 1;
        }
        lua_pushnil(state);
        return 1;
    });
}

lua_glue::Table superProxyMetatable(lua_glue::StateView lua) {
    lua_glue::Table registry = lua.registry();
    const lua_glue::Object rawMetatable =
        registry.raw_get<lua_glue::Object>(SUPER_PROXY_METATABLE_KEY);
    if (rawMetatable.is<lua_glue::Table>()) {
        return rawMetatable.as<lua_glue::Table>();
    }
    lua_glue::Table metatable = lua.create_table();
    metatable.push(lua.lua_state());
    lua_pushcfunction(lua.lua_state(), superProxyIndex);
    lua_setfield(lua.lua_state(), -2, "__index");
    lua_pop(lua.lua_state(), 1);
    registry.raw_set(SUPER_PROXY_METATABLE_KEY, metatable);
    return metatable;
}

lua_glue::Table createSuperProxy(lua_glue::StateView lua,
                                 const lua_glue::Table& currentClass,
                                 const lua_glue::Object& self) {
    const lua_glue::Object rawActualClass = actualClassOf(lua, self);
    if (!rawActualClass.is<lua_glue::Table>()) {
        throw std::invalid_argument("super() requires a class instance");
    }
    const lua_glue::Table actualClass = rawActualClass.as<lua_glue::Table>();
    const lua_glue::Table mro = getMro(lua, actualClass);
    std::size_t currentIndex = 0;
    for (std::size_t index = 1; index <= mro.size(); ++index) {
        const lua_glue::Object rawType = mro[index];
        if (rawType.is<lua_glue::Table>() &&
            objectsRawEqual(rawType.as<lua_glue::Table>(), currentClass)) {
            currentIndex = index;
            break;
        }
    }
    if (currentIndex == 0) {
        throw std::invalid_argument(
            "super() current class is not in the instance MRO");
    }
    lua_glue::Table cache = registryTable(lua, SUPER_PROXY_CACHE_KEY, "k");
    const lua_glue::Object rawInstanceCache =
        cache.raw_get<lua_glue::Object>(self);
    lua_glue::Table instanceCache = rawInstanceCache.is<lua_glue::Table>()
                                        ? rawInstanceCache.as<lua_glue::Table>()
                                        : createWeakTable(lua, "v");
    if (!rawInstanceCache.is<lua_glue::Table>()) {
        cache.raw_set(self, instanceCache);
    }
    const lua_glue::Object rawProxy =
        instanceCache.raw_get<lua_glue::Object>(currentClass);
    if (rawProxy.is<lua_glue::Table>()) {
        return rawProxy.as<lua_glue::Table>();
    }
    lua_glue::Table proxy = lua.create_table();
    proxy.raw_set(1, self);
    proxy.raw_set(2, actualClass);
    proxy.raw_set(3, currentIndex);
    lua_glue::SetMetatable(proxy, superProxyMetatable(lua));
    instanceCache.raw_set(currentClass, proxy);
    return proxy;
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
            if (pushCachedSuperProxy(state)) {
                return 1;
            }
            lua_settop(state, 2);
            createSuperProxy(lua, lua_glue::Read<lua_glue::Table>(state, 1),
                             lua_glue::Read<lua_glue::Object>(state, 2))
                .push(state);
            return 1;
        }
        if (argumentCount != 0 && argumentCount != 1) {
            throw std::invalid_argument(
                "super() expects zero, one, or two arguments");
        }
        lua_glue::Table currentClass = lua.create_table();
        lua_glue::Object inferredSelf = nilObject(lua);
        if (!inferSuperContext(state, currentClass, inferredSelf)) {
            throw std::invalid_argument(
                "super() could not determine the defining class");
        }
        const lua_glue::Object self =
            argumentCount == 1 ? lua_glue::Read<lua_glue::Object>(state, 1)
                               : inferredSelf;
        createSuperProxy(lua, currentClass, self).push(state);
        return 1;
    });
}

}  // namespace ludork::standard::class_runtime::detail

#include "Instance/InstanceRuntime.hpp"

#include "Detail/ClassNativeInterop.hpp"
#include "Detail/Hierarchy.hpp"
#include "Detail/LuaSupport.hpp"
#include "Detail/RuntimeState.hpp"
#include "Detail/TypeQueries.hpp"
#include "Native/NativeRuntime.hpp"

#include <ClassRuntimeProtocol.hpp>
#include <LuaError.hpp>
#include <LuaGlue/LuaGlue.hpp>
#include <LuaInvocation.hpp>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
}

#include <climits>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace ludork::standard::class_runtime::detail {

// ── Native callback support
// ───────────────────────────────────────────────────

bool pushNativeCallbackInstance(lua_State* state) {
    lua_pushvalue(state, lua_upvalueindex(1));
    lua_pushnil(state);
    if (lua_next(state, -2) == 0) {
        lua_pop(state, 1);
        lua_pushnil(state);
        return false;
    }
    lua_pop(state, 1);
    lua_remove(state, -2);
    return true;
}

int nativeCallback(lua_State* state) {
    const int argumentCount = lua_gettop(state);
    ludork::standard::protectedLuaCallback(state, [&]() -> int {
        const char* methodName = lua_tostring(state, lua_upvalueindex(2));
        if (!pushNativeCallbackInstance(state)) {
            lua_pop(state, 1);
            throw std::runtime_error(
                std::string("Native callback owner for '") + methodName +
                "' has been disposed");
        }
        lua_glue::StateView lua(state);
        const lua_glue::Object instance =
            lua_glue::Read<lua_glue::Object>(state, -1);
        const lua_glue::Object rawClass = actualClassOf(lua, instance);
        if (rawClass.is<lua_glue::Table>()) {
            rawClass.push(state);
            pushScriptMember(state, -1, lua_upvalueindex(2));
            lua_remove(state, -2);
        }
        if (!lua_isfunction(state, -1)) {
            throw std::runtime_error(std::string("Native callback method '") +
                                     methodName + "' is not defined");
        }
        lua_insert(state, 1);
        lua_insert(state, 2);
        return 0;
    });
    // The caller already protects this Lua call. Keep C++ temporaries out of
    // the call so Lua can unwind directly to that boundary.
    lua_call(state, argumentCount + 1, LUA_MULTRET);
    return lua_gettop(state);
}

int nativeSelf(lua_State* state) {
    pushNativeCallbackInstance(state);
    return 1;
}

lua_glue::Table nativeCallbacks(lua_glue::StateView lua,
                                const lua_glue::Table& classTable,
                                const lua_glue::Table& nativeType,
                                const lua_glue::Object& instance) {
    lua_State* state = lua.lua_state();
    lua_glue::detail::AccessScope execution(state);
    if (!execution.active() || !lua_checkstack(state, 8)) {
        throw std::runtime_error("Native callback stack cannot grow");
    }
    const lua_glue::StackGuard stack(state);
    const lua_glue::Object rawNames = rawMember(
        lua, nativeType, lua_glue::MakeObject(lua, CLASS_CALLBACKS_FIELD));
    lua_pushcfunction(state, [](lua_State* inner) {
        luaL_checkstack(inner, 16, "Native callback lookup stack cannot grow");
        constexpr int receiver = 1;
        constexpr int names = 2;
        constexpr int mro = 3;
        lua_createtable(inner, 0, 1);
        const int owner = lua_gettop(inner);
        lua_createtable(inner, 0, 1);
        lua_pushliteral(inner, "k");
        lua_setfield(inner, -2, "__mode");
        lua_setmetatable(inner, owner);
        lua_pushvalue(inner, receiver);
        lua_pushboolean(inner, true);
        lua_rawset(inner, owner);
        lua_createtable(inner, 0, 4);
        const int callbacks = lua_gettop(inner);
        lua_pushvalue(inner, owner);
        lua_pushcclosure(inner, nativeSelf, 1);
        lua_setfield(inner, callbacks, "__self");
        if (!lua_istable(inner, names)) {
            return 1;
        }
        pushOverrideBases(inner, mro, true);
        const int last = lua_gettop(inner);
        const auto count = static_cast<lua_Integer>(lua_rawlen(inner, names));
        for (lua_Integer i = 1; i <= count; ++i) {
            lua_settop(inner, last);
            if (lua_rawgeti(inner, names, i) != LUA_TSTRING ||
                pushClassOverride(inner, callbacks + 1, last, -1) !=
                    LUA_TFUNCTION) {
                continue;
            }
            lua_pop(inner, 1);
            lua_pushvalue(inner, owner);
            lua_pushvalue(inner, -2);
            lua_pushcclosure(inner, nativeCallback, 2);
            lua_rawset(inner, callbacks);
        }
        lua_settop(inner, callbacks);
        return 1;
    });
    instance.push(state);
    rawNames.push(state);
    getMro(lua, classTable).push(state);
    lua_glue::ProtectedStackCall(state, 3, 1);
    return lua_glue::Table(state, -1);
}

// ── Native object management
// ──────────────────────────────────────────────────

void NativeInitializerAssignments::replayMethods(
    const lua_glue::Object& previous,
    const lua_glue::Object& replacement) const {
    if (!target.valid()) {
        return;
    }
    for (const auto& [key, value] : target) {
        if (!value.is<lua_glue::Function>() ||
            (written.valid() &&
             written.raw_get<lua_glue::Object>(key).valid())) {
            continue;
        }
        const auto result =
            value.as<lua_glue::Function>()(previous, replacement);
        if (!result.valid()) {
            throw std::runtime_error(result.error());
        }
    }
}

void NativeInitializerAssignments::commit() const {
    if (written.valid()) {
        for (const auto& field : written) {
            target.raw_set(field.first, true);
        }
    }
}

lua_glue::Object invokeNativeFactory(
    lua_glue::StateView lua, const lua_glue::Table& classTable,
    const lua_glue::Table& nativeType, const lua_glue::Object& instance,
    const lua_glue::Object& rawArguments,
    NativeInitializerAssignments& assignments) {
    lua_glue::Object rawFactory =
        nativeType.raw_get<lua_glue::Object>(CLASS_FACTORY_FIELD);
    const bool isClassFactory = rawFactory.is<lua_glue::Function>();
    if (!isClassFactory) {
        rawFactory = nativeType.raw_get<lua_glue::Object>("new");
    }
    if (!rawFactory.is<lua_glue::Function>()) {
        throw std::runtime_error("Native base " +
                                 nativeTypeName(lua, nativeType) +
                                 " has no class factory");
    }
    lua_State* state = lua.lua_state();
    std::vector<lua_glue::Object> arguments;
    if (isClassFactory) {
        arguments.push_back(
            nativeCallbacks(lua, classTable, nativeType, instance));
    }
    if (rawArguments.valid() &&
        rawArguments.get_type() != lua_glue::Type::Nil) {
        if (!rawArguments.is<lua_glue::Table>()) {
            throw std::invalid_argument("Native constructor arguments for " +
                                        nativeTypeName(lua, nativeType) +
                                        " must be a packed table");
        }
        const lua_glue::Table packed = rawArguments.as<lua_glue::Table>();
        const lua_glue::Object rawCount = packed.raw_get<lua_glue::Object>("n");
        const lua_Integer count = rawCount.is<lua_Integer>()
                                      ? rawCount.as<lua_Integer>()
                                      : static_cast<lua_Integer>(packed.size());
        if (count < 0) {
            throw std::invalid_argument(
                "Native constructor argument count cannot be negative");
        }
        if (static_cast<std::uint64_t>(count) >
            static_cast<std::uint64_t>(INT_MAX) - arguments.size()) {
            throw std::length_error(
                "Native constructor argument count overflow");
        }
        arguments.reserve(arguments.size() + static_cast<std::size_t>(count));
        for (lua_Integer index = 1; index <= count; ++index) {
            arguments.push_back(packed.raw_get<lua_glue::Object>(index));
        }
    }
    lua_glue::Table scope;
    lua_glue::Object previousScope;
    if (arguments.size() == (isClassFactory ? 2U : 1U) &&
        arguments.back().is<lua_glue::Table>()) {
        const auto target = class_native::getObjectMetatable(lua, instance)
                                .raw_get<lua_glue::Object>(
                                    protocol::INITIALIZER_ASSIGNMENTS_FIELD);
        if (target.is<lua_glue::Table>()) {
            assignments.target = target.as<lua_glue::Table>();
            scope = lua.create_table();
            scope.raw_set(1, arguments.back());
            previousScope = lua.registry().raw_get<lua_glue::Object>(
                TABLE_INITIALIZER_SCOPE_KEY);
            lua.registry().raw_set(TABLE_INITIALIZER_SCOPE_KEY, scope);
        }
    }
    const int stackBase = lua_gettop(state);
    const auto restore = [&]() {
        lua_settop(state, stackBase);
        if (scope.valid()) {
            lua.registry().raw_set(TABLE_INITIALIZER_SCOPE_KEY, previousScope);
        }
    };
    lua_glue::Object nativeObject;
    try {
        const int resultCount = ludork::standard::invokeLuaFunction(
            state, rawFactory, arguments, "native class factory arguments");
        nativeObject = resultCount == 0 ? nilObject(lua)
                                        : lua_glue::Read<lua_glue::Object>(
                                              state, stackBase + 1);
    } catch (...) {
        restore();
        throw;
    }
    restore();
    if (nativeObject.get_type() != lua_glue::Type::Userdata) {
        throw std::runtime_error("Native class factory for " +
                                 nativeTypeName(lua, nativeType) +
                                 " did not return userdata");
    }
    if (scope.valid()) {
        const auto fields = scope.raw_get<lua_glue::Object>(nativeObject);
        if (fields.is<lua_glue::Table>()) {
            assignments.written = fields.as<lua_glue::Table>();
        }
    }
    return nativeObject;
}

// Validate every native ancestor before publishing any of its aliases.
void addNativeObject(lua_glue::StateView lua, lua_glue::Table nativeObjects,
                     const lua_glue::Table& root,
                     const lua_glue::Object& nativeObject,
                     const lua_glue::Object& previous = {}) {
    lua_State* state = lua.lua_state();
    lua_glue::detail::AccessScope execution(state);
    if (!execution.active() || !lua_checkstack(state, 8)) {
        throw std::runtime_error(
            "Native object registration stack unavailable");
    }
    const lua_glue::StackGuard stack(state);
    lua_pushcfunction(state, [](lua_State* inner) {
        constexpr int mro = 1;
        constexpr int objects = 2;
        constexpr int object = 3;
        constexpr int oldObject = 4;
        const auto count = lua_rawlen(inner, mro);
        if (count > INT_MAX - 12) {
            return luaL_error(inner, "Native hierarchy is too large");
        }
        luaL_checkstack(inner, static_cast<int>(count) + 8,
                        "Native object registration stack cannot grow");
        const int firstName = lua_gettop(inner) + 1;
        for (lua_Integer i = 1; i <= static_cast<lua_Integer>(count); ++i) {
            if (lua_rawgeti(inner, mro, i) != LUA_TTABLE) {
                lua_pop(inner, 1);
                continue;
            }
            const int type = lua_gettop(inner);
            if (!pushAcceptedNativeTypeInfo(inner, type, object)) {
                return 1;
            }
            lua_pushliteral(inner, "name");
            if (lua_rawget(inner, -2) != LUA_TSTRING) {
                return luaL_error(
                    inner, "Native class is missing its qualified type name");
            }
            lua_replace(inner, type);
            lua_settop(inner, type);
        }
        const int lastName = lua_gettop(inner);
        for (int i = firstName; i <= lastName; ++i) {
            lua_pushvalue(inner, i);
            const bool assign = lua_rawget(inner, objects) == LUA_TNIL ||
                                lua_rawequal(inner, -1, oldObject);
            lua_pop(inner, 1);
            if (assign) {
                lua_pushvalue(inner, i);
                lua_pushvalue(inner, object);
                lua_rawset(inner, objects);
            }
        }
        return 0;
    });
    getNativeMro(lua, root).push(state);
    nativeObjects.push(state);
    nativeObject.push(state);
    previous.push(state);
    lua_glue::ProtectedStackCall(state, 4, 1);
    if (lua_istable(state, -1)) {
        throw std::runtime_error(
            "Native factory for " + nativeTypeName(lua, root) +
            " does not implement " +
            nativeTypeName(lua, lua_glue::Table(state, -1)));
    }
}

void removeNativeObject(lua_glue::StateView lua, lua_glue::Table nativeObjects,
                        const lua_glue::Table& root,
                        const lua_glue::Object& nativeObject) {
    const lua_glue::Table nativeMro = getNativeMro(lua, root);
    for (std::size_t index = 1; index <= nativeMro.size(); ++index) {
        const lua_glue::Object rawType = nativeMro[index];
        if (!rawType.is<lua_glue::Table>()) {
            continue;
        }
        const std::string name =
            nativeTypeName(lua, rawType.as<lua_glue::Table>());
        const lua_glue::Object current =
            nativeObjects.raw_get<lua_glue::Object>(name);
        if (objectsRawEqual(current, nativeObject)) {
            nativeObjects.raw_set(name, lua_glue::nil);
        }
    }
}

void registerNativeOwner(lua_glue::StateView lua,
                         const lua_glue::Object& nativeObject,
                         const lua_glue::Object& instance) {
    registryTable(lua, NATIVE_OWNERS_KEY, "kv").raw_set(nativeObject, instance);
    registerNativePointerOwner(lua, nativeObject, instance);
}

void unregisterNativeOwner(lua_glue::StateView lua,
                           const lua_glue::Object& nativeObject,
                           const lua_glue::Object& owner) {
    lua_glue::Table owners = registryTable(lua, NATIVE_OWNERS_KEY, "kv");
    const lua_glue::Object current =
        owners.raw_get<lua_glue::Object>(nativeObject);
    if (!objectsRawEqual(current, owner)) {
        return;
    }
    owners.raw_set(nativeObject, lua_glue::nil);
    unregisterNativePointerOwner(lua, nativeObject, owner);
}

void clearNativeMethodCaches(lua_glue::StateView lua,
                             const lua_glue::Object& instance,
                             lua_glue::Table fields) {
    fields.raw_set(NATIVE_METHOD_CACHE_FIELD, lua_glue::nil);
    fields.raw_set(FAST_INDEX_CACHE_FIELD, lua_glue::nil);
    registryTable(lua, SUPER_PROXY_CACHE_KEY, "k")
        .raw_set(instance, lua_glue::nil);
}

lua_glue::Table nativeRootsUnderConstruction(lua_glue::StateView lua,
                                             lua_glue::Table fields) {
    const lua_glue::Object rawRoots =
        fields.raw_get<lua_glue::Object>(NATIVE_CONSTRUCTING_ROOTS_FIELD);
    if (rawRoots.is<lua_glue::Table>()) {
        return rawRoots.as<lua_glue::Table>();
    }
    lua_glue::Table roots = lua.create_table();
    fields.raw_set(NATIVE_CONSTRUCTING_ROOTS_FIELD, roots);
    return roots;
}

void beginNativeRootConstruction(lua_glue::StateView lua,
                                 lua_glue::Table fields,
                                 const lua_glue::Table& root) {
    lua_glue::Table roots = nativeRootsUnderConstruction(lua, fields);
    const lua_glue::Object active = roots.raw_get<lua_glue::Object>(root);
    if (active.is<bool>() && active.as<bool>()) {
        throw std::runtime_error("Recursive native root construction for " +
                                 nativeTypeName(lua, root));
    }
    roots.raw_set(root, true);
}

void endNativeRootConstruction(lua_glue::Table fields,
                               const lua_glue::Table& root) {
    const lua_glue::Object rawRoots =
        fields.raw_get<lua_glue::Object>(NATIVE_CONSTRUCTING_ROOTS_FIELD);
    if (!rawRoots.is<lua_glue::Table>()) {
        return;
    }
    lua_glue::Table roots = rawRoots.as<lua_glue::Table>();
    roots.raw_set(root, lua_glue::nil);
    if (tableIsEmpty(roots)) {
        fields.raw_set(NATIVE_CONSTRUCTING_ROOTS_FIELD, lua_glue::nil);
    }
}

lua_glue::Object constructNativeRoot(lua_glue::StateView lua,
                                     const lua_glue::Table& classTable,
                                     const lua_glue::Object& instance,
                                     const lua_glue::Table& root,
                                     const lua_glue::Object& arguments) {
    lua_glue::Table fields = class_native::getUserFields(lua, instance, false);
    const lua_glue::Object rawObjects =
        fields.raw_get<lua_glue::Object>(protocol::NATIVE_OBJECTS_FIELD);
    const lua_glue::Object rawInstanceId =
        fields.raw_get<lua_glue::Object>(INSTANCE_ID_FIELD);
    if (!rawObjects.is<lua_glue::Table>() || !rawInstanceId.is<std::size_t>()) {
        throw std::runtime_error(
            "Composite instance has incomplete native state");
    }
    lua_glue::Table nativeObjects = rawObjects.as<lua_glue::Table>();
    beginNativeRootConstruction(lua, fields, root);
    lua_glue::Object nativeObject = nilObject(lua);
    NativeShadowSnapshot shadowSnapshot;
    try {
        NativeInitializerAssignments assignments;
        nativeObject = invokeNativeFactory(lua, classTable, root, instance,
                                           arguments, assignments);
        addNativeObject(lua, nativeObjects, root, nativeObject);
        registerNativeOwner(lua, nativeObject, instance);
        syncNativeRootDefaults(lua, classTable, instance, root, nativeObject,
                               assignments.written, shadowSnapshot);
        assignments.commit();
    } catch (...) {
        if ((nativeObject.get_type() == lua_glue::Type::Userdata)) {
            removeNativeObject(lua, nativeObjects, root, nativeObject);
            unregisterNativeOwner(lua, nativeObject, instance);
        }
        restoreNativeShadows(fields, shadowSnapshot);
        endNativeRootConstruction(fields, root);
        clearNativeMethodCaches(lua, instance, fields);
        throw;
    }
    endNativeRootConstruction(fields, root);
    clearNativeMethodCaches(lua, instance, fields);
    return nativeObject;
}

namespace {

int nativeBaseInitializer(lua_State* state) {
    return ludork::standard::protectedLuaCallback(state, [&]() -> int {
        lua_glue::StateView lua(state);
        if (lua_gettop(state) < 1) {
            throw std::invalid_argument(
                "Native base initialiser requires a class instance");
        }
        const lua_glue::Table nativeType =
            lua_glue::Read<lua_glue::Table>(state, lua_upvalueindex(1));
        const lua_glue::Object instance =
            lua_glue::Read<lua_glue::Object>(state, 1);
        if (!isCompositeInstance(lua, instance)) {
            throw std::invalid_argument(
                "Native base initialiser requires a composite class instance");
        }
        lua_glue::Table fields =
            class_native::getUserFields(lua, instance, false);
        const lua_glue::Object rawInitializing =
            fields.raw_get<lua_glue::Object>(NATIVE_INITIALIZING_FIELD);
        if (!rawInitializing.is<bool>() || !rawInitializing.as<bool>()) {
            throw std::runtime_error(
                "Native base initialisers may only run during class "
                "construction");
        }
        const lua_glue::Object rawClass =
            fields.raw_get<lua_glue::Object>(CLASS_FIELD);
        if (!rawClass.is<lua_glue::Table>()) {
            throw std::runtime_error("Composite instance has no class");
        }
        const lua_glue::Table classTable = rawClass.as<lua_glue::Table>();
        bool knownRoot = false;
        for (const lua_glue::Table& root : nativeRoots(lua, classTable)) {
            if (objectsRawEqual(root, nativeType)) {
                knownRoot = true;
                break;
            }
        }
        if (!knownRoot) {
            throw std::invalid_argument(
                "Native initialiser target is not an exact class root");
        }
        const lua_glue::Object rawInitialized =
            fields.raw_get<lua_glue::Object>(CLASS_INITIALIZED_ROOTS_FIELD);
        lua_glue::Table initialized = rawInitialized.is<lua_glue::Table>()
                                          ? rawInitialized.as<lua_glue::Table>()
                                          : lua.create_table();
        if (!rawInitialized.is<lua_glue::Table>()) {
            fields.raw_set(CLASS_INITIALIZED_ROOTS_FIELD, initialized);
        }
        const lua_glue::Object alreadyInitialized =
            initialized.raw_get<lua_glue::Object>(nativeType);
        if (alreadyInitialized.is<bool>() && alreadyInitialized.as<bool>()) {
            throw std::runtime_error(
                "Native base initialiser was called twice for " +
                nativeTypeName(lua, nativeType));
        }
        const lua_glue::Object rawObjects =
            fields.raw_get<lua_glue::Object>(protocol::NATIVE_OBJECTS_FIELD);
        if (!rawObjects.is<lua_glue::Table>()) {
            throw std::runtime_error(
                "Composite instance has no native object map");
        }
        lua_glue::Table nativeObjects = rawObjects.as<lua_glue::Table>();
        const lua_glue::Object previous =
            nativeObjects.raw_get<lua_glue::Object>(
                nativeTypeName(lua, nativeType));
        const int argumentCount = lua_gettop(state) - 1;
        if ((previous.get_type() == lua_glue::Type::Userdata) &&
            argumentCount == 0) {
            initialized.raw_set(nativeType, true);
            return 0;
        }
        lua_glue::Table arguments = lua.create_table();
        arguments.raw_set("n", argumentCount);
        for (int index = 0; index < argumentCount; ++index) {
            arguments.raw_set(
                index + 1, lua_glue::Read<lua_glue::Object>(state, index + 2));
        }
        if ((previous.get_type() != lua_glue::Type::Userdata)) {
            constructNativeRoot(lua, classTable, instance, nativeType,
                                arguments);
            initialized.raw_set(nativeType, true);
            return 0;
        }
        const lua_glue::Object rawInstanceId =
            fields.raw_get<lua_glue::Object>(INSTANCE_ID_FIELD);
        if (!rawInstanceId.is<std::size_t>()) {
            throw std::runtime_error(
                "Composite instance has no native instance id");
        }
        beginNativeRootConstruction(lua, fields, nativeType);
        lua_glue::Object nativeObject = nilObject(lua);
        NativeShadowSnapshot shadowSnapshot;
        bool replaced = false;
        try {
            NativeInitializerAssignments assignments;
            nativeObject = invokeNativeFactory(
                lua, classTable, nativeType, instance, arguments, assignments);
            addNativeObject(lua, nativeObjects, nativeType, nativeObject,
                            previous);
            replaced = true;
            registerNativeOwner(lua, nativeObject, instance);
            syncNativeRootDefaults(lua, classTable, instance, nativeType,
                                   nativeObject, assignments.written,
                                   shadowSnapshot);
            replayNativeDirtyProperties(lua, fields, nativeType, previous,
                                        nativeObject, assignments.target);
            assignments.replayMethods(previous, nativeObject);
            assignments.commit();
        } catch (...) {
            if (replaced) {
                addNativeObject(lua, nativeObjects, nativeType, previous,
                                nativeObject);
                unregisterNativeOwner(lua, nativeObject, instance);
                registerNativeOwner(lua, previous, instance);
            }
            restoreNativeShadows(fields, shadowSnapshot);
            endNativeRootConstruction(fields, nativeType);
            clearNativeMethodCaches(lua, instance, fields);
            throw;
        }
        unregisterNativeOwner(lua, previous, instance);
        registerNativeOwner(lua, nativeObject, instance);
        endNativeRootConstruction(fields, nativeType);
        clearNativeMethodCaches(lua, instance, fields);
        initialized.raw_set(nativeType, true);
        return 0;
    });
}

}  // namespace

void ensureNativeInitializer(lua_glue::StateView lua,
                             lua_glue::Table nativeType) {
    const lua_glue::Object rawFactory =
        nativeType.raw_get<lua_glue::Object>(CLASS_FACTORY_FIELD);
    const lua_glue::Object rawNew = nativeType.raw_get<lua_glue::Object>("new");
    if (!rawFactory.is<lua_glue::Function>() &&
        !rawNew.is<lua_glue::Function>()) {
        return;
    }
    lua_glue::Object initializer =
        nativeType.raw_get<lua_glue::Object>(NATIVE_INITIALIZER_FIELD);
    if (!initializer.is<lua_glue::Function>()) {
        nativeType.push(lua.lua_state());
        lua_pushcclosure(lua.lua_state(), nativeBaseInitializer, 1);
        initializer = lua_glue::Read<lua_glue::Object>(lua.lua_state(), -1);
        lua_pop(lua.lua_state(), 1);
        nativeType.raw_set(NATIVE_INITIALIZER_FIELD, initializer);
    }
    const lua_glue::Object existing =
        nativeType.raw_get<lua_glue::Object>("init");
    if (!existing.valid() || existing.get_type() == lua_glue::Type::Nil) {
        nativeType.raw_set("init", initializer);
    }
}

}  // namespace ludork::standard::class_runtime::detail

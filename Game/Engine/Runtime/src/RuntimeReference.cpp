#include <Runtime/RuntimeReference.hpp>
#include <ClassRuntimeProtocol.hpp>
#include <LudorkRuntimeBinding/RegistryReference.hpp>
#include <Cast.hpp>
#include <cstdint>
#include <JsonRuntimeProtocol.hpp>
#include <Runtime/RuntimeObject.hpp>

#include "LuaServices/RuntimeBindingTraits.hpp"
#include "LuaServices/RuntimeReferenceConversion.hpp"
#include <Runtime/Detail/RuntimeServices.hpp>
#include <Runtime/RuntimeSession.hpp>
#include <Runtime/ScriptStore.hpp>
#include <ClassServices.hpp>
#include <LuaInvocation.hpp>
#include <LuaError.hpp>
#include <LudorkRuntimeBinding/DynamicValueCodec.hpp>

extern "C" {
#include <lua.h>
}

#include <LuaGlue/LuaGlue.hpp>

ludork::runtime::binding::LuaRegistryReferenceOwner::
    ~LuaRegistryReferenceOwner() = default;

namespace ludork::runtime::reference {
namespace {

lua_glue::Object write(lua_glue::StateView lua, const RuntimeValue& value) {
    return binding::writeLuaValue(lua, value);
}

// Keep short-lived metadata keys and values on the active VM stack.
void pushFieldValue(lua_State* state, const RuntimeValue& value) {
    if (value.isNil()) {
        lua_pushnil(state);
    } else if (const auto* handle = value.getIf<RuntimeHandle>()) {
        const auto* owner =
            ludork::Cast<const binding::LuaRegistryReferenceOwner>(
                handle->identity().get());
        if (owner != nullptr) {
            if (!owner->registryReference().pushUnderExecutionScope(state)) {
                throw std::runtime_error(
                    "Lua registry reference is no longer available");
            }
        } else {
            write(lua_glue::StateView(state), value).push(state);
        }
    } else if (const auto* name = value.getIf<std::string>()) {
        lua_glue::Push(state, *name);
    } else if (const auto* number = value.getIf<std::int64_t>()) {
        lua_pushinteger(state, *number);
    } else if (const auto* number = value.getIf<double>()) {
        lua_pushnumber(state, *number);
    } else if (const auto* flag = value.getIf<bool>()) {
        lua_pushboolean(state, *flag);
    } else {
        write(lua_glue::StateView(state), value).push(state);
    }
}

RuntimeValue readFieldValue(lua_State* state, int index) {
    switch (lua_type(state, index)) {
        case LUA_TNIL:
            return {};
        case LUA_TBOOLEAN:
            return RuntimeValue(lua_toboolean(state, index) != 0);
        case LUA_TNUMBER:
            if (lua_isinteger(state, index)) {
                return RuntimeValue(
                    static_cast<std::int64_t>(lua_tointeger(state, index)));
            }
            return RuntimeValue(
                static_cast<double>(lua_tonumber(state, index)));
        case LUA_TSTRING:
            return RuntimeValue(lua_glue::Read<std::string>(state, index));
        default:
            return detail::readRuntimeReference(
                lua_glue::Read<lua_glue::Object>(state, index));
    }
}

RuntimeHandle capture(const lua_glue::Object& value) {
    return RuntimeHandle(
        binding::readOpaqueIdentity<RuntimeIdentityPtr>(value));
}

const char* weakMode(WeakMode mode) {
    switch (mode) {
        case WeakMode::None:
            return nullptr;
        case WeakMode::Keys:
            return "k";
        case WeakMode::Values:
            return "v";
        case WeakMode::KeysAndValues:
            return "kv";
    }
    throw std::invalid_argument("Unknown weak reference mode");
}

RuntimeValue::Array collect(lua_State* state, int base, int count) {
    RuntimeValue::Array values;
    values.reserve(static_cast<std::size_t>(count));
    for (int index = 1; index <= count; ++index) {
        values.push_back(readFieldValue(state, base + index));
    }
    return values;
}

}  // namespace

void pushValue(lua_State* state, const RuntimeValue& value) {
    ludork::standard::LuaExecutionScope execution(state);
    if (!execution.active()) {
        throw std::runtime_error(
            "Runtime value requires its owning Lua VM logic thread");
    }
    write(lua_glue::StateView(state), value).push(state);
}

RuntimeHandle intern(const RuntimeValue& value) {
    if (const RuntimeHandle* handle = value.getIf<RuntimeHandle>()) {
        return *handle;
    }
    if (value.isNil()) {
        return {};
    }
    RuntimeScope scope;
    return capture(write(lua_glue::StateView(scope.state()), value));
}

RuntimeData data(const RuntimeValue& value) {
    return value.getIf<RuntimeHandle>() == nullptr ? value.toData()
                                                   : snapshot(value).toData();
}

RuntimeValue retain(const RuntimeValue& value) {
    RuntimeScope scope;
    if (detail::isScalarData(value)) {
        return value;
    }
    const lua_glue::Object raw =
        write(lua_glue::StateView(scope.state()), value);
    if (value.getIf<RuntimeHandle>() != nullptr &&
        raw.get_type() != lua_glue::Type::None &&
        raw.get_type() != lua_glue::Type::Nil &&
        raw.get_type() != lua_glue::Type::Boolean &&
        raw.get_type() != lua_glue::Type::Number &&
        raw.get_type() != lua_glue::Type::String) {
        return value;
    }
    return detail::readRuntimeReference(raw);
}

RuntimeValue snapshot(const RuntimeValue& value) {
    RuntimeScope scope;
    if (detail::isScalarData(value)) {
        return value;
    }
    return binding::readLuaValue<RuntimeValue>(
        write(lua_glue::StateView(scope.state()), value));
}

std::optional<RuntimeValue::Array> arrayValues(const RuntimeValue& value) {
    if (const auto values = value.view().array()) {
        return values->toArray();
    }
    if (const auto values = value.view().map()) {
        return values->empty() ? std::optional(RuntimeValue::Array{})
                               : std::nullopt;
    }
    RuntimeScope scope;
    lua_State* state = scope.state();
    lua_glue::StateView lua(state);
    const lua_glue::Object raw = write(lua, value);
    if (raw.get_type() != lua_glue::Type::Table) {
        return std::nullopt;
    }
    if (binding::luaValueHasMetatable(raw)) {
        const lua_glue::Object metatable =
            lua_glue::MakeObject(lua, detail::objectMetatable(lua, raw));
        bool jsonArray = false;
        for (const char* key : {ludork::standard::json_runtime::protocol::
                                    JSON_ARRAY_METATABLE_KEY,
                                ludork::standard::json_runtime::protocol::
                                    JSON_EMPTY_ARRAY_METATABLE_KEY}) {
            const lua_glue::Object known =
                lua.registry().raw_get<lua_glue::Object>(key);
            auto pushedMetatable = lua_glue::PushGuard(metatable);
            auto pushedKnown = lua_glue::PushGuard(known);
            if (lua_rawequal(state, pushedMetatable.index(),
                             pushedKnown.index())) {
                jsonArray = true;
                break;
            }
        }
        if (!jsonArray) {
            return std::nullopt;
        }
    }
    const lua_glue::Table table = raw.as<lua_glue::Table>();
    std::size_t length = 0;
    if (!binding::dynamicTableIsArray<RuntimeValue>(table, length) &&
        table.begin() != table.end()) {
        return std::nullopt;
    }
    RuntimeValue::Array result;
    result.reserve(length);
    for (std::size_t index = 1; index <= length; ++index) {
        const lua_glue::Object item = table.raw_get<lua_glue::Object>(index);
        result.push_back(binding::isJsonNull(item)
                             ? RuntimeValue()
                             : detail::readRuntimeReference(item));
    }
    return result;
}

std::optional<RuntimeValue::Map> mapValues(const RuntimeValue& value) {
    if (const auto values = value.view().map()) {
        return values->toMap();
    }
    if (const auto values = value.view().array()) {
        return values->empty() ? std::optional(RuntimeValue::Map{})
                               : std::nullopt;
    }
    RuntimeScope scope;
    const lua_glue::Object raw =
        write(lua_glue::StateView(scope.state()), value);
    if (raw.get_type() != lua_glue::Type::Table ||
        binding::luaValueHasMetatable(raw)) {
        return std::nullopt;
    }
    const lua_glue::Table table = raw.as<lua_glue::Table>();
    std::size_t length = 0;
    if (binding::dynamicTableIsArray<RuntimeValue>(table, length)) {
        return length == 0 ? std::optional(RuntimeValue::Map{}) : std::nullopt;
    }
    RuntimeValue::Map result;
    for (const auto& [key, item] : table) {
        if (key.get_type() != lua_glue::Type::String) {
            return std::nullopt;
        }
        result.emplace(key.as<std::string>(),
                       binding::isJsonNull(item)
                           ? RuntimeValue()
                           : detail::readRuntimeReference(item));
    }
    return result;
}

RuntimeIdentityPtr identity(const RuntimeValue& value) {
    if (value.isNil()) {
        return nullptr;
    }
    RuntimeScope scope;
    return binding::readOpaqueIdentity<RuntimeIdentityPtr>(
        write(lua_glue::StateView(scope.state()), value));
}

std::shared_ptr<RuntimeObject> object(const RuntimeValue& value) {
    RuntimeScope scope;
    std::shared_ptr<RuntimeObject> result;
    if (!binding::tryReadSharedPointer(
            write(lua_glue::StateView(scope.state()), value), result)) {
        return nullptr;
    }
    return result;
}

RuntimeHandle table(WeakMode mode) {
    RuntimeScope scope;
    lua_glue::StateView lua(scope.state());
    const char* weak = weakMode(mode);
    return capture(lua_glue::MakeObject(
        lua, weak == nullptr ? lua.create_table()
                             : detail::createWeakTable(lua, weak)));
}

RuntimeHandle globals() {
    RuntimeScope scope;
    lua_glue::StateView lua(scope.state());
    return capture(lua_glue::MakeObject(lua, lua.globals()));
}

RuntimeHandle registry() {
    RuntimeScope scope;
    lua_glue::StateView lua(scope.state());
    return capture(lua_glue::MakeObject(lua, lua.registry()));
}

RuntimeHandle registryTable(const std::string& key, WeakMode mode) {
    RuntimeScope scope;
    lua_glue::StateView lua(scope.state());
    return capture(lua_glue::MakeObject(
        lua, detail::registryTable(lua, key.c_str(), weakMode(mode))));
}

RuntimeValue get(const RuntimeHandle& target, const RuntimeValue& key) {
    RuntimeScope scope;
    lua_glue::StateView lua(scope.state());
    return detail::readRuntimeReference(
        detail::runtimeIndex(lua, write(lua, target), write(lua, key), false));
}

RuntimeValue rawGet(const RuntimeHandle& target, const RuntimeValue& key) {
    RuntimeScope scope;
    lua_State* state = scope.state();
    const lua_glue::StackGuard stack(state);
    standard::ensureLuaStack(state, 5, "runtime raw lookup");
    pushFieldValue(state, target);
    if (lua_type(state, -1) == LUA_TUSERDATA) {
        lua_getiuservalue(state, -1, 1);
    }
    if (!lua_istable(state, -1)) {
        return {};
    }
    pushFieldValue(state, key);
    lua_rawget(state, -2);
    return readFieldValue(state, -1);
}

void set(const RuntimeHandle& target, const RuntimeValue& key,
         const RuntimeValue& value) {
    RuntimeScope scope;
    lua_glue::StateView lua(scope.state());
    detail::runtimeAssign(lua, write(lua, target), write(lua, key),
                          write(lua, value), false);
}

void rawSet(const RuntimeHandle& target, const RuntimeValue& key,
            const RuntimeValue& value) {
    RuntimeScope scope;
    lua_State* state = scope.state();
    const lua_glue::StackGuard stack(state);
    standard::ensureLuaStack(state, 6, "runtime raw assignment");
    lua_pushcfunction(state, [](lua_State* inner) {
        lua_rawset(inner, 1);
        return 0;
    });
    pushFieldValue(state, target);
    if (!lua_istable(state, -1)) {
        throw std::invalid_argument("Raw assignment requires a table");
    }
    pushFieldValue(state, key);
    pushFieldValue(state, value);
    lua_glue::ProtectedStackCall(state, 3, 0);
}

Entries entries(const RuntimeHandle& target) {
    RuntimeScope scope;
    lua_glue::StateView lua(scope.state());
    const lua_glue::Object raw = write(lua, target);
    if (!raw.is<lua_glue::Table>()) {
        throw std::invalid_argument("Runtime entries require a table");
    }
    Entries result;
    for (const auto& entry : raw.as<lua_glue::Table>()) {
        result.emplace_back(detail::readRuntimeReference(entry.first),
                            detail::readRuntimeReference(entry.second));
    }
    return result;
}

RuntimeValue::Array keys(const RuntimeHandle& target,
                         RuntimeReflectionFacade::RuntimeLookupMode mode) {
    RuntimeScope scope;
    lua_glue::StateView lua(scope.state());
    RuntimeValue::Array result;
    for (const lua_glue::Object& key : detail::runtimeKeys(
             lua, write(lua, target),
             mode == RuntimeReflectionFacade::RuntimeLookupMode::Own)) {
        result.push_back(detail::readRuntimeReference(key));
    }
    return result;
}

std::size_t length(const RuntimeHandle& target) {
    RuntimeScope scope;
    const lua_glue::Object raw =
        write(lua_glue::StateView(scope.state()), target);
    if (!raw.is<lua_glue::Table>()) {
        throw std::invalid_argument("Runtime length requires a table");
    }
    return raw.as<lua_glue::Table>().size();
}

std::string kind(const RuntimeValue& value) {
    return runtimeReflection().kind(value);
}

bool hasMetatable(const RuntimeHandle& value) {
    RuntimeScope scope;
    lua_State* state = scope.state();
    write(lua_glue::StateView(state), value).push(state);
    const bool present = lua_getmetatable(state, -1) != 0;
    lua_pop(state, present ? 2 : 1);
    return present;
}

RuntimeHandle metatable(const RuntimeHandle& value) {
    RuntimeScope scope;
    lua_glue::StateView lua(scope.state());
    return capture(lua_glue::MakeObject(
        lua, detail::objectMetatable(lua, write(lua, value))));
}

void setMetatable(const RuntimeHandle& value,
                  const RuntimeHandle& valueMetatable) {
    RuntimeScope scope;
    lua_State* state = scope.state();
    const lua_glue::Object target = write(lua_glue::StateView(state), value);
    const lua_glue::Object meta =
        write(lua_glue::StateView(state), valueMetatable);
    if (!target.is<lua_glue::Table>() || !meta.is<lua_glue::Table>()) {
        throw std::invalid_argument(
            "Runtime metatable assignment requires tables");
    }
    target.push(state);
    meta.push(state);
    lua_setmetatable(state, -2);
    lua_pop(state, 1);
}

bool isCallable(const RuntimeValue& value) {
    if (isFunction(value)) {
        return true;
    }
    const std::string type = kind(value);
    return (type == "table" || type == "userdata") &&
           isFunction(rawGet(
               metatable(ludork::runtime::reference::intern(value)), "__call"));
}

RuntimeValue::Array invoke(const RuntimeHandle& callable,
                           const RuntimeValue::Array& arguments) {
    RuntimeScope scope;
    lua_glue::StateView lua(scope.state());
    if (!isCallable(callable)) {
        throw std::invalid_argument("Runtime value is not callable");
    }
    std::vector<lua_glue::Object> values;
    values.reserve(arguments.size());
    for (const RuntimeValue& argument : arguments) {
        values.push_back(write(lua, argument));
    }
    const int base = lua_gettop(scope.state());
    try {
        const int count = ludork::standard::invokeLuaFunction(
            scope.state(), write(lua, callable), values,
            "runtime reference arguments");
        RuntimeValue::Array result = collect(scope.state(), base, count);
        lua_settop(scope.state(), base);
        return result;
    } catch (...) {
        lua_settop(scope.state(), base);
        throw;
    }
}

RuntimeHandle callback(Callback function) {
    RuntimeScope scope;
    lua_glue::StateView lua(scope.state());
    auto wrapper = [function = std::move(function)](
                       lua_glue::ThisState state,
                       lua_glue::Arguments arguments) {
        standard::LuaExecutionScope execution(state);
        if (!execution.active()) {
            throw std::runtime_error("Lua runtime session is stopping");
        }
        RuntimeValue::Array values;
        values.reserve(arguments.size());
        for (const auto& argument : arguments) {
            values.push_back(
                detail::readRuntimeReference(argument.get<lua_glue::Object>()));
        }
        const RuntimeValue::Array results = function(values);
        lua_glue::MultipleResults output;
        output.reserve(results.size());
        for (const RuntimeValue& result : results) {
            output.push_back(write(lua_glue::StateView(state), result));
        }
        return output;
    };
    return capture(lua_glue::MakeObject(lua, std::move(wrapper)));
}

std::vector<std::string> functionParameterNames(const RuntimeValue& method) {
    std::vector<std::string> names;
    if (!isFunction(method)) {
        return names;
    }
    const RuntimeValue rawDebug = rawGet(globals(), "debug");
    if (!isTable(rawDebug)) {
        return names;
    }
    const RuntimeValue debug = rawDebug;
    const RuntimeValue rawGetInfo =
        rawGet(ludork::runtime::reference::intern(debug), "getinfo");
    const RuntimeValue rawGetLocal =
        rawGet(ludork::runtime::reference::intern(debug), "getlocal");
    if (!isFunction(rawGetInfo) || !isFunction(rawGetLocal)) {
        return names;
    }
    RuntimeValue getInfo = rawGetInfo;
    RuntimeValue::Array infoResult =
        invoke(ludork::runtime::reference::intern(getInfo),
               {makeValue(method), makeValue("u")});
    const RuntimeValue rawInfo = first(infoResult);
    if (!isTable(rawInfo)) {
        return names;
    }
    const RuntimeValue rawCount =
        rawGet(ludork::runtime::reference::intern(rawInfo), "nparams");
    const std::size_t count =
        is<std::size_t>(rawCount) ? as<std::size_t>(rawCount) : 0;
    RuntimeValue getLocal = rawGetLocal;
    names.reserve(count);
    for (std::size_t index = 1; index <= count; ++index) {
        RuntimeValue::Array localResult =
            invoke(ludork::runtime::reference::intern(getLocal),
                   {makeValue(method), makeValue(index)});

        if (localResult.size() == 0) {
            continue;
        }
        const RuntimeValue rawName = first(localResult);
        if (!is<std::string>(rawName)) {
            continue;
        }
        const std::string name = as<std::string>(rawName);
        if (name != "self") {
            names.push_back(name);
        }
    }
    return names;
}

std::optional<FunctionSource> functionSource(const RuntimeValue& callable) {
    if (!isFunction(callable)) {
        return std::nullopt;
    }
    const RuntimeValue debug = rawGet(globals(), "debug");
    if (!isTable(debug)) {
        return std::nullopt;
    }
    const RuntimeValue getInfo =
        rawGet(ludork::runtime::reference::intern(debug), "getinfo");
    if (!isFunction(getInfo)) {
        return std::nullopt;
    }
    const RuntimeValue info =
        first(invoke(ludork::runtime::reference::intern(getInfo),
                     {callable, makeValue("S")}));
    if (!isTable(info)) {
        return std::nullopt;
    }
    const RuntimeValue what =
        rawGet(ludork::runtime::reference::intern(info), "what");
    const RuntimeValue source =
        rawGet(ludork::runtime::reference::intern(info), "source");
    const RuntimeValue firstLine =
        rawGet(ludork::runtime::reference::intern(info), "linedefined");
    const RuntimeValue lastLine =
        rawGet(ludork::runtime::reference::intern(info), "lastlinedefined");
    if (!is<std::string>(what) || as<std::string>(what) != "Lua" ||
        !is<std::string>(source) || !as<std::string>(source).starts_with('@') ||
        !is<std::size_t>(firstLine) || !is<std::size_t>(lastLine)) {
        return std::nullopt;
    }
    return FunctionSource{as<std::string>(source).substr(1),
                          as<std::size_t>(firstLine),
                          as<std::size_t>(lastLine)};
}

RuntimeValue deepCopy(const RuntimeValue& value) {
    RuntimeScope scope;
    if (detail::isScalarData(value)) {
        return value;
    }
    lua_glue::StateView lua(scope.state());
    return detail::readRuntimeReference(
        standard::class_runtime::deepCopy(lua, write(lua, value)));
}

RuntimeValue requireModule(const std::string& module) {
    RuntimeScope scope;
    return detail::readRuntimeReference(standard::class_runtime::requireModule(
        lua_glue::StateView(scope.state()), module));
}

bool moduleExists(const std::string& module) {
    const RuntimeValue package = rawGet(globals(), "package");
    if (!isTable(package)) {
        return false;
    }
    for (const char* field : {"loaded", "preload"}) {
        const RuntimeValue modules =
            rawGet(ludork::runtime::reference::intern(package), field);
        if (isTable(modules) &&
            !rawGet(ludork::runtime::reference::intern(modules), module)
                 .isNil()) {
            return true;
        }
    }
    if (scriptStore().isConfigured() && scriptStore().hasModule(module)) {
        return true;
    }
    const RuntimeValue search =
        rawGet(ludork::runtime::reference::intern(package), "searchpath");
    if (!isFunction(search)) {
        return false;
    }
    for (const char* field : {"path", "cpath"}) {
        const RuntimeValue path =
            rawGet(ludork::runtime::reference::intern(package), field);
        if (!is<std::string>(path)) {
            continue;
        }
        try {
            if (is<std::string>(
                    first(invoke(ludork::runtime::reference::intern(search),
                                 {makeValue(module), path})))) {
                return true;
            }
        } catch (const std::exception&) {}
    }
    return false;
}

RuntimeValue::Array executeScript(const std::string& path) {
    RuntimeScope scope;
    lua_State* state = scope.state();
    const int base = lua_gettop(state);
    try {
        if (scriptStore().loadFile(state, path) != LUA_OK ||
            standard::protectedLuaCall(state, 0, LUA_MULTRET) != LUA_OK) {
            throw std::runtime_error(standard::luaErrorMessage(state, -1));
        }
        RuntimeValue::Array result =
            collect(state, base, lua_gettop(state) - base);
        lua_settop(state, base);
        return result;
    } catch (...) {
        lua_settop(state, base);
        throw;
    }
}

RuntimeHandle finalizeClass(const RuntimeHandle& definition,
                            const RuntimeHandle& bases) {
    RuntimeScope scope;
    lua_glue::StateView lua(scope.state());
    return capture(lua_glue::MakeObject(
        lua, standard::class_runtime::finalizeClass(
                 write(lua, definition).as<lua_glue::Table>(),
                 write(lua, bases).as<lua_glue::Table>())));
}

RuntimeValue classType(const RuntimeValue& value) {
    RuntimeScope scope;
    lua_glue::StateView lua(scope.state());
    return detail::readRuntimeReference(
        standard::class_runtime::typeOf(lua, write(lua, value)));
}

RuntimeValue::Array classMro(const RuntimeHandle& value) {
    RuntimeScope scope;
    lua_glue::StateView lua(scope.state());
    const lua_glue::Table mro =
        standard::class_runtime::getMroCopy(lua, write(lua, value));
    RuntimeValue::Array result;
    for (std::size_t index = 1; index <= mro.size(); ++index) {
        result.push_back(
            detail::readRuntimeReference(mro.raw_get<lua_glue::Object>(index)));
    }
    return result;
}

RuntimeValue typeMetadata(const RuntimeHandle& value) {
    RuntimeScope scope;
    lua_glue::StateView lua(scope.state());
    return detail::readRuntimeReference(detail::runtimeTypeMetadata(
        lua, write(lua, value).as<lua_glue::Table>()));
}

bool isClass(const RuntimeValue& value) {
    if (!isTable(value)) {
        return false;
    }
    const RuntimeValue marker =
        rawGet(ludork::runtime::reference::intern(value),
               ludork::standard::class_runtime::protocol::CLASS_MARKER_FIELD);
    return is<bool>(marker) && as<bool>(marker);
}

bool isNativeType(const RuntimeValue& value) {
    return isTable(value) && !isClass(value) &&
           isTable(rawGet(
               metatable(ludork::runtime::reference::intern(value)),
               ludork::standard::class_runtime::protocol::CLASS_TYPE_FIELD));
}

bool isInstance(const RuntimeValue& value, const RuntimeValue& type) {
    return runtimeReflection().isInstance(value, type);
}

bool hasOwnField(const RuntimeHandle& target, const RuntimeValue& key) {
    RuntimeScope scope;
    lua_glue::StateView lua(scope.state());
    return standard::class_runtime::hasOwnField(lua, write(lua, target),
                                                write(lua, key));
}

bool rawEqual(const RuntimeValue& left, const RuntimeValue& right) {
    return runtimeReflection().equal(left, right);
}

void setNativeDefaultResolver(Callback resolver) {
    RuntimeScope scope;
    lua_glue::StateView lua(scope.state());
    const RuntimeHandle function = callback(std::move(resolver));
    standard::class_runtime::registerNativeClassDefaultResolver(
        lua, write(lua, function).as<lua_glue::Function>());
}

void clearNativeDefaultResolver(lua_State* state) {
    standard::class_runtime::unregisterNativeClassDefaultResolver(
        lua_glue::StateView(state));
}

}  // namespace ludork::runtime::reference

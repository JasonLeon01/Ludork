#include "BlueprintRuntimeInternal.hpp"
#include "LuaServices/RuntimeBindingTraits.hpp"

#include <Runtime/Detail/RuntimeServices.hpp>
#include <Runtime/RuntimeReference.hpp>
#include <Runtime/RuntimeSession.hpp>
#include <LudorkRuntimeBinding/DynamicValueCodec.hpp>
#include <LudorkRuntimeBinding/FunctionAdapter.hpp>
#include <LudorkRuntimeBinding/ValueCodec.hpp>

#include <LuaInvocation.hpp>
#include <Utf8Path.hpp>
#include <LuaGlue/LuaGlue.hpp>

extern "C" {
#include <lua.h>
}

#include <algorithm>
#include <cstddef>
#include <fstream>
#include <memory>
#include <optional>
#include <regex>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace ludork::runtime::blueprint_detail {

using namespace ludork::runtime::reference;

namespace {

unsigned char descriptorMetatableKey;
using DescriptorOwner = std::shared_ptr<const EventDescriptor>;

DescriptorOwner* descriptorOwner(lua_State* state, int index) {
    if (lua_type(state, index) != LUA_TUSERDATA ||
        lua_rawlen(state, index) != sizeof(DescriptorOwner) ||
        !lua_getmetatable(state, index)) {
        return nullptr;
    }
    lua_rawgetp(state, LUA_REGISTRYINDEX, &descriptorMetatableKey);
    const bool matches = lua_rawequal(state, -1, -2) != 0;
    lua_pop(state, 2);
    return matches ? static_cast<DescriptorOwner*>(lua_touserdata(state, index))
                   : nullptr;
}

int destroyDescriptor(lua_State* state) {
    if (auto* owner = descriptorOwner(state, 1)) {
        std::destroy_at(owner);
    }
    return 0;
}

int allocateDescriptor(lua_State* state) {
    if (lua_rawgetp(state, LUA_REGISTRYINDEX, &descriptorMetatableKey) !=
        LUA_TTABLE) {
        lua_pop(state, 1);
        lua_createtable(state, 0, 2);
        lua_pushliteral(state, "Ludork.Runtime.EventDescriptor");
        lua_setfield(state, -2, "__name");
        lua_pushcfunction(state, destroyDescriptor);
        lua_setfield(state, -2, "__gc");
        lua_pushvalue(state, -1);
        lua_rawsetp(state, LUA_REGISTRYINDEX, &descriptorMetatableKey);
    }
    // Acquire ownership only after Lua has installed the finalizer.
    auto* owner = static_cast<DescriptorOwner*>(
        lua_newuserdatauv(state, sizeof(DescriptorOwner), 1));
    std::construct_at(owner);
    lua_pushvalue(state, -2);
    lua_setmetatable(state, -2);
    lua_pushvalue(state, 1);
    lua_setiuservalue(state, -2, 1);
    return 1;
}

lua_glue::Object storeDescriptor(lua_glue::StateView lua,
                                 const DescriptorOwner& descriptor,
                                 const RuntimeValue& sourceMethod) {
    lua_State* state = lua.lua_state();
    const lua_glue::StackGuard stack(state);
    standard::ensureLuaStack(state, 2, "event descriptor allocation");
    lua_pushcfunction(state, allocateDescriptor);
    binding::writeLuaValue(lua, sourceMethod).push(state);
    lua_glue::ProtectedStackCall(state, 1, 1);
    *static_cast<DescriptorOwner*>(lua_touserdata(state, -1)) = descriptor;
    return lua_glue::Read<lua_glue::Object>(state, -1);
}

DescriptorOwner loadDescriptor(const lua_glue::Object& stored,
                               const RuntimeValue* sourceMethod = nullptr) {
    if (binding::isNil(stored)) {
        return nullptr;
    }
    lua_State* state = stored.lua_state();
    const lua_glue::StackGuard stack(state);
    standard::ensureLuaStack(state, 4, "event descriptor lookup");
    stored.push(state);
    const int descriptor = lua_gettop(state);
    const auto* owner = descriptorOwner(state, descriptor);
    if (owner == nullptr || !*owner) {
        return nullptr;
    }
    if (sourceMethod != nullptr && !(*owner)->metadataFound) {
        lua_getiuservalue(state, descriptor, 1);
        binding::writeLuaValue(lua_glue::StateView(state), *sourceMethod)
            .push(state);
        if (!lua_rawequal(state, -1, -2)) {
            return nullptr;
        }
    }
    return *owner;
}

std::shared_ptr<EventDescriptor> createDescriptor(
    std::vector<std::string> names) {
    auto result = std::make_shared<EventDescriptor>();
    result->parameters = std::move(names);
    result->accepted.insert(result->parameters.begin(),
                            result->parameters.end());
    return result;
}

DescriptorOwner callableRuntimeParameterDescriptor(lua_glue::StateView lua,
                                                   const RuntimeValue& method) {
    if (!isFunction(method)) {
        return createDescriptor({});
    }
    lua_glue::Table cache =
        detail::registryTable(lua, BLUEPRINT_CALLABLE_PARAMETER_CACHE_KEY, "k");
    const auto key = binding::writeLuaValue(lua, method);
    if (DescriptorOwner cached =
            loadDescriptor(cache.raw_get<lua_glue::Object>(key))) {
        return cached;
    }
    DescriptorOwner descriptor =
        createDescriptor(functionParameterNames(method));
    cache.raw_set(key, storeDescriptor(lua, descriptor, RuntimeValue()));
    return descriptor;
}

lua_glue::Table classRuntimeEventCache(lua_glue::StateView lua,
                                       const RuntimeValue& classType) {
    lua_glue::Table cache =
        detail::registryTable(lua, BLUEPRINT_EVENT_DESCRIPTOR_CACHE_KEY, "k");
    const auto key = binding::writeLuaValue(lua, classType);
    const auto cached = cache.raw_get<lua_glue::Object>(key);
    if (cached.is<lua_glue::Table>()) {
        return cached.as<lua_glue::Table>();
    }
    lua_glue::Table result = lua.create_table();
    cache.raw_set(key, result);
    return result;
}

lua_glue::Object buildRuntimeEventDescriptor(lua_glue::StateView lua,
                                             const RuntimeValue& classType,
                                             const std::string& eventName) {
    for (const RuntimeValue& current : classMro(intern(classType))) {
        const RuntimeValue metadata = typeMetadata(intern(current));
        if (!isTable(metadata)) {
            continue;
        }
        const RuntimeValue event = rawGet(intern(metadata), eventName);
        if (!isTable(event)) {
            continue;
        }
        std::vector<std::string> names;
        const RuntimeValue parameters = rawGet(intern(event), "parameters");
        if (isTable(parameters)) {
            const RuntimeHandle list = intern(parameters);
            const std::size_t count = length(list);
            names.reserve(count);
            for (std::size_t index = 1; index <= count; ++index) {
                const RuntimeValue name = rawGet(list, index);
                if (is<std::string>(name)) {
                    names.push_back(as<std::string>(name));
                }
            }
        }
        auto descriptor = createDescriptor(std::move(names));
        descriptor->metadataFound = true;
        return storeDescriptor(lua, descriptor, RuntimeValue());
    }
    const RuntimeValue method = get(intern(classType), eventName);
    return storeDescriptor(lua, callableRuntimeParameterDescriptor(lua, method),
                           method);
}

}  // namespace

std::shared_ptr<const EventDescriptor> runtimeEventDescriptor(
    const RuntimeValue& method, const RuntimeValue& classType,
    const std::string& eventName) {
    RuntimeScope scope;
    const lua_glue::StateView lua(scope.state());
    lua_glue::Table members = classRuntimeEventCache(lua, classType);
    auto stored = members.raw_get<lua_glue::Object>(eventName);
    if (binding::isNil(stored)) {
        stored = buildRuntimeEventDescriptor(lua, classType, eventName);
        members.raw_set(eventName, stored);
    }
    if (auto descriptor = loadDescriptor(stored, &method)) {
        return descriptor;
    }
    return callableRuntimeParameterDescriptor(lua, method);
}

EventArguments eventArguments(const RuntimeValue& keywordArguments) {
    EventArguments result;
    if (isTable(keywordArguments)) {
        for (const auto& [key, value] : entries(intern(keywordArguments))) {
            if (is<std::string>(key)) {
                result.push_back({as<std::string>(key), value});
            }
        }
    }
    return result;
}

void invokeNamedRuntimeMethod(const RuntimeValue& object,
                              const RuntimeValue& method,
                              const RuntimeValue& classType,
                              const std::string& eventName,
                              const EventArguments& values,
                              const RuntimeHandle& keywordSource) {
    if (!isFunction(method)) {
        return;
    }
    const auto descriptor =
        runtimeEventDescriptor(method, classType, eventName);
    if (keywordSource.isNil() &&
        descriptor->parameters.size() == values.size() &&
        (values.empty() ||
         (values.size() == 1 &&
          descriptor->parameters.front() == values.front().name))) {
        RuntimeScope scope;
        lua_State* state = scope.state();
        standard::ensureLuaStack(state, 4, "runtime reference arguments");
        binding::writeLuaValue(lua_glue::StateView(state), method).push(state);
        if (values.empty()) {
            binding::callPushedLuaFunction<void>(state, object);
        } else {
            binding::callPushedLuaFunction<void>(state, object,
                                                 values.front().value);
        }
        return;
    }
    if (!keywordSource.isNil()) {
        for (const RuntimeValue& key : keys(keywordSource)) {
            if (is<std::string>(key) &&
                !descriptor->accepted.contains(as<std::string>(key))) {
                throw std::invalid_argument(
                    "Unexpected blueprint event argument '" +
                    as<std::string>(key) + "'");
            }
        }
    } else {
        for (const BlueprintRuntimeFacade::EventArgument& argument : values) {
            if (!descriptor->accepted.contains(argument.name)) {
                throw std::invalid_argument(
                    "Unexpected blueprint event argument '" + argument.name +
                    "'");
            }
        }
    }
    RuntimeValue::Array arguments{object};
    arguments.reserve(descriptor->parameters.size() + 1);
    for (const std::string& name : descriptor->parameters) {
        if (!keywordSource.isNil()) {
            arguments.push_back(get(keywordSource, name));
            continue;
        }
        const auto found = std::find_if(
            values.begin(), values.end(),
            [&name](const BlueprintRuntimeFacade::EventArgument& argument) {
                return argument.name == name;
            });
        arguments.push_back(found == values.end() ? RuntimeValue()
                                                  : found->value);
    }
    static_cast<void>(invoke(intern(method), arguments));
}

bool calculateRuntimeMethodHasImplementation(const RuntimeValue& method) {
    if (!isFunction(method)) {
        return false;
    }
    const std::optional<FunctionSource> source = functionSource(method);
    if (!source.has_value()) {
        return true;
    }
    std::ifstream file(ludork::standard::pathFromUtf8(source->path));
    if (!file) {
        return true;
    }
    const std::size_t firstLine = source->firstLine;
    const std::size_t lastLine = source->lastLine;
    std::string text;
    std::string line;
    std::size_t lineIndex = 0;
    while (std::getline(file, line)) {
        ++lineIndex;
        if (lineIndex >= firstLine && lineIndex <= lastLine) {
            const std::size_t comment = line.find("--");
            if (comment != std::string::npos) {
                line.erase(comment);
            }
            text += line;
            text.push_back('\n');
        }
        if (lineIndex > lastLine) {
            break;
        }
    }
    text = std::regex_replace(
        text, std::regex(R"(^\s*(?:local\s+)?function[^\n\(]*\([^\)]*\)\s*)"),
        std::string());
    text = std::regex_replace(text, std::regex(R"(\s*end\s*$)"), std::string());
    text = std::regex_replace(text, std::regex(R"(\s+)"), std::string(" "));
    const std::size_t start = text.find_first_not_of(' ');
    if (start == std::string::npos) {
        return false;
    }
    const std::size_t end = text.find_last_not_of(' ');
    const std::string body = text.substr(start, end - start + 1);
    return !body.empty() && body != "return" && body != "return nil";
}

bool runtimeMethodHasImplementation(const RuntimeValue& method) {
    if (!isFunction(method)) {
        return false;
    }
    RuntimeHandle cache =
        registryTable(BLUEPRINT_IMPLEMENTATION_CACHE_KEY, WeakMode::Keys);
    const RuntimeValue cached = rawGet(cache, method);
    if (is<bool>(cached)) {
        return as<bool>(cached);
    }
    const bool result = calculateRuntimeMethodHasImplementation(method);
    rawSet(cache, method, result);
    return result;
}

}  // namespace ludork::runtime::blueprint_detail

#include <Runtime/RuntimeReference.hpp>
#include "BlueprintRuntimeInternal.hpp"

#include <Runtime/RuntimeSession.hpp>
#include <LudorkRuntimeBinding/DynamicValueCodec.hpp>
#include "LuaServices/RuntimeBindingTraits.hpp"
#include <ClassServices.hpp>
#include <LuaInvocation.hpp>
#include <RuntimeSession.hpp>
#include <algorithm>

namespace ludork::runtime::blueprint_detail {

using namespace ludork::runtime::reference;

bool blueprintObjectIsDestroyed(const RuntimeValue& receiver) {
    RuntimeScope scope;
    lua_State* state = scope.state();
    const lua_glue::StateView lua(state);
    const lua_glue::Object object = binding::writeLuaValue(lua, receiver);
    const lua_glue::Object key = lua_glue::MakeObject(lua, "isDestroyed");
    const auto readMethod = [&]() {
        return standard::class_runtime::protectedGet(lua, object, key);
    };
    // The callable test and method read can invoke a user getter separately.
    if (!readMethod().is<lua_glue::Function>()) {
        return false;
    }
    const lua_glue::Object method = readMethod();
    if (!method.is<lua_glue::Function>()) {
        return false;
    }
    const lua_glue::StackGuard stack(state);
    const int results = standard::invokeLuaFunction(state, method, {object},
                                                    "blueprint isDestroyed");
    return results > 0 && lua_isboolean(state, -results) &&
           lua_toboolean(state, -results);
}

EventArguments blueprintEventArguments(const RuntimeValue& classType,
                                       const std::string& eventName,
                                       const RuntimeValue& rawArguments,
                                       const EventArguments& arguments) {
    EventArguments result = arguments;
    if (!isTable(rawArguments)) {
        return result;
    }
    const RuntimeHandle positional = intern(rawArguments);
    if (length(positional) == 0) {
        return result;
    }
    const RuntimeValue method = get(intern(classType), eventName);
    if (!isFunction(method)) {
        return result;
    }
    const auto descriptor =
        runtimeEventDescriptor(method, classType, eventName);
    const std::size_t count =
        std::min(length(positional), descriptor->parameters.size());
    for (std::size_t index = 0; index < count; ++index) {
        const std::string& name = descriptor->parameters[index];
        const auto found = std::find_if(
            result.begin(), result.end(),
            [&name](const BlueprintRuntimeFacade::EventArgument& argument) {
                return argument.name == name;
            });
        if (found == result.end() || found->value.isNil()) {
            const RuntimeValue value = get(positional, index + 1);
            if (found != result.end()) {
                result.erase(found);
            }
            if (!value.isNil()) {
                result.push_back({name, value});
            }
        }
    }
    return result;
}

void mergeBlueprintLocalArguments(const RuntimeValue& classType,
                                  const std::string& eventName,
                                  EventArguments& arguments,
                                  const RuntimeValue& localGraph) {
    if (!isTable(localGraph)) {
        return;
    }
    const RuntimeValue method = get(intern(classType), eventName);
    if (!isFunction(method)) {
        return;
    }
    const auto descriptor =
        runtimeEventDescriptor(method, classType, eventName);
    for (const std::string& name : descriptor->parameters) {
        const auto found = std::find_if(
            arguments.begin(), arguments.end(),
            [&name](const BlueprintRuntimeFacade::EventArgument& argument) {
                return argument.name == name;
            });
        if (found != arguments.end() && !found->value.isNil()) {
            continue;
        }
        const RuntimeValue value = get(intern(localGraph), "__" + name + "__");
        if (!value.isNil()) {
            if (found == arguments.end()) {
                arguments.push_back({name, value});
            } else {
                found->value = value;
            }
        }
    }
}

}  // namespace ludork::runtime::blueprint_detail

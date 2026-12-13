#include "BlueprintRuntimeInternal.hpp"
#include <ClassRuntimeProtocol.hpp>
#include <Runtime/RuntimeReference.hpp>

#include <stdexcept>

namespace ludork::runtime::blueprint_detail {
using namespace ludork::runtime::reference;

void validateBlueprintEvent(const RuntimeValue& object,
                            const std::string& eventName) {
    if (object.isNil()) {
        throw std::invalid_argument("Blueprint event target object is nil");
    }
    if (!hasBlueprintEvent(object, eventName)) {
        throw std::invalid_argument("Object has no blueprint event '" +
                                    eventName + "'");
    }
}

namespace {

RuntimeValue parentOf(const RuntimeHandle& type) {
    return rawGet(type, standard::class_runtime::protocol::CLASS_BASE_FIELD);
}

void complete(const RuntimeValue& callback) {
    if (!callback.isNil()) {
        static_cast<void>(invoke(intern(callback)));
    }
}

bool hasObjectEvent(const RuntimeHandle& object, const RuntimeValue& type,
                    const std::string& name, const RuntimeHandle& cache) {
    return !name.empty() &&
           (runtimeMethodHasImplementation(rawGet(object, name)) ||
            classHasBlueprintEvent(type, name, cache));
}

void invokeGenerated(const RuntimeValue& dispatcher,
                     const RuntimeValue& receiver, const std::string& name,
                     const EventArguments& args, const RuntimeValue& locals,
                     const RuntimeValue& onComplete,
                     const RuntimeHandle& source) {
    RuntimeHandle values = source;
    if (values.isNil() && !args.empty()) {
        values = table();
        for (const auto& argument : args) {
            rawSet(values, argument.name, argument.value);
        }
    }
    static_cast<void>(
        invoke(intern(dispatcher), {receiver, RuntimeValue(name),
                                    RuntimeValue(values), locals, onComplete}));
}

bool invokeEvent(const RuntimeValue& receiver, RuntimeValue type,
                 const std::string& name, const EventArguments& args,
                 const RuntimeValue& locals, const RuntimeValue& onComplete,
                 const RuntimeHandle& source, bool parentCall) {
    if (!onComplete.isNil() && !isFunction(onComplete)) {
        throw std::invalid_argument("Blueprint completion must be a function");
    }
    while (isTable(type)) {
        const RuntimeHandle owner = intern(type);
        const RuntimeValue dispatcher = rawGet(owner, "__blueprintDispatch");
        if (dispatcher.isNil()) {
            const RuntimeValue method =
                get(parentCall ? owner : intern(receiver), name);
            if (isFunction(method)) {
                invokeNamedRuntimeMethod(receiver, method, type, name, args,
                                         source);
                complete(onComplete);
                return true;
            }
            break;
        }
        if (isFunction(rawGet(owner, name))) {
            invokeGenerated(dispatcher, receiver, name, args, locals,
                            onComplete, source);
            return true;
        }
        type = parentOf(owner);
    }
    if (!parentCall) {
        complete(onComplete);
    }
    return false;
}

}  // namespace

bool classHasBlueprintEvent(const RuntimeValue& rawClass,
                            const std::string& eventName,
                            const RuntimeHandle& classEventCache) {
    if (!isTable(rawClass)) {
        return false;
    }
    const RuntimeHandle type = intern(rawClass);
    RuntimeHandle classEvents;
    if (!classEventCache.isNil()) {
        const RuntimeValue saved = rawGet(classEventCache, type);
        if (isTable(saved)) {
            classEvents = intern(saved);
            const RuntimeValue cached = rawGet(classEvents, eventName);
            if (is<bool>(cached)) {
                return as<bool>(cached);
            }
        } else {
            classEvents = table();
            rawSet(classEventCache, type, classEvents);
        }
    }
    const RuntimeValue method = rawGet(type, eventName);
    const bool result =
        (isClass(rawClass) && (!rawGet(type, "__blueprintDispatch").isNil()
                                   ? isFunction(method)
                                   : runtimeMethodHasImplementation(method))) ||
        classHasBlueprintEvent(parentOf(type), eventName, classEventCache);
    if (!classEvents.isNil()) {
        rawSet(classEvents, eventName, result);
    }
    return result;
}

bool hasBlueprintEvent(const RuntimeValue& object, const std::string& eventName,
                       const RuntimeHandle& classEventCache) {
    return !object.isNil() && hasObjectEvent(intern(object), classType(object),
                                             eventName, classEventCache);
}

std::vector<bool> hasBlueprintEvents(const RuntimeValue& object,
                                     const std::vector<std::string>& eventNames,
                                     const RuntimeHandle& classEventCache) {
    std::vector<bool> result(eventNames.size(), false);
    if (object.isNil() || eventNames.empty()) {
        return result;
    }
    const RuntimeValue type = classType(object);
    const RuntimeHandle receiver = intern(object);
    for (std::size_t index = 0; index < eventNames.size(); ++index) {
        result[index] =
            hasObjectEvent(receiver, type, eventNames[index], classEventCache);
    }
    return result;
}

bool executeParentBlueprintEvent(const RuntimeValue& object,
                                 const RuntimeValue& rawClass,
                                 const std::string& eventName,
                                 const RuntimeValue& arguments,
                                 const EventArguments& keywordArguments,
                                 const RuntimeValue& localGraph,
                                 const RuntimeValue& onComplete) {
    if (!isTable(rawClass)) {
        return false;
    }
    const RuntimeValue parent = parentOf(intern(rawClass));
    if (!isTable(parent)) {
        return false;
    }
    EventArguments eventArgs =
        blueprintEventArguments(parent, eventName, arguments, keywordArguments);
    mergeBlueprintLocalArguments(parent, eventName, eventArgs, localGraph);
    return invokeEvent(object, parent, eventName, eventArgs, localGraph,
                       onComplete, {}, true);
}

void dispatchBlueprintEvent(const RuntimeValue& object,
                            const RuntimeValue& rawObjectType,
                            const std::string& eventName,
                            const EventArguments& keywordArguments,
                            const RuntimeValue& onComplete,
                            const RuntimeHandle& keywordSource) {
    if (blueprintObjectIsDestroyed(object)) {
        complete(onComplete);
        return;
    }
    const bool explicitType = !rawObjectType.isNil() && isTable(rawObjectType);
    const RuntimeValue objectType =
        explicitType ? rawObjectType : classType(object);
    const bool reuseObjectType = !explicitType && isClass(objectType);
    if (!isInstance(object, objectType)) {
        complete(onComplete);
        return;
    }
    invokeEvent(object, reuseObjectType ? objectType : classType(object),
                eventName, keywordArguments, {}, onComplete, keywordSource,
                false);
}

}  // namespace ludork::runtime::blueprint_detail

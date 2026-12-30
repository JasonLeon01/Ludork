#include <Runtime/Components/ComponentOwner.hpp>

#include <Components/ComponentRuntimeCache.hpp>
#include <Runtime/RuntimeReference.hpp>
#include <Runtime/RuntimeValue.hpp>

#include <stdexcept>
#include <utility>

namespace reference = ludork::runtime::reference;

void ComponentOwner::initializeComponents() {
    if (initialized_) {
        return;
    }
    const auto owner = runtimeOwner();
    if (!owner) {
        return;
    }
    const RuntimeValue classType = reference::classType(RuntimeValue(owner));
    ComponentRuntimeCache::Lease cache(classType);
    cache.load(classType);
    RuntimeValue::Array references;
    references.reserve(cache.definitions().size());
    std::vector<std::shared_ptr<Component>> instances;
    instances.reserve(cache.definitions().size());
    for (auto& definition : cache.definitions()) {
        const RuntimeValue type = cache.value(definition.classSlot);
        RuntimeValue defaults;
        RuntimeValue instance;
        RuntimeHandle assignments;
        if (definition.preset) {
            instance = RuntimeValue(definition.preset->clonePreset());
        } else {
            defaults = cache.value(definition.valuesSlot);
            RuntimeValue::Array arguments;
            if (definition.passValues) {
                arguments.push_back(reference::deepCopy(defaults));
                if (definition.script) {
                    assignments = reference::table();
                }
            }
            instance = runtimeReflection().construct(reference::intern(type),
                                                     arguments, assignments);
        }
        std::shared_ptr<Component> component =
            ludork::Cast<Component>(reference::object(instance));
        if (!component || !component->name_.empty() ||
            !reference::isInstance(instance, type)) {
            throw std::invalid_argument("Invalid instance for component " +
                                        definition.name);
        }
        if (!definition.script && !definition.preset) {
            definition.preset = component->clonePreset();
        }
        component->name_ = definition.name;
        if (definition.script || !definition.nilFields.empty()) {
            const RuntimeHandle target = reference::intern(instance);
            const RuntimeHandle source = reference::intern(defaults);
            const auto apply = [&](const std::string& name, bool clear) {
                const RuntimeValue assigned =
                    assignments.isNil() ? RuntimeValue()
                                        : reference::rawGet(assignments, name);
                if (reference::boolean(assigned) ||
                    (!assigned.isNil() && reference::isFunction(assigned))) {
                    return;
                }
                if (definition.instancedSprite &&
                    name == "materialParameters" && !assignments.isNil() &&
                    !reference::rawGet(assignments, "material").isNil() &&
                    !reference::rawEqual(reference::rawGet(source, "material"),
                                         reference::get(target, "material"))) {
                    return;
                }
                // A plain Lua nil removes the key, exposing a prototype
                // default.
                const RuntimeValue value =
                    clear || !assigned.isNil()
                        ? RuntimeValue()
                        : reference::deepCopy(reference::rawGet(source, name));
                runtimeReflection().setTyped(target, name, value);
            };
            for (const auto& name : definition.scriptFields) {
                apply(name, false);
            }
            for (const auto& field : definition.nilFields) {
                apply(field, true);
            }
        }
        instances.push_back(
            ludork::runtime::detail::canonicalRuntimeOwner(component));
        references.push_back(std::move(instance));
    }
    validateComponents(instances);
    if (!references.empty()) {
        componentRuntimeCache().bindInstances(RuntimeValue(owner),
                                              std::move(references));
    }
    components_ = std::move(instances);
    initialized_ = true;
    onComponentsInitialized();
}

const std::vector<std::shared_ptr<Component>>& ComponentOwner::components()
    const {
    return components_;
}

void ComponentOwner::attachComponents() {
    if (attached_) {
        return;
    }
    initializeComponents();
    attached_ = true;
    if (components_.empty()) {
        return;
    }
    const RuntimeValue owner(runtimeOwner());
    for (const auto& component : components_) {
        component->attachingTo_ = this;
        const auto finish = [](Component* instance) {
            instance->attachingTo_ = nullptr;
        };
        const std::unique_ptr<Component, decltype(finish)> attaching(
            component.get(), finish);
        const RuntimeValue receiver(
            std::static_pointer_cast<RuntimeObject>(component));
        static_cast<void>(runtimeReflection().call(reference::intern(receiver),
                                                   "onAttach", {owner}));
    }
}

#include "GameplayValueUtils.hpp"
#include <Runtime/RuntimeReflection.hpp>
#include <Runtime/RuntimeReference.hpp>
#include <utility>

namespace ludork::global::gameplay_detail {

namespace reference = ludork::runtime::reference;

// Only live Lua wrappers keep their outgoing references alive. The registry
// must not become a strong root for the component -> owner -> component cycle.
void linkLifetime(const RuntimeValue& parent, const RuntimeValue& slot,
                  const RuntimeValue& child) {
    const auto links = reference::registryTable("Ludork.Gameplay.abilityOwners",
                                                reference::WeakMode::Keys);
    const auto key = reference::intern(parent);
    auto children = reference::intern(reference::rawGet(links, key));
    if (children.isNil()) {
        if (child.isNil()) {
            return;
        }
        children = reference::table();
        reference::rawSet(links, key, children);
    }
    reference::rawSet(children, slot, child);
}

namespace {
RuntimeHandle boundOwners() {
    return reference::registryTable("Ludork.Gameplay.boundAbilityOwners",
                                    reference::WeakMode::Keys);
}
}  // namespace

void registerAbilityOwner(const RuntimeValue& owner) {
    reference::rawSet(boundOwners(), owner, true);
}

void assignParticipant(RuntimeObject& parent, bool bound, const char* slot,
                       RuntimeValue& field, RuntimeValue value) {
    if (bound) {
        // A shared event can involve two independently bound actors. Keep
        // their links in distinct slots, even when another system binds it.
        const bool managed =
            value.getIf<RuntimeHandle>() &&
            reference::boolean(reference::rawGet(boundOwners(), value));
        if (managed || value.getIf<RuntimeValue::Object>()) {
            // An effect-granted ability uses the active effect as its native
            // source. Its wrapper in turn keeps the shared spec and event.
            auto stored =
                managed ? RuntimeValue(
                              ludork::runtime::detail::canonicalRuntimeOwner(
                                  reference::object(value)))
                        : value;
            linkLifetime(RuntimeValue(parent.weak_from_this().lock()),
                         RuntimeValue(slot), value);
            value = std::move(stored);
        } else if (field.getIf<RuntimeValue::Object>()) {
            linkLifetime(RuntimeValue(parent.weak_from_this().lock()),
                         RuntimeValue(slot), {});
        }
    }
    field = std::move(value);
}

RuntimeIdentityPtr runtimeMap(RuntimeValue::Map values) {
    RuntimeIdentityPtr result = createRuntimeMapIdentity();
    for (auto& [name, value] : values) {
        runtimeReflection().set(
            ludork::runtime::reference::intern(RuntimeValue(result)), name,
            value);
    }
    return result;
}

}  // namespace ludork::global::gameplay_detail

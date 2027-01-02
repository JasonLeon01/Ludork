#pragma once

#include <Runtime/RuntimeValue.hpp>
#include <Runtime/RuntimeReference.hpp>
#include <memory>

namespace ludork::global::gameplay_detail {

void linkLifetime(const RuntimeValue& parent, const RuntimeValue& slot,
                  const RuntimeValue& child);

void registerAbilityOwner(const RuntimeValue& owner);
void assignParticipant(RuntimeObject& parent, bool bound, const char* slot,
                       RuntimeValue& field, RuntimeValue value);

// Until an active system holds the parent wrapper, a standalone native spec
// or active effect has to retain a shared child's Lua identity independently.
template <typename Child>
RuntimeHandle bindChild(RuntimeObject& parent, bool bound, const char* slot,
                        const std::shared_ptr<Child>& value) {
    if (!bound) {
        return value && value->runtimeOwner()
                   ? ludork::runtime::reference::intern(RuntimeValue(value))
                   : RuntimeHandle{};
    }
    linkLifetime(RuntimeValue(parent.weak_from_this().lock()),
                 RuntimeValue(slot),
                 value ? RuntimeValue(value) : RuntimeValue());
    if (value) {
        value->bindOwnerLifetime();
    }
    return {};
}

RuntimeIdentityPtr runtimeMap(RuntimeValue::Map values = {});

}  // namespace ludork::global::gameplay_detail

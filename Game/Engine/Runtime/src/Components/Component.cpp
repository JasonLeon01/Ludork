#include <Runtime/Components/Component.hpp>

#include <ClassRuntimeProtocol.hpp>
#include <Runtime/RuntimeReference.hpp>
#include <stdexcept>

std::shared_ptr<Component> Component::clonePreset() const {
    return nullptr;
}

const std::string& Component::getName() const {
    return name_;
}

void Component::markInitializerWrite(const char* member,
                                     InitializerTransfer transfer) const {
    namespace ref = ludork::runtime::reference;
    if (!name_.empty()) {
        return;
    }
    const auto owner = runtimeOwner();
    if (!owner) {
        return;
    }
    const auto recorded =
        ref::rawGet(ref::metatable(ref::intern(RuntimeValue(owner))),
                    ludork::standard::class_runtime::protocol::
                        INITIALIZER_ASSIGNMENTS_FIELD);
    if (recorded.isNil()) {
        return;
    }
    const auto assignments = ref::intern(recorded);
    if (!transfer) {
        ref::rawSet(assignments, member, true);
    } else if (!ref::isFunction(ref::rawGet(assignments, member))) {
        // Base.init can replace the native object while the Lua instance lives.
        ref::rawSet(
            assignments, member,
            ref::callback([transfer](const RuntimeValue::Array& args)
                              -> RuntimeValue::Array {
                auto from = ludork::Cast<Component>(ref::object(args.at(0)));
                auto to = ludork::Cast<Component>(ref::object(args.at(1)));
                if (from && to) {
                    transfer(*from, *to);
                }
                return {};
            }));
    }
}

RuntimeValue::Array Component::onAttach(const RuntimeIdentityPtr& owner) {
    if (attachingTo_ == nullptr ||
        ludork::runtime::reference::object(RuntimeValue(owner)).get() !=
            attachingTo_) {
        throw std::invalid_argument(
            "Components are attached by their owning Actor");
    }
    return {};
}

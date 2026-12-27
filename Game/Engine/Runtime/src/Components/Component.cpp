#include <Runtime/Components/Component.hpp>

std::shared_ptr<Component> Component::clonePreset() const {
    return nullptr;
}

RuntimeValue::Array Component::onAttach(const RuntimeIdentityPtr& owner) {
    static_cast<void>(owner);
    return {};
}

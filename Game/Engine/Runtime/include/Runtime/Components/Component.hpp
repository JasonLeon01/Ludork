#pragma once

#include <Runtime/RuntimeObject.hpp>

#include <CoreMinimal.hpp>
#include <RuntimeApi.hpp>

#include <string>

class ComponentOwner;

BIND_CLASS(meta(UniqueComponent = false))
class LUDORK_RUNTIME_API Component : public RuntimeObject {
public:
    LUDORK_CAST_DERIVED(Component, RuntimeObject)

    BIND_INIT()
    Component() = default;

    ~Component() override = default;

    virtual std::shared_ptr<Component> clonePreset() const;

    /// Read-only name assigned by the owning Actor Blueprint.
    BIND_METHOD(property = "name", readonly = true, metadata = false)
    const std::string& getName() const;

    BIND_METHOD(metadata = false)
    virtual RuntimeValue::Array onAttach(const RuntimeIdentityPtr& owner);

protected:
    using InitializerTransfer = void (*)(const Component&, Component&);
    void markInitializerWrite(const char* member,
                              InitializerTransfer transfer = nullptr) const;

private:
    friend class ComponentOwner;
    std::string name_;
    const RuntimeObject* attachingTo_ = nullptr;
};

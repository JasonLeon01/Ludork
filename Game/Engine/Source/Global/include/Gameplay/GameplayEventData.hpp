#pragma once
#include <Runtime/RuntimeObject.hpp>

#include <CoreMinimal.hpp>
#include <GlobalRuntimeApi.hpp>

BIND_CLASS()
class LUDORK_GLOBAL_API GameplayEventData : public RuntimeObject {
public:
    LUDORK_CAST_DERIVED(GameplayEventData, RuntimeObject)

    BIND_INIT(defaults = {nil, nil, "", nil},
              parameter_types = {any, any, string, any})
    explicit GameplayEventData(RuntimeValue eventInstigator = {},
                               RuntimeValue eventTarget = {},
                               std::string tag = "",
                               RuntimeIdentityPtr eventPayload = {});

    BIND_METHOD(property = "instigator", setter = "setInstigator")
    RuntimeValue getInstigator() const;
    void setInstigator(RuntimeValue value);
    RuntimeValue instigator;

    BIND_METHOD(property = "target", setter = "setTarget")
    RuntimeValue getTarget() const;
    void setTarget(RuntimeValue value);
    RuntimeValue target;

    BIND_PROPERTY()
    std::string eventTag;

    BIND_PROPERTY(type = any)
    RuntimeIdentityPtr payload;

    void bindOwnerLifetime();

private:
    bool ownerBound_ = false;
};

#pragma once
#include <Runtime/RuntimeObject.hpp>
#include <Runtime/RuntimeHandle.hpp>

#include <CoreMinimal.hpp>
#include <GlobalRuntimeApi.hpp>

class GameplayEventData;
class GameplayEffect;

BIND_CLASS()
class LUDORK_GLOBAL_API GameplayEffectSpec : public RuntimeObject {
public:
    LUDORK_CAST_DERIVED(GameplayEffectSpec, RuntimeObject)

    BIND_INIT(defaults = {nil, 1, nil},
              parameter_types = {GameplayEffect, GameplayEventData, int, any})
    GameplayEffectSpec(std::shared_ptr<GameplayEffect> gameplayEffect,
                       std::shared_ptr<GameplayEventData> gameplayEvent = {},
                       int stackCount = 1, RuntimeValue source = {});

    BIND_PROPERTY()
    std::shared_ptr<GameplayEffect> effect;

    BIND_METHOD(property = "eventData", setter = "setEventData")
    std::shared_ptr<GameplayEventData> getEventData() const;
    void setEventData(std::shared_ptr<GameplayEventData> value);
    std::shared_ptr<GameplayEventData> eventData;

    BIND_PROPERTY()
    int stacks = 1;

    BIND_METHOD(property = "sourceKey", setter = "setSourceKey")
    RuntimeValue getSourceKey() const;
    void setSourceKey(RuntimeValue value);
    RuntimeValue sourceKey;

    void bindOwnerLifetime();

private:
    RuntimeHandle eventLifetime_;
    bool ownerBound_ = false;
};

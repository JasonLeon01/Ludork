#include <Gameplay/GameplayEffectSpec.hpp>
#include "GameplayValueUtils.hpp"
#include <Gameplay/GameplayEventData.hpp>
#include <Gameplay/GameplayEffect.hpp>

#include <cmath>
#include <stdexcept>
#include <utility>

GameplayEffectSpec::GameplayEffectSpec(
    std::shared_ptr<GameplayEffect> gameplayEffect,
    std::shared_ptr<GameplayEventData> gameplayEvent, int stackCount,
    RuntimeValue source)
    : effect(std::move(gameplayEffect)),
      stacks(stackCount),
      sourceKey(std::move(source)) {
    if (effect == nullptr) {
        throw std::invalid_argument("Gameplay Effect is required");
    }
    if (stacks <= 0) {
        throw std::invalid_argument("Gameplay Effect stacks must be positive");
    }
    setEventData(std::move(gameplayEvent));
}

std::shared_ptr<GameplayEventData> GameplayEffectSpec::getEventData() const {
    return eventData;
}

void GameplayEffectSpec::setEventData(
    std::shared_ptr<GameplayEventData> value) {
    eventLifetime_ = ludork::global::gameplay_detail::bindChild(
        *this, ownerBound_, "eventData", value);
    eventData = std::move(value);
}

RuntimeValue GameplayEffectSpec::getSourceKey() const {
    return sourceKey;
}

void GameplayEffectSpec::setSourceKey(RuntimeValue value) {
    ludork::global::gameplay_detail::assignParticipant(
        *this, ownerBound_, "sourceKey", sourceKey, std::move(value));
}

void GameplayEffectSpec::bindOwnerLifetime() {
    ownerBound_ = true;
    setSourceKey(sourceKey);
    setEventData(eventData);
}

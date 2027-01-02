#include <Gameplay/GameplayAbilitySpec.hpp>
#include <Gameplay/GameplayAbility.hpp>

#include "GameplayValueUtils.hpp"
#include <cmath>
#include <stdexcept>
#include <utility>

GameplayAbilitySpec::GameplayAbilitySpec(
    std::shared_ptr<GameplayAbility> gameplayAbility, RuntimeValue source,
    int order)
    : ability(std::move(gameplayAbility)),
      sourceKey(std::move(source)),
      grantOrder(order) {
    if (ability == nullptr) {
        throw std::invalid_argument("Gameplay Ability is required");
    }
}

RuntimeValue GameplayAbilitySpec::getSourceKey() const {
    return sourceKey;
}

void GameplayAbilitySpec::setSourceKey(RuntimeValue value) {
    ludork::global::gameplay_detail::assignParticipant(
        *this, ownerBound_, "sourceKey", sourceKey, std::move(value));
}

void GameplayAbilitySpec::bindOwnerLifetime() {
    ownerBound_ = true;
    setSourceKey(sourceKey);
}

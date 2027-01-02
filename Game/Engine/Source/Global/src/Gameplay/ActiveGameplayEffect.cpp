#include <Gameplay/ActiveGameplayEffect.hpp>
#include <Gameplay/GameplayEffectSpec.hpp>

#include "GameplayValueUtils.hpp"
#include <cmath>
#include <stdexcept>
#include <utility>

ActiveGameplayEffect::ActiveGameplayEffect(
    int effectHandle, std::shared_ptr<GameplayEffectSpec> effectSpec, int order)
    : handle(effectHandle),
      stacks(effectSpec == nullptr ? 1 : effectSpec->stacks),
      applicationOrder(order) {
    if (effectSpec == nullptr) {
        throw std::invalid_argument("Gameplay Effect Spec is required");
    }
    setSpec(std::move(effectSpec));
}

std::shared_ptr<GameplayEffectSpec> ActiveGameplayEffect::getSpec() const {
    return spec;
}

void ActiveGameplayEffect::setSpec(std::shared_ptr<GameplayEffectSpec> value) {
    specLifetime_ = ludork::global::gameplay_detail::bindChild(
        *this, ownerBound_, "spec", value);
    spec = std::move(value);
}

void ActiveGameplayEffect::bindOwnerLifetime() {
    ownerBound_ = true;
    setSpec(spec);
}

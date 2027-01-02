#include <Gameplay/GameplayEventData.hpp>
#include "GameplayValueUtils.hpp"

#include <cmath>
#include <stdexcept>
#include <utility>

GameplayEventData::GameplayEventData(RuntimeValue eventInstigator,
                                     RuntimeValue eventTarget, std::string tag,
                                     RuntimeIdentityPtr eventPayload)
    : instigator(std::move(eventInstigator)),
      target(std::move(eventTarget)),
      eventTag(std::move(tag)),
      payload(std::move(eventPayload)) {
    if (payload == nullptr) {
        payload = ludork::global::gameplay_detail::runtimeMap();
    }
}

RuntimeValue GameplayEventData::getInstigator() const {
    return instigator;
}

void GameplayEventData::setInstigator(RuntimeValue value) {
    ludork::global::gameplay_detail::assignParticipant(
        *this, ownerBound_, "instigator", instigator, std::move(value));
}

RuntimeValue GameplayEventData::getTarget() const {
    return target;
}

void GameplayEventData::setTarget(RuntimeValue value) {
    ludork::global::gameplay_detail::assignParticipant(
        *this, ownerBound_, "target", target, std::move(value));
}

void GameplayEventData::bindOwnerLifetime() {
    ownerBound_ = true;
    setInstigator(instigator);
    setTarget(target);
}

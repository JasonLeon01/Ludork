#include <Gameplay/InstancedSpriteHit.hpp>

#include <Cast.hpp>
#include <Gameplay/Actor.hpp>
#include <Gameplay/Components/InstancedSpriteComponent.hpp>
#include <Gameplay/InstanceCollisionProvider.hpp>
#include <Gameplay/InstanceOccupancyProvider.hpp>

std::shared_ptr<InstancedSpriteComponent> InstancedSpriteHit::getComponent()
    const {
    return ludork::Cast<InstancedSpriteComponent>(collision);
}

void InstancedSpriteHit::setComponent(
    const std::shared_ptr<InstancedSpriteComponent>& value) {
    collision = value;
}

std::optional<std::size_t> InstancedSpriteHit::instanceIndex() const {
    if (!actor || !actor->instanceOccupancy()) {
        return std::nullopt;
    }
    return actor->instanceOccupancy()->instanceIndex(instanceId);
}

bool InstancedSpriteHit::isCurrentFor(const Actor& owner) const {
    return actor.get() == &owner && collision &&
           owner.instanceCollision() == collision &&
           collision->isInstanceValid(instanceId) &&
           collision->isInstanceVisible(instanceId);
}

#pragma once

#include <Cast.hpp>
#include <Gameplay/InstanceCollisionProvider.hpp>
#include <Gameplay/InstanceOccupancyProvider.hpp>
#include <Gameplay/InstanceRenderSource.hpp>
#include <Gameplay/LightRenderSource.hpp>
#include <Gameplay/OverlayRenderSource.hpp>
#include <Runtime/Components/Component.hpp>

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace ludork::engine {

template <typename Capability>
void validateComponentSlot(
    const std::vector<std::shared_ptr<Component>>& components,
    const char* capability) {
    const Component* previous = nullptr;
    for (const auto& component : components) {
        if (!ludork::Cast<Capability>(component.get())) {
            continue;
        }
        if (previous) {
            throw std::invalid_argument(std::string("Duplicate ") + capability +
                                        " providers: " + previous->getName() +
                                        " and " + component->getName());
        }
        previous = component.get();
    }
}

inline void validateActorComponentSlots(
    const std::vector<std::shared_ptr<Component>>& components) {
    if (components.size() < 2) {
        return;
    }
    validateComponentSlot<InstanceRenderSource>(components,
                                                "InstanceRenderSource");
    validateComponentSlot<LightRenderSource>(components, "LightRenderSource");
    validateComponentSlot<OverlayRenderSource>(components,
                                               "OverlayRenderSource");
    validateComponentSlot<InstanceOccupancyProvider>(
        components, "InstanceOccupancyProvider");
    validateComponentSlot<InstanceCollisionProvider>(
        components, "InstanceCollisionProvider");
}

}  // namespace ludork::engine

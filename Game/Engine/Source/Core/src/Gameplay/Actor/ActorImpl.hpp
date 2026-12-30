#pragma once

#include "AudioImpl.hpp"
#include "SpatialImpl.hpp"
#include "VisualImpl.hpp"

#include <Gameplay/ActorRenderCapabilities.hpp>
#include <Gameplay/InstanceCollisionProvider.hpp>
#include <Gameplay/InstanceOccupancyProvider.hpp>
#include <Runtime/Async/AsyncOperation.hpp>

namespace ludork::engine::actor_impl {

struct ActorImpl {
    std::vector<std::shared_ptr<AsyncOperation>> asyncOperations;
    ActorRenderCapabilities rendering;
    std::shared_ptr<InstanceOccupancyProvider> occupancy;
    std::shared_ptr<InstanceCollisionProvider> collision;
    AudioImpl audio;
    mutable SpatialImpl spatial;
    mutable VisualImpl visual;
};

}  // namespace ludork::engine::actor_impl

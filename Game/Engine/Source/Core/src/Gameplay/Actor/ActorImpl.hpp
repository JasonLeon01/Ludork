#pragma once

#include "AudioImpl.hpp"
#include "SpatialImpl.hpp"
#include "VisualImpl.hpp"

#include <Runtime/Async/AsyncOperation.hpp>

namespace ludork::engine::actor_impl {

struct ActorImpl {
    std::vector<std::shared_ptr<AsyncOperation>> asyncOperations;
    AudioImpl audio;
    mutable SpatialImpl spatial;
    mutable VisualImpl visual;
};

}  // namespace ludork::engine::actor_impl

#pragma once

#include <CoreMinimal.hpp>

#include <EngineRuntimeApi.hpp>

class Actor;

BIND_CLASS(metadata = false)
class LUDORK_ENGINE_API ActorUpdateBatch {
public:
    BIND_INIT()
    ActorUpdateBatch();

    BIND_METHOD(metadata = false)
    void syncActors(std::vector<std::shared_ptr<Actor>> actors);

    BIND_METHOD(metadata = false)
    void update(float deltaTime);

    BIND_METHOD(metadata = false)
    void lateUpdate(float deltaTime);

    BIND_METHOD(metadata = false)
    void fixedUpdate(float fixedDelta);

private:
    using ActorList = std::vector<std::shared_ptr<Actor>>;
    bool isActive(const ActorList& snapshot,
                  const std::shared_ptr<Actor>& actor) const;

    std::shared_ptr<const ActorList> actors_;
    std::unordered_map<Actor*, unsigned int> tickEvents_;
};

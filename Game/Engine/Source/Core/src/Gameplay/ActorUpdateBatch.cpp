#include <Gameplay/Actor.hpp>
#include <EngineRuntimeServices.hpp>

#include <LuaError.hpp>
#include <Runtime/Blueprint/BlueprintRuntime.hpp>

#include <utility>

namespace {

constexpr unsigned int actorTickEvent = 1U;
constexpr unsigned int actorLateTickEvent = 2U;
constexpr unsigned int actorFixedTickEvent = 4U;
constexpr unsigned int uncachedEvents = 8U;
const std::vector<std::string> actorEventNames{"onTick", "onLateTick",
                                               "onFixedTick"};

RuntimeValue actorRuntimeValue(const std::shared_ptr<Actor>& actor) {
    const std::shared_ptr<RuntimeObject> owner = actor->runtimeOwner();
    return RuntimeValue(owner ? owner : actor);
}

unsigned int cacheTickEvents(
    std::unordered_map<Actor*, unsigned int>& tickEvents, Actor& actor,
    const std::vector<bool>& events) {
    unsigned int mask = 0U;
    if (events[0]) {
        mask |= actorTickEvent;
    }
    if (events[1]) {
        mask |= actorLateTickEvent;
    }
    if (events[2]) {
        mask |= actorFixedTickEvent;
    }
    tickEvents.insert_or_assign(&actor, mask);
    return mask;
}

unsigned int getTickEvents(std::unordered_map<Actor*, unsigned int>& tickEvents,
                           const std::shared_ptr<Actor>& actor) {
    const auto cached = tickEvents.find(actor.get());
    if (cached != tickEvents.end() && cached->second != uncachedEvents) {
        return cached->second;
    }
    const std::vector<std::vector<bool>> events = blueprintRuntime().hasEvents(
        {actorRuntimeValue(actor)}, actorEventNames);
    return cacheTickEvents(tickEvents, *actor, events.front());
}

}  // namespace

ActorUpdateBatch::ActorUpdateBatch()
    : actors_(std::make_shared<const ActorList>()) {}

bool ActorUpdateBatch::isActive(const ActorList& snapshot,
                                const std::shared_ptr<Actor>& actor) const {
    return actor && !actor->Actor::isDestroyed() &&
           (&snapshot == actors_.get() || tickEvents_.contains(actor.get())) &&
           actor->hierarchyEnabled(false);
}

void ActorUpdateBatch::syncActors(std::vector<std::shared_ptr<Actor>> actors) {
    actors_ = std::make_shared<const ActorList>(std::move(actors));
    tickEvents_.clear();
    if (actors_->empty()) {
        return;
    }
    std::vector<RuntimeValue> objects;
    std::vector<Actor*> tickableActors;
    objects.reserve(actors_->size());
    tickableActors.reserve(actors_->size());
    for (const std::shared_ptr<Actor>& actor : *actors_) {
        if (actor && !actor->getTickable()) {
            // Record membership until the first event query.
            tickEvents_.emplace(actor.get(), uncachedEvents);
        } else if (actor) {
            objects.push_back(actorRuntimeValue(actor));
            tickableActors.push_back(actor.get());
        }
    }
    const std::vector<std::vector<bool>> actorEvents =
        blueprintRuntime().hasEvents(objects, actorEventNames);
    for (std::size_t index = 0; index < tickableActors.size(); ++index) {
        Actor& actor = *tickableActors[index];
        const unsigned int events =
            cacheTickEvents(tickEvents_, actor, actorEvents[index]);
        if (actor.getTickable() && events == 0U) {
            actor.setTickable(false, false);
        }
    }
}

void ActorUpdateBatch::update(float deltaTime) {
    const auto snapshot = actors_;
    for (const auto& actor : *snapshot) {
        if (!isActive(*snapshot, actor)) {
            continue;
        }
        ludork::standard::dispatchLuaCallback("Actor.update", [&] {
            actor->update(deltaTime);
        });
        if (isActive(*snapshot, actor) && actor->getTickable() &&
            (getTickEvents(tickEvents_, actor) & actorTickEvent) != 0U) {
            ludork::standard::dispatchLuaCallback("Actor.onTick", [&] {
                dispatchActorTick(*actor, deltaTime);
            });
        }
    }
}

void ActorUpdateBatch::lateUpdate(float deltaTime) {
    const auto snapshot = actors_;
    for (const auto& actor : *snapshot) {
        if (!isActive(*snapshot, actor)) {
            continue;
        }
        ludork::standard::dispatchLuaCallback("Actor.lateUpdate", [&] {
            actor->lateUpdate(deltaTime);
        });
        if (isActive(*snapshot, actor) && actor->getTickable() &&
            (getTickEvents(tickEvents_, actor) & actorLateTickEvent) != 0U) {
            ludork::standard::dispatchLuaCallback("Actor.onLateTick", [&] {
                dispatchActorLateTick(*actor, deltaTime);
            });
        }
    }
}

void ActorUpdateBatch::fixedUpdate(float fixedDelta) {
    const auto snapshot = actors_;
    for (const auto& actor : *snapshot) {
        if (!isActive(*snapshot, actor)) {
            continue;
        }
        ludork::standard::dispatchLuaCallback("Actor.fixedUpdate", [&] {
            actor->fixedUpdate(fixedDelta);
        });
        if (isActive(*snapshot, actor) && actor->getTickable() &&
            (getTickEvents(tickEvents_, actor) & actorFixedTickEvent) != 0U) {
            ludork::standard::dispatchLuaCallback("Actor.onFixedTick", [&] {
                dispatchActorFixedTick(*actor, fixedDelta);
            });
        }
    }
}

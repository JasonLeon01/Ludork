#include <EngineRuntimeServices.hpp>
#include <EngineLifecycle.hpp>

#include <Input/InputService.hpp>
#include <Input/VirtualJoystick.hpp>
#include <LudorkPlatform.hpp>
#include <Gameplay/Actor.hpp>
#include <Runtime/Blueprint/BlueprintRuntime.hpp>
#include <Runtime/Async/LatentManager.hpp>
#include <Runtime/RuntimeReference.hpp>
#include <Runtime/RuntimeSession.hpp>
#include <RuntimeSession.hpp>
#include <Utils/EventBus.hpp>

#include <memory>
#include <stdexcept>

namespace {

std::shared_ptr<RuntimeObject> actorOwner(Actor& actor) {
    std::shared_ptr<RuntimeObject> owner = actor.runtimeOwner();
    return owner != nullptr ? owner : actor.weak_from_this().lock();
}

void dispatchActorTimeEvent(Actor& actor, const char* eventName,
                            const char* parameterName, float value) {
    const std::shared_ptr<RuntimeObject> owner = actorOwner(actor);
    if (owner != nullptr) {
        blueprintRuntime().dispatchEventArguments(
            owner, eventName, {{parameterName, RuntimeValue(value)}});
    }
}

}  // namespace

void initializeEngineRuntimeServices(lua_State* state) {
    if (state == nullptr) {
        return;
    }
    ludork::standard::LuaExecutionScope execution(state);
    if (!execution.active()) {
        throw std::runtime_error(
            "Lua runtime session is unavailable or stopping");
    }
    state = execution.state();
    ludork::runtime::initialize(state);
    ludork::standard::registerRuntimeCleanup(state, ludork::engine::shutdown);
    if (ludork::standard::isVirtualJoystickEnabled()) {
        ludork::runtime::reference::rawSet(
            ludork::runtime::reference::globals(), "VIRTUAL_JOYSTICK_OBJ",
            std::make_shared<VirtualJoystick>());
    }
    EventBus::setBlueprintEventValidator(
        [state](const RuntimeIdentityPtr& object,
                const std::string& eventName) {
            ludork::standard::LuaExecutionScope execution(state);
            if (!execution.active()) {
                throw std::runtime_error("Lua runtime session is stopping");
            }
            blueprintRuntime().validateEvent(RuntimeValue(object), eventName);
        });
    EventBus::setBlueprintEventInvoker([state](const RuntimeIdentityPtr& object,
                                               const std::string& eventName) {
        ludork::standard::LuaExecutionScope execution(state);
        if (!execution.active()) {
            throw std::runtime_error("Lua runtime session is stopping");
        }
        const RuntimeValue target(object);
        blueprintRuntime().dispatchEvent(
            target,
            ludork::runtime::reference::identity(
                ludork::runtime::reference::classType(target)),
            eventName, ludork::runtime::reference::table(), {});
    });
}

void initializeLatent() {
    LatentManager& manager = latentManager();
    if (manager.isInitialised()) {
        return;
    }
    manager.setInitialised(true);
    inputService().setFrameCompletionCallback([] {
        latentManager().update();
    });
}

void shutdownEngineRuntimeServices(lua_State* state) noexcept {
    ludork::standard::LuaExecutionScope execution(state);
    if (!execution.active()) {
        return;
    }
    EventBus::setBlueprintEventValidator({});
    EventBus::setBlueprintEventInvoker({});
    inputService().setFrameCompletionCallback({});
}

void dispatchActorTick(Actor& actor, float deltaTime) {
    dispatchActorTimeEvent(actor, "onTick", "deltaTime", deltaTime);
}

void dispatchActorLateTick(Actor& actor, float deltaTime) {
    dispatchActorTimeEvent(actor, "onLateTick", "deltaTime", deltaTime);
}

void dispatchActorFixedTick(Actor& actor, float fixedDelta) {
    dispatchActorTimeEvent(actor, "onFixedTick", "fixedDelta", fixedDelta);
}

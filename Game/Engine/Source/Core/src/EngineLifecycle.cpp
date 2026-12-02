#include <EngineLifecycle.hpp>
#include <EngineDataProviders.hpp>
#include <Gameplay/ActorAudioService.hpp>

#include <AnimSprite.hpp>
#include <BatchWorkerPool.hpp>
#include <EditorCommandServices.hpp>
#include <FileBatchData.hpp>
#include <Gameplay/Actor.hpp>
#include <Input/InputService.hpp>
#include <EngineRuntimeServices.hpp>
#include <EngineState.hpp>
#include <Runtime/RuntimeSession.hpp>
#include <Save/SavePreviewReader.hpp>
#include <RuntimeSession.hpp>
#include <UI/FunctionalBase.hpp>
#include <UI/Rect.hpp>
#include <UI/TextEffectResources.hpp>
#include <UI/UiControlAdapterRegistry.hpp>
#include <UI/UiResources.hpp>
#include <UI/UiVector4CurveResource.hpp>
#include <Utils/EventBus.hpp>
#include <Runtime/Json.hpp>
#include <Utils/Inner.hpp>

#include "Utils/FileBatchDataConversion.hpp"

#include <memory>
#include <optional>

extern "C" {
#include <lua.h>
}

namespace {

std::optional<ludork::standard::BatchWorkerPool> runtimeBatchWorkerPool;

void registerEditorCommands(lua_State* state) {
    const int stackBase = lua_gettop(state);
    lua_getglobal(state, "Engine");
    if (lua_istable(state, -1)) {
        ludork::standard::registerEditorCommandEnvironment(state, "Engine", -1);
        lua_getfield(state, -1, "Input");
        if (lua_istable(state, -1)) {
            lua_getfield(state, -1, "injectEvent");
            if (lua_isfunction(state, -1)) {
                ludork::standard::registerEditorCommandInputHandler(state, -1);
            }
        }
    }
    lua_settop(state, stackBase);
}

void unregisterEditorCommands(lua_State* state) noexcept {
    ludork::standard::unregisterEditorCommandInputHandler(state);
    ludork::standard::unregisterEditorCommandEnvironment(state, "Engine");
}

}  // namespace

void initializeEngineLifecycle(lua_State* state) {
    if (!runtimeBatchWorkerPool.has_value()) {
        runtimeBatchWorkerPool.emplace();
    }
    ludork::standard::registerRuntimeCleanup(state, ludork::runtime::shutdown);
    ludork::standard::registerRuntimeCleanup(state, ludork::engine::shutdown);
    ludork::standard::configureFileBatchData(
        state, ludork::engine::parseFileBatchDataDocument,
        ludork::engine::beginFileBatchDataConversion,
        ludork::engine::stepFileBatchDataConversion,
        ludork::engine::clearFileBatchDataConversion);
    registerEditorCommands(state);
}

namespace ludork::engine {

void shutdown(lua_State* state) noexcept {
    if (state == nullptr) {
        return;
    }
    ludork::standard::LuaExecutionScope execution(state);
    if (!execution.active()) {
        return;
    }
    shutdownSavePreviews();
    ludork::standard::clearFileBatchData(state);
    unregisterEditorCommands(state);
    engineState().setGameRunning(false);
    shutdownEngineRuntimeServices(state);
    EngineDataProviders::clear();
    inputService().shutdown();
    shutdownEventBus();
    FunctionalBase::resetRuntimeCallbacks();
    Rect::clearOpacityCurveCache();
    ludork::engine::text_effects::clearResources();
    clearUiControlAdapterResourceCache();
    clearUiVector4CurveResourceCache();
    uiResources().reset();
    setActorAudioService(nullptr);
    shutdownAnimationResources();
    shutdownActorResources();
    shutdownInner();
    resetEngineState();
    runtimeBatchWorkerPool.reset();
}

}  // namespace ludork::engine

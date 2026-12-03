#include <Runtime/RuntimeSession.hpp>

#include <Runtime/Detail/RuntimeServices.hpp>
#include <LuaGlue/LuaGlue.hpp>
#include "HotReload.hpp"
#include "Blueprint/BlueprintRuntime/BlueprintRuntimeInternal.hpp"
#include "Blueprint/ClassRuntime/ClassRuntimeInternal.hpp"
#include "Components/ComponentRuntimeCache.hpp"
#include "NodeGraph/NodeGraphRuntime/NodeGraphRuntimeInternal.hpp"

#include <Runtime/NodeGraph/LatentManager.hpp>
#include <Runtime/RuntimeProviderFacade.hpp>

extern "C" {
#include <lua.h>
}

#include <stdexcept>

namespace {

constexpr const char* RUNTIME_MODULE_STATE_KEY = "Ludork.Runtime.moduleState";

ludork::runtime::RuntimeScope::RuntimeModuleState moduleState(
    lua_State* state) noexcept {
    lua_getfield(state, LUA_REGISTRYINDEX, RUNTIME_MODULE_STATE_KEY);
    const ludork::runtime::RuntimeScope::RuntimeModuleState result =
        static_cast<ludork::runtime::RuntimeScope::RuntimeModuleState>(
            lua_tointeger(state, -1));
    lua_pop(state, 1);
    return result;
}

void setModuleState(
    lua_State* state,
    ludork::runtime::RuntimeScope::RuntimeModuleState value) noexcept {
    if (value ==
        ludork::runtime::RuntimeScope::RuntimeModuleState::unattached) {
        lua_pushnil(state);
    } else {
        lua_pushinteger(state, static_cast<lua_Integer>(value));
    }
    lua_setfield(state, LUA_REGISTRYINDEX, RUNTIME_MODULE_STATE_KEY);
}

void clearRuntimeState(lua_State* state) noexcept {
    using namespace ludork::runtime;
    shutdownHotReload(state);
    AsyncOperation::clearAll(state);
    latentManager().clear();
    latentManager().setInitialised(false);
    class_runtime_detail::shutdownClassRuntime(state);
    blueprint_detail::clearBlueprintRuntimeCaches(state);
    node_graph_detail::clearNodeGraphRuntimeCaches(state);
    componentRuntimeCache().clear(state);
    detail::clearRuntimeProviders();
    detail::clearRuntimeCaches(lua_glue::StateView(state));
}

}  // namespace

namespace ludork::runtime {

void initialize(lua_State* state) {
    if (state == nullptr) {
        throw std::invalid_argument("Runtime state must not be null");
    }
    ludork::standard::LuaExecutionScope execution(state);
    if (!execution.active() ||
        ludork::standard::isRuntimeStopping(execution.state())) {
        throw std::runtime_error("Runtime requires a running Lua session");
    }
    state = execution.state();
    switch (moduleState(state)) {
        case ludork::runtime::RuntimeScope::RuntimeModuleState::attached:
            return;
        case ludork::runtime::RuntimeScope::RuntimeModuleState::detached:
            throw std::runtime_error(
                "Runtime was shut down; create a new Lua session to restart");
        case ludork::runtime::RuntimeScope::RuntimeModuleState::unattached:
            break;
    }
    ludork::standard::registerRuntimeCleanup(state, shutdown);
    setModuleState(state,
                   ludork::runtime::RuntimeScope::RuntimeModuleState::attached);
    try {
        detail::clearRuntimeCaches(lua_glue::StateView(state));
        detail::clearRuntimeProviders();
        blueprint_detail::clearBlueprintRuntimeCaches(state);
        node_graph_detail::clearNodeGraphRuntimeCaches(state);
        componentRuntimeCache().clear(state);
        class_runtime_detail::initializeClassRuntime(state);
        initializeHotReload(state);
    } catch (...) {
        clearRuntimeState(state);
        setModuleState(
            state,
            ludork::runtime::RuntimeScope::RuntimeModuleState::unattached);
        throw;
    }
}

void shutdown(lua_State* state) noexcept {
    if (state == nullptr) {
        return;
    }
    ludork::standard::LuaExecutionScope execution(state);
    if (!execution.active() ||
        moduleState(execution.state()) !=
            ludork::runtime::RuntimeScope::RuntimeModuleState::attached) {
        return;
    }
    state = execution.state();
    clearRuntimeState(state);
    setModuleState(state,
                   ludork::runtime::RuntimeScope::RuntimeModuleState::detached);
}

std::string scriptPackagePath(lua_State* state) {
    ludork::standard::LuaExecutionScope execution(state);
    if (!execution.active()) {
        throw std::runtime_error(
            "Lua runtime session is unavailable or stopping");
    }
    state = execution.state();
    const lua_glue::StackGuard stack(state);
    lua_getglobal(state, "package");
    if (!lua_istable(state, -1)) {
        throw std::runtime_error("Lua package table is unavailable");
    }
    lua_getfield(state, -1, "path");
    std::size_t length = 0;
    const char* path = lua_tolstring(state, -1, &length);
    if (path == nullptr) {
        throw std::runtime_error("Lua package.path is unavailable");
    }
    return std::string(path, length);
}

RuntimeScope::RuntimeScope() {
    if (!execution_.active()) {
        throw std::runtime_error(
            "Lua runtime session is unavailable or stopping");
    }
    if (moduleState(execution_.state()) !=
        ludork::runtime::RuntimeScope::RuntimeModuleState::attached) {
        throw std::runtime_error("Runtime is not initialised");
    }
}

lua_State* RuntimeScope::state() const noexcept {
    return execution_.state();
}

}  // namespace ludork::runtime

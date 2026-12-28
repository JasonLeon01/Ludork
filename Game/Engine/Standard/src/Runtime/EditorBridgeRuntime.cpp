#include "EditorBridgeRuntime.hpp"
#include "Asyncio.hpp"

#include <EditorBridge.hpp>
#include <EditorCommandServices.hpp>
#include <EditorMessageHandler.hpp>
#include <RuntimeSession.hpp>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace ludork::standard {
namespace {

std::unique_ptr<EditorBridge> editorBridge;
std::atomic_bool bridgeInstalled{false};

}  // namespace

void EditorBridge::excludePausedTime(double seconds) noexcept {
    asyncio::excludePausedTime(seconds);
}

bool hasEditorBridge() noexcept {
    return bridgeInstalled.load(std::memory_order_acquire);
}

void installEditorBridge(lua_State* state,
                         std::unique_ptr<EditorBridge> bridge) {
    LuaExecutionScope execution(state);
    if (!execution.active() || isRuntimeStopping(state) || editorBridge ||
        !bridge) {
        throw std::runtime_error(
            "Cannot install the editor bridge in this session");
    }
    editorBridge = std::move(bridge);
    bridgeInstalled.store(true, std::memory_order_release);
}

namespace runtime {

void updateEditorBridge(lua_State* state) {
    if (!hasEditorBridge()) {
        return;
    }
    LuaExecutionScope execution(state);
    if (execution.active() && execution.state() == state && editorBridge) {
        editorBridge->update();
    }
}

void shutdownEditorBridge() noexcept {
    bridgeInstalled.store(false, std::memory_order_release);
    editorBridge.reset();
}

}  // namespace runtime

std::uint64_t editorConnectionId() {
    LuaExecutionScope execution;
    return execution.active() && editorBridge ? editorBridge->connectionId()
                                              : 0;
}

bool sendEditorMessage(std::uint64_t connectionId, std::string_view message) {
    LuaExecutionScope execution;
    return execution.active() && editorBridge &&
           editorBridge->send(connectionId, message);
}

void setEditorPauseHandlers(lua_State* state,
                            EditorPauseHandlers handlers) noexcept {
    LuaExecutionScope execution(state);
    if (execution.active() && editorBridge) {
        editorBridge->pauseHandlers = handlers;
    }
}

void registerEditorCommandReloadHandler(lua_State* state,
                                        EditorCommandReloadHandler handler) {
    LuaExecutionScope execution(state);
    if (execution.active() && editorBridge) {
        editorBridge->reloadHandler = handler;
    }
}

void unregisterEditorCommandReloadHandler(lua_State* state) noexcept {
    registerEditorCommandReloadHandler(state, nullptr);
}

void registerEditorCommandModule(lua_State* state, const char* moduleName,
                                 const char* typeName, const char* methodName,
                                 EditorCommandHandler handler) {
    LuaExecutionScope execution(state);
    if (execution.active() && editorBridge) {
        editorBridge->registerCommand(moduleName, typeName, methodName,
                                      handler);
    }
}

void unregisterEditorCommandModule(lua_State* state, const char* moduleName,
                                   EditorCommandHandler handler) noexcept {
    LuaExecutionScope execution(state);
    if (execution.active() && editorBridge) {
        editorBridge->unregisterCommand(moduleName, handler);
    }
}

EditorWaitResult pollEditorDebugMessages(lua_State* state,
                                         std::string_view actionPrefix) {
    LuaExecutionScope execution(state);
    return execution.active() && editorBridge ? editorBridge->poll(actionPrefix)
                                              : EditorWaitResult::Disconnected;
}

EditorWaitResult waitForEditorMessages(lua_State* state, bool startup,
                                       const std::function<bool()>& waiting) {
    LuaExecutionScope execution(state);
    return execution.active() && editorBridge
               ? editorBridge->wait(startup, waiting)
               : EditorWaitResult::Disconnected;
}

void installEditorMessageHandler(
    lua_State* state, std::unique_ptr<EditorMessageHandler> handler) {
    LuaExecutionScope execution(state);
    if (!execution.active() || !editorBridge || editorBridge->extension ||
        !handler) {
        throw std::runtime_error("Editor bridge unavailable or already in use");
    }
    registerRuntimeCleanup(state, [](lua_State* owner) noexcept {
        LuaExecutionScope cleanup(owner);
        if (cleanup.active() && editorBridge) {
            editorBridge->extension.reset();
        }
    });
    editorBridge->extension = std::move(handler);
}

}  // namespace ludork::standard

#include "EditorConsole.hpp"

#include <EditorCommandServices.hpp>
#include <EditorMessageHandler.hpp>

#include <cstdlib>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace ludork::standard::runtime {

void initializeEditorConsole(lua_State*, int) {
    const char* commandPort = std::getenv("LUDORK_COMMAND_PORT");
    if (commandPort != nullptr && *commandPort != '\0') {
        std::cerr << "[EditorBridge] The editor console is "
                     "unavailable in Web builds. Use the browser console "
                     "for runtime output."
                  << std::endl;
    }
}

void updateEditorConsole(lua_State*) {}

void shutdownEditorConsole(lua_State*) noexcept {}

}  // namespace ludork::standard::runtime

namespace ludork::standard {

std::uint64_t editorConnectionId() {
    return 0;
}

bool sendEditorMessage(std::uint64_t, std::string_view) {
    return false;
}

EditorWaitResult pollEditorDebugMessages(lua_State*, std::string_view) {
    return EditorWaitResult::Disconnected;
}

EditorWaitResult waitForEditorMessages(lua_State*, bool,
                                       const std::function<bool()>&) {
    return EditorWaitResult::Disconnected;
}

void setEditorPauseHandlers(lua_State*, EditorPauseHandlers) noexcept {}

void registerEditorCommandReloadHandler(lua_State*,
                                        EditorCommandReloadHandler) {}

void unregisterEditorCommandReloadHandler(lua_State*) noexcept {}

void registerEditorCommandModule(lua_State*, const char*, const char*,
                                 const char*, EditorCommandHandler) {}

void unregisterEditorCommandModule(lua_State*, const char*,
                                   EditorCommandHandler) noexcept {}

void installEditorMessageHandler(lua_State*,
                                 std::unique_ptr<EditorMessageHandler>) {
    throw std::runtime_error(
        "Editor message handlers are unavailable in Web builds.");
}

void registerEditorCommandBoolControlHandler(lua_State*, const char*,
                                             EditorCommandBoolControlHandler) {}

void unregisterEditorCommandBoolControlHandler(lua_State*,
                                               const char*) noexcept {}

}  // namespace ludork::standard

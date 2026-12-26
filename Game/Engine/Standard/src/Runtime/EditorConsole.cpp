#include <LudorkGenerated/EditorProtocolConstants.hpp>
#include "Asyncio.hpp"
#include "EditorConsole.hpp"
#include "EditorConsoleImpl.hpp"

#include <EditorCommandServices.hpp>
#include <EditorMessageHandler.hpp>
#include <LuaError.hpp>
#include <RuntimeSession.hpp>

#include <SFML/Network/IpAddress.hpp>
#include <SFML/Network/Socket.hpp>
#include <SFML/Network/TcpListener.hpp>
#include <SFML/Network/TcpSocket.hpp>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
}

#include <array>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <unordered_map>
#include <utility>

namespace ludork::standard::runtime {
namespace {

std::unique_ptr<EditorConsoleImpl> editorConsole;
std::uint64_t nextConnectionId = 0;

std::optional<unsigned short> readCommandPort() {
    const char* rawPort = std::getenv("LUDORK_COMMAND_PORT");
    if (rawPort == nullptr || *rawPort == '\0') {
        return std::nullopt;
    }
    unsigned int port{};
    const char* end = rawPort + std::char_traits<char>::length(rawPort);
    std::from_chars_result result = std::from_chars(rawPort, end, port);
    if (result.ec != std::errc{} || result.ptr != end || port == 0 ||
        port > 65535) {
        return std::nullopt;
    }
    return static_cast<unsigned short>(port);
}

void writeLuaError(lua_State* state) {
    const char* message = lua_tostring(state, -1);
    std::cerr << "[Console] "
              << (message == nullptr ? "unknown Lua error" : message)
              << std::endl;
}

bool ensureEnvironment(lua_State* state, EditorConsoleImpl& runtime) {
    if (runtime.environmentReference != LUA_NOREF) {
        return true;
    }

    lua_newtable(state);
    int environmentIndex = lua_absindex(state, -1);
    lua_newtable(state);
    lua_pushglobaltable(state);
    lua_setfield(state, -2, "__index");
    lua_setmetatable(state, environmentIndex);
    runtime.environmentReference = luaL_ref(state, LUA_REGISTRYINDEX);
    return true;
}

bool decodeMessage(lua_State* state, EditorConsoleImpl& runtime,
                   const std::string& line) {
    if (runtime.jsonDecodeReference == LUA_NOREF) {
        return false;
    }
    lua_rawgeti(state, LUA_REGISTRYINDEX, runtime.jsonDecodeReference);
    lua_pushlstring(state, line.data(), line.size());
    if (ludork::standard::protectedLuaCall(state, 1, 1) != LUA_OK) {
        writeLuaError(state);
        lua_pop(state, 1);
        return false;
    }
    if (!lua_istable(state, -1)) {
        lua_pop(state, 1);
        std::cerr << "[EditorBridge] Message must be a JSON object."
                  << std::endl;
        return false;
    }
    return true;
}

bool setChunkEnvironment(lua_State* state, int environmentReference) {
    lua_rawgeti(state, LUA_REGISTRYINDEX, environmentReference);
    const char* upvalueName = lua_setupvalue(state, -2, 1);
    if (upvalueName != nullptr) {
        return true;
    }
    lua_pop(state, 1);
    std::cerr << "[Console] Lua chunk has no environment." << std::endl;
    return false;
}

bool appendResult(lua_State* state, int resultIndex, std::string& output) {
    lua_getglobal(state, "tostring");
    lua_pushvalue(state, resultIndex);
    if (ludork::standard::protectedLuaCall(state, 1, 1) != LUA_OK) {
        writeLuaError(state);
        lua_pop(state, 1);
        return false;
    }
    std::size_t length{};
    const char* value = lua_tolstring(state, -1, &length);
    if (value != nullptr) {
        output.append(value, length);
    }
    lua_pop(state, 1);
    return true;
}

void executeCommand(lua_State* state, EditorConsoleImpl& runtime,
                    const std::string& command) {
    if (command == "$r") {
        if (runtime.reloadHandler == nullptr) {
            std::cerr << "ERROR:Lua hot reload is unavailable in this session."
                      << std::endl;
            return;
        }
        try {
            runtime.reloadHandler(state);
        } catch (const std::exception& error) {
            std::cerr << "ERROR:Lua hot reload failed: " << error.what()
                      << std::endl;
        }
        return;
    }
    int stackBase = lua_gettop(state);
    if (!ensureEnvironment(state, runtime)) {
        lua_settop(state, stackBase);
        return;
    }

    std::string expression = "return " + command;
    bool expressionMode = true;
    int status = luaL_loadbufferx(state, expression.data(), expression.size(),
                                  "=(console)", "t");
    if (status != LUA_OK) {
        lua_pop(state, 1);
        expressionMode = false;
        status = luaL_loadbufferx(state, command.data(), command.size(),
                                  "=(console)", "t");
    }
    if (status != LUA_OK) {
        writeLuaError(state);
        lua_settop(state, stackBase);
        return;
    }
    if (!setChunkEnvironment(state, runtime.environmentReference)) {
        lua_settop(state, stackBase);
        return;
    }

    status = ludork::standard::protectedLuaCall(state, 0, LUA_MULTRET);
    if (status != LUA_OK) {
        writeLuaError(state);
        lua_settop(state, stackBase);
        return;
    }

    int resultTop = lua_gettop(state);
    if (expressionMode && resultTop > stackBase) {
        std::string output;
        for (int index = stackBase + 1; index <= resultTop; ++index) {
            if (index > stackBase + 1) {
                output.push_back('\t');
            }
            if (!appendResult(state, index, output)) {
                lua_settop(state, stackBase);
                return;
            }
        }
        std::cout << output << std::endl;
    }
    lua_settop(state, stackBase);
}

bool injectInputEvents(lua_State* state, EditorConsoleImpl& runtime,
                       int messageIndex) {
    if (runtime.inputInjectReference == LUA_NOREF) {
        std::cerr << "[EditorBridge] No input handler is registered."
                  << std::endl;
        return false;
    }

    lua_getfield(state, messageIndex, "events");
    if (!lua_istable(state, -1)) {
        lua_pop(state, 1);
        std::cerr << "[EditorBridge] Input message requires an events array."
                  << std::endl;
        return false;
    }
    int eventsIndex = lua_absindex(state, -1);
    const std::size_t eventCount = lua_rawlen(state, eventsIndex);
    if (eventCount > ludork::generated::editor::BridgeInputBatch) {
        lua_pop(state, 1);
        std::cerr << "[EditorBridge] Too many input events." << std::endl;
        return false;
    }
    for (std::size_t index = 1; index <= eventCount; ++index) {
        lua_rawgeti(state, eventsIndex, static_cast<lua_Integer>(index));
        if (!lua_istable(state, -1)) {
            lua_pop(state, 1);
            std::cerr << "[EditorBridge] Input event must be a JSON object."
                      << std::endl;
            continue;
        }
        lua_rawgeti(state, LUA_REGISTRYINDEX, runtime.inputInjectReference);
        lua_insert(state, -2);
        if (ludork::standard::protectedLuaCall(state, 1, 0) != LUA_OK) {
            writeLuaError(state);
            lua_pop(state, 1);
            lua_pop(state, 1);
            return false;
        }
    }
    lua_pop(state, 1);
    return true;
}

bool requestShutdown(lua_State* state, EditorConsoleImpl& runtime) {
    if (runtime.shutdownReference == LUA_NOREF) {
        std::cerr << "[EditorBridge] No shutdown handler is registered."
                  << std::endl;
        return false;
    }
    lua_rawgeti(state, LUA_REGISTRYINDEX, runtime.shutdownReference);
    if (ludork::standard::protectedLuaCall(state, 0, 0) != LUA_OK) {
        writeLuaError(state);
        lua_pop(state, 1);
        return false;
    }
    return true;
}

void applyBoolControl(lua_State* state, EditorConsoleImpl& runtime,
                      int messageIndex) {
    lua_getfield(state, messageIndex, "name");
    std::size_t nameLength{};
    const char* rawName = lua_type(state, -1) == LUA_TSTRING
                              ? lua_tolstring(state, -1, &nameLength)
                              : nullptr;
    std::string name =
        rawName == nullptr ? std::string{} : std::string(rawName, nameLength);
    lua_pop(state, 1);
    if (name.empty()) {
        std::cerr << "[EditorBridge] Control message requires a name."
                  << std::endl;
        return;
    }

    lua_getfield(state, messageIndex, "enabled");
    if (!lua_isboolean(state, -1)) {
        lua_pop(state, 1);
        std::cerr << "[EditorBridge] Bool control requires enabled."
                  << std::endl;
        return;
    }
    bool enabled = lua_toboolean(state, -1) != 0;
    lua_pop(state, 1);

    auto handler = runtime.boolControlHandlers.find(name);
    if (handler == runtime.boolControlHandlers.end()) {
        std::cerr << "[EditorBridge] Unknown bool control: " << name
                  << std::endl;
        return;
    }
    handler->second(enabled);
}

bool processMessage(lua_State* state, EditorConsoleImpl& runtime,
                    const std::string& line) {
    int stackBase = lua_gettop(state);
    if (!decodeMessage(state, runtime, line)) {
        lua_settop(state, stackBase);
        return true;
    }

    int messageIndex = lua_absindex(state, -1);
    lua_getfield(state, messageIndex, "v");
    bool versionValid =
        lua_type(state, -1) == LUA_TNUMBER &&
        lua_tonumber(state, -1) == ludork::generated::editor::BridgeVersion;
    lua_pop(state, 1);
    if (!versionValid) {
        std::cerr << "[EditorBridge] Protocol version mismatch." << std::endl;
        lua_settop(state, stackBase);
        return false;
    }

    lua_getfield(state, messageIndex, "type");
    const char* rawType = lua_tostring(state, -1);
    std::string_view type = rawType == nullptr ? std::string_view{} : rawType;
    lua_pop(state, 1);

    bool defer = !runtime.debugActionPrefix.empty();
    if (defer && type == runtime.extension->type()) {
        lua_getfield(state, messageIndex, "action");
        const char* action = lua_tostring(state, -1);
        defer = !action || !std::string_view(action).starts_with(
                               runtime.debugActionPrefix);
        lua_pop(state, 1);
    }
    if (defer) {
        if (type == ludork::generated::editor::BridgeShutdown) {
            runtime.stopRequested = true;
        } else if (runtime.deferredMessages.size() + line.size() + 1 >
                   ludork::generated::editor::BridgeOutputBytes) {
            lua_settop(state, stackBase);
            return false;
        } else {
            runtime.deferredMessages.append(line).push_back('\n');
        }
    } else if (runtime.waiting && type != runtime.extension->type()) {
        if (type == ludork::generated::editor::BridgeShutdown) {
            runtime.stopRequested = true;
        } else if (type == ludork::generated::editor::BridgeControl) {
            runtime.deferredControl = line;
        } else if (type == ludork::generated::editor::BridgeCommand) {
            std::cerr << "[Console] Commands are unavailable while the "
                         "debugger is waiting."
                      << std::endl;
        }
    } else if (type == ludork::generated::editor::BridgeCommand) {
        lua_getfield(state, messageIndex, "command");
        std::size_t commandLength{};
        const char* command = lua_type(state, -1) == LUA_TSTRING
                                  ? lua_tolstring(state, -1, &commandLength)
                                  : nullptr;
        if (command != nullptr) {
            executeCommand(state, runtime, std::string(command, commandLength));
        } else {
            std::cerr << "[EditorBridge] Command message requires text."
                      << std::endl;
        }
        lua_pop(state, 1);
    } else if (type == ludork::generated::editor::BridgeInput) {
        injectInputEvents(state, runtime, messageIndex);
    } else if (type == ludork::generated::editor::BridgeShutdown) {
        requestShutdown(state, runtime);
    } else if (type == ludork::generated::editor::BridgeControl) {
        applyBoolControl(state, runtime, messageIndex);
    } else if (runtime.extension && type == runtime.extension->type()) {
        bool delivered = runtime.extension->receive(messageIndex);
        lua_settop(state, stackBase);
        return delivered;
    } else {
        std::cerr << "[EditorBridge] Unknown message type." << std::endl;
    }

    lua_settop(state, stackBase);
    return true;
}

bool processMessages(lua_State* state, EditorConsoleImpl& runtime) {
    std::size_t newline = runtime.input.find('\n');
    while (newline != std::string::npos && runtime.canReceive()) {
        std::string line = runtime.input.substr(0, newline);
        runtime.input.erase(0, newline + 1);
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.size() > ludork::generated::editor::BridgeMessageBytes) {
            std::cerr << "[EditorBridge] Message exceeds the size limit."
                      << std::endl;
            return false;
        }
        if (!line.empty() && !processMessage(state, runtime, line)) {
            return false;
        }
        newline = runtime.input.find('\n');
    }
    if (runtime.input.size() > ludork::generated::editor::BridgeMessageBytes) {
        std::cerr << "[EditorBridge] Message exceeds the size limit."
                  << std::endl;
        return false;
    }
    return true;
}

void disconnectClient(EditorConsoleImpl& runtime) {
    runtime.client.disconnect();
    runtime.connected = false;
    runtime.input.clear();
    runtime.deferredControl.clear();
    runtime.deferredMessages.clear();
    runtime.output.clear();
    if (runtime.extension) {
        runtime.extension->clearMessages();
    }
    runtime.outputOffset = 0;
    runtime.outputSize = 0;
    runtime.connectionId = 0;
}

bool flushOutput(EditorConsoleImpl& runtime) {
    while (!runtime.output.empty()) {
        const std::string& message = runtime.output.front();
        std::size_t sent = 0;
        const sf::Socket::Status status =
            runtime.client.send(message.data() + runtime.outputOffset,
                                message.size() - runtime.outputOffset, sent);
        runtime.outputOffset += sent;
        runtime.outputSize -= sent;
        if (runtime.outputOffset == message.size()) {
            runtime.output.pop_front();
            runtime.outputOffset = 0;
        }
        if (status == sf::Socket::Status::NotReady ||
            status == sf::Socket::Status::Partial) {
            return true;
        }
        if (status != sf::Socket::Status::Done) {
            return false;
        }
    }
    return true;
}

bool queueMessage(EditorConsoleImpl& runtime, std::string_view message) {
    if (!runtime.connected || message.empty() ||
        message.size() > ludork::generated::editor::BridgeMessageBytes ||
        message.find_first_of("\r\n") != std::string_view::npos) {
        return false;
    }
    if (runtime.outputSize + message.size() + 1 >
        ludork::generated::editor::BridgeOutputBytes) {
        std::cerr << "[EditorBridge] Output exceeds the size limit."
                  << std::endl;
        disconnectClient(runtime);
        return false;
    }
    runtime.output.emplace_back(message);
    runtime.output.back().push_back('\n');
    runtime.outputSize += message.size() + 1;
    return true;
}

bool pumpEditorMessages(EditorConsoleImpl& runtime) {
    lua_State* state = runtime.state;
    if (!runtime.connected) {
        sf::Socket::Status acceptStatus =
            runtime.listener.accept(runtime.client);
        if (acceptStatus != sf::Socket::Status::Done) {
            return acceptStatus == sf::Socket::Status::NotReady;
        }
        runtime.connected = true;
        runtime.connectionId = ++nextConnectionId;
        runtime.input.clear();
        runtime.client.setBlocking(false);
        queueMessage(
            runtime,
            "{\"v\":" +
                std::to_string(ludork::generated::editor::BridgeVersion) +
                ",\"type\":\"" + ludork::generated::editor::BridgeReady +
                "\"}");
    }

    if (runtime.debugActionPrefix.empty() &&
        !runtime.deferredMessages.empty()) {
        runtime.input.insert(0, runtime.deferredMessages);
        runtime.deferredMessages.clear();
    }
    if (!runtime.waiting && runtime.debugActionPrefix.empty() &&
        !runtime.deferredControl.empty()) {
        const std::string control = std::exchange(runtime.deferredControl, {});
        if (!processMessage(state, runtime, control)) {
            disconnectClient(runtime);
            return false;
        }
    }
    if (!runtime.input.empty() && !processMessages(state, runtime)) {
        disconnectClient(runtime);
        return false;
    }
    std::array<char, 4096> buffer{};
    for (int batch = 0; runtime.connected && runtime.canReceive() && batch < 64;
         ++batch) {
        std::size_t received{};
        sf::Socket::Status status =
            runtime.client.receive(buffer.data(), buffer.size(), received);
        if (status == sf::Socket::Status::Done) {
            if (received == 0) {
                break;
            }
            runtime.input.append(buffer.data(), received);
            if (!processMessages(state, runtime)) {
                disconnectClient(runtime);
                break;
            }
            continue;
        }
        if (status == sf::Socket::Status::NotReady) {
            break;
        }
        disconnectClient(runtime);
    }
    if (runtime.stopRequested) {
        return true;
    }
    while (runtime.connected && runtime.extension) {
        const std::string_view message = runtime.extension->nextMessage();
        if (message.empty() ||
            runtime.outputSize + message.size() + 1 >
                ludork::generated::editor::BridgeOutputBytes) {
            break;
        }
        if (!queueMessage(runtime, message)) {
            break;
        }
        runtime.extension->consumeMessage();
    }
    if (runtime.connected && !flushOutput(runtime)) {
        disconnectClient(runtime);
    }
    return runtime.connected;
}

int& commandHandlerReference(EditorConsoleImpl& console,
                             EditorCommandHandler handler) {
    return handler == EditorCommandHandler::Input ? console.inputInjectReference
                                                  : console.shutdownReference;
}

}  // namespace

void initializeEditorConsole(lua_State* state, int jsonDecodeIndex) {
    if (editorConsole) {
        shutdownEditorConsole(state);
    }

    const char* rawPort = std::getenv("LUDORK_COMMAND_PORT");
    if (rawPort == nullptr || *rawPort == '\0') {
        return;
    }
    std::optional<unsigned short> port = readCommandPort();
    if (!port) {
        std::cerr << "[Console] Invalid LUDORK_COMMAND_PORT." << std::endl;
        return;
    }
    if (!lua_isfunction(state, jsonDecodeIndex)) {
        std::cerr << "[Console] JSON codec is not callable." << std::endl;
        return;
    }
    jsonDecodeIndex = lua_absindex(state, jsonDecodeIndex);

    std::unique_ptr<EditorConsoleImpl> runtime =
        std::make_unique<EditorConsoleImpl>();
    sf::Socket::Status status =
        runtime->listener.listen(*port, sf::IpAddress::LocalHostV4);
    if (status != sf::Socket::Status::Done) {
        std::cerr << "[Console] Failed to listen on 127.0.0.1:" << *port
                  << std::endl;
        return;
    }
    runtime->listener.setBlocking(false);
    runtime->state = state;
    lua_pushvalue(state, jsonDecodeIndex);
    runtime->jsonDecodeReference = luaL_ref(state, LUA_REGISTRYINDEX);
    editorConsole = std::move(runtime);
}

void updateEditorConsole(lua_State* state) {
    LuaExecutionScope execution(state);
    if (!execution.active() || !editorConsole ||
        editorConsole->state != state || editorConsole->waiting ||
        editorConsole->stopRequested) {
        return;
    }
    pumpEditorMessages(*editorConsole);
}

void shutdownEditorConsole(lua_State* state) noexcept {
    if (!editorConsole || editorConsole->state != state) {
        return;
    }
    if (editorConsole->environmentReference != LUA_NOREF) {
        luaL_unref(state, LUA_REGISTRYINDEX,
                   editorConsole->environmentReference);
        editorConsole->environmentReference = LUA_NOREF;
    }
    if (editorConsole->jsonDecodeReference != LUA_NOREF) {
        luaL_unref(state, LUA_REGISTRYINDEX,
                   editorConsole->jsonDecodeReference);
        editorConsole->jsonDecodeReference = LUA_NOREF;
    }
    if (editorConsole->inputInjectReference != LUA_NOREF) {
        luaL_unref(state, LUA_REGISTRYINDEX,
                   editorConsole->inputInjectReference);
        editorConsole->inputInjectReference = LUA_NOREF;
    }
    if (editorConsole->shutdownReference != LUA_NOREF) {
        luaL_unref(state, LUA_REGISTRYINDEX, editorConsole->shutdownReference);
        editorConsole->shutdownReference = LUA_NOREF;
    }
    disconnectClient(*editorConsole);
    editorConsole->listener.close();
    editorConsole.reset();
}

void setEditorCommandReloadHandler(lua_State* state,
                                   EditorCommandReloadHandler handler) {
    if (editorConsole && editorConsole->state == state) {
        editorConsole->reloadHandler = handler;
    }
}

void setEditorCommandBoolControlHandler(
    lua_State* state, const char* name,
    EditorCommandBoolControlHandler handler) {
    if (!editorConsole || editorConsole->state != state || name == nullptr ||
        *name == '\0' || handler == nullptr) {
        return;
    }
    editorConsole->boolControlHandlers[name] = handler;
}

void clearEditorCommandBoolControlHandler(lua_State* state,
                                          const char* name) noexcept {
    if (!editorConsole || editorConsole->state != state || name == nullptr ||
        *name == '\0') {
        return;
    }
    editorConsole->boolControlHandlers.erase(name);
}

}  // namespace ludork::standard::runtime

namespace ludork::standard {

std::uint64_t editorConnectionId() {
    LuaExecutionScope execution;
    if (!execution.active() || !runtime::editorConsole ||
        runtime::editorConsole->state != execution.state()) {
        return 0;
    }
    return runtime::editorConsole->connectionId;
}

bool sendEditorMessage(std::uint64_t connectionId, std::string_view message) {
    LuaExecutionScope execution;
    if (!execution.active() || !runtime::editorConsole || connectionId == 0 ||
        runtime::editorConsole->state != execution.state() ||
        runtime::editorConsole->connectionId != connectionId) {
        return false;
    }
    return runtime::queueMessage(*runtime::editorConsole, message);
}

void setEditorPauseHandlers(lua_State* state,
                            EditorPauseHandlers handlers) noexcept {
    LuaExecutionScope execution(state);
    if (execution.active() && runtime::editorConsole &&
        runtime::editorConsole->state == execution.state()) {
        runtime::editorConsole->pauseHandlers = handlers;
    }
}

EditorWaitResult pollEditorDebugMessages(lua_State* state,
                                         std::string_view actionPrefix) {
    LuaExecutionScope execution(state);
    if (!execution.active() || !runtime::editorConsole ||
        runtime::editorConsole->state != execution.state()) {
        return EditorWaitResult::Disconnected;
    }
    auto& console = *runtime::editorConsole;
    if (!console.connected || !console.extension) {
        return EditorWaitResult::Disconnected;
    }
    if (console.waiting || !console.debugActionPrefix.empty() ||
        actionPrefix.empty()) {
        return EditorWaitResult::Completed;
    }
    struct PollScope {
        runtime::EditorConsoleImpl& console;
        ~PollScope() {
            console.debugActionPrefix = {};
        }
    } scope{console};
    console.debugActionPrefix = actionPrefix;
    if (!runtime::pumpEditorMessages(console)) {
        return EditorWaitResult::Disconnected;
    }
    if (console.stopRequested || isRuntimeStopping(console.state)) {
        if (console.pauseHandlers.stop) {
            console.pauseHandlers.stop();
        }
        return EditorWaitResult::Stopped;
    }
    return EditorWaitResult::Completed;
}

EditorWaitResult waitForEditorMessages(lua_State* state, bool startup,
                                       const std::function<bool()>& waiting) {
    LuaExecutionScope execution(state);
    if (!execution.active() || !runtime::editorConsole ||
        runtime::editorConsole->state != execution.state()) {
        return EditorWaitResult::Disconnected;
    }
    auto& console = *runtime::editorConsole;
    if (console.stopRequested || isRuntimeStopping(console.state)) {
        return EditorWaitResult::Stopped;
    }
    if (!console.extension || (!startup && !console.connected)) {
        return EditorWaitResult::Disconnected;
    }
    if (console.waiting || !waiting) {
        throw std::logic_error("Invalid nested editor wait");
    }

    using Clock = std::chrono::steady_clock;
    struct WaitScope {
        runtime::EditorConsoleImpl& console;
        bool startup;
        Clock::time_point started = Clock::now();

        ~WaitScope() {
            console.waiting = nullptr;
            if (!startup) {
                if (console.pauseHandlers.setPaused) {
                    console.pauseHandlers.setPaused(false);
                }
                asyncio::excludePausedTime(
                    std::chrono::duration<double>(Clock::now() - started)
                        .count());
            }
        }
    };
    WaitScope scope{console, startup};
    console.waiting = &waiting;
    if (!startup && console.pauseHandlers.setPaused) {
        console.pauseHandlers.setPaused(true);
    }
    const bool pumpWindow =
        !startup && console.ownerThread == std::this_thread::get_id();
    for (;;) {
        if (pumpWindow && console.pauseHandlers.pumpEvents &&
            !console.pauseHandlers.pumpEvents()) {
            console.stopRequested = true;
        }
        if (!console.stopRequested && !runtime::pumpEditorMessages(console)) {
            return EditorWaitResult::Disconnected;
        }
        if (console.stopRequested || isRuntimeStopping(console.state)) {
            if (console.pauseHandlers.stop) {
                console.pauseHandlers.stop();
            }
            return EditorWaitResult::Stopped;
        }
        if (!waiting() &&
            (!startup || (console.output.empty() &&
                          console.extension->nextMessage().empty()))) {
            return EditorWaitResult::Completed;
        }
        if (startup &&
            Clock::now() - scope.started >= std::chrono::seconds(10)) {
            return EditorWaitResult::TimedOut;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

void registerEditorCommandModule(lua_State* state, const char* moduleName,
                                 const char* typeName, const char* methodName,
                                 EditorCommandHandler handler) {
    LuaExecutionScope execution(state);
    if (!execution.active() || !runtime::editorConsole ||
        runtime::editorConsole->state != state || !moduleName || !*moduleName ||
        !typeName || !methodName) {
        return;
    }
    const int stackBase = lua_gettop(state);
    if (lua_getglobal(state, moduleName) == LUA_TTABLE) {
        auto& console = *runtime::editorConsole;
        if (console.extension) {
            console.extension->moduleRegistered(moduleName);
        }
        runtime::ensureEnvironment(state, console);
        lua_rawgeti(state, LUA_REGISTRYINDEX, console.environmentReference);
        lua_pushvalue(state, -2);
        lua_setfield(state, -2, moduleName);
        lua_pop(state, 1);
        if (lua_getfield(state, -1, typeName) == LUA_TTABLE &&
            lua_getfield(state, -1, methodName) == LUA_TFUNCTION) {
            int& reference = runtime::commandHandlerReference(console, handler);
            luaL_unref(state, LUA_REGISTRYINDEX, reference);
            reference = luaL_ref(state, LUA_REGISTRYINDEX);
        }
    }
    lua_settop(state, stackBase);
}

void unregisterEditorCommandModule(lua_State* state, const char* moduleName,
                                   EditorCommandHandler handler) noexcept {
    LuaExecutionScope execution(state);
    if (!execution.active() || !runtime::editorConsole ||
        runtime::editorConsole->state != state || !moduleName || !*moduleName) {
        return;
    }
    auto& console = *runtime::editorConsole;
    int& reference = runtime::commandHandlerReference(console, handler);
    luaL_unref(state, LUA_REGISTRYINDEX, reference);
    reference = LUA_NOREF;
    if (console.environmentReference != LUA_NOREF) {
        lua_rawgeti(state, LUA_REGISTRYINDEX, console.environmentReference);
        lua_pushnil(state);
        lua_setfield(state, -2, moduleName);
        lua_pop(state, 1);
    }
}

void installEditorMessageHandler(
    lua_State* state, std::unique_ptr<EditorMessageHandler> handler) {
    LuaExecutionScope execution(state);
    if (!execution.active() || !runtime::editorConsole ||
        runtime::editorConsole->state != state ||
        runtime::editorConsole->extension || !handler) {
        throw std::runtime_error("Editor bridge unavailable or already in use");
    }
    registerRuntimeCleanup(state, [](lua_State* owner) noexcept {
        LuaExecutionScope cleanup(owner);
        if (cleanup.active() && runtime::editorConsole &&
            runtime::editorConsole->state == owner) {
            runtime::editorConsole->extension.reset();
        }
    });
    runtime::editorConsole->extension = std::move(handler);
}

void registerEditorCommandReloadHandler(lua_State* state,
                                        EditorCommandReloadHandler handler) {
    LuaExecutionScope execution(state);
    if (execution.active()) {
        runtime::setEditorCommandReloadHandler(execution.state(), handler);
    }
}

void unregisterEditorCommandReloadHandler(lua_State* state) noexcept {
    LuaExecutionScope execution(state);
    if (execution.active()) {
        runtime::setEditorCommandReloadHandler(execution.state(), nullptr);
    }
}

void registerEditorCommandBoolControlHandler(
    lua_State* state, const char* name,
    EditorCommandBoolControlHandler handler) {
    LuaExecutionScope execution(state);
    if (!execution.active()) {
        return;
    }
    runtime::setEditorCommandBoolControlHandler(state, name, handler);
}

void unregisterEditorCommandBoolControlHandler(lua_State* state,
                                               const char* name) noexcept {
    LuaExecutionScope execution(state);
    if (!execution.active()) {
        return;
    }
    runtime::clearEditorCommandBoolControlHandler(state, name);
}

}  // namespace ludork::standard

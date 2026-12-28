#include "EditorConsole.hpp"

#include <EditorCommandServices.hpp>
#include <EditorMessageHandler.hpp>
#include <LuaError.hpp>
#include <LuaGlue/Value.hpp>
#include <LudorkGenerated/EditorProtocolConstants.hpp>
#include <ProfilerControl.hpp>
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
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <functional>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>

namespace ludork::editor_bridge {
using standard::EditorCommandHandler;
using standard::EditorWaitResult;
namespace {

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
    const char* message =
        lua_type(state, -1) == LUA_TSTRING ? lua_tostring(state, -1) : nullptr;
    std::cerr << "[Console] "
              << (message == nullptr ? "unknown Lua error" : message)
              << std::endl;
}

void createEnvironment(lua_State* state, EditorConsole& runtime) {
    lua_newtable(state);
    int environmentIndex = lua_absindex(state, -1);
    lua_newtable(state);
    lua_pushglobaltable(state);
    lua_setfield(state, -2, "__index");
    lua_setmetatable(state, environmentIndex);
    runtime.environmentReference = luaL_ref(state, LUA_REGISTRYINDEX);
}

bool decodeMessage(lua_State* state, EditorConsole& runtime,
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
    if (!lua_checkstack(state, 3)) {
        throw std::runtime_error("Lua stack cannot grow for console results");
    }
    lua_pushcfunction(state, [](lua_State* target) {
        lua_getglobal(target, "tostring");
        lua_pushvalue(target, 1);
        lua_call(target, 1, 1);
        return 1;
    });
    lua_pushvalue(state, resultIndex);
    if (ludork::standard::protectedLuaCall(state, 1, 1) != LUA_OK) {
        writeLuaError(state);
        lua_pop(state, 1);
        return false;
    }
    std::size_t length{};
    const char* value = lua_type(state, -1) == LUA_TSTRING
                            ? lua_tolstring(state, -1, &length)
                            : nullptr;
    if (value != nullptr) {
        output.append(value, length);
    }
    lua_pop(state, 1);
    return true;
}

void executeCommand(lua_State* state, EditorConsole& runtime,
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

bool injectInputEvents(lua_State* state, EditorConsole& runtime,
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

bool requestShutdown(lua_State* state, EditorConsole& runtime) {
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

std::string_view pushStringField(lua_State* state, int messageIndex,
                                 const char* field) {
    if (lua_getfield(state, messageIndex, field) != LUA_TSTRING) {
        return {};
    }
    std::size_t length{};
    const char* text = lua_tolstring(state, -1, &length);
    return {text, length};
}

void applyBoolControl(lua_State* state, int messageIndex) {
    const auto name = pushStringField(state, messageIndex, "name");
    if (name.empty()) {
        std::cerr << "[EditorBridge] Control message requires a name."
                  << std::endl;
        return;
    }
    if (name != ludork::generated::editor::BridgePerformanceMonitor) {
        std::cerr << "[EditorBridge] Unknown bool control: " << name
                  << std::endl;
        return;
    }
    lua_pop(state, 1);

    lua_getfield(state, messageIndex, "enabled");
    if (!lua_isboolean(state, -1)) {
        lua_pop(state, 1);
        std::cerr << "[EditorBridge] Bool control requires enabled."
                  << std::endl;
        return;
    }
    bool enabled = lua_toboolean(state, -1) != 0;
    lua_pop(state, 1);

    setProfilerEnabled(enabled);
}

bool dispatchMessage(lua_State* state, EditorConsole& runtime,
                     const std::string& line) {
    if (!decodeMessage(state, runtime, line)) {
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
        return false;
    }

    const auto type = pushStringField(state, messageIndex, "type");

    bool defer = !runtime.debugActionPrefix.empty();
    if (defer && type == runtime.extension->type()) {
        const auto action = pushStringField(state, messageIndex, "action");
        defer = !action.starts_with(runtime.debugActionPrefix);
        lua_pop(state, 1);
    }
    if (defer) {
        if (type == ludork::generated::editor::BridgeShutdown) {
            runtime.stopRequested = true;
        } else if (runtime.deferredMessages.size() + line.size() + 1 >
                   ludork::generated::editor::BridgeOutputBytes) {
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
        applyBoolControl(state, messageIndex);
    } else if (runtime.extension && type == runtime.extension->type()) {
        return runtime.extension->receive(messageIndex);
    } else {
        std::cerr << "[EditorBridge] Unknown message type." << std::endl;
    }
    return true;
}

bool processMessage(lua_State* state, EditorConsole& runtime,
                    const std::string& line) {
    struct Message {
        EditorConsole& runtime;
        const std::string& line;
        bool accepted{};
    } message{runtime, line};
    try {
        lua_glue::detail::ProtectedCallOperation(
            state,
            [](lua_State* target) {
                return standard::protectedLuaCallback(target, [target] {
                    auto& data =
                        *static_cast<Message*>(lua_touserdata(target, 1));
                    data.accepted =
                        dispatchMessage(target, data.runtime, data.line);
                    return 0;
                });
            },
            &message);
    } catch (const std::exception& error) {
        std::cerr << "[EditorBridge] Message dispatch failed: " << error.what()
                  << std::endl;
        return false;
    }
    return message.accepted;
}

bool processMessages(lua_State* state, EditorConsole& runtime) {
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

void disconnectClient(EditorConsole& runtime) {
    setProfilerEnabled(false);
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
    runtime.connection = 0;
}

bool flushOutput(EditorConsole& runtime) {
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

bool queueMessage(EditorConsole& runtime, std::string_view message) {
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

bool pumpEditorMessages(EditorConsole& runtime) {
    lua_State* state = runtime.state;
    if (!runtime.connected) {
        sf::Socket::Status acceptStatus =
            runtime.listener.accept(runtime.client);
        if (acceptStatus != sf::Socket::Status::Done) {
            return acceptStatus == sf::Socket::Status::NotReady;
        }
        runtime.connected = true;
        runtime.connection = ++nextConnectionId;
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

int& commandHandlerReference(EditorConsole& console,
                             EditorCommandHandler handler) {
    return handler == EditorCommandHandler::Input ? console.inputInjectReference
                                                  : console.shutdownReference;
}

}  // namespace

EditorConsole::EditorConsole(lua_State* owner) : state(owner) {
    const auto port = readCommandPort();
    if (!port) {
        throw std::runtime_error("Invalid LUDORK_COMMAND_PORT");
    }
    if (listener.listen(*port, sf::IpAddress::LocalHostV4) !=
        sf::Socket::Status::Done) {
        throw std::runtime_error("Failed to listen on 127.0.0.1:" +
                                 std::to_string(*port));
    }
    listener.setBlocking(false);
    lua_glue::detail::ProtectedCallOperation(
        state,
        [](lua_State* target) {
            auto* self = static_cast<EditorConsole*>(lua_touserdata(target, 1));
            lua_getfield(target, LUA_REGISTRYINDEX, LUA_LOADED_TABLE);
            lua_getfield(target, -1, "cjson");
            if (lua_getfield(target, -1, "decode") != LUA_TFUNCTION) {
                return luaL_error(target,
                                  "cjson decode function is not defined");
            }
            self->jsonDecodeReference = luaL_ref(target, LUA_REGISTRYINDEX);
            createEnvironment(target, *self);
            return 0;
        },
        this);
}

EditorConsole::~EditorConsole() {
    shutdownProfiler();
    if (!lua_checkstack(state, 1)) {
        return;
    }
    luaL_unref(state, LUA_REGISTRYINDEX, environmentReference);
    luaL_unref(state, LUA_REGISTRYINDEX, jsonDecodeReference);
    luaL_unref(state, LUA_REGISTRYINDEX, inputInjectReference);
    luaL_unref(state, LUA_REGISTRYINDEX, shutdownReference);
}

bool EditorConsole::canReceive() const {
    return !stopRequested && (!waiting || (*waiting)());
}

void EditorConsole::update() {
    if (!waiting && !stopRequested) {
        pumpEditorMessages(*this);
    }
}

std::uint64_t EditorConsole::connectionId() const noexcept {
    return connection;
}

bool EditorConsole::send(std::uint64_t id, std::string_view message) {
    return id != 0 && connection == id && queueMessage(*this, message);
}

EditorWaitResult EditorConsole::poll(std::string_view actionPrefix) {
    auto& console = *this;
    if (!console.connected || !console.extension) {
        return EditorWaitResult::Disconnected;
    }
    if (console.waiting || !console.debugActionPrefix.empty() ||
        actionPrefix.empty()) {
        return EditorWaitResult::Completed;
    }
    struct PollScope {
        EditorConsole& console;
        ~PollScope() {
            console.debugActionPrefix = {};
        }
    } scope{console};
    console.debugActionPrefix = actionPrefix;
    if (!pumpEditorMessages(console)) {
        return EditorWaitResult::Disconnected;
    }
    if (console.stopRequested || standard::isRuntimeStopping(console.state)) {
        if (console.pauseHandlers.stop) {
            console.pauseHandlers.stop();
        }
        return EditorWaitResult::Stopped;
    }
    return EditorWaitResult::Completed;
}

EditorWaitResult EditorConsole::wait(bool startup,
                                     const std::function<bool()>& predicate) {
    auto& console = *this;
    if (console.stopRequested || standard::isRuntimeStopping(console.state)) {
        return EditorWaitResult::Stopped;
    }
    if (!console.extension || (!startup && !console.connected)) {
        return EditorWaitResult::Disconnected;
    }
    if (console.waiting || !predicate) {
        throw std::logic_error("Invalid nested editor wait");
    }

    using Clock = std::chrono::steady_clock;
    struct WaitScope {
        EditorConsole& console;
        bool startup;
        Clock::time_point started = Clock::now();

        ~WaitScope() {
            console.waiting = nullptr;
            if (!startup) {
                if (console.pauseHandlers.setPaused) {
                    console.pauseHandlers.setPaused(false);
                }
                EditorConsole::excludePausedTime(
                    std::chrono::duration<double>(Clock::now() - started)
                        .count());
            }
        }
    };
    WaitScope scope{console, startup};
    console.waiting = &predicate;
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
        if (!console.stopRequested && !pumpEditorMessages(console)) {
            return EditorWaitResult::Disconnected;
        }
        if (console.stopRequested ||
            standard::isRuntimeStopping(console.state)) {
            if (console.pauseHandlers.stop) {
                console.pauseHandlers.stop();
            }
            return EditorWaitResult::Stopped;
        }
        if (!predicate() &&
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

void EditorConsole::registerCommand(const char* moduleName,
                                    const char* typeName,
                                    const char* methodName,
                                    EditorCommandHandler handler) {
    if (!moduleName || !*moduleName || !typeName || !methodName) {
        return;
    }
    struct Registration {
        EditorConsole& console;
        const char* module;
        const char* type;
        const char* method;
        EditorCommandHandler handler;
        bool found{};
    } registration{*this, moduleName, typeName, methodName, handler};
    lua_glue::detail::ProtectedCallOperation(
        state,
        [](lua_State* target) {
            auto& data = *static_cast<Registration*>(lua_touserdata(target, 1));
            if (lua_getglobal(target, data.module) != LUA_TTABLE) {
                return 0;
            }
            data.found = true;
            lua_rawgeti(target, LUA_REGISTRYINDEX,
                        data.console.environmentReference);
            lua_pushvalue(target, -2);
            lua_setfield(target, -2, data.module);
            lua_pop(target, 1);
            if (lua_getfield(target, -1, data.type) == LUA_TTABLE &&
                lua_getfield(target, -1, data.method) == LUA_TFUNCTION) {
                int& reference =
                    commandHandlerReference(data.console, data.handler);
                const int next = luaL_ref(target, LUA_REGISTRYINDEX);
                luaL_unref(target, LUA_REGISTRYINDEX, reference);
                reference = next;
            }
            return 0;
        },
        &registration);
    if (registration.found && extension) {
        extension->moduleRegistered(moduleName);
    }
}

void EditorConsole::unregisterCommand(const char* moduleName,
                                      EditorCommandHandler handler) noexcept {
    if (!moduleName || !*moduleName || !lua_checkstack(state, 3)) {
        return;
    }
    int& reference = commandHandlerReference(*this, handler);
    luaL_unref(state, LUA_REGISTRYINDEX, reference);
    reference = LUA_NOREF;
    if (environmentReference != LUA_NOREF) {
        const int base = lua_gettop(state);
        lua_pushcfunction(state, [](lua_State* target) {
            lua_pushnil(target);
            const auto* name =
                static_cast<const char* const*>(lua_touserdata(target, 2));
            lua_setfield(target, 1, *name);
            return 0;
        });
        lua_rawgeti(state, LUA_REGISTRYINDEX, environmentReference);
        lua_pushlightuserdata(state, &moduleName);
        if (lua_pcall(state, 2, 0, 0) != LUA_OK) {
            writeLuaError(state);
            lua_settop(state, base);
        }
    }
}

}  // namespace ludork::editor_bridge

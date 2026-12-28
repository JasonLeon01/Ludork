#pragma once

#include <EditorBridge.hpp>
#include <EditorCommandServices.hpp>
#include <EditorMessageHandler.hpp>
#include <SFML/Network/TcpListener.hpp>
#include <SFML/Network/TcpSocket.hpp>

extern "C" {
#include <lauxlib.h>
}

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <string_view>
#include <thread>

namespace ludork::editor_bridge {

struct EditorConsole final : standard::EditorBridge {
    explicit EditorConsole(lua_State* state);
    ~EditorConsole() override;

    void update() override;
    std::uint64_t connectionId() const noexcept override;
    bool send(std::uint64_t connection, std::string_view message) override;
    void registerCommand(const char* moduleName, const char* typeName,
                         const char* methodName,
                         standard::EditorCommandHandler handler) override;
    void unregisterCommand(
        const char* moduleName,
        standard::EditorCommandHandler handler) noexcept override;
    standard::EditorWaitResult poll(std::string_view actionPrefix) override;
    standard::EditorWaitResult wait(
        bool startup, const std::function<bool()>& waiting) override;
    bool canReceive() const;

    lua_State* state;
    sf::TcpListener listener;
    sf::TcpSocket client;
    std::string input;
    std::deque<std::string> output;
    std::size_t outputOffset{};
    std::size_t outputSize{};
    std::uint64_t connection{};
    int environmentReference{LUA_NOREF};
    int jsonDecodeReference{LUA_NOREF};
    int inputInjectReference{LUA_NOREF};
    int shutdownReference{LUA_NOREF};
    std::thread::id ownerThread{std::this_thread::get_id()};
    const std::function<bool()>* waiting{};
    std::string_view debugActionPrefix;
    std::string deferredMessages;
    std::string deferredControl;
    bool stopRequested{};
    bool connected{};
};

}  // namespace ludork::editor_bridge

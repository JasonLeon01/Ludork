#pragma once

#include <EditorCommandServices.hpp>
#include <EditorMessageHandler.hpp>
#include <SFML/Network/TcpListener.hpp>
#include <SFML/Network/TcpSocket.hpp>

extern "C" {
#include <lauxlib.h>
}

#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>

namespace ludork::standard::runtime {

struct EditorConsoleImpl {
    lua_State* state{};
    sf::TcpListener listener;
    sf::TcpSocket client;
    std::string input;
    std::deque<std::string> output;
    std::unique_ptr<EditorMessageHandler> extension;
    std::size_t outputOffset{};
    std::size_t outputSize{};
    std::uint64_t connectionId{};
    int environmentReference{LUA_NOREF};
    int jsonDecodeReference{LUA_NOREF};
    int inputInjectReference{LUA_NOREF};
    int shutdownReference{LUA_NOREF};
    EditorCommandReloadHandler reloadHandler{};
    EditorPauseHandlers pauseHandlers;
    std::thread::id ownerThread{std::this_thread::get_id()};
    const std::function<bool()>* waiting{};
    std::string_view debugActionPrefix;
    std::string deferredMessages;
    std::string deferredControl;
    bool stopRequested{};
    std::unordered_map<std::string, EditorCommandBoolControlHandler>
        boolControlHandlers;
    bool connected{};

    bool canReceive() const {
        return !stopRequested && (!waiting || (*waiting)());
    }
};

}  // namespace ludork::standard::runtime

#pragma once

#include "LiveDebugSession.hpp"

#include <EditorMessageHandler.hpp>

#include <cstddef>
#include <deque>
#include <string>
#include <string_view>

namespace ludork::live_debug {

class Module final : public standard::EditorMessageHandler {
public:
    explicit Module(lua_State* state);
    void waitForStartup();
    std::string_view type() const noexcept override;
    bool receive(int index) override;
    std::string_view nextMessage() const noexcept override;
    void consumeMessage() noexcept override;
    void clearMessages() noexcept override;
    void moduleRegistered(std::string_view name) override;

private:
    void failure(const std::string& id, const std::string& run,
                 const char* reason);
    void queue(const std::string& id, const std::string& run,
               const LuaValue& result);
    lua_State* state_;
    LuaValue encode_;
    LiveDebugSession session_;
    std::deque<std::string> messages_;
    std::size_t bytes_{};
};
}  // namespace ludork::live_debug

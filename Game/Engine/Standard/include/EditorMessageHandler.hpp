#pragma once

#include <StandardApi.hpp>
#include <functional>
#include <memory>
#include <string_view>

struct lua_State;

namespace ludork::standard {
class EditorMessageHandler {
public:
    virtual ~EditorMessageHandler() = default;
    virtual std::string_view type() const noexcept = 0;
    virtual bool receive(int messageIndex) = 0;
    virtual std::string_view nextMessage() const noexcept = 0;
    virtual void consumeMessage() noexcept = 0;
    virtual void clearMessages() noexcept = 0;
    virtual void moduleRegistered(std::string_view name) = 0;
};

LUDORK_STANDARD_API void installEditorMessageHandler(
    lua_State* state, std::unique_ptr<EditorMessageHandler> handler);

enum class EditorWaitResult {
    Completed,
    Disconnected,
    Stopped,
    TimedOut
};

LUDORK_STANDARD_API EditorWaitResult waitForEditorMessages(
    lua_State* state, bool startup, const std::function<bool()>& waiting);
LUDORK_STANDARD_API EditorWaitResult
pollEditorDebugMessages(lua_State* state, std::string_view actionPrefix);
}  // namespace ludork::standard

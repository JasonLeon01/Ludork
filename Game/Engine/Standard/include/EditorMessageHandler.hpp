#pragma once

#include <StandardApi.hpp>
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
};

LUDORK_STANDARD_API void installEditorMessageHandler(
    lua_State* state, std::unique_ptr<EditorMessageHandler> handler);
}  // namespace ludork::standard

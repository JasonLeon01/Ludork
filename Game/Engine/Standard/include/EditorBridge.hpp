#pragma once

#include <EditorCommandServices.hpp>
#include <EditorMessageHandler.hpp>
#include <StandardApi.hpp>
#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>

struct lua_State;

namespace ludork::standard {

class EditorBridge {
public:
    virtual ~EditorBridge() = default;
    virtual void update() = 0;
    virtual std::uint64_t connectionId() const noexcept = 0;
    virtual bool send(std::uint64_t connection, std::string_view message) = 0;
    virtual void registerCommand(const char* moduleName, const char* typeName,
                                 const char* methodName,
                                 EditorCommandHandler handler) = 0;
    virtual void unregisterCommand(const char* moduleName,
                                   EditorCommandHandler handler) noexcept = 0;
    virtual EditorWaitResult poll(std::string_view actionPrefix) = 0;
    virtual EditorWaitResult wait(bool startup,
                                  const std::function<bool()>& waiting) = 0;

    EditorCommandReloadHandler reloadHandler{};
    EditorPauseHandlers pauseHandlers;
    std::unique_ptr<EditorMessageHandler> extension;

protected:
    static LUDORK_STANDARD_API void excludePausedTime(double seconds) noexcept;
};

LUDORK_STANDARD_API bool hasEditorBridge() noexcept;
LUDORK_STANDARD_API void installEditorBridge(
    lua_State* state, std::unique_ptr<EditorBridge> bridge);

}  // namespace ludork::standard

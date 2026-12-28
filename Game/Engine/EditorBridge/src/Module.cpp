#include "EditorConsole.hpp"

#include <EditorBridge.hpp>
#include <LuaError.hpp>
#include <RuntimeSession.hpp>
#include <memory>
#include <stdexcept>

#ifdef _WIN32
#define MODULE_EXPORT __declspec(dllexport)
#else
#define MODULE_EXPORT __attribute__((visibility("default")))
#endif

extern "C" MODULE_EXPORT int ludork_open_editor_module_v2(lua_State* state) {
    return ludork::standard::protectedLuaCallback(state, [state] {
        ludork::standard::LuaExecutionScope execution(state);
        if (!execution.active() || execution.state() != state) {
            throw std::runtime_error(
                "Editor bridge requires the active main Lua state");
        }
        ludork::standard::installEditorBridge(
            state,
            std::make_unique<ludork::editor_bridge::EditorConsole>(state));
        return 0;
    });
}

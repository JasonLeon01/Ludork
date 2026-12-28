#include "ApplicationRuntime.hpp"

#include "ApplicationStartupError.hpp"

#include <EngineLifecycle.hpp>
#include <GlobalRuntimeApi.hpp>
#include <LuaError.hpp>
#include <LuaSF.hpp>
#include <Runtime/RuntimeSession.hpp>
#include <RuntimeSession.hpp>
#include <Standard.hpp>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
}

#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

extern "C" {
int luaopen_cjson(lua_State* state);
int luaopen_cjson_safe(lua_State* state);
}

namespace {

class RuntimeOwner {
public:
    explicit RuntimeOwner(lua_State* state) : state_(state) {}

    RuntimeOwner(const RuntimeOwner&) = delete;
    RuntimeOwner& operator=(const RuntimeOwner&) = delete;

    ~RuntimeOwner() {
        if (state_ == nullptr) {
            return;
        }
        ludork::standard::shutdown(state_);
        lua_close(state_);
    }

private:
    lua_State* state_;
};

int initializeNativeModule(lua_State* state, const char* name,
                           lua_CFunction openFunction) {
    const int stackBase = lua_gettop(state);
    lua_pushcfunction(state, openFunction);
    if (ludork::standard::protectedLuaCall(state, 0, 1) != LUA_OK) {
        const std::string detail =
            ludork::application::detail::luaErrorMessage(state);
        lua_settop(state, stackBase);
        throw std::runtime_error("Failed to initialise native Lua module '" +
                                 std::string(name) + "': " + detail);
    }
    if (!lua_istable(state, -1)) {
        lua_settop(state, stackBase);
        throw std::runtime_error("Native Lua module '" + std::string(name) +
                                 "' did not return a table");
    }

    luaL_getsubtable(state, LUA_REGISTRYINDEX, LUA_LOADED_TABLE);
    lua_pushvalue(state, stackBase + 1);
    lua_setfield(state, -2, name);
    lua_pop(state, 1);
    return stackBase + 1;
}

#if LUDORK_WITH_EDITOR_BRIDGE
int openEditorModule(lua_State* state) {
    const auto* file =
        static_cast<const std::string*>(lua_touserdata(state, 1));
    lua_getglobal(state, "package");
    lua_getfield(state, -1, "loadlib");
    lua_pushlstring(state, file->data(), file->size());
    lua_pushliteral(state, "ludork_open_editor_module_v2");
    lua_call(state, 2, 2);
    if (!lua_isfunction(state, -2)) {
        return lua_error(state);
    }
    lua_pop(state, 1);
    lua_call(state, 0, 0);
    return 0;
}

bool loadEditorModule(lua_State* state,
                      const std::filesystem::path& executablePath,
                      const std::string& name) {
    const std::string filename = name + LUDORK_EDITOR_MODULE_SUFFIX;
    const auto directory = executablePath.parent_path();
    auto path = directory / filename;
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error)) {
        path = directory / "Binaries" / filename;
    }
    auto file = path.generic_string();
    ludork::standard::LuaExecutionScope execution(state);
    if (!execution.active() || !lua_checkstack(state, 3)) {
        ludork::application::detail::reportStartupError(
            "Lua state unavailable while loading " + file);
        return false;
    }
    const int base = lua_gettop(state);
    lua_pushcfunction(state, openEditorModule);
    lua_pushlightuserdata(state, &file);
    if (ludork::standard::protectedLuaCall(state, 1, 0) == LUA_OK) {
        return true;
    }
    const std::string message = ludork::standard::luaErrorMessage(state, -1);
    lua_settop(state, base);
    ludork::application::detail::reportStartupError(
        "Cannot load editor module " + file +
        ". Rebuild the C++ Source project or update the Standalone runtime. " +
        message);
    return false;
}

bool loadEditorModules(lua_State* state,
                       const std::filesystem::path& executablePath) {
    const char* editor = std::getenv("LUDORK_EDITOR");
    if (!editor || std::string_view(editor) != "1") {
        return true;
    }
    const char* port = std::getenv("LUDORK_COMMAND_PORT");
    if (port && *port &&
        !loadEditorModule(state, executablePath, "LudorkEditorBridge")) {
        return false;
    }
    const char* module = std::getenv("LUDORK_EDITOR_MODULE");
    if (!module || !*module) {
        return true;
    }
    const std::string name(module);
    constexpr auto allowed =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
        "abcdefghijklmnopqrstuvwxyz0123456789_";
    if (!name.starts_with("Ludork") ||
        name.find_first_not_of(allowed) != std::string::npos) {
        ludork::application::detail::reportStartupError(
            "Invalid editor module name");
        return false;
    }
    return loadEditorModule(state, executablePath, name);
}
#endif

void initializeRuntime(lua_State* state) {
    const int stackBase = lua_gettop(state);
    const int cjsonIndex =
        initializeNativeModule(state, "cjson", luaopen_cjson);
    static_cast<void>(
        initializeNativeModule(state, "cjson.safe", luaopen_cjson_safe));
    lua_pop(state, 1);
    try {
        ludork::standard::initialize(state, cjsonIndex);
    } catch (...) {
        lua_settop(state, stackBase);
        throw;
    }
    lua_settop(state, stackBase);
    ludork::standard::registerRuntimeCleanup(state, ludork::runtime::shutdown);
    ludork::standard::registerRuntimeCleanup(state, ludork::engine::shutdown);
    ludork::standard::registerRuntimeCleanup(state, ludork::global::shutdown);
}

}  // namespace

namespace ludork::application::detail {

std::string luaErrorMessage(lua_State* state) {
    std::size_t length = 0;
    const char* raw = luaL_tolstring(state, -1, &length);
    const std::string message =
        raw == nullptr ? "unknown Lua error" : std::string(raw, length);
    lua_pop(state, 1);
    return message;
}

int runRuntime(const std::filesystem::path& executablePath, int argc,
               char** argv) {
    lua_State* state = luaL_newstate();
    if (state == nullptr) {
        reportStartupError("Unable to create the Lua runtime state.");
        return 1;
    }

    luaL_openlibs(state);
    if (LuaSF_initialize_state(state) != 0 || LuaSF_register(state) != 0) {
        LuaSF_quiesce_state(state);
        LuaSF_shutdown_state(state);
        lua_close(state);
        reportStartupError("Unable to initialise the Lua runtime state.");
        return 1;
    }

    RuntimeOwner runtime(state);

    registerRuntimeModules(state);
    initializeRuntime(state);
    configureApplicationScriptEnvironment(state, executablePath);
#if LUDORK_WITH_EDITOR_BRIDGE
    if (!loadEditorModules(state, executablePath)) {
        return 1;
    }
#endif
    return runApplicationScript(state, argc, argv);
}

}  // namespace ludork::application::detail

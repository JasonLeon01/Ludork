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

#ifdef LUDORK_EDITOR_MODULE_SUFFIX
bool loadEditorModule(lua_State* state,
                      const std::filesystem::path& executablePath) {
    const char* editor = std::getenv("LUDORK_EDITOR");
    const char* module = std::getenv("LUDORK_EDITOR_MODULE");
    if (!editor || std::string_view(editor) != "1" || !module || !*module) {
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
    const std::string filename = name + LUDORK_EDITOR_MODULE_SUFFIX;
    ludork::standard::LuaExecutionScope execution(state);
    if (!execution.active()) {
        return false;
    }
    const auto directory = executablePath.parent_path();
    auto path = directory / filename;
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error)) {
        path = directory / "Binaries" / filename;
    }
    const auto file = path.generic_string();
    const int base = lua_gettop(state);
    lua_getglobal(state, "package");
    lua_getfield(state, -1, "loadlib");
    lua_pushlstring(state, file.data(), file.size());
    lua_pushliteral(state, "ludork_open_editor_module_v2");
    int status = ludork::standard::protectedLuaCall(state, 2, 2);
    if (status == LUA_OK && lua_isfunction(state, -2)) {
        lua_pop(state, 1);
        status = ludork::standard::protectedLuaCall(state, 0, 0);
        if (status == LUA_OK) {
            lua_settop(state, base);
            return true;
        }
    }
    const std::string message =
        ludork::application::detail::luaErrorMessage(state);
    lua_settop(state, base);
    ludork::application::detail::reportStartupError(
        "Cannot load editor module " + file +
        ". Rebuild the C++ Source project or update the Standalone runtime. " +
        message);
    return false;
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
#ifdef LUDORK_EDITOR_MODULE_SUFFIX
    if (!loadEditorModule(state, executablePath)) {
        return 1;
    }
#endif
    return runApplicationScript(state, argc, argv);
}

}  // namespace ludork::application::detail

#include "Bindings.hpp"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <string>

namespace {
EM_JS(bool, ludorkH5Enabled, (), { return !!Module['ludorkH5Mota']; });
EM_JS(void, ludorkH5BeginGame, (bool newGame, const char* hard, double elapsed),
      {
          Module['ludorkH5Mota'].begin(!!newGame, UTF8ToString(hard), elapsed);
      });
EM_JS(void, ludorkH5EndGame, (), { Module['ludorkH5Mota'].end(); });
EM_JS(double, ludorkH5PlayTime, (),
      { return Module['ludorkH5Mota'].playTime(); });
EM_JS(int, ludorkH5SubmitScore, (const char* fields), {
    return Module['ludorkH5Mota'].submit(JSON.parse(UTF8ToString(fields)));
});
EM_JS(int, ludorkH5PollScore, (int id),
      { return Module['ludorkH5Mota'].poll(id); });
}  // namespace
#endif

namespace ludork::standard::binding {

void registerH5Mota(lua_glue::StateView lua) {
    auto bridge = lua.create_table();
#ifdef __EMSCRIPTEN__
    bridge["enabled"] = ludorkH5Enabled();
    bridge.set_function(
        "beginGame", [](bool newGame, const std::string& hard, double elapsed) {
            ludorkH5BeginGame(newGame, hard.c_str(), elapsed);
        });
    bridge.set_function("endGame", &ludorkH5EndGame);
    bridge.set_function("playTime", &ludorkH5PlayTime);
    bridge.set_function("submit", [](const std::string& fields) {
        return ludorkH5SubmitScore(fields.c_str());
    });
    bridge.set_function("poll", &ludorkH5PollScore);
#else
    bridge["enabled"] = false;
#endif
    lua["_LUDORK_H5MOTA"] = bridge;
}

}  // namespace ludork::standard::binding

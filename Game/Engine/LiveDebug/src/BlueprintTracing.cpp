#include "BlueprintDebugger.hpp"

#include "BlueprintDebugValues.hpp"
#include "Snapshot.hpp"

#include <LuaError.hpp>
#include <Sha256.hpp>

#include <cstdio>
#include <fstream>
#include <iterator>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

namespace ludork::live_debug {
namespace {
const char debuggerKey{};

void setFromStack(lua_State* state, int table, const char* name, int index) {
    lua_pushvalue(state, index);
    lua_setfield(state, table, name);
}

void pack(lua_State* state, int start, int count) {
    lua_createtable(state, count, 1);
    for (int i = 0; i < count; ++i) {
        lua_pushvalue(state, start + i);
        lua_rawseti(state, -2, i + 1);
    }
    lua_pushinteger(state, count);
    lua_setfield(state, -2, "n");
}

void pushPins(lua_State* state, const char* field) {
    if (lua_getfield(state, 1, field) == LUA_TNIL) {
        lua_pop(state, 1);
        lua_newtable(state);
        setFromStack(state, 1, field, -1);
    }
}

void store(lua_State* state, const char* field, int node, int start,
           int count) {
    pushPins(state, field);
    pack(state, start, count);
    lua_rawseti(state, -2, node);
    lua_pop(state, 1);
}

lua_Integer fieldId(lua_State* state) {
    lua_getfield(state, 1, "id");
    const auto id = lua_tointeger(state, -1);
    lua_pop(state, 1);
    return id;
}

}  // namespace

template <int (BlueprintDebugger::*Method)(lua_State*)>
int BlueprintDebugger::hook(lua_State* state) {
    return standard::protectedLuaCallback(state, [state] {
        lua_rawgetp(state, LUA_REGISTRYINDEX, &debuggerKey);
        auto* debugger =
            static_cast<BlueprintDebugger*>(lua_touserdata(state, -1));
        lua_pop(state, 1);
        if (!debugger) {
            if constexpr (Method == &BlueprintDebugger::leave ||
                          Method == &BlueprintDebugger::abort) {
                return 0;
            }
            throw std::runtime_error(
                "Blueprint debugger is no longer available");
        }
        debugger->selectThread(state);
        return (debugger->*Method)(state);
    });
}

void BlueprintDebugger::selectThread(lua_State* state) {
    lua_Integer thread = parentThreads_.empty() ? 0 : parentThreads_.back();
    if (state != state_) {
        threadIds_.push(state);
        lua_pushthread(state);
        lua_rawget(state, -2);
        thread = lua_tointeger(state, -1);
        lua_pop(state, 1);
        if (!thread) {
            thread = ++nextThread_;
            lua_pushthread(state);
            lua_pushinteger(state, thread);
            lua_rawset(state, -3);
        }
        lua_pop(state, 1);
    }
    if (thread == currentThread_) {
        return;
    }
    if (!stack_.empty()) {
        suspendedStacks_[currentThread_].swap(stack_);
    }
    currentThread_ = thread;
    auto previous = suspendedStacks_.extract(thread);
    if (!previous.empty()) {
        stack_.swap(previous.mapped());
        const auto trace = traces_.rawGet(stack_.back().id);
        if (!trace.isNil() &&
            trace.rawGet("epoch").integer() != captureEpoch_) {
            refreshFrames();
        }
    }
}

void BlueprintDebugger::collectThreads() {
    if (suspendedStacks_.empty() && (currentThread_ == 0 || stack_.empty())) {
        return;
    }
    std::set<lua_Integer> live{0};
    threadIds_.push(state_);
    lua_pushnil(state_);
    while (lua_next(state_, -2)) {
        live.insert(lua_tointeger(state_, -1));
        lua_pop(state_, 1);
    }
    lua_pop(state_, 1);
    const auto abandon = [this](const std::vector<Frame>& frames) {
        for (const auto& frame : frames) {
            pending_.erase(frame.id);
            retire(frame.id, true);
        }
    };
    if (!live.contains(currentThread_)) {
        abandon(stack_);
        stack_.clear();
    }
    for (auto it = suspendedStacks_.begin(); it != suspendedStacks_.end();) {
        if (!live.contains(it->first)) {
            abandon(it->second);
            it = suspendedStacks_.erase(it);
        } else {
            ++it;
        }
    }
}

void BlueprintDebugger::install() {
    std::ifstream cache("EditorCache/BlueprintDebug.json", std::ios::binary);
    if (!cache) {
        throw std::runtime_error(
            "Cannot open Blueprint debug cache. Run Export.");
    }
    const std::string json{std::istreambuf_iterator<char>(cache),
                           std::istreambuf_iterator<char>()};
    programs_ = LuaValue::module(state_, "cjson").get("decode").call(json);
    if (programs_.type() != LUA_TTABLE) {
        throw std::runtime_error("Invalid Blueprint debug cache. Run Export.");
    }
    auto api = LuaValue::table(state_);
    api.set("Program", &hook<&BlueprintDebugger::program>);
    api.set("Enter", &hook<&BlueprintDebugger::enter>);
    api.set("Resume", &hook<&BlueprintDebugger::resume>);
    api.set("Parent", &hook<&BlueprintDebugger::parent>);
    api.set("Prepare", &hook<&BlueprintDebugger::prepare>);
    api.set("Pin", &hook<&BlueprintDebugger::pin>);
    api.set("Input", &hook<&BlueprintDebugger::input>);
    api.set("Before", &hook<&BlueprintDebugger::before>);
    api.set("After", &hook<&BlueprintDebugger::after>);
    api.set("Edge", &hook<&BlueprintDebugger::edge>);
    api.set("Iteration", &hook<&BlueprintDebugger::iteration>);
    api.set("Suspend", &hook<&BlueprintDebugger::suspend>);
    api.set("Complete", &hook<&BlueprintDebugger::complete>);
    api.set("Abort", &hook<&BlueprintDebugger::abort>);
    scope_.set("__close", &hook<&BlueprintDebugger::leave>);
    LuaValue::global(state_, "package")
        .get("loaded")
        .set("Ludork.BlueprintDebug", api);
    lua_pushlightuserdata(state_, this);
    lua_rawsetp(state_, LUA_REGISTRYINDEX, &debuggerKey);
}

BlueprintDebugger::~BlueprintDebugger() {
    lua_pushnil(state_);
    lua_rawsetp(state_, LUA_REGISTRYINDEX, &debuggerKey);
}

int BlueprintDebugger::program(lua_State* state) {
    const auto key = LuaValue::fromStack(state, 1).string();
    const auto entry = programs_.rawGet(key);
    if (entry.type() != LUA_TTABLE) {
        throw std::runtime_error("Missing Blueprint debug output for " + key +
                                 ". Run Export.");
    }
    auto source = LuaValue::fromStack(state, 2).string();
    source.push_back('\0');
    source += LuaValue::fromStack(state, 3).string();
    if (standard::sha256(source) != entry.rawGet("Hash").string()) {
        throw std::runtime_error("Mismatched Blueprint debug output for " +
                                 key +
                                 ". Check data overrides and run Export.");
    }
    entry.rawGet("Source").push(state);
    return 1;
}

std::string BlueprintDebugger::instanceFor(const LuaValue& owner,
                                           const std::string& graph) {
    if (owner.isNil() || (!capturing() && !active_.observed.contains(graph))) {
        return {};
    }
    if (graph.starts_with("CommonFunctions/") && !stack_.empty() &&
        !stack_.back().instance.empty()) {
        return stack_.back().instance;
    }
    auto actor = blueprintDebugActor(owner);
    if (actor.isNil() && graph.starts_with("Blueprints/") &&
        (owner.type() == LUA_TTABLE || owner.type() == LUA_TUSERDATA)) {
        actor = owner;
    }
    const auto instance =
        actor.isNil() ? std::string{} : snapshot_.actorId(actor).string();
    if (!instance.empty() && instances_.try_emplace(instance, graph).second) {
        instancesChanged_ = true;
    }
    return instance;
}

int BlueprintDebugger::enter(lua_State* state) {
    const int count = lua_gettop(state) - 5;
    if (count < 0 || !lua_istable(state, 5) ||
        lua_type(state, 1) != LUA_TSTRING ||
        lua_type(state, 2) != LUA_TSTRING) {
        throw std::invalid_argument("Invalid Blueprint event parameters");
    }
    std::size_t length{};
    const char* name = lua_tolstring(state, 1, &length);
    std::string graph(name, length);
    name = lua_tolstring(state, 2, &length);
    std::string event(name, length);
    if (!stack_.empty()) {
        stack_.back().propagatedError = {};
    }
    auto instance = instanceFor(LuaValue::fromThread(state, 3, state_), graph);
    const auto id = ++serial_;
    lua_createtable(state, 0, 10);
    const int trace = lua_gettop(state);
    lua_pushinteger(state, id);
    lua_setfield(state, trace, "id");
    lua_pushinteger(state, captureEpoch_);
    lua_setfield(state, trace, "epoch");
    setFromStack(state, trace, "graph", 1);
    setFromStack(state, trace, "event", 2);
    setFromStack(state, trace, "owner", 3);
    setFromStack(state, trace, "locals", 4);
    setFromStack(state, trace, "names", 5);
    if (!instance.empty()) {
        lua_pushlstring(state, instance.data(), instance.size());
        lua_setfield(state, trace, "instance");
    }
    if (count != 0) {
        pack(state, 6, count);
        lua_setfield(state, trace, "args");
    }
    scope_.push(state);
    lua_setmetatable(state, trace);
    traces_.push(state);
    lua_pushvalue(state, trace);
    lua_rawseti(state, -2, id);
    lua_pop(state, 1);
    stack_.push_back(
        {id, std::move(graph), std::move(event), std::move(instance)});
    return 1;
}

int BlueprintDebugger::resume(lua_State* state) {
    const auto id = fieldId(state);
    if (!stack_.empty() && stack_.back().id == id) {
        return 0;
    }
    auto trace = LuaValue::fromThread(state, 1, state_);
    if (trace.rawGet("epoch").integer() != captureEpoch_) {
        trace.set("inputs", nullptr);
        trace.set("outputs", nullptr);
        trace.set("epoch", captureEpoch_);
    }
    auto graph = trace.rawGet("graph").string();
    const auto original = trace.rawGet("instance");
    auto instance = original.isNil() ? instanceFor(trace.rawGet("owner"), graph)
                                     : original.string();
    stack_.push_back({id, std::move(graph), trace.rawGet("event").string(),
                      std::move(instance)});
    stack_.back().operation = lua_topointer(state, 2);
    lua_settop(state, 1);
    return 1;
}

int BlueprintDebugger::parent(lua_State* state) {
    if (lua_toboolean(state, 1)) {
        parentThreads_.push_back(currentThread_);
    } else if (!parentThreads_.empty()) {
        parentThreads_.pop_back();
    }
    return 0;
}

int BlueprintDebugger::leave(lua_State* state) {
    const auto id = fieldId(state);
    if (!stack_.empty() && stack_.back().id == id) {
        const bool failed = !lua_isnoneornil(state, 2);
        const auto& frame = stack_.back();
        LuaValue reported;
        if (failed && !stopped_ && !waiting_ && active_.breakOnError) {
            try {
                auto error = LuaValue::fromThread(state, 2, state_);
                if (BlueprintDebugValues::isPropagation(
                        error, frame.propagatedError)) {
                    reported = std::move(error);
                } else if (matches(frame)) {
                    exception_ = BlueprintDebugValues::errorMessage(
                        error, !active_.instance.empty());
                    pause("exception");
                    reported = std::move(error);
                }
            } catch (...) {
                if (!stopped_) {
                    std::fputs(
                        "[Live Debug] Could not inspect the Blueprint error.\n",
                        stderr);
                }
            }
        }
        stack_.pop_back();
        if (!stack_.empty()) {
            stack_.back().propagatedError = std::move(reported);
        }
        retire(id, failed);
    }
    return 0;
}

int BlueprintDebugger::edge(lua_State* state) {
    if (!stack_.empty()) {
        pollCommands();
        auto& frame = stack_.back();
        frame.node = static_cast<int>(lua_tointeger(state, 4));
        frame.stage = "execution";
        frame.pin = -1;
        frame.propagatedError = {};
        if (matches(frame) && active_.observed.contains(frame.graph)) {
            record({frame.graph, frame.event, frame.instance,
                    static_cast<int>(lua_tointeger(state, 2)),
                    static_cast<int>(lua_tointeger(state, 3)), frame.node});
        }
    }
    return 0;
}

int BlueprintDebugger::prepare(lua_State* state) {
    if (active_.breakOnError && !stack_.empty() && matches(stack_.back())) {
        auto& frame = stack_.back();
        frame.node = static_cast<int>(lua_tointeger(state, 2));
        frame.stage = "input";
        frame.pin = static_cast<int>(lua_tointeger(state, 4)) - 1;
        frame.propagatedError = {};
        const int total = static_cast<int>(lua_tointeger(state, 3));
        pushPins(state, "inputs");
        lua_createtable(state, total, 2);
        lua_pushinteger(state, 0);
        lua_setfield(state, -2, "n");
        lua_pushinteger(state, total);
        lua_setfield(state, -2, "total");
        lua_rawseti(state, -2, frame.node);
        lua_pop(state, 1);
        if (lua_getfield(state, 1, "outputs") == LUA_TTABLE) {
            lua_pushnil(state);
            lua_rawseti(state, -2, frame.node);
        }
        lua_pop(state, 1);
    }
    lua_settop(state, 1);
    return 1;
}

int BlueprintDebugger::pin(lua_State* state) {
    if (active_.breakOnError && !stack_.empty() && matches(stack_.back())) {
        stack_.back().pin = static_cast<int>(lua_tointeger(state, 1)) - 1;
    }
    return 1;
}

int BlueprintDebugger::input(lua_State* state) {
    lua_settop(state, 3);
    if (active_.breakOnError && !stack_.empty() && matches(stack_.back())) {
        auto& frame = stack_.back();
        const auto index = lua_tointeger(state, 2);
        if (lua_getfield(state, 1, "inputs") == LUA_TTABLE &&
            lua_rawgeti(state, -1, frame.node) == LUA_TTABLE) {
            lua_pushvalue(state, 3);
            lua_rawseti(state, -2, index);
            lua_pushinteger(state, index);
            lua_setfield(state, -2, "n");
        }
        lua_settop(state, 3);
    }
    return 1;
}

int BlueprintDebugger::before(lua_State* state) {
    if (stopped_) {
        throw std::runtime_error("Blueprint debugging stopped");
    }
    const int count = lua_gettop(state) - 3;
    if (count < 0 || stack_.empty()) {
        throw std::invalid_argument("Missing Blueprint call");
    }
    auto& frame = stack_.back();
    const auto node = static_cast<int>(lua_tointeger(state, 2));
    if (capturing() && matches(frame)) {
        frame.propagatedError = {};
        frame.stage = "call";
        frame.pin = -1;
        if (active_.breakOnError) {
            frame.node = node;
        }
        store(state, "inputs", node, 4, count);
        if (lua_getfield(state, 1, "outputs") == LUA_TTABLE) {
            lua_pushnil(state);
            lua_rawseti(state, -2, node);
        }
        lua_pop(state, 1);
        if (!lua_toboolean(state, 3)) {
            frame.node = node;
            const bool breakpoint = hitBreakpoint(frame);
            if (breakpoint || pauseNext_ || shouldStep(frame)) {
                pause(breakpoint   ? "breakpoint"
                      : pauseNext_ ? "pause"
                                   : "step");
            }
        }
    }
    return count;
}

int BlueprintDebugger::after(lua_State* state) {
    const int count = lua_gettop(state) - 2;
    if (count < 0 || stack_.empty()) {
        throw std::invalid_argument("Missing Blueprint return");
    }
    if (capturing() && matches(stack_.back())) {
        stack_.back().propagatedError = {};
        stack_.back().stage = "execution";
        if (count != 0) {
            store(state, "outputs", static_cast<int>(lua_tointeger(state, 2)),
                  3, count);
        }
    }
    return count;
}

int BlueprintDebugger::iteration(lua_State* state) {
    if (!stack_.empty()) {
        auto count = static_cast<lua_Integer>(lua_rawlen(state, 3));
        for (auto field : {"inputs", "outputs"}) {
            if (lua_getfield(state, 1, field) != LUA_TTABLE) {
                lua_pop(state, 1);
                continue;
            }
            for (lua_Integer i = 1; i <= count; ++i) {
                lua_rawgeti(state, 3, i);
                lua_pushnil(state);
                lua_rawset(state, -3);
            }
            lua_pop(state, 1);
        }
    }
    return 0;
}

int BlueprintDebugger::suspend(lua_State* state) {
    if (stack_.empty()) {
        return 0;
    }
    const auto id = stack_.back().id;
    auto& pending = pending_[id];
    pending.context = lua_tointeger(state, 1);
    ++pending.count;
    if (!targets_.empty() && targets_.back().matches(stack_.back())) {
        targets_.back().operation = lua_topointer(state, 2);
    }
    lua_pushinteger(state, id);
    return 1;
}

int BlueprintDebugger::complete(lua_State* state) {
    const auto id = lua_tointeger(state, 1);
    const auto operation = lua_topointer(state, 2);
    for (auto& target : targets_) {
        if (target.id == id && target.operation == operation) {
            target.operation = nullptr;
        }
    }
    const auto it = pending_.find(id);
    if (it != pending_.end() && --it->second.count == 0) {
        pending_.erase(it);
        if (stack_.empty() || stack_.back().id != id) {
            retire(id, false);
        }
    }
    return 0;
}

int BlueprintDebugger::abort(lua_State* state) {
    const auto context = lua_tointeger(state, 1);
    for (auto it = pending_.begin(); it != pending_.end();) {
        if (it->second.context == context) {
            retire(it->first, true);
            it = pending_.erase(it);
        } else {
            ++it;
        }
    }
    return 0;
}

}  // namespace ludork::live_debug

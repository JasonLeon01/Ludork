#pragma once

#include "BlueprintDebugValues.hpp"
#include "LuaValue.hpp"

#include <chrono>
#include <cstdint>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace ludork::live_debug {

class Snapshot;

class BlueprintDebugger {
public:
    BlueprintDebugger(lua_State* state, Snapshot& snapshot);
    ~BlueprintDebugger();
    BlueprintDebugger(const BlueprintDebugger&) = delete;
    BlueprintDebugger& operator=(const BlueprintDebugger&) = delete;

    bool waitingForStartup() const noexcept {
        return startup_;
    }
    bool blocksMap() const noexcept {
        return startup_ || waiting_;
    }
    void disconnect() noexcept;
    LuaValue handle(const LuaValue& request, std::string_view action);

private:
    struct Frame {
        lua_Integer id;
        std::string graph;
        std::string event;
        std::string instance;
        int node = -1;
        const void* operation{};
        std::string_view stage{"execution"};
        int pin{-1};
        LuaValue propagatedError{};
    };
    struct StepTarget {
        lua_Integer id;
        const void* operation;

        bool matches(const Frame& frame) const {
            return id == frame.id && (!operation || !frame.operation ||
                                      operation == frame.operation);
        }
    };
    struct Edge {
        std::string graph;
        std::string event;
        std::string instance;
        int source;
        int output;
        int node;
    };
    struct Breakpoint {
        lua_Integer id;
        lua_Integer interval;
        bool once;
        bool enabled;
    };
    struct Preferences {
        std::set<std::string> observed;
        std::map<std::string, std::map<std::string, std::map<int, Breakpoint>>>
            breakpoints;
        std::string instance;
        bool hasEnabled{};
        bool muted{};
        bool breakOnError{};
    };
    struct Pending {
        lua_Integer context;
        int count;
    };

    template <int (BlueprintDebugger::*Method)(lua_State*)>
    static int hook(lua_State* state);
    void install();
    void selectThread(lua_State* state);
    void collectThreads();
    void configure(const LuaValue& request, bool commit);
    LuaValue response(const LuaValue& request);
    LuaValue frames();
    LuaValue edges();
    void collectInstances(const LuaValue& response);
    void control(const LuaValue& request);
    void clearPause() noexcept;
    void pumpMessages();
    void pause(std::string_view reason);
    void pollCommands();
    void refreshFrames();
    void retire(lua_Integer id, bool cancelled);
    bool matches(const Frame& frame) const;
    bool capturing() const;
    bool hitBreakpoint(const Frame& frame);
    std::string instanceFor(const LuaValue& owner, const std::string& graph);
    bool shouldStep(const Frame& frame) const;
    void record(Edge edge);
    int program(lua_State* state);
    int enter(lua_State* state);
    int resume(lua_State* state);
    int parent(lua_State* state);
    int leave(lua_State* state);
    int edge(lua_State* state);
    int prepare(lua_State* state);
    int pin(lua_State* state);
    int input(lua_State* state);
    int before(lua_State* state);
    int after(lua_State* state);
    int iteration(lua_State* state);
    int suspend(lua_State* state);
    int complete(lua_State* state);
    int abort(lua_State* state);

    lua_State* state_;
    Snapshot& snapshot_;
    LuaValue scope_;
    LuaValue threadIds_;
    LuaValue traces_;
    LuaValue programs_;
    BlueprintDebugValues values_;
    LuaValue pausedFrames_;
    std::string exception_;
    std::chrono::steady_clock::time_point nextPoll_{};
    Preferences active_;
    Preferences staged_;
    std::vector<Frame> stack_;
    std::map<lua_Integer, std::vector<Frame>> suspendedStacks_;
    lua_Integer currentThread_{};
    lua_Integer nextThread_{};
    std::vector<lua_Integer> parentThreads_;
    std::deque<Edge> trace_;
    std::vector<StepTarget> targets_;
    std::map<lua_Integer, Pending> pending_;
    std::map<lua_Integer, lua_Integer> hits_;
    std::map<std::string, std::string> instances_;
    std::string_view status_{"running"};
    std::string run_;
    lua_Integer serial_{};
    lua_Integer pauseId_{};
    lua_Integer captureEpoch_{};
    lua_Integer hitRevision_{};
    bool startup_{true};
    bool waiting_{};
    bool connected_{};
    bool staging_{};
    bool paused_{};
    bool pauseNext_{};
    bool into_{};
    bool stopped_{};
    bool instancesChanged_{};
    int polls_{};
};

}  // namespace ludork::live_debug

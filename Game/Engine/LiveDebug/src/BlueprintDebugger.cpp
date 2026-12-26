#include "BlueprintDebugger.hpp"

#include "BlueprintDebugValues.hpp"
#include "Snapshot.hpp"

#include <EditorMessageHandler.hpp>
#include <LudorkGenerated/EditorProtocolConstants.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <limits>
#include <stdexcept>
#include <utility>

namespace ludork::live_debug {
namespace {

int nodeIndex(const LuaValue& value) {
    const auto index = value.integer();
    if (index < 0 || index > 2147483647) {
        throw std::invalid_argument("Invalid Blueprint node index");
    }
    return static_cast<int>(index);
}

}  // namespace

BlueprintDebugger::BlueprintDebugger(lua_State* state, Snapshot& snapshot)
    : state_(state),
      snapshot_(snapshot),
      scope_(LuaValue::table(state)),
      threadIds_(LuaValue::weakTable(state, "k")),
      traces_(LuaValue::weakTable(state, "v")) {
    install();
}

void BlueprintDebugger::disconnect() noexcept {
    ++captureEpoch_;
    connected_ = false;
    clearPause();
    pauseNext_ = false;
    hits_.clear();
    hitRevision_ = 0;
    staging_ = false;
    run_.clear();
    staged_ = {};
    active_ = {};
    targets_.clear();
    trace_.clear();
    instances_.clear();
}

void BlueprintDebugger::configure(const LuaValue& request, bool commit) {
    if (request.get("reset").truthy()) {
        staged_ = {};
        staging_ = true;
    }
    if (!staging_) {
        throw std::invalid_argument("Missing Blueprint configuration start");
    }
    const auto records = request.get("records");
    for (const LuaValue& entry : records.items()) {
        auto graph = entry.get("graph").string();
        const auto node = entry.get("node");
        if (node.isNil()) {
            staged_.observed.insert(std::move(graph));
        } else {
            const auto id = entry.get("id").integer();
            const auto mode = entry.get("hitMode").string();
            const auto interval = entry.get("hitEvery").integer();
            const auto enabled = entry.get("enabled").boolean();
            if (id <= 0 || interval < 1 || interval > 2147483647 ||
                (mode != "always" && mode != "nth" && mode != "every")) {
                throw std::invalid_argument("Invalid Blueprint hit rule");
            }
            staged_.breakpoints[graph][entry.get("event").string()]
                               [nodeIndex(node)] = {
                id, mode == "always" ? 1 : interval, mode == "nth", enabled};
            staged_.hasEnabled |= enabled;
        }
    }
    if (!commit) {
        return;
    }
    staged_.instance = request.get("instance").string();
    staged_.muted = request.get("muted").boolean();
    staged_.breakOnError = request.get("breakOnError").boolean();
    if (paused_) {
        staged_.instance = active_.instance;
    } else if (staged_.instance != active_.instance) {
        targets_.clear();
        trace_.clear();
        pauseNext_ = false;
        status_ = "running";
    }
    const bool newFilter = staged_.instance != active_.instance;
    std::map<lua_Integer, lua_Integer> retained;
    if (!newFilter && !hits_.empty()) {
        for (const auto& graph : staged_.breakpoints) {
            for (const auto& event : graph.second) {
                for (const auto& node : event.second) {
                    const auto hit = hits_.find(node.second.id);
                    if (hit != hits_.end()) {
                        retained.insert(*hit);
                    }
                }
            }
        }
    }
    if (retained.size() != hits_.size()) {
        hits_ = std::move(retained);
        ++hitRevision_;
    }
    const bool wasCapturing = capturing();
    active_ = std::move(staged_);
    staged_ = {};
    staging_ = false;
    run_ = request.get("run").string();
    connected_ = true;
    startup_ = false;
    if (newFilter || wasCapturing != capturing()) {
        ++captureEpoch_;
        if (!paused_) {
            refreshFrames();
        }
    }
}

LuaValue BlueprintDebugger::handle(const LuaValue& request,
                                   std::string_view action) {
    if (connected_ && request.get("run").string() != run_) {
        throw std::invalid_argument("Stale Blueprint debugging session");
    }
    if (action == "blueprintConfig" || action == "blueprintStart") {
        configure(request, action == "blueprintStart");
        if (action == "blueprintConfig") {
            auto result = LuaValue::table(state_);
            result.set("success", true);
            return result;
        }
    } else if (!connected_) {
        throw std::invalid_argument("Blueprint debugging has not started");
    } else if (action == "blueprintResume") {
        control(request);
    } else if (action == "blueprintPause") {
        if (paused_ || status_ == "invalidInstance") {
            throw std::invalid_argument("Cannot pause this Blueprint instance");
        }
        const bool wasCapturing = capturing();
        targets_.clear();
        pauseNext_ = true;
        status_ = "pausing";
        if (!wasCapturing) {
            ++captureEpoch_;
            refreshFrames();
        }
    } else if (action == "blueprintExpand") {
        const auto id = request.get("frame").integer();
        if (!paused_ || request.get("pause").integer() != pauseId_ ||
            std::none_of(stack_.begin(), stack_.end(),
                         [this, id](const Frame& frame) {
                             return frame.id == id && matches(frame);
                         })) {
            throw std::invalid_argument(
                "The Blueprint frame is no longer current");
        }
        return values_.expand(id, request.get("reference").integer(),
                              request.get("cursor").integer());
    } else if (action != "blueprintPoll") {
        throw std::invalid_argument("Unknown Blueprint debugger command");
    }
    return response(request);
}

void BlueprintDebugger::collectInstances(const LuaValue& response) {
    if (!instancesChanged_ && ++polls_ < 10) {
        return;
    }
    polls_ = 0;
    collectThreads();
    for (auto it = instances_.begin(); it != instances_.end();) {
        auto owner = snapshot_.lookup(it->first);
        if (owner.isNil() || blueprintDebugActorDestroyed(owner)) {
            it = instances_.erase(it);
            instancesChanged_ = true;
        } else {
            ++it;
        }
    }
    if (!instancesChanged_) {
        return;
    }
    instancesChanged_ = false;
    auto list = LuaValue::table(state_);
    int index = 0;
    for (const auto& [instance, graph] : instances_) {
        auto row = LuaValue::table(state_);
        row.set("id", instance);
        row.set("graph", graph);
        row.set("label",
                graph.substr(graph.find_last_of('/') + 1) + "  #" + instance);
        list.set(++index, row);
    }
    response.set("instances", list);
}

LuaValue BlueprintDebugger::response(const LuaValue& request) {
    auto result = LuaValue::table(state_);
    result.set("success", true);
    if (!paused_ && !active_.instance.empty() && status_ != "invalidInstance") {
        const auto actor = snapshot_.lookup(active_.instance);
        if (actor.isNil() || blueprintDebugActorDestroyed(actor)) {
            status_ = "invalidInstance";
            pauseNext_ = false;
            targets_.clear();
            trace_.clear();
        }
    }
    result.set("status", status_);
    result.set("instance", active_.instance);
    result.set("pause", paused_ ? pauseId_ : 0);
    const auto knownPause = request.get("knownPause");
    if (paused_ && (knownPause.isNil() || knownPause.integer() != pauseId_)) {
        if (pausedFrames_.isNil()) {
            values_.clear();
            pausedFrames_ = frames();
        }
        result.set("stack", pausedFrames_);
        if (status_ == "exception") {
            result.set("exception", exception_);
            result.set("stage", stack_.back().stage);
            result.set("pin", stack_.back().pin);
        }
    }
    const auto knownHits = request.get("knownHits");
    if (knownHits.isNil() || knownHits.integer() != hitRevision_) {
        auto hits = LuaValue::table(state_);
        int index = 0;
        for (const auto& [id, count] : hits_) {
            auto row = LuaValue::table(state_);
            row.set("id", id);
            row.set("count", count);
            hits.set(++index, row);
        }
        result.set("hits", hits);
        result.set("hitRevision", hitRevision_);
    }
    if (!trace_.empty()) {
        result.set("trace", edges());
    }
    collectInstances(result);
    return result;
}

LuaValue BlueprintDebugger::frames() {
    auto list = LuaValue::table(state_);
    int index = 0;
    std::size_t remaining = generated::editor::LiveDebugResponseBytes / 8;
    for (auto it = stack_.rbegin(); it != stack_.rend(); ++it) {
        if (!matches(*it)) {
            continue;
        }
        auto row = LuaValue::table(state_);
        row.set("id", it->id);
        row.set("graph", it->graph);
        row.set("event", it->event);
        row.set("instance", it->instance);
        row.set("node", it->node);
        auto trace = traces_.rawGet(it->id);
        trace.set("node", it->node);
        row.set("values",
                values_.capture(trace, remaining, !active_.instance.empty()));
        list.set(++index, row);
    }
    return list;
}

void BlueprintDebugger::record(Edge edge) {
    constexpr std::size_t limit = 2048;
    if (trace_.size() >= limit) {
        trace_.pop_front();
    }
    trace_.push_back(std::move(edge));
}

LuaValue BlueprintDebugger::edges() {
    auto list = LuaValue::table(state_);
    int index = 0;
    for (const auto& item : trace_) {
        auto row = LuaValue::table(state_);
        row.set("graph", item.graph);
        row.set("event", item.event);
        row.set("node", item.node);
        row.set("source", item.source);
        row.set("output", item.output);
        row.set("instance", item.instance);
        list.set(++index, row);
    }
    trace_.clear();
    return list;
}

bool BlueprintDebugger::matches(const Frame& frame) const {
    return connected_ &&
           (active_.instance.empty() || active_.instance == frame.instance);
}

bool BlueprintDebugger::capturing() const {
    return connected_ &&
           ((active_.hasEnabled && !active_.muted) || active_.breakOnError ||
            pauseNext_ || !targets_.empty() || paused_);
}

bool BlueprintDebugger::hitBreakpoint(const Frame& frame) {
    if (!active_.hasEnabled || active_.muted) {
        return false;
    }
    const auto graph = active_.breakpoints.find(frame.graph);
    if (graph == active_.breakpoints.end()) {
        return false;
    }
    const auto event = graph->second.find(frame.event);
    if (event == graph->second.end()) {
        return false;
    }
    const auto node = event->second.find(frame.node);
    if (node == event->second.end() || !node->second.enabled) {
        return false;
    }
    const auto& rule = node->second;
    auto& count = hits_[rule.id];
    if (count < std::numeric_limits<lua_Integer>::max()) {
        ++count;
        ++hitRevision_;
    }
    return rule.once ? count == rule.interval : count % rule.interval == 0;
}

bool BlueprintDebugger::shouldStep(const Frame& frame) const {
    if (targets_.empty()) {
        return false;
    }
    const StepTarget& target = targets_.back();
    return target.matches(frame) ||
           (into_ && std::any_of(stack_.begin(), stack_.end(),
                                 [&target](const Frame& item) {
                                     return target.matches(item);
                                 }));
}

void BlueprintDebugger::control(const LuaValue& request) {
    if (!paused_ || request.get("pause").integer() != pauseId_) {
        throw std::invalid_argument("The Blueprint pause is no longer current");
    }
    const auto mode = request.get("mode").string();
    if (status_ == "exception" && mode != "continue") {
        throw std::invalid_argument(
            "Continue to propagate the Blueprint error");
    }
    if (mode != "continue" && mode != "over" && mode != "into" &&
        mode != "out") {
        throw std::invalid_argument("Invalid Blueprint step command");
    }
    if (mode == "out" &&
        std::count_if(stack_.begin(), stack_.end(), [this](const Frame& frame) {
            return matches(frame);
        }) < 2) {
        throw std::invalid_argument("No Blueprint caller");
    }
    targets_.clear();
    if (mode != "continue") {
        for (const auto& item : stack_) {
            if (matches(item)) {
                targets_.push_back({item.id, item.operation});
            }
        }
        if (mode == "out") {
            targets_.pop_back();
        }
    }
    into_ = mode == "into";
    clearPause();
}

void BlueprintDebugger::clearPause() noexcept {
    paused_ = false;
    pausedFrames_ = {};
    values_.clear();
    exception_.clear();
    status_ = "running";
}

void BlueprintDebugger::pumpMessages() {
    struct WaitScope {
        bool& waiting;
        bool previous = std::exchange(waiting, true);

        ~WaitScope() {
            waiting = previous;
        }
    } scope{waiting_};
    standard::EditorWaitResult result;
    try {
        if (paused_) {
            result = standard::waitForEditorMessages(state_, false, [this] {
                return paused_;
            });
        } else {
            result = standard::pollEditorDebugMessages(state_, "blueprint");
        }
    } catch (...) {
        clearPause();
        targets_.clear();
        pauseNext_ = false;
        status_ = "cancelled";
        std::fputs(
            "[Live Debug] Blueprint debugging interrupted while processing "
            "editor messages.\n",
            stderr);
        return;
    }
    if (result == standard::EditorWaitResult::Stopped) {
        stopped_ = true;
        disconnect();
        throw std::runtime_error("Blueprint debugging stopped");
    }
    if (result != standard::EditorWaitResult::Completed && connected_) {
        disconnect();
    }
}

void BlueprintDebugger::pause(std::string_view reason) {
    targets_.clear();
    pauseNext_ = false;
    ++pauseId_;
    paused_ = true;
    status_ = reason;
    pumpMessages();
}

void BlueprintDebugger::pollCommands() {
    if (!connected_ || waiting_ ||
        std::chrono::steady_clock::now() < nextPoll_) {
        return;
    }
    nextPoll_ =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(10);
    pumpMessages();
}

void BlueprintDebugger::refreshFrames() {
    const Frame* caller{};
    for (auto& frame : stack_) {
        auto trace = traces_.rawGet(frame.id);
        if (trace.isNil()) {
            continue;
        }
        trace.set("epoch", captureEpoch_);
        trace.set("inputs", nullptr);
        trace.set("outputs", nullptr);
        if (frame.instance.empty() && capturing()) {
            if (caller && frame.graph.starts_with("CommonFunctions/")) {
                frame.instance = caller->instance;
            } else {
                frame.instance =
                    instanceFor(trace.rawGet("owner"), frame.graph);
            }
            if (!frame.instance.empty()) {
                trace.set("instance", frame.instance);
            }
        }
        caller = &frame;
    }
}

void BlueprintDebugger::retire(lua_Integer id, bool cancelled) {
    auto target = std::find_if(targets_.begin(), targets_.end(),
                               [id](const StepTarget& item) {
                                   return item.id == id;
                               });
    if (target == targets_.end()) {
        return;
    }
    if (cancelled) {
        targets_.clear();
        status_ = "cancelled";
    } else if (pending_.contains(id)) {
        if (id == targets_.back().id) {
            status_ = "waiting";
        }
    } else {
        targets_.erase(target);
        if (targets_.empty()) {
            status_ = "finished";
        }
    }
}

}  // namespace ludork::live_debug

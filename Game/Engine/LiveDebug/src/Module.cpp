#include "Module.hpp"
#include "BlueprintDebugValues.hpp"

#include <LuaError.hpp>
#include <LudorkGenerated/EditorProtocolConstants.hpp>
#include <UnicodeText.hpp>

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace ludork::live_debug {
namespace {
namespace protocol = ludork::generated::editor;

std::string identifier(const LuaValue& request, const char* key) {
    const LuaValue value = request.get(key);
    const std::string text =
        value.type() == LUA_TSTRING ? value.string() : std::string{};
    if (text.empty() || text.size() > protocol::LiveDebugIdentifierBytes) {
        throw std::invalid_argument(
            std::string("Live debug ") + key +
            " must be a non-empty string of at most " +
            std::to_string(protocol::LiveDebugIdentifierBytes) + " bytes");
    }
    standard::unicode::validateUtf8(text, key);
    return text;
}
}  // namespace

Module::Module(lua_State* state)
    : state_(state),
      encode_(LuaValue::module(state, "cjson").get("encode")),
      session_(state) {}

void Module::waitForStartup() {
    const auto result = standard::waitForEditorMessages(state_, true, [this] {
        return session_.waitingForStartup();
    });
    switch (result) {
        case standard::EditorWaitResult::Completed:
            return;
        case standard::EditorWaitResult::Stopped:
            throw std::runtime_error("Live Debug startup was cancelled");
        case standard::EditorWaitResult::Disconnected:
            throw std::runtime_error("Live Debug disconnected during startup");
        case standard::EditorWaitResult::TimedOut:
            throw std::runtime_error(
                "Timed out waiting for the editor to "
                "configure Blueprint debugging");
    }
}

std::string_view Module::type() const noexcept {
    return protocol::BridgeLiveDebug;
}

std::string_view Module::nextMessage() const noexcept {
    return messages_.empty() ? std::string_view{}
                             : std::string_view(messages_.front());
}

void Module::consumeMessage() noexcept {
    if (messages_.empty()) {
        return;
    }
    bytes_ -= messages_.front().size() + 1;
    messages_.pop_front();
}

void Module::clearMessages() noexcept {
    messages_.clear();
    bytes_ = 0;
    session_.disconnect();
}

void Module::moduleRegistered(std::string_view name) {
    registerBlueprintDebugReaders(state_, name);
}

bool Module::receive(int index) {
    const auto request = LuaValue::fromStack(state_, index);
    std::string id, run;
    try {
        id = identifier(request, "requestId");
        run = identifier(request, "run");
        queue(id, run, session_.handle(request));
    } catch (const std::exception& e) {
        try {
            failure(id, run, e.what());
        } catch (const std::exception&) {
            try {
                failure(id, run, "Live debug response could not be delivered");
            } catch (const std::exception&) {
                return false;
            }
        }
    }
    return true;
}

void Module::failure(const std::string& id, const std::string& run,
                     const char* reason) {
    auto result = LuaValue::table(state_);
    result.set("success", false);
    result.set("error", reason);
    queue(id, run, result);
}

void Module::queue(const std::string& id, const std::string& run,
                   const LuaValue& result) {
    const std::string payload = encode_.call(result).string();
    standard::unicode::validateUtf8(payload, "Live debug response");
    if (payload.size() > protocol::LiveDebugResponseBytes) {
        throw std::runtime_error(
            "Live debug response exceeds the " +
            std::to_string(protocol::LiveDebugResponseBytes / (1024 * 1024)) +
            " MiB limit");
    }
    std::vector<std::string_view> chunks;
    for (std::size_t i = 0; i < payload.size();) {
        auto end = std::min(payload.size(), i + protocol::LiveDebugChunkBytes);
        while (end < payload.size() &&
               (static_cast<unsigned char>(payload[end]) & 0xc0) == 0x80) {
            --end;
        }
        chunks.emplace_back(payload.data() + i, end - i);
        i = end;
    }
    if (chunks.empty() || chunks.size() > protocol::LiveDebugMaxChunks) {
        throw std::runtime_error("Invalid Live Debug response chunk count");
    }
    auto envelope = LuaValue::table(state_);
    envelope.set("v", protocol::BridgeVersion);
    envelope.set("type", type());
    envelope.set("requestId", id);
    envelope.set("run", run);
    envelope.set("chunkCount", chunks.size());
    std::vector<std::string> batch;
    batch.reserve(chunks.size());
    std::size_t total = bytes_;
    for (std::size_t i = 0; i < chunks.size(); ++i) {
        envelope.set("chunkIndex", i);
        envelope.set("payload", chunks[i]);
        batch.push_back(encode_.call(envelope).string());
        total += batch.back().size() + 1;
        if (total > protocol::LiveDebugQueueBytes) {
            throw std::runtime_error(
                "Live debug output exceeds the " +
                std::to_string(protocol::LiveDebugQueueBytes / (1024 * 1024)) +
                " MiB limit");
        }
    }
    for (auto& message : batch) {
        messages_.push_back(std::move(message));
    }
    bytes_ = total;
}

}  // namespace ludork::live_debug

#ifdef _WIN32
#define MODULE_EXPORT __declspec(dllexport)
#else
#define MODULE_EXPORT __attribute__((visibility("default")))
#endif
extern "C" MODULE_EXPORT int ludork_open_editor_module_v2(lua_State* state) {
    return ludork::standard::protectedLuaCallback(state, [state] {
        auto module = std::make_unique<ludork::live_debug::Module>(state);
        auto& debugger = *module;
        ludork::standard::installEditorMessageHandler(state, std::move(module));
        debugger.waitForStartup();
        return 0;
    });
}

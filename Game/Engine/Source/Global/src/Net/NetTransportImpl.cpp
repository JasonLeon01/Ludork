#include "NetTransportImpl.hpp"
#include "NetValueCodecImpl.hpp"

#include <LudorkGenerated/NetProtocolConstants.hpp>
#include <Runtime/Json.hpp>
#include <Runtime/StructuredArchive.hpp>
#include <Runtime/RuntimeReference.hpp>

#if defined(LUDORK_SERVER_AVAILABLE) && !defined(__EMSCRIPTEN__)
#include <ixwebsocket/IXNetSystem.h>
#endif

#include <algorithm>
#include <exception>
#include <iostream>
#include <random>
#include <stdexcept>
#include <utility>
#include <vector>

namespace ludork::global::net_impl {
namespace protocol = generated::net;

namespace {

constexpr std::size_t MaxQueueCount = 256;
constexpr std::size_t MaxQueueBytes = 8 * 1024 * 1024;
constexpr const char* ErrorEvent = "error";
constexpr const char* ResetEvent = "reset";
constexpr const char* ReadyEvent = "ready";
std::unique_ptr<NetTransportImpl> instance;

template <typename Callback>
void captureFailure(std::exception_ptr& failure, Callback&& callback) {
    try {
        std::forward<Callback>(callback)();
    } catch (...) {
        if (!failure) {
            failure = std::current_exception();
        }
    }
}

using runtime::StructuredArchive;

#if defined(LUDORK_SERVER_AVAILABLE)
std::string controlMessage(const std::string& type, const std::string& field,
                           const std::string& value) {
    RuntimeData::Map message;
    const StructuredArchive::Writer writer(message, "Network message");
    writer.field("type", type);
    writer.field(field, value);
    return stringifyJSON(RuntimeData(std::move(message)));
}
#endif

bool validResetToken(const std::string& token) {
    if (token.size() != 36) {
        return false;
    }
    for (std::size_t index = 0; index < token.size(); ++index) {
        const char byte = token[index];
        if (index == 8 || index == 13 || index == 18 || index == 23) {
            if (byte != '-') {
                return false;
            }
        } else if (!(byte >= '0' && byte <= '9') &&
                   !(byte >= 'a' && byte <= 'f')) {
            return false;
        }
    }
    return true;
}

void validateJsonDepth(const std::string& bytes) {
    std::size_t depth = 0;
    bool quoted = false;
    bool escaped = false;
    for (const char byte : bytes) {
        if (quoted) {
            if (escaped) {
                escaped = false;
            } else if (byte == '\\') {
                escaped = true;
            } else if (byte == '"') {
                quoted = false;
            }
        } else if (byte == '"') {
            quoted = true;
        } else if (byte == '[' || byte == '{') {
            if (++depth > protocol::MaxDepth * 3 + 16) {
                throw std::invalid_argument(
                    "Network JSON nesting exceeds its limit.");
            }
        } else if (byte == ']' || byte == '}') {
            if (depth == 0) {
                throw std::invalid_argument("Invalid network JSON nesting.");
            }
            --depth;
        }
    }
}

}  // namespace

NetTransportImpl::NetTransportImpl() {
#if defined(LUDORK_SERVER_AVAILABLE) && !defined(__EMSCRIPTEN__)
    if (!ix::initNetSystem()) {
        throw std::runtime_error("Could not initialise the network transport.");
    }
#endif
}

NetTransportImpl::~NetTransportImpl() {
    stopping_ = true;
    if (polling_) {
        polling_->cancel();
    }
#if defined(LUDORK_SERVER_AVAILABLE)
    if (socket_) {
        socket_->stop();
        socket_.reset();
    }
#endif
    for (auto* queue : {&outgoing_, &pending_}) {
        for (const auto& request : *queue) {
            if (request->operation) {
                request->operation->cancel();
            }
        }
        queue->clear();
    }
    buses_.clear();
#if defined(LUDORK_SERVER_AVAILABLE) && !defined(__EMSCRIPTEN__)
    ix::uninitNetSystem();
#endif
}

RuntimeIdentityPtr NetTransportImpl::result(bool ok, const std::string& code,
                                            const std::string& message,
                                            const std::string& requestId) {
    const RuntimeHandle value = ludork::runtime::reference::table();
    ludork::runtime::reference::rawSet(value, "ok", ok);
    ludork::runtime::reference::rawSet(value, "code", code);
    ludork::runtime::reference::rawSet(value, "message", message);
    if (!requestId.empty()) {
        ludork::runtime::reference::rawSet(value, "requestId", requestId);
    }
    return value.identity();
}

void NetTransportImpl::completeRequest(Pending& pending,
                                       AsyncOperation& operation,
                                       const RuntimeIdentityPtr& value) {
    if (!operation.isPending()) {
        return;
    }
    RuntimeIdentityPtr transformed;
    try {
        transformed = pending.transform ? pending.transform(value) : value;
    } catch (...) {
        operation.cancel();
        throw;
    }
    if (operation.tryComplete(RuntimeValue(RuntimeHandle(transformed)))) {
        pending.callback(transformed);
    }
}

std::shared_ptr<AsyncOperation> NetTransportImpl::rejected(
    const std::shared_ptr<Pending>& pending) {
    return AsyncOperation::create([pending](AsyncOperation& operation) {
        completeRequest(*pending, operation,
                        result(false, pending->errorCode, pending->errorMessage,
                               pending->id));
    });
}

EventBus& NetTransportImpl::bus(const std::string& module) {
    std::unique_ptr<EventBus>& value = buses_[module];
    if (!value) {
        value = std::make_unique<EventBus>();
    }
    return *value;
}

void NetTransportImpl::ensureStarted() {
    if (stopping_) {
        throw std::logic_error("The network session is stopping.");
    }
    if (!polling_) {
        polling_ = AsyncOperation::create([this](AsyncOperation&) {
            poll();
        });
    }
    if (started_) {
        return;
    }
    started_ = true;
    startConnection();
}

void NetTransportImpl::startConnection() {
#if defined(LUDORK_SERVER_AVAILABLE)
    std::string url = ludork::generated::server::Url;
    const bool secure = url.starts_with("https://");
    const std::size_t schemeLength = secure ? 8 : 7;
    if (url.ends_with('/')) {
        url.pop_back();
    }
    if ((!url.starts_with("http://") && !secure) ||
        url.size() <= schemeLength ||
        url.find_first_of("/?#", schemeLength) != std::string::npos) {
        throw std::invalid_argument("The compiled server URL is invalid.");
    }
    const std::uint64_t generation = ++generation_;
    socket_ = std::make_unique<NetSocketImpl>(
        (secure ? "wss://" : "ws://") + url.substr(schemeLength) +
            "/api/v1/net",
        generation, protocol::MaxFrameBytes, [this](Notification notification) {
            queueNotification(std::move(notification));
        });
    reconnectPending_ = false;
    handshakeDeadline_ = Clock::now() + std::chrono::seconds(10);
    socket_->start();
#endif
}

bool NetTransportImpl::enqueue(const std::shared_ptr<Pending>& pending) {
    ensureStarted();
    if (pending->bytes.size() > protocol::MaxFrameBytes) {
        pending->errorCode = "InvalidArgument";
        pending->errorMessage = "The network request exceeds 2 MiB.";
    } else if (authenticationFailed_) {
        pending->errorCode = "AuthenticationFailed";
        pending->errorMessage = "The server rejected the project key.";
    } else if (outgoing_.size() + pending_.size() >= MaxQueueCount ||
               pending->bytes.size() > MaxQueueBytes - pendingBytes_) {
        pending->errorCode = "QueueFull";
        pending->errorMessage = "The network request queue is full.";
    }
    if (!pending->errorCode.empty()) {
        return false;
    }
    pendingBytes_ += pending->bytes.size();
    outgoing_.push_back(pending);
    return true;
}

std::shared_ptr<AsyncOperation> NetTransportImpl::snapshot(
    const std::string& module, const RuntimeIdentityPtr& params,
    NetTransport::Transform transform, NetTransport::Callback callback,
    std::shared_ptr<AsyncOperation> after) {
    if (!transform || !callback) {
        throw std::invalid_argument(
            "A snapshot requires transform and completion callbacks.");
    }
    NetValueCodecImpl codec;
    const auto pending = std::make_shared<Pending>();
    pending->id = std::to_string(++nextId_);
    codec.writeOpcode(NetValueCodecImpl::Opcode::Snapshot);
    codec.writeName(pending->id);
    codec.writeName(module);
    codec.encode(params);
    pending->bytes = codec.finish();
    pending->module = module;
    pending->transform = std::move(transform);
    pending->callback = std::move(callback);
    pending->after = std::move(after);
    if (!enqueue(pending)) {
        return rejected(pending);
    }
    pending->operation = AsyncOperation::create();
    return pending->operation;
}

std::shared_ptr<AsyncOperation> NetTransportImpl::call(
    const std::string& module, const std::string& name,
    const RuntimeIdentityPtr& arguments, NetTransport::Callback callback) {
    NetValueCodecImpl codec;
    const auto pending = std::make_shared<Pending>();
    if (callback) {
        pending->id = std::to_string(++nextId_);
        codec.writeOpcode(NetValueCodecImpl::Opcode::Call);
        codec.writeName(pending->id);
    } else {
        codec.writeOpcode(NetValueCodecImpl::Opcode::Send);
    }
    codec.writeName(module);
    codec.writeName(name);
    codec.encodeArguments(arguments);
    pending->bytes = codec.finish();
    pending->module = module;
    pending->name = name;
    pending->callback = std::move(callback);
    if (!enqueue(pending)) {
        if (pending->callback) {
            return rejected(pending);
        }
        emitError(module, name,
                  result(false, pending->errorCode, pending->errorMessage));
        return {};
    }
    if (pending->callback) {
        pending->operation = AsyncOperation::create();
    }
    return pending->operation;
}

std::size_t NetTransportImpl::subscribeReady(
    ludork::runtime::StrictFunction<void()> callback) {
    if (!callback) {
        throw std::invalid_argument("A ready listener requires a callback.");
    }
    const auto token = readyBus_.subscribe(
        ReadyEvent, [callback = std::move(callback)](const RuntimeValue&) {
            callback();
        });
    ensureStarted();
    return token;
}

bool NetTransportImpl::unsubscribeReady(std::size_t token) {
    return readyBus_.unsubscribe(token);
}

std::size_t NetTransportImpl::subscribe(const std::string& module,
                                        const std::string& event,
                                        NetTransport::Callback callback,
                                        bool error) {
    NetValueCodecImpl::validateName(module);
    if (!error) {
        NetValueCodecImpl::validateName(event);
    }
    return subscribeTo(bus(module), error ? ErrorEvent : "event:" + event,
                       std::move(callback));
}

std::size_t NetTransportImpl::subscribeTo(EventBus& events,
                                          const std::string& name,
                                          NetTransport::Callback callback) {
    if (!callback) {
        throw std::invalid_argument(
            "A network subscription requires a callback.");
    }
    const std::size_t token = events.subscribe(
        name, [callback = std::move(callback)](const RuntimeValue& value) {
            callback(ludork::runtime::reference::intern(value).identity());
        });
    ensureStarted();
    return token;
}

bool NetTransportImpl::unsubscribe(const std::string& module,
                                   std::size_t token) {
    const auto found = buses_.find(module);
    return found != buses_.end() && found->second->unsubscribe(token);
}

std::size_t NetTransportImpl::subscribeReset(NetTransport::Callback callback) {
    return subscribeTo(resetBus_, ResetEvent, std::move(callback));
}

bool NetTransportImpl::unsubscribeReset(std::size_t token) {
    return resetBus_.unsubscribe(token);
}

void NetTransportImpl::queueNotification(Notification notification) {
    std::lock_guard lock(inboundMutex_);
    if (notification.kind == Notification::Kind::Overflow ||
        inbound_.size() >= MaxQueueCount ||
        notification.bytes.size() > MaxQueueBytes - inboundBytes_) {
        inboundOverflow_ = true;
        return;
    }
    inboundBytes_ += notification.bytes.size();
    inbound_.push_back(std::move(notification));
}

void NetTransportImpl::remove(const std::shared_ptr<Pending>& pending) {
    for (auto* queue : {&pending_, &outgoing_}) {
        const auto found = std::find(queue->begin(), queue->end(), pending);
        if (found != queue->end()) {
            pendingBytes_ -= pending->bytes.size();
            queue->erase(found);
            return;
        }
    }
}

void NetTransportImpl::emitError(const std::string& module,
                                 const std::string& name,
                                 const RuntimeIdentityPtr& value) {
    const RuntimeHandle error(value);
    ludork::runtime::reference::rawSet(error, "module", module);
    if (!name.empty()) {
        ludork::runtime::reference::rawSet(error, "functionName", name);
    }
    const std::string code = ludork::runtime::reference::as<std::string>(
        ludork::runtime::reference::rawGet(error, "code"));
    const std::string message = ludork::runtime::reference::as<std::string>(
        ludork::runtime::reference::rawGet(error, "message"));
    std::cerr << "ERROR:Network " << module;
    if (!name.empty()) {
        std::cerr << '.' << name;
    }
    std::cerr << " failed (" << code << "): " << message << '\n';
    bus(module).publish(ErrorEvent, RuntimeValue(error));
}

void NetTransportImpl::settle(const std::shared_ptr<Pending>& pending,
                              const RuntimeIdentityPtr& value) {
    remove(pending);
    if (!pending->id.empty()) {
        ludork::runtime::reference::rawSet(RuntimeHandle(value), "requestId",
                                           pending->id);
    }
    if (pending->operation) {
        completeRequest(*pending, *pending->operation, value);
    } else if (!ludork::runtime::reference::boolean(
                   ludork::runtime::reference::rawGet(RuntimeHandle(value),
                                                      "ok"))) {
        emitError(pending->module, pending->name, value);
    }
}

void NetTransportImpl::failPending(
    const std::string& code, const std::string& message,
    const std::unordered_set<std::string>& modules) {
    std::vector<std::shared_ptr<Pending>> pending;
    for (auto* queue : {&pending_, &outgoing_}) {
        std::erase_if(*queue, [&](const std::shared_ptr<Pending>& request) {
            if (!modules.empty() && !modules.contains(request->module)) {
                return false;
            }
            pending.push_back(request);
            pendingBytes_ -= request->bytes.size();
            return true;
        });
    }
    std::exception_ptr failure;
    for (const std::shared_ptr<Pending>& request : pending) {
        captureFailure(failure, [&] {
            settle(request, result(false, code, message));
        });
    }
    if (failure) {
        std::rethrow_exception(failure);
    }
}

void NetTransportImpl::connectionFailure(const std::string& code,
                                         const std::string& message) {
    if (reconnectPending_) {
        return;
    }
    const auto now = Clock::now();
    if (ready_ && now - readySince_ >= std::chrono::seconds(30)) {
        reconnectLimit_ = std::chrono::milliseconds(1000);
    }
    ready_ = false;
    reconnectPending_ = true;
    std::random_device random;
    reconnectAt_ =
        now + std::chrono::milliseconds(std::uniform_int_distribution<int>(
                  1, static_cast<int>(reconnectLimit_.count()))(random));
    reconnectLimit_ =
        std::min(reconnectLimit_ * 2, std::chrono::milliseconds(30000));
#if defined(LUDORK_SERVER_AVAILABLE)
    if (socket_ && socket_->getReadyState() != NetSocketImpl::State::Closed) {
        socket_->close();
    }
#endif
    std::exception_ptr failure;
    captureFailure(failure, [&] {
        failPending(code, message);
    });
    std::vector<std::string> modules;
    modules.reserve(buses_.size());
    for (const auto& [module, eventBus] : buses_) {
        static_cast<void>(eventBus);
        modules.push_back(module);
    }
    for (const std::string& module : modules) {
        captureFailure(failure, [&] {
            emitError(module, {}, result(false, code, message));
        });
    }
    if (failure) {
        std::rethrow_exception(failure);
    }
}

std::function<void()> NetTransportImpl::process(
    const Notification& notification) {
    if (notification.generation != generation_ ||
        (reconnectPending_ &&
         (notification.kind == Notification::Kind::Open ||
          notification.kind == Notification::Kind::Message))) {
        return {};
    }
    if (notification.kind == Notification::Kind::Open) {
        generation_ = notification.generation;
        ready_ = false;
#if defined(LUDORK_SERVER_AVAILABLE)
        const auto authentication =
            controlMessage("auth", "key", ludork::generated::server::Key);
        if (!socket_ || !socket_->sendText(authentication)) {
            return [this] {
                connectionFailure(
                    "ConnectionFailed",
                    "The server authentication could not be sent.");
            };
        }
#endif
    } else if (notification.kind == Notification::Kind::Message) {
        return notification.binary ? processBinary(notification.bytes)
                                   : processMessage(notification.bytes);
    } else if ((notification.kind == Notification::Kind::Close &&
                notification.status == 4401) ||
               (notification.kind == Notification::Kind::Error &&
                (notification.status == 401 || notification.status == 403))) {
        authenticationFailed_ = true;
        return [this] {
            connectionFailure("AuthenticationFailed",
                              "The server rejected the project key.");
        };
    } else {
        const std::string message =
            notification.kind == Notification::Kind::Error &&
                    !notification.bytes.empty()
                ? notification.bytes
                : "The server connection was lost.";
        return [this, message] {
            connectionFailure("ConnectionFailed", message);
        };
    }
    return {};
}

std::function<void()> NetTransportImpl::processMessage(
    const std::string& bytes) {
    validateJsonDepth(bytes);
    const RuntimeData decoded = parseJSONText(bytes);
    const RuntimeData::Map& message =
        ludork::runtime::value_reader::requireMap(decoded, "Network message");
    const StructuredArchive::Reader input(message, "Network message");
    const auto type = input.required<std::string>("type");
    if (type == "ready") {
        if (ready_ || input.required<std::int64_t>("version") !=
                          protocol::ProtocolVersion) {
            throw std::invalid_argument(
                "Unsupported network protocol version.");
        }
        ready_ = true;
        readySince_ = Clock::now();
        return [this] {
            readyBus_.publish(ReadyEvent);
        };
    }
    if (!ready_) {
        throw std::invalid_argument("Network message received before ready.");
    }
    if (type == ResetEvent) {
        return processReset(message);
    }
    throw std::invalid_argument("Unknown network control frame.");
}

std::function<void()> NetTransportImpl::processBinary(
    const std::string& bytes) {
    if (!ready_) {
        throw std::invalid_argument("Binary message before ready.");
    }
    NetValueCodecImpl codec(bytes);
    const auto opcode = codec.readOpcode();
    if (opcode == NetValueCodecImpl::Opcode::Event) {
        const auto module = codec.readName();
        const auto event = codec.readName();
        const auto arguments = codec.decodeArguments();
        codec.requireEnd();
        return [this, module, event, arguments] {
            const auto found = buses_.find(module);
            if (found != buses_.end()) {
                found->second->publish("event:" + event,
                                       RuntimeValue(RuntimeHandle(arguments)));
            }
        };
    }
    if (opcode != NetValueCodecImpl::Opcode::Error &&
        opcode != NetValueCodecImpl::Opcode::SnapshotSuccess &&
        opcode != NetValueCodecImpl::Opcode::CallSuccess) {
        throw std::invalid_argument("Unknown network message.");
    }
    const auto id = codec.readName();
    const auto found = std::find_if(pending_.begin(), pending_.end(),
                                    [&id](const auto& request) {
                                        return request->id == id;
                                    });
    if (found == pending_.end()) {
        return {};
    }
    const auto pending = *found;
    if (pending->generation != generation_) {
        throw std::invalid_argument("Unexpected network response.");
    }
    if (Clock::now() >= pending->deadline) {
        return [this, pending] {
            settle(pending,
                   result(false, "Timeout", "The server request timed out."));
        };
    }
    RuntimeIdentityPtr value;
    if (opcode == NetValueCodecImpl::Opcode::Error) {
        const auto code = codec.readName();
        if (code.size() > protocol::MaxErrorCodeBytes ||
            !std::all_of(code.begin(), code.end(),
                         [](unsigned char c) {
                             return (c >= 'a' && c <= 'z') ||
                                    (c >= 'A' && c <= 'Z') ||
                                    (c >= '0' && c <= '9');
                         }) ||
            (code.front() >= '0' && code.front() <= '9')) {
            throw std::invalid_argument("Invalid network error code.");
        }
        value = result(false, code, codec.readMessage());
        const auto retry = codec.readCount();
        if (retry) {
            ludork::runtime::reference::rawSet(
                RuntimeHandle(value), "retryAfterSeconds",
                static_cast<std::int64_t>(retry));
        }
    } else {
        const bool snapshot =
            opcode == NetValueCodecImpl::Opcode::SnapshotSuccess;
        if (snapshot != pending->name.empty()) {
            throw std::invalid_argument("Unexpected network response type.");
        }
        value = result(true, "None", "");
        const auto data = snapshot ? codec.decode() : codec.decodeArguments();
        if (!ludork::runtime::reference::isTable(RuntimeValue(data))) {
            throw std::invalid_argument(
                "Expected an ordinary network result table.");
        }
        ludork::runtime::reference::rawSet(RuntimeHandle(value),
                                           snapshot ? "data" : "values",
                                           RuntimeValue(data));
    }
    codec.requireEnd();
    return [this, pending, value] {
        settle(pending, value);
    };
}

std::function<void()> NetTransportImpl::processReset(
    const RuntimeData::Map& message) {
    const StructuredArchive::Reader input(message, "Network message");
    const auto scope = input.required<std::string>("scope");
    const auto token = input.required<std::string>("token");
    const auto& moduleList = runtime::value_reader::requireValue(
        message, "modules", "Network message");
    const auto names =
        StructuredArchive::read<RuntimeArrayView>(moduleList, "Reset modules");
    if (!validResetToken(token) || names.size() > protocol::MaxNodes ||
        scope != (names.empty() ? "project" : "child")) {
        throw std::invalid_argument("Invalid network reset.");
    }
    std::unordered_set<std::string> modules;
    for (const auto entry : names) {
        const auto& name =
            runtime::value_reader::requireString(entry, "Reset module");
        NetValueCodecImpl::validateName(name);
        if (!modules.insert(name).second) {
            throw std::invalid_argument("Duplicate network reset module.");
        }
    }
    RuntimeData::Map fields;
    const StructuredArchive::Writer writer(fields, "Network reset");
    writer.field("scope", scope);
    writer.field("modules", moduleList);
    const RuntimeValue payload = RuntimeData(std::move(fields));
#if defined(LUDORK_SERVER_AVAILABLE)
    const auto reply = controlMessage("reset_ack", "token", token);
    if (!socket_ || socket_->bufferedAmount() > MaxQueueBytes - reply.size() ||
        !socket_->sendText(reply)) {
        return [this] {
            connectionFailure("ConnectionFailed",
                              "The server reset could not be acknowledged.");
        };
    }
#endif
    return [this, modules = std::move(modules), payload] {
        std::exception_ptr failure;
        captureFailure(failure, [&] {
            failPending("ServerFailure", "The server runtime restarted.",
                        modules);
        });
        resetBus_.publish(ResetEvent, payload);
        if (failure) {
            std::rethrow_exception(failure);
        }
    };
}

void NetTransportImpl::flushOutgoing() {
#if defined(LUDORK_SERVER_AVAILABLE)
    if (!ready_ || !socket_ ||
        socket_->getReadyState() != NetSocketImpl::State::Open) {
        return;
    }
    while (!outgoing_.empty()) {
        auto pending = outgoing_.front();
        if (pending->operation && !pending->operation->isPending()) {
            remove(pending);
            continue;
        }
        if (Clock::now() >= pending->deadline) {
            settle(pending,
                   result(false, "Timeout", "The server request timed out."));
            continue;
        }
        if (pending->after && pending->after->isPending()) {
            break;
        }
        pending->after.reset();
        if (socket_->bufferedAmount() > MaxQueueBytes - pending->bytes.size()) {
            break;
        }
        if (!socket_->sendBinary(pending->bytes)) {
            connectionFailure("ConnectionFailed",
                              "The server request could not be sent.");
            return;
        }
        outgoing_.pop_front();
        if (pending->operation) {
            pending->generation = generation_;
            pending_.push_back(std::move(pending));
        } else {
            pendingBytes_ -= pending->bytes.size();
        }
    }
#endif
}

void NetTransportImpl::poll() {
    std::exception_ptr failure;
    std::deque<Notification> notifications;
    bool overflow = false;
    {
        std::lock_guard lock(inboundMutex_);
        notifications.swap(inbound_);
        inboundBytes_ = 0;
        overflow = std::exchange(inboundOverflow_, false);
    }
    if (overflow) {
        captureFailure(failure, [&] {
            connectionFailure(
                "QueueFull",
                "The network receive queue or message exceeded its limit.");
        });
#if defined(LUDORK_SERVER_AVAILABLE)
        if (socket_) {
            socket_->close(1009, "Message limit exceeded");
        }
#endif
        notifications.clear();
    }
    for (const Notification& notification : notifications) {
        std::function<void()> dispatch;
        try {
            dispatch = process(notification);
        } catch (const std::exception&) {
            captureFailure(failure, [&] {
                connectionFailure(
                    "InvalidResponse",
                    "The server returned an invalid network message.");
            });
#if defined(LUDORK_SERVER_AVAILABLE)
            if (socket_) {
                socket_->close(1002, "Invalid network message");
            }
#endif
            break;
        }
        if (dispatch) {
            captureFailure(failure, dispatch);
        }
    }
    std::vector<std::shared_ptr<Pending>> expired;
    const auto now = Clock::now();
    for (auto* queue : {&pending_, &outgoing_}) {
        for (const auto& request : *queue) {
            if (now >= request->deadline ||
                (request->operation && !request->operation->isPending())) {
                expired.push_back(request);
            }
        }
    }
    for (const auto& request : expired) {
        if (request->operation && !request->operation->isPending()) {
            remove(request);
        } else if (Clock::now() >= request->deadline) {
            captureFailure(failure, [&] {
                settle(request, result(false, "Timeout",
                                       "The server request timed out."));
            });
        }
    }
#if defined(LUDORK_SERVER_AVAILABLE)
    if (!ready_ && !reconnectPending_ && socket_ &&
        Clock::now() >= handshakeDeadline_) {
        captureFailure(failure, [&] {
            connectionFailure("Timeout",
                              "The server protocol handshake timed out.");
        });
        socket_->close(1002, "Protocol handshake timed out");
    }
    if (reconnectPending_ && socket_ &&
        socket_->getReadyState() == NetSocketImpl::State::Closed) {
        socket_->stop();
        socket_.reset();
    }
    if (!socket_ && !authenticationFailed_ && Clock::now() >= reconnectAt_) {
        startConnection();
    }
#endif
    captureFailure(failure, [this] {
        flushOutgoing();
    });
    if (failure) {
        std::rethrow_exception(failure);
    }
}

NetTransportImpl& transport() {
    if (!instance) {
        throw std::logic_error(
            "Network transport requires a running game session.");
    }
    return *instance;
}

}  // namespace ludork::global::net_impl

namespace ludork::global {

void initializeNetTransport() {
    if (!net_impl::instance) {
        net_impl::instance = std::make_unique<net_impl::NetTransportImpl>();
    }
}

void shutdownNetTransport() noexcept {
    net_impl::instance.reset();
}

}  // namespace ludork::global

#include "NetSocketImpl.hpp"

#if defined(LUDORK_SERVER_AVAILABLE)
#if !defined(__EMSCRIPTEN__)
#include "WebSocketFramesImpl.hpp"
#include <Archive/MemoryWriter.hpp>
#include <ixwebsocket/IXUrlParser.h>
#include <algorithm>
#include <bit>
#include <string_view>
#endif
#include <limits>
#include <stdexcept>
#include <utility>

namespace ludork::global::net_impl {

#if defined(__EMSCRIPTEN__)
namespace {
EM_JS_DEPS(browserSocketDependencies, "emscripten_websocket_new");
// clang-format off
EM_JS(bool, allowsBrowserSocket, (const char* url), {
    return globalThis.location?.protocol !== 'https:' || UTF8ToString(url).startsWith('wss://');
});

EM_JS(int, openBrowserSocket, (const EmscriptenWebSocketCreateAttributes* attributes), {
    try { return _emscripten_websocket_new(attributes); }
    catch { return 0; }
});
// clang-format on
}  // namespace
#endif

NetSocketImpl::NetSocketImpl(std::string url, std::uint64_t generation,
                             std::size_t maximumMessageBytes,
                             std::function<void(Notification)> callback)
    : url_(std::move(url)),
      generation_(generation),
      maximumMessageBytes_(maximumMessageBytes),
      callback_(std::move(callback)) {
#if !defined(__EMSCRIPTEN__)
    stream_ = NetworkStreamImpl::create(cancelled_);
#endif
}

NetSocketImpl::~NetSocketImpl() {
    stop();
}

void NetSocketImpl::start() {
#if defined(__EMSCRIPTEN__)
    if (!allowsBrowserSocket(url_.c_str())) {
        callback_({Notification::Kind::Error, generation_,
                   "HTTPS pages require a WSS server connection."});
        return;
    }
    EmscriptenWebSocketCreateAttributes attributes{};
    attributes.url = url_.c_str();
    attributes.createOnMainThread = true;
    socket_ = openBrowserSocket(&attributes);
    if (socket_ <= 0) {
        socket_ = 0;
        callback_({Notification::Kind::Error, generation_});
        return;
    }
    emscripten_websocket_set_onopen_callback(socket_, this, onOpen);
    emscripten_websocket_set_onmessage_callback(socket_, this, onMessage);
    emscripten_websocket_set_onclose_callback(socket_, this, onClose);
    emscripten_websocket_set_onerror_callback(socket_, this, onError);
#else
    worker_ = std::thread([this] {
        run();
    });
#endif
}

void NetSocketImpl::stop() {
#if defined(__EMSCRIPTEN__)
    if (socket_ > 0) {
        emscripten_websocket_set_onopen_callback(socket_, nullptr, nullptr);
        emscripten_websocket_set_onmessage_callback(socket_, nullptr, nullptr);
        emscripten_websocket_set_onclose_callback(socket_, nullptr, nullptr);
        emscripten_websocket_set_onerror_callback(socket_, nullptr, nullptr);
        emscripten_websocket_close(socket_, 1000, "");
        emscripten_websocket_delete(socket_);
        socket_ = 0;
    }
#else
    if (worker_.joinable()) {
        cancelled_ = true;
        stream_->wake();
        worker_.join();
    }
#endif
}

NetSocketImpl::State NetSocketImpl::getReadyState() const {
#if defined(__EMSCRIPTEN__)
    unsigned short state = 3;
    if (socket_ > 0) {
        emscripten_websocket_get_ready_state(socket_, &state);
    }
    return static_cast<State>(state);
#else
    return state_.load();
#endif
}

std::size_t NetSocketImpl::bufferedAmount() const {
#if defined(__EMSCRIPTEN__)
    std::size_t amount = std::numeric_limits<std::size_t>::max();
    if (socket_ > 0) {
        emscripten_websocket_get_buffered_amount(socket_, &amount);
    }
    return amount;
#else
    return buffered_.load();
#endif
}

bool NetSocketImpl::sendText(const std::string& text) {
#if defined(__EMSCRIPTEN__)
    return socket_ > 0 &&
           emscripten_websocket_send_utf8_text(socket_, text.c_str()) ==
               EMSCRIPTEN_RESULT_SUCCESS;
#else
    return enqueue(1, text);
#endif
}

bool NetSocketImpl::sendBinary(const std::string& bytes) {
#if defined(__EMSCRIPTEN__)
    return socket_ > 0 && emscripten_websocket_send_binary(
                              socket_, const_cast<char*>(bytes.data()),
                              static_cast<std::uint32_t>(bytes.size())) ==
                              EMSCRIPTEN_RESULT_SUCCESS;
#else
    return enqueue(2, bytes);
#endif
}

void NetSocketImpl::close(unsigned short code, const char* reason) {
#if defined(__EMSCRIPTEN__)
    if (socket_ > 0) {
        const unsigned short browserCode =
            code == 1000 || code >= 3000 ? code : 4000 + code % 1000;
        emscripten_websocket_close(socket_, browserCode, reason);
    }
#else
    State expected = State::Open;
    {
        const std::lock_guard lock(mutex_);
        if (state_.compare_exchange_strong(expected, State::Closing)) {
            std::string body;
            standard::MemoryWriter writer(body, 125);
            writer.write<std::uint16_t, std::endian::big>(code);
            writer.writeBytes(
                std::string_view(reason).substr(0, writer.remaining()));
            outgoing_.push_front({8, std::move(body)});
        } else if (expected == State::Connecting) {
            cancelled_ = true;
        }
    }
    stream_->wake();
#endif
}

#if !defined(__EMSCRIPTEN__)
bool NetSocketImpl::enqueue(std::uint8_t opcode, const std::string& bytes) {
    bool notify;
    {
        const std::lock_guard lock(mutex_);
        if (state_ != State::Open || bytes.size() > maximumMessageBytes_) {
            return false;
        }
        notify = outgoing_.empty();
        outgoing_.push_back({opcode, bytes});
        buffered_ += bytes.size();
    }
    if (notify) {
        stream_->wake();
    }
    return true;
}

void NetSocketImpl::run() {
    try {
        communicate();
    } catch (const std::length_error&) {
        callback_({Notification::Kind::Overflow, generation_});
    } catch (const std::exception&) {
        if (!cancelled_) {
            callback_({Notification::Kind::Error, generation_,
                       "The WebSocket transport failed."});
        }
    }
    state_ = State::Closed;
}

void NetSocketImpl::communicate() {
    using Clock = NetworkStreamImpl::Clock;
    std::string scheme, host, path, query;
    int port = 0;
    const auto deadline = Clock::now() + std::chrono::seconds(10);
    if (!ix::UrlParser::parse(url_, scheme, host, path, query, port) ||
        (scheme != "ws" && scheme != "wss") || port < 1 || port > 65535 ||
        !stream_->connect(host, static_cast<unsigned short>(port),
                          scheme == "wss", deadline)) {
        throw std::runtime_error("WebSocket connection failed.");
    }
    WebSocketFramesImpl frames(*stream_, maximumMessageBytes_);
    const auto authority =
        url_.substr(scheme.size() + 3,
                    url_.find('/', scheme.size() + 3) - scheme.size() - 3);
    const auto status = frames.upgrade(authority, path, deadline);
    if (status != 101) {
        callback_({Notification::Kind::Error, generation_,
                   "WebSocket upgrade failed.", false, status});
        return;
    }
    if (cancelled_) {
        return;
    }
    state_ = State::Open;
    callback_({Notification::Kind::Open, generation_});
    auto pingAt = Clock::now() + std::chrono::seconds(15);
    while (!cancelled_) {
        for (int i = 0; i < 64; ++i) {
            Outgoing item;
            {
                const std::lock_guard lock(mutex_);
                if (outgoing_.empty()) {
                    break;
                }
                item = std::move(outgoing_.front());
                outgoing_.pop_front();
            }
            frames.write(item.opcode, item.bytes);
            if (item.opcode == 8) {
                return;
            }
            buffered_ -= item.bytes.size();
        }
        if (Clock::now() >= pingAt) {
            frames.write(9, {});
            pingAt = Clock::now() + std::chrono::seconds(15);
        }
        for (int i = 0; i < 64 && !cancelled_; ++i) {
            auto message = frames.next();
            if (!message) {
                if (!buffered_.load() && state_ != State::Closing) {
                    auto waitUntil = pingAt;
#if defined(_WIN32)
                    // A loopback wake can be lost while the first frame is
                    // queued.
                    waitUntil = std::min(
                        pingAt, Clock::now() + std::chrono::milliseconds(250));
#endif
                    stream_->wait(waitUntil);
                }
                break;
            }
            if (message->opcode == 8) {
                callback_({Notification::Kind::Close,
                           generation_,
                           {},
                           false,
                           message->status});
                frames.write(8, message->bytes);
                return;
            }
            callback_({Notification::Kind::Message, generation_,
                       std::move(message->bytes), message->opcode == 2});
        }
    }
}
#else
bool NetSocketImpl::onOpen(int, const EmscriptenWebSocketOpenEvent*,
                           void* data) {
    auto& self = *static_cast<NetSocketImpl*>(data);
    self.callback_({Notification::Kind::Open, self.generation_});
    return true;
}

bool NetSocketImpl::onMessage(int, const EmscriptenWebSocketMessageEvent* event,
                              void* data) {
    auto& self = *static_cast<NetSocketImpl*>(data);
    Notification notification;
    notification.generation = self.generation_;
    notification.binary = !event->isText;
    const std::size_t count = event->isText && event->numBytes > 0
                                  ? event->numBytes - 1
                                  : event->numBytes;
    if (count > self.maximumMessageBytes_) {
        notification.kind = Notification::Kind::Overflow;
    } else {
        notification.bytes.assign(reinterpret_cast<const char*>(event->data),
                                  count);
    }
    self.callback_(std::move(notification));
    return true;
}

bool NetSocketImpl::onClose(int, const EmscriptenWebSocketCloseEvent* event,
                            void* data) {
    auto& self = *static_cast<NetSocketImpl*>(data);
    self.callback_(
        {Notification::Kind::Close, self.generation_, {}, false, event->code});
    return true;
}

bool NetSocketImpl::onError(int, const EmscriptenWebSocketErrorEvent*,
                            void* data) {
    auto& self = *static_cast<NetSocketImpl*>(data);
    self.callback_({Notification::Kind::Error, self.generation_});
    return true;
}
#endif

}  // namespace ludork::global::net_impl
#endif

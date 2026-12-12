#pragma once

#include <LudorkGenerated/ServerConfig.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#if defined(LUDORK_SERVER_AVAILABLE)
#if defined(__EMSCRIPTEN__)
#include <emscripten/websocket.h>
#else
#include <NetworkStreamImpl.hpp>
#include <atomic>
#include <deque>
#include <mutex>
#include <thread>
#endif
#endif

namespace ludork::global::net_impl {

class NetSocketImpl {
public:
    enum class State {
        Connecting,
        Open,
        Closing,
        Closed
    };
    struct Notification {
        enum class Kind {
            Open,
            Message,
            Close,
            Error,
            Overflow
        };
        Kind kind = Kind::Message;
        std::uint64_t generation = 0;
        std::string bytes;
        bool binary = false;
        int status = 0;
    };

    NetSocketImpl(std::string url, std::uint64_t generation,
                  std::size_t maximumMessageBytes,
                  std::function<void(Notification)> callback);
    ~NetSocketImpl();
    void start();
    void stop();
    State getReadyState() const;
    std::size_t bufferedAmount() const;
    bool sendText(const std::string& text);
    bool sendBinary(const std::string& bytes);
    void close(unsigned short code = 1000, const char* reason = "");

private:
#if defined(LUDORK_SERVER_AVAILABLE) && defined(__EMSCRIPTEN__)
    static bool onOpen(int, const EmscriptenWebSocketOpenEvent*, void*);
    static bool onMessage(int, const EmscriptenWebSocketMessageEvent*, void*);
    static bool onClose(int, const EmscriptenWebSocketCloseEvent*, void*);
    static bool onError(int, const EmscriptenWebSocketErrorEvent*, void*);
    EMSCRIPTEN_WEBSOCKET_T socket_ = 0;
#elif defined(LUDORK_SERVER_AVAILABLE)
    struct Outgoing {
        std::uint8_t opcode;
        std::string bytes;
    };
    bool enqueue(std::uint8_t opcode, const std::string& bytes);
    void run();
    void communicate();
    std::thread worker_;
    std::atomic<State> state_{State::Connecting};
    std::atomic_bool cancelled_{false};
    std::unique_ptr<NetworkStreamImpl> stream_;
    std::mutex mutex_;
    std::deque<Outgoing> outgoing_;
    std::atomic_size_t buffered_{0};
#endif
    std::string url_;
    std::uint64_t generation_;
    std::size_t maximumMessageBytes_;
    std::function<void(Notification)> callback_;
};

}  // namespace ludork::global::net_impl

#pragma once

#include <NetworkStreamImpl.hpp>
#include <Network/Network.h>
#include <condition_variable>
#include <mutex>

namespace ludork::global {

class AppleNetworkStreamImpl final : public NetworkStreamImpl {
public:
    explicit AppleNetworkStreamImpl(const std::atomic_bool& cancelled);
    ~AppleNetworkStreamImpl() override;
    bool connect(const std::string& host, unsigned short port, bool secure,
                 Clock::time_point deadline) override;
    bool send(std::string_view bytes, Clock::time_point deadline) override;
    Read receive(char* data, std::size_t size, std::size_t& received) override;
    bool wait(Clock::time_point deadline) override;
    void wake() override;

private:
    // Network.framework can deliver final completion callbacks after
    // cancellation.
    struct State {
        std::mutex mutex;
        std::condition_variable condition;
        std::string incoming;
        bool connected = false;
        bool sent = false;
        bool receiving = false;
        bool closed = false;
        bool failed = false;
        bool notified = false;
    };
    const std::atomic_bool& cancelled_;
    nw_connection_t connection_ = nullptr;
    std::shared_ptr<State> state_ = std::make_shared<State>();
};
}  // namespace ludork::global

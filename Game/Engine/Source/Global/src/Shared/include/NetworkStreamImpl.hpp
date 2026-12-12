#pragma once

#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <string_view>

namespace ludork::global {

class NetworkStreamImpl {
public:
    using Clock = std::chrono::steady_clock;
    enum class Read {
        Data,
        Wait,
        Closed,
        Error
    };

    static std::unique_ptr<NetworkStreamImpl> create(
        const std::atomic_bool& cancelled);
    virtual ~NetworkStreamImpl() = default;
    virtual bool connect(const std::string& host, unsigned short port,
                         bool secure, Clock::time_point deadline) = 0;
    virtual bool send(std::string_view bytes, Clock::time_point deadline) = 0;
    virtual Read receive(char* data, std::size_t size,
                         std::size_t& received) = 0;
    virtual bool wait(Clock::time_point deadline) = 0;
    virtual void wake() = 0;
};

}  // namespace ludork::global

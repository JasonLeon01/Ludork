#pragma once

#include <NetworkStreamImpl.hpp>

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace ludork::global::net_impl {

class WebSocketFramesImpl {
public:
    using Clock = NetworkStreamImpl::Clock;
    struct Message {
        std::uint8_t opcode = 0;
        std::string bytes;
        int status = 0;
    };
    WebSocketFramesImpl(NetworkStreamImpl& stream, std::size_t maximumBytes);
    int upgrade(const std::string& authority, const std::string& path,
                Clock::time_point deadline);
    void write(std::uint8_t opcode, std::string_view payload);
    std::optional<Message> next();

private:
    bool readMore();
    NetworkStreamImpl& stream_;
    std::size_t maximumBytes_;
    std::string buffered_;
    std::size_t start_ = 0;
    Message partial_;
};

}  // namespace ludork::global::net_impl

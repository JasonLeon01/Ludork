#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <string>
#include <thread>

class PerformanceMonitor {
public:
    static PerformanceMonitor& instance();
    ~PerformanceMonitor();

    void start() noexcept;
    void stop() noexcept;
    void wake() const noexcept;

private:
    using Clock = std::chrono::steady_clock;
    static constexpr std::size_t MaxClients = 4;

    struct Client {
        int socket{-1};
        Clock::time_point deadline{};
        std::string request;
        std::string output;
        std::size_t offset{};
        bool streaming{};
    };

    PerformanceMonitor() = default;
    void run();
    bool acceptClient();
    bool receiveRequest(Client& client);
    bool sendPending(Client& client);
    void prepareSample(Client& client);
    void disconnect(Client& client) noexcept;

    std::thread worker_;
    std::atomic_bool stopping_{false};
    int wakePipe_[2]{-1, -1};
    int listener_{-1};
    std::array<Client, MaxClients> clients_;
    Client* subscriber_{};
    std::string requestPrefix_;
    std::string replyPrefix_;
    std::string instanceId_;
};

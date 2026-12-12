#pragma once

#include <NetworkStreamImpl.hpp>
#include <SFML/Network/SocketSelector.hpp>
#include <SFML/Network/TcpSocket.hpp>
#include <SFML/Network/UdpSocket.hpp>

namespace ludork::global {

class SfmlNetworkStreamImpl final : public NetworkStreamImpl {
public:
    explicit SfmlNetworkStreamImpl(const std::atomic_bool& cancelled);
    bool connect(const std::string& host, unsigned short port, bool secure,
                 Clock::time_point deadline) override;
    bool send(std::string_view bytes, Clock::time_point deadline) override;
    Read receive(char* data, std::size_t size, std::size_t& received) override;
    bool wait(Clock::time_point deadline) override;
    void wake() override;

private:
    bool dial(const std::string& host, unsigned short port,
              Clock::time_point deadline);
    bool waitUntil(sf::SocketSelector& selector, Clock::time_point deadline);
    const std::atomic_bool& cancelled_;
    sf::UdpSocket wakeReceiver_;
    sf::UdpSocket wakeSender_;
    unsigned short wakePort_ = 0;
    sf::TcpSocket socket_;
};
}  // namespace ludork::global

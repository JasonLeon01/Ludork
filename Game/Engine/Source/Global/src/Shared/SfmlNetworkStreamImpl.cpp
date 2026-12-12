#include <LudorkGenerated/ServerConfig.hpp>

#if defined(LUDORK_SERVER_AVAILABLE) && !defined(__EMSCRIPTEN__) && \
    !defined(__APPLE__)
#include "SfmlNetworkStreamImpl.hpp"
#include <SFML/Network/Dns.hpp>
#include <algorithm>
#include <cerrno>
#include <stdexcept>
#include <vector>

namespace ludork::global {

std::unique_ptr<NetworkStreamImpl> NetworkStreamImpl::create(
    const std::atomic_bool& cancelled) {
    return std::make_unique<SfmlNetworkStreamImpl>(cancelled);
}

SfmlNetworkStreamImpl::SfmlNetworkStreamImpl(const std::atomic_bool& cancelled)
    : cancelled_(cancelled) {
    socket_.setBlocking(false);
    wakeReceiver_.setBlocking(false);
    wakeSender_.setBlocking(false);
    if (wakeReceiver_.bind(sf::Socket::AnyPort, sf::IpAddress::LocalHost) !=
        sf::Socket::Status::Done) {
        throw std::runtime_error(
            "Could not initialise the server request wake socket.");
    }
    wakePort_ = wakeReceiver_.getLocalPort();
}

void SfmlNetworkStreamImpl::wake() {
    const char wake = 1;
    static_cast<void>(wakeSender_.send(&wake, sizeof(wake),
                                       sf::IpAddress::LocalHost, wakePort_));
}

bool SfmlNetworkStreamImpl::connect(const std::string& host,
                                    unsigned short port, bool secure,
                                    Clock::time_point deadline) {
    if (!dial(host, port, deadline)) {
        return false;
    }
    if (!secure) {
        return true;
    }
    while (!cancelled_.load() && Clock::now() < deadline) {
        const auto status = socket_.setupTlsClient(host, true);
        if (status == sf::TcpSocket::TlsStatus::HandshakeComplete) {
            return true;
        }
        if (status != sf::TcpSocket::TlsStatus::HandshakeStarted) {
            return false;
        }
        // SFML does not expose the direction of the next nonblocking TLS step.
        wait(std::min(deadline, Clock::now() + std::chrono::milliseconds(10)));
    }
    return false;
}

NetworkStreamImpl::Read SfmlNetworkStreamImpl::receive(char* data,
                                                       std::size_t size,
                                                       std::size_t& received) {
    switch (socket_.receive(data, size, received)) {
        case sf::Socket::Status::Done:
            return Read::Data;
        case sf::Socket::Status::Disconnected:
            return Read::Closed;
        case sf::Socket::Status::NotReady:
        case sf::Socket::Status::Partial:
            return Read::Wait;
        default:
            return Read::Error;
    }
}

bool SfmlNetworkStreamImpl::wait(Clock::time_point deadline) {
    sf::SocketSelector selector;
    return selector.add(wakeReceiver_) && selector.add(socket_) &&
           waitUntil(selector, deadline);
}

bool SfmlNetworkStreamImpl::waitUntil(sf::SocketSelector& selector,
                                      Clock::time_point deadline) {
    while (!cancelled_.load()) {
        const auto remaining = deadline - Clock::now();
        if (remaining <= Clock::duration::zero()) {
            return false;
        }
        if (!selector.wait(sf::Time(
                std::chrono::ceil<std::chrono::milliseconds>(remaining)))) {
#if !defined(_WIN32)
            if (errno == EINTR && Clock::now() < deadline) {
                continue;
            }
#endif
            return false;
        }
        if (!selector.isReady(wakeReceiver_)) {
            return !cancelled_.load();
        }
        char wake;
        std::size_t received;
        std::optional<sf::IpAddress> source;
        unsigned short port;
        static_cast<void>(
            wakeReceiver_.receive(&wake, sizeof(wake), received, source, port));
        return !cancelled_.load();
    }
    return false;
}

bool SfmlNetworkStreamImpl::dial(const std::string& host, unsigned short port,
                                 Clock::time_point end) {
    const auto stopped = [&] {
        return cancelled_.load() || Clock::now() >= end;
    };
    if (stopped()) {
        return false;
    }
    const auto addresses = sf::Dns::resolve(host);
    if (!addresses || stopped()) {
        return false;
    }
    sf::SocketSelector selector;
    if (!selector.add(wakeReceiver_)) {
        return false;
    }
    std::vector<std::unique_ptr<sf::TcpSocket>> candidates;
    std::size_t nextAddress = 0;
    auto nextAttempt = Clock::now();
    while (!stopped() &&
           (nextAddress < addresses->size() || !candidates.empty())) {
        if (nextAddress < addresses->size() &&
            (candidates.empty() || Clock::now() >= nextAttempt)) {
            auto candidate = std::make_unique<sf::TcpSocket>();
            candidate->setBlocking(false);
            const auto status =
                candidate->connect((*addresses)[nextAddress++], port);
            nextAttempt = Clock::now() + std::chrono::milliseconds(250);
            if (status == sf::Socket::Status::Done) {
                selector.clear();
                socket_ = std::move(*candidate);
                return true;
            }
            if (status == sf::Socket::Status::NotReady &&
                selector.add(*candidate, sf::SocketSelector::Send)) {
                candidates.push_back(std::move(candidate));
            }
        }
        const auto deadline =
            nextAddress < addresses->size() ? std::min(nextAttempt, end) : end;
        if (candidates.empty()) {
            continue;
        }
        if (!waitUntil(selector, deadline)) {
            if (Clock::now() < deadline || stopped()) {
                return false;
            }
            continue;
        }
        for (auto candidate = candidates.begin();
             candidate != candidates.end();) {
            if (!selector.isReady(**candidate, sf::SocketSelector::Send)) {
                ++candidate;
                continue;
            }
            if ((*candidate)->getRemoteAddress()) {
                selector.clear();
                socket_ = std::move(**candidate);
                return true;
            }
            selector.remove(**candidate);
            candidate = candidates.erase(candidate);
        }
    }
    selector.clear();
    return false;
}

bool SfmlNetworkStreamImpl::send(std::string_view bytes,
                                 Clock::time_point end) {
    const auto stopped = [&] {
        return cancelled_.load() || Clock::now() >= end;
    };
    sf::SocketSelector selector;
    if (!selector.add(wakeReceiver_) ||
        !selector.add(socket_, sf::SocketSelector::Send)) {
        return false;
    }
    std::size_t offset = 0;
    while (offset < bytes.size() && !stopped()) {
        std::size_t sent = 0;
        const auto status =
            socket_.send(bytes.data() + offset, bytes.size() - offset, sent);
        offset += sent;
        if (status == sf::Socket::Status::Error ||
            status == sf::Socket::Status::Disconnected) {
            return false;
        }
        if (offset < bytes.size() && !waitUntil(selector, end)) {
            return false;
        }
    }
    return offset == bytes.size();
}

}  // namespace ludork::global
#endif

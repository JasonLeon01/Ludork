#include "PerformanceMonitor.hpp"

#include "PerformanceProfiler.hpp"

#include <LudorkGenerated/EditorProtocolConstants.hpp>
#include <SFML/Config.hpp>
#if defined(SFML_SYSTEM_IOS)
#include <CoreFoundation/CoreFoundation.h>
#endif

#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <exception>
#include <iostream>
#include <random>
#include <string_view>
#include <utility>

namespace {

namespace protocol = ludork::generated::editor;

constexpr std::string_view projectId = LUDORK_MONITOR_PROJECT_ID;
constexpr auto handshakeTimeout = std::chrono::seconds(2);
constexpr auto sendTimeout = std::chrono::seconds(5);

std::string applicationId() {
#if defined(SFML_SYSTEM_IOS)
    const CFBundleRef bundle = CFBundleGetMainBundle();
    const CFStringRef identifier =
        bundle ? CFBundleGetIdentifier(bundle) : nullptr;
    char buffer[257]{};
    if (!identifier || !CFStringGetCString(identifier, buffer, sizeof(buffer),
                                           kCFStringEncodingUTF8)) {
        return {};
    }
    return buffer;
#else
    return LUDORK_MONITOR_APP_ID;
#endif
}

std::string newInstanceId() {
    constexpr char hex[] = "0123456789abcdef";
    std::random_device random;
    std::string id(32, '0');
    for (std::size_t index = 0; index < id.size(); index += 8) {
        auto value = random();
        for (std::size_t digit = 0; digit < 8; ++digit) {
            id[index + digit] = hex[value & 15];
            value >>= 4;
        }
    }
    return id;
}

bool nonBlocking(int descriptor) {
    const int flags = fcntl(descriptor, F_GETFL);
    return flags != -1 &&
           fcntl(descriptor, F_SETFL, flags | O_NONBLOCK) != -1 &&
           fcntl(descriptor, F_SETFD, FD_CLOEXEC) != -1;
}

void closeDescriptor(int& descriptor) noexcept {
    if (descriptor != -1) {
        ::close(std::exchange(descriptor, -1));
    }
}

bool retryable() {
    return errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK;
}

}  // namespace

PerformanceMonitor& PerformanceMonitor::instance() {
    static PerformanceMonitor monitor;
    return monitor;
}

PerformanceMonitor::~PerformanceMonitor() {
    stop();
}

void PerformanceMonitor::start() noexcept {
    stop();
    unsigned int prefix = 0;
    const auto parsed =
        std::from_chars(projectId.data(), projectId.data() + 4, prefix, 16);
    if (parsed.ec != std::errc{} || parsed.ptr != projectId.data() + 4) {
        return;
    }
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    const auto port =
        static_cast<unsigned short>(protocol::ProfilerDevicePortBase +
                                    prefix % protocol::ProfilerDevicePortCount);
    address.sin_port = htons(port);
    listener_ = ::socket(AF_INET, SOCK_STREAM, 0);
    const int yes = 1;
    if (listener_ == -1 || !nonBlocking(listener_) ||
        setsockopt(listener_, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)) !=
            0 ||
        ::bind(listener_, reinterpret_cast<const sockaddr*>(&address),
               sizeof(address)) != 0 ||
        ::listen(listener_, static_cast<int>(clients_.size())) != 0 ||
        pipe(wakePipe_) != 0 || !nonBlocking(wakePipe_[0]) ||
        !nonBlocking(wakePipe_[1])) {
        std::cerr << "[PerformanceMonitor] Could not listen on the device "
                     "loopback port "
                  << port << ".\n";
        stop();
        return;
    }
    stopping_.store(false);
    try {
        worker_ = std::thread([this] {
            try {
                run();
            } catch (const std::exception& error) {
                std::cerr << "[PerformanceMonitor] " << error.what() << '\n';
            }
            for (auto& client : clients_) {
                disconnect(client);
            }
            closeDescriptor(listener_);
        });
    } catch (const std::exception& error) {
        std::cerr << "[PerformanceMonitor] " << error.what() << '\n';
        stop();
    }
}

void PerformanceMonitor::stop() noexcept {
    if (worker_.joinable()) {
        stopping_.store(true);
        wake();
        worker_.join();
    }
    closeDescriptor(listener_);
    closeDescriptor(wakePipe_[0]);
    closeDescriptor(wakePipe_[1]);
}

void PerformanceMonitor::wake() const noexcept {
    const char byte = 1;
    while (::write(wakePipe_[1], &byte, 1) < 0 && errno == EINTR) {}
}

void PerformanceMonitor::run() {
    const std::string appId = applicationId();
    if (appId.empty() ||
        appId.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRST"
                                "UVWXYZ0123456789.-_") != std::string::npos) {
        std::cerr << "[PerformanceMonitor] Invalid application identifier.\n";
        return;
    }
    instanceId_ = newInstanceId();
    const std::string version = std::to_string(protocol::ProfilerDeviceVersion);
    requestPrefix_ =
        "LUDORK-PERF/" + version + " " + std::string(projectId) + " ";
    replyPrefix_ = "{\"v\":" + version +
                   ",\"projectId\":\"" LUDORK_MONITOR_PROJECT_ID
                   "\",\"applicationId\":\"" +
                   appId +
                   "\",\"version\":\"" LUDORK_MONITOR_VERSION
                   "\",\"instance\":\"" +
                   instanceId_ + "\",\"status\":\"";

    constexpr short failure = POLLERR | POLLHUP | POLLNVAL;
    std::array<pollfd, MaxClients + 2> events{};
    events[0] = {wakePipe_[0], POLLIN, 0};
    events[1] = {listener_, POLLIN, 0};
    while (!stopping_.load()) {
        int timeout = -1;
        for (std::size_t index = 0; index < clients_.size(); ++index) {
            Client& client = clients_[index];
            if (client.streaming && client.output.empty()) {
                prepareSample(client);
            }
            pollfd& event = events[index + 2];
            event = {client.socket, POLLIN, 0};
            if (!client.output.empty()) {
                event.events |= POLLOUT;
            }
            if (client.socket != -1 && client.deadline != Clock::time_point{}) {
                timeout = 100;
            }
        }
        if (::poll(events.data(), events.size(), timeout) < 0) {
            if (errno == EINTR) {
                continue;
            }
            return;
        }
        if (stopping_.load() || (events[0].revents & failure) ||
            (events[1].revents & failure)) {
            return;
        }
        if (events[0].revents & POLLIN) {
            char bytes[64];
            const auto count = ::read(wakePipe_[0], bytes, sizeof(bytes));
            if (count == 0 || (count < 0 && !retryable())) {
                return;
            }
        }
        const auto now = Clock::now();
        for (std::size_t index = 0; index < clients_.size(); ++index) {
            Client& client = clients_[index];
            if (client.socket == -1) {
                continue;
            }
            const short ready = events[index + 2].revents;
            if ((client.deadline != Clock::time_point{} &&
                 client.deadline <= now) ||
                (ready & failure) ||
                ((ready & POLLIN) && !receiveRequest(client)) ||
                ((ready & POLLOUT) && !sendPending(client))) {
                disconnect(client);
            }
        }
        if ((events[1].revents & POLLIN) && !acceptClient()) {
            return;
        }
    }
}

bool PerformanceMonitor::acceptClient() {
    int socket = ::accept(listener_, nullptr, nullptr);
    if (socket == -1) {
        return retryable() || errno == ECONNABORTED;
    }
    const auto available = std::find_if(clients_.begin(), clients_.end(),
                                        [](const Client& client) {
                                            return client.socket == -1;
                                        });
    if (available == clients_.end() || !nonBlocking(socket)) {
        closeDescriptor(socket);
        return true;
    }
#if defined(SO_NOSIGPIPE)
    const int yes = 1;
    if (setsockopt(socket, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof(yes)) != 0) {
        closeDescriptor(socket);
        return true;
    }
#endif
    available->socket = socket;
    available->deadline = Clock::now() + handshakeTimeout;
    return true;
}

bool PerformanceMonitor::receiveRequest(Client& client) {
    char buffer[128];
    const auto count = ::recv(client.socket, buffer, sizeof(buffer), 0);
    if (count < 0) {
        return retryable();
    }
    // DETACH is the sole client message after ATTACH. Invalid input also ends
    // the subscription, so the first byte is sufficient even on a slow link.
    if (count == 0 || client.streaming || !client.output.empty()) {
        return false;
    }
    client.request.append(buffer, static_cast<std::size_t>(count));
    if (client.request.size() > sizeof(buffer)) {
        return false;
    }
    if (client.request.find('\n') == std::string::npos) {
        return true;
    }
    if (client.request.back() != '\n' ||
        !client.request.starts_with(requestPrefix_)) {
        return false;
    }
    std::string_view command(client.request);
    command.remove_prefix(requestPrefix_.size());
    command.remove_suffix(1);
    const char* status = nullptr;
    if (command == "SCAN") {
        status = subscriber_ ? "busy" : "ready";
    } else if (command.starts_with("ATTACH ")) {
        command.remove_prefix(7);
        if (command.size() != instanceId_.size() ||
            command.find_first_not_of("0123456789abcdef") !=
                std::string_view::npos) {
            return false;
        }
        if (command != instanceId_) {
            status = "stale";
        } else if (subscriber_) {
            status = "busy";
        } else {
            subscriber_ = &client;
            status = "attached";
        }
    } else {
        return false;
    }
    client.output = replyPrefix_ + status + "\"}\n";
    return true;
}

bool PerformanceMonitor::sendPending(Client& client) {
#if defined(SO_NOSIGPIPE)
    constexpr int flags = 0;
#else
    constexpr int flags = MSG_NOSIGNAL;
#endif
    const auto count =
        ::send(client.socket, client.output.data() + client.offset,
               client.output.size() - client.offset, flags);
    if (count < 0) {
        return retryable();
    }
    if (count == 0) {
        return false;
    }
    client.offset += static_cast<std::size_t>(count);
    if (client.offset != client.output.size()) {
        return true;
    }
    if (subscriber_ != &client) {
        return false;
    }
    client.output.clear();
    client.offset = 0;
    client.deadline = {};
    if (!client.streaming) {
        client.streaming = true;
        PerformanceProfiler::setEnabled(true);
    }
    return true;
}

void PerformanceMonitor::prepareSample(Client& client) {
    auto sample = PerformanceProfiler::takeSample();
    if (!sample) {
        return;
    }
    if (sample->json.size() > protocol::ProfilerDevicePayloadBytes) {
        disconnect(client);
        return;
    }
    client.output = "SAMPLE " + std::to_string(sample->sequence) + " " +
                    std::to_string(sample->segment) + " " +
                    std::to_string(sample->json.size()) + "\n";
    client.output += sample->json;
    client.deadline = Clock::now() + sendTimeout;
}

void PerformanceMonitor::disconnect(Client& client) noexcept {
    if (subscriber_ == &client) {
        subscriber_ = nullptr;
        PerformanceProfiler::setEnabled(false);
    }
    closeDescriptor(client.socket);
    client = {};
}

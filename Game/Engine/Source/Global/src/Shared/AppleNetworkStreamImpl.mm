#include <LudorkGenerated/ServerConfig.hpp>

#if defined(LUDORK_SERVER_AVAILABLE)
#include "AppleNetworkStreamImpl.hpp"

#include <algorithm>
#include <cstring>

namespace ludork::global {

std::unique_ptr<NetworkStreamImpl> NetworkStreamImpl::create(
    const std::atomic_bool& cancelled) {
    return std::make_unique<AppleNetworkStreamImpl>(cancelled);
}

AppleNetworkStreamImpl::AppleNetworkStreamImpl(
    const std::atomic_bool& cancelled)
    : cancelled_(cancelled) {}

AppleNetworkStreamImpl::~AppleNetworkStreamImpl() {
    if (connection_) {
        nw_connection_cancel(connection_);
    }
}

void AppleNetworkStreamImpl::wake() {
    {
        const std::lock_guard lock(state_->mutex);
        state_->notified = true;
    }
    state_->condition.notify_one();
}

bool AppleNetworkStreamImpl::connect(const std::string& host,
                                     unsigned short port, bool secure,
                                     Clock::time_point deadline) {
    const auto endpoint =
        nw_endpoint_create_host(host.c_str(), std::to_string(port).c_str());
    // Keep the original hostname as the endpoint for SNI and OS trust
    // evaluation.
    const auto parameters = nw_parameters_create_secure_tcp(
        secure ? NW_PARAMETERS_DEFAULT_CONFIGURATION
               : NW_PARAMETERS_DISABLE_PROTOCOL,
        NW_PARAMETERS_DEFAULT_CONFIGURATION);
    if (!endpoint || !parameters) {
        return false;
    }
    connection_ = nw_connection_create(endpoint, parameters);
    if (!connection_) {
        return false;
    }
    const auto state = state_;
    nw_connection_set_queue(
        connection_,
        dispatch_queue_create("ludork.stream", DISPATCH_QUEUE_SERIAL));
    nw_connection_set_state_changed_handler(
        connection_, ^(nw_connection_state_t status, nw_error_t) {
          {
              const std::lock_guard lock(state->mutex);
              if (status == nw_connection_state_ready) {
                  state->connected = true;
              } else if (status == nw_connection_state_failed ||
                         status == nw_connection_state_cancelled) {
                  state->failed = true;
              }
          }
          state->condition.notify_one();
        });
    nw_connection_start(connection_);
    std::unique_lock lock(state->mutex);
    state->condition.wait_until(lock, deadline, [&] {
        return state->connected || state->failed || cancelled_.load();
    });
    return state->connected && !state->failed && !cancelled_.load();
}

bool AppleNetworkStreamImpl::send(std::string_view bytes,
                                  Clock::time_point deadline) {
    const auto state = state_;
    std::unique_lock lock(state->mutex);
    if (state->failed || state->closed || cancelled_.load()) {
        return false;
    }
    state->sent = false;
    const auto data = dispatch_data_create(bytes.data(), bytes.size(), nullptr,
                                           DISPATCH_DATA_DESTRUCTOR_DEFAULT);
    nw_connection_send(connection_, data, NW_CONNECTION_DEFAULT_MESSAGE_CONTEXT,
                       true, ^(nw_error_t error) {
                         {
                             const std::lock_guard guard(state->mutex);
                             if (error) {
                                 state->failed = true;
                             }
                             state->sent = true;
                         }
                         state->condition.notify_one();
                       });
    state->condition.wait_until(lock, deadline, [&] {
        return state->sent || state->failed || cancelled_.load();
    });
    return state->sent && !state->failed && !cancelled_.load();
}

NetworkStreamImpl::Read AppleNetworkStreamImpl::receive(char* data,
                                                        std::size_t size,
                                                        std::size_t& received) {
    const auto state = state_;
    const std::lock_guard lock(state->mutex);
    received = std::min(size, state->incoming.size());
    if (received) {
        std::memcpy(data, state->incoming.data(), received);
        state->incoming.erase(0, received);
        return Read::Data;
    }
    if (state->failed) {
        return Read::Error;
    }
    if (state->closed) {
        return Read::Closed;
    }
    if (!state->receiving) {
        state->receiving = true;
        nw_connection_receive(
            connection_, 1, static_cast<std::uint32_t>(size),
            ^(dispatch_data_t content, nw_content_context_t, bool complete,
              nw_error_t error) {
              {
                  const std::lock_guard guard(state->mutex);
                  state->receiving = false;
                  if (content) {
                      dispatch_data_apply(
                          content, ^bool(dispatch_data_t, size_t,
                                         const void* ptr, size_t length) {
                            state->incoming.append(
                                static_cast<const char*>(ptr), length);
                            return true;
                          });
                  }
                  if (complete) {
                      state->closed = true;
                  }
                  if (error) {
                      state->failed = true;
                  }
              }
              state->condition.notify_one();
            });
    }
    return Read::Wait;
}

bool AppleNetworkStreamImpl::wait(Clock::time_point deadline) {
    std::unique_lock lock(state_->mutex);
    const bool ready = state_->condition.wait_until(lock, deadline, [this] {
        return state_->notified || !state_->receiving || state_->failed ||
               cancelled_.load();
    });
    state_->notified = false;
    return ready && !cancelled_.load();
}

}  // namespace ludork::global
#endif

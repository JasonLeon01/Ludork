#include <LudorkGenerated/ServerConfig.hpp>
#include <NetTransport.hpp>

#include "Net/NetTransportImpl.hpp"
#include "Net/NetValueCodecImpl.hpp"

#include <iostream>
#include <stdexcept>

bool NetTransport::IsEnabled() {
#if defined(LUDORK_SERVER_AVAILABLE)
    return true;
#else
    return false;
#endif
}

bool NetTransport::CheckAvailable() {
    if (IsEnabled()) {
        return true;
    }
    std::cerr
        << "Ludork Server is disabled. Enable Run Local Server and rebuild "
           "Debug, or configure the server in Pack Project for Release.\n";
    return false;
}

std::shared_ptr<AsyncOperation> NetTransport::GetSnapshotAsync(
    const std::string& module, const RuntimeIdentityPtr& params,
    Transform transform, Callback onCompleted,
    std::shared_ptr<AsyncOperation> after) {
    if (!CheckAvailable()) {
        return {};
    }
    return ludork::global::net_impl::transport().snapshot(
        module, params, std::move(transform), std::move(onCompleted),
        std::move(after));
}

std::shared_ptr<AsyncOperation> NetTransport::CallAsync(
    const std::string& module, const std::string& name,
    const RuntimeIdentityPtr& packedArguments, Callback onCompleted) {
    if (!CheckAvailable()) {
        return {};
    }
    if (!onCompleted) {
        throw std::invalid_argument("Missing RPC completion callback.");
    }
    return ludork::global::net_impl::transport().call(
        module, name, packedArguments, std::move(onCompleted));
}

void NetTransport::Send(const std::string& module, const std::string& name,
                        const RuntimeIdentityPtr& packedArguments) {
    if (CheckAvailable()) {
        ludork::global::net_impl::transport().call(module, name,
                                                   packedArguments, {});
    }
}

std::size_t NetTransport::SubscribeReady(
    ludork::runtime::StrictFunction<void()> callback) {
    if (!CheckAvailable()) {
        return 0;
    }
    return ludork::global::net_impl::transport().subscribeReady(
        std::move(callback));
}

bool NetTransport::UnsubscribeReady(std::size_t token) {
    return CheckAvailable() &&
           ludork::global::net_impl::transport().unsubscribeReady(token);
}

std::size_t NetTransport::Subscribe(const std::string& module,
                                    const std::string& event,
                                    Callback callback) {
    if (!CheckAvailable()) {
        return 0;
    }
    return ludork::global::net_impl::transport().subscribe(
        module, event, std::move(callback), false);
}

std::size_t NetTransport::SubscribeError(const std::string& module,
                                         Callback callback) {
    if (!CheckAvailable()) {
        return 0;
    }
    return ludork::global::net_impl::transport().subscribe(
        module, {}, std::move(callback), true);
}

bool NetTransport::Unsubscribe(const std::string& module, std::size_t token) {
    if (!CheckAvailable()) {
        return false;
    }
    return ludork::global::net_impl::transport().unsubscribe(module, token);
}

std::size_t NetTransport::SubscribeReset(Callback callback) {
    if (!CheckAvailable()) {
        return 0;
    }
    return ludork::global::net_impl::transport().subscribeReset(
        std::move(callback));
}

bool NetTransport::UnsubscribeReset(std::size_t token) {
    if (!CheckAvailable()) {
        return false;
    }
    return ludork::global::net_impl::transport().unsubscribeReset(token);
}

RuntimeIdentityPtr NetTransport::CloneValue(const RuntimeIdentityPtr& value) {
    ludork::global::net_impl::NetValueCodecImpl encoder;
    encoder.encode(value);
    const auto bytes = encoder.finish();
    return ludork::global::net_impl::NetValueCodecImpl(bytes).decode();
}

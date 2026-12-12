#pragma once

#include "ServerRequestData.hpp"

#if !defined(__EMSCRIPTEN__)
#include <NetworkStreamImpl.hpp>
#endif

#include <chrono>
#include <cstddef>
#include <string_view>

namespace ludork::global::server_impl {

class ServerHttpTransportImpl {
public:
    struct Endpoint {
        std::string host;
        std::string authority;
        std::string prefix;
        std::string project;
        unsigned short port = 80;
        bool secure = false;
    };

    static Endpoint parseEndpoint();
    static Response decodeResponse(const PendingRequest& pending,
                                   const std::string& project, int status,
                                   const std::string& body);

#if !defined(__EMSCRIPTEN__)
    explicit ServerHttpTransportImpl(PendingRequest& pending);
    ~ServerHttpTransportImpl();
    Response perform();

private:
    static constexpr std::size_t ReadBufferSize = 8192;

    struct Headers {
        int status = 0;
        std::optional<std::size_t> length;
        bool chunked = false;
    };

    static Headers parseHeaders(std::string_view text);
    static std::optional<std::string> decodeChunked(std::string_view text);
    bool stopped() const;
    std::optional<std::string> receive();
    Response failure(ServerErrorCode code, const std::string& message) const;
    PendingRequest& pending_;
    std::unique_ptr<NetworkStreamImpl> stream_;
    int status_ = 0;
#endif
};

}  // namespace ludork::global::server_impl

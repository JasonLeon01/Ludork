#include <LudorkGenerated/ServerConfig.hpp>

#if defined(LUDORK_SERVER_AVAILABLE) && !defined(__EMSCRIPTEN__)
#include "WebSocketFramesImpl.hpp"

#include <Archive/MemoryReader.hpp>
#include <Archive/MemoryWriter.hpp>
#include <Base64.hpp>
#include <bit>
#include <HttpResponseHead.hpp>
#include <StringUtils.hpp>
#include <UnicodeText.hpp>
#include <ixwebsocket/IXWebSocketHandshakeKeyGen.h>

#include <algorithm>
#include <array>
#include <random>
#include <stdexcept>
#include <utility>

namespace ludork::global::net_impl {
namespace {

bool hasToken(std::string_view value, std::string_view expected) {
    for (;;) {
        const auto comma = value.find(',');
        if (standard::asciiLowercase(standard::asciiTrim(value.substr(0, comma),
                                                         " \t")) == expected) {
            return true;
        }
        if (comma == std::string_view::npos) {
            return false;
        }
        value.remove_prefix(comma + 1);
    }
}

int checkUpgrade(const HttpResponseHead& head, const std::string& key) {
    if (head.version != "HTTP/1.1") {
        throw std::runtime_error("Invalid WebSocket response.");
    }
    // Never follow redirects. The project credential is sent after this check.
    if (head.status != 101) {
        return head.status;
    }
    if (head.fields.empty()) {
        throw std::runtime_error("Missing WebSocket headers.");
    }
    char expected[28];
    WebSocketHandshakeKeyGen::generate(key, expected);
    bool upgrade = false, connection = false, accepted = false;
    for (const auto& [name, value] : head.fields) {
        if (name == "upgrade") {
            upgrade |= hasToken(value, "websocket");
        } else if (name == "connection") {
            connection |= hasToken(value, "upgrade");
        } else if (name == "sec-websocket-accept") {
            if (accepted ||
                value != std::string_view(expected, sizeof(expected))) {
                throw std::runtime_error("Invalid WebSocket accept key.");
            }
            accepted = true;
        } else if (name == "sec-websocket-extensions" ||
                   name == "sec-websocket-protocol") {
            throw std::runtime_error(
                "Unexpected WebSocket extension or protocol.");
        }
    }
    if (!upgrade || !connection || !accepted) {
        throw std::runtime_error("Incomplete WebSocket upgrade.");
    }
    return head.status;
}

std::array<std::uint8_t, 4> randomBytes() {
    thread_local std::random_device device;
    const auto bits = std::uniform_int_distribution<std::uint32_t>()(device);
    std::array<std::uint8_t, 4> bytes;
    standard::MemoryWriter(bytes).write(bits);
    return bytes;
}

}  // namespace

WebSocketFramesImpl::WebSocketFramesImpl(NetworkStreamImpl& stream,
                                         std::size_t maximumBytes)
    : stream_(stream), maximumBytes_(maximumBytes) {}

bool WebSocketFramesImpl::readMore() {
    std::array<char, 16384> bytes;
    std::size_t count = 0;
    const auto status = stream_.receive(bytes.data(), bytes.size(), count);
    if (status == NetworkStreamImpl::Read::Wait) {
        return false;
    }
    if (status != NetworkStreamImpl::Read::Data || !count) {
        throw std::runtime_error("WebSocket closed.");
    }
    if (start_) {
        buffered_.erase(0, start_);
        start_ = 0;
    }
    buffered_.append(bytes.data(), count);
    return true;
}

int WebSocketFramesImpl::upgrade(const std::string& authority,
                                 const std::string& path,
                                 Clock::time_point deadline) {
    std::array<std::uint8_t, 16> nonce;
    for (std::size_t i = 0; i < nonce.size(); i += 4) {
        const auto part = randomBytes();
        std::copy(part.begin(), part.end(), nonce.data() + i);
    }
    const auto key = ludork::standard::encodeBase64(nonce);
    if (!stream_.send(
            "GET " + path + " HTTP/1.1\r\nHost: " + authority +
                "\r\nUpgrade: websocket\r\nConnection: "
                "Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: " +
                key + "\r\n\r\n",
            deadline)) {
        throw std::runtime_error("Failed to send WebSocket upgrade.");
    }
    while (Clock::now() < deadline) {
        if (!readMore()) {
            if (!stream_.wait(deadline)) {
                break;
            }
            continue;
        }
        if (const auto head = HttpResponseHead::parse(buffered_)) {
            start_ = head->bodyStart;
            return checkUpgrade(*head, key);
        }
    }
    throw std::runtime_error("WebSocket upgrade timed out.");
}

void WebSocketFramesImpl::write(std::uint8_t opcode, std::string_view payload) {
    std::string frame;
    frame.reserve(payload.size() + 14);
    standard::MemoryWriter writer(frame, frame.max_size());
    writer.write<std::uint8_t>(0x80 | opcode);
    if (payload.size() < 126) {
        writer.write<std::uint8_t>(
            static_cast<std::uint8_t>(0x80 | payload.size()));
    } else if (payload.size() <= 65535) {
        writer.write<std::uint8_t>(254);
        writer.write<std::uint16_t, std::endian::big>(
            static_cast<std::uint16_t>(payload.size()));
    } else {
        writer.write<std::uint8_t>(255);
        writer.write<std::uint64_t, std::endian::big>(payload.size());
    }
    const auto mask = randomBytes();
    writer.writeBytes(mask);
    const auto start = writer.tell();
    writer.writeBytes(payload);
    for (std::size_t i = 0; i < payload.size(); ++i) {
        frame[start + i] ^= mask[i % mask.size()];
    }
    if (!stream_.send(frame, Clock::now() + std::chrono::seconds(10))) {
        throw std::runtime_error("WebSocket send failed.");
    }
}

std::optional<WebSocketFramesImpl::Message> WebSocketFramesImpl::next() {
    for (;;) {
        std::string_view data = std::string_view(buffered_).substr(start_);
        if (data.size() < 2) {
            if (!readMore()) {
                return {};
            }
            continue;
        }
        const bool final = (data[0] & 128) != 0;
        const std::uint8_t opcode = data[0] & 15;
        const bool control = (opcode & 8) != 0;
        const auto marker = static_cast<unsigned char>(data[1]);
        if ((data[0] & 0x70) || (marker & 128) ||
            (control && (!final || marker > 125 || opcode > 10)) ||
            (!control &&
             (opcode > 2 || ((opcode == 0) != (partial_.opcode != 0))))) {
            throw std::runtime_error("Invalid WebSocket frame header.");
        }
        const std::size_t header = marker < 126 ? 2 : marker == 126 ? 4 : 10;
        if (data.size() < header) {
            if (!readMore()) {
                return {};
            }
            continue;
        }
        std::uint64_t length = marker;
        const standard::MemoryReader frame(data);
        if (header == 4) {
            length = frame.readAt<std::uint16_t, std::endian::big>(2);
        } else if (header == 10) {
            length = frame.readAt<std::uint64_t, std::endian::big>(2);
        }
        if ((header == 4 && length < 126) || (header == 10 && length < 65536)) {
            throw std::runtime_error("Invalid WebSocket payload length.");
        }
        if (!control && length > maximumBytes_ - partial_.bytes.size()) {
            throw std::length_error("Oversized WebSocket message.");
        }
        if (length > data.size() - header) {
            if (!readMore()) {
                return {};
            }
            continue;
        }
        const auto bytes =
            data.substr(header, static_cast<std::size_t>(length));
        start_ += header + bytes.size();
        if (control) {
            if (opcode == 9) {
                write(10, bytes);
            }
            if (opcode == 8) {
                if (length == 1) {
                    throw std::runtime_error(
                        "Invalid WebSocket close payload.");
                }
                int status = 1005;
                if (!bytes.empty()) {
                    status =
                        frame.readAt<std::uint16_t, std::endian::big>(header);
                    if (status < 1000 || status == 1004 || status == 1005 ||
                        status == 1006 || (status > 1014 && status < 3000) ||
                        status >= 5000) {
                        throw std::runtime_error(
                            "Invalid WebSocket close status.");
                    }
                    ludork::standard::unicode::validateUtf8(bytes.substr(2));
                }
                return Message{opcode, std::string(bytes), status};
            }
            continue;
        }
        if (opcode) {
            partial_.opcode = opcode;
        }
        partial_.bytes.append(bytes);
        if (final) {
            if (partial_.opcode == 1) {
                ludork::standard::unicode::validateUtf8(partial_.bytes);
            }
            return std::exchange(partial_, Message{});
        }
    }
}

}  // namespace ludork::global::net_impl
#endif

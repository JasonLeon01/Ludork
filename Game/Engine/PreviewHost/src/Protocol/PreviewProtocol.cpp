#include "Protocol/PreviewMessageNames.hpp"
#include "Protocol/PreviewProtocol.hpp"
#include "Rendering/PixelConversion.hpp"

#include <Archive/MemoryReader.hpp>
#include <Archive/MemoryWriter.hpp>
#include <Runtime/Json.hpp>
#include <Runtime/StructuredArchive.hpp>
#include <Utf8Path.hpp>

#include <array>
#include <cstdio>
#include <iostream>
#include <stdexcept>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace ludork::preview_host {
namespace {

constexpr std::uint32_t maximumMessageSize = 64u * 1024u * 1024u;

}  // namespace

RuntimeData::Map object(
    std::initializer_list<std::pair<const std::string, RuntimeData>> values) {
    RuntimeData::Map result;
    for (const auto& [name, value] : values) {
        result.emplace(name, value);
    }
    return result;
}

RuntimeData number(float value) {
    return RuntimeData(static_cast<double>(value));
}

RuntimeData errorResponse(const std::string& message) {
    return RuntimeData(object({
        {"type", RuntimeData(protocol::response::Error)},
        {"message", RuntimeData(message)},
    }));
}

void writeFrameFields(RuntimeData::Map& response, std::int64_t width,
                      std::int64_t height, const std::filesystem::path& path,
                      std::int64_t offset) {
    const runtime::StructuredArchive::Writer frame(response, "Preview frame");
    frame.field("width", width);
    frame.field("height", height);
    frame.field("stride", width * preview_pixels::BytesPerPixel);
    RuntimeData::Map memory;
    const runtime::StructuredArchive::Writer shared(
        memory, "Preview frame.sharedMemory");
    shared.field("filePath", standard::pathToUtf8(path));
    shared.field("offset", offset);
    frame.field("sharedMemory", RuntimeData(std::move(memory)));
}

void configureProtocolStreams() {
#ifdef _WIN32
    if (_setmode(_fileno(stdin), _O_BINARY) == -1) {
        throw std::runtime_error(
            "Failed to set preview protocol stdin to binary mode");
    }
    if (_setmode(_fileno(stdout), _O_BINARY) == -1) {
        throw std::runtime_error(
            "Failed to set preview protocol stdout to binary mode");
    }
#endif
}

std::optional<std::string> readMessage() {
    std::array<std::uint8_t, 4> lengthBytes{};
    std::cin.read(reinterpret_cast<char*>(lengthBytes.data()),
                  static_cast<std::streamsize>(lengthBytes.size()));
    if (std::cin.gcount() == 0 && std::cin.eof()) {
        return std::nullopt;
    }
    if (std::cin.gcount() != static_cast<std::streamsize>(lengthBytes.size())) {
        throw std::runtime_error("Truncated preview protocol length");
    }
    const auto length =
        standard::MemoryReader(lengthBytes).read<std::uint32_t>();
    if (length == 0 || length > maximumMessageSize) {
        throw std::runtime_error("Invalid preview protocol message length");
    }
    std::string message(length, '\0');
    std::cin.read(message.data(), static_cast<std::streamsize>(length));
    if (std::cin.gcount() != static_cast<std::streamsize>(length)) {
        throw std::runtime_error("Truncated preview protocol message");
    }
    return message;
}

void writeMessage(const RuntimeData& value) {
    const std::string message = stringifyJSON(value);
    if (message.empty() || message.size() > maximumMessageSize) {
        throw std::runtime_error(
            "Preview protocol response has an invalid size");
    }
    std::array<std::uint8_t, 4> length{};
    standard::MemoryWriter(length).writeCount(message.size());
    std::cout.write(reinterpret_cast<const char*>(length.data()),
                    static_cast<std::streamsize>(length.size()));
    std::cout.write(message.data(),
                    static_cast<std::streamsize>(message.size()));
    std::cout.flush();
    if (!std::cout) {
        throw std::runtime_error("Failed to write preview protocol response");
    }
}

}  // namespace ludork::preview_host

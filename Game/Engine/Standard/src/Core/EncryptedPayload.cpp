#include <EncryptedPayload.hpp>
#include <Archive/MemoryReader.hpp>
#include <Archive/MemoryWriter.hpp>
#include <Compression.hpp>
#include <LudorkGenerated/EncryptedPayloadConstants.hpp>
#include <Sha256.hpp>

#include <algorithm>
#include <array>
#include <stdexcept>

namespace ludork::standard {
namespace format = ludork::generated::encrypted;

namespace {

struct PayloadHeader {
    std::array<std::uint8_t, 4> magic;
    std::uint8_t version = format::Version;
    std::uint8_t flags = format::ZlibFlag;
    std::uint16_t reserved = 0;
    std::uint32_t sourceSize;
    std::uint32_t checksum;
    std::uint64_t nonce;

    void serialize(auto& stream) {
        Archive::serialize(stream, magic, version, flags, reserved, sourceSize,
                           checksum, nonce);
    }
};

std::string message(std::string_view prefix, std::string_view context) {
    return std::string(prefix) + ": " + std::string(context);
}

void applyStream(std::vector<std::uint8_t>& data, std::uint64_t nonce) {
    std::uint64_t state = nonce ^ format::KeySeed;
    if (state == 0) {
        state = format::StreamFallback;
    }
    std::size_t offset = 0;
    while (offset < data.size()) {
        state ^= state >> format::StreamRightShiftFirst;
        state ^= state << format::StreamLeftShift;
        state ^= state >> format::StreamRightShiftLast;
        const std::uint64_t block = state * format::StreamMultiplier;
        const std::size_t count = std::min<std::size_t>(format::StreamBlockSize,
                                                        data.size() - offset);
        for (std::size_t index = 0; index < count; ++index) {
            data[offset + index] ^=
                static_cast<std::uint8_t>(block >> (index * 8U));
        }
        offset += count;
    }
}

std::string encryptedPrefix(const EncryptedPayloadFormat& format) {
    return "Encrypted " + std::string(format.formatName);
}

}  // namespace

const EncryptedPayloadFormat& shaderFormat() noexcept {
    static constexpr EncryptedPayloadFormat shader{
        format::ShaderMagic, format::MaximumShaderSize, "shader"};
    return shader;
}

std::vector<std::uint8_t> encodeEncryptedPayload(
    std::string_view source, std::string_view logicalPath,
    const EncryptedPayloadFormat& format, std::string_view context,
    std::string_view sourceName, int compressionLevel) {
    if (source.size() > format.maximumSourceSize) {
        throw std::runtime_error(
            message(std::string(sourceName) + " is too large", context));
    }
    const std::span bytes(reinterpret_cast<const std::uint8_t*>(source.data()),
                          source.size());
    std::vector<std::uint8_t> compressed;
    try {
        compressed = compressZlib(bytes, compressionLevel);
    } catch (const std::runtime_error&) {
        throw std::runtime_error(
            message("Failed to compress " + std::string(sourceName), context));
    }
    const auto digest =
        sha256Digest({logicalPath, std::string_view("\0", 1), source});
    const auto nonce = MemoryReader(digest).read<std::uint64_t>();
    applyStream(compressed, nonce);

    std::vector<std::uint8_t> encoded;
    const auto size = format::HeaderSize + compressed.size();
    encoded.reserve(size);
    MemoryWriter writer(encoded, size);
    PayloadHeader header{
        .magic = format.magic,
        .sourceSize = static_cast<std::uint32_t>(source.size()),
        .checksum = crc32Bytes(bytes),
        .nonce = nonce};
    header.serialize(writer);
    writer.writeBytes(compressed);
    return encoded;
}

std::string decodeEncryptedPayload(std::span<const std::uint8_t> encoded,
                                   const EncryptedPayloadFormat& format,
                                   std::string_view context) {
    const std::string prefix = encryptedPrefix(format);
    if (encoded.size() < format::HeaderSize) {
        throw std::runtime_error(
            message(prefix + " header is truncated", context));
    }
    MemoryReader reader(encoded.first(format::HeaderSize));
    PayloadHeader header{};
    header.serialize(reader);
    if (header.magic != format.magic) {
        throw std::runtime_error(
            message(prefix + " magic is invalid", context));
    }
    if (header.version != format::Version) {
        throw std::runtime_error("Unsupported encrypted " +
                                 std::string(format.formatName) +
                                 " version: " + std::to_string(header.version) +
                                 " in " + std::string(context));
    }
    if (header.flags != format::ZlibFlag || header.reserved != 0) {
        throw std::runtime_error(
            message(prefix + " flags are invalid", context));
    }

    const auto sourceSize = header.sourceSize;
    if (sourceSize > format.maximumSourceSize) {
        throw std::runtime_error(
            message(prefix + " source is too large", context));
    }

    std::vector<std::uint8_t> compressed(encoded.begin() + format::HeaderSize,
                                         encoded.end());
    if (compressed.empty()) {
        throw std::runtime_error(
            message(prefix + " payload is empty", context));
    }
    applyStream(compressed, header.nonce);
    std::string source(sourceSize, '\0');
    const std::span bytes(reinterpret_cast<std::uint8_t*>(source.data()),
                          source.size());
    const auto result = decompressZlibExact(compressed, bytes);
    if (result == ZlibDecodeResult::TooLarge) {
        throw std::runtime_error(
            message(prefix + " payload is too large", context));
    }
    if (result != ZlibDecodeResult::Success) {
        throw std::runtime_error(
            message(prefix + " payload could not be decompressed", context));
    }
    if (crc32Bytes(bytes) != header.checksum) {
        throw std::runtime_error(
            message(prefix + " checksum does not match", context));
    }
    return source;
}

}  // namespace ludork::standard

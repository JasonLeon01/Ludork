#include <CoreShared/AnimationFrameCodec.hpp>

#include <Base64.hpp>
#include <Compression.hpp>
#include <span>
#include <stdexcept>

namespace ludork::engine::animation_format {

std::string encodeFrame(std::span<const std::uint8_t> image, bool base64) {
    std::vector<std::uint8_t> compressed;
    try {
        compressed = standard::compressZlib(image, 9);
    } catch (const std::exception&) {
        throw std::runtime_error("Failed to compress animation frame");
    }
    if (base64) {
        return standard::encodeBase64(compressed);
    }
    return {reinterpret_cast<const char*>(compressed.data()),
            compressed.size()};
}

std::vector<std::uint8_t> decodeFrame(std::string_view encoded, bool base64) {
    std::vector<std::uint8_t> storage;
    if (base64) {
        try {
            storage = standard::decodeBase64(encoded);
        } catch (const std::invalid_argument&) {
            throw std::invalid_argument("Invalid base64 animation frame");
        }
    }
    const auto input =
        base64
            ? std::span<const std::uint8_t>(storage)
            : std::span(reinterpret_cast<const std::uint8_t*>(encoded.data()),
                        encoded.size());
    try {
        return standard::decompressZlib(input, 15);
    } catch (const std::exception&) {
        throw std::runtime_error("Failed to decompress animation frame");
    }
}

}  // namespace ludork::engine::animation_format

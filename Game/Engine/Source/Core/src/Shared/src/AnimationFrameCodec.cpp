#include <CoreShared/AnimationFrameCodec.hpp>

#include <Base64.hpp>
#include <stdexcept>

namespace ludork::engine::animation_format {

std::string encodeFrame(std::span<const std::uint8_t> image, bool base64) {
    if (base64) {
        return standard::encodeBase64(image);
    }
    return {reinterpret_cast<const char*>(image.data()), image.size()};
}

std::vector<std::uint8_t> decodeFrame(std::string_view encoded, bool base64) {
    if (!base64) {
        return {encoded.begin(), encoded.end()};
    }
    try {
        return standard::decodeBase64(encoded);
    } catch (const std::invalid_argument&) {
        throw std::invalid_argument("Invalid base64 animation frame");
    }
}

}  // namespace ludork::engine::animation_format

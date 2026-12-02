#include "AnimationFrame.hpp"

#include <Base64.hpp>
#include <Compression.hpp>
#include <SFML/Graphics/Image.hpp>

#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace ludork::engine {

namespace {

std::vector<std::uint8_t> decodeBase64Frame(const std::string& data) {
    try {
        return ludork::standard::decodeBase64(data);
    } catch (const std::invalid_argument&) {
        throw std::invalid_argument("Invalid base64 animation frame");
    }
}

std::vector<std::uint8_t> decompressFrame(std::span<const std::uint8_t> data) {
    try {
        return ludork::standard::decompressZlib(data, 15);
    } catch (const std::exception&) {
        throw std::runtime_error("Failed to decompress animation frame");
    }
}

}  // namespace

AnimationFrame::AnimationFrame(const std::string& encoded, bool base64,
                               std::uint64_t generation)
    : encoded_(encoded), base64_(base64), generation_(generation) {}

void AnimationFrame::prepare() {
    std::call_once(decoded_, [this] {
        try {
            const auto binary = std::span(
                reinterpret_cast<const std::uint8_t*>(encoded_.data()),
                encoded_.size());
            const std::vector<std::uint8_t> memory =
                base64_ ? decompressFrame(decodeBase64Frame(encoded_))
                        : decompressFrame(binary);
            auto image = std::make_shared<sf::Image>();
            if (image->loadFromMemory(memory.data(), memory.size())) {
                const sf::Vector2u size = image->getSize();
                bytes_ = static_cast<std::size_t>(size.x) * size.y * 4;
                image_ = std::move(image);
            }
        } catch (...) {
            failure_ = std::current_exception();
        }
    });
}

}  // namespace ludork::engine

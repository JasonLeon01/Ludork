#include "AnimationFrame.hpp"

#include <CoreShared/AnimationFrameCodec.hpp>
#include <SFML/Graphics/Image.hpp>

namespace ludork::engine {

AnimationFrame::AnimationFrame(const std::string& encoded, bool base64,
                               std::uint64_t generation)
    : encoded_(encoded), base64_(base64), generation_(generation) {}

void AnimationFrame::prepare() {
    std::call_once(decoded_, [this] {
        try {
            const auto memory =
                animation_format::decodeFrame(encoded_, base64_);
            image_ = std::make_shared<sf::Image>(memory.data(), memory.size());
            const sf::Vector2u size = image_->getSize();
            bytes_ = static_cast<std::size_t>(size.x) * size.y * 4;
        } catch (...) {
            failure_ = std::current_exception();
        }
    });
}

}  // namespace ludork::engine

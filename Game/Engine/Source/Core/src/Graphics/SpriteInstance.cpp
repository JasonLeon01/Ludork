#include <Graphics/SpriteInstance.hpp>

#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace {

bool finiteVector(sf::Vector2f value) {
    return std::isfinite(value.x) && std::isfinite(value.y);
}

}  // namespace

void SpriteInstance::validate(const sf::Texture* texture) const {
    if (!finiteVector(position) || !finiteVector(scale) ||
        !finiteVector(origin) || !std::isfinite(rotation)) {
        throw std::invalid_argument("Sprite instance transform must be finite");
    }
    const sf::IntRect& rect = textureRect;
    if (rect == sf::IntRect{}) {
        return;
    }
    const auto endX = static_cast<std::int64_t>(rect.position.x) + rect.size.x;
    const auto endY = static_cast<std::int64_t>(rect.position.y) + rect.size.y;
    if (rect.size.x == 0 || rect.size.y == 0 || rect.position.x < 0 ||
        rect.position.y < 0 || endX < 0 || endY < 0 ||
        (texture &&
         (static_cast<unsigned>(rect.position.x) > texture->getSize().x ||
          static_cast<unsigned>(rect.position.y) > texture->getSize().y ||
          endX > texture->getSize().x || endY > texture->getSize().y))) {
        throw std::invalid_argument(
            "Sprite instance texture rectangle is outside the atlas");
    }
}

sf::Vector2f SpriteInstance::size(const sf::Texture& texture) const {
    if (textureRect == sf::IntRect{}) {
        return sf::Vector2f(texture.getSize());
    }
    return {std::abs(static_cast<float>(textureRect.size.x)),
            std::abs(static_cast<float>(textureRect.size.y))};
}

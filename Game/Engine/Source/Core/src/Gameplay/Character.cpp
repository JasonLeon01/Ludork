#include <Gameplay/Character.hpp>

#include <Runtime/RuntimeReflection.hpp>
#include <Runtime/RuntimeReference.hpp>

#include <cmath>
#include <stdexcept>
#include <utility>

const unsigned int Character::SPRITE_FRAME_COLUMNS = 4;
const unsigned int Character::SPRITE_DIRECTION_ROWS = 4;

namespace {

RuntimeValue optionalStringValue(const std::optional<std::string>& value) {
    return value.has_value() ? RuntimeValue(*value) : RuntimeValue();
}
}  // namespace

Character::Character(std::shared_ptr<sf::Texture> texture, std::string actorTag)
    : Actor(texture, sf::IntRect({0, 0}, Character::rectSize(texture)),
            std::move(actorTag)),
      rectSize_(Character::rectSize(texture)) {}

void Character::setSpriteTexture(std::shared_ptr<sf::Texture> texture,
                                 bool resetRect) {
    applyTextureChange([&] {
        const int column = rectSize_.x == 0 ? 0 : frameX_ / rectSize_.x;
        const int row = rectSize_.y == 0 ? 0 : frameY_ / rectSize_.y;
        Super::setSpriteTexture(texture, resetRect);
        if (!resetRect) {
            return;
        }
        rectSize_ = rectSize(texture);
        setTextureRect(
            sf::IntRect({column * rectSize_.x, row * rectSize_.y}, rectSize_));
    });
}

void Character::setTexture(std::shared_ptr<sf::Texture> texture,
                           bool resetRect) {
    Super::setTexture(std::move(texture), resetRect);
}

void Character::setTextureRect(const sf::IntRect& rectangle) {
    rectSize_ = rectangle.size;
    Super::setTextureRect(rectangle);
}

void Character::setMovementPresentation(
    bool moving, const std::optional<sf::Vector2f>& facingVelocity) {
    walking_ = moving;
    if (!directionFix && facingVelocity.has_value() &&
        *facingVelocity != sf::Vector2f{}) {
        _applyDirection(facingVelocity->x, facingVelocity->y);
    }
}

void Character::update(float deltaTime) {
    if (!directionFix) {
        frameY_ = direction * rectSize_.y;
    }
    Super::update(deltaTime);
}

RuntimeValue Character::GenActor(const RuntimeIdentityPtr& actorModel,
                                 const RuntimeIdentityPtr& texture,
                                 const RuntimeValue& textureRect,
                                 const std::optional<std::string>& tag) {
    static_cast<void>(textureRect);
    RuntimeValue result = runtimeReflection().construct(
        ludork::runtime::reference::intern(RuntimeValue(actorModel)),
        {RuntimeValue(texture), optionalStringValue(tag)});
    const auto character =
        ludork::Cast<Character>(ludork::runtime::reference::object(result));
    if (!character) {
        throw std::runtime_error(
            "Character runtime construction returned no Character");
    }
    character->initializeComponents();
    return result;
}

void Character::_animate(float deltaTime) {
    const std::shared_ptr<sf::Texture> texture = getSpriteTexture();
    if (!texture) {
        return;
    }
    if (walking_ || animateWithoutMoving) {
        frameTimer_ += deltaTime;
        if (switchInterval > 0.0f) {
            while (frameTimer_ >= switchInterval) {
                frameTimer_ -= switchInterval;
                const unsigned int textureWidth = texture->getSize().x;
                if (textureWidth != 0) {
                    frameX_ = (frameX_ + rectSize_.x) %
                              static_cast<int>(textureWidth);
                }
            }
        }
    } else {
        frameX_ = 0;
    }
    const sf::IntRect nextRect({frameX_, frameY_}, rectSize_);
    if (nextRect != getTextureRect()) {
        setTextureRect(nextRect);
    }
}

void Character::_applyDirection(float x, float y) {
    if (std::abs(x) > std::abs(y)) {
        direction =
            static_cast<int>(x > 0.0f ? Direction::RIGHT : Direction::LEFT);
    } else {
        direction =
            static_cast<int>(y > 0.0f ? Direction::DOWN : Direction::UP);
    }
}

sf::Vector2i Character::rectSize(const std::shared_ptr<sf::Texture>& texture) {
    if (!texture) {
        throw std::invalid_argument("Character requires a texture");
    }
    const sf::Vector2u size = texture->getSize();
    return {static_cast<int>(size.x / SPRITE_FRAME_COLUMNS),
            static_cast<int>(size.y / SPRITE_DIRECTION_ROWS)};
}

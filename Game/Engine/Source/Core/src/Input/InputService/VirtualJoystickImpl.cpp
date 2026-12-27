#include "VirtualJoystickImpl.hpp"
#include "InputThresholds.hpp"

#include <algorithm>
#include <cmath>

namespace ludork::engine::input_impl {
namespace {

constexpr float BaseRadius = 48.0f;
constexpr float ThumbRadius = 18.0f;
constexpr float Margin = 16.0f;
constexpr float Travel = BaseRadius - ThumbRadius;

sf::FloatRect circleBounds(sf::Vector2f centre, float radius) {
    const sf::Vector2f halfSize{radius, radius};
    return {centre - halfSize, 2.0f * halfSize};
}

}  // namespace

bool VirtualJoystickImpl::getVisible() const {
    return visible_;
}

void VirtualJoystickImpl::setVisible(bool visible) {
    if (visible_ != visible) {
        visible_ = visible;
        if (!visible_) {
            releasePointers();
        }
    }
}

void VirtualJoystickImpl::setLayout(sf::Vector2u surface, float density,
                                    sf::IntRect viewport,
                                    sf::Vector2u logicalSize) {
    if (surface.x == 0 || surface.y == 0 || viewport.size.x <= 0 ||
        viewport.size.y <= 0 || logicalSize.x == 0 || logicalSize.y == 0) {
        logicalBounds_.reset();
        cancel();
        return;
    }
    const float scale =
        std::min(density, static_cast<float>(std::min(surface.x, surface.y)) /
                              (2.0f * (Margin + BaseRadius)));
    const float inset = (Margin + BaseRadius) * scale;
    const sf::Vector2f centre{inset, static_cast<float>(surface.y) - inset};
    if (centre != centre_ || scale != scale_) {
        cancel();
    }
    scale_ = scale;
    centre_ = centre;
    const sf::FloatRect bounds = baseBounds();
    const sf::Vector2f toLogical =
        sf::Vector2f(logicalSize).componentWiseDiv(sf::Vector2f(viewport.size));
    logicalBounds_ =
        sf::FloatRect((bounds.position - sf::Vector2f(viewport.position))
                          .componentWiseMul(toLogical),
                      bounds.size.componentWiseMul(toLogical));
}

std::optional<sf::FloatRect> VirtualJoystickImpl::logicalBounds() const {
    return visible_ ? logicalBounds_ : std::nullopt;
}

sf::FloatRect VirtualJoystickImpl::baseBounds() const {
    return circleBounds(centre_, BaseRadius * scale_);
}

sf::FloatRect VirtualJoystickImpl::thumbBounds() const {
    return circleBounds(centre_ + offset_ * scale_, ThumbRadius * scale_);
}

void VirtualJoystickImpl::setMovementEnabled(bool enabled) {
    if (movementEnabled_ != enabled) {
        cancel();
        movementEnabled_ = enabled;
    }
}

std::optional<sf::Vector2i> VirtualJoystickImpl::moveOffset() const {
    const float x = std::abs(offset_.x);
    const float y = std::abs(offset_.y);
    if (!visible_ || !movementEnabled_ ||
        std::max(x, y) <= Travel * StickDeadZone / 100.0f) {
        return std::nullopt;
    }
    return x >= y ? sf::Vector2i{offset_.x < 0 ? -1 : 1, 0}
                  : sf::Vector2i{0, offset_.y < 0 ? -1 : 1};
}

bool VirtualJoystickImpl::contains(sf::Vector2i point) const {
    const float radius = BaseRadius * scale_;
    return logicalBounds_.has_value() &&
           (sf::Vector2f(point) - centre_).lengthSquared() <= radius * radius;
}

void VirtualJoystickImpl::moveTo(sf::Vector2i point) {
    offset_ = (sf::Vector2f(point) - centre_) / scale_;
    if (offset_.lengthSquared() > Travel * Travel) {
        offset_ = offset_.normalized() * Travel;
    }
}

bool VirtualJoystickImpl::consume(const sf::Event& event, bool interactive) {
    if (!visible_) {
        return false;
    }
    if (const auto* touch = event.getIf<sf::Event::TouchBegan>()) {
        if (!contains(touch->position)) {
            return false;
        }
        if (interactive && fingers_.empty() && !mouseOwned_) {
            drivingFinger_ = touch->finger;
            moveTo(touch->position);
        }
        fingers_.insert(touch->finger);
        return true;
    }
    if (const auto* touch = event.getIf<sf::Event::TouchMoved>()) {
        if (drivingFinger_ == touch->finger) {
            moveTo(touch->position);
        }
        return fingers_.contains(touch->finger);
    }
    if (const auto* touch = event.getIf<sf::Event::TouchEnded>()) {
        if (drivingFinger_ == touch->finger) {
            cancel();
        }
        return fingers_.erase(touch->finger) != 0;
    }
#if defined(SFML_SYSTEM_EMSCRIPTEN)
    if (const auto* press = event.getIf<sf::Event::MouseButtonPressed>();
        press && press->button == sf::Mouse::Button::Left &&
        contains(press->position)) {
        mouseOwned_ = true;
        mouseDriving_ = interactive && fingers_.empty();
        if (mouseDriving_) {
            moveTo(press->position);
        }
        return true;
    }
    if (const auto* move = event.getIf<sf::Event::MouseMoved>();
        move && mouseOwned_) {
        if (mouseDriving_) {
            moveTo(move->position);
        }
        return true;
    }
    if (const auto* release = event.getIf<sf::Event::MouseButtonReleased>();
        release && release->button == sf::Mouse::Button::Left && mouseOwned_) {
        if (mouseDriving_) {
            cancel();
        }
        mouseOwned_ = false;
        return true;
    }
#endif
    return false;
}

bool VirtualJoystickImpl::ownsMouse() const {
    return mouseOwned_;
}

const std::unordered_set<unsigned int>& VirtualJoystickImpl::capturedTouches()
    const {
    return fingers_;
}

void VirtualJoystickImpl::cancel() {
    offset_ = {};
    drivingFinger_.reset();
    mouseDriving_ = false;
}

void VirtualJoystickImpl::releasePointers() {
    cancel();
    fingers_.clear();
    mouseOwned_ = false;
}

}  // namespace ludork::engine::input_impl

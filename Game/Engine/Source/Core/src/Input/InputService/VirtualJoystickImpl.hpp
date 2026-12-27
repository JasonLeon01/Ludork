#pragma once

#include <SFML/Graphics/Rect.hpp>
#include <SFML/Window/Event.hpp>

#include <optional>
#include <unordered_set>

namespace ludork::engine::input_impl {

class VirtualJoystickImpl {
public:
    bool getVisible() const;
    void setVisible(bool visible);
    void setLayout(sf::Vector2u surface, float density, sf::IntRect viewport,
                   sf::Vector2u logicalSize);
    std::optional<sf::FloatRect> logicalBounds() const;
    sf::FloatRect baseBounds() const;
    sf::FloatRect thumbBounds() const;
    void setMovementEnabled(bool enabled);
    std::optional<sf::Vector2i> moveOffset() const;
    bool consume(const sf::Event& event, bool interactive);
    bool ownsMouse() const;
    const std::unordered_set<unsigned int>& capturedTouches() const;
    void cancel();
    void releasePointers();

private:
    bool contains(sf::Vector2i point) const;
    void moveTo(sf::Vector2i point);

    float scale_ = 0.0f;
    sf::Vector2f centre_;
    sf::Vector2f offset_;
    std::optional<sf::FloatRect> logicalBounds_;
    std::unordered_set<unsigned int> fingers_;
    std::optional<unsigned int> drivingFinger_;
    bool mouseOwned_ = false;
    bool mouseDriving_ = false;
    bool visible_ = false;
    bool movementEnabled_ = false;
};

}  // namespace ludork::engine::input_impl

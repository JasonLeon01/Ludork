#pragma once

#include <Cast.hpp>
#include <SFML/Graphics/RenderStates.hpp>

namespace sf {
class RenderTarget;
}

class Actor;

class OverlayRenderSource {
public:
    LUDORK_CAST_ROOT(OverlayRenderSource)

    virtual ~OverlayRenderSource() = default;
    virtual float displayRange() const = 0;
    virtual void update(Actor& owner, float deltaTime, bool presentationVisible,
                        bool inRange) = 0;
    virtual void draw(Actor& owner, sf::RenderTarget& target,
                      sf::RenderStates states) = 0;
    virtual void release() noexcept = 0;
};

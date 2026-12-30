#pragma once

#include <Cast.hpp>
#include <SFML/Graphics/RenderStates.hpp>

namespace sf {
class RenderTarget;
}

class Actor;
class Emitter;
class EmitterScheduler;

class EffectRenderSource {
public:
    LUDORK_CAST_ROOT(EffectRenderSource)

    virtual ~EffectRenderSource() = default;
    virtual void collect(Actor& owner, EmitterScheduler& scheduler) = 0;
    virtual Emitter* drawableEmitter(const Actor& owner) const = 0;
    virtual void draw(Actor& owner, sf::RenderTarget& target,
                      sf::RenderStates states, bool beforeActor) = 0;
    virtual void release() noexcept = 0;
};

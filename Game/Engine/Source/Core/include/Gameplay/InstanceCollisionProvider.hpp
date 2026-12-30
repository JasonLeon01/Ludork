#pragma once

#include <Cast.hpp>
#include <EngineRuntimeApi.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>

#include <optional>

class InstanceCollisionProvider {
public:
    LUDORK_CAST_ROOT(InstanceCollisionProvider)

    virtual ~InstanceCollisionProvider() = default;
    virtual sf::FloatRect getInstanceBounds(int id) const = 0;
    virtual bool isInstanceValid(int id) const = 0;
    virtual bool isInstanceVisible(int id) const = 0;
};

LUDORK_ENGINE_API std::optional<float> spriteInstanceSegmentHit(
    sf::Vector2f start, sf::Vector2f end, sf::FloatRect bounds);

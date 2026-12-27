#pragma once

#include <CoreMinimal.hpp>
#include <SFML/System/Vector2.hpp>
#include <memory>

class Actor;
class InstancedSpriteComponent;

BIND_CLASS(copyable = true)
struct InstancedSpriteHit {
    BIND_PROPERTY()
    std::shared_ptr<Actor> actor;

    BIND_PROPERTY()
    std::shared_ptr<InstancedSpriteComponent> component;

    BIND_PROPERTY()
    int instanceId = 0;

    BIND_PROPERTY()
    sf::Vector2i cell;

    BIND_PROPERTY()
    bool blocking = false;

    BIND_PROPERTY()
    sf::Vector2f point;
};

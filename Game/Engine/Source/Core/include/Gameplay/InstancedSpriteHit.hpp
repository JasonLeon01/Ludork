#pragma once

#include <CoreMinimal.hpp>
#include <EngineRuntimeApi.hpp>
#include <SFML/System/Vector2.hpp>
#include <cstddef>
#include <memory>
#include <optional>

class Actor;
class InstanceCollisionProvider;
class InstancedSpriteComponent;

BIND_CLASS(copyable = true)
struct LUDORK_ENGINE_API InstancedSpriteHit {
    BIND_PROPERTY()
    std::shared_ptr<Actor> actor;

    std::shared_ptr<InstanceCollisionProvider> collision;

    BIND_METHOD(property = "component", setter = "setComponent")
    std::shared_ptr<InstancedSpriteComponent> getComponent() const;
    void setComponent(const std::shared_ptr<InstancedSpriteComponent>& value);

    BIND_PROPERTY()
    int instanceId = 0;

    BIND_PROPERTY()
    sf::Vector2i cell;

    BIND_PROPERTY()
    bool blocking = false;

    BIND_PROPERTY()
    sf::Vector2f point;

    std::optional<std::size_t> instanceIndex() const;

    BIND_METHOD(name = "_isCurrentFor", metadata = false)
    bool isCurrentFor(const Actor& owner) const;
};

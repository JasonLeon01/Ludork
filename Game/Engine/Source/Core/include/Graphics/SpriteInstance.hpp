#pragma once

#include <CoreMinimal.hpp>
#include <EngineRuntimeApi.hpp>

BIND_CLASS(copyable = true, table_init = true)
struct LUDORK_ENGINE_API SpriteInstance {
    BIND_PROPERTY(default = {{0, 0, 0, 0}})
    sf::IntRect textureRect{};

    BIND_PROPERTY(default = {0.0, 0.0})
    sf::Vector2f position{};

    BIND_PROPERTY()
    float rotation = 0.0f;

    BIND_PROPERTY(default = {1.0, 1.0})
    sf::Vector2f scale{1.f, 1.f};

    BIND_PROPERTY(default = {0.0, 0.0})
    sf::Vector2f origin{};

    BIND_PROPERTY(default = {255, 255, 255, 255})
    sf::Color color = sf::Color::White;

    BIND_PROPERTY()
    bool visible = true;

    void validate(const sf::Texture* texture) const;
    sf::Vector2f size(const sf::Texture& texture) const;
    bool operator==(const SpriteInstance&) const = default;
};

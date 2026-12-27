#pragma once

#include <CoreMinimal.hpp>
#include <General/SurfaceProperties.hpp>
#include <Gameplay/Components/InstancedSpriteComponent.hpp>
#include <Runtime/RuntimeData.hpp>

BIND_CLASS(copyable = true, table_init = true, metadata = false)
struct PreviewSprite {
    BIND_PROPERTY()
    std::string layer;
    BIND_PROPERTY()
    std::shared_ptr<sf::Texture> texture;
    BIND_PROPERTY()
    std::shared_ptr<InstancedSpriteComponent> instancedSpriteComp;
    BIND_PROPERTY()
    sf::IntRect rect;
    BIND_PROPERTY()
    sf::Vector2f position;
    BIND_PROPERTY()
    sf::Vector2i mapPosition;
    BIND_PROPERTY()
    sf::Vector2f translation;
    BIND_PROPERTY()
    float rotation = 0.0f;
    BIND_PROPERTY(default = {1.0, 1.0})
    sf::Vector2f scale{1.0f, 1.0f};
    BIND_PROPERTY()
    sf::Vector2f origin;
    BIND_PROPERTY()
    bool visible = true;
    BIND_PROPERTY()
    SurfaceProperties surfaceProperties;
    BIND_PROPERTY()
    std::string material;
    BIND_PROPERTY(default = {})
    RuntimeData::Map materialParameters;
    BIND_PROPERTY()
    int parentIndex = -1;
};

#pragma once

#include <CoreMinimal.hpp>
#include <Gameplay/LightRenderSource.hpp>
#include <Runtime/Components/Component.hpp>

BIND_CLASS(table_init = true, meta(UniqueComponent = true))
class LightComponent : public Component, public LightRenderSource {
public:
    LUDORK_CAST_DERIVED(LightComponent, Component, LightRenderSource)

    BIND_INIT()
    LightComponent() = default;

    BIND_PROPERTY(default = {255, 255, 255, 255})
    sf::Color lightColour = sf::Color::White;

    BIND_PROPERTY()
    float lightRadius = 16.0f;

    BIND_PROPERTY(default = {0.0, 0.0})
    sf::Vector2f lightOffset{0.0f, 0.0f};

    LightRenderSource::Data lightData() const override {
        return {lightColour, lightRadius, lightOffset};
    }
};

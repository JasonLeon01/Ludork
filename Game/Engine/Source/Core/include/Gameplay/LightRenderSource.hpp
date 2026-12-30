#pragma once

#include <Cast.hpp>
#include <SFML/Graphics/Color.hpp>
#include <SFML/System/Vector2.hpp>

class LightRenderSource {
public:
    LUDORK_CAST_ROOT(LightRenderSource)

    struct Data {
        sf::Color colour;
        float radius;
        sf::Vector2f offset;
    };

    virtual ~LightRenderSource() = default;
    virtual Data lightData() const = 0;
};

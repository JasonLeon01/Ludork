#pragma once

#include <Direction.hpp>

#include <CoreMinimal.hpp>

#include <Gameplay/Actor.hpp>

BIND_CLASS(callbacks = true, invalid_vars(defaultRect))
class Character : public Actor {
public:
    BIND_CLASS_PROPERTY(readonly = true)
    static const unsigned int SPRITE_FRAME_COLUMNS;

    BIND_CLASS_PROPERTY(readonly = true)
    static const unsigned int SPRITE_DIRECTION_ROWS;

    LUDORK_CAST_DERIVED(Character, Actor)

    BIND_INIT()
    explicit Character(std::shared_ptr<sf::Texture> texture,
                       std::string tag = "");

    ~Character() override = default;

    BIND_PROPERTY(default = 0,
                  metadata_type = {enum = "Enums.Engine.Direction"})
    int direction = static_cast<int>(Direction::DOWN);

    BIND_PROPERTY()
    bool directionFix = false;

    BIND_PROPERTY()
    bool animateWithoutMoving = false;

    BIND_METHOD(outpins(default = nil), defaults = {nil, false})
    void setSpriteTexture(std::shared_ptr<sf::Texture> texture,
                          bool resetRect = false) override;

    BIND_METHOD(allow_nil = "texture", outpins(default = nil),
                defaults = {nil, false})
    void setTexture(std::shared_ptr<sf::Texture> texture,
                    bool resetRect = false) override;

    BIND_METHOD(outpins(default = nil))
    void setTextureRect(const sf::IntRect& rectangle) override;

    BIND_METHOD(metadata = false, defaults = {nil, nil})
    void setMovementPresentation(
        bool moving,
        const std::optional<sf::Vector2f>& facingVelocity = std::nullopt);

    BIND_METHOD()
    void update(float deltaTime) override;

    BIND_METHOD(defaults = {nil, nil, nil})
    static RuntimeValue GenActor(
        const RuntimeIdentityPtr& actorModel,
        const RuntimeIdentityPtr& texture = nullptr,
        const RuntimeValue& textureRect = {},
        const std::optional<std::string>& tag = std::nullopt);

protected:
    BIND_METHOD(metadata = false)
    void _animate(float deltaTime) override;

    BIND_METHOD(metadata = false)
    virtual void _applyDirection(float x, float y);

private:
    static sf::Vector2i rectSize(const std::shared_ptr<sf::Texture>& texture);

    sf::Vector2i rectSize_;
    int frameX_ = 0;
    int frameY_ = 0;
    float frameTimer_ = 0.0f;
    bool walking_ = false;
};

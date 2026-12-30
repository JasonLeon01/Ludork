#pragma once

#include <EngineRuntimeApi.hpp>
#include <Gameplay/EffectRenderSource.hpp>
#include <Gameplay/InstanceRenderSource.hpp>
#include <Gameplay/LightRenderSource.hpp>
#include <Gameplay/OverlayRenderSource.hpp>

#include <memory>
#include <vector>

class Actor;
class Component;

struct LUDORK_ENGINE_API ActorRenderCapabilities {
    std::shared_ptr<InstanceRenderSource> instances;
    std::shared_ptr<LightRenderSource> light;
    std::vector<std::shared_ptr<EffectRenderSource>> effects;
    std::shared_ptr<OverlayRenderSource> overlay;

    void add(const std::shared_ptr<Component>& component);
    void draw(Actor& owner, sf::RenderTarget& target,
              const sf::RenderStates& states, bool beforeActor) const;
    void release() const noexcept;
};

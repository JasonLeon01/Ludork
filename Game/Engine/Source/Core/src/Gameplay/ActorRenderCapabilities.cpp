#include <Gameplay/ActorRenderCapabilities.hpp>

#include <Cast.hpp>
#include <Runtime/Components/Component.hpp>

#include <utility>

void ActorRenderCapabilities::add(const std::shared_ptr<Component>& component) {
    if (auto source = ludork::Cast<InstanceRenderSource>(component)) {
        instances = std::move(source);
    }
    if (auto source = ludork::Cast<LightRenderSource>(component)) {
        light = std::move(source);
    }
    if (auto source = ludork::Cast<EffectRenderSource>(component)) {
        effects.push_back(std::move(source));
    }
    if (auto source = ludork::Cast<OverlayRenderSource>(component)) {
        overlay = std::move(source);
    }
}

void ActorRenderCapabilities::draw(Actor& owner, sf::RenderTarget& target,
                                   const sf::RenderStates& states,
                                   bool beforeActor) const {
    for (const auto& effect : effects) {
        effect->draw(owner, target, states, beforeActor);
    }
    if (!beforeActor && overlay) {
        overlay->draw(owner, target, states);
    }
}

void ActorRenderCapabilities::release() const noexcept {
    if (instances) {
        instances->release();
    }
    for (const auto& effect : effects) {
        effect->release();
    }
    if (overlay) {
        overlay->release();
    }
}

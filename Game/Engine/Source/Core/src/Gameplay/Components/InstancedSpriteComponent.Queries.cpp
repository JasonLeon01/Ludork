#include "InstancedSpriteComponentImpl.hpp"

#include <EngineState.hpp>
#include <Gameplay/Actor.hpp>
#include <Graphics/InstancedSpriteBatch.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace {

bool validPoint(sf::Vector2f point) {
    return std::isfinite(point.x) && std::isfinite(point.y);
}

template <typename Predicate>
std::vector<int> matchingInstances(const InstancedSpriteComponent& component,
                                   const sf::Transform& transform,
                                   Predicate matches) {
    std::vector<int> result;
    const auto& ids = component.instanceIds();
    for (std::size_t index = 0; index < ids.size(); ++index) {
        const auto bounds = component.instanceBoundsAt(index, transform);
        if (bounds.size.x > 0 && bounds.size.y > 0 && matches(bounds)) {
            result.push_back(ids[index]);
        }
    }
    return result;
}

}  // namespace

sf::Transform InstancedSpriteComponent::Impl::worldTransform() const {
    const auto actor = owner.lock();
    return actor ? actor->getTransform() : sf::Transform::Identity;
}

sf::FloatRect InstancedSpriteComponent::Impl::bounds(
    std::size_t index, const sf::Transform& transform) const {
    const auto& instance = instances.at(index);
    if (!texture || !instance.visible || instance.scale.x == 0 ||
        instance.scale.y == 0) {
        return {};
    }
    return (transform * spriteInstanceTransform(instance))
        .transformRect({{}, instance.size(*texture)});
}

bool InstancedSpriteComponent::isInstanceVisible(int id) const {
    const auto it = impl_->indices.find(id);
    return it != impl_->indices.end() && impl_->instances[it->second].visible;
}

sf::FloatRect InstancedSpriteComponent::getInstanceBounds(int id) const {
    const auto it = impl_->indices.find(id);
    if (it == impl_->indices.end()) {
        throw std::out_of_range("Unknown sprite instance ID: " +
                                std::to_string(id));
    }
    return impl_->bounds(it->second, impl_->worldTransform());
}

std::vector<int> InstancedSpriteComponent::getInstancesAtCell(
    sf::Vector2i cell) const {
    const auto size = static_cast<float>(EngineState::CellSize);
    return getInstancesOverlappingRect(
        {sf::Vector2f(cell) * size, {size, size}});
}

std::vector<int> InstancedSpriteComponent::getInstancesAtPoint(
    sf::Vector2f point) const {
    if (!validPoint(point)) {
        throw std::invalid_argument("Expected a finite sprite query point");
    }
    return matchingInstances(*this, impl_->worldTransform(),
                             [point](const sf::FloatRect& bounds) {
                                 return bounds.contains(point);
                             });
}

std::vector<int> InstancedSpriteComponent::getInstancesOverlappingRect(
    sf::FloatRect rect) const {
    if (!validPoint(rect.position) || !validPoint(rect.size) ||
        rect.size.x < 0 || rect.size.y < 0) {
        throw std::invalid_argument(
            "Expected a finite sprite query rectangle with nonnegative size");
    }
    return matchingInstances(
        *this, impl_->worldTransform(), [rect](const sf::FloatRect& bounds) {
            return rect.findIntersection(bounds).has_value();
        });
}

std::vector<int> InstancedSpriteComponent::getInstancesOverlappingCircle(
    sf::Vector2f center, float radius) const {
    if (!validPoint(center) || !std::isfinite(radius) || radius < 0) {
        throw std::invalid_argument(
            "Expected a finite sprite query circle with nonnegative radius");
    }
    return matchingInstances(
        *this, impl_->worldTransform(),
        [center, radius](const sf::FloatRect& bounds) {
            const auto max = bounds.position + bounds.size;
            const sf::Vector2f point{
                std::clamp(center.x, bounds.position.x, max.x),
                std::clamp(center.y, bounds.position.y, max.y)};
            return (center - point).lengthSquared() <= radius * radius;
        });
}

std::vector<int> InstancedSpriteComponent::getInstancesOverlappingActor(
    const Actor& actor) const {
    return getInstancesOverlappingRect(actor.getGlobalBounds());
}

std::optional<float> spriteInstanceSegmentHit(sf::Vector2f start,
                                              sf::Vector2f end,
                                              sf::FloatRect bounds) {
    if (bounds.size.x <= 0 || bounds.size.y <= 0) {
        return std::nullopt;
    }
    float first = 0.f;
    float last = 1.f;
    const auto clip = [&](float from, float to, float low, float high) {
        if (from == to) {
            return from >= low && from <= high;
        }
        const float a = (low - from) / (to - from);
        const float b = (high - from) / (to - from);
        first = std::max(first, std::min(a, b));
        last = std::min(last, std::max(a, b));
        return first <= last;
    };
    const auto max = bounds.position + bounds.size;
    if (!clip(start.x, end.x, bounds.position.x, max.x) ||
        !clip(start.y, end.y, bounds.position.y, max.y)) {
        return std::nullopt;
    }
    return first;
}

int InstancedSpriteComponent::lineTrace(sf::Vector2f start,
                                        sf::Vector2f end) const {
    if (!validPoint(start) || !validPoint(end)) {
        throw std::invalid_argument("Expected finite sprite trace endpoints");
    }
    int result = 0;
    float closest = 1.f;
    const auto transform = impl_->worldTransform();
    for (std::size_t i = 0; i < impl_->ids.size(); ++i) {
        const auto t =
            spriteInstanceSegmentHit(start, end, impl_->bounds(i, transform));
        if (t && *t <= closest) {
            closest = *t;
            result = impl_->ids[i];
        }
    }
    return result;
}

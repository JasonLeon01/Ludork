#pragma once

#include <Cast.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/Transform.hpp>

#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

class Actor;

class InstanceOccupancyProvider {
public:
    LUDORK_CAST_ROOT(InstanceOccupancyProvider)

    virtual ~InstanceOccupancyProvider() = default;
    virtual void attach(const std::shared_ptr<Actor>& actor) = 0;
    virtual void detach() noexcept = 0;
    virtual const std::vector<int>& instanceIds() const = 0;
    virtual std::optional<std::size_t> instanceIndex(int id) const = 0;
    virtual sf::FloatRect instanceBoundsAt(
        std::size_t index, const sf::Transform& transform) const = 0;
    virtual const std::vector<int>& changedInstanceIds() const = 0;
    virtual bool allInstancesChanged() const = 0;
    virtual void clearInstanceChanges() = 0;
};

#pragma once

#include <Gameplay/Components/InstancedSpriteComponent.hpp>
#include <Graphics/InstancedSpriteBatch.hpp>
#include <Graphics/Materials/MaterialResource.hpp>

#include <cstdint>
#include <span>

struct InstancedSpriteComponent::Impl {
    std::weak_ptr<Actor> owner;
    std::string texturePath;
    std::shared_ptr<sf::Texture> texture;
    std::string material;
    RuntimeData::Map parameters;
    std::vector<SpriteInstance> instances;
    std::vector<int> ids;
    std::unordered_map<int, std::size_t> indices;
    std::int64_t nextId = 1;
    std::int64_t revision = 0;
    std::shared_ptr<InstancedSpriteBatch> batch;
    bool changedAll = true;
    std::vector<int> changedIds;

    void checkCapacity(std::size_t count) const;
    int append(const SpriteInstance& instance);
    void refreshOccupancy();
    void refreshAll();
    bool change(std::size_t index, const SpriteInstance& instance);
    void updateBatch(std::size_t first, std::size_t count);
    sf::FloatRect bounds(std::size_t index,
                         const sf::Transform& transform) const;
    sf::Transform worldTransform() const;
};

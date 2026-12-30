#pragma once

#include <CoreMinimal.hpp>
#include <EngineRuntimeApi.hpp>
#include <Gameplay/InstanceCollisionProvider.hpp>
#include <Gameplay/InstanceOccupancyProvider.hpp>
#include <Gameplay/InstanceRenderSource.hpp>
#include <Graphics/SpriteInstance.hpp>
#include <Runtime/Components/Component.hpp>
#include <Runtime/RuntimeData.hpp>
#include <cstdint>
#include <optional>

class Actor;
class InstancedSpriteBatch;

BIND_CLASS(table_init = true, meta(UniqueComponent = true))
class LUDORK_ENGINE_API InstancedSpriteComponent
    : public Component,
      public InstanceRenderSource,
      public InstanceOccupancyProvider,
      public InstanceCollisionProvider {
public:
    LUDORK_CAST_DERIVED(InstancedSpriteComponent, Component,
                        InstanceRenderSource, InstanceOccupancyProvider,
                        InstanceCollisionProvider)

    BIND_INIT()
    InstancedSpriteComponent();
    InstancedSpriteComponent(const InstancedSpriteComponent& other);
    InstancedSpriteComponent& operator=(const InstancedSpriteComponent& other);
    ~InstancedSpriteComponent() override;

    BIND_METHOD(name = "clonePreset", metadata = false, nonnull_return = true)
    std::shared_ptr<InstancedSpriteComponent> cloneSpritePreset() const;

    BIND_METHOD(property = "texture", setter = "setTexture", default = "",
                meta(PathVars = "/Game/Assets",
                     PathFilter = "*.png *.jpg *.jpeg *.bmp"))
    const std::string& getTexture() const;
    void setTexture(const std::string& value);

    BIND_METHOD(property = "material", setter = "setMaterial", default = "",
                meta(PathRoot = "Data", PathVars = "Data/Materials",
                     PathFilter = "*.json"))
    const std::string& getMaterial() const;
    void setMaterial(const std::string& value);

    BIND_METHOD(property = "materialParameters",
                setter = "setMaterialParameters", default = {})
    RuntimeData::Map getMaterialParameters() const;
    void setMaterialParameters(const RuntimeData::Map& values);

    BIND_METHOD(property = "instances", setter = "setInstances", default = {})
    std::vector<SpriteInstance> getInstances() const;
    void setInstances(const std::vector<SpriteInstance>& values);

    BIND_METHOD(Pure = true)
    int getInstanceCount() const;

    BIND_METHOD(metadata = false)
    std::int64_t getInstanceRevision() const;

    BIND_METHOD(Pure = true)
    std::vector<int> getInstanceIds() const;

    /// Return the ID at a zero-based draw index, or 0.
    BIND_METHOD(metadata = false)
    int getInstanceIdAt(int index) const;

    /// Return the zero-based draw index, or -1 for an unknown ID.
    BIND_METHOD(metadata = false)
    int getInstanceIndex(int id) const;

    /// Move a sprite to a zero-based draw index without changing any ID.
    BIND_METHOD(metadata = false)
    bool moveInstance(int id, int index);

    BIND_METHOD(Pure = true)
    bool isInstanceValid(int id) const override;

    BIND_METHOD(Pure = true)
    SpriteInstance getInstance(int id) const;

    BIND_METHOD()
    int addInstance(const SpriteInstance& instance);

    BIND_METHOD()
    std::vector<int> addInstances(const std::vector<SpriteInstance>& instances);

    BIND_METHOD()
    bool updateInstance(int id, const SpriteInstance& instance);

    BIND_METHOD()
    bool updateInstances(const std::vector<int>& ids,
                         const std::vector<SpriteInstance>& instances);

    BIND_METHOD()
    bool removeInstance(int id);

    BIND_METHOD()
    bool removeInstances(const std::vector<int>& ids);

    BIND_METHOD()
    void clearInstances();

    BIND_METHOD()
    bool setInstancePosition(int id, sf::Vector2f position);

    BIND_METHOD()
    bool setInstanceRotation(int id, float rotation);

    BIND_METHOD()
    bool setInstanceScale(int id, sf::Vector2f scale);

    BIND_METHOD()
    bool setInstanceOrigin(int id, sf::Vector2f origin);

    BIND_METHOD()
    bool setInstanceTextureRect(int id, sf::IntRect rect);

    BIND_METHOD()
    bool setInstanceColor(int id, sf::Color color);

    BIND_METHOD()
    bool setInstanceVisible(int id, bool visible);

    BIND_METHOD(Pure = true)
    bool isInstanceVisible(int id) const override;

    BIND_METHOD(Pure = true)
    sf::FloatRect getInstanceBounds(int id) const override;

    BIND_METHOD(Pure = true)
    std::vector<int> getInstancesAtCell(sf::Vector2i cell) const;

    BIND_METHOD(Pure = true)
    std::vector<int> getInstancesAtPoint(sf::Vector2f point) const;

    BIND_METHOD(Pure = true)
    std::vector<int> getInstancesOverlappingRect(sf::FloatRect rect) const;

    BIND_METHOD(Pure = true)
    std::vector<int> getInstancesOverlappingCircle(sf::Vector2f center,
                                                   float radius) const;

    BIND_METHOD(Pure = true)
    std::vector<int> getInstancesOverlappingActor(const Actor& actor) const;

    BIND_METHOD(Pure = true)
    int lineTrace(sf::Vector2f start, sf::Vector2f end) const;

    std::shared_ptr<Component> clonePreset() const override;
    void release() noexcept override;
    const std::vector<int>& instanceIds() const override;
    std::optional<std::size_t> instanceIndex(int id) const override;
    sf::FloatRect instanceBoundsAt(
        std::size_t index, const sf::Transform& transform) const override;
    const std::vector<int>& changedInstanceIds() const override;
    bool allInstancesChanged() const override;
    void clearInstanceChanges() override;
    std::shared_ptr<InstancedSpriteBatch> drawableBatch() override;

private:
    void markInstancesWritten() const;
    void attach(const std::shared_ptr<Actor>& actor) override;
    void detach() noexcept override;
    template <typename T>
    bool setField(int id, T SpriteInstance::* field, T value);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

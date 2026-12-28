#pragma once

#include <CoreMinimal.hpp>

#include <EngineRuntimeApi.hpp>
#include <Filters/SoundFilter.hpp>
#include <General/SurfaceProperties.hpp>
#include <Gameplay/ActorMapService.hpp>
#include <Gameplay/AutoSoundParams.hpp>
#include <Gameplay/ActorUpdateBatch.hpp>
#include <Runtime/Blueprint/BPBase.hpp>
#include <Runtime/Components/ComponentOwner.hpp>
#include <Runtime/Async/AsyncOperation.hpp>
#include <Gameplay/Components/LightComponent.hpp>
#include <Gameplay/Components/EmitterComponent.hpp>
#include <Gameplay/Components/BillboardComponent.hpp>
#include <Gameplay/Components/InstancedSpriteComponent.hpp>
#include <Gameplay/InstancedSpriteHit.hpp>
#include <Graphics/Materials/MaterialResource.hpp>

#include <SFML/Audio/Sound.hpp>

namespace ludork::engine::actor_impl {
struct ActorImpl;
}

BIND_CLASS(bind_bases = false, runtime_bases = "BPBase,sf::Sprite",
           native_bases = "RuntimeObject,sf::Sprite",
           cast_bases = {"RuntimeObject", "sf::Sprite", "sf::Drawable",
                         "sf::Transformable"},
           callbacks = true)
class LUDORK_ENGINE_API Actor : public ComponentOwner, public sf::Sprite {
public:
    LUDORK_CAST_DERIVED(Actor, ComponentOwner)

    BIND_INIT()
    explicit Actor(std::shared_ptr<sf::Texture> texture = nullptr,
                   std::optional<sf::IntRect> rect = std::nullopt,
                   std::string tag = "");

    ~Actor() override;

    BIND_PROPERTY(meta(BlueprintOnly = true))
    bool scriptMixin = false;

    BIND_PROPERTY(meta(Rely = {source = "scriptMixin", op = "==", value = true},
                       PathVars = "Scripts/Mixins", PathRoot = "Project",
                       PathFilter = "*.lua", BlueprintOnly = true))
    std::string scriptPath = "";

    BIND_PROPERTY()
    std::string tag = "";

    BIND_PROPERTY()
    float switchInterval = 0.2f;

    BIND_PROPERTY()
    bool animatable = false;

    BIND_METHOD(property = "visible", setter = "setOwnVisible", default = true)
    bool getOwnVisible() const;

    void setOwnVisible(bool value);

    BIND_METHOD(property = "surfaceProperties", type = "SurfaceProperties",
                setter = "setSurfaceProperties", retain = true,
                default = {hue = 0.0, opacity = 1.0, lightBlock = 0.0,
                           lightingWeight = 1.0})
    std::shared_ptr<SurfaceProperties> getSurfaceProperties() const;

    void setSurfaceProperties(const SurfaceProperties& value);

    BIND_METHOD(property = "material", setter = "setMaterial", default = "",
                meta(PathRoot = "Data", PathVars = "Data/Materials",
                     PathFilter = "*.json"))
    const std::string& materialReference() const;

    BIND_METHOD(property = "materialParameters",
                setter = "setMaterialParameters", default = {})
    RuntimeData::Map getMaterialParameters() const;

    void setMaterialParameters(const RuntimeData::Map& parameters);

    BIND_PROPERTY()
    bool collisionEnabled = false;

    BIND_METHOD(Pure = true)
    virtual bool getCollisionEnabled() const;

    BIND_METHOD(outpins(default = nil))
    virtual void setCollisionEnabled(bool enabled);

    BIND_METHOD(Pure = true)
    virtual bool isDestroyed() const;

    BIND_METHOD()
    virtual void markDestroyed(bool destroyed);

    BIND_METHOD()
    virtual void update(float deltaTime);

    BIND_METHOD()
    virtual void lateUpdate(float deltaTime);

    BIND_METHOD()
    virtual void fixedUpdate(float fixedDelta);

    BIND_METHOD(Pure = true, returns = "pos")
    virtual sf::Vector2f getPosition() const;

    BIND_METHOD(Pure = true, returns = "pos")
    virtual sf::Vector2f getRelativePosition() const;

    BIND_METHOD(Pure = true, returns = "pos")
    virtual sf::Vector2f getMapPosition() const;

    BIND_METHOD(Pure = true, returns = "cell")
    sf::Vector2i getMapCell() const;

    BIND_METHOD(Pure = true, defaults = {nil}, returns = "cells")
    virtual std::vector<sf::Vector2i> getOccupiedMapCells(
        const std::optional<sf::Vector2f>& worldPosition = std::nullopt) const;

    BIND_METHOD(Pure = true, returns = "cells")
    virtual std::vector<sf::Vector2i> getOccupiedMapCellsAtMapPosition(
        const sf::Vector2i& mapPosition) const;

    BIND_METHOD(Pure = true, returns = "pos")
    virtual sf::Vector2f getRelativeMapPosition() const;

    BIND_METHOD(Pure = true)
    virtual sf::FloatRect getLocalBounds() const;

    BIND_METHOD(Pure = true)
    virtual sf::FloatRect getGlobalBounds() const;

    BIND_METHOD(outpins(default = nil))
    virtual void setPosition(const sf::Vector2f& position);

    BIND_METHOD(outpins(default = nil))
    virtual void setRelativePosition(const sf::Vector2f& position);

    BIND_METHOD(outpins(default = nil))
    virtual void setMapPosition(const sf::Vector2f& position);

    BIND_METHOD(outpins(default = nil))
    virtual void setRelativeMapPosition(const sf::Vector2f& position);

    BIND_METHOD(outpins(default = nil))
    virtual void move(const sf::Vector2f& offset);

    BIND_METHOD(Pure = true, returns = "angle")
    virtual sf::Angle getRotation() const;

    BIND_METHOD(Pure = true, returns = "angle")
    virtual sf::Angle getRelativeRotation() const;

    BIND_METHOD(outpins(default = nil))
    virtual void setRotation(sf::Angle angle);

    BIND_METHOD(name = "setRotation", metadata = false)
    void setRotationDegrees(float angle);

    BIND_METHOD(outpins(default = nil))
    virtual void rotate(sf::Angle angle);

    BIND_METHOD(name = "rotate", metadata = false)
    void rotateDegrees(float angle);

    BIND_METHOD(outpins(default = nil))
    virtual void setRelativeRotation(sf::Angle angle);

    BIND_METHOD(name = "setRelativeRotation", metadata = false)
    void setRelativeRotationDegrees(float angle);

    BIND_METHOD(Pure = true, returns = "scale")
    virtual sf::Vector2f getScale() const;

    BIND_METHOD(Pure = true, returns = "scale")
    virtual sf::Vector2f getRelativeScale() const;

    BIND_METHOD(outpins(default = nil))
    virtual void setScale(const sf::Vector2f& factors);

    BIND_METHOD(outpins(default = nil))
    virtual void scale(const sf::Vector2f& factor);

    BIND_METHOD(outpins(default = nil))
    virtual void setRelativeScale(const sf::Vector2f& scale);

    BIND_METHOD(Pure = true, returns = "origin")
    virtual sf::Vector2f getOrigin() const;

    BIND_METHOD(outpins(default = nil))
    virtual void setOrigin(const sf::Vector2f& origin);

    BIND_METHOD(Pure = true, returns = "translation")
    virtual sf::Vector2f getTranslation() const;

    BIND_METHOD(outpins(default = nil))
    virtual void setTranslation(const sf::Vector2f& translation);

    BIND_METHOD(outpins(default = nil))
    virtual void setAlignment(const sf::Vector2f& alignment);

    BIND_METHOD(Pure = true, returns = "map_")
    virtual std::shared_ptr<ActorMapService> getMap() const;

    BIND_METHOD(outpins(default = nil))
    virtual void setMap(const std::shared_ptr<ActorMapService>& inMap);

    BIND_METHOD(Pure = true)
    virtual std::shared_ptr<Actor> getParent() const;

    BIND_METHOD(allow_nil = "parent")
    virtual void setParent(const std::shared_ptr<Actor>& parent);

    BIND_METHOD(Pure = true)
    virtual const std::vector<std::shared_ptr<Actor>>& getChildren() const;

    BIND_METHOD(metadata = false)
    std::vector<std::shared_ptr<Actor>> collectTree();

    BIND_METHOD(outpins(default = nil))
    virtual void addChild(const std::shared_ptr<Actor>& child);

    BIND_METHOD()
    virtual void removeChild(const std::shared_ptr<Actor>& child);

    BIND_METHOD(Pure = true, returns = "visible")
    virtual bool getVisible() const;

    /// Check this Actor and each ancestor, including their map layers.
    /// An Actor's own visibility flag does not pause updates. Hiding its
    /// map layer suspends map updates as well as drawing and interaction.
    BIND_METHOD(Pure = true)
    bool isVisibleInHierarchy() const;

    BIND_METHOD(metadata = false)
    bool isLayerHierarchyVisible() const;

    BIND_METHOD(outpins(default = nil), defaults = {nil, true})
    virtual void setVisible(bool visible, bool applyToChildren = true);

    BIND_METHOD(Pure = true, returns = "animatable")
    virtual bool getAnimatable() const;

    BIND_METHOD(outpins(default = nil), defaults = {nil, true})
    virtual void setAnimatable(bool animate, bool applyToChildren = true);

    BIND_METHOD(Pure = true, returns = "texture")
    virtual std::shared_ptr<sf::Texture> getSpriteTexture() const;

    BIND_METHOD(Pure = true, returns = "texture")
    virtual std::shared_ptr<sf::Texture> getTexture() const;

    BIND_METHOD(outpins(default = nil), defaults = {nil, false})
    virtual void setSpriteTexture(std::shared_ptr<sf::Texture> texture,
                                  bool resetRect = false);

    BIND_METHOD(allow_nil = "texture", outpins(default = nil),
                defaults = {nil, false})
    virtual void setTexture(std::shared_ptr<sf::Texture> texture,
                            bool resetRect = false);

    BIND_METHOD()
    virtual void setTextureRect(const sf::IntRect& rectangle);

    BIND_METHOD(Pure = true)
    sf::IntRect getTextureRect() const;

    BIND_METHOD(Pure = true, returns = "material")
    virtual const std::string& getMaterial() const;

    BIND_METHOD(metadata = false)
    sf::FloatRect getMaterialBounds() const;

    BIND_METHOD(outpins(default = nil),
                meta(PathRoot = {material = "Data"},
                     PathVars = {material = "Data/Materials"},
                     PathFilter = {material = "*.json"}))
    virtual void setMaterial(const std::string& material);

    BIND_METHOD(Pure = true)
    RuntimeData getMaterialParameter(const std::string& id) const;

    BIND_METHOD()
    void setMaterialParameter(const std::string& id, const RuntimeData& value);

    BIND_METHOD()
    void resetMaterialParameter(const std::string& id);

    std::shared_ptr<const ludork::engine::materials::MaterialResource>
    getMaterialResource() const;

    BIND_METHOD(Pure = true)
    virtual const std::string& getMapTag() const;

    BIND_METHOD()
    virtual void setMapTag(const std::string& value);

    BIND_METHOD()
    virtual void ensureMapTag();

    BIND_METHOD(metadata = false)
    virtual void syncMapCache() const;

    BIND_PROPERTY()
    bool tickable = false;

    BIND_PROPERTY()
    float speed = 64.0f;

    BIND_PROPERTY(meta(PathVars = "/Game/Assets/Sounds"))
    std::string autoSound = "";

    BIND_PROPERTY(meta(Rely = {source = "autoSound", op = "!=", value = ""}))
    float autoSoundInterval = 0.0f;

    BIND_METHOD(property = "autoSoundParams", type = "AutoSoundParams",
                setter = "setAutoSoundParams",
                default = {volume = 100.0, minDistance = 64.0,
                           attenuation = 1.0, loop = false, maxDistance = 0.0},
                meta(Rely = {source = "autoSound", op = "!=", value = ""}))
    std::shared_ptr<AutoSoundParams> getAutoSoundParams() const;

    void setAutoSoundParams(const AutoSoundParams& params);

    BIND_PROPERTY(meta(PathVars = "/Game/Assets/Characters"))
    std::string texturePath = "";

    BIND_PROPERTY(default = {{0, 0, 32, 32}},
                  meta(RectRangeVars = "texturePath"))
    sf::IntRect defaultRect{{0, 0}, {32, 32}};

    BIND_PROPERTY(default = {0.0, 0.0})
    sf::Vector2f defaultTranslation{0.0f, 0.0f};

    BIND_PROPERTY()
    float defaultRotation = 0.0f;

    BIND_PROPERTY(default = {1.0, 1.0})
    sf::Vector2f defaultScale{1.0f, 1.0f};

    BIND_PROPERTY(default = {0.0, 0.0})
    sf::Vector2f defaultOrigin{0.0f, 0.0f};

    /// Read-only ordered snapshot. Its entries reference this Actor's live
    /// components.
    BIND_METHOD(property = "components", type = "std::vector<Component>",
                readonly = true, metadata = false)
    const std::vector<std::shared_ptr<Component>>& getComponents();

    /// Find an attached component by exact name, or return nil.
    BIND_METHOD(Pure = true, returns = "component")
    std::shared_ptr<Component> findComponentByName(const std::string& name);

    BIND_METHOD(metadata = false)
    const std::shared_ptr<LightComponent>& getLightComponent();

    /// Get the Actor's unique instanced sprite component, or nil if absent.
    BIND_METHOD(Pure = true, returns = "component")
    const std::shared_ptr<InstancedSpriteComponent>&
    getInstancedSpriteComponent();
    const std::shared_ptr<InstancedSpriteComponent>&
    getInstancedSpriteComponent() const;
    bool isInstanceOnly() const;

    const std::vector<std::shared_ptr<EmitterComponent>>& getEmitterComponents()
        const;

    BIND_METHOD(metadata = false)
    void drawEmitter(sf::RenderTarget& target, sf::RenderStates states,
                     bool beforeActor);

    void collectEmitter(EmitterScheduler& scheduler);
    void releaseEmitter() noexcept;
    void releaseRenderResources(
        const ActorMapService* source = nullptr) noexcept;

    const std::shared_ptr<BillboardComponent>& getBillboardComponent() const;

    BIND_METHOD(metadata = false)
    void drawBillboard(sf::RenderTarget& target, sf::RenderStates states);

    void updateBillboard(float deltaTime, bool presentationVisible,
                         bool inRange);
    void releaseBillboard() noexcept;

    BIND_METHOD(metadata = false)
    void normaliseAutoSoundParams();

    BIND_REGISTER_EVENT()
    BIND_METHOD()
    virtual void onCreate();

    BIND_REGISTER_EVENT()
    BIND_METHOD()
    virtual void onTick(float deltaTime);

    BIND_REGISTER_EVENT()
    BIND_METHOD()
    virtual void onLateTick(float deltaTime);

    BIND_REGISTER_EVENT()
    BIND_METHOD()
    virtual void onFixedTick(float fixedDelta);

    BIND_REGISTER_EVENT()
    BIND_METHOD()
    virtual void onDestroy();

    BIND_REGISTER_EVENT()
    BIND_METHOD()
    virtual void onWorldSleep();

    BIND_REGISTER_EVENT()
    BIND_METHOD()
    virtual void onWorldWake(float elapsedSeconds);

    BIND_REGISTER_EVENT()
    BIND_METHOD()
    virtual void onCollision(const std::vector<Actor*>& other);

    BIND_REGISTER_EVENT()
    BIND_METHOD()
    virtual void onOverlap(const std::vector<Actor*>& other);

    BIND_REGISTER_EVENT()
    BIND_METHOD()
    virtual void onInstanceCollision(
        Actor& other, const std::vector<InstancedSpriteHit>& hits);

    BIND_REGISTER_EVENT()
    BIND_METHOD()
    virtual void onInstanceOverlap(Actor& other,
                                   const std::vector<InstancedSpriteHit>& hits);

    BIND_METHOD(outpins(default = nil))
    virtual void destroy();

    BIND_METHOD(Pure = true, returns = "tickable")
    bool getTickable() const;

    BIND_METHOD(outpins(default = nil), defaults = {nil, true})
    void setTickable(bool tickable, bool applyToChildren = true);

    BIND_METHOD(Pure = true, returns = "intersects")
    bool intersects(const Actor& other) const;

    BIND_METHOD(metadata = false)
    void cancelAsyncOperations();

    BIND_METHOD(metadata = false)
    void trackAsyncOperation(const std::shared_ptr<AsyncOperation>& operation);

    BIND_METHOD(defaults = {nil, nil})
    static void BlueprintEvent(
        const RuntimeIdentityPtr& object, const RuntimeIdentityPtr& objectType,
        const std::string& eventName,
        const RuntimeIdentityPtr& keywordArguments = nullptr,
        const RuntimeIdentityPtr& onComplete = nullptr);

    BIND_METHOD()
    static bool HasBlueprintEvent(const RuntimeIdentityPtr& object,
                                  const std::string& eventName);

    BIND_METHOD()
    static bool IsBlueprintEventEmpty(const RuntimeIdentityPtr& object,
                                      const std::string& eventName);

    BIND_METHOD(defaults = {nil, nil, nil})
    static RuntimeValue GenActor(
        const RuntimeIdentityPtr& actorModel,
        const RuntimeIdentityPtr& texture = nullptr,
        const RuntimeValue& textureRect = {},
        const std::optional<std::string>& tag = std::nullopt);

    BIND_METHOD(metadata = false)
    void refreshDescendantCache();

    const std::unordered_set<Actor*>& getDescendantActors() const;

protected:
    BIND_METHOD(metadata = false)
    virtual void _updatePositionFromParent();

    BIND_METHOD(metadata = false)
    virtual void _updateRotationFromParent();

    BIND_METHOD(metadata = false)
    virtual void _updateScaleFromParent();

    BIND_METHOD(metadata = false)
    virtual void _animate(float deltaTime);

    float autoSoundListenerDistance() const;
    void updateAutoSound(float deltaTime);
    void playAutoSound();
    void stopAutoSound();
    void applyAutoSoundParams();
    SoundFilter buildAutoSoundFilter() const;

    // A Character may replace the full texture rectangle with its frame
    // rectangle in the same operation. Only expose the final size.
    template <typename Update>
    void applyTextureChange(Update&& update) {
        if (changingTexture_) {
            update();
            return;
        }
        const sf::Vector2i previousSize = sf::Sprite::getTextureRect().size;
        {
            struct Reset {
                bool& flag;
                ~Reset() {
                    flag = false;
                }
            } reset{changingTexture_};
            changingTexture_ = true;
            update();
        }
        if (previousSize != sf::Sprite::getTextureRect().size) {
            notifyVisualChange();
        }
    }

private:
    friend class ActorUpdateBatch;
    void onComponentsInitialized() override;
    bool hierarchyEnabled(bool checkActorVisibility) const;
    void notifyVisualChange(bool wasMapped = false);

    class ImplHandle {
    public:
        ImplHandle();
        ~ImplHandle();
        ImplHandle(const ImplHandle& other);
        ImplHandle& operator=(const ImplHandle& other);
        ImplHandle(ImplHandle&& other) noexcept;
        ImplHandle& operator=(ImplHandle&& other) noexcept;

        ludork::engine::actor_impl::ActorImpl& get() noexcept;
        const ludork::engine::actor_impl::ActorImpl& get() const noexcept;

    private:
        std::unique_ptr<ludork::engine::actor_impl::ActorImpl> state_;
    };

    static const sf::Texture& textureOrBlank(
        const std::shared_ptr<sf::Texture>& texture);

    void ensureMaterialLoaded() const;
    std::shared_ptr<SurfaceProperties> surfaceProperties_ =
        std::make_shared<SurfaceProperties>();
    std::string material_;
    RuntimeData::Map materialParameters_;

    std::weak_ptr<ActorMapService> map_;
    void refreshInstanceOccupancy();
    std::shared_ptr<InstancedSpriteComponent> instancedSpriteComp_;
    std::shared_ptr<LightComponent> lightComp_;
    std::vector<std::shared_ptr<EmitterComponent>> emitters_;
    std::shared_ptr<BillboardComponent> billboardComp_;
    std::unordered_set<Actor*> descendantActors_;
    std::weak_ptr<Actor> parent_;
    std::vector<std::shared_ptr<Actor>> children_;
    sf::Vector2f translation_;
    sf::Vector2f relativePosition_;
    sf::Angle relativeRotation_;
    sf::Vector2f relativeScale_{1.0f, 1.0f};
    std::shared_ptr<sf::Texture> texture_;
    std::shared_ptr<sf::Texture> spriteTexture_;
    std::string mapTag_;
    bool visible_ = true;
    bool destroyed_ = false;
    bool changingTexture_ = false;

    ImplHandle impl_;
};

LUDORK_ENGINE_API void shutdownActorResources() noexcept;

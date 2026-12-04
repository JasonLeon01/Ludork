#pragma once

#include <CoreMinimal.hpp>

#include <EngineRuntimeApi.hpp>

class ControlBase;
class Canvas;
class FunctionalBase;

class RuntimeCallbackReleasable {
public:
    virtual ~RuntimeCallbackReleasable() = 0;
    virtual void releaseRuntimeCallbacks() noexcept = 0;
};

inline RuntimeCallbackReleasable::~RuntimeCallbackReleasable() = default;

class RuntimeCallbackRegistry;

class ControlBaseSharedOwner
    : public std::enable_shared_from_this<ControlBase> {
protected:
    ControlBaseSharedOwner() = default;
    ControlBaseSharedOwner(const ControlBaseSharedOwner&) = default;
    ControlBaseSharedOwner& operator=(const ControlBaseSharedOwner&) = default;
    ~ControlBaseSharedOwner() = default;
};

BIND_CLASS(callbacks = true)
class LUDORK_ENGINE_API ControlBase : public sf::Drawable,
                                      public sf::Transformable,
                                      public ControlBaseSharedOwner,
                                      public RuntimeCallbackReleasable {
public:
    LUDORK_CAST_ROOT(ControlBase)

    BIND_INIT()
    ControlBase();
    virtual ~ControlBase();

    BIND_METHOD(Pure = true)
    bool getVisible() const;

    BIND_METHOD(callback = false)
    virtual void setVisible(bool visible);

    BIND_METHOD(Pure = true)
    const std::string& getName() const;

    BIND_METHOD()
    void setName(const std::string& name);

    BIND_METHOD(Pure = true)
    std::shared_ptr<ControlBase> getParent() const;

    BIND_METHOD()
    void setParent(const std::shared_ptr<ControlBase>& parent);

    BIND_METHOD(Pure = true)
    virtual std::vector<std::shared_ptr<ControlBase>> getChildren() const;

    BIND_METHOD(Pure = true)
    virtual sf::Vector2f getSize() const;

    BIND_METHOD(Pure = true)
    virtual sf::FloatRect getLocalBounds() const;

    BIND_METHOD(Pure = true)
    virtual sf::FloatRect getAbsoluteBounds() const;

    /// Transform a local layout rectangle to screen coordinates, including
    /// presentation transforms, display scale and ancestor scrolling.
    BIND_METHOD(metadata = false)
    sf::FloatRect localToScreenRect(const sf::FloatRect& bounds) const;

    BIND_METHOD(Pure = true)
    virtual sf::FloatRect getContentBounds() const;

    sf::FloatRect getAbsoluteInteractionBounds() const;

    sf::FloatRect clipAbsoluteInteractionBounds(
        const sf::FloatRect& bounds) const;

    BIND_METHOD(Pure = true)
    virtual sf::RenderStates getRenderStates() const;

    BIND_METHOD()
    void setPosition(const sf::Vector2f& position);

    BIND_METHOD(Pure = true)
    sf::Vector2f getPosition() const;

    BIND_METHOD()
    void move(const sf::Vector2f& offset);

    BIND_METHOD(Pure = true)
    sf::Angle getRotation() const;

    BIND_METHOD()
    void setRotation(sf::Angle angle);

    BIND_METHOD(name = "setRotation", metadata = false)
    void setRotationDegrees(float angle);

    BIND_METHOD()
    void rotate(sf::Angle angle);

    BIND_METHOD(name = "rotate", metadata = false)
    void rotateDegrees(float angle);

    BIND_METHOD(Pure = true)
    sf::Vector2f getScale() const;

    BIND_METHOD()
    void setScale(const sf::Vector2f& scale);

    BIND_METHOD()
    void scale(const sf::Vector2f& factor);

    BIND_METHOD(Pure = true)
    virtual sf::Vector2f getOrigin() const;

    BIND_METHOD()
    virtual void setOrigin(const sf::Vector2f& origin);

    BIND_METHOD(Pure = true)
    sf::Transform getTransform() const;

    BIND_METHOD(Pure = true)
    sf::Transform getInverseTransform() const;

    sf::Transform renderTransform() const;

    sf::Transform screenRenderTransform() const;

    void setPresentationTransform(const sf::Vector2f& translation,
                                  float rotation, const sf::Vector2f& scale,
                                  const sf::Vector2f& pivot);

    void resetPresentationTransform();

    void setPresentationColour(const void* source, const sf::Color& colour);

    void clearPresentationColour(const void* source);

    void setPresentationUpdater(std::function<void(float)> updater);

    void setPresentationRelease(std::function<void()> release);

    void updatePresentationAnimations(float deltaTime);

    virtual void refreshDisplayScale();

    void releaseRuntimeCallbacks() noexcept override;

    void invalidateInteraction();

    void adoptRuntimeCallbackRegistry(
        const std::shared_ptr<RuntimeCallbackRegistry>& registry);

    static void activateRuntimeCallbackRegistry(
        const std::shared_ptr<RuntimeCallbackRegistry>& registry) noexcept;

    static void deactivateRuntimeCallbackRegistry(
        const std::shared_ptr<RuntimeCallbackRegistry>& registry) noexcept;

    static void resetActiveRuntimeCallbackRegistry() noexcept;

protected:
    BIND_METHOD(callback = false, metadata = false)
    virtual sf::Transform _getScreenTransform() const;

    BIND_METHOD(callback = false, metadata = false)
    virtual void _applyRenderStates(sf::RenderStates& states) const;

    BIND_METHOD(callback = false, metadata = false)
    virtual sf::Transform _getRenderTransform() const;

    BIND_METHOD(callback = false, metadata = false)
    virtual sf::Transform _getScreenRenderTransform() const;

    virtual sf::FloatRect _clipChildInteractionBounds(
        const ControlBase& child, const sf::FloatRect& bounds) const;

    virtual bool _ignoresAncestorInteractionClip() const;

    virtual sf::FloatRect getPresentationBounds() const;

    virtual void _refreshPresentationColour();

    const sf::Color& presentationColour() const;

    sf::Color modulatePresentationColour(const sf::Color& colour) const;

    BIND_METHOD()
    virtual void draw(sf::RenderTarget& target,
                      sf::RenderStates states) const override;

private:
    friend class Canvas;
    friend class FunctionalBase;

    static void resetFunctionalInteractions(ControlBase& control);

    virtual bool _hasOverlay() const;
    virtual void _drawOverlay(sf::RenderTarget& target,
                              sf::RenderStates states) const;

    bool visible_ = true;
    std::string name_;
    std::weak_ptr<ControlBase> parent_;
    std::weak_ptr<RuntimeCallbackRegistry> runtimeCallbackRegistry_;
    sf::Vector2f presentationTranslation_{0.0f, 0.0f};
    float presentationRotation_ = 0.0f;
    sf::Vector2f presentationScale_{1.0f, 1.0f};
    sf::Vector2f presentationPivot_{0.5f, 0.5f};
    std::unordered_map<const void*, sf::Color> presentationColours_;
    sf::Color presentationColour_ = sf::Color::White;
    std::function<void(float)> presentationUpdater_;
    std::function<void()> presentationRelease_;

    static std::weak_ptr<RuntimeCallbackRegistry>
        activeRuntimeCallbackRegistry_;

    sf::Transform presentationTransform() const;
};

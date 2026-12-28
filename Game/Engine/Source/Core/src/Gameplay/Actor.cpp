#include <Gameplay/Actor.hpp>
#include <Filters/SoundFilter.hpp>
#include <Gameplay/ActorMapService.hpp>
#include <Gameplay/AutoSoundParams.hpp>
#include <Utils/EventBus.hpp>

#include "Actor/ActorImpl.hpp"
#include "Actor/AudioImpl.hpp"
#include "Actor/SpatialImpl.hpp"
#include "Actor/VisualImpl.hpp"
#include <CoreShared/SpriteVisuals.hpp>

#include <Runtime/Blueprint/BPBase.hpp>
#include <EngineState.hpp>
#include <Runtime/RuntimeObject.hpp>
#include <Runtime/RuntimeReflection.hpp>
#include <Runtime/RuntimeReference.hpp>
#include <Runtime/RuntimeValue.hpp>

#include <algorithm>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

namespace {

RuntimeValue optionalStringValue(const std::optional<std::string>& value) {
    return value.has_value() ? RuntimeValue(*value) : RuntimeValue();
}

}  // namespace

Actor::ImplHandle::ImplHandle()
    : state_(std::make_unique<ludork::engine::actor_impl::ActorImpl>()) {}

Actor::ImplHandle::~ImplHandle() = default;

Actor::ImplHandle::ImplHandle(const ImplHandle& other)
    : state_(std::make_unique<ludork::engine::actor_impl::ActorImpl>(
          other.get())) {}

Actor::ImplHandle& Actor::ImplHandle::operator=(const ImplHandle& other) {
    if (this != &other) {
        state_ = std::make_unique<ludork::engine::actor_impl::ActorImpl>(
            other.get());
    }
    return *this;
}

Actor::ImplHandle::ImplHandle(ImplHandle&& other) noexcept = default;

Actor::ImplHandle& Actor::ImplHandle::operator=(ImplHandle&& other) noexcept =
    default;

ludork::engine::actor_impl::ActorImpl& Actor::ImplHandle::get() noexcept {
    return *state_;
}

const ludork::engine::actor_impl::ActorImpl& Actor::ImplHandle::get()
    const noexcept {
    return *state_;
}

Actor::Actor(std::shared_ptr<sf::Texture> texture,
             std::optional<sf::IntRect> rect, std::string actorTag)
    : sf::Sprite(textureOrBlank(texture)),
      tag(actorTag),
      texture_(std::move(texture)),
      spriteTexture_(texture_),
      mapTag_(actorTag) {
    if (rect.has_value()) {
        sf::Sprite::setTextureRect(*rect);
    }
    ensureMaterialLoaded();
    syncMapCache();
}

bool Actor::getCollisionEnabled() const {
    return collisionEnabled;
}

void Actor::setCollisionEnabled(bool enabled) {
    collisionEnabled = enabled;
}

bool Actor::isDestroyed() const {
    return destroyed_;
}

Actor::~Actor() {
    if (instancedSpriteComp_) {
        instancedSpriteComp_->detach();
    }
    cancelAsyncOperations();
    releaseEmitter();
    releaseBillboard();
}

void Actor::markDestroyed(bool destroyed) {
    const bool changed = destroyed_ != destroyed;
    destroyed_ = destroyed;
    if (destroyed_) {
        cancelAsyncOperations();
        releaseRenderResources();
    }
    if (changed) {
        notifyVisualChange();
    }
}

void Actor::notifyVisualChange(bool wasMapped) {
    if (!wasMapped && map_.expired()) {
        return;
    }
    auto owner = runtimeOwner();
    if (!owner) {
        owner = weak_from_this().lock();
    }
    if (owner) {
        static const std::string event = "ActorVisualChanged";
        publishEvent(event, RuntimeValue(std::move(owner)));
    }
}

const std::shared_ptr<InstancedSpriteComponent>&
Actor::getInstancedSpriteComponent() {
    initializeComponents();
    return instancedSpriteComp_;
}

const std::shared_ptr<InstancedSpriteComponent>&
Actor::getInstancedSpriteComponent() const {
    return instancedSpriteComp_;
}

bool Actor::isInstanceOnly() const {
    return instancedSpriteComp_ && !spriteTexture_;
}

void Actor::refreshInstanceOccupancy() {
    if (instancedSpriteComp_) {
        if (const auto map = getMap()) {
            map->updateActorOccupancy(*this);
        }
    }
}

void Actor::onComponentsInitialized() {
    for (const auto& component : components()) {
        if (auto light = ludork::Cast<LightComponent>(component)) {
            lightComp_ = std::move(light);
        } else if (auto emitter = ludork::Cast<EmitterComponent>(component)) {
            emitters_.push_back(std::move(emitter));
        } else if (auto billboard =
                       ludork::Cast<BillboardComponent>(component)) {
            billboardComp_ = std::move(billboard);
        } else if (auto instances =
                       ludork::Cast<InstancedSpriteComponent>(component)) {
            instances->attach(std::shared_ptr<Actor>(runtimeOwner(), this));
            instancedSpriteComp_ = std::move(instances);
        }
    }
    refreshInstanceOccupancy();
}

const std::vector<std::shared_ptr<Component>>& Actor::getComponents() {
    initializeComponents();
    return components();
}

std::shared_ptr<Component> Actor::findComponentByName(const std::string& name) {
    const auto& entries = getComponents();
    const auto found = std::find_if(entries.begin(), entries.end(),
                                    [&name](const auto& component) {
                                        return component->getName() == name;
                                    });
    return found == entries.end() ? nullptr : *found;
}

const std::shared_ptr<LightComponent>& Actor::getLightComponent() {
    initializeComponents();
    return lightComp_;
}

const std::vector<std::shared_ptr<EmitterComponent>>&
Actor::getEmitterComponents() const {
    return emitters_;
}

void Actor::drawEmitter(sf::RenderTarget& target, sf::RenderStates states,
                        bool beforeActor) {
    for (const auto& component : emitters_) {
        component->draw(*this, target, states, beforeActor);
    }
}

void Actor::collectEmitter(EmitterScheduler& scheduler) {
    for (const auto& component : emitters_) {
        component->collect(*this, scheduler);
    }
}

void Actor::releaseEmitter() noexcept {
    for (const auto& component : emitters_) {
        component->release();
    }
}

void Actor::releaseRenderResources(const ActorMapService* source) noexcept {
    if (source) {
        const auto current = map_.lock();
        if (current && current.get() != source) {
            return;
        }
    }
    if (instancedSpriteComp_) {
        instancedSpriteComp_->release();
    }
    releaseEmitter();
    releaseBillboard();
}

const std::shared_ptr<BillboardComponent>& Actor::getBillboardComponent()
    const {
    return billboardComp_;
}

void Actor::updateBillboard(float deltaTime, bool presentationVisible,
                            bool inRange) {
    if (billboardComp_ != nullptr) {
        billboardComp_->update(*this, deltaTime, presentationVisible, inRange);
    }
}

void Actor::drawBillboard(sf::RenderTarget& target, sf::RenderStates states) {
    if (billboardComp_ != nullptr) {
        billboardComp_->draw(*this, target, states);
    }
}

void Actor::releaseBillboard() noexcept {
    if (billboardComp_ != nullptr) {
        billboardComp_->release();
    }
}

void Actor::lateUpdate(float deltaTime) {
    static_cast<void>(deltaTime);
}

const std::string& Actor::getMapTag() const {
    return mapTag_;
}

void Actor::setMapTag(const std::string& value) {
    mapTag_ = value;
}

void Actor::ensureMapTag() {
    bool generatedClass = false;
    const std::shared_ptr<RuntimeObject> self = weak_from_this().lock();
    if (self != nullptr) {
        const RuntimeValue type =
            runtimeReflection().typeOf(RuntimeValue(self));
        const RuntimeValue value = runtimeReflection().get(
            ludork::runtime::reference::intern(type), "_GENERATED_CLASS");
        const bool* flag = value.getIf<bool>();
        generatedClass = flag != nullptr && *flag;
    }
    if (mapTag_.empty() && !generatedClass) {
        mapTag_ = tag;
    }
}

void Actor::update(float deltaTime) {
    ensureMaterialLoaded();
    if (animatable) {
        _animate(deltaTime);
    }
    updateAutoSound(deltaTime);
}

void Actor::onCreate() {}

void Actor::onTick(float deltaTime) {
    static_cast<void>(deltaTime);
}

void Actor::onLateTick(float deltaTime) {
    static_cast<void>(deltaTime);
}

void Actor::onFixedTick(float fixedDelta) {
    static_cast<void>(fixedDelta);
}

void Actor::onDestroy() {}

void Actor::onWorldSleep() {}

void Actor::onWorldWake(float elapsedSeconds) {
    static_cast<void>(elapsedSeconds);
}

void Actor::onCollision(const std::vector<Actor*>& other) {
    static_cast<void>(other);
}

void Actor::onOverlap(const std::vector<Actor*>& other) {
    static_cast<void>(other);
}

void Actor::onInstanceCollision(Actor&,
                                const std::vector<InstancedSpriteHit>&) {}

void Actor::onInstanceOverlap(Actor&, const std::vector<InstancedSpriteHit>&) {}

void Actor::destroy() {
    if (isDestroyed()) {
        return;
    }
    BPBase::BlueprintEventNative(*this, "onDestroy");
    markDestroyed(true);
    stopAutoSound();
    const std::vector<std::shared_ptr<Actor>> children = getChildren();
    for (const std::shared_ptr<Actor>& child : children) {
        if (child) {
            child->destroy();
        }
    }
    const std::shared_ptr<ActorMapService> map = getMap();
    if (map) {
        map->destroyActor(*this);
    }
}

bool Actor::getTickable() const {
    return tickable;
}

void Actor::setTickable(bool tickable, bool applyToChildren) {
    this->tickable = tickable;
    if (!applyToChildren) {
        return;
    }
    for (const std::shared_ptr<Actor>& child : getChildren()) {
        if (child) {
            child->setTickable(tickable, true);
        }
    }
}

void Actor::BlueprintEvent(const RuntimeIdentityPtr& object,
                           const RuntimeIdentityPtr& objectType,
                           const std::string& eventName,
                           const RuntimeIdentityPtr& keywordArguments,
                           const RuntimeIdentityPtr& onComplete) {
    BPBase::BlueprintEvent(object, objectType, eventName, keywordArguments,
                           onComplete);
}

bool Actor::HasBlueprintEvent(const RuntimeIdentityPtr& object,
                              const std::string& eventName) {
    return BPBase::HasBlueprintEvent(object, eventName);
}

bool Actor::IsBlueprintEventEmpty(const RuntimeIdentityPtr& object,
                                  const std::string& eventName) {
    return BPBase::IsBlueprintEventEmpty(object, eventName);
}

RuntimeValue Actor::GenActor(const RuntimeIdentityPtr& actorModel,
                             const RuntimeIdentityPtr& texture,
                             const RuntimeValue& textureRect,
                             const std::optional<std::string>& tag) {
    RuntimeValue result = runtimeReflection().construct(
        ludork::runtime::reference::intern(RuntimeValue(actorModel)),
        {RuntimeValue(texture), textureRect, optionalStringValue(tag)});
    const auto actor =
        ludork::Cast<Actor>(ludork::runtime::reference::object(result));
    if (!actor) {
        throw std::runtime_error(
            "Actor runtime construction returned no Actor");
    }
    actor->initializeComponents();
    return result;
}

std::shared_ptr<AutoSoundParams> Actor::getAutoSoundParams() const {
    return impl_.get().audio.getParams();
}

void Actor::setAutoSoundParams(const AutoSoundParams& params) {
    impl_.get().audio.setParams(params);
}

void Actor::normaliseAutoSoundParams() {
    impl_.get().audio.normaliseParams();
}

float Actor::autoSoundListenerDistance() const {
    return ludork::engine::actor_impl::listenerDistance(getPosition());
}

void Actor::updateAutoSound(float deltaTime) {
    impl_.get().audio.update(deltaTime, autoSound, autoSoundInterval, [this]() {
        return getPosition();
    });
}

void Actor::playAutoSound() {
    impl_.get().audio.play(autoSound, [this]() {
        return getPosition();
    });
}

void Actor::stopAutoSound() {
    impl_.get().audio.stop();
}

void Actor::applyAutoSoundParams() {
    impl_.get().audio.applyParams([this]() {
        return getPosition();
    });
}

SoundFilter Actor::buildAutoSoundFilter() const {
    return impl_.get().audio.buildFilter([this]() {
        return getPosition();
    });
}

void Actor::fixedUpdate(float fixedDelta) {
    static_cast<void>(fixedDelta);
}

sf::Vector2f Actor::getMapPosition() const {
    return getPosition() / static_cast<float>(EngineState::CellSize);
}

sf::Vector2i Actor::getMapCell() const {
    return ludork::engine::actor_impl::mapCell(getMapPosition());
}

void Actor::cancelAsyncOperations() {
    const auto operations = std::exchange(impl_.get().asyncOperations, {});
    for (const std::shared_ptr<AsyncOperation>& operation : operations) {
        operation->cancel();
    }
}

void Actor::trackAsyncOperation(
    const std::shared_ptr<AsyncOperation>& operation) {
    if (operation == nullptr) {
        throw std::invalid_argument("Async operation cannot be null");
    }
    if (isDestroyed()) {
        operation->cancel();
        return;
    }
    std::erase_if(impl_.get().asyncOperations, [](const auto& existing) {
        return existing->getStatus() != AsyncOperation::PENDING;
    });
    impl_.get().asyncOperations.push_back(operation);
}

sf::Vector2f Actor::getPosition() const {
    return sf::Sprite::getPosition() - translation_;
}

sf::Vector2f Actor::getRelativePosition() const {
    return getParent() ? relativePosition_ : getPosition();
}

std::vector<sf::Vector2i> Actor::getOccupiedMapCells(
    const std::optional<sf::Vector2f>& worldPosition) const {
    syncMapCache();
    if (!worldPosition.has_value()) {
        return impl_.get().spatial.occupiedCells;
    }
    const sf::Vector2i cell = ludork::engine::actor_impl::mapCell(
        *worldPosition / static_cast<float>(EngineState::CellSize));
    return getOccupiedMapCellsAtMapPosition(cell);
}

std::vector<sf::Vector2i> Actor::getOccupiedMapCellsAtMapPosition(
    const sf::Vector2i& mapPosition) const {
    syncMapCache();
    return impl_.get().spatial.occupiedCellsAtMapPosition(
        mapPosition, EngineState::CellSize);
}

sf::Vector2f Actor::getRelativeMapPosition() const {
    return getRelativePosition() / static_cast<float>(EngineState::CellSize);
}

sf::FloatRect Actor::getLocalBounds() const {
    return sf::Sprite::getLocalBounds();
}

sf::FloatRect Actor::getGlobalBounds() const {
    return sf::Sprite::getGlobalBounds();
}

void Actor::setPosition(const sf::Vector2f& position) {
    const std::shared_ptr<Actor> parent = getParent();
    if (parent != nullptr) {
        relativePosition_ = position - parent->getPosition();
    } else {
        relativePosition_ = {};
    }
    sf::Sprite::setPosition(position + translation_);
    for (const std::shared_ptr<Actor>& child : children_) {
        child->_updatePositionFromParent();
    }
    syncMapCache();
    refreshInstanceOccupancy();
}

void Actor::setRelativePosition(const sf::Vector2f& position) {
    const std::shared_ptr<Actor> parent = getParent();
    const sf::Vector2f parentPosition =
        parent == nullptr ? sf::Vector2f{} : parent->getPosition();
    setPosition(parentPosition + position);
}

void Actor::setMapPosition(const sf::Vector2f& position) {
    setPosition(position * static_cast<float>(EngineState::CellSize));
}

void Actor::setRelativeMapPosition(const sf::Vector2f& position) {
    setRelativePosition(position * static_cast<float>(EngineState::CellSize));
}

void Actor::move(const sf::Vector2f& offset) {
    sf::Sprite::move(offset);
    relativePosition_ += offset;
    for (const std::shared_ptr<Actor>& child : children_) {
        child->_updatePositionFromParent();
    }
    syncMapCache();
    refreshInstanceOccupancy();
}

sf::Angle Actor::getRotation() const {
    return sf::Sprite::getRotation();
}

sf::Angle Actor::getRelativeRotation() const {
    return relativeRotation_;
}

void Actor::setRotation(sf::Angle angle) {
    const std::shared_ptr<Actor> parent = getParent();
    relativeRotation_ = parent == nullptr
                            ? sf::Angle::Zero
                            : sf::degrees(angle.asDegrees() -
                                          parent->getRotation().asDegrees());
    sf::Sprite::setRotation(angle);
    for (const std::shared_ptr<Actor>& child : children_) {
        child->_updateRotationFromParent();
    }
    syncMapCache();
    refreshInstanceOccupancy();
}

void Actor::setRotationDegrees(float angle) {
    setRotation(sf::degrees(angle));
}

void Actor::rotate(sf::Angle angle) {
    relativeRotation_ =
        sf::degrees(relativeRotation_.asDegrees() + angle.asDegrees());
    sf::Sprite::rotate(angle);
    for (const std::shared_ptr<Actor>& child : children_) {
        child->_updateRotationFromParent();
    }
    syncMapCache();
    refreshInstanceOccupancy();
}

void Actor::rotateDegrees(float angle) {
    rotate(sf::degrees(angle));
}

void Actor::setRelativeRotation(sf::Angle angle) {
    const std::shared_ptr<Actor> parent = getParent();
    const float parentDegrees =
        parent == nullptr ? 0.0f : parent->getRotation().asDegrees();
    setRotation(sf::degrees(parentDegrees + angle.asDegrees()));
}

void Actor::setRelativeRotationDegrees(float angle) {
    setRelativeRotation(sf::degrees(angle));
}

sf::Vector2f Actor::getScale() const {
    return sf::Sprite::getScale();
}

sf::Vector2f Actor::getRelativeScale() const {
    return relativeScale_;
}

void Actor::setScale(const sf::Vector2f& factors) {
    const std::shared_ptr<Actor> parent = getParent();
    relativeScale_ = parent == nullptr
                         ? sf::Vector2f{1.0f, 1.0f}
                         : factors.componentWiseDiv(parent->getScale());
    sf::Sprite::setScale(factors);
    for (const std::shared_ptr<Actor>& child : children_) {
        child->_updateScaleFromParent();
    }
    syncMapCache();
    refreshInstanceOccupancy();
}

void Actor::scale(const sf::Vector2f& factor) {
    relativeScale_ = relativeScale_.componentWiseMul(factor);
    sf::Sprite::scale(factor);
    for (const std::shared_ptr<Actor>& child : children_) {
        child->_updateScaleFromParent();
    }
    syncMapCache();
    refreshInstanceOccupancy();
}

void Actor::setRelativeScale(const sf::Vector2f& scale) {
    const std::shared_ptr<Actor> parent = getParent();
    const sf::Vector2f parentScale =
        parent == nullptr ? sf::Vector2f{1.0f, 1.0f} : parent->getScale();
    setScale(parentScale.componentWiseMul(scale));
}

sf::Vector2f Actor::getOrigin() const {
    return sf::Sprite::getOrigin();
}

void Actor::setOrigin(const sf::Vector2f& origin) {
    sf::Sprite::setOrigin(origin);
    syncMapCache();
    refreshInstanceOccupancy();
}

sf::Vector2f Actor::getTranslation() const {
    return translation_;
}

void Actor::setTranslation(const sf::Vector2f& translation) {
    const sf::Vector2f position = getPosition();
    translation_ = translation;
    setPosition(position);
}

void Actor::setAlignment(const sf::Vector2f& alignment) {
    const sf::IntRect rect = sf::Sprite::getTextureRect();
    const float x = std::clamp(alignment.x, 0.0f, 1.0f);
    const float y = std::clamp(alignment.y, 0.0f, 1.0f);
    setOrigin({static_cast<float>(rect.size.x) * x,
               static_cast<float>(rect.size.y) * y});
}

std::shared_ptr<ActorMapService> Actor::getMap() const {
    return map_.lock();
}

void Actor::setMap(const std::shared_ptr<ActorMapService>& inMap) {
    if (inMap) {
        initializeComponents();
    }
    const auto previous = map_.lock();
    if (previous == inMap) {
        return;
    }
    if (previous) {
        cancelAsyncOperations();
        releaseRenderResources();
    }
    map_ = ludork::runtime::detail::canonicalRuntimeOwner(inMap);
    notifyVisualChange(previous != nullptr);
}

std::shared_ptr<Actor> Actor::getParent() const {
    return parent_.lock();
}

void Actor::setParent(const std::shared_ptr<Actor>& parent) {
    if (parent_.lock() == parent) {
        return;
    }
    parent_ = ludork::runtime::detail::canonicalRuntimeOwner(parent);
    notifyVisualChange();
}

const std::vector<std::shared_ptr<Actor>>& Actor::getChildren() const {
    return children_;
}

std::vector<std::shared_ptr<Actor>> Actor::collectTree() {
    const std::shared_ptr<Actor> root =
        std::static_pointer_cast<Actor>(weak_from_this().lock());
    if (root == nullptr) {
        throw std::logic_error("Actor hierarchy root is not shared");
    }
    std::vector<std::shared_ptr<Actor>> result{root};
    std::unordered_set<Actor*> visited{this};
    for (std::size_t index = 0; index < result.size(); ++index) {
        for (const std::shared_ptr<Actor>& child : result[index]->children_) {
            if (child == nullptr) {
                throw std::logic_error("Actor hierarchy contains a null child");
            }
            if (!visited.insert(child.get()).second) {
                throw std::logic_error(
                    "Actor hierarchy contains a cycle or repeated Actor");
            }
            result.push_back(child);
        }
    }
    return result;
}

void Actor::addChild(const std::shared_ptr<Actor>& child) {
    if (!child || child.get() == this) {
        return;
    }
    const auto iterator = std::find(children_.begin(), children_.end(), child);
    if (iterator != children_.end()) {
        std::cerr << "Child already exists\n";
        return;
    }
    children_.push_back(child);
    const std::shared_ptr<Actor> self =
        std::static_pointer_cast<Actor>(weak_from_this().lock());
    if (self == nullptr) {
        throw std::logic_error("Actor hierarchy owner is not shared");
    }
    child->setParent(self);
    if (const std::shared_ptr<ActorMapService> map = getMap()) {
        child->setMap(map);
        map->updateActorList();
    }
}

void Actor::removeChild(const std::shared_ptr<Actor>& child) {
    const auto iterator = std::find(children_.begin(), children_.end(), child);
    if (iterator == children_.end()) {
        throw std::invalid_argument("Child not found");
    }
    children_.erase(iterator);
    child->setParent(nullptr);
}

void Actor::syncMapCache() const {
    ludork::engine::actor_impl::SpatialImpl& spatial = impl_.get().spatial;
    spatial.syncBounds(getPosition(), sf::Sprite::getGlobalBounds(),
                       EngineState::CellSize);
}

void Actor::_updatePositionFromParent() {
    const std::shared_ptr<Actor> parent = getParent();
    if (parent == nullptr) {
        return;
    }
    sf::Sprite::setPosition(parent->getPosition() + relativePosition_);
    for (const std::shared_ptr<Actor>& child : children_) {
        child->_updatePositionFromParent();
    }
    refreshInstanceOccupancy();
}

void Actor::_updateRotationFromParent() {
    const std::shared_ptr<Actor> parent = getParent();
    if (parent == nullptr) {
        return;
    }
    sf::Sprite::setRotation(sf::degrees(parent->getRotation().asDegrees() +
                                        relativeRotation_.asDegrees()));
    for (const std::shared_ptr<Actor>& child : children_) {
        child->_updateRotationFromParent();
    }
    refreshInstanceOccupancy();
}

void Actor::_updateScaleFromParent() {
    const std::shared_ptr<Actor> parent = getParent();
    if (parent == nullptr) {
        return;
    }
    sf::Sprite::setScale(parent->getScale().componentWiseMul(relativeScale_));
    for (const std::shared_ptr<Actor>& child : children_) {
        child->_updateScaleFromParent();
    }
    refreshInstanceOccupancy();
}

bool Actor::intersects(const Actor& other) const {
    return getGlobalBounds()
        .findIntersection(other.getGlobalBounds())
        .has_value();
}

void Actor::refreshDescendantCache() {
    descendantActors_.clear();
    std::vector<Actor*> stack;
    stack.reserve(children_.size());
    for (const std::shared_ptr<Actor>& child : children_) {
        if (child != nullptr) {
            stack.push_back(child.get());
        }
    }
    while (!stack.empty()) {
        Actor* child = stack.back();
        stack.pop_back();
        if (!descendantActors_.insert(child).second) {
            continue;
        }
        for (const std::shared_ptr<Actor>& nextChild : child->children_) {
            if (nextChild != nullptr) {
                stack.push_back(nextChild.get());
            }
        }
    }
}

const std::unordered_set<Actor*>& Actor::getDescendantActors() const {
    return descendantActors_;
}

const sf::Texture& Actor::textureOrBlank(
    const std::shared_ptr<sf::Texture>& texture) {
    return ludork::engine::sprite_visuals::textureOrBlank(texture);
}

void Actor::ensureMaterialLoaded() const {
    getMaterialResource()->validateParameters(materialParameters_);
}

std::shared_ptr<const ludork::engine::materials::MaterialResource>
Actor::getMaterialResource() const {
    return impl_.get().visual.getMaterial(material_);
}

bool Actor::getOwnVisible() const {
    return visible_;
}

void Actor::setOwnVisible(bool value) {
    if (visible_ != value) {
        visible_ = value;
        notifyVisualChange();
    }
}

bool Actor::getVisible() const {
    return getOwnVisible();
}

bool Actor::isVisibleInHierarchy() const {
    return hierarchyEnabled(true);
}

bool Actor::isLayerHierarchyVisible() const {
    return hierarchyEnabled(false);
}

bool Actor::hierarchyEnabled(bool checkActorVisibility) const {
    std::shared_ptr<Actor> parent;
    for (const Actor* actor = this; actor; actor = parent.get()) {
        if (checkActorVisibility && !actor->getVisible()) {
            return false;
        }
        if (const auto map = actor->map_.lock();
            map && !map->isActorLayerVisible(*actor)) {
            return false;
        }
        parent = actor->getParent();
    }
    return true;
}

void Actor::setVisible(bool visible, bool applyToChildren) {
    setOwnVisible(visible);
    if (applyToChildren) {
        const auto children = children_;
        for (const std::shared_ptr<Actor>& child : children) {
            child->setVisible(visible, true);
        }
    }
}

bool Actor::getAnimatable() const {
    return animatable;
}

void Actor::setAnimatable(bool animate, bool applyToChildren) {
    animatable = animate;
    if (applyToChildren) {
        for (const std::shared_ptr<Actor>& child : children_) {
            child->setAnimatable(animate, true);
        }
    }
}

std::shared_ptr<sf::Texture> Actor::getSpriteTexture() const {
    return spriteTexture_;
}

std::shared_ptr<sf::Texture> Actor::getTexture() const {
    return texture_;
}

void Actor::setSpriteTexture(std::shared_ptr<sf::Texture> texture,
                             bool resetRect) {
    if (!texture) {
        throw std::invalid_argument("Actor texture must not be null");
    }
    applyTextureChange([&] {
        spriteTexture_ = std::move(texture);
        sf::Sprite::setTexture(*spriteTexture_, resetRect);
        syncMapCache();
        refreshInstanceOccupancy();
    });
}

void Actor::setTexture(std::shared_ptr<sf::Texture> texture, bool resetRect) {
    applyTextureChange([&] {
        if (!texture) {
            sf::Sprite::setTexture(textureOrBlank(nullptr), true);
            spriteTexture_.reset();
            texture_.reset();
            setTextureRect({});
            syncMapCache();
            refreshInstanceOccupancy();
            return;
        }
        setSpriteTexture(texture, resetRect);
        texture_ = std::move(texture);
    });
}

void Actor::setTextureRect(const sf::IntRect& rectangle) {
    const sf::Vector2i previousSize = sf::Sprite::getTextureRect().size;
    sf::Sprite::setTextureRect(rectangle);
    if (previousSize != rectangle.size) {
        syncMapCache();
        refreshInstanceOccupancy();
        if (!changingTexture_) {
            notifyVisualChange();
        }
    }
}

sf::IntRect Actor::getTextureRect() const {
    return sf::Sprite::getTextureRect();
}

std::shared_ptr<SurfaceProperties> Actor::getSurfaceProperties() const {
    return surfaceProperties_;
}

void Actor::setSurfaceProperties(const SurfaceProperties& value) {
    value.validate();
    *surfaceProperties_ = value;
}

const std::string& Actor::getMaterial() const {
    return material_;
}

sf::FloatRect Actor::getMaterialBounds() const {
    const sf::Vector2f offset = getMaterialResource()->maximumVertexOffset();
    const sf::FloatRect bounds = getLocalBounds();
    return getTransform().transformRect(
        {bounds.position - offset, bounds.size + offset * 2.0f});
}

void Actor::setMaterial(const std::string& value) {
    if (material_ != value) {
        impl_.get().visual.getMaterial(value);
        material_ = value;
        materialParameters_.clear();
    }
}

RuntimeData Actor::getMaterialParameter(const std::string& id) const {
    const RuntimeData::Map values =
        getMaterialResource()->resolveParameters(materialParameters_);
    const auto found = values.find(id);
    if (found == values.end()) {
        throw std::invalid_argument("Unknown material parameter: " + id);
    }
    return found->second;
}

void Actor::setMaterialParameter(const std::string& id,
                                 const RuntimeData& value) {
    RuntimeData::Map values = materialParameters_;
    values.insert_or_assign(id, value);
    getMaterialResource()->validateParameters(values);
    materialParameters_ = std::move(values);
}

void Actor::resetMaterialParameter(const std::string& id) {
    getMaterialParameter(id);
    materialParameters_.erase(id);
}

const std::string& Actor::materialReference() const {
    return getMaterial();
}

RuntimeData::Map Actor::getMaterialParameters() const {
    return materialParameters_;
}

void Actor::setMaterialParameters(const RuntimeData::Map& parameters) {
    getMaterialResource()->validateParameters(parameters);
    materialParameters_ = parameters;
}

void Actor::_animate(float deltaTime) {
    if (!texture_) {
        return;
    }
    if (!impl_.get().visual.advanceAnimation(deltaTime, switchInterval)) {
        return;
    }
    const sf::IntRect currentRect = getTextureRect();
    const sf::IntRect nextRect =
        ludork::engine::sprite_visuals::nextAnimationRect(
            currentRect, texture_->getSize().x);
    if (nextRect != currentRect) {
        setTextureRect(nextRect);
    }
}

void shutdownActorResources() noexcept {
    ludork::engine::sprite_visuals::shutdownVisualResources();
}

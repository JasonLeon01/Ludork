#include "TransitionImpl.hpp"
#include "LifecycleImpl.hpp"
#include <Manager/ShaderManager.hpp>
#include <Utils/Inner.hpp>
#include <Utils/Render.hpp>
#include <Manager/TextureManager.hpp>
#include <algorithm>
#include <utility>

namespace ludork::global::system_impl {

namespace {

void cancelOperation(const std::shared_ptr<AsyncOperation>& operation) {
    if (operation != nullptr) {
        operation->cancel();
    }
}

std::shared_ptr<AsyncOperation> cancelledOperation() {
    const auto operation = AsyncOperation::create();
    operation->cancel();
    return operation;
}

}  // namespace

float TransitionImpl::advanceElapsed(float elapsed, float duration,
                                     float deltaTime) {
    return std::min(elapsed + deltaTime, duration);
}

bool TransitionImpl::isComplete(float elapsed, float duration) {
    return elapsed >= duration;
}

void TransitionImpl::setFallbackBackgroundProvider(
    std::function<std::optional<sf::Sprite>()> provider) {
    fallbackBackgroundProvider_ = std::move(provider);
}

void TransitionImpl::ensureBackgroundTarget(
    std::unique_ptr<sf::RenderTexture>& target) {
    if (targetSize_.x == 0 || targetSize_.y == 0) {
        return;
    }
    if (target == nullptr || target->getSize() != targetSize_) {
        target = std::make_unique<sf::RenderTexture>(targetSize_);
        target->clear(sf::Color::Transparent);
        target->display();
    }
}

void TransitionImpl::ensureTransitionTargets() {
    if (targetSize_.x == 0 || targetSize_.y == 0) {
        return;
    }
    ensureBackgroundTarget(transition_);
    if (transitionTempTexture_ == nullptr ||
        transitionTempTexture_->getSize() != targetSize_) {
        transitionTempTexture_ =
            std::make_unique<sf::RenderTexture>(targetSize_);
        transitionTempTexture_->clear(sf::Color::Transparent);
        transitionSprite_.emplace(transitionTempTexture_->getTexture());
    }
    if (transitionOutputTexture_ == nullptr ||
        transitionOutputTexture_->getSize() != targetSize_) {
        transitionOutputTexture_ =
            std::make_unique<sf::RenderTexture>(targetSize_);
        transitionOutputTexture_->clear(sf::Color::Transparent);
        transitionOutputTexture_->display();
        transitionOutputSprite_.emplace(transitionOutputTexture_->getTexture());
        lastOutputValid_ = false;
    }
    if (transitionMaskTexture_ == nullptr ||
        transitionMaskTexture_->getSize() != targetSize_) {
        transitionMaskTexture_ =
            std::make_unique<sf::RenderTexture>(targetSize_);
        transitionMaskTexture_->clear(sf::Color::Transparent);
        transitionMaskTexture_->display();
    }
}

bool TransitionImpl::captureBackground(
    std::unique_ptr<sf::RenderTexture>& target, const sf::Sprite& source) {
    ensureBackgroundTarget(target);
    if (!target) {
        return false;
    }
    target->clear(sf::Color::Transparent);
    target->draw(source, sf::BlendNone);
    target->display();
    return true;
}

bool TransitionImpl::capturePendingBackground(const sf::Sprite* current) {
    const std::lock_guard lock(transitionMutex_);
    if (!pendingTransition_ && !transitionFreezePending_) {
        return false;
    }
    const bool alreadyHeld =
        pendingTransition_ && frozenBackground_ &&
        (transitionFrozen_ || pendingTransition_->backgroundCaptured);
    if (!alreadyHeld &&
        !cacheTransitionBackground(frozenBackground_, current)) {
        return false;
    }
    if (pendingTransition_) {
        pendingTransition_->backgroundCaptured = true;
    }
    if (transitionFreezePending_) {
        transitionFreezePending_ = false;
        transitionFrozen_ = true;
        freezeCompleted_ = true;
    }
    return pendingTransition_.has_value();
}

bool TransitionImpl::cacheTransitionBackground(
    std::unique_ptr<sf::RenderTexture>& target, const sf::Sprite* current) {
    if (lastOutputValid_ && transitionOutputSprite_) {
        return captureBackground(target, *transitionOutputSprite_);
    }
    if (fallbackBackgroundProvider_) {
        if (const auto fallback = fallbackBackgroundProvider_()) {
            return captureBackground(target, *fallback);
        }
    }
    return current && captureBackground(target, *current);
}

void TransitionImpl::completeStartingFreeze() {
    if (freezeOnStart_ && freezeOnStart_ == freezeOperation_) {
        freezeCompleted_ = true;
    }
    freezeOnStart_.reset();
}

std::shared_ptr<AsyncOperation> TransitionImpl::createTransitionOperation() {
    return AsyncOperation::create([this](AsyncOperation& operation) {
        if (!isTransitionPending() && !isInTransition()) {
            operation.complete(RuntimeValue(true));
        }
    });
}

bool TransitionImpl::isShuttingDown() const noexcept {
    return shuttingDown_ || lifecycleImpl().isShuttingDown();
}

std::shared_ptr<AsyncOperation> TransitionImpl::exchangeTransition(
    std::optional<PendingTransition> pending,
    std::shared_ptr<AsyncOperation> operation) {
    const std::lock_guard lock(transitionMutex_);
    if (pendingTransition_ && pendingTransition_->backgroundCaptured) {
        if (pending) {
            pending->backgroundCaptured = true;
        } else if (operation) {
            transitionFrozen_ = true;
        }
    }
    pendingTransition_ = std::move(pending);
    return std::exchange(transitionOperation_, std::move(operation));
}

std::shared_ptr<AsyncOperation> TransitionImpl::setTransition(
    const std::shared_ptr<sf::Texture>& resource, float duration) {
    if (isShuttingDown()) {
        return cancelledOperation();
    }
    const auto operation = createTransitionOperation();
    const auto previous = exchangeTransition(std::nullopt, operation);
    try {
        startTransition(resource, duration);
    } catch (...) {
        operation->cancel();
        cancelOperation(previous);
        throw;
    }
    cancelOperation(previous);
    return operation;
}

void TransitionImpl::startTransition(
    const std::shared_ptr<sf::Texture>& transitionResource,
    float transitionTime) {
    ++transitionRevision_;
    transitionTimeCount_ = 0.0f;
    transitionTime_ = std::max(0.0f, transitionTime);
    inTransition_ = shadersAvailable_;
    // Keep superseded masks alive until the render thread can release them.
    pendingMasks_.push_back(transitionResource);
    useFrozenOnStart_ = useFrozenOnStart_ || transitionFrozen_;
    if (transitionFreezePending_) {
        freezeOnStart_ = freezeOperation_;
    }
    transitionFreezePending_ = false;
    transitionFrozen_ = false;
    if (renderThread_ == std::thread::id{} ||
        renderThread_ == std::this_thread::get_id()) {
        prepareTransition();
    }
}

void TransitionImpl::prepareTransition() {
    if (pendingMasks_.empty()) {
        return;
    }
    transitionResource_ = std::move(pendingMasks_.back());
    pendingMasks_.clear();
    if (std::exchange(useFrozenOnStart_, false) && frozenBackground_) {
        transition_.swap(frozenBackground_);
        captureOnCompose_ = false;
    } else {
        captureOnCompose_ = !cacheTransitionBackground(transition_);
    }
    if (!captureOnCompose_) {
        completeStartingFreeze();
    }
    ensureTransitionTargets();
    if (transitionResource_ != nullptr && transitionMaskTexture_ != nullptr) {
        const sf::Vector2u sourceSize = transitionResource_->getSize();
        const sf::Vector2u targetSize = transitionMaskTexture_->getSize();
        if (sourceSize.x > 0 && sourceSize.y > 0 && targetSize.x > 0 &&
            targetSize.y > 0) {
            sf::Sprite maskSprite(*transitionResource_);
            maskSprite.setScale({static_cast<float>(targetSize.x) /
                                     static_cast<float>(sourceSize.x),
                                 static_cast<float>(targetSize.y) /
                                     static_cast<float>(sourceSize.y)});
            transitionMaskTexture_->clear(sf::Color::Transparent);
            transitionMaskTexture_->draw(maskSprite, sf::BlendNone);
            transitionMaskTexture_->display();
        }
    }
    if (transitionShader_ == nullptr) {
        initializeGraphics();
    }
    if (transitionShader_ == nullptr) {
        inTransition_ = false;
        return;
    }
    inTransition_ = true;
    if (transitionTempTexture_ != nullptr) {
        transitionTempTexture_->clear(sf::Color::Transparent);
    }
}

std::shared_ptr<AsyncOperation> TransitionImpl::freezeTransitionBackground() {
    if (isShuttingDown()) {
        return cancelledOperation();
    }
    const auto operation =
        AsyncOperation::create([this](AsyncOperation& freeze) {
            if (freezeOperation_.get() == &freeze && freezeCompleted_) {
                freeze.complete(RuntimeValue(true));
            }
        });
    const auto previous = std::exchange(freezeOperation_, operation);
    transitionFreezePending_ = true;
    freezeCompleted_ = false;
    cancelOperation(previous);
    return operation;
}

bool TransitionImpl::isTransitionBackgroundFrozen() {
    const std::lock_guard lock(transitionMutex_);
    return transitionFrozen_ ||
           (pendingTransition_ && pendingTransition_->backgroundCaptured);
}

bool TransitionImpl::isTransitionBackgroundFreezePending() {
    return transitionFreezePending_;
}

void TransitionImpl::cancelTransitionBackgroundFreeze() {
    const auto previous = std::exchange(freezeOperation_, nullptr);
    transitionFreezePending_ = false;
    transitionFrozen_ = false;
    cancelOperation(previous);
}

std::shared_ptr<AsyncOperation> TransitionImpl::requestTransition(
    std::optional<std::string> transitionName, float transitionTime) {
    if (isShuttingDown()) {
        return cancelledOperation();
    }
    const auto mask = transitionName && !transitionName->empty()
                          ? TextureManager::request(*transitionName, false,
                                                    std::nullopt, false, 1)
                          : nullptr;
    const auto operation = createTransitionOperation();
    const auto previous =
        exchangeTransition(PendingTransition{mask, transitionTime}, operation);
    cancelOperation(previous);
    return operation;
}

void TransitionImpl::cancelPendingTransition() {
    std::shared_ptr<AsyncOperation> previous;
    {
        const std::lock_guard lock(transitionMutex_);
        if (pendingTransition_) {
            pendingTransition_.reset();
            previous = std::move(transitionOperation_);
        }
    }
    cancelOperation(previous);
}

bool TransitionImpl::isTransitionPending() {
    const std::lock_guard<std::mutex> lock(transitionMutex_);
    return pendingTransition_.has_value();
}

bool TransitionImpl::isInTransition() {
    return inTransition_;
}

void TransitionImpl::applyPendingTransition() {
    std::optional<PendingTransition> pending;
    std::shared_ptr<AsyncOperation> operation;
    {
        const std::lock_guard lock(transitionMutex_);
        if (!pendingTransition_ || (pendingTransition_->mask &&
                                    pendingTransition_->mask->getStatus() ==
                                        TextureLoadRequest::PENDING)) {
            return;
        }
        pending.swap(pendingTransition_);
        operation = transitionOperation_;
    }
    try {
        const auto mask = pending->mask ? pending->mask->getTexture() : nullptr;
        transitionFrozen_ = transitionFrozen_ || pending->backgroundCaptured;
        startTransition(mask, pending->time);
    } catch (...) {
        cancelOperation(operation);
        throw;
    }
}

void TransitionImpl::initializeTargets(const sf::Vector2u& size) {
    renderThread_ = std::this_thread::get_id();
    shadersAvailable_ = sf::Shader::isAvailable();
    targetSize_ = size;
    lastOutputValid_ = false;
    transitionSprite_.reset();
    transitionOutputSprite_.reset();
    transition_.reset();
    frozenBackground_.reset();
    transitionTempTexture_.reset();
    transitionOutputTexture_.reset();
    transitionMaskTexture_.reset();
}

void TransitionImpl::beginFrame() {
    finalFrame_ = FinalFrame::None;
}

void TransitionImpl::advance(float deltaTime) {
    if (inTransition_ && !isTransitionPending()) {
        transitionTimeCount_ =
            advanceElapsed(transitionTimeCount_, transitionTime_, deltaTime);
    }
}

void TransitionImpl::compose(const sf::Sprite& source,
                             sf::RenderTarget& target) {
    if (isTransitionPending() && capturePendingBackground(&source) &&
        frozenBackground_) {
        target.draw(sf::Sprite(frozenBackground_->getTexture()),
                    premultipliedRenderStates());
        return;
    }
    if (captureOnCompose_ && captureBackground(transition_, source)) {
        captureOnCompose_ = false;
        completeStartingFreeze();
    }
    if (inTransition_ && transitionShader_ != nullptr) {
        ensureTransitionTargets();
        if (transition_ != nullptr && transitionTempTexture_ != nullptr &&
            transitionOutputTexture_ != nullptr &&
            transitionSprite_.has_value() &&
            transitionOutputSprite_.has_value()) {
            transitionTempTexture_->clear(sf::Color::Transparent);
            transitionTempTexture_->draw(source, sf::BlendNone);
            transitionTempTexture_->display();
            transitionShader_->setUniform("screenTex",
                                          transitionTempTexture_->getTexture());
            transitionShader_->setUniform("backTex", transition_->getTexture());
            transitionShader_->setUniform(
                "transitionResource", transitionResource_ != nullptr &&
                                              transitionMaskTexture_ != nullptr
                                          ? transitionMaskTexture_->getTexture()
                                          : transition_->getTexture());
            transitionShader_->setUniform(
                "useMask", transitionResource_ != nullptr &&
                               transitionMaskTexture_ != nullptr);
            transitionShader_->setUniform("progress", transitionTimeCount_);
            transitionShader_->setUniform("totalTime", transitionTime_);
            sf::RenderStates states(sf::BlendNone);
            states.shader = transitionShader_.get();
            transitionOutputTexture_->clear(sf::Color::Transparent);
            transitionOutputTexture_->draw(*transitionSprite_, states);
            transitionOutputTexture_->display();
            lastOutputValid_ = true;
            if (transitionFreezePending_) {
                capturePendingBackground(&*transitionOutputSprite_);
            }
            target.draw(*transitionOutputSprite_, premultipliedRenderStates());
            if (isComplete(transitionTimeCount_, transitionTime_)) {
                composedTransitionRevision_ = transitionRevision_;
                finalFrame_ = FinalFrame::Composed;
            }
            return;
        }
    }
    lastOutputValid_ = false;
    if (transitionFreezePending_) {
        capturePendingBackground(&source);
    }
    target.draw(source, premultipliedRenderStates());
}

void TransitionImpl::recordPresentation(bool submitted) {
    if (finalFrame_ == FinalFrame::Composed) {
        finalFrame_ = submitted ? FinalFrame::Presented : FinalFrame::None;
    }
}

void TransitionImpl::completeFrame(bool hasTargets) {
    if (hasTargets && finalFrame_ == FinalFrame::Presented &&
        composedTransitionRevision_ == transitionRevision_) {
        inTransition_ = false;
    }
    finalFrame_ = FinalFrame::None;
}

void TransitionImpl::initializeGraphics() {
    if (sf::Shader::isAvailable()) {
        transitionShader_ =
            ShaderManager::load("/Game/Assets/Shaders/Global/Transition.frag",
                                sf::Shader::Type::Fragment);
    } else {
        transitionShader_.reset();
        warnOnce("Transition.transitionShader",
                 "Shaders are unavailable; skipped loading transition shader");
    }
}

void TransitionImpl::rebuildTargets(const sf::Vector2u& size) {
    auto previous = std::move(transition_);
    auto frozen = std::move(frozenBackground_);
    initializeTargets(size);
    const auto restore = [&](std::unique_ptr<sf::RenderTexture>& target,
                             const std::unique_ptr<sf::RenderTexture>& old) {
        if (!old || size.x == 0 || size.y == 0) {
            return;
        }
        const sf::Vector2u oldSize = old->getSize();
        sf::Sprite sprite(old->getTexture());
        sprite.setScale(
            {static_cast<float>(size.x) / static_cast<float>(oldSize.x),
             static_cast<float>(size.y) / static_cast<float>(oldSize.y)});
        captureBackground(target, sprite);
    };
    restore(transition_, previous);
    restore(frozenBackground_, frozen);
    if (transitionResource_ != nullptr && inTransition_) {
        ensureTransitionTargets();
        if (transitionMaskTexture_ != nullptr) {
            const sf::Vector2u sourceSize = transitionResource_->getSize();
            if (sourceSize.x > 0 && sourceSize.y > 0) {
                sf::Sprite maskSprite(*transitionResource_);
                maskSprite.setScale({static_cast<float>(size.x) /
                                         static_cast<float>(sourceSize.x),
                                     static_cast<float>(size.y) /
                                         static_cast<float>(sourceSize.y)});
                transitionMaskTexture_->clear(sf::Color::Transparent);
                transitionMaskTexture_->draw(maskSprite, sf::BlendNone);
                transitionMaskTexture_->display();
            }
        }
    }
}

void TransitionImpl::reset() {
    const auto previousTransition = exchangeTransition(std::nullopt, nullptr);
    const auto previousFreeze = std::exchange(freezeOperation_, nullptr);
    transitionResource_.reset();
    pendingMasks_.clear();
    useFrozenOnStart_ = false;
    captureOnCompose_ = false;
    freezeOnStart_.reset();
    renderThread_ = {};
    shadersAvailable_ = false;
    transitionFrozen_ = false;
    transitionFreezePending_ = false;
    freezeCompleted_ = false;
    inTransition_ = false;
    transitionTimeCount_ = 0.0f;
    transitionTime_ = 0.0f;
    transitionRevision_ = 0;
    composedTransitionRevision_ = 0;
    finalFrame_ = FinalFrame::None;
    lastOutputValid_ = false;
    transitionShader_.reset();
    cancelOperation(previousTransition);
    cancelOperation(previousFreeze);
}

void TransitionImpl::shutdown() noexcept {
    shuttingDown_ = true;
    reset();
    transitionSprite_.reset();
    transitionOutputSprite_.reset();
    transition_.reset();
    frozenBackground_.reset();
    transitionTempTexture_.reset();
    transitionOutputTexture_.reset();
    transitionMaskTexture_.reset();
    targetSize_ = {};
    shuttingDown_ = false;
}

}  // namespace ludork::global::system_impl

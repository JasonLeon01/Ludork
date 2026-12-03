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

void TransitionImpl::ensureBackgroundTarget() {
    if (targetSize_.x == 0 || targetSize_.y == 0) {
        return;
    }
    if (transition_ == nullptr || transition_->getSize() != targetSize_) {
        transition_ = std::make_unique<sf::RenderTexture>(targetSize_);
        transition_->clear(sf::Color::Transparent);
        transition_->display();
    }
}

void TransitionImpl::ensureTransitionTargets() {
    if (targetSize_.x == 0 || targetSize_.y == 0) {
        return;
    }
    ensureBackgroundTarget();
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

void TransitionImpl::captureBackground(const sf::Sprite& source) {
    ensureBackgroundTarget();
    if (transition_ == nullptr) {
        return;
    }
    transition_->clear(sf::Color::Transparent);
    transition_->draw(source, sf::BlendNone);
    transition_->display();
}

void TransitionImpl::capturePendingBackground() {
    if (transitionFreezePending_) {
        cacheTransitionBackground();
        transitionFreezePending_ = false;
        transitionFrozen_ = true;
        freezeCompleted_ = true;
    } else if (isTransitionPending() && !transitionFrozen_) {
        cacheTransitionBackground();
        transitionFrozen_ = true;
    }
}

void TransitionImpl::cacheTransitionBackground() {
    if (lastOutputValid_ && transitionOutputSprite_.has_value()) {
        captureBackground(*transitionOutputSprite_);
        return;
    }
    if (fallbackBackgroundProvider_) {
        if (const std::optional<sf::Sprite> fallback =
                fallbackBackgroundProvider_();
            fallback.has_value()) {
            captureBackground(*fallback);
            return;
        }
    }
    ensureBackgroundTarget();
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
    captureBackgroundOnStart_ = captureBackgroundOnStart_ ||
                                transitionFreezePending_ || !transitionFrozen_;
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
    ensureTransitionTargets();
    if (std::exchange(captureBackgroundOnStart_, false)) {
        cacheTransitionBackground();
    }
    if (freezeOnStart_ != nullptr && freezeOnStart_ == freezeOperation_) {
        freezeCompleted_ = true;
    }
    freezeOnStart_.reset();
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
    return transitionFrozen_;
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
    const auto operation = createTransitionOperation();
    const auto previous = exchangeTransition(
        PendingTransition{std::move(transitionName), transitionTime},
        operation);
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
    {
        const std::lock_guard<std::mutex> lock(transitionMutex_);
        pending.swap(pendingTransition_);
    }
    if (!pending.has_value()) {
        return;
    }
    std::shared_ptr<sf::Texture> resource;
    if (pending->name.has_value() && !pending->name->empty()) {
        resource = TextureManager::load(*pending->name);
    }
    startTransition(resource, pending->time);
}

void TransitionImpl::initializeTargets(const sf::Vector2u& size) {
    renderThread_ = std::this_thread::get_id();
    shadersAvailable_ = sf::Shader::isAvailable();
    targetSize_ = size;
    lastOutputValid_ = false;
    transitionSprite_.reset();
    transitionOutputSprite_.reset();
    transition_.reset();
    transitionTempTexture_.reset();
    transitionOutputTexture_.reset();
    transitionMaskTexture_.reset();
}

void TransitionImpl::beginFrame() {
    finalFrame_ = FinalFrame::None;
}

void TransitionImpl::advance(float deltaTime) {
    if (inTransition_) {
        transitionTimeCount_ =
            advanceElapsed(transitionTimeCount_, transitionTime_, deltaTime);
    }
}

void TransitionImpl::compose(const sf::Sprite& source,
                             sf::RenderTarget& target) {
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
                captureBackground(*transitionOutputSprite_);
                transitionFreezePending_ = false;
                transitionFrozen_ = true;
                freezeCompleted_ = true;
            }
            target.draw(*transitionOutputSprite_, premultipliedRenderStates());
            return;
        }
    }
    lastOutputValid_ = false;
    if (transitionFreezePending_) {
        captureBackground(source);
        transitionFreezePending_ = false;
        transitionFrozen_ = true;
        freezeCompleted_ = true;
    }
    target.draw(source, premultipliedRenderStates());
}

void TransitionImpl::finishComposition() {
    if (transitionFreezePending_) {
        cacheTransitionBackground();
        transitionFreezePending_ = false;
        transitionFrozen_ = true;
        freezeCompleted_ = true;
    }
    composedTransitionRevision_ = transitionRevision_;
    if (inTransition_ && isComplete(transitionTimeCount_, transitionTime_)) {
        finalFrame_ = FinalFrame::Composed;
    }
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
    std::optional<sf::Image> transitionImage;
    if (transition_ != nullptr) {
        transition_->display();
        transitionImage = transition_->getTexture().copyToImage();
    }
    initializeTargets(size);
    if (transitionImage.has_value()) {
        ensureBackgroundTarget();
        if (transition_ != nullptr) {
            const sf::Texture texture(*transitionImage);
            sf::Sprite sprite(texture);
            const sf::Vector2u sourceSize = texture.getSize();
            if (sourceSize.x > 0 && sourceSize.y > 0) {
                sprite.setScale({static_cast<float>(size.x) /
                                     static_cast<float>(sourceSize.x),
                                 static_cast<float>(size.y) /
                                     static_cast<float>(sourceSize.y)});
                transition_->clear(sf::Color::Transparent);
                transition_->draw(sprite, sf::BlendNone);
                transition_->display();
            }
        }
    }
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
    captureBackgroundOnStart_ = false;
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
    transitionTempTexture_.reset();
    transitionOutputTexture_.reset();
    transitionMaskTexture_.reset();
    targetSize_ = {};
    shuttingDown_ = false;
}

}  // namespace ludork::global::system_impl

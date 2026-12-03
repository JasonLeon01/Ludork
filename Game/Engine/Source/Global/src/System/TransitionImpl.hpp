#pragma once

#include <Runtime/Async/AsyncOperation.hpp>

#include <SFML/Graphics.hpp>
#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace ludork::global::system_impl {

class TransitionImpl {
public:
    std::shared_ptr<AsyncOperation> setTransition(
        const std::shared_ptr<sf::Texture>& transitionResource,
        float transitionTime);
    std::shared_ptr<AsyncOperation> freezeTransitionBackground();
    bool isTransitionBackgroundFrozen();
    bool isTransitionBackgroundFreezePending();
    void cancelTransitionBackgroundFreeze();
    std::shared_ptr<AsyncOperation> requestTransition(
        std::optional<std::string> transitionName, float transitionTime);
    void cancelPendingTransition();
    bool isTransitionPending();
    bool isInTransition();
    void applyPendingTransition();
    void initializeTargets(const sf::Vector2u& size);
    void setFallbackBackgroundProvider(
        std::function<std::optional<sf::Sprite>()> provider);
    void prepareTransition();
    void capturePendingBackground();
    void beginFrame();
    void advance(float deltaTime);
    void compose(const sf::Sprite& source, sf::RenderTarget& target);
    void finishComposition();
    void recordPresentation(bool submitted);
    void completeFrame(bool hasTargets);
    void initializeGraphics();
    void rebuildTargets(const sf::Vector2u& size);
    void reset();
    void shutdown() noexcept;

private:
    void ensureBackgroundTarget();
    void ensureTransitionTargets();
    void captureBackground(const sf::Sprite& source);
    void startTransition(const std::shared_ptr<sf::Texture>& resource,
                         float duration);
    std::thread::id renderThread_;
    bool shadersAvailable_ = false;
    std::vector<std::shared_ptr<sf::Texture>> pendingMasks_;
    bool captureBackgroundOnStart_ = false;
    std::shared_ptr<AsyncOperation> freezeOnStart_;
    std::shared_ptr<AsyncOperation> transitionOperation_;
    std::shared_ptr<AsyncOperation> freezeOperation_;
    bool freezeCompleted_ = false;
    float advanceElapsed(float elapsed, float duration, float deltaTime);
    bool isComplete(float elapsed, float duration);
    void cacheTransitionBackground();
    struct PendingTransition {
        std::optional<std::string> name;
        float time = 1.0f;
    };
    bool isShuttingDown() const noexcept;
    std::shared_ptr<AsyncOperation> createTransitionOperation();
    std::shared_ptr<AsyncOperation> exchangeTransition(
        std::optional<PendingTransition> pending,
        std::shared_ptr<AsyncOperation> operation);
    sf::Vector2u targetSize_{};
    std::function<std::optional<sf::Sprite>()> fallbackBackgroundProvider_;
    bool lastOutputValid_ = false;
    std::unique_ptr<sf::RenderTexture> transition_;
    std::unique_ptr<sf::RenderTexture> transitionTempTexture_;
    std::unique_ptr<sf::RenderTexture> transitionOutputTexture_;
    std::unique_ptr<sf::RenderTexture> transitionMaskTexture_;
    std::optional<sf::Sprite> transitionSprite_;
    std::optional<sf::Sprite> transitionOutputSprite_;
    std::shared_ptr<sf::Shader> transitionShader_;
    std::shared_ptr<sf::Texture> transitionResource_;
    bool inTransition_ = false;
    float transitionTimeCount_ = 0.0f;
    float transitionTime_ = 0.0f;
    std::size_t transitionRevision_ = 0;
    std::size_t composedTransitionRevision_ = 0;
    enum class FinalFrame {
        None,
        Composed,
        Presented
    };
    FinalFrame finalFrame_ = FinalFrame::None;
    bool transitionFrozen_ = false;
    bool transitionFreezePending_ = false;
    bool shuttingDown_ = false;
    std::optional<PendingTransition> pendingTransition_;
    std::mutex transitionMutex_;
};

TransitionImpl& transitionImpl();

}  // namespace ludork::global::system_impl

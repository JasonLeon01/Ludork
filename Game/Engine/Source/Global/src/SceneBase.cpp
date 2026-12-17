#include <Transition.hpp>
#include <SceneManager.hpp>
#include <Graphics.hpp>
#include <Display.hpp>
#include <SceneBase.hpp>
#include <Manager/TimerEntry.hpp>

#include "SceneBase/LifecycleImpl.hpp"
#include "SceneBase/LogicImpl.hpp"
#include "SceneBase/TimerImpl.hpp"
#include "System/Diagnostics/PerformanceProfiler.hpp"

#include <Input/InputService.hpp>
#include <LuaError.hpp>
#include <Manager/AudioManager.hpp>
#include <Manager/TextureManager.hpp>
#include <Runtime/RuntimeReflection.hpp>
#include <RuntimeSession.hpp>
#include <SFML/Config.hpp>
#include <SFML/System/Sleep.hpp>
#include <System.hpp>
#include <Utils/EventBus.hpp>
#include <VideoPlayback.hpp>
#include <BackgroundTask.hpp>

#ifdef SFML_SYSTEM_EMSCRIPTEN
#include <emscripten/html5.h>
#endif

#include <algorithm>
#include <chrono>
#include <exception>
#include <stdexcept>
#include <utility>

using ludork::global::scene_base_impl::durationMilliseconds;

#ifdef SFML_SYSTEM_EMSCRIPTEN
namespace {

bool canAdvanceWebScene(bool focused, bool gainedFocus) {
    // A visible WebView can start the game before it grants the canvas input
    // focus.
    static bool hasReceivedFocus = false;
    hasReceivedFocus = hasReceivedFocus || focused || gainedFocus;
    EmscriptenVisibilityChangeEvent visibility{};
    emscripten_get_visibility_status(&visibility);
    return !visibility.hidden && (focused || !hasReceivedFocus);
}

}  // namespace
#endif

SceneBase::SceneBase()
    : uiManager_(std::make_shared<UIManager>()),
      emitterScheduler_(std::make_shared<EmitterScheduler>()),
      commonTipParticleSystem_(std::make_shared<ParticleSystem>()),
      commonTipController_(
          std::make_shared<CommonTipController>(commonTipParticleSystem_)),
      lifecycleImpl_(
          std::make_unique<ludork::global::scene_base_impl::LifecycleImpl>()) {}

SceneBase::~SceneBase() {
    systemShutdown();
}

std::shared_ptr<UIManager> SceneBase::getUIManager() const {
    return uiManager_;
}

std::shared_ptr<EmitterScheduler> SceneBase::getEmitterScheduler() const {
    return emitterScheduler_;
}

void SceneBase::setEmitterMap(const std::shared_ptr<GameMapBase>& map) {
    const std::lock_guard lock(logicDataMutex_);
    if (const std::shared_ptr<GameMapBase> previous = emitterMap_.lock();
        previous != nullptr && previous != map) {
        previous->releaseEmitters();
        previous->releaseBillboards();
    }
    emitterMap_ = ludork::runtime::detail::canonicalRuntimeOwner(map);
}

std::shared_ptr<AsyncOperation> SceneBase::addTimer(float interval,
                                                    RuntimeIdentityPtr task,
                                                    RuntimeValue::Array params,
                                                    bool blocking) {
    const std::shared_ptr<TimerEntry> entry = std::make_shared<TimerEntry>(
        interval, std::move(task), std::move(params), blocking);
    entry->operation = AsyncOperation::create();
    const std::weak_ptr<TimerEntry> weakEntry = entry;
    entry->operation->onCancelled([weakEntry]() {
        if (const std::shared_ptr<TimerEntry> active = weakEntry.lock()) {
            active->cancel();
        }
    });
    {
        const std::lock_guard lock(logicDataMutex_);
        timerEntries_.push_back(entry);
        if (entry->blocking) {
            ++blockingTimerCount_;
        }
    }
    return entry->operation;
}

std::shared_ptr<AsyncOperation> SceneBase::addTimer(float interval,
                                                    RuntimeIdentityPtr task,
                                                    bool blocking) {
    return addTimer(interval, std::move(task), {}, blocking);
}

void SceneBase::cancelTimers() {
    const std::lock_guard lock(logicDataMutex_);
    for (const std::shared_ptr<TimerEntry>& entry : timerEntries_) {
        entry->cancel();
    }
    timerEntries_.clear();
    blockingTimerCount_ = 0;
}

bool SceneBase::isInputBlocked() const {
    const std::lock_guard lock(logicDataMutex_);
    return blockingTimerCount_ > 0 || inputService().isInputCaptured();
}

void SceneBase::addAnim(const std::shared_ptr<Animation>& anim) {
    if (anim == nullptr) {
        throw std::invalid_argument("Animation cannot be null");
    }
    const std::lock_guard lock(logicDataMutex_);
    animations_.push_back(anim);
}

std::vector<std::shared_ptr<Animation>> SceneBase::getAnims() const {
    const std::lock_guard lock(logicDataMutex_);
    return animations_;
}

void SceneBase::removeAnim(const std::shared_ptr<Animation>& anim) {
    const std::lock_guard lock(logicDataMutex_);
    const auto iterator =
        std::find(animations_.begin(), animations_.end(), anim);
    if (iterator == animations_.end()) {
        throw std::invalid_argument("Animation not found");
    }
    animations_.erase(iterator);
}

void SceneBase::clearAnims() {
    std::vector<std::shared_ptr<Animation>> animations;
    {
        const std::lock_guard lock(logicDataMutex_);
        animations.swap(animations_);
    }
}

void SceneBase::addCommonTip(const std::string& text) {
    std::shared_ptr<CommonTipController> controller;
    {
        const std::lock_guard lock(logicDataMutex_);
        controller = commonTipController_;
    }
    if (controller != nullptr) {
        controller->addTip(text);
    }
}

void SceneBase::systemMain() {
    ludork::standard::LuaExecutionPause luaExecutionPause;
    if (!lifecycleImpl_->tryStartMain()) {
        return;
    }
    std::exception_ptr failure;
    try {
        systemEnter();
        if (!lifecycleImpl_->isDestroyed()) {
            TimeManager::update();
        }
        std::uint64_t logicVideoSequence = getVideoPlaybackCompletionSequence();
        bool suspended = false;
        while (!shouldStopFrame()) {
#ifdef __EMSCRIPTEN__
            const ludork::standard::BackgroundTask::FrameBudget
                backgroundBudget;
#endif
            ludork::standard::BackgroundTask::pollFrameTasks();
            PerformanceProfiler::beginMainFrame();
            const bool profile = PerformanceProfiler::isEnabled();
            MainFramePerformanceMeasurement measurement;
            std::chrono::steady_clock::time_point phaseStart;
            if (profile) {
                measurement.start = std::chrono::steady_clock::now();
                phaseStart = measurement.start;
            }
            processPendingVideoPlayback();
            if (shouldStopFrame()) {
                break;
            }
            if (!suspended) {
                System::updateRuntime();
            }
            if (shouldStopFrame()) {
                break;
            }
            if (profile) {
                const auto phaseEnd = std::chrono::steady_clock::now();
                measurement.runtimeMilliseconds =
                    durationMilliseconds(phaseEnd - phaseStart);
                phaseStart = phaseEnd;
            }
            bool resumed = false;
#ifdef SFML_SYSTEM_EMSCRIPTEN
            bool dispatchSceneInput = false;
#else
            constexpr bool dispatchSceneInput = true;
#endif
            if (const std::shared_ptr<sf::RenderWindow> window =
                    Display::getWindow();
                window != nullptr) {
                inputService().update(*window);
#ifdef SFML_SYSTEM_EMSCRIPTEN
                dispatchSceneInput = inputService().isFocused();
#endif
            }
            if (shouldStopFrame()) {
                break;
            }
#if defined(SFML_SYSTEM_ANDROID) || defined(SFML_SYSTEM_IOS) || \
    defined(SFML_SYSTEM_HARMONY) || defined(SFML_SYSTEM_EMSCRIPTEN)
#ifdef SFML_SYSTEM_EMSCRIPTEN
            const bool active = canAdvanceWebScene(
                dispatchSceneInput, inputService().isFocusGained());
#else
            const bool active = inputService().isFocused();
#endif
            resumed = active && (suspended || inputService().isFocusLost());
            suspended = !active;
            if (suspended) {
                TimeManager::update();
                sf::sleep(sf::milliseconds(10));
                continue;
            }
            if (resumed) {
                TimeManager::update();
                fixedAccumulator_ = 0.0f;
                if (PerformanceProfiler::isEnabled()) {
                    PerformanceProfiler::setEnabled(true);
                }
            }
#endif
            if (uiManager_ != nullptr) {
                uiManager_->refreshDisplayScale();
            }
            if (dispatchSceneInput) {
                systemInput();
            }
            if (shouldStopFrame()) {
                break;
            }
            if (profile) {
                const auto phaseEnd = std::chrono::steady_clock::now();
                measurement.inputMilliseconds =
                    durationMilliseconds(phaseEnd - phaseStart);
                phaseStart = phaseEnd;
            }
            const std::shared_ptr<sf::RenderWindow> uploadWindow =
                TextureManager::hasReadyUploads() ? Display::getWindow()
                                                  : nullptr;
            if (uploadWindow != nullptr) {
                if (!uploadWindow->setActive(true)) {
                    throw std::runtime_error(
                        "Failed to activate the texture upload context");
                }
                TextureManager::pumpUploads();
                if (shouldStopFrame()) {
                    break;
                }
            }
            if (profile) {
                const auto phaseEnd = std::chrono::steady_clock::now();
                measurement.textureUploadMilliseconds =
                    durationMilliseconds(phaseEnd - phaseStart);
                measurement.textureStreaming = TextureManager::getStatistics();
                phaseStart = phaseEnd;
            }
            TimeManager::update();
            float deltaTime =
                resumed ? 0.0f : TimeManager::getDeltaTime().asSeconds();
            const auto beforeLogic = getVideoPlaybackCompletionSequence();
            if (logicVideoSequence != beforeLogic) {
                deltaTime = 0.0f;
                fixedAccumulator_ = 0.0f;
            }
            const auto logicStart =
                profile ? std::chrono::steady_clock::now()
                        : std::chrono::steady_clock::time_point{};
            const LogicStepPerformance step = runLogicStep(deltaTime, profile);
            if (profile) {
                const auto logicEnd = std::chrono::steady_clock::now();
                step.record(logicStart, logicEnd);
                measurement.runtimeMilliseconds +=
                    durationMilliseconds(logicEnd - logicStart);
                phaseStart += logicEnd - logicStart;
            }
            logicVideoSequence = getVideoPlaybackCompletionSequence();
            if (beforeLogic != logicVideoSequence) {
                TimeManager::update();
                fixedAccumulator_ = 0.0f;
                deltaTime = 0.0f;
            }
            if (shouldStopFrame()) {
                break;
            }
            if (uiManager_ != nullptr) {
                uiManager_->logicHandle(deltaTime);
            }
            if (shouldStopFrame()) {
                break;
            }
            updateCommonTipOverlay(deltaTime);
            if (emitterScheduler_ != nullptr) {
                emitterScheduler_->beginFrame();
                {
                    const std::lock_guard lock(logicDataMutex_);
                    if (const std::shared_ptr<GameMapBase> map =
                            emitterMap_.lock()) {
                        map->collectEmitters(*emitterScheduler_);
                    }
                }
                if (uiManager_ != nullptr) {
                    uiManager_->collectEmitters(*emitterScheduler_);
                }
                if (emitterScheduler_->needsGraphicsContext()) {
                    if (const std::shared_ptr<sf::RenderWindow> window =
                            Display::getWindow();
                        window != nullptr && !window->setActive(true)) {
                        throw std::runtime_error(
                            "Failed to activate the emitter graphics "
                            "context");
                    }
                    emitterScheduler_->advance(
                        deltaTime,
                        [](const std::string& asset,
                           const std::optional<sf::Vector2f>& source) {
                            AudioManager::playSoundAt(asset, source);
                        });
                }
            }
            if (profile) {
                const auto phaseEnd = std::chrono::steady_clock::now();
                measurement.uiUpdateMilliseconds =
                    durationMilliseconds(phaseEnd - phaseStart);
                phaseStart = phaseEnd;
            }
            Graphics::clearCanvas();
            _renderHandle(deltaTime);
            if (shouldStopFrame()) {
                break;
            }
            Graphics::presentSceneFrame();
            if (profile) {
                const auto phaseEnd = std::chrono::steady_clock::now();
                measurement.renderMilliseconds =
                    durationMilliseconds(phaseEnd - phaseStart);
            }
            if (shouldStopFrame()) {
                break;
            }
            if (profile) {
                phaseStart = std::chrono::steady_clock::now();
            }
            ludork::standard::dispatchLuaCallback("Scene.onLateTick", [&] {
                onLateTick(deltaTime);
            });
            if (profile) {
                const auto phaseEnd = std::chrono::steady_clock::now();
                measurement.lateUpdateMilliseconds =
                    durationMilliseconds(phaseEnd - phaseStart);
            }
            if (shouldStopFrame()) {
                break;
            }
            if (commonTipParticleSystem_ != nullptr) {
                if (profile) {
                    phaseStart = std::chrono::steady_clock::now();
                }
                commonTipParticleSystem_->onLateTick(deltaTime);
                if (profile) {
                    const auto phaseEnd = std::chrono::steady_clock::now();
                    measurement.uiUpdateMilliseconds +=
                        durationMilliseconds(phaseEnd - phaseStart);
                }
            }
            if (profile) {
                phaseStart = std::chrono::steady_clock::now();
            }
            Graphics::completeFrame();
            if (profile) {
                measurement.targetFps = Display::getFrameRate();
                const auto phaseEnd = std::chrono::steady_clock::now();
                measurement.renderMilliseconds +=
                    durationMilliseconds(phaseEnd - phaseStart);
            }
            if (profile) {
                phaseStart = std::chrono::steady_clock::now();
            }
            AudioManager::update();
            if (profile) {
                measurement.end = std::chrono::steady_clock::now();
                measurement.audioMilliseconds =
                    durationMilliseconds(measurement.end - phaseStart);
                PerformanceProfiler::recordMainFrame(measurement);
            }
        }
    } catch (...) {
        failure = std::current_exception();
    }
    try {
        systemQuit();
    } catch (...) {
        if (failure == nullptr) {
            failure = std::current_exception();
        }
    }
    lifecycleImpl_->finishMain();

    try {
        SceneManager::drainRetiredScenes();
    } catch (...) {
        if (failure == nullptr) {
            failure = std::current_exception();
        }
    }
    if (failure != nullptr) {
        std::rethrow_exception(failure);
    }
}

void SceneBase::systemEnter() {
    if (lifecycleImpl_->isDestroyed()) {
        return;
    }
    if (!lifecycleImpl_->isCreated()) {
        onCreate();
        lifecycleImpl_->markCreated();
    }
    if (lifecycleImpl_->isEntered()) {
        return;
    }
    lifecycleImpl_->markEntered();
    inputService().resetVirtualJoystickMovement();
    fixedAccumulator_ = 0.0f;
    onEnter();
}

void SceneBase::systemQuit() {
    lifecycleImpl_->requestStop();
    if (!lifecycleImpl_->isEntered()) {
        return;
    }
    lifecycleImpl_->markExited();
    inputService().resetVirtualJoystickMovement();
    cancelTimers();
    onQuit();
}

void SceneBase::systemDestroy() {
    if (lifecycleImpl_->isDestroyed()) {
        return;
    }
    std::exception_ptr failure;
    try {
        systemQuit();
    } catch (...) {
        failure = std::current_exception();
    }
    lifecycleImpl_->markDestroyed();
    if (lifecycleImpl_->isCreated()) {
        try {
            onDestroy();
        } catch (...) {
            if (failure == nullptr) {
                failure = std::current_exception();
            }
        }
    }
    clearRuntimeState();
    if (failure != nullptr) {
        std::rethrow_exception(failure);
    }
}

void SceneBase::systemShutdown() noexcept {
    lifecycleImpl_->requestStop();
    lifecycleImpl_->shutdown();
    clearRuntimeState();
}

bool SceneBase::systemIsRunning() const noexcept {
    return lifecycleImpl_->isRunning();
}

void SceneBase::systemInput() {
    if (lifecycleImpl_->isEntered() && !lifecycleImpl_->isDestroyed() &&
        !inputService().isInputCaptured()) {
        ludork::standard::dispatchLuaCallback("Scene.onInput", [&] {
            onInput();
        });
    }
}

void SceneBase::onEnter() {
    Transition::setTransition();
}

void SceneBase::onQuit() {}

void SceneBase::onCreate() {}

void SceneBase::onInput() {}

void SceneBase::onTick(float deltaTime) {
    static_cast<void>(deltaTime);
}

void SceneBase::onLateTick(float deltaTime) {
    static_cast<void>(deltaTime);
}

void SceneBase::onFixedTick(float fixedDelta) {
    static_cast<void>(fixedDelta);
}

void SceneBase::onDestroy() {}

void SceneBase::_drawSceneAnims() {
    const std::vector<std::shared_ptr<Animation>> snapshot = getAnims();
    for (const std::shared_ptr<Animation>& animation : snapshot) {
        if (animation != nullptr) {
            Graphics::draw(*animation);
        }
    }
}

void SceneBase::_drawCommonTipOverlay() {
    Graphics::setWindowDefaultView();
    if (commonTipParticleSystem_ != nullptr) {
        Graphics::draw(*commonTipParticleSystem_);
    }
}

void SceneBase::_renderHandle(float deltaTime) {
    _drawSceneAnims();
    if (uiManager_ != nullptr) {
        uiManager_->renderHandle(deltaTime, [this]() {
            _drawCommonTipOverlay();
        });
    }
}

void SceneBase::logicHandle(float deltaTime) {
    if (flushEvents() != 0 && shouldStopFrame()) {
        return;
    }
    std::vector<std::shared_ptr<TimerEntry>> readyTimers;
    std::vector<std::shared_ptr<Animation>> animationSnapshot;
    {
        const std::lock_guard lock(logicDataMutex_);
        readyTimers = ludork::global::scene_base_impl::advanceTimers(
            timerEntries_, deltaTime, blockingTimerCount_);
        animationSnapshot = animations_;
    }
    for (const std::shared_ptr<TimerEntry>& entry : readyTimers) {
        if (!entry->isCancelled() && entry->task != nullptr) {
            if (!ludork::standard::dispatchLuaCallback("Scene timer", [&] {
                    runtimeReflection().invoke(
                        ludork::runtime::reference::intern(
                            RuntimeValue(entry->task)),
                        entry->params);
                })) {
                entry->cancel();
            }
        }
        if (!entry->isCancelled()) {
            entry->operation->complete(RuntimeValue(true));
        }
        entry->task.reset();
        entry->params.clear();
        if (shouldStopFrame()) {
            return;
        }
    }
    {
        const std::lock_guard lock(logicDataMutex_);
        std::erase_if(timerEntries_, [&readyTimers](const auto& entry) {
            return std::find(readyTimers.begin(), readyTimers.end(), entry) !=
                   readyTimers.end();
        });
    }
    std::vector<std::shared_ptr<Animation>> finishedAnimations;
    std::vector<std::shared_ptr<Animation>> activeAnimations;
    for (const std::shared_ptr<Animation>& animation : animationSnapshot) {
        if (animation == nullptr || animation->isFinished()) {
            finishedAnimations.push_back(animation);
        } else {
            activeAnimations.push_back(animation);
        }
    }
    {
        const std::lock_guard lock(logicDataMutex_);
        std::erase_if(
            animations_, [&finishedAnimations](const auto& animation) {
                return std::find(finishedAnimations.begin(),
                                 finishedAnimations.end(),
                                 animation) != finishedAnimations.end();
            });
    }
    for (const std::shared_ptr<Animation>& animation : activeAnimations) {
        animation->update(deltaTime);
    }
}

void SceneBase::updateCommonTipOverlay(float deltaTime) {
    std::shared_ptr<CommonTipController> controller;
    std::shared_ptr<ParticleSystem> particleSystem;
    {
        const std::lock_guard lock(logicDataMutex_);
        controller = commonTipController_;
        particleSystem = commonTipParticleSystem_;
    }
    if (controller != nullptr) {
        controller->onTick(deltaTime);
    }
    if (particleSystem != nullptr) {
        particleSystem->onTick(deltaTime);
    }
}

void SceneBase::fixedLogicHandle(float fixedDelta) {
    if (uiManager_ != nullptr) {
        uiManager_->fixedLogicHandle(fixedDelta);
    }
}

void SceneBase::releaseBlockingTimer(const std::shared_ptr<TimerEntry>& entry) {
    if (entry == nullptr || !entry->blocking) {
        return;
    }
    entry->blocking = false;
    blockingTimerCount_ = std::max(0, blockingTimerCount_ - 1);
}

SceneBase::LogicStepPerformance SceneBase::runLogicStep(float deltaTime,
                                                        bool profile) {
    LogicStepPerformance performance;
    std::chrono::steady_clock::time_point phaseStart;
    if (profile) {
        phaseStart = std::chrono::steady_clock::now();
    }
    ludork::standard::dispatchLuaCallback("Scene.onTick", [&] {
        onTick(deltaTime);
    });
    if (profile) {
        const auto phaseEnd = std::chrono::steady_clock::now();
        performance.sceneTickMilliseconds =
            durationMilliseconds(phaseEnd - phaseStart);
        phaseStart = phaseEnd;
    }
    if (shouldStopFrame()) {
        return performance;
    }
    logicHandle(deltaTime);
    if (profile) {
        const auto phaseEnd = std::chrono::steady_clock::now();
        performance.maintenanceMilliseconds =
            durationMilliseconds(phaseEnd - phaseStart);
    }
    fixedStep_ = ludork::global::scene_base_impl::fixedStepForFrameRate(
        Display::getFrameRate());
    fixedAccumulator_ += deltaTime;
    while (fixedAccumulator_ >= fixedStep_ &&
           performance.fixedSteps < maxFixedSteps_ && !shouldStopFrame()) {
        if (profile) {
            phaseStart = std::chrono::steady_clock::now();
        }
        ludork::standard::dispatchLuaCallback("Scene.onFixedTick", [&] {
            onFixedTick(fixedStep_);
        });
        if (profile) {
            const auto phaseEnd = std::chrono::steady_clock::now();
            performance.fixedTickMilliseconds +=
                durationMilliseconds(phaseEnd - phaseStart);
            phaseStart = std::chrono::steady_clock::now();
        }
        ++performance.fixedSteps;
        fixedAccumulator_ -= fixedStep_;
        if (shouldStopFrame()) {
            break;
        }
        fixedLogicHandle(fixedStep_);
        if (profile) {
            const auto phaseEnd = std::chrono::steady_clock::now();
            performance.maintenanceMilliseconds +=
                durationMilliseconds(phaseEnd - phaseStart);
        }
    }
    return performance;
}

void SceneBase::LogicStepPerformance::record(
    std::chrono::steady_clock::time_point start,
    std::chrono::steady_clock::time_point end) const {
    LogicTickPerformanceMeasurement measurement;
    measurement.start = start;
    measurement.end = end;
    measurement.sceneTickMilliseconds = sceneTickMilliseconds;
    measurement.maintenanceMilliseconds = maintenanceMilliseconds;
    measurement.fixedTickMilliseconds = fixedTickMilliseconds;
    measurement.fixedSteps = fixedSteps;
    PerformanceProfiler::recordLogicTick(measurement);
}

bool SceneBase::shouldStopFrame() const {
    return lifecycleImpl_->isStopping() || !System::isActive() ||
           SceneManager::hasPendingSceneOperations() ||
           SceneManager::getScene().get() != this;
}

void SceneBase::clearRuntimeState() noexcept {
    std::vector<std::shared_ptr<TimerEntry>> timerEntries;
    std::vector<std::shared_ptr<Animation>> animations;
    std::shared_ptr<CommonTipController> commonTipController;
    std::shared_ptr<ParticleSystem> commonTipParticleSystem;
    std::shared_ptr<UIManager> uiManager;
    {
        const std::lock_guard lock(logicDataMutex_);
        timerEntries.swap(timerEntries_);
        for (const std::shared_ptr<TimerEntry>& entry : timerEntries) {
            entry->cancel();
        }
        animations.swap(animations_);
        commonTipController = std::move(commonTipController_);
        commonTipParticleSystem = std::move(commonTipParticleSystem_);
        uiManager = std::move(uiManager_);
        if (const std::shared_ptr<GameMapBase> map = emitterMap_.lock()) {
            map->releaseEmitters();
            map->releaseBillboards();
        }
        emitterMap_.reset();
        if (emitterScheduler_ != nullptr) {
            if (const std::shared_ptr<sf::RenderWindow> window =
                    Display::getWindow()) {
                static_cast<void>(window->setActive(true));
            }
            emitterScheduler_->shutdown();
            emitterScheduler_.reset();
        }
        blockingTimerCount_ = 0;
    }
}

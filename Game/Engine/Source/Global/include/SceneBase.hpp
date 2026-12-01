#pragma once

#include <Manager/TimerEntry.hpp>
#include <SceneTiming.hpp>

#include <CoreMinimal.hpp>

#include <Animation.hpp>
#include <CustomParticles/CommonTipController.hpp>
#include <Manager/TimeManager.hpp>
#include <Particles/ParticleSystem.hpp>
#include <System/SceneRuntime.hpp>
#include <UIManager.hpp>
#include <Emitters/EmitterScheduler.hpp>
#include <GameMapBase.hpp>

#include <chrono>
#include <exception>
#include <mutex>
#include <thread>

namespace ludork::global::scene_base_impl {
class LifecycleImpl;
}

BIND_CLASS(bind_bases = false, cast_bases = {"SceneRuntime"}, callbacks = true)
class SceneBase : public SceneRuntime {
public:
    LUDORK_CAST_DERIVED(SceneBase, SceneRuntime)

    BIND_INIT()
    SceneBase();
    ~SceneBase() override;

    BIND_METHOD(Pure = true)
    std::shared_ptr<UIManager> getUIManager() const;

    std::shared_ptr<EmitterScheduler> getEmitterScheduler() const;

    BIND_METHOD(metadata = false)
    void setEmitterMap(const std::shared_ptr<GameMapBase>& map);

    BIND_METHOD(nonnull_return = true, latent(TimeUp = true),
                defaults = {nil, nil, {}, false},
                parameter_types = {float, function, any[], bool})
    std::shared_ptr<AsyncOperation> addTimer(float interval,
                                             RuntimeIdentityPtr task = {},
                                             RuntimeValue::Array params = {},
                                             bool blocking = false);

    BIND_METHOD(metadata = false, nonnull_return = true)
    std::shared_ptr<AsyncOperation> addTimer(float interval,
                                             RuntimeIdentityPtr task,
                                             bool blocking);

    BIND_METHOD(metadata = false)
    void cancelTimers();

    BIND_METHOD(Pure = true, returns = "blocked")
    bool isInputBlocked() const;

    BIND_METHOD(outpins(default = nil))
    void addAnim(const std::shared_ptr<Animation>& anim);

    BIND_METHOD(Pure = true, returns = "anims")
    std::vector<std::shared_ptr<Animation>> getAnims() const;

    BIND_METHOD(outpins(default = nil))
    void removeAnim(const std::shared_ptr<Animation>& anim);

    BIND_METHOD(outpins(default = nil))
    void clearAnims();

    BIND_METHOD(outpins(default = nil))
    void addCommonTip(const std::string& text);

protected:
    BIND_METHOD()
    virtual void onEnter();

    BIND_METHOD()
    virtual void onQuit();

    BIND_METHOD()
    virtual void onCreate();

    BIND_METHOD()
    virtual void onInput();

    BIND_METHOD()
    virtual void onTick(float deltaTime);

    BIND_METHOD()
    virtual void onLateTick(float deltaTime);

    BIND_METHOD()
    virtual void onFixedTick(float fixedDelta);

    BIND_METHOD()
    virtual void onDestroy();

    BIND_METHOD(metadata = false)
    virtual void _drawSceneAnims();

    BIND_METHOD(metadata = false)
    virtual void _drawCommonTipOverlay();

    BIND_METHOD(metadata = false)
    virtual void _renderHandle(float deltaTime);

private:
#ifdef LUDORK_SCENE_LOGIC_WORKER
    using LogicDataMutex = std::recursive_timed_mutex;
#else
    using LogicDataMutex = std::recursive_mutex;
#endif

    static constexpr float DefaultFixedStep =
        1.0f / ludork::global::scene_timing::DefaultLogicFrameRate;

    static constexpr std::chrono::milliseconds PausedPollInterval{20};

    struct LogicStepPerformance {
        double sceneTickMilliseconds{};
        double maintenanceMilliseconds{};
        double fixedTickMilliseconds{};
        int fixedSteps{};

        void record(std::chrono::steady_clock::time_point start,
                    std::chrono::steady_clock::time_point end,
                    std::chrono::steady_clock::duration idle = {}) const;
    };

    void systemMain() final;
    void systemEnter() final;
    void systemQuit() final;
    void systemDestroy() final;
    void systemShutdown() noexcept final;
    bool systemIsRunning() const noexcept final;
    void systemInput() final;

    void logicHandle(float deltaTime);
    void updateCommonTipOverlay(float deltaTime);
    void fixedLogicHandle(float fixedDelta);
    void releaseBlockingTimer(const std::shared_ptr<TimerEntry>& entry);
    LogicStepPerformance runLogicStep(float deltaTime, bool profile);
    bool shouldStopFrame() const;
    void startLogicThread();
    void stopLogicThread() noexcept;
    void logicLoop();
    std::unique_lock<LogicDataMutex> lockLogicDataForMain();
    std::exception_ptr takeLogicFailure();
    void clearRuntimeState() noexcept;

    float fixedAccumulator_ = 0.0f;
    float fixedStep_ = DefaultFixedStep;
    int maxFixedSteps_ = 5;
    mutable LogicDataMutex logicDataMutex_;
    std::vector<std::shared_ptr<TimerEntry>> timerEntries_;
    std::vector<std::shared_ptr<Animation>> animations_;
    std::shared_ptr<UIManager> uiManager_;
    std::shared_ptr<EmitterScheduler> emitterScheduler_;
    std::weak_ptr<GameMapBase> emitterMap_;
    std::shared_ptr<ParticleSystem> commonTipParticleSystem_;
    std::shared_ptr<CommonTipController> commonTipController_;
    int blockingTimerCount_ = 0;
    std::thread logicThread_;
    std::mutex logicFailureMutex_;
    std::exception_ptr logicFailure_;
    std::unique_ptr<ludork::global::scene_base_impl::LifecycleImpl>
        lifecycleImpl_;
};

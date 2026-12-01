#include "LifecycleImpl.hpp"

#include <SceneTiming.hpp>
#include <VideoPlayback.hpp>

namespace ludork::global::scene_base_impl {

bool LifecycleImpl::tryStartMain() noexcept {
    return !destroyed_ && !mainRunning_.exchange(true);
}

void LifecycleImpl::finishMain() noexcept {
    mainRunning_.store(false);
}

bool LifecycleImpl::isRunning() const noexcept {
    return mainRunning_.load();
}

bool LifecycleImpl::isCreated() const noexcept {
    return created_;
}

bool LifecycleImpl::isEntered() const noexcept {
    return entered_;
}

bool LifecycleImpl::isDestroyed() const noexcept {
    return destroyed_;
}

void LifecycleImpl::markCreated() noexcept {
    created_ = true;
}

void LifecycleImpl::markEntered() noexcept {
    entered_ = true;
    stopping_.store(false);
    suspended_.store(false);
    logicTimeResetPending_.store(false);
}

void LifecycleImpl::markExited() noexcept {
    entered_ = false;
}

void LifecycleImpl::markDestroyed() noexcept {
    destroyed_ = true;
}

void LifecycleImpl::shutdown() noexcept {
    entered_ = false;
    destroyed_ = true;
}

void LifecycleImpl::requestStop() noexcept {
    {
        const std::lock_guard lock(workerMutex_);
        stopping_.store(true);
    }
    workerChanged_.notify_all();
}

void LifecycleImpl::resetStop() noexcept {
    stopping_.store(false);
}

bool LifecycleImpl::isStopping() const noexcept {
    return stopping_.load();
}

void LifecycleImpl::startWorker() {
    const std::lock_guard lock(workerMutex_);
    workerExited_ = false;
    mainWaitingForData_ = false;
    waitingForFrame_ = false;
    framePending_ = false;
}

void LifecycleImpl::finishWorker() {
    {
        const std::lock_guard lock(workerMutex_);
        workerExited_ = true;
        framePending_ = false;
    }
    workerChanged_.notify_all();
}

bool LifecycleImpl::submitFrame(bool unlimited) {
    {
        const std::lock_guard lock(workerMutex_);
        if (workerExited_ || isStopping() ||
            (!unlimited && !waitingForFrame_)) {
            return false;
        }
        framePending_ = unlimited;
        waitingForFrame_ = false;
    }
    workerChanged_.notify_all();
    return unlimited;
}

LifecycleImpl::TickMode LifecycleImpl::nextTickMode(int frameRate) {
    const std::lock_guard lock(workerMutex_);
    if (framePending_) {
        return TickMode::Frame;
    }
    if (frameRate != 0) {
        return TickMode::Timed;
    }
    waitingForFrame_ = true;
    return TickMode::WaitForFrame;
}

void LifecycleImpl::waitForFrame() {
    std::unique_lock lock(workerMutex_);
    workerChanged_.wait(lock, [this] {
        return !waitingForFrame_ || isStopping();
    });
}

void LifecycleImpl::completeFrame() {
    {
        const std::lock_guard lock(workerMutex_);
        framePending_ = false;
    }
    workerChanged_.notify_all();
}

void LifecycleImpl::setMainWaitingForData(bool waiting) {
    {
        const std::lock_guard lock(workerMutex_);
        mainWaitingForData_ = waiting;
    }
    if (!waiting) {
        workerChanged_.notify_all();
    }
}

void LifecycleImpl::waitForNextTick(
    std::chrono::steady_clock::time_point deadline) {
    std::unique_lock lock(workerMutex_);
    if (std::chrono::steady_clock::now() < deadline) {
        workerChanged_.wait_until(lock, deadline, [this] {
            return isStopping() || framePending_;
        });
    }
    workerChanged_.wait(lock, [this] {
        return !mainWaitingForData_ || isStopping();
    });
}

void LifecycleImpl::waitForWorker() {
    std::unique_lock lock(workerMutex_);
    const auto finished = [this] {
        return workerExited_ || (!isStopping() && !framePending_);
    };
    while (!finished()) {
        lock.unlock();
        processPendingVideoPlayback();
        lock.lock();
        workerChanged_.wait_for(lock, scene_timing::MainWaitInterval, finished);
    }
}

void LifecycleImpl::setSuspended(bool suspended) noexcept {
    if (suspended) {
        logicTimeResetPending_.store(true);
    }
    suspended_.store(suspended);
}

bool LifecycleImpl::isSuspended() const noexcept {
    return suspended_.load();
}

bool LifecycleImpl::takeLogicTimeReset() noexcept {
    return logicTimeResetPending_.exchange(false);
}

}  // namespace ludork::global::scene_base_impl

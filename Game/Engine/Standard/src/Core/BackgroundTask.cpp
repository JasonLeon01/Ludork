#include <BackgroundTask.hpp>
#include "BackgroundTaskImpl.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <exception>
#include <stdexcept>
#include <utility>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
extern "C" int ludorkResumeBackgroundTask(std::function<void()>* work,
                                          std::exception_ptr* failure,
                                          void* bottom, void* top,
                                          char** error);
extern "C" void ludorkYieldBackgroundTask(std::function<void()>* work);

extern "C" EMSCRIPTEN_KEEPALIVE void ludorkBackgroundTaskEntry(
    std::function<void()>* work, std::exception_ptr* failure) {
    try {
        (*work)();
    } catch (...) {
        *failure = std::current_exception();
    }
    *work = {};
}
#else
#include "BatchWorkerScope.hpp"
#endif

namespace ludork::standard {

#ifdef __EMSCRIPTEN__
BackgroundTask::FrameBudget* BackgroundTask::FrameBudget::current_ = nullptr;

BackgroundTask::FrameBudget::FrameBudget() noexcept
    : previous_(std::exchange(current_, this)) {}

BackgroundTask::FrameBudget::~FrameBudget() {
    current_ = previous_;
}

BackgroundTask::Impl* BackgroundTask::Impl::active = nullptr;
std::unique_ptr<BackgroundTask::Impl::Stack> BackgroundTask::Impl::spareStack;

std::vector<std::weak_ptr<BackgroundTask::Impl>>&
BackgroundTask::Impl::tasks() {
    static std::vector<std::weak_ptr<Impl>> value;
    return value;
}

bool BackgroundTask::Impl::runnable() const {
    return !finished &&
           (signal == nullptr || *signal != observed ||
            (deadline != std::chrono::steady_clock::time_point::max() &&
             std::chrono::steady_clock::now() >= deadline));
}

void BackgroundTask::Impl::resume(SliceEnd until) {
    if (running) {
        throw std::logic_error(
            "A background task cannot wait for itself or its caller");
    }
    if (!runnable()) {
        return;
    }
    if (!stack) {
        stack = spareStack ? std::move(spareStack)
                           : std::make_unique_for_overwrite<Stack>();
    }
    Impl* previous = std::exchange(active, this);
    sliceEnd = until;
    running = true;
    char* error = nullptr;
    finished = ludorkResumeBackgroundTask(
                   &work, &failure, stack->bytes.data(),
                   stack->bytes.data() + stack->bytes.size(), &error) != 0;
    active = previous;
    running = false;
    if (error) {
        const std::unique_ptr<char, decltype(&std::free)> message(error,
                                                                  std::free);
        failure = std::make_exception_ptr(std::runtime_error(message.get()));
        work = {};
    }
    if (finished) {
        spareStack = std::move(stack);
        std::erase_if(tasks(), [this](const auto& weak) {
            return weak.lock().get() == this;
        });
        detached.reset();
    }
}

void BackgroundTask::detach() noexcept {
    if (impl_ && !impl_->finished) {
        impl_->detached = impl_;
    }
    impl_.reset();
}
#endif

BackgroundTask::BackgroundTask() noexcept = default;
BackgroundTask::BackgroundTask(std::function<void()> work)
    : impl_(std::make_shared<Impl>()) {
#ifdef __EMSCRIPTEN__
    impl_->work = std::move(work);
    Impl::tasks().push_back(impl_);
#else
    impl_->worker = std::thread([task = impl_, work = std::move(work)] {
        try {
            runWithBatchWorkerScope(work);
        } catch (...) {
            task->failure = std::current_exception();
        }
    });
#endif
}

void BackgroundTask::finish() noexcept {
    if (!joinable()) {
        return;
    }
#ifdef __EMSCRIPTEN__
    if (impl_.get() == Impl::active) {
        detach();
        return;
    }
#else
    if (impl_->worker.get_id() == std::this_thread::get_id()) {
        impl_->worker.detach();
        return;
    }
#endif
    try {
        join();
    } catch (...) {
        if (joinable()) {
#ifdef __EMSCRIPTEN__
            detach();
#else
            impl_->worker.detach();
#endif
        }
    }
}

BackgroundTask::~BackgroundTask() {
    finish();
}
BackgroundTask::BackgroundTask(BackgroundTask&&) noexcept = default;
BackgroundTask& BackgroundTask::operator=(BackgroundTask&& other) noexcept {
    if (this != &other) {
        finish();
        impl_ = std::move(other.impl_);
    }
    return *this;
}

bool BackgroundTask::joinable() const noexcept {
#ifdef __EMSCRIPTEN__
    return impl_ && !impl_->joined;
#else
    return impl_ && impl_->worker.joinable();
#endif
}

void BackgroundTask::join() {
    if (!joinable()) {
        return;
    }
#ifdef __EMSCRIPTEN__
    const auto task = impl_;
    while (!task->finished) {
        task->resume(std::chrono::steady_clock::now() +
                     Impl::Milliseconds(DefaultPollMilliseconds));
        if (!task->finished) {
            poll();
            if (!task->finished) {
                yield();
            }
        }
    }
    task->joined = true;
#else
    const auto task = impl_;
    task->worker.join();
#endif
    if (task->failure) {
        std::rethrow_exception(task->failure);
    }
}

#ifdef __EMSCRIPTEN__
const void* BackgroundTask::currentFiber() noexcept {
    return Impl::active;
}
#endif

bool BackgroundTask::isInTask() noexcept {
#ifdef __EMSCRIPTEN__
    return Impl::active != nullptr;
#else
    return false;
#endif
}

void BackgroundTask::poll(double milliseconds) {
#ifdef __EMSCRIPTEN__
    if (Impl::active != nullptr) {
        return;
    }
    auto& tasks = Impl::tasks();
    std::erase_if(tasks, [](const auto& task) {
        return task.expired();
    });
    const auto first =
        std::find_if(tasks.begin(), tasks.end(), [](const auto& weak) {
            const auto task = weak.lock();
            return task && task->runnable();
        });
    if (first == tasks.end()) {
        return;
    }
    const auto started = std::chrono::steady_clock::now();
    const auto sliceEnd = started + Impl::Milliseconds(milliseconds);
    const std::vector<std::weak_ptr<Impl>> snapshot(first, tasks.end());
    double elapsed = 0;
    for (const auto& weak : snapshot) {
        if (const auto task = weak.lock(); task && !task->finished) {
            task->resume(sliceEnd);
        }
        elapsed = Impl::Milliseconds(std::chrono::steady_clock::now() - started)
                      .count();
        if (elapsed >= milliseconds) {
            const auto position =
                std::find_if(tasks.begin(), tasks.end(), [&](const auto& task) {
                    return !task.owner_before(weak) && !weak.owner_before(task);
                });
            if (position != tasks.end()) {
                std::rotate(tasks.begin(), position + 1, tasks.end());
            }
            break;
        }
    }
    if (FrameBudget::current_) {
        FrameBudget::current_->remainingMilliseconds_ -= elapsed;
    }
#else
    static_cast<void>(milliseconds);
#endif
}

void BackgroundTask::pollFrameTasks() {
#ifdef __EMSCRIPTEN__
    const auto* budget = FrameBudget::current_;
    const double slice = budget ? std::min(budget->remainingMilliseconds_,
                                           DefaultPollMilliseconds)
                                : DefaultPollMilliseconds;
    if (slice > 0) {
        poll(slice);
    }
#endif
}

void BackgroundTask::yield() {
#ifdef __EMSCRIPTEN__
    if (Impl::active != nullptr) {
        ludorkYieldBackgroundTask(&Impl::active->work);
    } else {
        emscripten_sleep(0);
    }
#endif
}

#ifdef __EMSCRIPTEN__
void BackgroundTask::yieldIfNeeded() {
    if (Impl::active &&
        std::chrono::steady_clock::now() >= Impl::active->sliceEnd) {
        yield();
    }
}
#endif

void BackgroundTask::waitUntil(Condition& condition,
                               std::unique_lock<std::mutex>& lock,
                               std::chrono::steady_clock::time_point deadline) {
#ifdef __EMSCRIPTEN__
    Impl* task = Impl::active;
    const auto observed = condition.generation_;
    if (task) {
        task->signal = &condition.generation_;
        task->observed = observed;
        task->deadline = deadline;
    }
    struct Waiting {
        Impl* task;
        std::unique_lock<std::mutex>& lock;
        ~Waiting() {
            if (task) {
                task->signal = nullptr;
            }
            lock.lock();
        }
    };
    lock.unlock();
    const Waiting waiting{task, lock};
    if (!task) {
        poll();
    }
    if (condition.generation_ == observed &&
        (deadline == std::chrono::steady_clock::time_point::max() ||
         std::chrono::steady_clock::now() < deadline)) {
        yield();
    }
#else
    condition.wait_until(lock, deadline);
#endif
}

}  // namespace ludork::standard

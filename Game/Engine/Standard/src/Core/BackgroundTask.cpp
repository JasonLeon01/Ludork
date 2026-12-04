#include <BackgroundTask.hpp>
#include "BackgroundTaskImpl.hpp"

#include <algorithm>
#include <chrono>
#include <exception>
#include <stdexcept>
#include <utility>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#else
#include "BatchWorkerScope.hpp"
#endif

namespace ludork::standard {

#ifdef __EMSCRIPTEN__
BackgroundTask::Impl* BackgroundTask::Impl::active = nullptr;
emscripten_fiber_t BackgroundTask::Impl::mainFiber{};
alignas(16) std::array<std::byte, 65536> BackgroundTask::Impl::mainStack{};

std::vector<std::weak_ptr<BackgroundTask::Impl>>&
BackgroundTask::Impl::tasks() {
    static std::vector<std::weak_ptr<Impl>> value;
    return value;
}

std::unique_ptr<BackgroundTask::Impl::Stacks> BackgroundTask::Impl::spareStacks;

void BackgroundTask::Impl::enter(void* value) {
    auto& task = *static_cast<Impl*>(value);
    try {
        task.work();
    } catch (...) {
        task.failure = std::current_exception();
    }
    task.work = {};
    task.finished = true;
    emscripten_fiber_swap(&task.fiber, task.caller);
    std::terminate();
}

void BackgroundTask::Impl::resume() {
    if (finished) {
        return;
    }
    Impl* previous = active;
    if (previous == this) {
        throw std::logic_error("A background task cannot wait for itself");
    }
    if (!stacks) {
        stacks = spareStacks ? std::move(spareStacks)
                             : std::make_unique_for_overwrite<Stacks>();
        emscripten_fiber_init(&fiber, enter, this, stacks->c.data(),
                              stacks->c.size(), stacks->asyncify.data(),
                              stacks->asyncify.size());
    }
    if (previous == nullptr) {
        emscripten_fiber_init_from_current_context(&mainFiber, mainStack.data(),
                                                   mainStack.size());
    }
    caller = previous == nullptr ? &mainFiber : &previous->fiber;
    active = this;
    emscripten_fiber_swap(caller, &fiber);
    active = previous;
    if (finished) {
        // Release only after swapping back: the fiber's stacks are owned by
        // Impl.
        spareStacks = std::move(stacks);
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
        task->resume();
        if (!task->finished) {
            poll();
            yield();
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
    const auto started = std::chrono::steady_clock::now();
    const auto snapshot = tasks;
    for (const auto& weak : snapshot) {
        if (const auto task = weak.lock(); task && !task->finished) {
            task->resume();
        }
        if (std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - started)
                .count() >= milliseconds) {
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
#else
    static_cast<void>(milliseconds);
#endif
}

void BackgroundTask::yield() {
#ifdef __EMSCRIPTEN__
    if (Impl::active != nullptr) {
        emscripten_fiber_swap(&Impl::active->fiber, Impl::active->caller);
    } else {
        emscripten_sleep(0);
    }
#endif
}

}  // namespace ludork::standard

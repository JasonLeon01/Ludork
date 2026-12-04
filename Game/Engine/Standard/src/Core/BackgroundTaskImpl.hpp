#pragma once

#include <BackgroundTask.hpp>

#include <exception>
#include <vector>
#ifdef __EMSCRIPTEN__
#include <emscripten/fiber.h>
#include <array>
#include <cstddef>
#else
#include <thread>
#endif

namespace ludork::standard {

struct BackgroundTask::Impl {
    std::exception_ptr failure;
#ifdef __EMSCRIPTEN__
    void resume();
    static void enter(void* value);
    static std::vector<std::weak_ptr<Impl>>& tasks();
    static Impl* active;
    static emscripten_fiber_t mainFiber;
    alignas(16) static std::array<std::byte, 65536> mainStack;
    std::function<void()> work;
    static constexpr std::size_t CStackSize = 1024 * 1024;
    struct Stacks {
        alignas(16) std::array<std::byte, CStackSize> c;
        alignas(16) std::array<std::byte, 65536> asyncify;
    };
    static std::unique_ptr<Stacks> spareStacks;
    std::unique_ptr<Stacks> stacks;
    emscripten_fiber_t fiber{};
    emscripten_fiber_t* caller = nullptr;
    std::shared_ptr<Impl> detached;
    bool finished = false;
    bool joined = false;
#else
    std::thread worker;
#endif
};

}  // namespace ludork::standard

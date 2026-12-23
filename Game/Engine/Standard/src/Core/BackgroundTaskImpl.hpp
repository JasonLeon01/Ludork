#pragma once

#include <BackgroundTask.hpp>

#include <exception>
#include <vector>
#ifdef __EMSCRIPTEN__
#include <array>
#include <chrono>
#include <cstddef>
#else
#include <thread>
#endif

namespace ludork::standard {

struct BackgroundTask::Impl {
    std::exception_ptr failure;
#ifdef __EMSCRIPTEN__
    using Milliseconds = std::chrono::duration<double, std::milli>;
    using SliceEnd =
        std::chrono::time_point<std::chrono::steady_clock, Milliseconds>;
    void resume(SliceEnd until);
    bool runnable() const;
    static std::vector<std::weak_ptr<Impl>>& tasks();
    static Impl* active;
    std::function<void()> work;
    struct alignas(16) Stack {
        std::array<std::byte, 1024 * 1024> bytes;
    };
    static std::unique_ptr<Stack> spareStack;
    std::unique_ptr<Stack> stack;
    const std::uint64_t* signal = nullptr;
    std::uint64_t observed{};
    std::chrono::steady_clock::time_point deadline;
    SliceEnd sliceEnd;
    std::shared_ptr<Impl> detached;
    bool running = false;
    bool finished = false;
    bool joined = false;
#else
    std::thread worker;
#endif
};

}  // namespace ludork::standard

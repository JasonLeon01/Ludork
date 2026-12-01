#include <VideoPlayback.hpp>

#include "VideoPlaybackImpl.hpp"
#include "VideoPlayerImpl.hpp"

#include <Runtime/AssetPath.hpp>
#include <UI/SubtitleTrack.hpp>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <exception>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
}

namespace ludork::video {

VideoPlaybackCompletionScope::VideoPlaybackCompletionScope(
    std::atomic_uint64_t& sequence) noexcept
    : sequence_(sequence) {}

VideoPlaybackCompletionScope::~VideoPlaybackCompletionScope() {
    sequence_.fetch_add(1, std::memory_order_release);
}

}  // namespace ludork::video

using ludork::video::VideoPlaybackCompletionScope;
using ludork::video::VideoPlaybackRequest;

namespace {

std::atomic_uint64_t videoPlaybackCompletionSequence = 0;
std::mutex videoPlaybackMutex;
std::condition_variable videoPlaybackCondition;
std::deque<std::shared_ptr<VideoPlaybackRequest>> pendingVideoPlayback;
std::atomic_bool hasPendingVideoPlayback{false};
std::uint64_t videoPlaybackGeneration = 0;
std::thread::id videoPlaybackThread;
bool videoPlaybackShuttingDown = false;

void resetVideoPlaybackQueueLocked() {
    ++videoPlaybackGeneration;
    pendingVideoPlayback.clear();
    hasPendingVideoPlayback.store(false, std::memory_order_release);
}

void playVideoNow(const std::string& path, bool mute, bool skipable,
                  const std::string& subtitlePath) {
    VideoPlaybackCompletionScope completionScope(
        videoPlaybackCompletionSequence);
    ludork::video::runVideoPlayback(path, mute, skipable, subtitlePath);
}

void playVideo(const std::string& path, bool mute, bool skipable,
               const std::string& subtitlePath) {
    static_cast<void>(ludork::runtime::AssetPath::parse(path));
    if (!subtitlePath.empty()) {
        ludork::video::SubtitleTrack::validatePath(subtitlePath);
    }
    std::unique_lock<std::mutex> lock(videoPlaybackMutex);
    if (videoPlaybackShuttingDown) {
        throw std::runtime_error("Video playback is shutting down");
    }
    if (videoPlaybackThread == std::thread::id{} ||
        videoPlaybackThread == std::this_thread::get_id()) {
        lock.unlock();
        playVideoNow(path, mute, skipable, subtitlePath);
        return;
    }

    const std::shared_ptr<VideoPlaybackRequest> request =
        std::make_shared<VideoPlaybackRequest>(
            VideoPlaybackRequest{path, mute, skipable, subtitlePath});
    const std::uint64_t generation = videoPlaybackGeneration;
    pendingVideoPlayback.push_back(request);
    hasPendingVideoPlayback.store(true, std::memory_order_release);
    videoPlaybackCondition.wait(lock, [&request, generation]() {
        return request->completed || generation != videoPlaybackGeneration;
    });
    if (!request->completed) {
        throw std::runtime_error("Video playback stopped during shutdown");
    }
    const std::exception_ptr failure = request->failure;
    lock.unlock();
    if (failure != nullptr) {
        std::rethrow_exception(failure);
    }
}

int luaPlayVideo(lua_State* state) {
    char error[1024]{};
    {
        try {
            const std::string path = luaL_checkstring(state, 1);
            const bool mute =
                lua_gettop(state) >= 2 && lua_toboolean(state, 2) != 0;
            const bool skipable =
                lua_gettop(state) >= 3 && lua_toboolean(state, 3) != 0;
            const std::string subtitlePath = luaL_optstring(state, 4, "");
            playVideo(path, mute, skipable, subtitlePath);
        } catch (const std::exception& exception) {
            std::snprintf(error, sizeof(error), "%s", exception.what());
        }
    }
    if (error[0] != '\0') {
        return luaL_error(state, "%s", error);
    }
    return 0;
}
}  // namespace

void registerVideoPlayback(lua_State* state) {
    if (state == nullptr) {
        return;
    }
    {
        const std::lock_guard<std::mutex> lock(videoPlaybackMutex);
        videoPlaybackThread = std::this_thread::get_id();
        videoPlaybackShuttingDown = false;
        resetVideoPlaybackQueueLocked();
    }
    videoPlaybackCondition.notify_all();
    lua_pushcfunction(state, luaPlayVideo);
    lua_setglobal(state, "playVideo");
}

void bindVideoPlaybackThread() {
    const std::lock_guard<std::mutex> lock(videoPlaybackMutex);
    if (!videoPlaybackShuttingDown) {
        videoPlaybackThread = std::this_thread::get_id();
    }
}

void processPendingVideoPlayback() {
    if (!hasPendingVideoPlayback.load(std::memory_order_acquire)) {
        return;
    }
    std::shared_ptr<VideoPlaybackRequest> request;
    {
        const std::lock_guard<std::mutex> lock(videoPlaybackMutex);
        if (videoPlaybackThread != std::this_thread::get_id() ||
            pendingVideoPlayback.empty()) {
            return;
        }
        request = pendingVideoPlayback.front();
        pendingVideoPlayback.pop_front();
        hasPendingVideoPlayback.store(!pendingVideoPlayback.empty(),
                                      std::memory_order_release);
    }

    std::exception_ptr failure;
    try {
        playVideoNow(request->path, request->mute, request->skipable,
                     request->subtitlePath);
    } catch (...) {
        failure = std::current_exception();
    }
    {
        const std::lock_guard<std::mutex> lock(videoPlaybackMutex);
        request->failure = failure;
        request->completed = true;
    }
    videoPlaybackCondition.notify_all();
}

std::uint64_t getVideoPlaybackCompletionSequence() noexcept {
    return videoPlaybackCompletionSequence.load(std::memory_order_acquire);
}

void shutdownVideoPlayback() noexcept {
    {
        const std::lock_guard<std::mutex> lock(videoPlaybackMutex);
        videoPlaybackShuttingDown = true;
        videoPlaybackThread = {};
        resetVideoPlaybackQueueLocked();
    }
    videoPlaybackCondition.notify_all();
}

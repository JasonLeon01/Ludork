#pragma once

#include "FFmpegSupport.hpp"

#if LUDORK_HAS_FFMPEG && !defined(__EMSCRIPTEN__)
#include "VideoDecoder.hpp"

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace ludork::video {

class VideoDecodeWorkerImpl {
public:
    struct Frame {
        std::vector<std::uint8_t> rgba;
        unsigned int width = 0;
        unsigned int height = 0;
        double pts = 0.0;
        double end = 0.0;
    };

    explicit VideoDecodeWorkerImpl(std::unique_ptr<VideoDecoder> decoder);
    ~VideoDecodeWorkerImpl();

    VideoDecodeWorkerImpl(const VideoDecodeWorkerImpl&) = delete;
    VideoDecodeWorkerImpl& operator=(const VideoDecodeWorkerImpl&) = delete;

    void updateClock(double seconds) noexcept;
    bool acquireLatestDueFrame(double elapsed, bool waitForFirstFrame,
                               std::optional<std::size_t>& outSlot,
                               const Frame*& outFrame, bool& outEof);
    void releaseFrame(std::size_t slot);
    void stop() noexcept;

private:
    static constexpr std::size_t SlotCount = 3;

    void workerLoop();

    std::unique_ptr<VideoDecoder> decoder_;
    std::atomic<double> playbackClockSeconds_{0.0};

    std::mutex mutex_;
    std::condition_variable changed_;
    std::vector<Frame> slots_;
    std::deque<std::size_t> freeSlots_;
    std::deque<std::size_t> readySlots_;
    std::atomic_bool stopping_ = false;
    bool eof_ = false;
    std::exception_ptr failure_;
    std::thread worker_;
};

}  // namespace ludork::video
#endif

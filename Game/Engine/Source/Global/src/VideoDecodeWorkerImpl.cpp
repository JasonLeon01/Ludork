#include "VideoDecodeWorkerImpl.hpp"

#if LUDORK_HAS_FFMPEG && !defined(__EMSCRIPTEN__)
#include "VideoDecoder.hpp"
#include <chrono>
#include <utility>

namespace ludork::video {

VideoDecodeWorkerImpl::VideoDecodeWorkerImpl(std::string path, bool mute)
    : slots_(SlotCount) {
    for (std::size_t index = 0; index < SlotCount; ++index) {
        freeSlots_.push_back(index);
    }
    worker_ = std::thread([this, path = std::move(path), mute]() {
        workerLoop(path, mute);
    });
}

VideoDecodeWorkerImpl::~VideoDecodeWorkerImpl() {
    stop();
}

void VideoDecodeWorkerImpl::updateClock(double seconds) noexcept {
    playbackClockSeconds_.store(seconds, std::memory_order_release);
}

bool VideoDecodeWorkerImpl::takeAudioStream(
    std::unique_ptr<VideoAudioStream>& audio) {
    const std::lock_guard lock(mutex_);
    if (failure_) {
        std::rethrow_exception(failure_);
    }
    audio = std::move(audioStream_);
    return initialized_;
}

void VideoDecodeWorkerImpl::waitForFrame(std::chrono::microseconds timeout) {
    std::unique_lock lock(mutex_);
    changed_.wait_for(lock, timeout, [this] {
        return stopping_ || eof_ || failure_ || !readySlots_.empty();
    });
}

bool VideoDecodeWorkerImpl::acquireLatestDueFrame(
    double elapsed, bool firstFrame, std::optional<std::size_t>& outSlot,
    const Frame*& outFrame, bool& outEof, std::optional<double>& nextTime) {
    outSlot.reset();
    outFrame = nullptr;
    outEof = false;
    nextTime.reset();

    std::exception_ptr failure;
    bool recycled = false;
    {
        std::unique_lock<std::mutex> lock(mutex_);
        if (failure_ != nullptr) {
            failure = failure_;
        } else {
            while (!readySlots_.empty()) {
                const std::size_t candidate = readySlots_.front();
                const bool due = firstFrame || slots_[candidate].pts <= elapsed;
                if (!due) {
                    nextTime = slots_[candidate].pts;
                    break;
                }
                readySlots_.pop_front();
                if (outSlot.has_value()) {
                    freeSlots_.push_back(*outSlot);
                    recycled = true;
                }
                outSlot = candidate;
                firstFrame = false;
            }
            if (outSlot.has_value()) {
                outFrame = &slots_[*outSlot];
            }
            outEof = eof_ && readySlots_.empty();
        }
    }
    if (recycled) {
        changed_.notify_all();
    }
    if (failure != nullptr) {
        std::rethrow_exception(failure);
    }
    return outFrame != nullptr;
}

void VideoDecodeWorkerImpl::releaseFrame(std::size_t slot) {
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        freeSlots_.push_back(slot);
    }
    changed_.notify_all();
}

void VideoDecodeWorkerImpl::stop() noexcept {
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    changed_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void VideoDecodeWorkerImpl::workerLoop(const std::string& path, bool mute) {
    bool selected = false;
    bool end = false;
    try {
        VideoDecoder decoder(path);
        std::unique_ptr<VideoAudioStream> audio;
        if (!stopping_) {
            audio = VideoAudioStream::openForVideo(path, decoder, mute);
        }
        {
            const std::lock_guard lock(mutex_);
            initialized_ = true;
            audioStream_ = std::move(audio);
        }
        while (!stopping_) {
            std::size_t slotIndex;
            {
                std::unique_lock lock(mutex_);
                changed_.wait(lock, [this] {
                    return stopping_ || !freeSlots_.empty();
                });
                if (stopping_) {
                    return;
                }
                slotIndex = freeSlots_.front();
                freeSlots_.pop_front();
            }
            while (!end && !stopping_) {
                const auto result = decoder.selectFrameAt(
                    playbackClockSeconds_.load(std::memory_order_acquire),
                    !selected);
                if (result == VideoDecoder::Presentation::End) {
                    end = true;
                    break;
                }
                if (result == VideoDecoder::Presentation::Future) {
                    break;
                }
                if (result == VideoDecoder::Presentation::Selected) {
                    selected = true;
                }
            }
            if (stopping_) {
                return;
            }
            if (selected) {
                Frame& frame = slots_[slotIndex];
                decoder.convertSelectedFrame(frame.rgba, frame.width,
                                             frame.height);
                frame.pts = decoder.selectedTime();
                frame.end = decoder.selectedEnd();
            }
            {
                const std::lock_guard lock(mutex_);
                if (selected) {
                    readySlots_.push_back(slotIndex);
                } else {
                    freeSlots_.push_back(slotIndex);
                }
                eof_ = end;
            }
            changed_.notify_all();
            if (end) {
                return;
            }
            selected = false;
        }
    } catch (...) {
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            failure_ = std::current_exception();
            eof_ = true;
        }
        changed_.notify_all();
    }
}

}  // namespace ludork::video
#endif

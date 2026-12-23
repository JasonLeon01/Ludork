#include "VideoDecoder.hpp"

#if LUDORK_HAS_FFMPEG
#include "PlaybackWorkBudget.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace ludork::video {

VideoDecoder::VideoDecoder(const std::string& path)
    : format_(openFormat(path)),
      packet_(av_packet_alloc()),
      frame_(av_frame_alloc()),
      selected_(av_frame_alloc()) {
    streamIndex_ = av_find_best_stream(format_.get(), AVMEDIA_TYPE_VIDEO, -1,
                                       -1, nullptr, 0);
    requireFfmpeg(streamIndex_, "Failed to find video stream");
    stream_ = format_.selectStream(streamIndex_);
    decoder_ = openCodec(stream_, AV_CODEC_ID_H264, "video");
    if (packet_ == nullptr || frame_ == nullptr || selected_ == nullptr) {
        throw std::runtime_error("Failed to allocate video decode buffers");
    }
    fps_ = av_q2d(stream_->avg_frame_rate);
    if (!std::isfinite(fps_) || fps_ <= 0.0) {
        fps_ = av_q2d(av_guess_frame_rate(format_.get(), stream_, nullptr));
    }
    if (!std::isfinite(fps_) || fps_ <= 0.0) {
        throw std::runtime_error("Video frame rate is unavailable");
    }
}

VideoDecoder::ReadResult VideoDecoder::readStep() {
    const int result = avcodec_receive_frame(decoder_.get(), frame_.get());
    if (result == 0) {
        ++frameIndex_;
        const std::int64_t start =
            stream_->start_time == AV_NOPTS_VALUE ? 0 : stream_->start_time;
        time_ = frame_->best_effort_timestamp == AV_NOPTS_VALUE
                    ? static_cast<double>(frameIndex_ - 1) / fps_
                    : (frame_->best_effort_timestamp - start) *
                          av_q2d(stream_->time_base);
        return ReadResult::Frame;
    }
    if (result == AVERROR_EOF) {
        return ReadResult::End;
    }
    if (result != AVERROR(EAGAIN) || flushing_) {
        requireFfmpeg(result, "Failed to decode video frame");
    }
    flushing_ = submitNextPacket(format_.get(), decoder_.get(), packet_.get(),
                                 streamIndex_);
    return ReadResult::Pending;
}

bool VideoDecoder::readFrame() {
    PlaybackWorkBudget budget;
    ReadResult result;
    do {
        result = readStep();
        budget.yieldIfNeeded();
    } while (result == ReadResult::Pending);
    return result == ReadResult::Frame;
}

VideoDecoder::Presentation VideoDecoder::selectFrameAt(double elapsed,
                                                       bool allowFuture) {
    if (!pendingFrame_) {
        const auto result = readStep();
        if (result == ReadResult::Pending) {
            return Presentation::Decoding;
        }
        if (result == ReadResult::End) {
            return Presentation::End;
        }
        pendingFrame_ = true;
    }
    if (!allowFuture && time_ > elapsed) {
        return Presentation::Future;
    }
    pendingFrame_ = false;
    selected_.swap(frame_);
    selectedTime_ = time_;
    const double unit = av_q2d(stream_->time_base);
    const double streamEnd =
        stream_->duration == AV_NOPTS_VALUE ? 0.0 : stream_->duration * unit;
    selectedEnd_ = selected_->duration > 0 ? time_ + selected_->duration * unit
                   : streamEnd > time_     ? streamEnd
                                           : time_ + 1.0 / fps_;
    return Presentation::Selected;
}

double VideoDecoder::selectedTime() const noexcept {
    return selectedTime_;
}
double VideoDecoder::selectedEnd() const noexcept {
    return selectedEnd_;
}

void VideoDecoder::convertSelectedFrame(std::vector<std::uint8_t>& output,
                                        unsigned int& width,
                                        unsigned int& height) {
    convert(selected_.get(), output, width, height);
}

void VideoDecoder::convertFrameToRgba(std::vector<std::uint8_t>& output,
                                      unsigned int& outWidth,
                                      unsigned int& outHeight) {
    convert(frame_.get(), output, outWidth, outHeight);
}

void VideoDecoder::convert(const AVFrame* frame,
                           std::vector<std::uint8_t>& output,
                           unsigned int& outWidth, unsigned int& outHeight) {
    if (frame->width <= 0 || frame->height <= 0) {
        throw std::runtime_error("Video frame has invalid dimensions");
    }
    SwsContext* context = sws_getCachedContext(
        scaler_.release(), frame->width, frame->height,
        static_cast<AVPixelFormat>(frame->format), frame->width, frame->height,
        AV_PIX_FMT_RGBA, SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (context == nullptr) {
        throw std::runtime_error("Failed to initialise video frame converter");
    }
    scaler_.reset(context);
    outWidth = static_cast<unsigned int>(frame->width);
    outHeight = static_cast<unsigned int>(frame->height);
    output.resize(static_cast<std::size_t>(outWidth) * outHeight * 4U);
    uint8_t* outputPlanes[] = {output.data()};
    const int outputStrides[] = {frame->width * 4};
    const int rows = sws_scale(scaler_.get(), frame->data, frame->linesize, 0,
                               frame->height, outputPlanes, outputStrides);
    if (rows != frame->height) {
        throw std::runtime_error("Failed to convert complete video frame");
    }
}

const std::vector<std::uint8_t>& VideoDecoder::rgbaFrame() {
    unsigned int width = 0;
    unsigned int height = 0;
    convertFrameToRgba(rgba_, width, height);
    return rgba_;
}

double VideoDecoder::fps() const noexcept {
    return fps_;
}

int VideoDecoder::frameIndex() const noexcept {
    return frameIndex_;
}

int VideoDecoder::width() const noexcept {
    return frame_->width;
}

int VideoDecoder::height() const noexcept {
    return frame_->height;
}

double VideoDecoder::duration() const noexcept {
    if (stream_->duration != AV_NOPTS_VALUE && stream_->duration > 0) {
        return static_cast<double>(stream_->duration) *
               av_q2d(stream_->time_base);
    }
    return format_->duration == AV_NOPTS_VALUE
               ? 0.0
               : std::max(0.0, static_cast<double>(format_->duration) /
                                   AV_TIME_BASE);
}

double VideoDecoder::time() const noexcept {
    return time_;
}

bool VideoDecoder::hasAudioTrack() const noexcept {
    for (unsigned int index = 0; index < format_->nb_streams; ++index) {
        if (format_->streams[index]->codecpar->codec_type ==
            AVMEDIA_TYPE_AUDIO) {
            return true;
        }
    }
    return false;
}

bool VideoDecoder::seek(double seconds) {
    if (!std::isfinite(seconds) || seconds < 0) {
        throw std::invalid_argument(
            "Video seek time must be finite and nonnegative");
    }
    const double boundedTime =
        duration() > 0 ? std::min(seconds, duration()) : seconds;
    const std::int64_t start =
        stream_->start_time == AV_NOPTS_VALUE ? 0 : stream_->start_time;
    const std::int64_t timestamp =
        start +
        static_cast<std::int64_t>(boundedTime / av_q2d(stream_->time_base));
    requireFfmpeg(av_seek_frame(format_.get(), streamIndex_, timestamp,
                                AVSEEK_FLAG_BACKWARD),
                  "Failed to seek video");
    avcodec_flush_buffers(decoder_.get());
    av_packet_unref(packet_.get());
    av_frame_unref(frame_.get());
    flushing_ = false;
    pendingFrame_ = false;
    frameIndex_ = 0;
    time_ = -1;
    PlaybackWorkBudget budget;
    while (readFrame()) {
        budget.yieldIfNeeded();
        if (time_ + 0.5 / fps_ >= boundedTime) {
            return true;
        }
    }
    return false;
}

}  // namespace ludork::video
#endif

#pragma once

#include "FFmpegSupport.hpp"

#if LUDORK_HAS_FFMPEG
#include <cstdint>
#include <string>
#include <vector>

namespace ludork::video {

class VideoDecoder {
public:
    explicit VideoDecoder(const std::string& path);

    bool readFrame();

    // Keep the selected frame alive while looking at the next PTS or EOF.
    enum class Presentation {
        Decoding,
        Selected,
        Future,
        End
    };
    Presentation selectFrameAt(double elapsed, bool allowFuture);
    void convertSelectedFrame(std::vector<std::uint8_t>& output,
                              unsigned int& width, unsigned int& height);
    double selectedTime() const noexcept;
    double selectedEnd() const noexcept;
    void convertFrameToRgba(std::vector<std::uint8_t>& output,
                            unsigned int& outWidth, unsigned int& outHeight);
    const std::vector<std::uint8_t>& rgbaFrame();
    double fps() const noexcept;
    int frameIndex() const noexcept;
    int width() const noexcept;
    int height() const noexcept;
    double duration() const noexcept;
    bool hasAudioTrack() const noexcept;
    double time() const noexcept;
    bool seek(double seconds);

private:
    enum class ReadResult {
        Pending,
        Frame,
        End
    };
    ReadResult readStep();
    void convert(const AVFrame* frame, std::vector<std::uint8_t>& output,
                 unsigned int& width, unsigned int& height);
    FormatInput format_;
    CodecContextPtr decoder_;
    PacketPtr packet_;
    FramePtr frame_;
    FramePtr selected_;
    double selectedTime_ = 0.0;
    double selectedEnd_ = 0.0;
    SwsContextPtr scaler_;
    AVStream* stream_ = nullptr;
    int streamIndex_ = -1;
    int frameIndex_ = 0;
    double fps_ = 0.0;
    double time_ = -1.0;
    bool flushing_ = false;
    bool pendingFrame_ = false;
    std::vector<std::uint8_t> rgba_;
};

}  // namespace ludork::video
#endif

#pragma once

#include "FFmpegSupport.hpp"

#if LUDORK_HAS_FFMPEG
#include <SFML/Audio/SoundStream.hpp>

#include <memory>
#include <string>

namespace ludork::video {
class VideoDecoder;

class VideoAudioStream : private sf::SoundStream {
public:
    explicit VideoAudioStream(const std::string& path);
    static std::unique_ptr<VideoAudioStream> openForVideo(
        const std::string& path, const VideoDecoder& video, bool mute);
    ~VideoAudioStream() override;

    VideoAudioStream(const VideoAudioStream&) = delete;
    VideoAudioStream& operator=(const VideoAudioStream&) = delete;

    [[nodiscard]] bool hasAudio() const noexcept;
    using sf::SoundStream::getStatus;
    using sf::SoundStream::play;
    [[nodiscard]] bool readyToPlay() const;
    [[nodiscard]] double mediaTime() const;
    void seekToMediaTime(double seconds);
    void pumpDecode();
    void rethrowError() const;
    void close() noexcept;

protected:
    [[nodiscard]] bool onGetData(Chunk& data) override;
    void onSeek(sf::Time timeOffset) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace ludork::video
#endif

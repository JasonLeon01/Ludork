#pragma once

#include <chrono>
#include <string>

#if LUDORK_HAS_FFMPEG
#include "VideoAudioStream.hpp"
#include "VideoDecoder.hpp"
#ifndef __EMSCRIPTEN__
#include "VideoDecodeWorkerImpl.hpp"
#endif
#include <UI/SubtitleRenderer.hpp>
#include <UI/SubtitleTrack.hpp>

#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/Texture.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>
#endif

namespace ludork::video {

void runVideoPlayback(const std::string& path, bool mute, bool skipable,
                      const std::string& subtitlePath);

#if LUDORK_HAS_FFMPEG
class VideoPlaybackWindowScope {
public:
    explicit VideoPlaybackWindowScope(const sf::RenderWindow& window);
    ~VideoPlaybackWindowScope();

    VideoPlaybackWindowScope(const VideoPlaybackWindowScope&) = delete;
    VideoPlaybackWindowScope& operator=(const VideoPlaybackWindowScope&) =
        delete;

private:
    bool restore_;
};

class VideoPlayerImpl {
public:
    VideoPlayerImpl(std::string path, bool mute, bool skipable,
                    const std::string& subtitlePath);
    ~VideoPlayerImpl();

    void play();

private:
    static constexpr std::chrono::milliseconds PausedVideoPollInterval{20};
    static constexpr std::chrono::milliseconds ModalInputInterval{16};

    bool update(double elapsed);
    void uploadFrame(const std::uint8_t* rgba, unsigned int width,
                     unsigned int height);
    void updateSpriteLayout(const sf::RenderWindow& window);
    void stopPlayback() noexcept;

    bool skipable_ = false;
#ifdef __EMSCRIPTEN__
    VideoDecoder decoder_;
    std::vector<std::uint8_t> rgbaScratch_;
#else
    std::optional<VideoDecodeWorkerImpl> decodeWorker_;
#endif
    double lastPresentedEnd_ = 0.0;
    bool videoEof_ = false;
    std::optional<double> nextFrameTime_;
    std::unique_ptr<VideoAudioStream> audioStream_;
    SubtitleTrack subtitles_;
    SubtitleRenderer subtitleRenderer_;
    std::optional<sf::Texture> texture_;
    std::optional<sf::Sprite> sprite_;
    bool finished_ = false;
};
#endif

}  // namespace ludork::video

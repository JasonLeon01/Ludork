#include <Display.hpp>
#include <Graphics.hpp>
#include "VideoPlayerImpl.hpp"

#if LUDORK_HAS_FFMPEG
#include <Input/InputService.hpp>
#include <Manager/TimeManager.hpp>
#include <System.hpp>

#include <SFML/System/Clock.hpp>
#include <SFML/System/Sleep.hpp>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <utility>

#else
#include <iostream>
#endif

namespace ludork::video {

#if LUDORK_HAS_FFMPEG
WindowFocusRestoreScope::WindowFocusRestoreScope(const sf::RenderWindow& window)
    : restore_(window.hasFocus()) {}

WindowFocusRestoreScope::~WindowFocusRestoreScope() {
    const std::shared_ptr<sf::RenderWindow> window = Display::getWindow();
    if (restore_ && window != nullptr && window->isOpen()) {
        window->requestFocus();
    }
}

VideoPlayerImpl::VideoPlayerImpl(std::string path, bool mute, bool skipable,
                                 const std::string& subtitlePath)
    : path_(std::move(path)),
      mute_(mute),
      skipable_(skipable),
#ifdef __EMSCRIPTEN__
      decoder_(path_),
#endif
      subtitles_(subtitlePath.empty() ? SubtitleTrack{}
                                      : SubtitleTrack::load(subtitlePath)) {
#ifndef __EMSCRIPTEN__
    auto decoder = std::make_unique<VideoDecoder>(path_);
    decodeWorker_.emplace(std::move(decoder));
#endif
    if (!mute_) {
        audioStream_.emplace(path_);
        if (!audioStream_->hasAudio()) {
            audioStream_.reset();
        }
    }
}

VideoPlayerImpl::~VideoPlayerImpl() {
    stopPlayback();
}

void VideoPlayerImpl::stopPlayback() noexcept {
    if (audioStream_.has_value()) {
        audioStream_->close();
    }
#ifndef __EMSCRIPTEN__
    if (decodeWorker_.has_value()) {
        decodeWorker_->stop();
    }
#endif
}

void VideoPlayerImpl::play() {
    std::shared_ptr<sf::RenderWindow> window = Display::getWindow();
    if (window == nullptr) {
        throw std::runtime_error("Video playback requires an active window");
    }
    WindowFocusRestoreScope focusRestoreScope(*window);

    bool usingAudioClock = audioStream_.has_value();
    bool waitingForAudio = usingAudioClock;

    sf::Clock silentClock;
    silentClock.restart();
    sf::Time excludedSilentTime;
    double audioClockBase = 0.0;
    double lastElapsed = 0.0;

#if defined(SFML_SYSTEM_ANDROID) || defined(SFML_SYSTEM_IOS) || \
    defined(SFML_SYSTEM_HARMONY) || defined(SFML_SYSTEM_EMSCRIPTEN)
    bool suspended = false;
    bool resumeClock = false;
#endif
#if defined(SFML_SYSTEM_EMSCRIPTEN)
    sf::Time silentTimeBeforeEvents;
    double soundTimeBeforeEvents = 0.0;
    bool soundWasPlaying = false;
#endif
    try {
        while (System::isActive()) {
            window = Display::getWindow();
            if (window == nullptr) {
                break;
            }
#if defined(SFML_SYSTEM_ANDROID) || defined(SFML_SYSTEM_IOS) || \
    defined(SFML_SYSTEM_HARMONY)
            const sf::Time silentTimeBeforeEvents =
                silentClock.getElapsedTime();
            const double soundTimeBeforeEvents =
                usingAudioClock ? audioStream_->mediaTime() : 0.0;
            const bool soundWasPlaying =
                usingAudioClock &&
                audioStream_->getStatus() == sf::SoundSource::Status::Playing;
#endif
            inputService().update(*window);
            if (!System::isActive()) {
                break;
            }
            TimeManager::update();
#if defined(SFML_SYSTEM_ANDROID) || defined(SFML_SYSTEM_IOS) || \
    defined(SFML_SYSTEM_HARMONY) || defined(SFML_SYSTEM_EMSCRIPTEN)
            if (!inputService().isFocused() || inputService().isFocusLost()) {
                if (!suspended) {
                    suspended = true;
                    resumeClock = silentClock.isRunning();
                    silentClock.stop();
                    excludedSilentTime +=
                        silentClock.getElapsedTime() - silentTimeBeforeEvents;
                    if (soundWasPlaying && usingAudioClock) {
                        audioStream_->seekToMediaTime(soundTimeBeforeEvents);
                        waitingForAudio = true;
                        lastElapsed = soundTimeBeforeEvents;
                    } else if (!usingAudioClock) {
                        lastElapsed =
                            audioClockBase +
                            static_cast<double>((silentClock.getElapsedTime() -
                                                 excludedSilentTime)
                                                    .asSeconds());
                    }
                }
            }
            if (suspended && !inputService().isFocused()) {
                sf::sleep(sf::milliseconds(static_cast<std::int32_t>(
                    PausedVideoPollInterval.count())));
                continue;
            }
            if (suspended) {
                suspended = false;
                if (resumeClock) {
                    silentClock.start();
                }
            }
#endif
            if (skipable_ && inputService().isActionTriggered(
                                 inputService().getConfirmKeys(), true)) {
                break;
            }
            if (usingAudioClock) {
                audioStream_->pumpDecode();
                audioStream_->rethrowError();
                if (waitingForAudio && audioStream_->readyToPlay()) {
                    audioStream_->play();
                    waitingForAudio = false;
                }
                if (!waitingForAudio && audioStream_->getStatus() ==
                                            sf::SoundSource::Status::Stopped) {
                    audioStream_->rethrowError();
                    usingAudioClock = false;
                    audioClockBase =
                        std::max(lastElapsed, audioStream_->mediaTime());
                    silentClock.restart();
                    excludedSilentTime = sf::Time::Zero;
                }
            }
            window->clear(sf::Color::Transparent);
#if defined(SFML_SYSTEM_EMSCRIPTEN)
            // Decoding and presentation can yield before focus loss is
            // consumed. Keep raw clock checkpoints for the existing pause-time
            // rollback.
            silentTimeBeforeEvents = silentClock.getElapsedTime();
            soundTimeBeforeEvents =
                usingAudioClock ? audioStream_->mediaTime() : 0.0;
            soundWasPlaying =
                usingAudioClock &&
                audioStream_->getStatus() == sf::SoundSource::Status::Playing;
            const double elapsed =
                usingAudioClock
                    ? soundTimeBeforeEvents
                    : audioClockBase +
                          static_cast<double>(
                              (silentTimeBeforeEvents - excludedSilentTime)
                                  .asSeconds());
#else
            const double elapsed =
                usingAudioClock
                    ? audioStream_->mediaTime()
                    : audioClockBase +
                          static_cast<double>((silentClock.getElapsedTime() -
                                               excludedSilentTime)
                                                  .asSeconds());
#endif
            lastElapsed = std::max(lastElapsed, elapsed);
            update(*window, lastElapsed);
            if (finished_ && !sprite_.has_value()) {
                break;
            }
            if (sprite_.has_value()) {
                window->draw(*sprite_);
            }
            subtitleRenderer_.draw(
                *window, subtitles_.linesAt(static_cast<float>(lastElapsed),
                                            System::getLanguage()));
            Graphics::present();
            window.reset();
            Graphics::completeFrame();
            if (finished_) {
                break;
            }
        }
    } catch (...) {
        stopPlayback();
        throw;
    }
    stopPlayback();
}

void VideoPlayerImpl::update(sf::RenderWindow& window, double elapsed) {
#ifdef __EMSCRIPTEN__
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(2);
    bool selected = false;
    while (!videoEof_) {
        const auto result =
            decoder_.selectFrameAt(elapsed, !sprite_.has_value() && !selected);
        if (result == VideoDecoder::Presentation::End) {
            videoEof_ = true;
            break;
        }
        if (result == VideoDecoder::Presentation::Future) {
            break;
        }
        if (result == VideoDecoder::Presentation::Selected) {
            selected = true;
            if (!sprite_.has_value()) {
                break;
            }
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            break;
        }
    }
    if (selected) {
        unsigned int width, height;
        decoder_.convertSelectedFrame(rgbaScratch_, width, height);
        uploadFrame(rgbaScratch_.data(), width, height);
        lastPresentedEnd_ = decoder_.selectedEnd();
    }
    finished_ =
        videoEof_ && (!sprite_.has_value() || elapsed >= lastPresentedEnd_);
#else
    decodeWorker_->updateClock(elapsed);
    std::optional<std::size_t> slot;
    const VideoDecodeWorkerImpl::Frame* frame = nullptr;
    bool videoEof = false;
    const bool waitForFirstFrame = !sprite_.has_value();
    if (decodeWorker_->acquireLatestDueFrame(elapsed, waitForFirstFrame, slot,
                                             frame, videoEof)) {
        uploadFrame(frame->rgba.data(), frame->width, frame->height);
        lastPresentedEnd_ = frame->end;
        decodeWorker_->releaseFrame(*slot);
    }
    if (videoEof && (!sprite_.has_value() || elapsed >= lastPresentedEnd_)) {
        finished_ = true;
    }
#endif
    updateSpriteLayout(window);
}

void VideoPlayerImpl::uploadFrame(const std::uint8_t* rgba, unsigned int width,
                                  unsigned int height) {
    const sf::Vector2u frameSize{width, height};
    if (!texture_.has_value() || texture_->getSize() != frameSize) {
        texture_.emplace(frameSize);
        sprite_.emplace(*texture_);
    }
    texture_->update(rgba);
}

void VideoPlayerImpl::updateSpriteLayout(const sf::RenderWindow& window) {
    if (!sprite_.has_value() || !texture_.has_value()) {
        return;
    }
    const sf::Vector2u frameSize = texture_->getSize();
    const sf::View view = window.getView();
    const sf::Vector2f viewSize = view.getSize();
    const float scale = std::min(viewSize.x / static_cast<float>(frameSize.x),
                                 viewSize.y / static_cast<float>(frameSize.y));
    sprite_->setScale({scale, scale});
    sprite_->setOrigin({static_cast<float>(frameSize.x) / 2.0f,
                        static_cast<float>(frameSize.y) / 2.0f});
    sprite_->setPosition(view.getCenter());
}

void runVideoPlayback(const std::string& path, bool mute, bool skipable,
                      const std::string& subtitlePath) {
    VideoPlayerImpl(path, mute, skipable, subtitlePath).play();
}
#else
void runVideoPlayback(const std::string&, bool, bool, const std::string&) {
    std::cerr << "Video playback is disabled for this project. Enable FFmpeg "
                 "when creating the project.\n";
}
#endif

}  // namespace ludork::video

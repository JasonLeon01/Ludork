#include <Graphics/AnimationFormat.hpp>
#include <AnimSprite.hpp>
#include <Graphics/AnimationSourceData.hpp>
#include <Graphics/AnimationSoundEntry.hpp>
#include <Graphics/AnimationTimeTag.hpp>

#include "AnimSprite/AnimationFrameCache.hpp"

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <algorithm>
#include <cmath>
#include <utility>

namespace {
constexpr char SourceType[] = "animation";

std::unique_ptr<sf::Texture>& placeholderTextureStorage() {
    static std::unique_ptr<sf::Texture> texture;
    return texture;
}

const sf::Texture& placeholderTexture() {
    std::unique_ptr<sf::Texture>& texture = placeholderTextureStorage();
    if (texture == nullptr) {
        texture = std::make_unique<sf::Texture>(
            sf::Image({1u, 1u}, sf::Color::Transparent));
    }
    return *texture;
}

void resolveSoundStopAtEndFrame(AnimationSoundEntry& entry, int frameRate) {
    if (entry.stopAtEndFrame.has_value()) {
        return;
    }
    if (!entry.originalDuration.has_value() ||
        *entry.originalDuration <= 0.0f || entry.endFrame < 0 ||
        frameRate <= 0) {
        entry.stopAtEndFrame = false;
        return;
    }
    const float effectiveDuration =
        static_cast<float>(entry.endFrame - entry.startFrame) / frameRate;
    entry.stopAtEndFrame =
        effectiveDuration +
            ludork::engine::animation_format::SoundDurationTolerance <
        *entry.originalDuration;
}

float getCompressedAnimationVisualDuration(
    const AnimSprite::AnimationData& animationData) {
    if (animationData.visualDuration.has_value()) {
        return *animationData.visualDuration;
    }
    const int frameRate =
        animationData.frameRate > 0
            ? animationData.frameRate
            : ludork::engine::animation_format::DefaultFrameRate;
    if (animationData.visualFrameCount.has_value()) {
        return static_cast<float>(*animationData.visualFrameCount) / frameRate;
    }
    if (animationData.duration.has_value()) {
        return *animationData.duration;
    }
    if (animationData.frameCount > 0) {
        return static_cast<float>(animationData.frameCount) / frameRate;
    }
    return 0.0f;
}
}  // namespace

AnimSprite::AnimSprite(const AnimSprite::AnimationData& animationData)
    : sf::Sprite(placeholderTexture()) {
    setData(animationData);
}

void AnimSprite::setData(const AnimSprite::AnimationData& animationData) {
    frames_.clear();
    frameRuns_.clear();
    frameRuns_.reserve(animationData.frames.size());
    for (const auto& frame : animationData.frames) {
        if (frames_.empty() || frames_.back() != frame) {
            frames_.push_back(frame);
        }
        frameRuns_.push_back(frames_.size() - 1);
    }
    appliedRun_.reset();
    appliedFrame_.reset();
    prefetchedFrame_.reset();
    base64Frames_ = animationData.frameEncoding ==
                    ludork::engine::animation_format::Base64ZlibEncoding;
    frameRate_ = animationData.frameRate > 0
                     ? animationData.frameRate
                     : ludork::engine::animation_format::DefaultFrameRate;
    frameCount_ = animationData.frameCount > 0
                      ? animationData.frameCount
                      : static_cast<int>(frameRuns_.size());
    if (frameCount_ <= 0) {
        frameCount_ = static_cast<int>(frameRuns_.size());
    }
    soundEntries_ = animationData.sounds;
    timeTags_ = animationData.timeTags;
    std::stable_sort(
        timeTags_.begin(), timeTags_.end(),
        [](const AnimationTimeTag& left, const AnimationTimeTag& right) {
            return left.time < right.time;
        });
    std::stable_sort(
        soundEntries_.begin(), soundEntries_.end(),
        [](const AnimationSoundEntry& left, const AnimationSoundEntry& right) {
            return left.startFrame < right.startFrame;
        });
    for (AnimationSoundEntry& entry : soundEntries_) {
        resolveSoundStopAtEndFrame(entry, frameRate_);
    }
    frameCounter_ = 0.0f;
    frameIndex_ = 0;
    finished_ = frameCount_ <= 0 || frames_.empty();
    duration_ = animationData.duration.value_or(0.0f);
    if (duration_ <= 0.0f && frameRate_ > 0 && frameCount_ > 0) {
        duration_ = static_cast<float>(frameCount_) / frameRate_;
    }
    visualDuration_ = getCompressedAnimationVisualDuration(animationData);
    if (!finished_) {
        applyFrame(0);
    }
}

float AnimSprite::getDuration() const {
    return duration_;
}

float AnimSprite::getVisualDuration() const {
    return visualDuration_;
}

std::vector<AnimationTimeTag> AnimSprite::getAllTimeTags() const {
    return timeTags_;
}

bool AnimSprite::isFinished() const {
    return finished_;
}

int AnimSprite::getFrameIndex() const {
    return frameIndex_;
}

void AnimSprite::update(float deltaTime) {
    if (finished_) {
        return;
    }
    if (frameCount_ <= 0) {
        finished_ = true;
        return;
    }
    if (deltaTime > 0.0f) {
        frameCounter_ += deltaTime * frameRate_;
    }
    int newFrameIndex = static_cast<int>(std::floor(frameCounter_));
    if (newFrameIndex >= frameCount_) {
        finished_ = true;
        newFrameIndex = frameCount_ - 1;
    }
    if (newFrameIndex == frameIndex_) {
        return;
    }
    frameIndex_ = newFrameIndex;
    applyFrame(frameIndex_);
}

void AnimSprite::applyFrame(int frameIndex) {
    if (frameIndex < 0 || frameIndex >= static_cast<int>(frameRuns_.size())) {
        return;
    }
    const std::size_t run = frameRuns_[static_cast<std::size_t>(frameIndex)];
    const auto& frame = frames_[run];
    std::shared_ptr<const sf::Image> image;
    std::shared_ptr<ludork::engine::AnimationFrame> decoded;
    if (const auto* encoded = std::get_if<std::string>(&frame)) {
        if (run == appliedRun_) {
            decoded = appliedFrame_;
        } else if (appliedRun_ && run == *appliedRun_ + 1 && prefetchedFrame_) {
            decoded = std::move(prefetchedFrame_);
        } else {
            decoded = ludork::engine::AnimationFrameCache::instance().request(
                *encoded, base64Frames_, false);
        }
        image =
            ludork::engine::AnimationFrameCache::instance().resolve(decoded);
    } else {
        image = std::get<std::shared_ptr<sf::Image>>(frame);
    }
    if (!image) {
        return;
    }
    if (!texture_ || texture_->getSize().x < image->getSize().x ||
        texture_->getSize().y < image->getSize().y) {
        texture_ = std::make_shared<sf::Texture>(*image);
        sf::Sprite::setTexture(*texture_, true);
    } else {
        texture_->update(*image);
    }
    if (run != appliedRun_) {
        appliedRun_ = run;
        appliedFrame_ = std::move(decoded);
        prefetchedFrame_.reset();
#ifndef __EMSCRIPTEN__
        const auto playableFrames =
            std::min(frameRuns_.size(), static_cast<std::size_t>(frameCount_));
        if (run < frameRuns_[playableFrames - 1]) {
            if (const auto* next =
                    std::get_if<std::string>(&frames_[run + 1])) {
                prefetchedFrame_ =
                    ludork::engine::AnimationFrameCache::instance().request(
                        *next, base64Frames_, true);
            }
        }
#endif
    }
}

const std::vector<AnimationSoundEntry>& AnimSprite::getSoundEntries() const {
    return soundEntries_;
}

std::vector<AnimationSoundEntry>& AnimSprite::getSoundEntries() {
    return soundEntries_;
}

float getAnimationVisualDuration(const AnimationSourceData& animationData) {
    if (animationData.visualDuration.has_value()) {
        return *animationData.visualDuration;
    }
    const int frameRate =
        animationData.frameRate > 0
            ? animationData.frameRate
            : ludork::engine::animation_format::DefaultFrameRate;
    if (animationData.visualFrameCount.has_value()) {
        return static_cast<float>(*animationData.visualFrameCount) / frameRate;
    }
    if (animationData.type == SourceType) {
        float visualMaxTime = 0.0f;
        for (const AnimationSourceData::AnimationTimeline& timeline :
             animationData.timeLines) {
            for (const AnimationSourceData::AnimationTimeline::AnimationSegment&
                     segment : timeline.timeSegments) {
                if (segment.type ==
                    ludork::engine::animation_format::FrameSegment) {
                    visualMaxTime =
                        std::max(visualMaxTime, segment.endFrame.time);
                }
            }
        }
        if (visualMaxTime <= 0.0f) {
            return 0.0f;
        }
        return static_cast<float>(std::max(
                   1, static_cast<int>(std::ceil(visualMaxTime * frameRate)))) /
               frameRate;
    }
    if (animationData.duration.has_value()) {
        return *animationData.duration;
    }
    if (animationData.frameCount > 0) {
        return static_cast<float>(animationData.frameCount) / frameRate;
    }
    return 0.0f;
}

void shutdownAnimationResources() noexcept {
    ludork::engine::AnimationFrameCache::instance().clear();
    placeholderTextureStorage().reset();
}

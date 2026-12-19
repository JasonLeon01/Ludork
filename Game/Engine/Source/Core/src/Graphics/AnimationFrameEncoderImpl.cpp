#include <Graphics/AnimationFormat.hpp>
#include "AnimationFrameEncoderImpl.hpp"
#include <Runtime/AssetInputStream.hpp>
#include <Graphics/AnimationSourceData.hpp>
#include <Graphics/AnimationSoundEntry.hpp>

#include <Base64.hpp>
#include <BatchWorkerPool.hpp>
#include <Compression.hpp>
#include <FileWorkers.hpp>
#include <Runtime/AssetStore.hpp>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/System/Angle.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace {

constexpr char SoundSegment[] = "sound";
constexpr float FrameIndexTolerance = 1e-5f;
constexpr float MinimumInterpolationDuration = 1e-4f;
constexpr std::size_t CaptureBudgetBytes = 32 * 1024 * 1024;

std::optional<ludork::engine::animation_compression::SegmentTransform>
getSegmentTransform(
    const AnimationSourceData::AnimationTimeline::AnimationSegment& segment,
    float frameTime) {
    if (frameTime < segment.startFrame.time ||
        frameTime > segment.endFrame.time) {
        return std::nullopt;
    }
    const float duration = segment.endFrame.time - segment.startFrame.time;
    const float factor = duration <= MinimumInterpolationDuration
                             ? 0.0f
                             : (frameTime - segment.startFrame.time) / duration;
    return ludork::engine::animation_compression::SegmentTransform{
        segment.startFrame.position[0] +
            (segment.endFrame.position[0] - segment.startFrame.position[0]) *
                factor,
        segment.startFrame.position[1] +
            (segment.endFrame.position[1] - segment.startFrame.position[1]) *
                factor,
        segment.startFrame.rotation +
            (segment.endFrame.rotation - segment.startFrame.rotation) * factor,
        segment.startFrame.scale[0] +
            (segment.endFrame.scale[0] - segment.startFrame.scale[0]) * factor,
        segment.startFrame.scale[1] +
            (segment.endFrame.scale[1] - segment.startFrame.scale[1]) * factor};
}

std::pair<float, float> getRotatedSize(float width, float height,
                                       float rotation) {
    const float radians = rotation * std::numbers::pi_v<float> / 180.0f;
    const float cosine = std::abs(std::cos(radians));
    const float sine = std::abs(std::sin(radians));
    return {width * cosine + height * sine, width * sine + height * cosine};
}

sf::Texture* getTexture(
    std::unordered_map<int, std::unique_ptr<sf::Texture>>& cache,
    const std::vector<std::string>& assets, int index) {
    const auto existing = cache.find(index);
    if (existing != cache.end()) {
        return existing->second.get();
    }
    if (index < 0 || index >= static_cast<int>(assets.size())) {
        return nullptr;
    }
    const std::string& asset = assets[static_cast<std::size_t>(index)];
    std::unique_ptr<ludork::runtime::AssetInputStream> stream =
        ludork::runtime::assetStore().open(asset);
    std::unique_ptr<sf::Texture> texture = std::make_unique<sf::Texture>();
    if (!texture->loadFromStream(*stream)) {
        throw std::runtime_error("Failed to load animation asset: " + asset);
    }
    sf::Texture* result = texture.get();
    cache.emplace(index, std::move(texture));
    return result;
}

std::string encodeFrame(
    const sf::Image& image, const std::string& imageFormat,
    ludork::engine::animation_compression::AnimationFrameEncoderImpl::Output
        output) {
    const auto memory = image.saveToMemory(imageFormat);
    if (!memory.has_value()) {
        throw std::runtime_error("Failed to encode animation frame");
    }
    std::vector<std::uint8_t> compressed;
    try {
        compressed = ludork::standard::compressZlib(*memory, 9);
    } catch (const std::exception&) {
        throw std::runtime_error("Failed to compress animation frame");
    }
    if (output == ludork::engine::animation_compression::
                      AnimationFrameEncoderImpl::Output::Base64) {
        return ludork::standard::encodeBase64(compressed);
    }
    return {reinterpret_cast<const char*>(compressed.data()),
            compressed.size()};
}

template <typename Visitor>
void visitFrameSegments(
    const std::vector<AnimationSourceData::AnimationTimeline>& timeLines,
    float frameTime, const std::vector<std::string>& assets,
    std::unordered_map<int, std::unique_ptr<sf::Texture>>& cache,
    const Visitor& visit) {
    for (const AnimationSourceData::AnimationTimeline& timeline : timeLines) {
        for (const AnimationSourceData::AnimationTimeline::AnimationSegment&
                 segment : timeline.timeSegments) {
            if (segment.type !=
                ludork::engine::animation_format::FrameSegment) {
                continue;
            }
            sf::Texture* texture = getTexture(cache, assets, segment.asset);
            const std::optional<
                ludork::engine::animation_compression::SegmentTransform>
                transform = getSegmentTransform(segment, frameTime);
            if (texture == nullptr || !transform.has_value()) {
                continue;
            }
            visit(*texture, *transform, segment.flipX);
        }
    }
}

std::optional<sf::Image> captureFrame(
    sf::RenderTexture& target,
    const std::vector<AnimationSourceData::AnimationTimeline>& timeLines,
    float frameTime, const std::vector<std::string>& assets,
    std::unordered_map<int, std::unique_ptr<sf::Texture>>& cache) {
    bool drewSprite = false;
    visitFrameSegments(
        timeLines, frameTime, assets, cache,
        [&](const sf::Texture& texture, const auto& transform, bool flipX) {
            if (!drewSprite) {
                target.clear(sf::Color::Transparent);
                drewSprite = true;
            }
            sf::Sprite sprite(texture);
            const sf::Vector2f textureSize(texture.getSize());
            const sf::Vector2f canvasSize(target.getSize());
            sprite.setOrigin(textureSize / 2.0f);
            sprite.setPosition({transform.x + canvasSize.x / 2.0f,
                                transform.y + canvasSize.y / 2.0f});
            sprite.setRotation(sf::degrees(transform.rotation));
            sprite.setScale(
                {transform.scaleX * (flipX ? -1.0f : 1.0f), transform.scaleY});
            target.draw(sprite);
        });
    if (!drewSprite) {
        return std::nullopt;
    }
    target.display();
    return target.getTexture().copyToImage();
}

}  // namespace

namespace ludork::engine::animation_compression {

AnimationFrameEncoderImpl::AnimationFrameEncoderImpl(
    int frameCount, float frameStep, int frameRate,
    const std::vector<AnimationSourceData::AnimationTimeline>& timeLines,
    const std::vector<std::string>& assets, std::string imageFormat,
    Output output)
    : timeLines_(timeLines),
      assets_(assets),
      frameStep_(frameStep),
      frameRate_(frameRate),
      imageFormat_(std::move(imageFormat)),
      output_(output) {
    result_.duration = frameRate > 0 ? static_cast<float>(frameCount) /
                                           static_cast<float>(frameRate)
                                     : 0.0f;
    result_.frames.resize(static_cast<std::size_t>(std::max(0, frameCount)));
}

AnimationFrameEncoderImpl::~AnimationFrameEncoderImpl() {
    for (const auto& pending : pending_) {
        pending.task->cancel();
    }
}

void AnimationFrameEncoderImpl::measureFrame() {
    visitFrameSegments(
        timeLines_, static_cast<float>(measured_) * frameStep_, assets_,
        textures_,
        [&](const sf::Texture& texture, const auto& transform, bool) {
            const sf::Vector2f size(texture.getSize());
            const auto [width, height] = getRotatedSize(
                size.x * std::abs(transform.scaleX),
                size.y * std::abs(transform.scaleY), transform.rotation);
            maxX_ = std::max({maxX_, std::abs(transform.x - width / 2.0f),
                              std::abs(transform.x + width / 2.0f)});
            maxY_ = std::max({maxY_, std::abs(transform.y - height / 2.0f),
                              std::abs(transform.y + height / 2.0f)});
        });
    ++measured_;
}

void AnimationFrameEncoderImpl::createTarget() {
    const unsigned int width =
        std::max(1u, static_cast<unsigned int>(std::ceil(maxX_ * 2.0f)));
    const unsigned int height =
        std::max(1u, static_cast<unsigned int>(std::ceil(maxY_ * 2.0f)));
    target_.emplace(sf::Vector2u{width, height});
    batchLimit_ = std::clamp(CaptureBudgetBytes / 4 / width / height,
                             std::size_t{1}, standard::fileWorkerCount());
}

void AnimationFrameEncoderImpl::enqueueFrame() {
    const std::size_t index = captured_++;
    if (!target_->setActive(true)) {
        throw std::runtime_error("Failed to activate animation render texture");
    }
    auto image = captureFrame(*target_, timeLines_,
                              static_cast<float>(index) * frameStep_, assets_,
                              textures_);
    if (!image) {
        transparent_.push_back(index);
        if (transparent_.size() > 1) {
            return;
        }
        image.emplace(target_->getSize(), sf::Color::Transparent);
    }
    auto bytes = std::make_shared<std::string>();
    auto task = workers_.submit(0, [image = std::move(*image), bytes,
                                    format = imageFormat_, output = output_] {
        *bytes = encodeFrame(image, format, output);
    });
    pending_.push_back({index, std::move(bytes), std::move(task)});
}

bool AnimationFrameEncoderImpl::advance(std::optional<double> milliseconds) {
    const auto started = std::chrono::steady_clock::now();
    const auto count = result_.frames.size();
    do {
        if (complete_) {
            return true;
        }
        if (measured_ < count) {
            measureFrame();
        } else if (!target_) {
            createTarget();
        } else if (captured_ < count && pending_.size() < batchLimit_) {
            enqueueFrame();
        } else if (!pending_.empty()) {
            const auto& pending = pending_.front();
#ifndef __EMSCRIPTEN__
            if (milliseconds && !pending.task->ready()) {
                return false;
            }
#endif
            // On WebGL wait() runs queued work on this thread within the step.
            pending.task->wait();
            result_.frames[pending.index] = std::move(*pending.bytes);
            pending_.pop_front();
        } else if (transparent_.size() > 1) {
            result_.frames[transparent_.back()] =
                result_.frames[transparent_.front()];
            transparent_.pop_back();
        } else {
            finishSounds();
            complete_ = true;
            return true;
        }
    } while (!milliseconds || std::chrono::duration<double, std::milli>(
                                  std::chrono::steady_clock::now() - started)
                                      .count() < *milliseconds);
    return false;
}

void AnimationFrameEncoderImpl::finishSounds() {
    for (const AnimationSourceData::AnimationTimeline& timeline : timeLines_) {
        for (const AnimationSourceData::AnimationTimeline::AnimationSegment&
                 segment : timeline.timeSegments) {
            if (segment.type != SoundSegment) {
                continue;
            }
            AnimationSoundEntry entry;
            if (segment.asset >= 0 &&
                segment.asset < static_cast<int>(assets_.size())) {
                entry.asset = assets_[static_cast<std::size_t>(segment.asset)];
            }
            entry.startFrame = std::max(
                0, static_cast<int>(
                       std::floor(segment.startFrame.time * frameRate_ +
                                  FrameIndexTolerance)));
            entry.endFrame = std::max(
                0,
                static_cast<int>(std::ceil(segment.endFrame.time * frameRate_ -
                                           FrameIndexTolerance)));
            entry.originalDuration = segment.originalDuration;
            entry.stopAtEndFrame = segment.originalDuration.has_value() &&
                                   *segment.originalDuration > 0.0f &&
                                   segment.endFrame.time -
                                           segment.startFrame.time +
                                           ludork::engine::animation_format::
                                               SoundDurationTolerance <
                                       *segment.originalDuration;
            result_.sounds.push_back(std::move(entry));
        }
    }
}

AnimationFrameEncoderImpl::Result&
AnimationFrameEncoderImpl::completedResult() {
    if (!complete_) {
        throw std::logic_error("Animation compression is incomplete");
    }
    return result_;
}

}  // namespace ludork::engine::animation_compression

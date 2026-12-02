#include <Graphics/AnimationFormat.hpp>
#include <AnimSprite.hpp>
#include <Runtime/AssetInputStream.hpp>
#include <Graphics/AnimationSourceData.hpp>
#include <Graphics/AnimationSoundEntry.hpp>
#include <Graphics/AnimationTimeTag.hpp>
#include <Graphics/CompressAnimation.hpp>

#include "CompressAnimationImpl.hpp"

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
enum class FrameOutput {
    Binary,
    Base64
};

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

std::string encodeFrame(const sf::Image& image, const std::string& imageFormat,
                        FrameOutput output) {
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
    if (output == FrameOutput::Base64) {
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

std::vector<AnimationTimeTag> sortedTimeTags(
    const std::vector<AnimationTimeTag>& source) {
    std::vector<AnimationTimeTag> result = source;
    std::stable_sort(
        result.begin(), result.end(),
        [](const AnimationTimeTag& left, const AnimationTimeTag& right) {
            return left.time < right.time;
        });
    return result;
}

ludork::engine::animation_compression::CompressedAnimationFrames
compressAnimationFrames(
    int frameCount, float frameStep, int frameRate,
    const std::vector<AnimationSourceData::AnimationTimeline>& timeLines,
    const std::vector<std::string>& assets, const std::string& imageFormat,
    FrameOutput output) {
    ludork::engine::animation_compression::CompressedAnimationFrames result;
    result.duration = frameRate > 0 ? static_cast<float>(frameCount) /
                                          static_cast<float>(frameRate)
                                    : 0.0f;

    std::unordered_map<int, std::unique_ptr<sf::Texture>> cache;
    float maxX = 0.0f;
    float maxY = 0.0f;
    for (int frame = 0; frame < frameCount; ++frame) {
        visitFrameSegments(
            timeLines, frame * frameStep, assets, cache,
            [&](const sf::Texture& texture, const auto& transform, bool) {
                const sf::Vector2f size(texture.getSize());
                const auto [width, height] = getRotatedSize(
                    size.x * std::abs(transform.scaleX),
                    size.y * std::abs(transform.scaleY), transform.rotation);
                maxX = std::max({maxX, std::abs(transform.x - width / 2.0f),
                                 std::abs(transform.x + width / 2.0f)});
                maxY = std::max({maxY, std::abs(transform.y - height / 2.0f),
                                 std::abs(transform.y + height / 2.0f)});
            });
    }
    const unsigned int width =
        std::max(1u, static_cast<unsigned int>(std::ceil(maxX * 2.0f)));
    const unsigned int height =
        std::max(1u, static_cast<unsigned int>(std::ceil(maxY * 2.0f)));
    sf::RenderTexture target({width, height});
    if (!target.setActive(true)) {
        throw std::runtime_error("Failed to activate animation render texture");
    }

    const auto count = static_cast<std::size_t>(std::max(0, frameCount));
    result.frames.resize(count);
    const auto batchLimit =
        std::clamp(CaptureBudgetBytes / 4 / width / height, std::size_t{1},
                   ludork::standard::fileWorkerCount());
    ludork::standard::BatchWorkerPool workers;
    std::vector<std::pair<std::size_t, sf::Image>> batch;
    batch.reserve(std::min(batchLimit, count));
    std::vector<std::size_t> transparentFrames;
    for (std::size_t next = 0; next < count;) {
        batch.clear();
        while (next < count && batch.size() < batchLimit) {
            const std::size_t index = next++;
            auto image = captureFrame(target, timeLines, index * frameStep,
                                      assets, cache);
            if (!image) {
                transparentFrames.push_back(index);
                if (transparentFrames.size() > 1) {
                    continue;
                }
                image.emplace(target.getSize(), sf::Color::Transparent);
            }
            batch.emplace_back(index, std::move(*image));
        }
        workers.run(batch.size(), [&](std::size_t i) {
            const auto& [index, image] = batch[i];
            result.frames[index] = encodeFrame(image, imageFormat, output);
        });
    }
    for (std::size_t i = 1; i < transparentFrames.size(); ++i) {
        result.frames[transparentFrames[i]] =
            result.frames[transparentFrames.front()];
    }

    for (const AnimationSourceData::AnimationTimeline& timeline : timeLines) {
        for (const AnimationSourceData::AnimationTimeline::AnimationSegment&
                 segment : timeline.timeSegments) {
            if (segment.type != SoundSegment) {
                continue;
            }
            AnimationSoundEntry entry;
            if (segment.asset >= 0 &&
                segment.asset < static_cast<int>(assets.size())) {
                entry.asset = assets[static_cast<std::size_t>(segment.asset)];
            }
            entry.startFrame =
                std::max(0, static_cast<int>(
                                std::floor(segment.startFrame.time * frameRate +
                                           FrameIndexTolerance)));
            entry.endFrame = std::max(
                0,
                static_cast<int>(std::ceil(segment.endFrame.time * frameRate -
                                           FrameIndexTolerance)));
            entry.originalDuration = segment.originalDuration;
            entry.stopAtEndFrame = segment.originalDuration.has_value() &&
                                   *segment.originalDuration > 0.0f &&
                                   segment.endFrame.time -
                                           segment.startFrame.time +
                                           ludork::engine::animation_format::
                                               SoundDurationTolerance <
                                       *segment.originalDuration;
            result.sounds.push_back(std::move(entry));
        }
    }
    return result;
}

}  // namespace

std::tuple<float, std::vector<std::string>, std::vector<AnimationSoundEntry>>
C_CompressAnimation(
    int frameCount, float frameStep, int frameRate,
    const std::vector<AnimationSourceData::AnimationTimeline>& timeLines,
    const std::vector<std::string>& assets, const std::string& imageFormat) {
    ludork::engine::animation_compression::CompressedAnimationFrames result =
        compressAnimationFrames(frameCount, frameStep, frameRate, timeLines,
                                assets, imageFormat, FrameOutput::Binary);
    return {result.duration, std::move(result.frames),
            std::move(result.sounds)};
}

AnimSprite::AnimationData compressAnimation(
    std::optional<AnimationSourceData> sourceValue,
    const std::string& imageFormat) {
    if (!sourceValue.has_value() ||
        (sourceValue->type.empty() && sourceValue->name.empty() &&
         sourceValue->frameRate == 0 && sourceValue->frameCount == 0 &&
         !sourceValue->visualFrameCount.has_value() &&
         !sourceValue->duration.has_value() &&
         !sourceValue->visualDuration.has_value() &&
         sourceValue->timeLines.empty() && sourceValue->assets.empty())) {
        AnimSprite::AnimationData empty;
        empty.frameRate = 0;
        empty.frameCount = 0;
        empty.visualFrameCount = 0;
        empty.duration = 0.0f;
        empty.visualDuration = 0.0f;
        if (sourceValue.has_value()) {
            empty.timeTags = sortedTimeTags(sourceValue->timeTags);
        }
        return empty;
    }

    const AnimationSourceData& source = *sourceValue;
    AnimSprite::AnimationData result;
    result.name = source.name;
    result.frameRate = source.frameRate > 0
                           ? source.frameRate
                           : ludork::engine::animation_format::DefaultFrameRate;
    result.timeTags = sortedTimeTags(source.timeTags);

    float maxTime = 0.0f;
    float visualMaxTime = 0.0f;
    for (const AnimationSourceData::AnimationTimeline& timeline :
         source.timeLines) {
        for (const AnimationSourceData::AnimationTimeline::AnimationSegment&
                 segment : timeline.timeSegments) {
            maxTime = std::max(maxTime, segment.endFrame.time);
            if (segment.type ==
                ludork::engine::animation_format::FrameSegment) {
                visualMaxTime = std::max(visualMaxTime, segment.endFrame.time);
            }
        }
    }
    result.frameCount =
        std::max(1, static_cast<int>(std::ceil(maxTime * result.frameRate)));
    const int visualFrameCount =
        visualMaxTime > 0.0f
            ? std::max(1, static_cast<int>(
                              std::ceil(visualMaxTime * result.frameRate)))
            : 0;
    result.visualFrameCount = visualFrameCount;
    result.duration = static_cast<float>(result.frameCount) / result.frameRate;
    result.visualDuration =
        static_cast<float>(visualFrameCount) / result.frameRate;

    const float frameStep = 1.0f / result.frameRate;
    ludork::engine::animation_compression::CompressedAnimationFrames
        compressed = compressAnimationFrames(
            result.frameCount, frameStep, result.frameRate, source.timeLines,
            source.assets, imageFormat, FrameOutput::Base64);
    result.duration = compressed.duration;
    result.frames.reserve(compressed.frames.size());
    for (std::string& frame : compressed.frames) {
        result.frames.emplace_back(std::move(frame));
    }
    result.sounds = std::move(compressed.sounds);
    return result;
}

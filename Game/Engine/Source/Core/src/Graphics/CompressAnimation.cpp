#include <Graphics/CompressAnimation.hpp>
#include <Graphics/AnimationCompressionRequest.hpp>
#include "AnimationFrameEncoderImpl.hpp"
#include <utility>

std::tuple<float, std::vector<std::string>, std::vector<AnimationSoundEntry>>
C_CompressAnimation(
    int frameCount, float frameStep, int frameRate,
    const std::vector<AnimationSourceData::AnimationTimeline>& timeLines,
    const std::vector<std::string>& assets, const std::string& imageFormat) {
    using Encoder =
        ludork::engine::animation_compression::AnimationFrameEncoderImpl;
    Encoder encoder(frameCount, frameStep, frameRate, timeLines, assets,
                    imageFormat, Encoder::Output::Binary);
    encoder.advance(std::nullopt);
    auto& result = encoder.completedResult();
    return {result.duration, std::move(result.frames),
            std::move(result.sounds)};
}

AnimSprite::AnimationData compressAnimation(
    std::optional<AnimationSourceData> source, const std::string& imageFormat) {
    return ludork::engine::AnimationCompressionRequest(std::move(source),
                                                       imageFormat)
        .finish();
}

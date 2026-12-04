#include <Graphics/AnimationCompressionRequest.hpp>
#include "AnimationCompressionRequestImpl.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace {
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

}  // namespace

namespace ludork::engine {

AnimationCompressionRequest::Impl::Impl(
    std::optional<AnimationSourceData> sourceValue,
    const std::string& imageFormat)
    : source(std::move(sourceValue)) {
    if (!source.has_value() ||
        (source->type.empty() && source->name.empty() &&
         source->frameRate == 0 && source->frameCount == 0 &&
         !source->visualFrameCount.has_value() &&
         !source->duration.has_value() && !source->visualDuration.has_value() &&
         source->timeLines.empty() && source->assets.empty())) {
        result.frameRate = 0;
        result.frameCount = 0;
        result.visualFrameCount = 0;
        result.duration = 0.0f;
        result.visualDuration = 0.0f;
        if (source.has_value()) {
            result.timeTags = sortedTimeTags(source->timeTags);
        }
        return;
    }

    result.name = source->name;
    result.frameRate = source->frameRate > 0
                           ? source->frameRate
                           : ludork::engine::animation_format::DefaultFrameRate;
    result.timeTags = sortedTimeTags(source->timeTags);

    float maxTime = 0.0f;
    float visualMaxTime = 0.0f;
    for (const AnimationSourceData::AnimationTimeline& timeline :
         source->timeLines) {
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

    encoder.emplace(
        result.frameCount, 1.0f / result.frameRate, result.frameRate,
        source->timeLines, source->assets, imageFormat,
        animation_compression::AnimationFrameEncoderImpl::Output::Base64);
}

AnimationCompressionRequest::AnimationCompressionRequest(
    std::optional<AnimationSourceData> source, const std::string& imageFormat)
    : impl_(std::make_unique<Impl>(std::move(source), imageFormat)) {}

AnimationCompressionRequest::~AnimationCompressionRequest() = default;

bool AnimationCompressionRequest::step(double milliseconds) {
    if (!impl_) {
        throw std::logic_error("Animation compression request is closed");
    }
    if (impl_->failure) {
        std::rethrow_exception(impl_->failure);
    }
    if (!std::isfinite(milliseconds) || milliseconds <= 0.0) {
        throw std::invalid_argument(
            "Animation compression budget must be positive and finite");
    }
    try {
        return !impl_->encoder || impl_->encoder->advance(milliseconds);
    } catch (...) {
        impl_->failure = std::current_exception();
        impl_->encoder.reset();
        throw;
    }
}

AnimSprite::AnimationData AnimationCompressionRequest::finish() {
    if (!impl_) {
        throw std::logic_error("Animation compression request is closed");
    }
    if (impl_->encoder) {
        impl_->encoder->advance(std::nullopt);
    }
    return takeResult();
}

AnimSprite::AnimationData AnimationCompressionRequest::takeResult() {
    if (!impl_) {
        throw std::logic_error("Animation compression request is closed");
    }
    if (impl_->failure) {
        std::rethrow_exception(impl_->failure);
    }
    if (impl_->encoder) {
        auto& compressed = impl_->encoder->completedResult();
        impl_->result.frames.reserve(compressed.frames.size());
        impl_->result.duration = compressed.duration;
        for (std::string& frame : compressed.frames) {
            impl_->result.frames.emplace_back(std::move(frame));
        }
        impl_->result.sounds = std::move(compressed.sounds);
    }
    auto result = std::move(impl_->result);
    impl_.reset();
    return result;
}

void AnimationCompressionRequest::cancel() {
    impl_.reset();
}

}  // namespace ludork::engine

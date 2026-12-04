#pragma once

#include <Graphics/AnimationCompressionRequest.hpp>
#include "AnimationFrameEncoderImpl.hpp"
#include <exception>

namespace ludork::engine {
struct AnimationCompressionRequest::Impl {
    Impl(std::optional<AnimationSourceData> sourceValue,
         const std::string& imageFormat);
    std::optional<AnimationSourceData> source;
    AnimSprite::AnimationData result;
    std::exception_ptr failure;
    std::optional<animation_compression::AnimationFrameEncoderImpl> encoder;
};
}  // namespace ludork::engine

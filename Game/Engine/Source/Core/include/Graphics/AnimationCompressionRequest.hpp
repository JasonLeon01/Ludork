#pragma once

#include <AnimSprite.hpp>
#include <Graphics/AnimationSourceData.hpp>

namespace ludork::engine {

BIND_CLASS(metadata = false)
class LUDORK_ENGINE_API AnimationCompressionRequest {
public:
    BIND_INIT()
    AnimationCompressionRequest(std::optional<AnimationSourceData> source,
                                const std::string& imageFormat = "png");
    ~AnimationCompressionRequest();

    /// Advance measurement and GPU capture on the caller, yielding while
    /// encoded frames are pending.
    BIND_METHOD(metadata = false)
    bool step(double milliseconds);

    /// Move the completed animation out of this request once.
    BIND_METHOD(metadata = false)
    AnimSprite::AnimationData takeResult();
    BIND_METHOD(metadata = false)
    void cancel();

    AnimSprite::AnimationData finish();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace ludork::engine

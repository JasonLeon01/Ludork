#pragma once

#include <BatchWorkerPool.hpp>
#include <Graphics/AnimationSourceData.hpp>
#include <Graphics/AnimationSoundEntry.hpp>
#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Graphics/Texture.hpp>

#include <chrono>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace ludork::engine::animation_compression {

struct SegmentTransform {
    float x;
    float y;
    float rotation;
    float scaleX;
    float scaleY;
};

class AnimationFrameEncoderImpl {
public:
    enum class Output {
        Binary,
        Base64
    };
    struct Result {
        float duration = 0.0f;
        std::vector<std::string> frames;
        std::vector<AnimationSoundEntry> sounds;
    };
    AnimationFrameEncoderImpl(
        int frameCount, float frameStep, int frameRate,
        const std::vector<AnimationSourceData::AnimationTimeline>& timeLines,
        const std::vector<std::string>& assets, std::string imageFormat,
        Output output);
    ~AnimationFrameEncoderImpl();
    bool advance(std::optional<double> milliseconds);
    Result& completedResult();

private:
    struct PendingFrame {
        std::size_t index;
        std::shared_ptr<std::string> bytes;
        std::shared_ptr<standard::BatchWorkerPool::Task> task;
    };
    void measureFrame();
    void createTarget();
    void enqueueFrame();
    void finishSounds();

    const std::vector<AnimationSourceData::AnimationTimeline>& timeLines_;
    const std::vector<std::string>& assets_;
    const float frameStep_;
    const int frameRate_;
    const std::string imageFormat_;
    const Output output_;
    Result result_;
    std::size_t measured_ = 0;
    std::size_t captured_ = 0;
    float maxX_ = 0;
    float maxY_ = 0;
    std::size_t batchLimit_ = 1;
    std::unordered_map<int, std::unique_ptr<sf::Texture>> textures_;
    std::optional<sf::RenderTexture> target_;
    standard::BatchWorkerPool workers_;
    std::deque<PendingFrame> pending_;
    std::vector<std::size_t> transparent_;
    bool complete_ = false;
};
}  // namespace ludork::engine::animation_compression

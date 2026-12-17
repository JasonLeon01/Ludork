#pragma once

#include <CoreMinimal.hpp>
#include <EngineRuntimeApi.hpp>
#include <Emitters/EmitterConfiguration.hpp>
#include <Runtime/Graphics/EmitterParameters.hpp>
#include <Runtime/Graphics/EmitterStatistics.hpp>
#include <optional>

namespace ludork::runtime::graphics {
class GpuDistortionPass;
}

BIND_CLASS()
class LUDORK_ENGINE_API Emitter : public RuntimeObject {
public:
    LUDORK_CAST_DERIVED(Emitter, RuntimeObject)

    BIND_INIT(defaults = {""})
    explicit Emitter(const std::string& resourceKey = "");
    ~Emitter() override;

    BIND_METHOD()
    void load(const std::string& resourceKey);
    BIND_METHOD(metadata = false)
    void setConfiguration(const EmitterConfiguration& configuration);
    BIND_METHOD(metadata = false)
    EmitterConfiguration getConfiguration() const;
    BIND_METHOD(Pure = true)
    std::vector<AnimationTimeTag> getAllTimeTags() const;
    BIND_METHOD()
    void play();
    BIND_METHOD()
    void pause();
    BIND_METHOD()
    void resume();
    BIND_METHOD()
    void restart();
    BIND_METHOD(defaults = {true})
    void stop(bool clear = true);
    BIND_METHOD()
    void emit(const std::string& trackName, int count);
    BIND_METHOD()
    void breakTrail(const std::string& trackName);
    BIND_METHOD()
    void setSpeed(float speed);
    BIND_METHOD()
    void setColour(const sf::Color& colour);
    BIND_METHOD()
    void setColourParameter(const std::string& name, const sf::Color& value);
    BIND_METHOD()
    void resetColourParameter(const std::string& name);
    BIND_METHOD()
    void setFloatParameter(const std::string& name, float value);
    BIND_METHOD()
    void resetFloatParameter(const std::string& name);
    BIND_METHOD()
    void setVector2Parameter(const std::string& name, sf::Vector2f value);
    BIND_METHOD()
    void resetVector2Parameter(const std::string& name);
    BIND_METHOD()
    void resetParameters();
    BIND_METHOD(Pure = true)
    float getSpeed() const;
    BIND_METHOD(Pure = true)
    float getTime() const;
    BIND_METHOD(Pure = true)
    bool isPlaying() const;
    BIND_METHOD(Pure = true)
    int getCapacity() const;
    BIND_METHOD(metadata = false)
    ludork::runtime::graphics::EmitterStatistics getStatistics() const;
    BIND_METHOD()
    void setProfiling(bool enabled);

    using TrailMotion = sf::Vector2f (*)(double);
    void tick(float deltaTime, std::vector<std::string>* sounds = nullptr,
              TrailMotion motion = nullptr);
    void drawRibbonGuides(sf::RenderTarget& target,
                          const std::optional<std::string>& onlyTrack);
    void draw(sf::RenderTarget& target, sf::RenderStates states = {},
              const std::optional<std::string>& onlyTrack = std::nullopt);
    bool hasDistortion() const;
    void drawDistortion(
        ludork::runtime::graphics::GpuDistortionPass& pass,
        const sf::View& view, float opacity = 1.f,
        const std::optional<std::string>& onlyTrack = std::nullopt);
    void setParameters(
        const ludork::runtime::graphics::EmitterParameters& parameters);
    void setHostTransform(const sf::Transform& transform);
    void resetHostMotion();
    bool isWarming() const;
    void shutdown() noexcept;
    static void collectGarbage() noexcept;

private:
    friend class EmitterScheduler;
    void advance(float deltaTime, bool collectRetired,
                 std::vector<std::string>* sounds, TrailMotion motion);

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

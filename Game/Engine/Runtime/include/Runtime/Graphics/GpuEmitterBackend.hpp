#pragma once

#include <RuntimeApi.hpp>
#include <Runtime/Graphics/EmitterParameters.hpp>
#include <Runtime/Graphics/EmitterStatistics.hpp>
#include <Runtime/Graphics/GpuEmitterConfiguration.hpp>
#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/RenderStates.hpp>
#include <SFML/Graphics/Transform.hpp>
#include <SFML/System/Vector2.hpp>
#include <memory>
#include <optional>
#include <string>

namespace sf {
class RenderTarget;
class View;
}  // namespace sf

namespace ludork::runtime::graphics {

class GpuDistortionPass;

class LUDORK_RUNTIME_API GpuEmitterBackend {
public:
    struct SceneTextures;
    // Acquire and release the lease on the scene's render thread. Particle
    // tracks on that thread share its unsynchronised texture cache.
    [[nodiscard]] static std::shared_ptr<SceneTextures> retainSceneTextures();

    GpuEmitterBackend();
    ~GpuEmitterBackend();
    GpuEmitterBackend(const GpuEmitterBackend&) = delete;
    GpuEmitterBackend& operator=(const GpuEmitterBackend&) = delete;

    void setConfiguration(GpuEmitterConfiguration configuration);
    void play();
    void pause();
    void resume();
    void restart();
    void stop(bool clear);
    void emit(const std::string& trackName, int count);
    void setSpeed(float speed);
    void setColour(const sf::Color& colour);
    void setColourParameter(const std::string& name,
                            std::optional<sf::Color> value);
    void setFloatParameter(const std::string& name, std::optional<float> value);
    void setVector2Parameter(const std::string& name,
                             std::optional<sf::Vector2f> value);
    void setParameters(const EmitterParameters& parameters);
    float getSpeed() const;
    double getTime() const;
    bool isDraining() const;
    bool isPlaying() const;
    int getCapacity() const;
    EmitterStatistics getStatistics() const;
    void setProfiling(bool enabled);
    void tick(float deltaTime);
    using TrailMotion = sf::Vector2f (*)(double);
    double tick(float deltaTime, bool collectRetired,
                TrailMotion motion = nullptr);
    void breakTrail(const std::string& trackName);
    void drawRibbonGuides(sf::RenderTarget& target,
                          const std::optional<std::string>& onlyTrack);
    void draw(sf::RenderTarget& target, sf::RenderStates states,
              const std::optional<std::string>& onlyTrack = std::nullopt);
    bool hasDistortion() const;
    void drawDistortion(GpuDistortionPass& pass, const sf::View& view,
                        float opacity,
                        const std::optional<std::string>& onlyTrack);
    void setHostTransform(const sf::Transform& transform);
    void resetHostMotion();
    bool isWarming() const;
    void shutdown() noexcept;
    static bool hasPendingGarbage() noexcept;
    static void collectGarbage() noexcept;

private:
    static constexpr float MaximumPlaybackSpeed = 100;
    static constexpr int MaximumPrewarmStepsPerFrame = 120;
    static constexpr int MaximumSimulationStepsPerFrame = 240;
    static constexpr float PrewarmTimeTolerance = 1e-6f;
    static constexpr double SimulationStepTolerance = 1e-8;

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace ludork::runtime::graphics

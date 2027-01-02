#pragma once
#include <Runtime/Graphics/GpuEmitterBackend.hpp>
#include <Runtime/Graphics/GpuEmitterConfiguration.hpp>
#include "GpuResourcesImpl.hpp"
#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/Graphics/RenderStates.hpp>
#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ludork::runtime::graphics {
class GpuRibbonImpl;

struct GpuEmitterBackend::SceneTextures {
    std::deque<std::shared_ptr<sf::Texture>> recent;
    std::uint64_t pixels = 0;
    void retain(const std::shared_ptr<sf::Texture>& texture);
};

class GpuTrackImpl {
public:
    GpuEmitterConfiguration::Track definition;
    std::shared_ptr<GpuResourcesImpl> resources;
    std::shared_ptr<sf::Texture> texture;
    std::vector<std::array<std::shared_ptr<sf::rhi::Buffer>, 2>> buffers;
    std::shared_ptr<sf::rhi::Texture> curves;
    int input = 0;
    std::uint64_t births = 0;
    double credit = 0;
    int pending = 0;
    bool initializedResident = false;
    float lastBirth = 0;
    float warmTime = 0;
    float warmEnd = 0;
    sf::Color parameterColour = sf::Color::White;
    float emissionScale = 1;
    float sizeScale = 1;
    float distortionScale = 1;
    GpuTrackImpl(const GpuEmitterConfiguration::Track& data,
                 std::shared_ptr<GpuResourcesImpl> gpu);
    ~GpuTrackImpl();
    void reset();
    void setVector2Parameter(const std::string& name,
                             std::optional<sf::Vector2f> value);
    void step(float previous, float current, float delta, float distance,
              const sf::Vector2f& motion, const sf::Transform& host, int seed,
              bool draining);
    void stepChild(const GpuTrackImpl& parent, float time, float delta,
                   const sf::Transform& host, int seed, bool draining);
    void stepRibbon(float previous, float current, const sf::Transform& host,
                    int seed, bool draining);
    sf::Vector2f ribbonOrigin(const sf::Transform& host) const;
    void breakTrail();
    static sf::Transform interpolateHost(const sf::Transform& from,
                                         const sf::Transform& to,
                                         float progress);
    std::size_t ribbonPointCount() const;
    void drawRibbonGuides(sf::RenderTarget& target, const sf::Transform& host);
    void draw(sf::RenderTarget& target, const sf::RenderStates& states,
              const sf::Transform& host, const sf::Color& colour);
    bool hasDistortion() const;
    void drawDistortion(sf::RenderTarget& target,
                        const sf::RenderStates& states,
                        const sf::Transform& host, const sf::Color& colour);

private:
    static constexpr std::uint32_t GenerationStride = 13u;
    static constexpr std::uint32_t GroupStride = 4099u;

    gpu_particle_layout::TrackUniforms trackUniforms_;
    double burstCredit_ = 0;
    bool singleBurst_ = false;
    int lastSpawnCount_ = 0;
    bool hasNoise_ = false;
    bool distortionAvailable_ = false;
    bool distortionActive_ = false;
    std::shared_ptr<sf::Texture> distortionTexture_;
    std::unique_ptr<GpuRibbonImpl> ribbon_;
    std::uint32_t seedSalt_;
    float simulationTime(float current) const;
    void prepareParticles();
    void simulate(float time, float delta, int count,
                  const sf::Vector2f& motion, const sf::Transform& host,
                  int seed, bool draining, bool reset,
                  const GpuTrackImpl* parent = nullptr);
    sf::Transform transform(const sf::Transform& host,
                            sf::Vector2f& shapeScale) const;
    void drawGeometry(sf::RenderTarget& target, const sf::RenderStates& states,
                      const sf::Transform& host, const sf::Color& colour,
                      bool distortion);
    void configureSprite(sf::Shader& program, const sf::Transform& pose) const;
};
}  // namespace ludork::runtime::graphics

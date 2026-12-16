#pragma once
#include <Runtime/Graphics/GpuEmitterConfiguration.hpp>
#include "GpuResourcesImpl.hpp"
#include <SFML/Graphics/Texture.hpp>
#include <SFML/Graphics/RenderStates.hpp>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace ludork::runtime::graphics {
class GpuTrackImpl {
public:
    GpuEmitterConfiguration::Track definition;
    std::shared_ptr<GpuResourcesImpl> resources;
    std::shared_ptr<sf::Texture> texture;
    std::array<std::shared_ptr<sf::rhi::Buffer>, 2> buffers;
    std::shared_ptr<sf::rhi::Texture> curves;
    int input = 0;
    std::uint64_t births = 0;
    double credit = 0;
    int pending = 0;
    bool initializedResident = false;
    float lastBirth = 0;
    float warmTime = 0;
    float warmEnd = 0;
    GpuTrackImpl(const GpuEmitterConfiguration::Track& data,
                 std::shared_ptr<GpuResourcesImpl> gpu);
    ~GpuTrackImpl();
    void reset();
    void setVector2Parameter(const std::string& name,
                             std::optional<sf::Vector2f> value);
    void step(float previous, float current, float delta, float distance,
              const sf::Vector2f& motion, const sf::Transform& host, int seed,
              bool draining);
    void draw(sf::RenderTarget& target, const sf::RenderStates& states,
              const sf::Transform& host, const sf::Color& colour);

private:
    static constexpr std::uint32_t NameHashOffset = 2166136261u;
    static constexpr std::uint32_t NameHashPrime = 16777619u;
    static constexpr std::uint32_t GenerationStride = 13u;

    gpu_particle_layout::TrackUniforms trackUniforms_;
    bool hasNoise_ = false;
    std::uint32_t seedSalt_ = NameHashOffset;
    void simulate(float time, float delta, int count,
                  const sf::Vector2f& motion, const sf::Transform& host,
                  int seed, bool draining, bool reset);
    sf::Transform transform(const sf::Transform& host,
                            sf::Vector2f& shapeScale) const;
};
}  // namespace ludork::runtime::graphics

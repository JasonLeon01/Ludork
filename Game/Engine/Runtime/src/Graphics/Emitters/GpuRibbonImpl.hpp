#pragma once

#include "GpuParticleLayout.hpp"
#include <Runtime/Graphics/GpuEmitterConfiguration.hpp>
#include <SFML/Graphics/RHI/Device.hpp>
#include <SFML/Graphics/Transform.hpp>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace ludork::runtime::graphics {

class GpuRibbonImpl {
public:
    explicit GpuRibbonImpl(const GpuEmitterConfiguration::Track& definition);
    void reset();
    void breakTrail();
    void step(float previous, float current, const sf::Transform& pose,
              sf::Vector2f shapeScale, std::uint32_t seed, bool draining);
    std::size_t pointCount() const;
    bool drawable() const;
    sf::Transform drawTransform(const sf::Transform& pose) const;
    void configure(sf::Shader& shader, float sizeScale, bool distortion) const;
    void draw(sf::rhi::Device& device, sf::rhi::RenderTarget& target,
              const sf::rhi::TargetState& state,
              const sf::rhi::DrawSettings& settings, float sizeScale);
    void drawGuides(sf::RenderTarget& target, const sf::Transform& pose,
                    float sizeScale);

private:
    using Vertex = gpu_particle_layout::RibbonVertex;
    struct Point {
        sf::Vector2f origin;
        sf::Vector2f arcOffset;
        sf::Vector2f axisX;
        sf::Vector2f axisY;
        float time;
        std::uint32_t segment;
        float colourRandom;
        double distance;
    };

    const GpuEmitterConfiguration::Track& track_;
    const EmitterRibbon& ribbon_;
    std::vector<Point> points_;
    std::vector<double> arcTurns_;
    double cycleTravel_ = 0;
    std::size_t first_ = 0;
    std::size_t count_ = 0;
    std::size_t connections_ = 0;
    std::uint32_t segment_ = 0;
    bool disconnected_ = true;
    float time_ = 0;
    std::optional<sf::Transform> previousPose_;
    sf::Vector2f previousScale_{1.f, 1.f};
    float geometryScale_ = 0;
    bool dirty_ = false;
    bool uploaded_ = false;
    std::vector<Vertex> vertices_;
    std::shared_ptr<sf::rhi::Buffer> buffer_;

    Point& point(std::size_t index);
    void removeOldest();
    void append(Point sample, std::uint32_t seed);
    void sampleTrail(float time, const sf::Transform& pose, std::uint32_t seed);
    void prepareArc();
    double arcAngle(double phase) const;
    double arcPhase(double start, double end, double a, double b,
                    double hostRate, double fraction) const;
    void sampleArc(float previous, float current, const sf::Transform& pose,
                   sf::Vector2f shapeScale, std::uint32_t seed);
    double curve(double t, std::size_t component) const;
    void build(float sizeScale);
    void strip(std::size_t first, std::size_t end, float sizeScale);
};

}  // namespace ludork::runtime::graphics

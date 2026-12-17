#include <Runtime/Graphics/GpuDistortionPass.hpp>
#include "GpuParticleLayout.hpp"

#include <Runtime/Graphics/GpuEmitterShaders.hpp>
#include <Runtime/Graphics/ShaderCache.hpp>
#include <SFML/Graphics/RenderStates.hpp>
#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Graphics/Shader.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <cmath>
#include <stdexcept>

namespace ludork::runtime::graphics {

GpuDistortionPass::GpuDistortionPass() = default;
GpuDistortionPass::~GpuDistortionPass() = default;

void GpuDistortionPass::begin(sf::Vector2u pixelSize,
                              sf::Vector2f logicalSize) {
    active_ = false;
    ready_ = false;
    size_ = {pixelSize.x / 2 + pixelSize.x % 2,
             pixelSize.y / 2 + pixelSize.y % 2};
    logicalSize_ = logicalSize;
}

void GpuDistortionPass::reset() {
    begin({}, {});
    composite_.reset();
    vectors_.reset();
    resolved_.reset();
}

sf::RenderTexture& GpuDistortionPass::target() {
    if (!active_) {
        if (size_.x == 0 || size_.y == 0 || !std::isfinite(logicalSize_.x) ||
            !std::isfinite(logicalSize_.y) || logicalSize_.x <= 0 ||
            logicalSize_.y <= 0) {
            throw std::invalid_argument("Invalid particle distortion viewport");
        }
        if (!vectors_ || vectors_->getSize() != size_) {
            vectors_ = std::make_unique<sf::RenderTexture>(size_);
            vectors_->setSmooth(true);
        }
        vectors_->setView(vectors_->getDefaultView());
        vectors_->clear(sf::Color::Transparent);
        active_ = true;
    }
    ready_ = false;
    return *vectors_;
}

sf::Shader* GpuDistortionPass::finish(const sf::Texture& scene) {
    if (!active_) {
        return nullptr;
    }
    if (ready_) {
        return composite_.get();
    }
    vectors_->display();
    if (!composite_) {
        composite_ = ShaderCache::instantiate(
            GpuEmitterShaders::programs()[static_cast<std::size_t>(
                GpuEmitterShaders::Kind::DistortionComposite)]);
    }
    composite_->setUniform("uScene", scene);
    composite_->setUniform("uVectors", vectors_->getTexture());
    constexpr float range = gpu_particle_layout::DistortionRange;
    composite_->setUniform(
        "uDisplacement",
        sf::Vector2f(range / logicalSize_.x, -range / logicalSize_.y));
    ready_ = true;
    return composite_.get();
}

const sf::Texture& GpuDistortionPass::resolve(const sf::Texture& scene) {
    sf::Shader* shader = finish(scene);
    if (!shader) {
        return scene;
    }
    if (!resolved_ || resolved_->getSize() != scene.getSize()) {
        resolved_ = std::make_unique<sf::RenderTexture>(scene.getSize());
    }
    sf::RenderStates states(sf::BlendNone);
    states.shader = shader;
    resolved_->draw(sf::Sprite(scene), states);
    resolved_->display();
    return resolved_->getTexture();
}

}  // namespace ludork::runtime::graphics

#pragma once

#include <RuntimeApi.hpp>
#include <SFML/System/Vector2.hpp>
#include <memory>

namespace sf {
class RenderTexture;
class Shader;
class Texture;
}  // namespace sf

namespace ludork::runtime::graphics {

class LUDORK_RUNTIME_API GpuDistortionPass {
public:
    GpuDistortionPass();
    ~GpuDistortionPass();
    void begin(sf::Vector2u pixelSize, sf::Vector2f logicalSize);
    void reset();
    sf::RenderTexture& target();
    sf::Shader* finish(const sf::Texture& scene);
    const sf::Texture& resolve(const sf::Texture& scene);

private:
    sf::Vector2u size_;
    sf::Vector2f logicalSize_;
    bool active_ = false;
    bool ready_ = false;
    std::unique_ptr<sf::RenderTexture> vectors_;
    std::unique_ptr<sf::RenderTexture> resolved_;
    std::shared_ptr<sf::Shader> composite_;
};

}  // namespace ludork::runtime::graphics

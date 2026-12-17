#pragma once

#include "GpuParticleLayout.hpp"
#include <SFML/Graphics/RHI/Device.hpp>
#include <SFML/Graphics/Shader.hpp>

#include <memory>
#include <optional>
#include <string>

namespace ludork::runtime::graphics {

class GpuResourcesImpl {
public:
    struct UpdateProgram {
        std::shared_ptr<sf::Shader> shader;
        std::shared_ptr<sf::rhi::ShaderProgram> program;
        std::optional<gpu_particle_layout::TrackUniforms> boundTrackUniforms =
            std::nullopt;
    };
    struct DrawProgram {
        std::shared_ptr<sf::Shader> shader;
        std::shared_ptr<sf::rhi::ShaderProgram> program;
    };
    std::shared_ptr<sf::rhi::Device> device;
    UpdateProgram update;
    UpdateProgram childUpdate;
    DrawProgram draw;
    DrawProgram distortion;
    DrawProgram ribbon;
    DrawProgram ribbonDistortion;
    std::shared_ptr<sf::rhi::Buffer> corners;
    std::shared_ptr<sf::rhi::Buffer> indices;
    int indexCapacity = 0;
    std::string renderer;

    explicit GpuResourcesImpl(std::shared_ptr<sf::rhi::Device> device);
    void prepareChildUpdate();
    const DrawProgram& drawProgram(bool useRibbon, bool useDistortion);
    void reserveIndices(int capacity);
    static std::shared_ptr<GpuResourcesImpl> acquire();
};

}  // namespace ludork::runtime::graphics

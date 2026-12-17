#pragma once

#include <RuntimeApi.hpp>
#include <Runtime/Graphics/EmitterTrackParameters.hpp>
#include <Runtime/Graphics/ShaderCache.hpp>

#include <vector>

namespace ludork::runtime::graphics {

class LUDORK_RUNTIME_API GpuEmitterShaders {
public:
    enum class Kind {
        Update,
        Draw,
        Mask,
        Reduction,
        ChildUpdate,
        Distortion,
        DistortionComposite,
        Ribbon,
        RibbonDistortion
    };

    static std::vector<ShaderCache::Program> programs();
    static sf::BlendMode blendMode(EmitterTrackParameters::BlendMode mode);
    static sf::BlendMode distortionBlendMode();
};

}  // namespace ludork::runtime::graphics

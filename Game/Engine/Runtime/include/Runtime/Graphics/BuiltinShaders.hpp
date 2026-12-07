#pragma once

#include <RuntimeApi.hpp>
#include <Runtime/Graphics/ShaderCache.hpp>

#include <map>

namespace ludork::runtime::graphics {

class LUDORK_RUNTIME_API BuiltinShaders final {
public:
    enum class Kind {
        ActorPixelShatter,
        Flash,
        LightPass,
        MapFog,
        MapPanorama,
        TextEffects,
        Tone,
        Transition,
        UnoccludedLightPass,
        Weather,
        AutoTileAtlasSrgb
    };

    static const std::map<Kind, ShaderCache::Program>& programs();
    static const ShaderCache::Program& program(Kind kind);
};

}  // namespace ludork::runtime::graphics

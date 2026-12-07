#include <Runtime/Graphics/BuiltinShaders.hpp>
#include <Runtime/Graphics/SceneLighting.hpp>
#include <Runtime/Graphics/ShaderTemplate.hpp>

#include <LudorkGenerated/Shaders/Effects.hpp>
#include <LudorkGenerated/Shaders/Lighting.hpp>
#include <LudorkGenerated/Shaders/Map.hpp>
#include <LudorkGenerated/Shaders/UI.hpp>

#include <string>
#include <utility>

namespace ludork::runtime::graphics {
namespace {

ShaderCache::Program makeProgram(const std::string& name, std::string fragment,
                                 std::string vertex = {}) {
    ShaderCache::Program result;
    const std::string path = "/Game/Assets/Shaders/Builtin/Runtime/" + name;
    if (!vertex.empty()) {
        result.source.stages.push_back({ShaderTranslator::Stage::Vertex,
                                        std::move(vertex), path + ".vert"});
    }
    result.source.stages.push_back({ShaderTranslator::Stage::Fragment,
                                    std::move(fragment), path + ".frag"});
    return result;
}

}  // namespace

const std::map<BuiltinShaders::Kind, ShaderCache::Program>&
BuiltinShaders::programs() {
    namespace shaders = ludork::generated::shaders;
    static const std::map<Kind, ShaderCache::Program> programs{
        {Kind::ActorPixelShatter,
         makeProgram(
             "ActorPixelShatter",
             expandShader(shaders::Effects::ActorPixelShatterFragment,
                          {{"// LUDORK_SCENE_LIGHTING", sceneLightingGlsl()}}),
             shaders::Effects::ActorPixelShatterVertex)},
        {Kind::Flash, makeProgram("Flash", shaders::Effects::FlashFragment)},
        {Kind::LightPass,
         makeProgram("LightPass", shaders::Lighting::LightPassFragment)},
        {Kind::MapFog, makeProgram("MapFog", shaders::Map::MapFogFragment)},
        {Kind::MapPanorama,
         makeProgram("MapPanorama", shaders::Map::MapPanoramaFragment)},
        {Kind::TextEffects,
         makeProgram("TextEffects", shaders::UI::TextEffectsFragment)},
        {Kind::Tone, makeProgram("Tone", shaders::Effects::ToneFragment)},
        {Kind::Transition,
         makeProgram("Transition", shaders::Effects::TransitionFragment)},
        {Kind::UnoccludedLightPass,
         makeProgram("UnoccludedLightPass",
                     shaders::Lighting::UnoccludedLightPassFragment)},
        {Kind::Weather,
         makeProgram("Weather", shaders::Effects::WeatherFragment)},
        {Kind::AutoTileAtlasSrgb,
         makeProgram("AutoTileAtlasSrgb",
                     shaders::Map::AutoTileAtlasSrgbFragment)}};
    return programs;
}

const ShaderCache::Program& BuiltinShaders::program(Kind kind) {
    return programs().at(kind);
}

}  // namespace ludork::runtime::graphics

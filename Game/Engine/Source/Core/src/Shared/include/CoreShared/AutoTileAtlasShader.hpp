#pragma once

#include <Runtime/Graphics/ShaderCache.hpp>

namespace ludork::engine::shaders {

inline runtime::graphics::ShaderCache::Program autoTileAtlasSrgbProgram() {
    runtime::graphics::ShaderCache::Program program;
    program.generated = true;
    program.source.stages.push_back(
        {runtime::graphics::ShaderTranslator::Stage::Fragment,
         R"GLSL(#version 150 core
in vec4 sf_TexCoord0;
out vec4 fragmentColor;
uniform sampler2D sf_Texture;
void main() {
    vec4 pixel = texture(sf_Texture, sf_TexCoord0.xy);
    vec3 encoded = mix(1.055 * pow(pixel.rgb, vec3(1.0 / 2.4)) - 0.055,
                       pixel.rgb * 12.92, lessThanEqual(pixel.rgb, vec3(0.0031308)));
    fragmentColor = vec4(encoded, pixel.a);
}
)GLSL",
         "/Game/Assets/Shaders/Builtin/Runtime/AutoTileAtlasSrgb.frag"});
    return program;
}

}  // namespace ludork::engine::shaders

#include "GpuShaders.hpp"
#include "GpuParticleLayout.hpp"
#include "GpuParticleRandom.hpp"
#include <LudorkGenerated/Shaders/Emitter.hpp>
#include <Runtime/Graphics/EmitterDistortion.hpp>
#include <Runtime/Graphics/EmitterForceField.hpp>
#include <Runtime/Graphics/EmitterTrackParameters.hpp>
#include <Runtime/Graphics/GpuEmitterCurveLayout.hpp>
#include <Runtime/Graphics/SceneLighting.hpp>
#include <Runtime/Graphics/ShaderTemplate.hpp>

#include <tuple>

namespace ludork::runtime::graphics {
namespace {

std::string particleAttributes(bool draw) {
    std::string result;
    for (const char* name : gpu_particle_layout::StateAttributeNames) {
        result += "IN vec4 " + std::string(name) + ";\n";
    }
    result += std::string(draw ? "IN vec2 " : "IN float ") +
              std::string(gpu_particle_layout::CornerAttributeName) + ";\n";
    return result;
}

std::string commonVertex(const std::string& attributes) {
    const auto shape = [](EmitterTrackParameters::Shape value) {
        return std::to_string(static_cast<int>(value));
    };
    return expandShader(
        generated::shaders::Emitter::CommonVertex,
        {{"LUDORK_SAMPLE_COUNT",
          std::to_string(emitter_curve_layout::SampleCount)},
         {"LUDORK_ROW_COUNT",
          std::to_string(emitter_curve_layout::TextureRowCount)},
         {"LUDORK_SEED_MODULUS",
          std::to_string(gpu_particle_random::SeedModulus)},
         {"LUDORK_SHAPE_LINE", shape(EmitterTrackParameters::Shape::Line)},
         {"LUDORK_SHAPE_RECTANGLE",
          shape(EmitterTrackParameters::Shape::Rectangle)},
         {"LUDORK_SHAPE_DISK", shape(EmitterTrackParameters::Shape::Disk)},
         {"LUDORK_SHAPE_RING", shape(EmitterTrackParameters::Shape::Ring)},
         {"// LUDORK_ATTRIBUTES", attributes}});
}

std::string updateInterface(bool child) {
    std::string result;
    if (child) {
        result += "#define LUDORK_CHILD_UPDATE\n";
        for (const auto& attribute : gpu_particle_layout::ParentAttributes) {
            result += attribute.components == 1 ? "IN float " : "IN vec2 ";
            result += attribute.name;
            result += ";\n";
        }
    }
    for (const char* name : gpu_particle_layout::FeedbackNames) {
        result += "OUT vec4 " + std::string(name) + ";\n";
    }
    return result;
}

}  // namespace

std::string emitterUpdateShader(bool child) {
    using Type = EmitterForceField::Type;
    const auto fieldType = [](Type value) {
        return std::to_string(static_cast<int>(value)) + ".0";
    };
    return expandShader(
        generated::shaders::Emitter::UpdateVertex,
        {{"// LUDORK_COMMON\n", commonVertex(particleAttributes(false))},
         {"// LUDORK_NOISE\n", generated::shaders::Emitter::NoiseFragment},
         {"// LUDORK_OUTPUTS\n", updateInterface(child)},
         {"LUDORK_FIELD_START",
          std::to_string(gpu_particle_layout::FieldStart)},
         {"LUDORK_FIELD_STRIDE",
          std::to_string(gpu_particle_layout::FieldStride)},
         {"LUDORK_FIELD_LIMIT",
          std::to_string(EmitterTrackParameters::MaximumForceFields)},
         {"LUDORK_FIELD_ATTRACTION", fieldType(Type::Attraction)},
         {"LUDORK_FIELD_VORTEX", fieldType(Type::Vortex)},
         {"LUDORK_FIELD_NOISE", fieldType(Type::Noise)},
         {"LUDORK_FIELD_CURL", fieldType(Type::Curl)},
         {"LUDORK_FIELD_SINE", fieldType(Type::Sine)},
         {"LUDORK_TRACK_COUNT",
          std::to_string(
              std::tuple_size_v<gpu_particle_layout::TrackUniforms>)}});
}

std::string emitterDrawShader(bool distortion) {
    return expandShader(generated::shaders::Emitter::DrawVertex,
                        {{"// LUDORK_COMMON\n",
                          (distortion ? "#define LUDORK_DISTORTION\n" : "") +
                              commonVertex(particleAttributes(true))}});
}

std::string emitterRibbonShader(bool distortion) {
    return expandShader(
        generated::shaders::Emitter::RibbonVertex,
        {{"// LUDORK_COMMON\n",
          (distortion ? "#define LUDORK_DISTORTION\n" : "") +
              commonVertex("IN vec4 a0;\nIN vec4 a1;\nIN vec2 a2;\n")}});
}

std::string emitterDistortionFragmentShader(bool ribbon) {
    using Type = EmitterDistortion::Type;
    const auto mode = [](Type type) {
        return std::to_string(static_cast<int>(type)) + ".0";
    };
    return expandShader(
        generated::shaders::Emitter::DistortionFragment,
        {{"// LUDORK_RIBBON_FRAGMENT",
          ribbon ? generated::shaders::Emitter::RibbonFragment : ""},
         {"// LUDORK_NOISE\n", generated::shaders::Emitter::NoiseFragment},
         {"LUDORK_RADIAL", mode(Type::Radial)},
         {"LUDORK_NOISE_MODE", mode(Type::Noise)},
         {"LUDORK_TEXTURE", mode(Type::Texture)}});
}

std::string emitterFragmentShader(bool textured, bool ribbon) {
    if (!textured) {
        return generated::shaders::Emitter::UpdateFragment;
    }
    return expandShader(
        generated::shaders::Emitter::DrawFragment,
        {{"// LUDORK_SCENE_LIGHTING\n", sceneLightingGlsl("TEX")},
         {"// LUDORK_RIBBON_FRAGMENT",
          ribbon ? generated::shaders::Emitter::RibbonFragment : ""}});
}

}  // namespace ludork::runtime::graphics

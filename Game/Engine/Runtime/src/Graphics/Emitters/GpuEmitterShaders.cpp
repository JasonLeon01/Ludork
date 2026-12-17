#include <Runtime/Graphics/GpuEmitterShaders.hpp>
#include "GpuParticleLayout.hpp"
#include "GpuShaders.hpp"

#include <LudorkGenerated/Shaders/Emitter.hpp>

#include <string>
#include <utility>

namespace ludork::runtime::graphics {
namespace {

ShaderCache::Program program(const std::string& name, std::string vertex,
                             std::string fragment,
                             sf::rhi::ShaderOptions options) {
    ShaderCache::Program result;
    const std::string path =
        "/Game/Assets/Shaders/Builtin/Runtime/Emitter/" + name;
    result.source.stages = {
        {ShaderTranslator::Stage::Vertex, std::move(vertex), path + ".vert"},
        {ShaderTranslator::Stage::Fragment, std::move(fragment),
         path + ".frag"}};
    result.source.sfmlVertexLayout = false;
    for (const auto& attribute : options.vertexAttributes) {
        result.source.attributes.push_back(
            {attribute.name, attribute.location,
             attribute.semantic + std::to_string(attribute.semanticIndex)});
    }
    for (const auto& output : options.transformOutputs) {
        result.source.capturedOutputs.push_back(output.name);
    }
    result.options = std::move(options);
    return result;
}

sf::rhi::ShaderOptions particleOptions(bool instanced) {
    sf::rhi::ShaderOptions result;
    result.vertexBindings = {
        {gpu_particle_layout::StateStrideBytes, instanced ? 1u : 0u},
        {instanced ? 2 * sizeof(float) : sizeof(float), 0}};
    for (unsigned int index = 0;
         index < gpu_particle_layout::StateAttributeCount; ++index) {
        result.vertexAttributes.push_back(
            {gpu_particle_layout::StateAttributeNames[index], index, 0,
             gpu_particle_layout::ComponentsPerAttribute,
             index * gpu_particle_layout::ComponentsPerAttribute *
                 sizeof(float),
             "TEXCOORD", index});
        if (!instanced) {
            result.transformOutputs.push_back(
                {gpu_particle_layout::FeedbackNames[index], "TEXCOORD", index,
                 gpu_particle_layout::ComponentsPerAttribute});
        }
    }
    result.vertexAttributes.push_back(
        {gpu_particle_layout::CornerAttributeName,
         gpu_particle_layout::CornerAttributeIndex, 1, instanced ? 2u : 1u, 0,
         "TEXCOORD", gpu_particle_layout::CornerAttributeIndex});
    if (!instanced) {
        result.transformStride = gpu_particle_layout::StateStrideBytes;
    }
    return result;
}

}  // namespace

std::vector<ShaderCache::Program> GpuEmitterShaders::programs() {
    sf::rhi::ShaderOptions mask;
    mask.vertexBindings = {{gpu_particle_layout::StateStrideBytes, 0},
                           {sizeof(float), 0}};
    mask.vertexAttributes = {
        {"a0", 0, 0, 1, gpu_particle_layout::AgeOffsetBytes, "TEXCOORD", 0},
        {gpu_particle_layout::CornerAttributeName,
         gpu_particle_layout::CornerAttributeIndex, 1, 1, 0, "TEXCOORD",
         gpu_particle_layout::CornerAttributeIndex}};
    sf::rhi::ShaderOptions reduction;
    reduction.vertexBindings = {{2 * sizeof(float), 0}};
    reduction.vertexAttributes = {{"a0", 0, 0, 2, 0, "TEXCOORD", 0}};
    std::vector<ShaderCache::Program> result;
    result.push_back(program("Update", emitterUpdateShader(),
                             emitterFragmentShader(false),
                             particleOptions(false)));
    result.push_back(program("Draw", emitterDrawShader(),
                             emitterFragmentShader(true),
                             particleOptions(true)));
    using Mode = EmitterTrackParameters::BlendMode;
    for (const auto mode : {Mode::Alpha, Mode::Add, Mode::Premultiplied,
                            Mode::Multiply, Mode::Screen}) {
        result.back().blendModes.push_back(blendMode(mode));
    }
    result.push_back(program("Mask", generated::shaders::Emitter::MaskVertex,
                             generated::shaders::Emitter::MaskFragment,
                             std::move(mask)));
    result.push_back(program(
        "Reduction", generated::shaders::Emitter::ReductionVertex,
        generated::shaders::Emitter::ReductionFragment, std::move(reduction)));
    auto child = particleOptions(false);
    child.vertexBindings.insert(child.vertexBindings.end(), 2,
                                {gpu_particle_layout::StateStrideBytes, 0});
    unsigned int location = gpu_particle_layout::CornerAttributeIndex + 1;
    for (const auto& attribute : gpu_particle_layout::ParentAttributes) {
        child.vertexAttributes.push_back(
            {attribute.name, location, attribute.binding, attribute.components,
             attribute.offset, "TEXCOORD", location});
        ++location;
    }
    result.push_back(program("ChildUpdate", emitterUpdateShader(true),
                             emitterFragmentShader(false), std::move(child)));
    result.push_back(program("Distortion", emitterDrawShader(true),
                             emitterDistortionFragmentShader(),
                             particleOptions(true)));
    result.back().blendModes.push_back(distortionBlendMode());
    ShaderCache::Program composite;
    composite.source.stages.push_back(
        {ShaderTranslator::Stage::Fragment,
         generated::shaders::Emitter::DistortionCompositeFragment,
         "/Game/Assets/Shaders/Builtin/Runtime/Emitter/"
         "DistortionComposite.frag"});
    result.push_back(std::move(composite));
    using Vertex = gpu_particle_layout::RibbonVertex;
    sf::rhi::ShaderOptions ribbon;
    ribbon.vertexBindings = {{sizeof(Vertex), 0}};
    ribbon.vertexAttributes = {
        {"a0", 0, 0, 4, offsetof(Vertex, centre), "TEXCOORD", 0},
        {"a1", 1, 0, 4, offsetof(Vertex, tangent), "TEXCOORD", 1},
        {"a2", 2, 0, 2, offsetof(Vertex, side), "TEXCOORD", 2}};
    result.push_back(program("Ribbon", emitterRibbonShader(false),
                             emitterFragmentShader(true, true), ribbon));
    result.back().blendModes =
        result[static_cast<std::size_t>(Kind::Draw)].blendModes;
    result.push_back(program("RibbonDistortion", emitterRibbonShader(true),
                             emitterDistortionFragmentShader(true),
                             std::move(ribbon)));
    result.back().blendModes.push_back(distortionBlendMode());
    return result;
}

sf::BlendMode GpuEmitterShaders::distortionBlendMode() {
    return sf::BlendMode(sf::BlendMode::Factor::One,
                         sf::BlendMode::Factor::One);
}

sf::BlendMode GpuEmitterShaders::blendMode(
    EmitterTrackParameters::BlendMode mode) {
    using Mode = EmitterTrackParameters::BlendMode;
    using Factor = sf::BlendMode::Factor;
    sf::BlendMode result = sf::BlendAlpha;
    switch (mode) {
        case Mode::Alpha:
            break;
        case Mode::Add:
            result.colorDstFactor = Factor::One;
            break;
        case Mode::Premultiplied:
            result.colorSrcFactor = Factor::One;
            break;
        case Mode::Multiply:
            result.colorSrcFactor = Factor::DstColor;
            result.alphaSrcFactor = Factor::Zero;
            result.alphaDstFactor = Factor::One;
            break;
        case Mode::Screen:
            result.colorSrcFactor = Factor::One;
            result.colorDstFactor = Factor::OneMinusSrcColor;
            break;
    }
    return result;
}

}  // namespace ludork::runtime::graphics

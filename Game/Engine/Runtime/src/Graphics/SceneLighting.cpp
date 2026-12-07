#include <Runtime/Graphics/SceneLighting.hpp>
#include <Runtime/Graphics/ScopedSceneLighting.hpp>

#include <LudorkGenerated/Shaders/Lighting.hpp>
#include <Runtime/Graphics/ShaderTemplate.hpp>

#include <stdexcept>

namespace ludork::runtime::graphics {
namespace {

thread_local const SceneLightingContext* activeLighting = nullptr;
thread_local std::shared_ptr<sf::Shader> lightingShader;

}  // namespace

ScopedSceneLighting::ScopedSceneLighting(const SceneLightingContext& context)
    : context_(context), previous_(activeLighting) {
    if (context.enabled &&
        (!context.ambientLight || !context.directLight ||
         context.targetSize.x == 0 || context.targetSize.y == 0)) {
        throw std::invalid_argument(
            "Scene lighting requires light textures and a nonzero target size");
    }
    activeLighting = &context_;
}

ScopedSceneLighting::~ScopedSceneLighting() {
    activeLighting = previous_;
}

const SceneLightingContext* currentSceneLighting() {
    return activeLighting;
}

std::string sceneLightingGlsl(const std::string& textureFunction) {
    return expandShader(
        generated::shaders::Lighting::SceneLightingCommonFragment,
        {{"LUDORK_SAMPLE_TEXTURE", textureFunction}});
}

void bindSceneLighting(sf::Shader& shader) {
    const SceneLightingContext* context = currentSceneLighting();
    const bool enabled = context && context->enabled;
    shader.setUniform("sceneLightingEnabled", enabled ? 1.0f : 0.0f);
    shader.setUniform("sceneTargetSize", enabled
                                             ? sf::Vector2f(context->targetSize)
                                             : sf::Vector2f(1.0f, 1.0f));
    if (enabled) {
        shader.setUniform("sceneAmbientLight", *context->ambientLight);
        shader.setUniform("sceneDirectLight", *context->directLight);
    }
}

ShaderCache::Program sceneLightingProgram() {
    ShaderCache::Program program;
    program.source.stages.push_back(
        {ShaderTranslator::Stage::Fragment,
         expandShader(generated::shaders::Lighting::SceneLightingFragment,
                      {{"// LUDORK_SCENE_LIGHTING",
                        sceneLightingGlsl("sampleTexture")}}),
         "/Game/Assets/Shaders/Builtin/Runtime/SceneLighting.frag"});
    return program;
}

std::shared_ptr<sf::Shader> sceneLightingShader() {
    if (!lightingShader) {
        lightingShader = ShaderCache::instantiate(sceneLightingProgram());
        lightingShader->setUniform("texture", sf::Shader::CurrentTexture);
    }
    bindSceneLighting(*lightingShader);
    return lightingShader;
}

}  // namespace ludork::runtime::graphics

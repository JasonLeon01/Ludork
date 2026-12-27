#include "MaterialSchema.hpp"
#include <Graphics/Materials/MaterialProgramCache.hpp>
#include <Graphics/Materials/MaterialGenerated.hpp>
#include "MaterialProgramCacheImpl.hpp"
#include "ShaderLogCaptureImpl.hpp"

#include <Runtime/AssetInputStream.hpp>
#include <Runtime/AssetStore.hpp>
#include <Runtime/StructuredArchive.hpp>
#include <SFML/Graphics/Image.hpp>
#include <Runtime/Graphics/ShaderCache.hpp>
#include <SFML/Graphics/RHI/Device.hpp>

#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <stdexcept>
#include <utility>

namespace ludork::engine::materials {
namespace {

bool equalsVec4(const sf::Glsl::Vec4& left, const sf::Glsl::Vec4& right) {
    return left.x == right.x && left.y == right.y && left.z == right.z &&
           left.w == right.w;
}

#ifdef __EMSCRIPTEN__
std::shared_ptr<std::uint64_t> sharedUniformRevision(
    const std::shared_ptr<sf::rhi::ShaderProgram>& shader) {
    static std::map<std::weak_ptr<sf::rhi::ShaderProgram>,
                    std::weak_ptr<std::uint64_t>, std::owner_less<>>
        revisions;
    static std::size_t registrations = 0;
    if (++registrations == 64) {
        std::erase_if(revisions, [](const auto& entry) {
            return entry.second.expired();
        });
        registrations = 0;
    }
    auto& entry = revisions[shader];
    auto revision = entry.lock();
    if (!revision) {
        revision = std::make_shared<std::uint64_t>(0);
        entry = revision;
    }
    return revision;
}
#endif

}  // namespace

bool MaterialProgramCache::Impl::equalsCachedValue(
    const CachedParameter::Value& left, const CachedParameter::Value& right) {
    if (left.index() != right.index()) {
        return false;
    }
    if (const auto* l = std::get_if<bool>(&left)) {
        return *l == *std::get_if<bool>(&right);
    }
    if (const auto* l = std::get_if<float>(&left)) {
        return *l == *std::get_if<float>(&right);
    }
    if (const auto* l = std::get_if<sf::Vector2f>(&left)) {
        return *l == *std::get_if<sf::Vector2f>(&right);
    }
    if (const auto* l = std::get_if<sf::Vector3f>(&left)) {
        return *l == *std::get_if<sf::Vector3f>(&right);
    }
    if (const auto* l = std::get_if<sf::Glsl::Vec4>(&left)) {
        return equalsVec4(*l, *std::get_if<sf::Glsl::Vec4>(&right));
    }
    if (const auto* l = std::get_if<TextureBinding>(&left)) {
        return *l == *std::get_if<TextureBinding>(&right);
    }
    return true;
}

MaterialProgramCache::MaterialProgramCache()
    : impl_(std::make_unique<Impl>()) {}
MaterialProgramCache::~MaterialProgramCache() = default;

std::shared_ptr<sf::Shader> MaterialProgramCache::bind(
    const MaterialResource& material, const RuntimeData::Map& parameters,
    MaterialCompiler::Pass pass, const Context& context) {
    Impl::Program& program = impl_->program(material, pass);
    if (context.instanceData && !program.activeContext.instanceData) {
        throw std::runtime_error(
            "Missing sprite instance sampler. Export the material: " +
            material.path());
    }
#ifdef __EMSCRIPTEN__
    if (program.uniformRevision != *program.sharedUniformRevision) {
        program.contextState.initialized = false;
    }
    // Invalidate all wrappers before writing. Only a complete bind is reusable.
    const std::uint64_t revision = ++*program.sharedUniformRevision;
#endif
    impl_->parameters(program, material, parameters);
    impl_->context(program, context);
#ifdef __EMSCRIPTEN__
    program.uniformRevision = revision;
#endif
    ++impl_->bindCount;
    return program.shader;
}

bool MaterialProgramCache::canBatchSprites(const MaterialResource& material,
                                           MaterialCompiler::Pass pass) {
    if (material.maximumVertexOffset() != sf::Vector2f{0.0f, 0.0f}) {
        return false;
    }
    const Impl::Program& program = impl_->program(material, pass);
    return !program.activeContext.textureRect && !program.usesLocalPosition;
}

bool MaterialProgramCache::needsSpriteInstanceData(
    const MaterialResource& material) {
    const auto& sources =
        MaterialGenerated::sources(material, MaterialCompiler::Pass::Color);
    if (!sources.usesSpriteFrame.has_value() && !material.path().empty()) {
        throw std::runtime_error(
            "Export the material to use it with instanced sprites: " +
            material.path());
    }
    return sources.usesSpriteFrame.value_or(false) ||
           sources.usesLocalPosition ||
           material.maximumVertexOffset() != sf::Vector2f{};
}

void MaterialProgramCache::clear() {
    impl_->programs.clear();
    impl_->programPointers.clear();
    impl_->textures.clear();
    impl_->defaultTexture.reset();
}

std::uint64_t MaterialProgramCache::bindCount() const {
    return impl_->bindCount;
}

MaterialProgramCache::Impl::Program& MaterialProgramCache::Impl::program(
    const MaterialResource& material, MaterialCompiler::Pass pass) {
    const ProgramPointerKey pointerKey{&material,
                                       static_cast<std::uint8_t>(pass)};
    if (const auto found = programPointers.find(pointerKey);
        found != programPointers.end()) {
        Program* cached = found->second;
        if (cached->materialSignature == material.signature()) {
            return *cached;
        }
        programPointers.erase(found);
    }
    const std::string key =
        MaterialGenerated::resourceDirectory(material.path()) + '\0' +
        material.signature() + '\0' + std::to_string(static_cast<int>(pass));
    if (const auto found = programs.find(key); found != programs.end()) {
        programPointers[pointerKey] = &found->second;
        return found->second;
    }
    Program value;
    value.materialSignature = material.signature();
    const auto& sources = MaterialGenerated::sources(material, pass);
    value.usesLocalPosition = sources.usesLocalPosition;
    auto input = MaterialGenerated::shaderProgram(material, pass);
    ShaderLogCaptureImpl diagnostics;
    try {
#ifdef __EMSCRIPTEN__
        // Share the compiled program, but keep scene texture bindings local.
        const auto prepared =
            ludork::runtime::graphics::ShaderCache::load(input);
        auto shader = sf::rhi::getShader(*prepared);
        value.sharedUniformRevision = sharedUniformRevision(shader);
        value.shader = std::make_shared<sf::Shader>();
        sf::rhi::setShader(*value.shader, std::move(shader));
#else
        value.shader =
            ludork::runtime::graphics::ShaderCache::instantiate(input);
#endif
    } catch (const std::exception& error) {
        throw std::runtime_error(
            "Material shader loading failed: " + material.path() + "\n" +
            error.what() + "\n" + diagnostics.text());
    }
    for (const auto& uniform :
         sf::rhi::getShader(*value.shader)->getActiveUniforms()) {
        value.activeUniforms.emplace(uniform.name);
    }
    const auto has = [&value](const char* name) {
        return value.activeUniforms.contains(name);
    };
    value.activeContext.texture = has("u_texture");
    value.activeContext.time = has("u_time");
    value.activeContext.textureSize = has("u_textureSize");
    value.activeContext.textureRect = has("u_textureRect");
    value.activeContext.tile = has("u_tile");
    value.activeContext.cellSize = has("u_cellSize");
    value.activeContext.tint = has("u_tint");
    value.activeContext.hue = has("u_hue");
    value.activeContext.opacity = has("u_opacity");
    value.activeContext.lightBlock = has("u_lightBlock");
    value.activeContext.lightingWeight = has("u_lightingWeight");
    value.activeContext.worldTransform = has("u_worldTransform");
    value.activeContext.worldToLightUV = has("u_worldToLightUV");
    value.activeContext.targetSize = has("u_targetSize");
    value.activeContext.reflectionBounds = has("u_reflectionBounds");
    value.activeContext.reflectionAxis = has("u_reflectionAxis");
    value.activeContext.lighting = has("u_lighting");
    value.activeContext.reflection = has("u_reflection");
    value.activeContext.premultipliedSource = has("u_premultipliedSource");
    value.activeContext.uniformAmbient = has("u_uniformAmbient");
    value.activeContext.useAmbientTexture = has("u_useAmbientTexture");
    value.activeContext.ambientLight = has("u_ambientLight");
    value.activeContext.directLight = has("u_directLight");
    value.activeContext.reflectionSource = has("u_reflectionSource");
    value.activeContext.instanceData = has("u_instanceData");
    value.cachedParameters.reserve(sources.uniforms.size());
    for (const MaterialCompiler::Uniform& uniform : sources.uniforms) {
        if (!value.activeUniforms.contains(uniform.name)) {
            continue;
        }
        CachedParameter entry;
        entry.uniform = uniform;
        const auto& params = material.parameters();
        for (std::size_t i = 0; i < params.size(); ++i) {
            if (params[i].id == uniform.parameter) {
                entry.parameterIndex = i;
                break;
            }
        }
        value.cachedParameters.push_back(std::move(entry));
    }
    Program& stored = programs.emplace(key, std::move(value)).first->second;
    programPointers[pointerKey] = &stored;
    return stored;
}

std::shared_ptr<sf::Texture> MaterialProgramCache::Impl::texture(
    const std::string& path) {
    if (path.empty()) {
        if (!defaultTexture) {
            defaultTexture = std::make_shared<sf::Texture>();
            if (!defaultTexture->loadFromImage(
                    sf::Image({1, 1}, sf::Color::White))) {
                defaultTexture.reset();
                throw std::runtime_error(
                    "Could not create material default texture");
            }
        }
        return defaultTexture;
    }
    std::optional<ludork::runtime::AssetStore::AssetStat> stat;
#ifdef LUDORK_PREVIEW_HOST_RUNTIME
    if (MaterialResource::ScopedOverrides::active()) {
        stat = MaterialResource::ScopedOverrides::textureStat(path);
        if (!stat || stat->directory) {
            throw std::runtime_error("Asset file not found: " + path);
        }
    }
#endif

    if (const auto found = textures.find(path); found != textures.end()) {
        const auto& previous = found->second.stat;
        if (!stat || (previous && stat->size == previous->size &&
                      stat->modificationTime == previous->modificationTime)) {
            return found->second.texture;
        }
    }
    std::shared_ptr<sf::Texture> result = std::make_shared<sf::Texture>();
    const auto stream = ludork::runtime::assetStore().open(path);
    if (!result->loadFromStream(*stream)) {
        throw std::runtime_error("Could not load material texture: " + path);
    }
    textures[path] = {result, stat};
    return result;
}

void MaterialProgramCache::Impl::parameters(Program& program,
                                            const MaterialResource& material,
                                            const RuntimeData::Map& overrides) {
    using ludork::runtime::StructuredArchive;
    const bool hasOverrides = !overrides.empty();
    RuntimeData::Map resolvedMaterial;
    if (hasOverrides) {
        resolvedMaterial = material.resolveParameters(overrides);
    }
    const auto& materialParams = material.parameters();
    const bool useCache = program.contextState.initialized;
    for (CachedParameter& cached : program.cachedParameters) {
        const MaterialCompiler::Uniform& uniform = cached.uniform;
        const RuntimeData& value =
            hasOverrides ? resolvedMaterial.at(uniform.parameter)
                         : materialParams[cached.parameterIndex].defaultValue;
        if (uniform.type == schema::value_type::Texture) {
            const std::shared_ptr<sf::Texture> tex =
                texture(*value.getIf<std::string>());
            const CachedParameter::Value next = textureBinding(*tex);
            if (!useCache || !equalsCachedValue(cached.cachedValue, next)) {
                program.shader->setUniform(uniform.name, *tex);
                cached.cachedValue = next;
            }
        } else if (uniform.type == schema::value_type::Boolean) {
            const bool v =
                StructuredArchive::read<bool>(value, uniform.parameter);
            const CachedParameter::Value next = v;
            if (!useCache || !equalsCachedValue(cached.cachedValue, next)) {
                program.shader->setUniform(uniform.name, v);
                cached.cachedValue = next;
            }
        } else if (uniform.type == schema::value_type::Float) {
            const float v =
                StructuredArchive::read<float>(value, uniform.parameter);
            const CachedParameter::Value next = v;
            if (!useCache || !equalsCachedValue(cached.cachedValue, next)) {
                program.shader->setUniform(uniform.name, v);
                cached.cachedValue = next;
            }
        } else {
            const RuntimeData::Array& array =
                *value.getIf<RuntimeData::Array>();
            float values[4]{};
            for (std::size_t component = 0; component < array.size();
                 ++component) {
                values[component] = StructuredArchive::read<float>(
                    array[component], uniform.parameter);
            }
            if (array.size() == 2) {
                const sf::Glsl::Vec2 v(values[0], values[1]);
                const CachedParameter::Value next = v;
                if (!useCache || !equalsCachedValue(cached.cachedValue, next)) {
                    program.shader->setUniform(uniform.name, v);
                    cached.cachedValue = next;
                }
            } else if (array.size() == 3) {
                const sf::Glsl::Vec3 v(values[0], values[1], values[2]);
                const CachedParameter::Value next = v;
                if (!useCache || !equalsCachedValue(cached.cachedValue, next)) {
                    program.shader->setUniform(uniform.name, v);
                    cached.cachedValue = next;
                }
            } else if (array.size() == 4) {
                const sf::Glsl::Vec4 v(values[0], values[1], values[2],
                                       values[3]);
                const CachedParameter::Value next = v;
                if (!useCache || !equalsCachedValue(cached.cachedValue, next)) {
                    program.shader->setUniform(uniform.name, v);
                    cached.cachedValue = next;
                }
            }
        }
    }
}

void MaterialProgramCache::Impl::context(Program& program,
                                         const Context& context) {
    context.surfaceProperties.validate();
    if (context.textureSize.x == 0 || context.textureSize.y == 0 ||
        context.textureRect.size.x == 0 || context.textureRect.size.y == 0 ||
        context.cellSize <= 0 || context.targetSize.x == 0 ||
        context.targetSize.y == 0) {
        throw std::invalid_argument(
            "Material drawing requires positive texture, frame, cell and "
            "target dimensions");
    }
    if (context.lighting &&
        ((context.useAmbientTexture && !context.ambientLight) ||
         !context.directLight)) {
        throw std::invalid_argument(
            "Lit material context requires ambient and direct light textures");
    }
    if (context.reflection &&
        (!context.reflectionSource ||
         context.reflectionMax.x <= context.reflectionMin.x ||
         context.reflectionMax.y <= context.reflectionMin.y)) {
        throw std::invalid_argument(
            "Reflective material context requires a source texture and "
            "positive bounds");
    }
    const ActiveContextUniforms& active = program.activeContext;
    ContextState& state = program.contextState;
    sf::Shader& shader = *program.shader;
    const bool force = !state.initialized;
    if (active.texture && force) {
        shader.setUniform("u_texture", sf::Shader::CurrentTexture);
    }
    if (active.instanceData &&
        (force || state.instanceData != context.instanceData)) {
        shader.setUniform("u_instanceBatch", context.instanceData ? 1.f : 0.f);
        sf::rhi::getShader(shader)->setSampler(
            "u_instanceData", context.instanceData, !context.instanceData);
        state.instanceData = context.instanceData;
    }
    if (active.time && (force || state.time != context.time)) {
        shader.setUniform("u_time", context.time);
        state.time = context.time;
    }
    if (active.textureSize) {
        const sf::Vector2f textureSize(context.textureSize);
        if (force || state.textureSize != textureSize) {
            shader.setUniform("u_textureSize", textureSize);
            state.textureSize = textureSize;
        }
    }
    if (active.textureRect) {
        const sf::Glsl::Vec4 textureRect(
            static_cast<float>(context.textureRect.position.x),
            static_cast<float>(context.textureRect.position.y),
            static_cast<float>(context.textureRect.size.x),
            static_cast<float>(context.textureRect.size.y));
        if (force || !equalsVec4(state.textureRect, textureRect)) {
            shader.setUniform("u_textureRect", textureRect);
            state.textureRect = textureRect;
        }
    }
    if (active.tile) {
        const float tile = context.tile ? 1.0f : 0.0f;
        if (force || state.tile != tile) {
            shader.setUniform("u_tile", tile);
            state.tile = tile;
        }
    }
    if (active.cellSize && (force || state.cellSize != context.cellSize)) {
        shader.setUniform("u_cellSize", context.cellSize);
        state.cellSize = context.cellSize;
    }
    if (active.tint) {
        const sf::Glsl::Vec4 tint(context.tint);
        if (force || !equalsVec4(state.tint, tint)) {
            shader.setUniform("u_tint", tint);
            state.tint = tint;
        }
    }
    const auto bindSurface = [&](bool enabled, const char* name, float value,
                                 float& cached) {
        if (enabled && (force || value != cached)) {
            shader.setUniform(name, value);
            cached = value;
        }
    };
    const SurfaceProperties& surface = context.surfaceProperties;
    SurfaceProperties& cachedSurface = state.surfaceProperties;
    bindSurface(active.hue, "u_hue", surface.hue, cachedSurface.hue);
    bindSurface(active.opacity, "u_opacity", surface.opacity,
                cachedSurface.opacity);
    bindSurface(active.lightBlock, "u_lightBlock", surface.lightBlock,
                cachedSurface.lightBlock);
    bindSurface(active.lightingWeight, "u_lightingWeight",
                surface.lightingWeight, cachedSurface.lightingWeight);
    const auto bindTransform = [&](const char* name,
                                   const sf::Transform& transform,
                                   std::array<float, 16>& cached) {
        const float* matrix = transform.getMatrix();
        if (force || std::memcmp(cached.data(), matrix, sizeof(cached)) != 0) {
            shader.setUniform(name, sf::Glsl::Mat4(transform));
            std::memcpy(cached.data(), matrix, sizeof(cached));
        }
    };
    if (active.worldTransform) {
        bindTransform("u_worldTransform", context.worldTransform,
                      state.worldTransform);
    }
    if (active.worldToLightUV && (context.lighting || force)) {
        bindTransform("u_worldToLightUV", context.worldToLightUV,
                      state.worldToLightUV);
    }
    if (active.targetSize) {
        const sf::Vector2f targetSize(context.targetSize);
        if (force || state.targetSize != targetSize) {
            shader.setUniform("u_targetSize", targetSize);
            state.targetSize = targetSize;
        }
    }
    if (active.reflectionBounds) {
        const sf::Glsl::Vec4 reflectionBounds(
            context.reflectionMin.x, context.reflectionMin.y,
            context.reflectionMax.x, context.reflectionMax.y);
        if (force || !equalsVec4(state.reflectionBounds, reflectionBounds)) {
            shader.setUniform("u_reflectionBounds", reflectionBounds);
            state.reflectionBounds = reflectionBounds;
        }
    }
    if (active.reflectionAxis &&
        (force || state.reflectionAxis != context.reflectionAxis)) {
        shader.setUniform("u_reflectionAxis", context.reflectionAxis);
        state.reflectionAxis = context.reflectionAxis;
    }
    if (active.lighting) {
        const float lighting = context.lighting ? 1.0f : 0.0f;
        if (force || state.lighting != lighting) {
            shader.setUniform("u_lighting", lighting);
            state.lighting = lighting;
        }
    }
    if (active.reflection) {
        const float reflection = context.reflection ? 1.0f : 0.0f;
        if (force || state.reflection != reflection) {
            shader.setUniform("u_reflection", reflection);
            state.reflection = reflection;
        }
    }
    if (active.premultipliedSource) {
        const float premultiplied = context.premultipliedSource ? 1.0f : 0.0f;
        if (force || state.premultipliedSource != premultiplied) {
            shader.setUniform("u_premultipliedSource", premultiplied);
            state.premultipliedSource = premultiplied;
        }
    }
    if (active.uniformAmbient &&
        (force || state.uniformAmbient != context.uniformAmbient)) {
        shader.setUniform("u_uniformAmbient", context.uniformAmbient);
        state.uniformAmbient = context.uniformAmbient;
    }
    if (active.useAmbientTexture) {
        const float useAmbientTexture = context.useAmbientTexture ? 1.0f : 0.0f;
        if (force || state.useAmbientTexture != useAmbientTexture) {
            shader.setUniform("u_useAmbientTexture", useAmbientTexture);
            state.useAmbientTexture = useAmbientTexture;
        }
    }
    if (active.ambientLight || active.directLight || active.reflectionSource) {
        const sf::Texture* fallback = nullptr;
        const auto resolve =
            [&](const sf::Texture* candidate) -> const sf::Texture& {
            if (candidate != nullptr) {
                return *candidate;
            }
            if (fallback == nullptr) {
                fallback = texture("").get();
            }
            return *fallback;
        };
        if (active.ambientLight) {
            const sf::Texture& tex = resolve(context.ambientLight);
            const TextureBinding binding = textureBinding(tex);
            if (force || state.ambientLight != binding) {
                shader.setUniform("u_ambientLight", tex);
                state.ambientLight = binding;
            }
        }
        if (active.directLight) {
            const sf::Texture& tex = resolve(context.directLight);
            const TextureBinding binding = textureBinding(tex);
            if (force || state.directLight != binding) {
                shader.setUniform("u_directLight", tex);
                state.directLight = binding;
            }
        }
        if (active.reflectionSource) {
            const sf::Texture& tex = resolve(context.reflectionSource);
            const TextureBinding binding = textureBinding(tex);
            if (force || state.reflectionSource != binding) {
                shader.setUniform("u_reflectionSource", tex);
                state.reflectionSource = binding;
            }
        }
    }
    state.initialized = true;
}

}  // namespace ludork::engine::materials

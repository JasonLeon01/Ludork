#include "MaterialSchema.hpp"
#include <Graphics/Materials/MaterialProgramCache.hpp>
#include <Graphics/Materials/MaterialGenerated.hpp>
#include "MaterialProgramCacheImpl.hpp"
#include "ShaderLogCaptureImpl.hpp"

#include <Runtime/AssetInputStream.hpp>
#include <Runtime/AssetStore.hpp>
#include <Runtime/RuntimeDataReader.hpp>
#include <SFML/Graphics/Image.hpp>
#include <Runtime/Graphics/ShaderCache.hpp>
#include <SFML/Graphics/RHI/Device.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace ludork::engine::materials {
namespace {

bool equalsVec4(const sf::Glsl::Vec4& left, const sf::Glsl::Vec4& right) {
    return left.x == right.x && left.y == right.y && left.z == right.z &&
           left.w == right.w;
}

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
    const MaterialResource* layer, const RuntimeData::Map& layerParameters,
    MaterialCompiler::Pass pass, const Context& context) {
    if (!layer && !layerParameters.empty()) {
        throw std::invalid_argument(
            "Layer material parameters require a layer material");
    }
    Impl::Program& program = impl_->program(material, layer, pass);
    impl_->parameters(program, material, parameters, layer, layerParameters);
    impl_->context(program, context);
    ++impl_->bindCount;
    return program.shader;
}

bool MaterialProgramCache::canBatchSprites(const MaterialResource& material,
                                           MaterialCompiler::Pass pass) {
    if (material.maximumVertexOffset() != sf::Vector2f{0.0f, 0.0f}) {
        return false;
    }
    const Impl::Program& program = impl_->program(material, nullptr, pass);
    return !program.activeContext.textureRect && !program.usesLocalPosition;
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
    const MaterialResource& material, const MaterialResource* layer,
    MaterialCompiler::Pass pass) {
    if (layer && layer->path().empty()) {
        layer = nullptr;
    }
    const bool preview = material.definition() != nullptr;
    const ProgramPointerKey pointerKey{
        &material, layer, static_cast<std::uint8_t>(pass), preview};
    if (const auto found = programPointers.find(pointerKey);
        found != programPointers.end()) {
        Program* cached = found->second;
        if (cached->materialSignature == material.signature() &&
            cached->layerSignature == (layer ? layer->signature() : "")) {
            return *cached;
        }
        programPointers.erase(found);
    }
    const std::string key =
        MaterialGenerated::programDirectory(material, layer) + '\0' +
        material.signature() + '\0' + (layer ? layer->signature() : "") + '\0' +
        std::to_string(static_cast<int>(pass)) +
        (preview ? "preview" : "runtime");
    if (const auto found = programs.find(key); found != programs.end()) {
        programPointers[pointerKey] = &found->second;
        return found->second;
    }
    Program value;
    value.materialSignature = material.signature();
    value.layerSignature = layer ? layer->signature() : "";
    value.sources = MaterialGenerated::sources(material, layer, pass);
    const std::string directory =
        "/Game/Assets/Shaders/MaterialGenerated/" +
        MaterialGenerated::programDirectory(material, layer);
    static constexpr const char* passes[] = {"color", "surface", "transmission",
                                             "source"};
    ludork::runtime::graphics::ShaderCache::Program input;
    input.source.stages = {
        {ludork::runtime::graphics::ShaderTranslator::Stage::Vertex,
         value.sources.vertex, directory + "/vertex.vert"},
        {ludork::runtime::graphics::ShaderTranslator::Stage::Fragment,
         value.sources.fragment,
         directory + "/" + passes[static_cast<std::size_t>(pass)] + ".frag"}};
    ShaderLogCaptureImpl diagnostics;
    try {
#ifdef __EMSCRIPTEN__
        // Share the compiled program, but keep scene texture bindings local.
        const auto prepared =
            ludork::runtime::graphics::ShaderCache::load(input);
        value.shader = std::make_shared<sf::Shader>();
        sf::rhi::setShader(*value.shader, sf::rhi::getShader(*prepared));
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
    value.activeContext.worldTransform = has("u_worldTransform");
    value.activeContext.targetSize = has("u_targetSize");
    value.activeContext.worldView = has("u_worldView");
    value.activeContext.viewSinCos = has("u_viewSinCos");
    value.activeContext.lighting = has("u_lighting");
    value.activeContext.reflection = has("u_reflection");
    value.activeContext.premultipliedSource = has("u_premultipliedSource");
    value.activeContext.uniformAmbient = has("u_uniformAmbient");
    value.activeContext.useAmbientTexture = has("u_useAmbientTexture");
    value.activeContext.ambientLight = has("u_ambientLight");
    value.activeContext.directLight = has("u_directLight");
    value.activeContext.reflectionSource = has("u_reflectionSource");
    value.activeContext.surfaceMask = has("u_surfaceMask");
    value.usesLocalPosition =
        value.sources.fragment.find("v_localPosition") != std::string::npos;
    value.cachedParameters.reserve(value.sources.uniforms.size());
    for (const MaterialCompiler::Uniform& uniform : value.sources.uniforms) {
        CachedParameter entry;
        entry.active = value.activeUniforms.contains(uniform.name);
        const MaterialResource* owner = uniform.layer ? layer : &material;
        if (owner != nullptr) {
            const auto& params = owner->parameters();
            for (std::size_t i = 0; i < params.size(); ++i) {
                if (params[i].id == uniform.parameter) {
                    entry.parameterIndex = i;
                    break;
                }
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
    if (MaterialResource::ScopedOverrides::active()) {
        stat = MaterialResource::ScopedOverrides::textureStat(path);
        if (!stat || stat->directory) {
            throw std::runtime_error("Asset file not found: " + path);
        }
    }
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

void MaterialProgramCache::Impl::parameters(
    Program& program, const MaterialResource& material,
    const RuntimeData::Map& overrides, const MaterialResource* layer,
    const RuntimeData::Map& layerOverrides) {
    const bool hasOverrides = !overrides.empty();
    const bool hasLayerOverrides = layer != nullptr && !layerOverrides.empty();
    RuntimeData::Map resolvedMaterial;
    RuntimeData::Map resolvedLayer;
    if (hasOverrides) {
        resolvedMaterial = material.resolveParameters(overrides);
    }
    if (hasLayerOverrides) {
        resolvedLayer = layer->resolveParameters(layerOverrides);
    }
    const auto& materialParams = material.parameters();
    const auto* layerParams = layer != nullptr ? &layer->parameters() : nullptr;
#ifdef __EMSCRIPTEN__
    constexpr bool useCache = false;
#else
    constexpr bool useCache = true;
#endif
    for (std::size_t index = 0; index < program.sources.uniforms.size();
         ++index) {
        CachedParameter& cached = program.cachedParameters[index];
        if (!cached.active) {
            continue;
        }
        const MaterialCompiler::Uniform& uniform =
            program.sources.uniforms[index];
        const RuntimeData& value =
            uniform.layer
                ? (hasLayerOverrides
                       ? resolvedLayer.at(uniform.parameter)
                       : (*layerParams)[cached.parameterIndex].defaultValue)
                : (hasOverrides
                       ? resolvedMaterial.at(uniform.parameter)
                       : materialParams[cached.parameterIndex].defaultValue);
        if (uniform.type == schema::value_type::Texture) {
            const std::shared_ptr<sf::Texture> tex =
                texture(*value.getIf<std::string>());
            const CachedParameter::Value next = textureBinding(*tex);
            if (!useCache || !equalsCachedValue(cached.cachedValue, next)) {
                program.shader->setUniform(uniform.name, *tex);
                cached.cachedValue = next;
            }
        } else if (uniform.type == schema::value_type::Boolean) {
            const bool v = *value.getIf<bool>();
            const CachedParameter::Value next = v;
            if (!useCache || !equalsCachedValue(cached.cachedValue, next)) {
                program.shader->setUniform(uniform.name, v);
                cached.cachedValue = next;
            }
        } else if (uniform.type == schema::value_type::Float) {
            const float v = ludork::runtime::value_reader::requireFloat(
                value, uniform.parameter);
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
                values[component] = ludork::runtime::value_reader::requireFloat(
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
        (!context.reflectionSource || !context.surfaceMask)) {
        throw std::invalid_argument(
            "Reflective material context requires source and surface textures");
    }
    const ActiveContextUniforms& active = program.activeContext;
    ContextState& state = program.contextState;
    sf::Shader& shader = *program.shader;
#ifdef __EMSCRIPTEN__
    const bool force = true;
#else
    const bool force = !state.initialized;
#endif
    if (active.texture && force) {
        shader.setUniform("u_texture", sf::Shader::CurrentTexture);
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
    if (active.worldTransform) {
        const float* matrix = context.worldTransform.getMatrix();
        if (force || std::memcmp(state.worldTransform.data(), matrix,
                                 sizeof(state.worldTransform)) != 0) {
            shader.setUniform("u_worldTransform",
                              sf::Glsl::Mat4(context.worldTransform));
            std::memcpy(state.worldTransform.data(), matrix,
                        sizeof(state.worldTransform));
        }
    }
    if (active.targetSize) {
        const sf::Vector2f targetSize(context.targetSize);
        if (force || state.targetSize != targetSize) {
            shader.setUniform("u_targetSize", targetSize);
            state.targetSize = targetSize;
        }
    }
    if (active.worldView) {
        const sf::Glsl::Vec4 worldView(
            context.worldView.position.x, context.worldView.position.y,
            context.worldView.size.x, context.worldView.size.y);
        if (force || !equalsVec4(state.worldView, worldView)) {
            shader.setUniform("u_worldView", worldView);
            state.worldView = worldView;
        }
    }
    if (active.viewSinCos) {
        const float radians = context.viewRotation * 0.017453292519943295f;
        const sf::Vector2f viewSinCos(std::sin(radians), std::cos(radians));
        if (force || state.viewSinCos != viewSinCos) {
            shader.setUniform("u_viewSinCos", viewSinCos);
            state.viewSinCos = viewSinCos;
        }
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
    if (active.ambientLight || active.directLight || active.reflectionSource ||
        active.surfaceMask) {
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
        if (active.surfaceMask) {
            const sf::Texture& tex = resolve(context.surfaceMask);
            const TextureBinding binding = textureBinding(tex);
            if (force || state.surfaceMask != binding) {
                shader.setUniform("u_surfaceMask", tex);
                state.surfaceMask = binding;
            }
        }
    }
    state.initialized = true;
}

}  // namespace ludork::engine::materials

#include <Graphics/Materials/MaterialSurfaceField.hpp>
#include <Graphics/Materials/MaterialCompiler.hpp>
#include <Graphics/Materials/MaterialGenerated.hpp>
#include "MaterialCompilerImpl.hpp"
#include "MaterialAnalysisCacheImpl.hpp"
#include "MaterialSchema.hpp"

#include <algorithm>
#include <cstdint>
#include <iomanip>
#include <locale>
#include <sstream>
#include <LudorkGenerated/Shaders/Material.hpp>
#include <Runtime/Graphics/ShaderTemplate.hpp>
#include <Runtime/Json.hpp>

namespace ludork::engine::materials {
namespace {

MaterialAnalysisCacheImpl& analysisCache() {
    static MaterialAnalysisCacheImpl cache;
    return cache;
}

std::string floatText(float value) {
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << std::setprecision(9) << value;
    std::string result = output.str();
    if (result.find_first_of(".eE") == std::string::npos) {
        result += ".0";
    }
    return result;
}

unsigned int layerInputs(const MaterialResource& layer, unsigned int fields) {
    std::unordered_map<std::string, const MaterialDefinition::Node*> nodes;
    for (const MaterialDefinition::Node& node : layer.definition()->nodes()) {
        nodes.emplace(node.id, &node);
    }
    const MaterialDefinition::Node& surface =
        *nodes.at(layer.definition()->output());
    unsigned int required = 0;
    std::unordered_set<std::string> visited;
    const auto visit = [&](const auto& self, const RuntimeData& input) -> void {
        const RuntimeData::Map* link = input.getIf<RuntimeData::Map>();
        if (!link) {
            return;
        }
        const std::string& id = *link->at("node").getIf<std::string>();
        const std::string& port = *link->at("port").getIf<std::string>();
        const MaterialDefinition::Node& node = *nodes.at(id);
        if (node.type == schema::node_type::SurfaceInput) {
            const auto& names = GraphCompilerImpl::surfaceFields();
            for (std::size_t index = 0; index < names.size(); ++index) {
                if (port == names[index]) {
                    required |= 1u << index;
                }
            }
            return;
        }
        if (!visited.insert(id).second) {
            return;
        }
        for (const auto& [name, value] : node.inputs) {
            static_cast<void>(name);
            self(self, value);
        }
    };
    for (std::size_t index = 0;
         index < GraphCompilerImpl::surfaceFields().size(); ++index) {
        if ((fields & (1u << index)) == 0) {
            continue;
        }
        const auto input =
            surface.inputs.find(GraphCompilerImpl::surfaceFields()[index]);
        if (input == surface.inputs.end()) {
            required |= 1u << index;
        } else {
            visit(visit, input->second);
        }
    }
    return required;
}

void appendUniforms(std::vector<MaterialCompiler::Uniform>& destination,
                    const std::vector<MaterialCompiler::Uniform>& source) {
    for (const MaterialCompiler::Uniform& uniform : source) {
        if (std::none_of(destination.begin(), destination.end(),
                         [&uniform](const auto& existing) {
                             return existing.name == uniform.name;
                         })) {
            destination.push_back(uniform);
        }
    }
}

MaterialCompiledStage compileStage(
    const MaterialResource& material, const MaterialResource* layer,
    bool vertex, unsigned int fields,
    MaterialAnalysisProgram* analysisProgram = nullptr) {
    MaterialCompiledStage stage;
    const unsigned int primaryFields =
        layer && !vertex ? layerInputs(*layer, fields) : fields;
    GraphCompilerImpl primary(material, "m", vertex, false,
                              GraphCompilerImpl::initialSurface(),
                              analysisProgram);
    stage.surface = primary.compile(primaryFields);
    stage.body = primary.body();
    appendUniforms(stage.uniforms, primary.uniforms());
    const auto& names = GraphCompilerImpl::surfaceFields();
    const auto assign = [&](const MaterialResource& resource, bool addition,
                            unsigned int requested) {
        for (std::size_t index = 0; index < stage.surface.size(); ++index) {
            if ((index == surfaceFieldIndex(
                              MaterialSurfaceField::VertexOffset)) != vertex ||
                (requested & (1u << index)) == 0) {
                continue;
            }
            std::string expression = stage.surface[index].code;
            if (vertex) {
                const sf::Vector2f maximum = resource.maximumVertexOffset();
                if (analysisProgram) {
                    MaterialAnalysisProgram::Instruction instruction;
                    instruction.operation =
                        MaterialAnalysisProgram::Operation::VertexClamp;
                    instruction.width = 2;
                    instruction.inputs = {GraphCompilerImpl::instruction(
                        *analysisProgram, stage.surface[index])};
                    instruction.value.constant = {maximum.x, maximum.y};
                    stage.surface[index].instruction =
                        analysisProgram->append(std::move(instruction));
                }
                const std::string limit = "vec2(" + floatText(maximum.x) + "," +
                                          floatText(maximum.y) + ")";
                expression =
                    "clamp(" + expression + ",-" + limit + "," + limit + ")";
                if (maximum.x == 0 && maximum.y == 0) {
                    stage.surface[index].zero = true;
                    stage.surface[index].time = false;
                    stage.surface[index].constant = {0, 0};
                } else if (!stage.surface[index].constant.empty()) {
                    stage.surface[index].constant[0] =
                        std::clamp(stage.surface[index].constant[0], -maximum.x,
                                   maximum.x);
                    stage.surface[index].constant[1] =
                        std::clamp(stage.surface[index].constant[1], -maximum.y,
                                   maximum.y);
                    stage.surface[index].zero =
                        stage.surface[index].constant[0] == 0 &&
                        stage.surface[index].constant[1] == 0;
                }
            }
            stage.body += "    surface." + std::string(names[index]) +
                          (addition ? " += " : " = ") + expression + ";\n";
            stage.surface[index].code = "surface." + std::string(names[index]);
        }
    };
    assign(material, false, primaryFields);
    if (layer) {
        const GraphCompilerImpl::Expression originalOffset =
            stage
                .surface[surfaceFieldIndex(MaterialSurfaceField::VertexOffset)];
        GraphCompilerImpl modifier(*layer, "l", vertex, true, stage.surface,
                                   analysisProgram);
        stage.surface = modifier.compile(fields);
        stage.body += modifier.body();
        appendUniforms(stage.uniforms, modifier.uniforms());
        assign(*layer, vertex, fields);
        if (vertex) {
            if (analysisProgram) {
                MaterialAnalysisProgram::Instruction instruction;
                instruction.operation =
                    MaterialAnalysisProgram::Operation::VertexAdd;
                instruction.width = 2;
                instruction.inputs = {
                    GraphCompilerImpl::instruction(*analysisProgram,
                                                   originalOffset),
                    GraphCompilerImpl::instruction(
                        *analysisProgram,
                        stage.surface[surfaceFieldIndex(
                            MaterialSurfaceField::VertexOffset)])};
                stage
                    .surface[surfaceFieldIndex(
                        MaterialSurfaceField::VertexOffset)]
                    .instruction =
                    analysisProgram->append(std::move(instruction));
            }
            stage.surface[surfaceFieldIndex(MaterialSurfaceField::VertexOffset)]
                .time = stage
                            .surface[surfaceFieldIndex(
                                MaterialSurfaceField::VertexOffset)]
                            .time ||
                        originalOffset.time;
            stage.surface[surfaceFieldIndex(MaterialSurfaceField::VertexOffset)]
                .zero = stage
                            .surface[surfaceFieldIndex(
                                MaterialSurfaceField::VertexOffset)]
                            .zero &&
                        originalOffset.zero;
        }
    }
    return stage;
}

std::string declarations(
    const std::vector<MaterialCompiler::Uniform>& uniforms) {
    std::string result;
    for (const MaterialCompiler::Uniform& uniform : uniforms) {
        result += "uniform " +
                  GraphCompilerImpl::glslType(schema::typeWidth(uniform.type)) +
                  " " + uniform.name + ";\n";
    }
    return result;
}

namespace materialShaders = ludork::generated::shaders::Material;

std::string varyings(bool vertex) {
    return ludork::runtime::graphics::expandShader(
        materialShaders::VaryingsVertex,
        {{"LUDORK_QUALIFIER", vertex ? "out" : "in"}});
}

std::string vertexSource(const MaterialCompiledStage& stage) {
    return ludork::runtime::graphics::expandShader(
        materialShaders::MaterialVertex,
        {{"// LUDORK_VARYINGS\n", varyings(true)},
         {"// LUDORK_COMMON\n", materialShaders::CommonVertex},
         {"// LUDORK_UNIFORMS\n", declarations(stage.uniforms)},
         {"// LUDORK_BODY\n", stage.body}});
}

std::string fragmentPass(const MaterialCompiledStage& stage,
                         MaterialCompiler::Pass pass) {
    if (pass == MaterialCompiler::Pass::Transmission) {
        return materialShaders::Passes::TransmissionFragment;
    }
    if (pass == MaterialCompiler::Pass::Surface) {
        return materialShaders::Passes::SurfaceFragment;
    }
    if (pass == MaterialCompiler::Pass::Source) {
        return materialShaders::Passes::SourceFragment;
    }
    const bool mayReflect = !stage
                                 .surface[surfaceFieldIndex(
                                     MaterialSurfaceField::ReflectionStrength)]
                                 .zero;
    return ludork::runtime::graphics::expandShader(
        materialShaders::Passes::ColorFragment,
        {{"// LUDORK_REFLECTION\n",
          mayReflect ? materialShaders::Passes::ReflectionFragment : ""}});
}

std::string fragmentSource(const MaterialCompiledStage& stage,
                           MaterialCompiler::Pass pass) {
    return ludork::runtime::graphics::expandShader(
        materialShaders::MaterialFragment,
        {{"// LUDORK_VARYINGS\n", varyings(false)},
         {"// LUDORK_COMMON\n", materialShaders::CommonVertex},
         {"// LUDORK_UNIFORMS\n", declarations(stage.uniforms)},
         {"// LUDORK_HELPERS\n", materialShaders::HelpersFragment},
         {"// LUDORK_BODY\n", stage.body},
         {"// LUDORK_PASS\n", fragmentPass(stage, pass)}});
}

MaterialCompiler::Analysis analysisOf(const MaterialCompiledStage& fragment,
                                      const MaterialCompiledStage& vertex) {
    MaterialCompiler::Analysis result;
    for (const auto& expression : fragment.surface) {
        result.timeDependent = result.timeDependent || expression.time;
    }
    result.timeDependent =
        result.timeDependent ||
        vertex.surface[surfaceFieldIndex(MaterialSurfaceField::VertexOffset)]
            .time;
    result.occlusionTimeDependent =
        fragment.surface[surfaceFieldIndex(MaterialSurfaceField::Alpha)].time ||
        fragment.surface[surfaceFieldIndex(MaterialSurfaceField::LightBlock)]
            .time ||
        vertex.surface[surfaceFieldIndex(MaterialSurfaceField::VertexOffset)]
            .time;
    result.mayBlockLight =
        !fragment.surface[surfaceFieldIndex(MaterialSurfaceField::LightBlock)]
             .zero &&
        !fragment.surface[surfaceFieldIndex(MaterialSurfaceField::Alpha)].zero;
    result.mayReflect =
        !fragment
             .surface[surfaceFieldIndex(
                 MaterialSurfaceField::ReflectionStrength)]
             .zero &&
        !fragment
             .surface[surfaceFieldIndex(MaterialSurfaceField::LightingWeight)]
             .zero &&
        !fragment.surface[surfaceFieldIndex(MaterialSurfaceField::Alpha)].zero;
    result.vertexDisplacement =
        !vertex.surface[surfaceFieldIndex(MaterialSurfaceField::VertexOffset)]
             .zero;
    return result;
}

}  // namespace

MaterialCompiler::Sources MaterialCompiler::compile(
    const MaterialResource& material, const MaterialResource* layer,
    Pass pass) {
    if (!material.definition() || (layer && !layer->definition())) {
        throw std::invalid_argument(
            "Material compilation requires editing definitions");
    }
    std::shared_ptr<MaterialAnalysisProgram> analysisProgram =
        std::make_shared<MaterialAnalysisProgram>();
    const MaterialCompiledStage vertex =
        compileStage(material, layer, true,
                     surfaceFieldMask(MaterialSurfaceField::VertexOffset),
                     analysisProgram.get());
    const MaterialCompiledStage complete =
        compileStage(material, layer, false, FragmentMaterialSurfaceFields,
                     analysisProgram.get());
    std::array<std::size_t, MaterialSurfaceFieldCount> outputs;
    for (std::size_t index = 0;
         index < surfaceFieldIndex(MaterialSurfaceField::VertexOffset);
         ++index) {
        outputs[index] = GraphCompilerImpl::instruction(
            *analysisProgram, complete.surface[index]);
    }
    outputs[surfaceFieldIndex(MaterialSurfaceField::VertexOffset)] =
        GraphCompilerImpl::instruction(
            *analysisProgram, vertex.surface[surfaceFieldIndex(
                                  MaterialSurfaceField::VertexOffset)]);
    analysisProgram->setOutputs(outputs);
    unsigned int fields = FragmentMaterialSurfaceFields;
    if (pass == Pass::Transmission) {
        fields = surfaceFieldMask(MaterialSurfaceField::Alpha) |
                 surfaceFieldMask(MaterialSurfaceField::LightBlock);
    }
    if (pass == Pass::Surface) {
        fields = surfaceFieldMask(MaterialSurfaceField::Alpha) |
                 surfaceFieldMask(MaterialSurfaceField::LightBlock);
    }
    if (pass == Pass::Source) {
        fields = surfaceFieldMask(MaterialSurfaceField::BaseColor) |
                 surfaceFieldMask(MaterialSurfaceField::Alpha) |
                 surfaceFieldMask(MaterialSurfaceField::Emission);
    }
    const MaterialCompiledStage fragment =
        fields == FragmentMaterialSurfaceFields
            ? complete
            : compileStage(material, layer, false, fields);
    Sources result;
    result.vertex = vertexSource(vertex);
    result.fragment = fragmentSource(fragment, pass);
    appendUniforms(result.uniforms, vertex.uniforms);
    appendUniforms(result.uniforms, fragment.uniforms);
    result.analysis = analysisOf(complete, vertex);
    result.analysisProgram = std::move(analysisProgram);
    return result;
}

MaterialCompiler::Analysis MaterialCompiler::analyse(
    const MaterialResource& material, const MaterialResource* layer) {
    return analyse(material, RuntimeData::Map{}, layer, RuntimeData::Map{});
}

MaterialCompiler::Analysis MaterialCompiler::analyse(
    const MaterialResource& material, const RuntimeData::Map& parameters,
    const MaterialResource* layer, const RuntimeData::Map& layerParameters) {
    const RuntimeData::Map primary = material.resolveParameters(parameters);
    const RuntimeData::Map modifier =
        layer ? layer->resolveParameters(layerParameters) : RuntimeData::Map{};
    const std::shared_ptr<const MaterialAnalysisProgram> program =
        MaterialGenerated::analysisProgram(material, layer);
    const std::string key =
        std::to_string(reinterpret_cast<std::uintptr_t>(program.get())) + '\0' +
        program->parameterKey(primary, modifier);
    MaterialAnalysisCacheImpl& cache = analysisCache();
    {
        const std::lock_guard lock(cache.mutex);
        if (const auto found = cache.entries.find(key);
            found != cache.entries.end()) {
            return found->second.analysis;
        }
    }
    const Analysis result = program->evaluate(primary, modifier);
    {
        const std::lock_guard lock(cache.mutex);
        if (cache.entries.contains(key)) {
            return cache.entries.at(key).analysis;
        }
        if (cache.order.size() >= MaterialAnalysisCacheImpl::Capacity) {
            cache.entries.erase(cache.order.front());
            cache.order.pop_front();
        }
        cache.order.push_back(key);
        cache.entries.emplace(
            key, MaterialAnalysisCacheImpl::Entry{program, result});
    }
    return result;
}

}  // namespace ludork::engine::materials

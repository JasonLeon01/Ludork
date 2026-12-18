#include <Graphics/Materials/MaterialSurfaceField.hpp>
#include <Graphics/Materials/MaterialCompiler.hpp>
#include "MaterialCompilerImpl.hpp"
#include "MaterialSchema.hpp"

#include <algorithm>
#include <iomanip>
#include <locale>
#include <sstream>
#include <LudorkGenerated/Shaders/Material.hpp>
#include <Runtime/Graphics/ShaderTemplate.hpp>

namespace ludork::engine::materials {
namespace {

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
    const MaterialResource& material, bool vertex, unsigned int fields,
    MaterialAnalysisProgram* analysisProgram = nullptr) {
    MaterialCompiledStage stage;
    GraphCompilerImpl compiler(material, vertex, analysisProgram);
    stage.surface = compiler.compile(fields);
    stage.body = compiler.body();
    stage.uniforms = compiler.uniforms();
    const auto& names = GraphCompilerImpl::surfaceFields();
    for (std::size_t index = 0; index < stage.surface.size(); ++index) {
        if ((index == surfaceFieldIndex(MaterialSurfaceField::VertexOffset)) !=
                vertex ||
            (fields & (1u << index)) == 0) {
            continue;
        }
        std::string expression = stage.surface[index].code;
        if (vertex) {
            const sf::Vector2f maximum = material.maximumVertexOffset();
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
        }
        stage.body += "    surface." + std::string(names[index]) + " = " +
                      expression + ";\n";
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

}  // namespace

MaterialCompiler::Sources MaterialCompiler::compile(
    const MaterialResource& material, Pass pass) {
    if (!material.definition()) {
        throw std::invalid_argument(
            "Material compilation requires editing definitions");
    }
    std::shared_ptr<MaterialAnalysisProgram> analysisProgram =
        std::make_shared<MaterialAnalysisProgram>();
    const MaterialCompiledStage vertex = compileStage(
        material, true, surfaceFieldMask(MaterialSurfaceField::VertexOffset),
        analysisProgram.get());
    const MaterialCompiledStage complete = compileStage(
        material, false, FragmentMaterialSurfaceFields, analysisProgram.get());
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
    if (pass == Pass::Source) {
        fields = surfaceFieldMask(MaterialSurfaceField::BaseColor) |
                 surfaceFieldMask(MaterialSurfaceField::Alpha) |
                 surfaceFieldMask(MaterialSurfaceField::Emission) |
                 surfaceFieldMask(MaterialSurfaceField::LightingWeight);
    }
    const MaterialCompiledStage fragment =
        fields == FragmentMaterialSurfaceFields
            ? complete
            : compileStage(material, false, fields);
    Sources result;
    result.vertex = vertexSource(vertex);
    result.fragment = fragmentSource(fragment, pass);
    appendUniforms(result.uniforms, vertex.uniforms);
    appendUniforms(result.uniforms, fragment.uniforms);
    result.analysisProgram = std::move(analysisProgram);
    result.usesLocalPosition =
        complete.body.find("v_localPosition") != std::string::npos;
    return result;
}

}  // namespace ludork::engine::materials

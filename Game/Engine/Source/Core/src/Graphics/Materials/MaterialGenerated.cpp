#include <Graphics/Materials/MaterialGenerated.hpp>
#include <Graphics/Materials/MaterialAnalysisProgram.hpp>
#include "MaterialGeneratedProgramImpl.hpp"
#include "MaterialSchema.hpp"

#include <Runtime/RuntimeDataReader.hpp>
#include <Runtime/StructuredArchive.hpp>
#include <LudorkGenerated/ResourceFileConstants.hpp>

#include <algorithm>
#include <array>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace ludork::engine::materials {
namespace {

constexpr std::string_view materialsPrefix =
    ludork::generated::resources::MaterialsPrefix;
using schema::passNames;
namespace reader = ludork::runtime::value_reader;
using ludork::runtime::StructuredArchive;
using Uniform = MaterialCompiler::Uniform;
constexpr std::array uniformFields{std::pair{"name", &Uniform::name},
                                   std::pair{"parameter", &Uniform::parameter},
                                   std::pair{"type", &Uniform::type}};
constexpr auto programSource = "generated material program";

#ifdef LUDORK_PREVIEW_HOST_RUNTIME
RuntimeData lines(const std::string& source) {
    RuntimeData::Array result;
    std::size_t start = 0;
    for (;;) {
        const auto end = source.find('\n', start);
        auto line = source.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        result.emplace_back(std::move(line));
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }
    return RuntimeData(std::move(result));
}
#else
const RuntimeData& required(const RuntimeData::Map& fields,
                            const std::string& name) {
    return reader::requireValue(fields, name, programSource);
}

std::string sourceText(const RuntimeData::Map& fields,
                       const std::string& name) {
    std::string result;
    const auto& lines = reader::requireArray(required(fields, name), name);
    for (std::size_t n = 0; n < lines.size(); ++n) {
        const auto& line = reader::requireString(lines[n], name);
        if (line.find_first_of("\r\n") != std::string::npos) {
            throw std::invalid_argument(
                "Expected one shader line per element: " + name);
        }
        if (n) {
            result += '\n';
        }
        result += line;
    }
    if (result.find_first_not_of(" \t\n") == std::string::npos) {
        throw std::invalid_argument("Empty material shader: " + name);
    }
    return result;
}

std::vector<MaterialCompiler::Uniform> readUniforms(
    const RuntimeData& value, const MaterialResource& material) {
    std::vector<MaterialCompiler::Uniform> result;
    std::unordered_set<std::string> names;
    for (const RuntimeData& entry :
         reader::requireArray(value, "material uniforms")) {
        const StructuredArchive::Reader fields(
            reader::requireMap(entry, "material uniform"), programSource);
        Uniform uniform;
        for (const auto& [name, member] : uniformFields) {
            uniform.*member = fields.required<std::string>(name);
        }
        if (uniform.name.empty() || !names.insert(uniform.name).second) {
            throw std::invalid_argument("Invalid generated material uniform: " +
                                        uniform.name);
        }
        const auto parameter = std::find_if(
            material.parameters().begin(), material.parameters().end(),
            [&uniform](const MaterialResource::Parameter& item) {
                return item.id == uniform.parameter;
            });
        if (parameter == material.parameters().end() ||
            parameter->type != uniform.type) {
            throw std::invalid_argument(
                "Generated material uniform does not match its parameter: " +
                uniform.parameter);
        }
        result.push_back(std::move(uniform));
    }
    return result;
}

#endif

std::size_t passIndex(MaterialCompiler::Pass pass) {
    const auto index = static_cast<std::size_t>(pass);
    if (index >= passNames.size()) {
        throw std::invalid_argument("Unknown material pass");
    }
    return index;
}

#ifdef LUDORK_PREVIEW_HOST_RUNTIME
RuntimeData uniformMetadata(
    const std::vector<MaterialCompiler::Uniform>& uniforms) {
    RuntimeData::Array result;
    result.reserve(uniforms.size());
    for (const MaterialCompiler::Uniform& uniform : uniforms) {
        RuntimeData::Map values;
        const StructuredArchive::Writer fields(values, programSource);
        for (const auto& [name, member] : uniformFields) {
            fields.field(name, uniform.*member);
        }
        result.emplace_back(std::move(values));
    }
    return RuntimeData(std::move(result));
}

#endif
}  // namespace

std::string MaterialGenerated::resourceDirectory(const std::string& path) {
    if (path.empty()) {
        return "Builtin/Default";
    }
    if (!path.starts_with(materialsPrefix) ||
        !path.ends_with(ludork::generated::resources::DataExtension) ||
        path.find_first_of("\\:") != std::string::npos ||
        std::any_of(path.begin(), path.end(), [](unsigned char value) {
            return value < 32;
        })) {
        throw std::invalid_argument(
            std::string("Material path must be ") +
            ludork::generated::resources::MaterialsPrefix + "<name>" +
            ludork::generated::resources::DataExtension + ": " + path);
    }
    const std::string relative = path.substr(materialsPrefix.size());
    std::size_t begin = 0;
    while (begin <= relative.size()) {
        const std::size_t end = relative.find('/', begin);
        const std::string component = relative.substr(
            begin, end == std::string::npos ? end : end - begin);
        if (component.empty() || component == "." || component == "..") {
            throw std::invalid_argument("Invalid material path: " + path);
        }
        if (end == std::string::npos) {
            break;
        }
        begin = end + 1;
    }
    const std::string stem = relative.substr(
        0, relative.size() -
               std::string_view(ludork::generated::resources::DataExtension)
                   .size());
    if (stem.empty() || stem.back() == '/') {
        throw std::invalid_argument("Material file name must not be empty: " +
                                    path);
    }
    return "Materials/" + stem;
}

void MaterialGenerated::prepare(MaterialResource& material,
                                const RuntimeData::Map& root) {
    auto program = std::make_shared<MaterialGeneratedProgramImpl>();
#ifndef LUDORK_PREVIEW_HOST_RUNTIME
    const auto& fields = reader::requireMap(required(root, "compiledContent"),
                                            "material.compiledContent");
    const auto& uniforms =
        reader::requireMap(required(fields, "uniforms"), "material uniforms");
    const auto vertex = sourceText(fields, "vertex");
    const auto analysis =
        MaterialAnalysisProgram::deserialize(required(fields, "analysis"));
    const auto local = StructuredArchive::read<bool>(
        required(fields, "usesLocalPosition"), "usesLocalPosition");
    std::optional<bool> spriteFrame;
    StructuredArchive::Reader(fields, programSource)
        .present("usesSpriteFrame", spriteFrame);
    static_cast<void>(analysis->evaluate(material.resolveParameters({})));
#else
    static_cast<void>(root);
#endif
    for (std::size_t index = 0; index < passNames.size(); ++index) {
        auto& pass = program->passes[index];
#ifdef LUDORK_PREVIEW_HOST_RUNTIME
        pass = MaterialCompiler::compile(
            material, static_cast<MaterialCompiler::Pass>(index));
#else
        pass.vertex = vertex;
        pass.fragment = sourceText(fields, passNames[index]);
        pass.uniforms =
            readUniforms(required(uniforms, passNames[index]), material);
        pass.analysisProgram = analysis;
        pass.usesLocalPosition = local;
        pass.usesSpriteFrame = spriteFrame;
#endif
    }
    material.program_ = std::move(program);
}

#ifdef LUDORK_PREVIEW_HOST_RUNTIME
RuntimeData MaterialGenerated::compile(const MaterialResource& material) {
    const auto& passes = material.program_->passes;
    RuntimeData::Map content;
    const StructuredArchive::Writer program(content, programSource);
    program.field("vertex", lines(passes.front().vertex));
    program.field("analysis", passes.front().analysisProgram->serialize());
    program.field("usesLocalPosition", passes.front().usesLocalPosition);
    program.field("usesSpriteFrame", passes.front().usesSpriteFrame.value());
    RuntimeData::Map uniforms;
    const StructuredArchive::Writer bindings(uniforms, "material uniforms");
    for (std::size_t index = 0; index < passes.size(); ++index) {
        program.field(passNames[index], lines(passes[index].fragment));
        bindings.field(passNames[index],
                       uniformMetadata(passes[index].uniforms));
    }
    program.field("uniforms", RuntimeData(std::move(uniforms)));
    return RuntimeData(std::move(content));
}
#endif

const MaterialCompiler::Sources& MaterialGenerated::sources(
    const MaterialResource& material, MaterialCompiler::Pass pass) {
    return material.program_->passes[passIndex(pass)];
}

ludork::runtime::graphics::ShaderCache::Program
MaterialGenerated::shaderProgram(const MaterialResource& material,
                                 MaterialCompiler::Pass pass) {
    const auto& stage = sources(material, pass);
    using namespace ludork::runtime::graphics;
    const std::string directory =
        ludork::generated::resources::GeneratedMaterialPrefix +
        resourceDirectory(material.path());
    ShaderCache::Program input;
    input.source.stages = {
        {ShaderTranslator::Stage::Vertex, stage.vertex,
         directory + "/vertex.vert"},
        {ShaderTranslator::Stage::Fragment, stage.fragment,
         directory + "/" + passNames[passIndex(pass)] + ".frag"}};
    return input;
}

std::shared_ptr<const MaterialAnalysisProgram>
MaterialGenerated::analysisProgram(const MaterialResource& material) {
    return material.program_->passes.front().analysisProgram;
}

}  // namespace ludork::engine::materials

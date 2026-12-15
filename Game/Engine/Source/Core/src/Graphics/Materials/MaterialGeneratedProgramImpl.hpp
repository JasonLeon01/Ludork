#pragma once

#include <Graphics/Materials/MaterialCompiler.hpp>
#include "MaterialSchema.hpp"

#include <array>
#include <memory>
#include <optional>
#include <vector>

namespace ludork::engine::materials {

struct MaterialGeneratedProgramImpl {
    std::array<std::vector<MaterialCompiler::Uniform>, schema::passNames.size()>
        uniforms;
    std::shared_ptr<const MaterialAnalysisProgram> analysisProgram;
    bool usesLocalPosition = false;
    std::optional<
        std::array<MaterialCompiler::Sources, schema::passNames.size()>>
        previewSources;
};

}  // namespace ludork::engine::materials

#pragma once

#include <Graphics/Materials/MaterialCompiler.hpp>
#include "MaterialSchema.hpp"
#include <array>

namespace ludork::engine::materials {
struct MaterialGeneratedProgramImpl {
    std::array<MaterialCompiler::Sources, schema::passNames.size()> passes;
};
}  // namespace ludork::engine::materials

#pragma once

#include "GraphCompilerImpl.hpp"

namespace ludork::engine::materials {

struct MaterialCompiledStage {
    std::string body;
    GraphCompilerImpl::Surface surface;
    std::vector<MaterialCompiler::Uniform> uniforms;
    bool usesSpriteFrame = false;
};

}  // namespace ludork::engine::materials

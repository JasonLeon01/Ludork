#pragma once

#include <EngineRuntimeApi.hpp>
#include <Graphics/Materials/MaterialCompiler.hpp>

#include <Runtime/Graphics/ShaderCache.hpp>
#include <memory>
#include <string>

namespace ludork::engine::materials {

class MaterialAnalysisProgram;

class LUDORK_ENGINE_API MaterialGenerated {
public:
    static std::string resourceDirectory(const std::string& path);
#ifdef LUDORK_PREVIEW_HOST_RUNTIME
    static RuntimeData compile(const MaterialResource& material);
#endif
    static const MaterialCompiler::Sources& sources(
        const MaterialResource& material, MaterialCompiler::Pass pass);
    static ludork::runtime::graphics::ShaderCache::Program shaderProgram(
        const MaterialResource& material, MaterialCompiler::Pass pass);
    static std::shared_ptr<const MaterialAnalysisProgram> analysisProgram(
        const MaterialResource& material);

private:
    friend class MaterialResource;
    static void prepare(MaterialResource& material,
                        const RuntimeData::Map& root);
};

}  // namespace ludork::engine::materials

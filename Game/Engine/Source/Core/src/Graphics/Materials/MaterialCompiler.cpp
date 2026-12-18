#include <Graphics/Materials/MaterialAnalysisProgram.hpp>
#include <Graphics/Materials/MaterialCompiler.hpp>
#include <Graphics/Materials/MaterialGenerated.hpp>
#include "MaterialAnalysisCacheImpl.hpp"
#include <cstdint>

namespace ludork::engine::materials {
namespace {

MaterialAnalysisCacheImpl& analysisCache() {
    static MaterialAnalysisCacheImpl cache;
    return cache;
}

}  // namespace

MaterialCompiler::Analysis MaterialCompiler::analyse(
    const MaterialResource& material, const RuntimeData::Map& parameters,
    const SurfaceProperties& surfaceProperties) {
    surfaceProperties.validate();
    const RuntimeData::Map resolved = material.resolveParameters(parameters);
    const std::shared_ptr<const MaterialAnalysisProgram> program =
        MaterialGenerated::analysisProgram(material);
    const std::string key =
        std::to_string(reinterpret_cast<std::uintptr_t>(program.get())) + '\0' +
        program->parameterKey(resolved, surfaceProperties);
    MaterialAnalysisCacheImpl& cache = analysisCache();
    {
        const std::lock_guard lock(cache.mutex);
        if (const auto found = cache.entries.find(key);
            found != cache.entries.end()) {
            return found->second.analysis;
        }
    }
    const Analysis result = program->evaluate(resolved, surfaceProperties);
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

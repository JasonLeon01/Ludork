#pragma once

#include <EngineRuntimeApi.hpp>
#include <General/SurfaceProperties.hpp>
#include <Graphics/Materials/MaterialSurfaceField.hpp>
#include <Graphics/Materials/MaterialResource.hpp>

#include <optional>
#include <string>
#include <vector>

namespace ludork::engine::materials {

class MaterialAnalysisProgram;

class LUDORK_ENGINE_API MaterialCompiler {
public:
    enum class Pass {
        Color,
        Transmission,
        Source
    };

    struct Uniform {
        std::string name;
        std::string parameter;
        std::string type;
    };

    struct Analysis {
        bool timeDependent = false;
        bool occlusionTimeDependent = false;
        bool mayBlockLight = true;
        bool mayReflect = true;
        bool reflectUpwards = false;
        bool vertexDisplacement = false;
    };

    struct Sources {
        std::string vertex;
        std::string fragment;
        std::vector<Uniform> uniforms;
        std::shared_ptr<const MaterialAnalysisProgram> analysisProgram;
        bool usesLocalPosition = false;
        std::optional<bool> usesSpriteFrame;
    };

#ifdef LUDORK_PREVIEW_HOST_RUNTIME
    static Sources compile(const MaterialResource& material,
                           Pass pass = Pass::Color);
#endif
    static Analysis analyse(const MaterialResource& material,
                            const RuntimeData::Map& parameters = {},
                            const SurfaceProperties& surfaceProperties = {});

private:
    static constexpr unsigned int FragmentMaterialSurfaceFields =
        AllMaterialSurfaceFields &
        ~surfaceFieldMask(MaterialSurfaceField::VertexOffset);
};

}  // namespace ludork::engine::materials

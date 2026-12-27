include_guard(GLOBAL)

function(ludork_add_preview_host_runtime target)
    file(GLOB_RECURSE preview_runtime_sources CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/AnimSprite/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Input/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Particles/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Graphics/MapRenderer/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Graphics/Materials/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Graphics/TilemapGraphics/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/UI/*.cpp")
    list(APPEND preview_runtime_sources
        "${CMAKE_CURRENT_SOURCE_DIR}/src/AnimSprite.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Emitters/Emitter.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Emitters/EmitterResource.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Emitters/EmitterCurves.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Emitters/EmitterConfigurationCompiler.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/EmitterScheduler.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Curve.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/CurveInterpolation.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/CurveInfinityMode.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/DisplayScaleLimits.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Curve/CurveMath.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Vector2Curve.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Vector3Curve.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Vector4Curve.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/EngineState.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Gameplay/TileLayer.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Gameplay/Tilemap/Tilemap.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/General/AutoTile.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/General/SurfaceProperties.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/General/TileLayerData.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/General/Tileset.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Graphics/RectBase.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Graphics/SpriteInstance.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Graphics/TilemapGraphics.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Utils/Math.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Utils/Render.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Utils/ShaderLoader.cpp")

    add_library(${target} SHARED ${preview_runtime_sources})
    add_library(Ludork::PreviewHostRuntime ALIAS ${target})
    target_compile_definitions(${target} PRIVATE
        LUDORK_ENGINE_EXPORTS=1
        LUDORK_PLATFORM="${LUDORK_PLATFORM}")
    target_compile_definitions(${target} PUBLIC LUDORK_PREVIEW_HOST_RUNTIME=1)
    target_include_directories(${target}
        PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
    ludork_add_core_shared(${target})
    target_link_libraries(${target}
        PUBLIC
            Ludork::Runtime
            Ludork::Standard
            SFML::Graphics
        PRIVATE Ludork::RuntimeConstants)
    ludork_link_engine_platform(${target})
    ludork_configure_core_target(${target})
    ludork_enable_release_symbols(${target})
endfunction()

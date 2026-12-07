add_subdirectory(Emitters)
add_subdirectory(Shaders)
add_subdirectory(ShaderCache)
target_sources(LudorkRuntime PRIVATE BuiltinShaders.cpp SceneLighting.cpp ShaderTemplate.cpp)

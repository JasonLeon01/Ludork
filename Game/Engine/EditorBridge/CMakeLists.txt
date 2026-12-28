add_library(LudorkEditorBridge MODULE
    src/EditorConsole.cpp
    src/Module.cpp
    ../Source/Global/src/System/Diagnostics/PerformanceProfiler.cpp)
target_compile_features(LudorkEditorBridge PRIVATE cxx_std_20)
target_include_directories(LudorkEditorBridge PRIVATE src)
target_link_libraries(LudorkEditorBridge PRIVATE
    Ludork::Standard Ludork::Global Ludork::RuntimeConstants
    LuaGlue::LuaGlue LuaSF::Lua SFML::Network)
set_target_properties(LudorkEditorBridge PROPERTIES PREFIX ""
    CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
ludork_set_runtime_output(LudorkEditorBridge)
ludork_enable_release_dead_strip(LudorkEditorBridge)

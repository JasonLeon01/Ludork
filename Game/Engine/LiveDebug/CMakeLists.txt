add_library(LudorkLiveDebug MODULE
    src/BlueprintDebugger.cpp
    src/BlueprintDebugValues.cpp
    src/BlueprintTracing.cpp
    src/ComponentList.cpp
    src/LiveDebugSession.cpp
    src/LuaValue.cpp
    src/Module.cpp
    src/Snapshot.cpp
    src/Tiles.cpp
    src/Values.cpp)
target_compile_features(LudorkLiveDebug PRIVATE cxx_std_20)
target_link_libraries(LudorkLiveDebug PRIVATE
    Ludork::Standard Ludork::Runtime Ludork::RuntimeConstants
    LuaGlue::LuaGlue LuaSF::Lua)
set_target_properties(LudorkLiveDebug PROPERTIES PREFIX "")
ludork_set_runtime_output(LudorkLiveDebug)
ludork_enable_release_dead_strip(LudorkLiveDebug)

cmake_minimum_required(VERSION 3.21)

project(LudorkGlobal LANGUAGES CXX)

file(GLOB_RECURSE LUDORK_GLOBAL_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")
if(NOT LUDORK_ENABLE_PERFORMANCE_MONITOR)
    list(REMOVE_ITEM LUDORK_GLOBAL_SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/src/System/Diagnostics/PerformanceMonitor.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/System/Diagnostics/PerformanceProfiler.cpp")
endif()
list(REMOVE_ITEM LUDORK_GLOBAL_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/System/Diagnostics/FrameProbe.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/System/Diagnostics/ProfilerHooks.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/System/Platform/EmbeddedTextInputHostImpl.cpp")
if(EMSCRIPTEN)
    # Emscripten 7.0.0 ThinLTO loses the SoundStream::setEffectProcessor
    # signature in this object, leaving an empty slot in the Web audio vtable.
    set_property(SOURCE src/Manager/ManagedMusic.cpp APPEND PROPERTY COMPILE_OPTIONS -fno-lto)
endif()
if(APPLE)
    enable_language(OBJCXX)
    list(APPEND LUDORK_GLOBAL_SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Shared/AppleNetworkStreamImpl.mm")
    set_source_files_properties(src/Shared/AppleNetworkStreamImpl.mm
        PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
endif()
if(APPLE AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    list(APPEND LUDORK_GLOBAL_SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/src/System/Platform/NativeDisplayMac.mm"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/System/Platform/NativeInputMethodMac.mm"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/System/Platform/DesktopTextInputHostMac.mm")
elseif(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    list(APPEND LUDORK_GLOBAL_SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/src/System/Platform/NativeDisplayIOS.mm"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/System/Platform/TextInputHostIOS.mm")
endif()

ludork_generate_lua_bindings(
    GlobalCore
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    LUDORK_GLOBAL_BINDINGS
    INCLUDE_DIRECTORIES "${LUDORK_RUNTIME_SOURCE_DIR}/include"
    TYPE_REGISTRIES
        "Engine=${LUDORK_CORE_SOURCE_DIR}/Core/include"
        "Engine=${LUDORK_RUNTIME_SOURCE_DIR}/include/Runtime")

add_library(GlobalCore ${LUDORK_RUNTIME_LIBRARY_TYPE}
    ${LUDORK_GLOBAL_SOURCES}
    "$<${LUDORK_WITH_PROFILER}:src/System/Diagnostics/FrameProbe.cpp>"
    "$<${LUDORK_WITH_PROFILER}:src/System/Diagnostics/ProfilerHooks.cpp>"
    "$<${LUDORK_WITH_EDITOR_BRIDGE}:src/System/Platform/EmbeddedTextInputHostImpl.cpp>")
add_library(GlobalCoreBindings OBJECT ${LUDORK_GLOBAL_BINDINGS})
add_library(Ludork::Global ALIAS GlobalCore)
foreach(target IN ITEMS GlobalCore GlobalCoreBindings)
    target_link_libraries(${target} PRIVATE Ludork::RuntimeConstants)
    target_compile_definitions(${target} PRIVATE
        LUDORK_GLOBAL_EXPORTS=1
        LUDORK_PLATFORM="${LUDORK_PLATFORM}")
    target_include_directories(${target}
        PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
    target_link_libraries(${target}
        PUBLIC
            Ludork::Engine
            Ludork::Standard
            SFML::Graphics
            SFML::Audio
            SFML::Network
        PRIVATE
            Ludork::Video)
    if(EMSCRIPTEN)
        target_link_options(${target} PUBLIC -lwebsocket.js)
    else()
        target_link_libraries(${target} PRIVATE ixwebsocket::ixwebsocket)
    endif()
endforeach()
target_include_directories(GlobalCore PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/Shared/include")
if(LUDORK_ENABLE_PERFORMANCE_MONITOR)
    target_compile_definitions(GlobalCore PRIVATE LUDORK_ENABLE_PERFORMANCE_MONITOR=1)
    set_property(SOURCE src/System/Diagnostics/PerformanceMonitor.cpp APPEND PROPERTY
        COMPILE_DEFINITIONS
        LUDORK_MONITOR_PROJECT_ID="${LUDORK_MONITOR_PROJECT_ID}"
        LUDORK_MONITOR_VERSION="${LUDORK_MONITOR_VERSION}")
    if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
        find_library(CORE_FOUNDATION_FRAMEWORK CoreFoundation REQUIRED)
        target_link_libraries(GlobalCore PRIVATE "${CORE_FOUNDATION_FRAMEWORK}")
    else()
        set_property(SOURCE src/System/Diagnostics/PerformanceMonitor.cpp APPEND PROPERTY
            COMPILE_DEFINITIONS LUDORK_MONITOR_APP_ID="${LUDORK_MONITOR_APP_ID}")
    endif()
endif()
if(APPLE)
    find_library(NETWORK_FRAMEWORK Network REQUIRED)
    target_link_libraries(GlobalCore PRIVATE "${NETWORK_FRAMEWORK}")
endif()
if(WIN32)
    target_link_libraries(GlobalCore PRIVATE Imm32 User32)
elseif(CMAKE_SYSTEM_NAME STREQUAL "OHOS")
    target_link_libraries(GlobalCore PRIVATE hilog_ndk.z native_display_manager)
elseif(ANDROID)
    target_link_libraries(GlobalCore PRIVATE android)
elseif(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    find_library(UIKIT_FRAMEWORK UIKit REQUIRED)
    target_link_libraries(GlobalCore PRIVATE "${UIKIT_FRAMEWORK}")
elseif(APPLE AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    find_library(APPKIT_FRAMEWORK AppKit REQUIRED)
    target_link_libraries(GlobalCore PRIVATE "${APPKIT_FRAMEWORK}")
endif()
ludork_configure_core_library(
    GlobalCore
    "${LUDORK_GLOBAL_BINDINGS_TRAITS}")

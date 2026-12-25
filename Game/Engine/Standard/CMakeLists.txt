cmake_minimum_required(VERSION 3.21)

project(LudorkStandard LANGUAGES CXX)

include("${CMAKE_CURRENT_SOURCE_DIR}/../cmake/LudorkUnicode.cmake")

if(LUDORK_WITH_LUA)
    file(GLOB_RECURSE LUDORK_STANDARD_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")
    list(FILTER LUDORK_STANDARD_SOURCES EXCLUDE REGEX
        ".*/src/Runtime/ClassRuntime/.*\\.cpp$")
    if(EMSCRIPTEN)
        list(FILTER LUDORK_STANDARD_SOURCES EXCLUDE REGEX
            ".*/src/Runtime/EditorConsole\\.cpp$")
    else()
        list(FILTER LUDORK_STANDARD_SOURCES EXCLUDE REGEX
            ".*/src/Runtime/EditorConsoleWeb\\.cpp$")
    endif()
else()
    set(LUDORK_STANDARD_SOURCES
        src/Core/BackgroundTask.cpp
        src/Core/BatchWorkerPool.cpp
        src/Core/PersistentStorage.cpp
        src/Core/Base64.cpp
        src/Core/Compression.cpp
        src/Core/DataFile.cpp
        src/Core/EncryptedPayload.cpp
        src/Core/FileAccess.cpp
        src/Core/FileLock.cpp
        src/Core/FileOperations.cpp
        src/Core/FileWorkers.cpp
        src/Core/Math.cpp
        src/Core/ReadOnlyFileProvider.cpp
        src/Core/Sha256.cpp
        src/Core/UnicodeText.cpp
        src/Core/Utf8Path.cpp)
endif()

ludork_apply_msvc_debug_source_options(
    "${CMAKE_CURRENT_SOURCE_DIR}/src/Runtime/ContainerRuntime.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/Runtime/ContainerRuntimeConversion.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/Runtime/ContainerRuntimeDictionary.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/Runtime/ContainerRuntimeHash.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/Runtime/ContainerRuntimeIteration.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/Runtime/ContainerRuntimeSequence.cpp")

add_library(LudorkStandard ${LUDORK_RUNTIME_LIBRARY_TYPE} ${LUDORK_STANDARD_SOURCES})
add_library(Ludork::Standard ALIAS LudorkStandard)
target_link_libraries(LudorkStandard PRIVATE Ludork::RuntimeConstants)
target_compile_features(LudorkStandard PUBLIC cxx_std_20)
target_compile_definitions(LudorkStandard
    PUBLIC LUDORK_WITH_LUA=$<BOOL:${LUDORK_WITH_LUA}>
    PRIVATE
        LUDORK_STANDARD_EXPORTS=1
        LUDORK_DEBUG_BUILD=$<CONFIG:Debug>
        LUDORK_PLATFORM="${LUDORK_PLATFORM}"
        LUDORK_SAVE_AS_LDC=$<BOOL:${LUDORK_SAVE_AS_LDC}>
        LUDORK_ENABLE_VIRTUAL_JOYSTICK=$<BOOL:${LUDORK_ENABLE_VIRTUAL_JOYSTICK}>)
target_include_directories(LudorkStandard
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(LudorkStandard PRIVATE Threads::Threads zlibstatic utf8proc)
if(EMSCRIPTEN)
    set(ludork_task_js "${CMAKE_CURRENT_SOURCE_DIR}/src/Core/WebBackgroundTask.js")
    if(LUDORK_ENABLE_H5MOTA_API)
        set(ludork_h5mota_js "${CMAKE_CURRENT_SOURCE_DIR}/src/Bindings/H5Mota.js")
        target_link_options(LudorkStandard INTERFACE "SHELL:--pre-js \"${ludork_h5mota_js}\"")
        set_property(TARGET LudorkStandard APPEND PROPERTY INTERFACE_LINK_DEPENDS "${ludork_h5mota_js}")
    endif()
    target_link_options(LudorkStandard INTERFACE
        "SHELL:--js-library \"${ludork_task_js}\""
        "-sJSPI_EXPORTS=ludorkBackgroundTaskEntry")
    set_property(TARGET LudorkStandard APPEND PROPERTY INTERFACE_LINK_DEPENDS "${ludork_task_js}")
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "OHOS")
    target_link_libraries(LudorkStandard PUBLIC deviceinfo_ndk.z)
endif()
if(LUDORK_WITH_LUA)
    target_link_libraries(LudorkStandard
        PRIVATE LuaGlue::LuaGlue LuaSF::LuaSF LuaSF::Lua SFML::Network)
    if(WIN32)
        target_link_libraries(LudorkStandard PRIVATE Psapi)
    elseif(APPLE AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
        find_library(LUDORK_STANDARD_COREFOUNDATION_FRAMEWORK
            CoreFoundation REQUIRED)
        target_link_libraries(LudorkStandard PRIVATE
            "${LUDORK_STANDARD_COREFOUNDATION_FRAMEWORK}")
    endif()
endif()

set_target_properties(LudorkStandard PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    INTERPROCEDURAL_OPTIMIZATION_RELEASE ON
    WINDOWS_EXPORT_ALL_SYMBOLS OFF)
if(MINGW)
    set_target_properties(LudorkStandard PROPERTIES
        INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF)
endif()
ludork_enable_release_dead_strip(LudorkStandard)
ludork_set_runtime_output(LudorkStandard)
ludork_target_precompile_headers(LudorkStandard LUA)

if(LUDORK_WITH_LUA)
    add_subdirectory(src/Runtime/ClassRuntime)
    target_link_libraries(LudorkStandard PRIVATE LudorkStandardClassRuntime)
endif()

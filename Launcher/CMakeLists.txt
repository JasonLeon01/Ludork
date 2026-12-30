cmake_minimum_required(VERSION 3.28)

if(NOT DEFINED LUDORK_VERSION OR LUDORK_VERSION STREQUAL "")
    message(FATAL_ERROR "Pass the editor version with -DLUDORK_VERSION=<version>.")
endif()

project(LudorkEditorLauncher VERSION "${LUDORK_VERSION}" LANGUAGES CXX)

get_filename_component(LUDORK_REPOSITORY_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
include("${LUDORK_REPOSITORY_ROOT}/Game/Engine/cmake/LudorkCppOptions.cmake")

foreach(component MAJOR MINOR PATCH TWEAK)
    if("${PROJECT_VERSION_${component}}" STREQUAL "")
        set(PROJECT_VERSION_${component} 0)
    endif()
    if(PROJECT_VERSION_${component} GREATER 65535)
        message(FATAL_ERROR "The editor version components must not exceed 65535.")
    endif()
endforeach()

set(LUDORK_LAUNCHER_COMMON_SOURCES
    src/Main.cpp
    src/PlatformLaunch.cpp
    src/SessionState.cpp
)

if(WIN32)
    if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "The Windows editor launcher requires a Windows x64 toolchain.")
    endif()

    enable_language(RC)

    get_filename_component(LUDORK_ICON
        "${LUDORK_REPOSITORY_ROOT}/Editor/Assets/icon.ico" ABSOLUTE)
    configure_file(Launcher.rc.in Launcher.rc @ONLY)

    add_executable(LudorkEditorLauncher WIN32
        ${LUDORK_LAUNCHER_COMMON_SOURCES}
        src/WindowsPlatformLaunch.cpp
        "${CMAKE_CURRENT_BINARY_DIR}/Launcher.rc")
    target_compile_definitions(LudorkEditorLauncher PRIVATE
        UNICODE _UNICODE _WIN32_WINNT=0x0A00)
    target_link_libraries(LudorkEditorLauncher PRIVATE User32 Shell32)

    if(MSVC)
        set_property(TARGET LudorkEditorLauncher PROPERTY
            MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        target_compile_options(LudorkEditorLauncher PRIVATE
            "$<$<AND:$<CONFIG:Release>,$<COMPILE_LANGUAGE:CXX>>:/experimental:deterministic>"
            "$<$<AND:$<CONFIG:Release>,$<COMPILE_LANGUAGE:CXX>>:/pathmap:${LUDORK_REPOSITORY_ROOT}=.>"
            "$<$<AND:$<CONFIG:Release>,$<COMPILE_LANGUAGE:CXX>>:/pathmap:${CMAKE_BINARY_DIR}=.>")
        target_link_options(LudorkEditorLauncher PRIVATE
            "$<$<CONFIG:Release>:/Brepro>"
            "$<$<CONFIG:Release>:/INCREMENTAL:NO>")
    elseif(MINGW)
        target_link_options(LudorkEditorLauncher PRIVATE
            -municode -static -static-libgcc -static-libstdc++
            "$<$<CONFIG:Release>:-Wl,--no-insert-timestamp>")
    endif()
elseif(APPLE)
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64")
    endif()
    if(NOT CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
        message(FATAL_ERROR "The macOS editor launcher requires Apple Silicon (arm64).")
    endif()
    if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
        set(CMAKE_OSX_DEPLOYMENT_TARGET "13.3")
    endif()

    add_executable(LudorkEditorLauncher
        ${LUDORK_LAUNCHER_COMMON_SOURCES}
        src/PosixPlatformLaunch.cpp)
    set_target_properties(LudorkEditorLauncher PROPERTIES
        OSX_ARCHITECTURES "arm64")
else()
    message(FATAL_ERROR "The editor launcher requires Windows x64 or Apple Silicon macOS.")
endif()

target_compile_features(LudorkEditorLauncher PRIVATE cxx_std_20)
target_include_directories(LudorkEditorLauncher PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src")
set_target_properties(LudorkEditorLauncher PROPERTIES
    OUTPUT_NAME Ludork
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin/$<CONFIG>"
    PDB_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin/$<CONFIG>")

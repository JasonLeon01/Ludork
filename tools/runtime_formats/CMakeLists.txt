cmake_minimum_required(VERSION 3.21)
project(LudorkRuntimeFormatsTest LANGUAGES C CXX)

get_filename_component(repository "../.." ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(LUDORK_TOOLCHAIN_DIRECTORY "${repository}/.tools/Toolchain" CACHE PATH "Ludork tools")
set(LUDORK_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(LUDORK_WITH_LUA OFF)
set(LUDORK_BUILD_GAME_APPLICATION OFF)
set(LUDORK_BUILD_PREVIEW_HOST OFF)
if(MSVC)
    # The engine maps Release source and build paths to the same prefix.
    # Avoid MSVC resolving a PCH output under the test source directory.
    set(CMAKE_DISABLE_PRECOMPILE_HEADERS ON)
endif()
include("${repository}/Game/Engine/cmake/LudorkCppOptions.cmake")
add_subdirectory("${repository}/Game" Game EXCLUDE_FROM_ALL)

add_executable(LudorkRuntimeFormatsTest GoldenTest.cpp)
target_link_libraries(LudorkRuntimeFormatsTest PRIVATE Ludork::Runtime Ludork::Standard)
set_target_properties(LudorkRuntimeFormatsTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${LUDORK_RUNTIME_OUTPUT_DIRECTORY}/$<CONFIG>")
if(MSVC)
    target_compile_options(LudorkRuntimeFormatsTest PRIVATE /utf-8)
    set_property(TARGET LudorkRuntimeFormatsTest PROPERTY MSVC_RUNTIME_LIBRARY MultiThreadedDLL)
endif()
if(WIN32)
    add_custom_command(TARGET LudorkRuntimeFormatsTest POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            $<TARGET_RUNTIME_DLLS:LudorkRuntimeFormatsTest>
            $<TARGET_FILE_DIR:LudorkRuntimeFormatsTest>
        COMMAND_EXPAND_LISTS VERBATIM)
endif()

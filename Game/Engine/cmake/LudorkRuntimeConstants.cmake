include_guard(GLOBAL)

set(LUDORK_SHADER_SOURCE_DIR "${LUDORK_PROJECT_SOURCE_DIR}/Engine/Shaders")
add_library(LudorkRuntimeConstants INTERFACE)
add_library(Ludork::RuntimeConstants ALIAS LudorkRuntimeConstants)
if(LUDORK_XCODE_PROJECT)
    target_include_directories(LudorkRuntimeConstants INTERFACE
        "${LUDORK_PROJECT_SOURCE_DIR}/Generated" "${CMAKE_BINARY_DIR}/ServerConfig")
    return()
endif()

include("${CMAKE_CURRENT_LIST_DIR}/LudorkToolchain.cmake")

ludork_get_toolchain_executable(LUDORK_TOOLCHAIN_EXECUTABLE)

set(LUDORK_RUNTIME_CONSTANTS_DIRECTORY
    "${LUDORK_INTERMEDIATE_DIRECTORY}/RuntimeConstants")
set(LUDORK_SERVER_CONFIG_DIRECTORY
    "${LUDORK_INTERMEDIATE_DIRECTORY}/ServerConfig/$<CONFIG>")
ludork_get_toolchain_dependencies(runtime_constants_dependencies)
file(GLOB_RECURSE ludork_shader_sources CONFIGURE_DEPENDS
    "${LUDORK_SHADER_SOURCE_DIR}/*.vert" "${LUDORK_SHADER_SOURCE_DIR}/*.frag"
    "${LUDORK_SHADER_SOURCE_DIR}/*.geom")
set(ludork_shader_headers)
foreach(source IN LISTS ludork_shader_sources)
    file(RELATIVE_PATH relative "${LUDORK_SHADER_SOURCE_DIR}" "${source}")
    string(REGEX MATCH "^[^/]+" module "${relative}")
    list(APPEND ludork_shader_headers
        "${LUDORK_RUNTIME_CONSTANTS_DIRECTORY}/LudorkGenerated/Shaders/${module}.hpp")
endforeach()
list(REMOVE_DUPLICATES ludork_shader_headers)
set(ludork_server_target_arguments)
if(EMSCRIPTEN)
    list(APPEND ludork_server_target_arguments --target web)
endif()
add_custom_target(RuntimeConstantsGenerate
    COMMAND "${LUDORK_TOOLCHAIN_EXECUTABLE}" codegen runtime-constants cpp
        "${LUDORK_PROJECT_SOURCE_DIR}" "${LUDORK_RUNTIME_CONSTANTS_DIRECTORY}"
    COMMAND "${LUDORK_TOOLCHAIN_EXECUTABLE}" pack server-config generate
        "${LUDORK_SERVER_CONFIG_DIRECTORY}" "$<CONFIG>" --project "${LUDORK_PROJECT_SOURCE_DIR}" ${ludork_server_target_arguments}
    BYPRODUCTS
        ${ludork_shader_headers}
        "${LUDORK_RUNTIME_CONSTANTS_DIRECTORY}/LudorkGenerated/BinaryDataFormatConstants.hpp"
        "${LUDORK_RUNTIME_CONSTANTS_DIRECTORY}/LudorkGenerated/FileReplaceConstants.hpp"
        "${LUDORK_RUNTIME_CONSTANTS_DIRECTORY}/LudorkGenerated/NetProtocolConstants.hpp"
        "${LUDORK_RUNTIME_CONSTANTS_DIRECTORY}/LudorkGenerated/EditorProtocolConstants.hpp"
        "${LUDORK_RUNTIME_CONSTANTS_DIRECTORY}/LudorkGenerated/UiLimits.hpp"
        "${LUDORK_RUNTIME_CONSTANTS_DIRECTORY}/LudorkGenerated/LdPakFormatConstants.hpp"
        "${LUDORK_RUNTIME_CONSTANTS_DIRECTORY}/LudorkGenerated/EncryptedPayloadConstants.hpp"
        "${LUDORK_RUNTIME_CONSTANTS_DIRECTORY}/LudorkGenerated/ResourceFileConstants.hpp"
        "${LUDORK_RUNTIME_CONSTANTS_DIRECTORY}/LudorkGenerated/LightingConstants.hpp"
        "${LUDORK_SERVER_CONFIG_DIRECTORY}/LudorkGenerated/ServerConfig.hpp"
    DEPENDS ${runtime_constants_dependencies} ${ludork_shader_sources}
    VERBATIM)
add_dependencies(LudorkRuntimeConstants RuntimeConstantsGenerate)
target_include_directories(LudorkRuntimeConstants INTERFACE
    "${LUDORK_RUNTIME_CONSTANTS_DIRECTORY}" "${LUDORK_SERVER_CONFIG_DIRECTORY}")

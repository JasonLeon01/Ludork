cmake_minimum_required(VERSION 3.21)

if(POLICY CMP0091)
    cmake_policy(SET CMP0091 NEW)
endif()

project(Main LANGUAGES C CXX)

option(LUDORK_XCODE_PROJECT "Build the native code for an exported Xcode project" OFF)
if(LUDORK_XCODE_PROJECT AND NOT APPLE)
    message(FATAL_ERROR "The exported Xcode project requires an Apple SDK.")
endif()

set(LUDORK_PROJECT_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
get_filename_component(LUDORK_BUILD_DIRECTORY_NAME "${CMAKE_CURRENT_BINARY_DIR}" NAME)
string(SHA256 LUDORK_BUILD_DIRECTORY_HASH "${CMAKE_CURRENT_BINARY_DIR}")
string(SUBSTRING "${LUDORK_BUILD_DIRECTORY_HASH}" 0 8 LUDORK_BUILD_DIRECTORY_HASH)
set(LUDORK_INTERMEDIATE_DIRECTORY
    "${LUDORK_PROJECT_SOURCE_DIR}/Intermediate/${LUDORK_BUILD_DIRECTORY_NAME}-${LUDORK_BUILD_DIRECTORY_HASH}")

option(
    LUDORK_BUILD_GAME_APPLICATION
    "Build the Game application and its project-specific runtime"
    ON)
set(LUDORK_DESKTOP_PREVIEW_AVAILABLE ON)
if(LUDORK_XCODE_PROJECT OR CMAKE_CROSSCOMPILING OR ANDROID OR CMAKE_SYSTEM_NAME STREQUAL "iOS"
   OR CMAKE_SYSTEM_NAME STREQUAL "OHOS")
    set(LUDORK_DESKTOP_PREVIEW_AVAILABLE OFF)
endif()
option(LUDORK_BUILD_PREVIEW_HOST
    "Build the project's desktop preview host"
    ${LUDORK_DESKTOP_PREVIEW_AVAILABLE})
if(NOT LUDORK_DESKTOP_PREVIEW_AVAILABLE)
    set(LUDORK_BUILD_PREVIEW_HOST OFF CACHE BOOL
        "Build the project's desktop preview host" FORCE)
endif()
set(LUDORK_UI_REGISTRY_PATH "" CACHE FILEPATH
    "Desktop UI registry JSON used to validate cross-compiled project assets")
option(
    LUDORK_SAVE_AS_LDC
    "Encrypt standard save slots as LDC files"
    OFF)
option(
    LUDORK_ENABLE_VIRTUAL_JOYSTICK
    "Enable the virtual joystick in mobile and Web players"
    OFF)
option(
    LUDORK_BUILD_STANDALONE
    "Build the desktop runtime for an editable Standalone project"
    OFF)
option(
    LUDORK_ENABLE_PERFORMANCE_MONITOR
    "Allow the editor to monitor this mobile player over a device connection"
    OFF)
if(LUDORK_ENABLE_PERFORMANCE_MONITOR)
    if(NOT ANDROID AND NOT CMAKE_SYSTEM_NAME STREQUAL "OHOS"
        AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
        message(FATAL_ERROR "Device performance monitoring requires a mobile target.")
    endif()
    string(REGEX REPLACE "[0-9a-f]" "0" monitor_id_shape "${LUDORK_MONITOR_PROJECT_ID}")
    if(NOT monitor_id_shape STREQUAL "00000000-0000-0000-0000-000000000000"
        OR LUDORK_MONITOR_PROJECT_ID STREQUAL monitor_id_shape)
        message(FATAL_ERROR "Device performance monitoring requires a non-zero project UUID.")
    endif()
    string(LENGTH "${LUDORK_MONITOR_VERSION}" monitor_version_length)
    if(monitor_version_length GREATER 138 OR NOT LUDORK_MONITOR_VERSION MATCHES
        "^[0-9]+[.][0-9]+[.][0-9]+([.][0-9]+)?$")
        message(FATAL_ERROR "Device performance monitoring requires a package version.")
    endif()
    string(LENGTH "${LUDORK_MONITOR_APP_ID}" monitor_app_id_length)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "iOS" AND
        (monitor_app_id_length GREATER 256 OR NOT LUDORK_MONITOR_APP_ID MATCHES "^[A-Za-z0-9_.-]+$"))
        message(FATAL_ERROR "Device performance monitoring requires an application identifier.")
    endif()
endif()

include("${CMAKE_CURRENT_SOURCE_DIR}/Engine/cmake/LudorkBuild.cmake")

string(TOUPPER "${CMAKE_BUILD_TYPE}" ludork_build_type)
set(LUDORK_WITH_EDITOR_BRIDGE 0)
if(LUDORK_BUILD_GAME_APPLICATION AND NOT LUDORK_STATIC_LUA_MODULES AND NOT LUDORK_XCODE_PROJECT)
    if(LUDORK_BUILD_STANDALONE)
        set(LUDORK_WITH_EDITOR_BRIDGE 1)
    elseif(CMAKE_CONFIGURATION_TYPES OR ludork_build_type STREQUAL "DEBUG")
        set(LUDORK_WITH_EDITOR_BRIDGE "$<CONFIG:Debug>")
    endif()
elseif(LUDORK_BUILD_STANDALONE)
    message(FATAL_ERROR "Standalone requires a desktop game build.")
endif()
set(LUDORK_WITH_PROFILER ${LUDORK_WITH_EDITOR_BRIDGE})
if(LUDORK_ENABLE_PERFORMANCE_MONITOR)
    set(LUDORK_WITH_PROFILER 1)
endif()

if(LUDORK_BUILD_GAME_APPLICATION AND NOT LUDORK_WITH_LUA)
    message(FATAL_ERROR "The game application requires LUDORK_WITH_LUA=ON.")
endif()

if(ANDROID)
    ludork_require_android_package_contract()
elseif(CMAKE_SYSTEM_NAME STREQUAL "OHOS")
    ludork_require_ohos_package_contract()
endif()

include("${CMAKE_CURRENT_SOURCE_DIR}/Engine/cmake/LudorkLuaSF.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/Engine/cmake/LudorkIXWebSocket.cmake")

find_package(Threads REQUIRED)

if(EMSCRIPTEN)
    set(LUDORK_PLATFORM "web")
elseif(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(LUDORK_PLATFORM "ios")
elseif(WIN32)
    set(LUDORK_PLATFORM "win32")
elseif(APPLE)
    set(LUDORK_PLATFORM "darwin")
else()
    string(TOLOWER "${CMAKE_SYSTEM_NAME}" LUDORK_PLATFORM)
endif()

set(LUDORK_ENABLE_FFMPEG OFF)
if(LUDORK_BUILD_GAME_APPLICATION OR LUDORK_BUILD_PREVIEW_HOST)
    set(LUDORK_PROJECT_FILE "${CMAKE_CURRENT_SOURCE_DIR}/Main.proj")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${LUDORK_PROJECT_FILE}")
    if(EXISTS "${LUDORK_PROJECT_FILE}")
        file(READ "${LUDORK_PROJECT_FILE}" LUDORK_PROJECT_JSON)
        string(JSON LUDORK_FFMPEG_TYPE ERROR_VARIABLE LUDORK_FFMPEG_TYPE_ERROR
            TYPE "${LUDORK_PROJECT_JSON}" ffmpeg)
        if(LUDORK_FFMPEG_TYPE_ERROR STREQUAL "NOTFOUND"
            AND LUDORK_FFMPEG_TYPE STREQUAL "BOOLEAN")
            string(JSON LUDORK_FFMPEG_VALUE GET "${LUDORK_PROJECT_JSON}" ffmpeg)
            if(LUDORK_FFMPEG_VALUE)
                set(LUDORK_ENABLE_FFMPEG ON)
            endif()
        endif()
    endif()

    if(LUDORK_ENABLE_FFMPEG)
        add_subdirectory(Engine/cmake/FFmpeg)
    endif()
endif()

set(ZLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory(Engine/ThirdParty/zlib zlib EXCLUDE_FROM_ALL)

include("${CMAKE_CURRENT_SOURCE_DIR}/Engine/cmake/LudorkRuntimeConstants.cmake")

add_subdirectory(Engine/Standard)
target_compile_definitions(LudorkStandard PUBLIC
    LUDORK_WITH_EDITOR_BRIDGE=${LUDORK_WITH_EDITOR_BRIDGE}
    LUDORK_WITH_PROFILER=${LUDORK_WITH_PROFILER})

add_subdirectory(Engine/Runtime)

add_subdirectory(Engine/Source)

if(LUDORK_BUILD_PREVIEW_HOST)
    add_subdirectory(Engine/PreviewHost)
endif()

if(LUDORK_BUILD_GAME_APPLICATION)
    include("${CMAKE_CURRENT_SOURCE_DIR}/Engine/cmake/LudorkApplication.cmake")
    if(LUDORK_WITH_EDITOR_BRIDGE)
        add_subdirectory(Engine/EditorBridge EXCLUDE_FROM_ALL)
        add_subdirectory(Engine/LiveDebug EXCLUDE_FROM_ALL)
        if(NOT CMAKE_CONFIGURATION_TYPES OR LUDORK_BUILD_STANDALONE)
            add_dependencies(Main LudorkEditorBridge LudorkLiveDebug)
        else()
            add_custom_target(ValidateEditorModuleConfiguration
                COMMAND "${CMAKE_COMMAND}"
                    "-DWITH_EDITOR_BRIDGE=${LUDORK_WITH_EDITOR_BRIDGE}"
                    "-DCONFIGURATION=$<CONFIG>"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/Engine/cmake/ValidateEditorModuleConfiguration.cmake"
                VERBATIM)
            add_dependencies(LudorkEditorBridge ValidateEditorModuleConfiguration)
            add_dependencies(LudorkLiveDebug ValidateEditorModuleConfiguration)
        endif()
        target_compile_definitions(Main PRIVATE
            "$<${LUDORK_WITH_EDITOR_BRIDGE}:LUDORK_EDITOR_MODULE_SUFFIX=\"${CMAKE_SHARED_MODULE_SUFFIX}\">")
    endif()
    if(EMSCRIPTEN)
        include("${CMAKE_CURRENT_SOURCE_DIR}/Engine/cmake/LudorkWebApplication.cmake")
    endif()
    if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
        set_target_properties(Main PROPERTIES MACOSX_BUNDLE OFF)
        target_link_libraries(Main PRIVATE SFML::Main)
    elseif(LUDORK_XCODE_PROJECT)
        set_target_properties(Main PROPERTIES MACOSX_BUNDLE OFF INSTALL_RPATH "@loader_path/../Frameworks")
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        include("${CMAKE_CURRENT_SOURCE_DIR}/Engine/cmake/LudorkLinuxPlayer.cmake")
    endif()
endif()

foreach(runtime_target IN ITEMS
    entry
    Main
    lua_cjson
    LudorkEditorBridge
    LudorkLiveDebug
    LudorkStandard
    LudorkRuntime
    Engine
    GlobalCore
    GlobalFunctions
    LuaSF
    LuaSF_lua_shared
    sfml-system
    sfml-window
    sfml-graphics
    sfml-audio
    sfml-network)
    if(TARGET ${runtime_target})
        ludork_enable_release_symbols(${runtime_target})
    endif()
endforeach()

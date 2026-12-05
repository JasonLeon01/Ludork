cmake_minimum_required(VERSION 3.21)

include(ExternalProject)

get_filename_component(
    LUDORK_FFMPEG_SOURCE_DIR
    "${CMAKE_CURRENT_LIST_DIR}/../../ThirdParty/ffmpeg"
    ABSOLUTE)
if(NOT EXISTS "${LUDORK_FFMPEG_SOURCE_DIR}/configure")
    message(FATAL_ERROR "FFmpeg source was not found. Run the platform init tool first.")
endif()

function(ludork_ffmpeg_major library macro output)
    file(STRINGS
        "${LUDORK_FFMPEG_SOURCE_DIR}/${library}/version_major.h"
        version_line
        REGEX "^#define[ \t]+${macro}[ \t]+[0-9]+")
    if(NOT version_line)
        file(STRINGS
            "${LUDORK_FFMPEG_SOURCE_DIR}/${library}/version.h"
            version_line
            REGEX "^#define[ \t]+${macro}[ \t]+[0-9]+")
    endif()
    if(NOT version_line)
        message(FATAL_ERROR "Unable to read ${macro} from FFmpeg source.")
    endif()
    string(REGEX REPLACE ".*[ \t]+([0-9]+).*" "\\1" version "${version_line}")
    set(${output} "${version}" PARENT_SCOPE)
endfunction()

ludork_ffmpeg_major(libavutil LIBAVUTIL_VERSION_MAJOR FFMPEG_AVUTIL_MAJOR)
ludork_ffmpeg_major(libavcodec LIBAVCODEC_VERSION_MAJOR FFMPEG_AVCODEC_MAJOR)
ludork_ffmpeg_major(libavformat LIBAVFORMAT_VERSION_MAJOR FFMPEG_AVFORMAT_MAJOR)
ludork_ffmpeg_major(libswscale LIBSWSCALE_VERSION_MAJOR FFMPEG_SWSCALE_MAJOR)
ludork_ffmpeg_major(libswresample LIBSWRESAMPLE_VERSION_MAJOR FFMPEG_SWRESAMPLE_MAJOR)

set(LUDORK_FFMPEG_PREFIX "${CMAKE_CURRENT_BINARY_DIR}/external")
set(LUDORK_FFMPEG_BUILD_DIR "${LUDORK_FFMPEG_PREFIX}/build")
set(LUDORK_FFMPEG_INSTALL_DIR "${LUDORK_FFMPEG_PREFIX}/install")
file(MAKE_DIRECTORY "${LUDORK_FFMPEG_INSTALL_DIR}/include")

function(ludork_use_static_ffmpeg_runtime)
    set(FFMPEG_LIBRARY_TYPE STATIC PARENT_SCOPE)
    foreach(ffmpeg_library IN ITEMS
        AVUTIL AVCODEC AVFORMAT SWSCALE SWRESAMPLE)
        string(TOLOWER "${ffmpeg_library}" ffmpeg_library_name)
        set(FFMPEG_${ffmpeg_library}_RUNTIME
            "${LUDORK_FFMPEG_INSTALL_DIR}/lib/lib${ffmpeg_library_name}.a"
            PARENT_SCOPE)
    endforeach()
endfunction()

if(EMSCRIPTEN)
    set(LUDORK_WEB_SHELL "" CACHE FILEPATH "Bash used to build FFmpeg for Web")
    set(LUDORK_FFMPEG_HOST_CC "" CACHE FILEPATH "Host C compiler used by the FFmpeg Web build")
    if(NOT LUDORK_WEB_SHELL)
        find_program(LUDORK_DETECTED_WEB_SHELL NAMES bash REQUIRED)
        set(LUDORK_WEB_SHELL "${LUDORK_DETECTED_WEB_SHELL}")
    endif()
    if(NOT LUDORK_GNU_MAKE_EXECUTABLE)
        find_program(LUDORK_GNU_MAKE_EXECUTABLE NAMES gnumake gmake make REQUIRED)
    endif()
    if(NOT LUDORK_FFMPEG_HOST_CC)
        find_program(LUDORK_DETECTED_FFMPEG_HOST_CC NAMES clang REQUIRED)
        set(LUDORK_FFMPEG_HOST_CC "${LUDORK_DETECTED_FFMPEG_HOST_CC}")
    endif()
    get_filename_component(LUDORK_EMSCRIPTEN_TOOL_DIRECTORY "${CMAKE_C_COMPILER}" DIRECTORY)
    ludork_use_static_ffmpeg_runtime()
    set(FFMPEG_CONFIGURE_COMMAND
        "${LUDORK_WEB_SHELL}" "${CMAKE_CURRENT_SOURCE_DIR}/build_web.sh"
        "${LUDORK_FFMPEG_SOURCE_DIR}" "${LUDORK_FFMPEG_BUILD_DIR}"
        "${LUDORK_FFMPEG_INSTALL_DIR}" "${LUDORK_GNU_MAKE_EXECUTABLE}"
        "${LUDORK_EMSCRIPTEN_TOOL_DIRECTORY}" "${LUDORK_FFMPEG_HOST_CC}")
elseif(CMAKE_SYSTEM_NAME STREQUAL "OHOS")
    if(NOT DEFINED OHOS_SDK_NATIVE OR OHOS_SDK_NATIVE STREQUAL "")
        message(FATAL_ERROR "OHOS_SDK_NATIVE is required for the FFmpeg OHOS build.")
    endif()
    if(NOT EXISTS "${OHOS_SDK_NATIVE}/llvm/bin/clang"
       OR NOT EXISTS "${OHOS_SDK_NATIVE}/llvm/bin/clang++")
        message(FATAL_ERROR "The OHOS native LLVM toolchain was not found: ${OHOS_SDK_NATIVE}")
    endif()
    ludork_require_ohos_package_contract()
    find_program(LUDORK_GNU_MAKE_EXECUTABLE NAMES gmake make REQUIRED)
    ludork_use_static_ffmpeg_runtime()
    set(FFMPEG_CONFIGURE_COMMAND
        sh
        "${CMAKE_CURRENT_SOURCE_DIR}/build_ohos.sh"
        "${LUDORK_FFMPEG_SOURCE_DIR}"
        "${LUDORK_FFMPEG_BUILD_DIR}"
        "${LUDORK_FFMPEG_INSTALL_DIR}"
        "${LUDORK_GNU_MAKE_EXECUTABLE}"
        "${OHOS_SDK_NATIVE}"
        "${CMAKE_C_COMPILER_TARGET}")
elseif(ANDROID)
    ludork_require_android_package_contract()
    get_filename_component(
        LUDORK_ANDROID_TOOLCHAIN_BIN
        "${CMAKE_C_COMPILER}"
        DIRECTORY)
    get_filename_component(
        LUDORK_ANDROID_TOOLCHAIN_ROOT
        "${LUDORK_ANDROID_TOOLCHAIN_BIN}"
        DIRECTORY)
    if(NOT EXISTS "${CMAKE_C_COMPILER}"
       OR NOT EXISTS "${LUDORK_ANDROID_TOOLCHAIN_ROOT}/sysroot")
        message(FATAL_ERROR
            "The Android NDK LLVM toolchain was not found: "
            "${LUDORK_ANDROID_TOOLCHAIN_ROOT}")
    endif()
    if(CMAKE_HOST_WIN32)
        foreach(tool IN ITEMS LUDORK_ANDROID_SHELL LUDORK_GNU_MAKE_EXECUTABLE LUDORK_FFMPEG_HOST_CC)
            if(NOT EXISTS "${${tool}}")
                message(FATAL_ERROR "${tool} must name an installed host tool for the Android FFmpeg build.")
            endif()
        endforeach()
    else()
        set(LUDORK_ANDROID_SHELL sh)
        set(LUDORK_GNU_MAKE_EXECUTABLE "${CMAKE_MAKE_PROGRAM}")
    endif()
    ludork_use_static_ffmpeg_runtime()
    set(FFMPEG_CONFIGURE_COMMAND
        "${LUDORK_ANDROID_SHELL}"
        "${CMAKE_CURRENT_SOURCE_DIR}/build_android.sh"
        "${LUDORK_FFMPEG_SOURCE_DIR}"
        "${LUDORK_FFMPEG_BUILD_DIR}"
        "${LUDORK_FFMPEG_INSTALL_DIR}"
        "${LUDORK_GNU_MAKE_EXECUTABLE}"
        "${LUDORK_ANDROID_TOOLCHAIN_ROOT}"
        "${ANDROID_PLATFORM_LEVEL}"
        "${LUDORK_FFMPEG_HOST_CC}")
elseif(WIN32)
    set(FFMPEG_LIBRARY_TYPE SHARED)
    if(NOT LUDORK_GNU_MAKE_EXECUTABLE)
        find_program(LUDORK_GNU_MAKE_EXECUTABLE NAMES gnumake make)
    endif()
    if(NOT LUDORK_GNU_MAKE_EXECUTABLE)
        message(FATAL_ERROR "GNU Make was not found. Run tools/init.bat first.")
    endif()
    set(FFMPEG_AVUTIL_RUNTIME "${LUDORK_FFMPEG_INSTALL_DIR}/bin/avutil-${FFMPEG_AVUTIL_MAJOR}.dll")
    set(FFMPEG_AVCODEC_RUNTIME "${LUDORK_FFMPEG_INSTALL_DIR}/bin/avcodec-${FFMPEG_AVCODEC_MAJOR}.dll")
    set(FFMPEG_AVFORMAT_RUNTIME "${LUDORK_FFMPEG_INSTALL_DIR}/bin/avformat-${FFMPEG_AVFORMAT_MAJOR}.dll")
    set(FFMPEG_SWSCALE_RUNTIME "${LUDORK_FFMPEG_INSTALL_DIR}/bin/swscale-${FFMPEG_SWSCALE_MAJOR}.dll")
    set(FFMPEG_SWRESAMPLE_RUNTIME "${LUDORK_FFMPEG_INSTALL_DIR}/bin/swresample-${FFMPEG_SWRESAMPLE_MAJOR}.dll")
    if(MINGW)
        set(LUDORK_FFMPEG_WINDOWS_TOOLCHAIN mingw)
        set(LUDORK_FFMPEG_IMPORT_LIBRARY_DIRECTORY "${LUDORK_FFMPEG_INSTALL_DIR}/lib")
        set(LUDORK_FFMPEG_IMPORT_LIBRARY_PREFIX lib)
        set(LUDORK_FFMPEG_IMPORT_LIBRARY_SUFFIX .dll.a)
    elseif(MSVC)
        if(CMAKE_C_COMPILER_ID STREQUAL "Clang")
            set(LUDORK_FFMPEG_WINDOWS_TOOLCHAIN clang)
        else()
            set(LUDORK_FFMPEG_WINDOWS_TOOLCHAIN msvc)
        endif()
        set(LUDORK_FFMPEG_IMPORT_LIBRARY_DIRECTORY "${LUDORK_FFMPEG_INSTALL_DIR}/bin")
        set(LUDORK_FFMPEG_IMPORT_LIBRARY_PREFIX "")
        set(LUDORK_FFMPEG_IMPORT_LIBRARY_SUFFIX .lib)
    else()
        message(FATAL_ERROR "The Windows FFmpeg build requires MSVC, LLVM Clang or MinGW.")
    endif()
    set(FFMPEG_CONFIGURE_COMMAND
        cmd.exe /d /c "${CMAKE_CURRENT_SOURCE_DIR}/build_windows.bat"
        "${LUDORK_FFMPEG_SOURCE_DIR}"
        "${LUDORK_FFMPEG_BUILD_DIR}"
        "${LUDORK_FFMPEG_INSTALL_DIR}"
        "${LUDORK_GNU_MAKE_EXECUTABLE}"
        "${LUDORK_FFMPEG_WINDOWS_TOOLCHAIN}"
        "${CMAKE_C_COMPILER}")
elseif(APPLE)
    find_program(LUDORK_GNU_MAKE_EXECUTABLE NAMES gmake make REQUIRED)
    if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
        set(FFMPEG_APPLE_PLATFORM ios)
        set(FFMPEG_APPLE_DEPLOYMENT_TARGET "${CMAKE_OSX_DEPLOYMENT_TARGET}")
        ludork_use_static_ffmpeg_runtime()
    else()
        set(FFMPEG_APPLE_PLATFORM macos)
        set(FFMPEG_APPLE_DEPLOYMENT_TARGET "${CMAKE_OSX_DEPLOYMENT_TARGET}")
        set(FFMPEG_LIBRARY_TYPE SHARED)
        set(FFMPEG_AVUTIL_RUNTIME "${LUDORK_FFMPEG_INSTALL_DIR}/lib/libavutil.${FFMPEG_AVUTIL_MAJOR}.dylib")
        set(FFMPEG_AVCODEC_RUNTIME "${LUDORK_FFMPEG_INSTALL_DIR}/lib/libavcodec.${FFMPEG_AVCODEC_MAJOR}.dylib")
        set(FFMPEG_AVFORMAT_RUNTIME "${LUDORK_FFMPEG_INSTALL_DIR}/lib/libavformat.${FFMPEG_AVFORMAT_MAJOR}.dylib")
        set(FFMPEG_SWSCALE_RUNTIME "${LUDORK_FFMPEG_INSTALL_DIR}/lib/libswscale.${FFMPEG_SWSCALE_MAJOR}.dylib")
        set(FFMPEG_SWRESAMPLE_RUNTIME "${LUDORK_FFMPEG_INSTALL_DIR}/lib/libswresample.${FFMPEG_SWRESAMPLE_MAJOR}.dylib")
    endif()
    set(FFMPEG_CONFIGURE_COMMAND
        sh
        "${CMAKE_CURRENT_SOURCE_DIR}/build_apple.sh"
        "${LUDORK_FFMPEG_SOURCE_DIR}"
        "${LUDORK_FFMPEG_BUILD_DIR}"
        "${LUDORK_FFMPEG_INSTALL_DIR}"
        "${LUDORK_GNU_MAKE_EXECUTABLE}"
        "${FFMPEG_APPLE_PLATFORM}"
        "${FFMPEG_APPLE_DEPLOYMENT_TARGET}")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_program(LUDORK_GNU_MAKE_EXECUTABLE NAMES gmake make REQUIRED)
    set(FFMPEG_LIBRARY_TYPE SHARED)
    foreach(library IN ITEMS avutil avcodec avformat swscale swresample)
        string(TOUPPER "${library}" key)
        set(FFMPEG_${key}_RUNTIME "${LUDORK_FFMPEG_INSTALL_DIR}/lib/lib${library}.so.${FFMPEG_${key}_MAJOR}")
    endforeach()
    set(FFMPEG_CONFIGURE_COMMAND
        sh "${CMAKE_CURRENT_SOURCE_DIR}/build_linux.sh"
        "${LUDORK_FFMPEG_SOURCE_DIR}" "${LUDORK_FFMPEG_BUILD_DIR}"
        "${LUDORK_FFMPEG_INSTALL_DIR}" "${LUDORK_GNU_MAKE_EXECUTABLE}" "${CMAKE_C_COMPILER}")
else()
    message(FATAL_ERROR "The trimmed FFmpeg subproject does not support ${CMAKE_SYSTEM_NAME}.")
endif()

set(LUDORK_FFMPEG_RUNTIME_FILES
    "${FFMPEG_AVUTIL_RUNTIME}"
    "${FFMPEG_AVCODEC_RUNTIME}"
    "${FFMPEG_AVFORMAT_RUNTIME}"
    "${FFMPEG_SWSCALE_RUNTIME}"
    "${FFMPEG_SWRESAMPLE_RUNTIME}")
set(LUDORK_FFMPEG_BUILD_BYPRODUCTS ${LUDORK_FFMPEG_RUNTIME_FILES})
if(WIN32)
    foreach(ffmpeg_library IN ITEMS
        avutil avcodec avformat swscale swresample)
        list(APPEND LUDORK_FFMPEG_BUILD_BYPRODUCTS
            "${LUDORK_FFMPEG_IMPORT_LIBRARY_DIRECTORY}/${LUDORK_FFMPEG_IMPORT_LIBRARY_PREFIX}${ffmpeg_library}${LUDORK_FFMPEG_IMPORT_LIBRARY_SUFFIX}")
    endforeach()
endif()

ExternalProject_Add(LudorkFFmpegExternal
    SOURCE_DIR "${LUDORK_FFMPEG_SOURCE_DIR}"
    BINARY_DIR "${LUDORK_FFMPEG_PREFIX}"
    CONFIGURE_COMMAND ${FFMPEG_CONFIGURE_COMMAND}
    BUILD_COMMAND ""
    INSTALL_COMMAND ""
    UPDATE_COMMAND ""
    BUILD_BYPRODUCTS ${LUDORK_FFMPEG_BUILD_BYPRODUCTS})
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    ExternalProject_Add_Step(LudorkFFmpegExternal linux_build_inputs
        DEPENDEES patch DEPENDERS configure
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/build_linux.sh"
            "${LUDORK_FFMPEG_SOURCE_DIR}/configure" "${LUDORK_FFMPEG_SOURCE_DIR}/RELEASE")
elseif(EMSCRIPTEN)
    ExternalProject_Add_Step(LudorkFFmpegExternal web_build_inputs
        DEPENDEES patch DEPENDERS configure
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/build_web.sh"
            "${LUDORK_FFMPEG_SOURCE_DIR}/configure" "${LUDORK_FFMPEG_SOURCE_DIR}/RELEASE")
endif()

function(ludork_ffmpeg_import target library runtime)
    add_library(${target} ${FFMPEG_LIBRARY_TYPE} IMPORTED GLOBAL)
    set_target_properties(${target} PROPERTIES
        IMPORTED_LOCATION "${runtime}"
        INTERFACE_INCLUDE_DIRECTORIES "${LUDORK_FFMPEG_INSTALL_DIR}/include")
    if(WIN32)
        set_target_properties(${target} PROPERTIES
            IMPORTED_IMPLIB "${LUDORK_FFMPEG_IMPORT_LIBRARY_DIRECTORY}/${LUDORK_FFMPEG_IMPORT_LIBRARY_PREFIX}${library}${LUDORK_FFMPEG_IMPORT_LIBRARY_SUFFIX}")
    endif()
    add_dependencies(${target} LudorkFFmpegExternal)
endfunction()

ludork_ffmpeg_import(FFmpeg::avutil avutil "${FFMPEG_AVUTIL_RUNTIME}")
ludork_ffmpeg_import(FFmpeg::avcodec avcodec "${FFMPEG_AVCODEC_RUNTIME}")
ludork_ffmpeg_import(FFmpeg::avformat avformat "${FFMPEG_AVFORMAT_RUNTIME}")
ludork_ffmpeg_import(FFmpeg::swscale swscale "${FFMPEG_SWSCALE_RUNTIME}")
ludork_ffmpeg_import(FFmpeg::swresample swresample "${FFMPEG_SWRESAMPLE_RUNTIME}")

if(CMAKE_SYSTEM_NAME STREQUAL "OHOS" OR ANDROID OR EMSCRIPTEN)
    target_link_libraries(FFmpeg::avutil INTERFACE m)
    if(NOT EMSCRIPTEN)
        target_link_libraries(FFmpeg::avutil INTERFACE Threads::Threads)
    endif()
    if(ANDROID)
        target_link_libraries(FFmpeg::avutil INTERFACE atomic)
    endif()
    target_link_libraries(FFmpeg::avcodec INTERFACE FFmpeg::avutil)
    target_link_libraries(FFmpeg::avformat INTERFACE FFmpeg::avcodec FFmpeg::avutil)
    target_link_libraries(FFmpeg::swscale INTERFACE FFmpeg::avutil)
    target_link_libraries(FFmpeg::swresample INTERFACE FFmpeg::avutil)
endif()

set(LUDORK_FFMPEG_RUNTIME_FILES
    "${LUDORK_FFMPEG_RUNTIME_FILES}"
    PARENT_SCOPE)

function(ludork_copy_ffmpeg_runtime target)
    if(CMAKE_SYSTEM_NAME STREQUAL "iOS"
       OR CMAKE_SYSTEM_NAME STREQUAL "OHOS"
       OR ANDROID OR EMSCRIPTEN)
        return()
    endif()
    add_dependencies(${target} LudorkFFmpegExternal)
    foreach(runtime_file IN LISTS LUDORK_FFMPEG_RUNTIME_FILES)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${runtime_file}"
                "$<TARGET_FILE_DIR:${target}>")
    endforeach()
endfunction()

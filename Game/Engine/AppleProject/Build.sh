#!/bin/sh
set -eu

PATH="$PATH:/opt/homebrew/bin:/usr/local/bin:/Applications/CMake.app/Contents/bin"
export PATH
cmake=${LUDORK_CMAKE:-cmake}
if ! command -v "$cmake" >/dev/null; then
    echo "error: Install CMake 3.28 or later to build this Xcode project." >&2
    exit 1
fi

build="$TARGET_TEMP_DIR/Native"
runtime="$build/bin/$CONFIGURATION"
case "${WRAPPER_NAME:-}" in
    ?*.app) ;;
    *) echo "error: Expected an Xcode application wrapper name." >&2; exit 1 ;;
esac
wrapper="${TARGET_BUILD_DIR:?}/$WRAPPER_NAME"
if [ "$WRAPPER_NAME" != "${EXECUTABLE_PATH%%/*}" ] ||
    [ "$WRAPPER_NAME" != "${UNLOCALIZED_RESOURCES_FOLDER_PATH%%/*}" ] ||
    [ -L "$wrapper" ]; then
    echo "error: Invalid Xcode application output path: $wrapper" >&2
    exit 1
fi
executable="$TARGET_BUILD_DIR/$EXECUTABLE_PATH"
resources="$TARGET_BUILD_DIR/$UNLOCALIZED_RESOURCES_FOLDER_PATH"
mkdir -p "$build" "$(dirname "$executable")" "$resources"
unset CC CXX CPP LD CFLAGS CXXFLAGS CPPFLAGS LDFLAGS ARCHS

set -- -G "Unix Makefiles" -S "$SRCROOT" -B "$build" -C "$SRCROOT/Options.cmake" \
    -DLUDORK_XCODE_PROJECT=ON -DLUDORK_BUILD_PREVIEW_HOST=OFF -DLUDORK_OPTIMIZE_DEBUG=OFF \
    -DLUDORK_RUNTIME_OUTPUT_DIRECTORY="$build/bin" -DCMAKE_BUILD_TYPE="$CONFIGURATION" \
    -DCMAKE_OSX_SYSROOT="$SDKROOT" -DCMAKE_OSX_ARCHITECTURES=arm64
case "$PLATFORM_NAME" in
    iphoneos)
        icon=AppIcon.png
        set -- "$@" -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_DEPLOYMENT_TARGET="$IPHONEOS_DEPLOYMENT_TARGET" \
            -DLUASF_BUILD_SHARED_SFML=OFF
        ;;
    macosx)
        icon=AppIcon.icns
        set -- "$@" -DCMAKE_OSX_DEPLOYMENT_TARGET="$MACOSX_DEPLOYMENT_TARGET"
        ;;
    *) echo "error: Unsupported Apple platform $PLATFORM_NAME" >&2; exit 1 ;;
esac

for group in Assets Data Scripts; do
    if [ -d "$SRCROOT/Resources/Assets" ]; then
        if [ ! -d "$SRCROOT/Resources/$group" ] || [ -e "$SRCROOT/Resources/$group.ldpak" ]; then
            echo "error: Expected a loose Resources/$group directory. Export the Xcode project again." >&2
            exit 1
        fi
    elif [ ! -f "$SRCROOT/Resources/$group.ldpak" ] || [ -e "$SRCROOT/Resources/$group" ]; then
        echo "error: Expected Resources/$group.ldpak. Export the Xcode project again." >&2
        exit 1
    fi
done

if [ -n "${LUDORK_DIRECT_BUILD:-}" ]; then
    set -- "$@" -C "$LUDORK_DIRECT_BUILD/Dependencies.cmake"
    "$cmake" -E copy_if_different "$LUDORK_DIRECT_BUILD/LudorkGenerated/ServerConfig.hpp" \
        "$build/ServerConfig/LudorkGenerated/ServerConfig.hpp"
else
    "$cmake" -DOUTPUT="$build/ServerConfig/LudorkGenerated/ServerConfig.hpp" \
        -P "$SRCROOT/ServerConfig.cmake"
fi
"$cmake" "$@"
"$cmake" --build "$build" --target Main --parallel "$(sysctl -n hw.logicalcpu)"

cp -f "$runtime/Main" "$executable"
if [ "$CONFIGURATION" = Release ]; then
    xcrun strip -x "$executable"
fi
if [ "$PLATFORM_NAME" = macosx ]; then
    frameworks="$TARGET_BUILD_DIR/$FRAMEWORKS_FOLDER_PATH"
    mkdir -p "$frameworks"
    rsync -a --delete --include='*.so' --include='*.dylib' --exclude='*' "$runtime/" "$frameworks/"
fi

for group in Assets Data Scripts; do
    if [ -f "$SRCROOT/Resources/$group.ldpak" ]; then
        rm -rf "$resources/$group"
    else
        rm -f "$resources/$group.ldpak"
    fi
done
for source in "$SRCROOT/Resources"/*; do
    if [ -d "$source" ]; then
        rsync -a --delete "$source/" "$resources/$(basename "$source")/"
    else
        cp -f "$source" "$resources/"
    fi
done
if [ "$PLATFORM_NAME" = macosx ] && [ -d "$SRCROOT/Engine/ThirdParty/ffmpeg" ]; then
    mkdir -p "$resources/ThirdPartySource"
    rsync -a --delete "$SRCROOT/Engine/cmake/FFmpeg/" "$resources/ThirdPartySource/FFmpeg-Build/"
fi
cp -f "$SRCROOT/$icon" "$resources/$icon"

/usr/bin/xattr -drs com.apple.FinderInfo "$wrapper"
/usr/bin/xattr -drs com.apple.ResourceFork "$wrapper"
if [ "$PLATFORM_NAME" = macosx ]; then
    for library in "$frameworks"/*.dylib "$frameworks"/*.so; do
        if [ ! -f "$library" ] || [ -L "$library" ]; then
            continue
        fi
        if [ "$CONFIGURATION" = Release ]; then
            xcrun strip -x "$library"
        fi
        if [ "${CODE_SIGNING_ALLOWED:-YES}" != NO ]; then
            codesign --force --sign "${EXPANDED_CODE_SIGN_IDENTITY:--}" "$library"
        fi
    done
fi

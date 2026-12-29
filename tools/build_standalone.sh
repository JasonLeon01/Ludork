#!/usr/bin/env sh
set -eu

. "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)/common.sh"

USE_CURRENT_BUILD=0
if [ "${1:-}" = "--use-current-build" ]; then
    USE_CURRENT_BUILD=1
    shift
fi
if [ "$#" -ne 3 ]; then
    echo "Usage: tools/build_standalone.sh [--use-current-build] <cpp-folder> <standalone-folder> <Debug|Release>" >&2
    exit 1
fi

CPP_DIR=$(absolute_path "$1")
if [ ! -d "$CPP_DIR" ]; then
    echo "C++ project folder was not found: $CPP_DIR" >&2
    exit 1
fi
CPP_DIR=$(CDPATH= cd -P -- "$CPP_DIR" && pwd -P)
standalone_path=$(absolute_path "$2")
if [ -d "$standalone_path" ]; then
    STANDALONE_DIR=$(CDPATH= cd -P -- "$standalone_path" && pwd -P)
else
    standalone_parent=$(CDPATH= cd -P -- "$(dirname -- "$standalone_path")" && pwd -P)
    STANDALONE_DIR="$standalone_parent/$(basename -- "$standalone_path")"
fi
CONFIG=$3
if [ "$CONFIG" != "Debug" ] && [ "$CONFIG" != "Release" ]; then
    echo "Configuration must be Debug or Release." >&2
    exit 1
fi
if [ "$STANDALONE_DIR" = "/" ]; then
    echo "Standalone output must not be the filesystem root." >&2
    exit 1
fi
case "$CPP_DIR" in
    "$STANDALONE_DIR" | "$STANDALONE_DIR"/*)
        echo "Standalone output must not be the C++ project or one of its parent directories: $STANDALONE_DIR" >&2
        exit 1
        ;;
esac
TOOLCHAIN_DIRECTORY=$(resolve_toolchain_directory)
EDITOR_CACHE_DIRECTORY=$("$TOOLCHAIN_DIRECTORY/ludork-toolchain" pack content list editor-cache-directory --separator space)
RESOURCE_GROUPS=$("$TOOLCHAIN_DIRECTORY/ludork-toolchain" pack content list resource-groups --separator space)
RUNTIME_LEGAL_FILES=$("$TOOLCHAIN_DIRECTORY/ludork-toolchain" pack content list runtime-legal-files --separator space)
for protected_name in $RESOURCE_GROUPS Binaries "$EDITOR_CACHE_DIRECTORY" Cache bin build Licenses ThirdPartySource Engine Intermediate; do
    protected_source="$CPP_DIR/$protected_name"
    case "$STANDALONE_DIR" in
        "$protected_source" | "$protected_source"/*)
            echo "Standalone output overlaps C++ project inputs: $STANDALONE_DIR" >&2
            exit 1
            ;;
    esac
done

if [ "$USE_CURRENT_BUILD" -eq 1 ]; then
    if [ -f "$CPP_DIR/$EDITOR_CACHE_DIRECTORY/NativeBuild-$CONFIG.pending.json" ]; then
        echo "The native build is incomplete. Rebuild before creating a Standalone project." >&2
        exit 1
    fi
    if [ "$CONFIG" = Release ] && [ -f "$CPP_DIR/build/CMakeCache.txt" ] &&
        ! grep -Eiq '^LUDORK_BUILD_STANDALONE:BOOL=(ON|TRUE|YES|Y|1)$' "$CPP_DIR/build/CMakeCache.txt"; then
        echo "Build the editable runtime with native-build --standalone before reusing Release output." >&2
        exit 1
    fi
    if [ "$CONFIG" = Release ] && [ -f "$CPP_DIR/$EDITOR_CACHE_DIRECTORY/NativeBuild-Release.json" ] &&
        ! "$TOOLCHAIN_DIRECTORY/ludork-toolchain" build native-build-state check "$CPP_DIR" Release --standalone --require-current >/dev/null; then
        echo "The editable Release runtime is out of date. Rebuild with native-build --standalone." >&2
        exit 1
    fi
    for module in LudorkEditorBridge.so LudorkLiveDebug.so; do
        if [ ! -s "$CPP_DIR/bin/$CONFIG/$module" ]; then
            echo "The Standalone runtime is missing $module." >&2
            exit 1
        fi
    done
    "$TOOLCHAIN_DIRECTORY/ludork-toolchain" assets ui-assets validate "$CPP_DIR"
else
    "$TOOLCHAIN_DIRECTORY/ludork-toolchain" build native-build "$CPP_DIR" "$CONFIG" --standalone --tools-directory "$TOOLS_DIR"
fi

for resource in $RESOURCE_GROUPS; do
    if [ ! -d "$CPP_DIR/$resource" ]; then
        echo "$resource folder was not found: $CPP_DIR/$resource" >&2
        exit 1
    fi
done
if [ "${LUDORK_VALIDATE_LDPAK_SOURCE:-0}" = "1" ]; then
    "$TOOLCHAIN_DIRECTORY/ludork-toolchain" assets validate-ldpak-source "$CPP_DIR"
fi

mkdir -p "$STANDALONE_DIR"
rm -rf \
    "$STANDALONE_DIR/Assets" \
    "$STANDALONE_DIR/Data" \
    "$STANDALONE_DIR/Scripts"
rm -f \
    "$STANDALONE_DIR/Assets.ldpak" \
    "$STANDALONE_DIR/Data.ldpak" \
    "$STANDALONE_DIR/Scripts.ldpak"
rsync -a --delete --exclude '.DS_Store' "$CPP_DIR/Assets/" "$STANDALONE_DIR/Assets/"
rsync -a --delete --exclude '.DS_Store' --exclude '*.anim.json' "$CPP_DIR/Data/" "$STANDALONE_DIR/Data/"
rsync -a --delete --exclude '.DS_Store' "$CPP_DIR/Scripts/" "$STANDALONE_DIR/Scripts/"
rm -rf "$STANDALONE_DIR/Binaries"
mkdir -p "$STANDALONE_DIR/Binaries"
rsync -a \
    --delete \
    --exclude '.DS_Store' \
    --exclude '*.pdb' \
    "$CPP_DIR/bin/$CONFIG/" "$STANDALONE_DIR/Binaries/"
if [ ! -f "$STANDALONE_DIR/Binaries/Main" ]; then
    echo "Standalone output is missing Binaries/Main." >&2
    exit 1
fi
mv -f "$STANDALONE_DIR/Binaries/Main" "$STANDALONE_DIR/Main"
if [ "$(uname -s)" = "Darwin" ]; then
    if ! command -v install_name_tool >/dev/null 2>&1; then
        echo "install_name_tool was not found." >&2
        exit 1
    fi
    if ! command -v codesign >/dev/null 2>&1; then
        echo "codesign was not found." >&2
        exit 1
    fi
    if otool -l "$STANDALONE_DIR/Main" \
        | grep -Fq 'path @loader_path/../Frameworks '; then
        install_name_tool \
            -delete_rpath '@loader_path/../Frameworks' \
            "$STANDALONE_DIR/Main"
    fi
    if otool -l "$STANDALONE_DIR/Main" \
        | grep -Fq 'path @loader_path '; then
        install_name_tool \
            -delete_rpath '@loader_path' \
            "$STANDALONE_DIR/Main"
    fi
    if ! otool -l "$STANDALONE_DIR/Main" \
        | grep -Fq 'path @loader_path/Binaries '; then
        install_name_tool \
            -add_rpath '@loader_path/Binaries' \
            "$STANDALONE_DIR/Main"
    fi
    codesign --force --sign - "$STANDALONE_DIR/Main"
    codesign --verify --strict "$STANDALONE_DIR/Main"
fi
if [ -d "$CPP_DIR/Licenses" ]; then
    rsync -a --delete --exclude '.DS_Store' "$CPP_DIR/Licenses/" "$STANDALONE_DIR/Licenses/"
fi
if [ -d "$CPP_DIR/ThirdPartySource" ]; then
    rsync -a --delete --exclude '.DS_Store' "$CPP_DIR/ThirdPartySource/" "$STANDALONE_DIR/ThirdPartySource/"
    if [ -d "$CPP_DIR/Engine/cmake/FFmpeg" ]; then
        rsync -a --delete --exclude '.DS_Store' "$CPP_DIR/Engine/cmake/FFmpeg/" "$STANDALONE_DIR/ThirdPartySource/FFmpeg-Build/"
    fi
fi
for legal_name in $RUNTIME_LEGAL_FILES; do
    if [ -f "$CPP_DIR/$legal_name" ]; then
        cp "$CPP_DIR/$legal_name" "$STANDALONE_DIR/$legal_name"
    fi
done

rm -rf "$STANDALONE_DIR/$EDITOR_CACHE_DIRECTORY"
"$TOOLCHAIN_DIRECTORY/ludork-toolchain" build preview copy "$CPP_DIR" "$STANDALONE_DIR"
rm -rf "$STANDALONE_DIR/Cache"

unexpected_runtime=$(find "$STANDALONE_DIR" \
    -maxdepth 1 \
    \( -type f -o -type l \) \
    \( -name '*.dll' -o -name '*.so' -o -name '*.so.*' -o -name '*.dylib' \) \
    -print \
    -quit)
if [ -n "$unexpected_runtime" ]; then
    echo "Runtime library exists outside Binaries: $unexpected_runtime" >&2
    exit 1
fi
runtime_library=$(find "$STANDALONE_DIR/Binaries" \
    -maxdepth 1 \
    \( -type f -o -type l \) \
    \( -name '*.so' -o -name '*.so.*' -o -name '*.dylib' \) \
    -print \
    -quit)
if [ -z "$runtime_library" ]; then
    echo "Standalone output contains no runtime libraries in Binaries." >&2
    exit 1
fi

if [ ! -f "$STANDALONE_DIR/Main" ]; then
    echo "Standalone output is missing Main." >&2
    exit 1
fi
chmod +x "$STANDALONE_DIR/Main"

echo "Standalone build complete: $STANDALONE_DIR"

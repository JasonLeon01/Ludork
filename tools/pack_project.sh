#!/usr/bin/env sh
set -eu

. "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)/common.sh"
USE_LUAC=0
ENCRYPT_SHADERS=0
ENCRYPT_DATA=0
ENCRYPT_SAVES=0
USE_LDPAK=0
CHECK_ONLY=0
PACKAGE_VERSION=
PACKAGE_CHANNEL=
USAGE="Usage: tools/pack_project.sh [--version X.Y.Z] [--dev|--release] [--compile-lua] [--encrypt-shaders] [--encrypt-data] [--encrypt-saves] [--use-ldpak] [--check] [--signing-identity NAME] [--certificate PATH.p12] [--entitlements PATH.plist] [--notarize] [--notary-apple-id EMAIL] [--notary-team-id TEAMID] [--notary-key PATH.p8] [--notary-key-id ID] [--notary-key-issuer UUID] [--ignore-environment] <project-folder> [dist-folder]"
TEMPORARY_DIR=$(mktemp -d "${TMPDIR:-/tmp}/ludork-pack.XXXXXX")

cleanup_temporary() {
    if [ -n "${TOOLCHAIN_DIRECTORY:-}" ] && [ -n "${PROJECT_DIR:-}" ]; then
        "$TOOLCHAIN_DIRECTORY/ludork-toolchain" pack server-config cleanup "$PROJECT_DIR"
    fi
    rm -rf "$TEMPORARY_DIR"
}

trap cleanup_temporary EXIT HUP INT TERM

SIGNING_ARGUMENT_FILE="$TEMPORARY_DIR/macos-signing-arguments"
: > "$SIGNING_ARGUMENT_FILE"
while [ "$#" -gt 0 ]; do
    case "$1" in
        --version)
            if [ "$#" -lt 2 ] || [ -z "$2" ]; then
                echo "--version requires a three-part version." >&2
                exit 1
            fi
            PACKAGE_VERSION=$2
            shift 2
            ;;
        --dev|--release)
            if [ -n "$PACKAGE_CHANNEL" ] && [ "$PACKAGE_CHANNEL" != "$1" ]; then
                echo "--dev and --release are mutually exclusive." >&2
                exit 1
            fi
            PACKAGE_CHANNEL=$1
            shift
            ;;
        --compile-lua)
            USE_LUAC=1
            shift
            ;;
        --encrypt-shaders)
            ENCRYPT_SHADERS=1
            shift
            ;;
        --encrypt-data)
            ENCRYPT_DATA=1
            shift
            ;;
        --encrypt-saves)
            ENCRYPT_SAVES=1
            shift
            ;;
        --use-ldpak)
            USE_LDPAK=1
            shift
            ;;
        --check)
            CHECK_ONLY=1
            shift
            ;;
        --signing-identity|--certificate|--entitlements|--notary-apple-id|--notary-team-id|--notary-key|--notary-key-id|--notary-key-issuer)
            if [ "$#" -lt 2 ] || [ -z "$2" ]; then
                echo "$1 requires a value." >&2
                exit 1
            fi
            printf '%s\n%s\n' "$1" "$2" >> "$SIGNING_ARGUMENT_FILE"
            shift 2
            ;;
        --notarize)
            printf '%s\n' "$1" >> "$SIGNING_ARGUMENT_FILE"
            shift
            ;;
        --ignore-environment)
            printf '%s\n' "$1" >> "$SIGNING_ARGUMENT_FILE"
            shift
            ;;
        --*)
            echo "Unknown option: $1" >&2
            exit 1
            ;;
        *)
            break
            ;;
    esac
done
if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
    echo "$USAGE" >&2
    exit 1
fi

require_macos_arm64
TOOLCHAIN_DIRECTORY=$(resolve_toolchain_directory)
PROJECT_DIR=$(absolute_path "$1")
DEFAULT_DIST="$PROJECT_DIR/dist"
DIST_DIR=$(absolute_path "${2:-$DEFAULT_DIST}")
PROJECT_FILE="$PROJECT_DIR/Main.proj"
if [ ! -f "$PROJECT_FILE" ]; then
    echo "Main.proj was not found: $PROJECT_FILE" >&2
    exit 1
fi

PACKAGE_METADATA="$TEMPORARY_DIR/package-metadata.json"
set -- "$PROJECT_DIR" "$PACKAGE_METADATA"
if [ -n "$PACKAGE_VERSION" ]; then
    set -- "$@" --version "$PACKAGE_VERSION"
fi
if [ -n "$PACKAGE_CHANNEL" ]; then
    set -- "$@" "$PACKAGE_CHANNEL"
fi
"$TOOLCHAIN_DIRECTORY/ludork-toolchain" pack metadata resolve "$@"
PACKAGE_NAME=$("$TOOLCHAIN_DIRECTORY/ludork-toolchain" pack metadata package-name --metadata "$PACKAGE_METADATA")
APP_PATH="$DIST_DIR/$PACKAGE_NAME.app"
PROJECT_MODE=$("$TOOLCHAIN_DIRECTORY/ludork-toolchain" build project-runtime-mode "$PROJECT_FILE")

set --
if [ "$USE_LUAC" -eq 1 ]; then
    set -- "$@" --compile-lua
fi
if [ "$ENCRYPT_SHADERS" -eq 1 ]; then
    set -- "$@" --encrypt-shaders
fi
if [ "$ENCRYPT_DATA" -eq 1 ]; then
    set -- "$@" --encrypt-data
fi
if [ "$USE_LDPAK" -eq 1 ]; then
    set -- "$@" --use-ldpak
fi

if [ "$PROJECT_MODE" != "standalone" ]; then
    if [ "$ENCRYPT_SAVES" -eq 1 ]; then
        set -- "$@" --encrypt-saves
    fi
    if [ "$CHECK_ONLY" -eq 1 ]; then
        set -- "$@" --check
    fi
    while IFS= read -r signing_argument; do
        set -- "$@" "$signing_argument"
    done < "$SIGNING_ARGUMENT_FILE"
    "$TOOLCHAIN_DIRECTORY/ludork-toolchain" pack macos-pack "$@" --metadata "$PACKAGE_METADATA" "$PROJECT_DIR" "$DIST_DIR"
    exit 0
fi

if [ "$ENCRYPT_SAVES" -eq 1 ]; then
    echo "The --encrypt-saves packaging option requires a C++ Source project. Standalone projects can set SAVE_AS_LDC = true globally before all require calls in Scripts/Entry.lua." >&2
    exit 1
fi
if [ "$USE_LDPAK" -eq 1 ]; then
    "$TOOLCHAIN_DIRECTORY/ludork-toolchain" assets validate-ldpak-source "$PROJECT_DIR"
fi
if [ "$CHECK_ONLY" -eq 1 ]; then
    set --
    while IFS= read -r signing_argument; do
        set -- "$@" "$signing_argument"
    done < "$SIGNING_ARGUMENT_FILE"
    "$TOOLCHAIN_DIRECTORY/ludork-toolchain" pack macos-sign "$@" --check "$APP_PATH"
    echo "Packaging prerequisites and signing material are ready."
    exit 0
fi
"$TOOLCHAIN_DIRECTORY/ludork-toolchain" pack content validate-exports "$PROJECT_DIR"
mkdir -p "$DIST_DIR"
"$TOOLCHAIN_DIRECTORY/ludork-toolchain" pack macos-bundle \
    "$PROJECT_DIR" "$PROJECT_DIR" "$APP_PATH" --metadata "$PACKAGE_METADATA"
UI_REGISTRY=$("$TOOLCHAIN_DIRECTORY/ludork-toolchain" build preview registry "$PROJECT_DIR")
"$TOOLCHAIN_DIRECTORY/ludork-toolchain" pack finalize-package "$@" --registry "$UI_REGISTRY" \
    "$APP_PATH/Contents/Resources"
plutil -lint "$APP_PATH/Contents/Info.plist"
set --
while IFS= read -r signing_argument; do
    set -- "$@" "$signing_argument"
done < "$SIGNING_ARGUMENT_FILE"
"$TOOLCHAIN_DIRECTORY/ludork-toolchain" pack macos-sign "$@" "$APP_PATH"
echo "Pack complete: $APP_PATH"


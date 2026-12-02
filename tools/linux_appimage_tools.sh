#!/bin/sh
set -eu

cache=${XDG_CACHE_HOME:-"$HOME/.cache"}/ludork/linux-pack
tool="$cache/appimagetool-1.9.1-x86_64.AppImage"
tool_url=https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage
tool_sha=ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0
runtime="$cache/runtime-20251108-x86_64"
runtime_url=https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64
runtime_sha=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d
runtime_license="$cache/runtime-20251108-LICENSE.txt"
runtime_license_url=https://raw.githubusercontent.com/AppImage/type2-runtime/20251108/LICENSE
runtime_license_sha=aa154fc9070614bbe7921f89db11efd1dba7a1f3a41685958110e2230f9c0ca1
cmake_name=cmake-3.31.10-linux-x86_64
cmake_archive="$cache/$cmake_name.tar.gz"
cmake_url="https://github.com/Kitware/CMake/releases/download/v3.31.10/$cmake_name.tar.gz"
cmake_sha=3cb3dd247b6a1de2d0f4b20c6fd4326c9024e894cebc9dc8699758887e566ca7
cached_cmake="$cache/$cmake_name/bin/cmake"
cmake_executable_sha=d3e82424070c90e5b6ef84dd0c018ff2c32fab698c98f6407958496badf60fff

missing_commands() {
    package=$1
    shift
    for command_name do
        if ! command -v "$command_name" >/dev/null 2>&1; then
            printf '%s\n' "$package"
            return
        fi
    done
}

missing() {
    missing_commands build-essential cc c++
    if [ "$1" = ffmpeg ]; then
        missing_commands make make
    fi
    missing_commands ninja-build ninja
    missing_commands bash bash
    missing_commands git git
    missing_commands rsync rsync
    missing_commands util-linux flock setsid
    missing_commands procps pkill
    missing_commands binutils readelf strip
    missing_commands desktop-file-utils desktop-file-validate
    missing_commands coreutils sha256sum mktemp chmod sort
    missing_commands tar tar
    missing_commands gzip gzip
    # WSL can find a Windows pkg-config script that the Linux shell cannot run.
    if ! pkg-config --version >/dev/null 2>&1; then
        printf '%s\n' pkg-config
    fi
    missing_commands diffutils cmp
    for pair in x11:libx11-dev xrandr:libxrandr-dev xcursor:libxcursor-dev xi:libxi-dev \
                libudev:libudev-dev gl:libgl-dev opengl:libopengl-dev; do
        if ! pkg-config --exists "${pair%:*}" 2>/dev/null; then
            printf '%s\n' "${pair#*:}"
        fi
    done
}

verified() {
    [ -f "$1" ] && [ "$(sha256sum < "$1")" = "$2  -" ]
}

system_cmake() {
    command -v cmake >/dev/null 2>&1 || return 1
    version=$(cmake --version | awk 'NR == 1 {print $3}')
    [ -n "$version" ] && [ "$(printf '%s\n' 3.28 "$version" | sort -V | head -n 1)" = 3.28 ]
}

fetch() {
    destination=$1
    url=$2
    sha=$3
    if verified "$destination" "$sha"; then
        return
    fi
    printf 'Downloading %s\n' "$url" >&2
    "$curl" --fail --show-error --silent --location --retry 3 --connect-timeout 15 --max-time 300 \
        "$url" > "$temporary/download"
    if ! verified "$temporary/download" "$sha"; then
        printf 'SHA-256 mismatch for %s\n' "$url" >&2
        exit 1
    fi
    mv -f "$temporary/download" "$destination"
}

check_file() {
    if ! verified "$1" "$2"; then
        printf 'Required tool is missing or its SHA-256 differs: %s. Run Linux packaging to prepare it.\n' "$1" >&2
        exit 1
    fi
}

case "$1" in
    missing)
        missing "${2:-plain}"
        ;;
    has-apt)
        [ -r /etc/os-release ] || exit 1
        command -v apt-get >/dev/null 2>&1 || exit 1
        . /etc/os-release
        case "${ID:-}" in
            debian|ubuntu) ;;
            *) exit 1 ;;
        esac
        ;;
    fetch)
        curl=$2
        mkdir -p "$cache"
        exec 9>"$cache/tools.lock"
        flock 9
        temporary=$(mktemp -d "$cache/.download.XXXXXXXX")
        trap 'rm -rf -- "$temporary"' EXIT
        trap 'exit 130' HUP INT TERM
        fetch "$tool" "$tool_url" "$tool_sha"
        chmod 700 "$tool"
        fetch "$runtime" "$runtime_url" "$runtime_sha"
        fetch "$runtime_license" "$runtime_license_url" "$runtime_license_sha"
        if ! system_cmake; then
            fetch "$cmake_archive" "$cmake_url" "$cmake_sha"
            if [ ! -x "$cached_cmake" ] || ! verified "$cached_cmake" "$cmake_executable_sha"; then
                tar -xzf "$cmake_archive" -C "$temporary" --no-same-owner
                if [ -e "$cache/$cmake_name" ]; then
                    mv -T -- "$cache/$cmake_name" "$temporary/previous"
                fi
                mv "$temporary/$cmake_name" "$cache/$cmake_name"
            fi
        fi
        ;;
    check)
        check_file "$tool" "$tool_sha"
        check_file "$runtime" "$runtime_sha"
        check_file "$runtime_license" "$runtime_license_sha"
        if system_cmake; then
            command -v cmake
        else
            check_file "$cmake_archive" "$cmake_sha"
            if [ ! -x "$cached_cmake" ] || ! verified "$cached_cmake" "$cmake_executable_sha"; then
                printf 'CMake 3.28 or later is required. Run Linux packaging to prepare it.\n' >&2
                exit 1
            fi
            printf '%s\n' "$cached_cmake"
        fi
        ;;
    pack)
        check_file "$tool" "$tool_sha"
        check_file "$runtime" "$runtime_sha"
        check_file "$runtime_license" "$runtime_license_sha"
        install -D -m 644 "$runtime_license" "$2/usr/game/Licenses/AppImage/type2-runtime-LICENSE.txt"
        ARCH=x86_64 exec "$tool" --appimage-extract-and-run --runtime-file "$runtime" "$2" "$3"
        ;;
    *)
        printf 'Unknown Linux packaging tool operation: %s\n' "$1" >&2
        exit 1
        ;;
esac

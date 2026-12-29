#!/usr/bin/env bash
set -eu

project=$1
project_id=$2
tools=$3
export LUDORK_WINDOWS_TOOLCHAIN=$4
registry=$5
resources=$6
appdir=$7
encrypt_saves=$8
display_name=$9
icon=${10}
cmake=${11}
shift 11
export PATH="${cmake%/*}:$PATH"

cache="${XDG_CACHE_HOME:-$HOME/.cache}/ludork/linux-pack/$project_id"
mkdir -p -- "$cache"
exec 9>"$cache/build.lock"
flock -n 9 || { echo "A Linux build is already running for this project." >&2; exit 1; }

src="$cache/source"
wrappers="$cache/host-tools"
mkdir -p -- "$src" "$wrappers"
printf '%s\n' "Synchronizing Linux build inputs..."
rsync -rlt --delete --safe-links \
    --exclude='/.vs/' --exclude='/.idea/' --exclude='/.git/' --exclude='/build/' \
    --exclude='/build-web/' --exclude='/Intermediate/' --exclude='/bin/' --exclude='/dist/' \
    --exclude='/Binaries/' --exclude='/EditorCache/' --exclude='/Cache/' --exclude='/Save/' \
    --exclude='/Log/' --exclude='/Server' --exclude='/ThirdPartySource/' \
    --exclude='/Engine/ThirdParty/SFML/test/' \
    "$project/" "$src/"
if [[ -f "$src/Engine/cmake/FFmpeg/build_linux.sh" ]]; then
    chmod 755 "$src/Engine/cmake/FFmpeg/build_linux.sh"
fi
if [[ -d "$src/Engine/ThirdParty/ffmpeg/ffbuild" ]]; then
    # Windows template extraction can drop the mode bits on scripts invoked by Make.
    find "$src/Engine/ThirdParty/ffmpeg/ffbuild" -maxdepth 1 -type f -name '*.sh' -exec chmod a+x {} +
fi

# Windows generators perform many small header lookups. Give them local inputs
# from the same snapshot used by the Linux compiler.
export LUDORK_GUEST_SOURCE="$src"
export LUDORK_HOST_INPUTS="${resources%/*}/host-inputs"
mkdir -p -- "$LUDORK_HOST_INPUTS"
(
    cd "$src"
    host_inputs=(
        Application
        Engine/Source
        Engine/Runtime
        Engine/Standard
        Engine/ThirdParty/LuaSF/include
        Scripts
    )
    for optional in Engine/EditorBridge Engine/LiveDebug; do
        if [[ -d "$optional" ]]; then
            host_inputs+=("$optional")
        fi
    done
    rsync -rltR "${host_inputs[@]}" "$LUDORK_HOST_INPUTS/"
)

# Include the host tool identity in the generators' CMake input dependencies.
rm -f -- "$wrappers"/ludork-assets "$wrappers"/ludork-codegen "$wrappers"/ludork-check "$wrappers"/ludork-pack
wrapper="$wrappers/ludork-toolchain"
cmp -s "$tools/linux_host_tool.sh" "$wrapper" || install -m 755 "$tools/linux_host_tool.sh" "$wrapper"
stamp="$LUDORK_WINDOWS_TOOLCHAIN/source.sha256"
cmp -s "$stamp" "$wrappers/source.sha256" || cp "$stamp" "$wrappers/source.sha256"

configure_args=()
while (( $# )); do
    name=$1
    source_directory=$2
    shift 2
    cached="$cache/deps/$name"
    mkdir -p -- "$cached"
    rsync -rlt --delete --safe-links --exclude='/.git/' "$source_directory/" "$cached/"
    configure_args+=("-DFETCHCONTENT_SOURCE_DIR_$name=$cached")
done

cleanup_server_config() {
    if [[ -d "$src/Intermediate" ]]; then
        find "$src/Intermediate" -path '*/ServerConfig/Release/LudorkGenerated/ServerConfig.hpp' -type f -delete
    fi
}
trap cleanup_server_config EXIT
bash "$tools/linux_appimage_build.sh" "$src" "$cache/build" "$wrappers" "$registry" \
    "$resources" "$appdir" "$encrypt_saves" "$display_name" "$icon" "${configure_args[@]}"

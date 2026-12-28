#!/usr/bin/env sh
set -eu

if [ "$#" -lt 9 ]; then
    echo "Expected project, build, toolchain, registry, resources, AppDir, save encryption, display name and icon." >&2
    exit 2
fi
project=$1
build=$2
toolchain=$3
registry=$4
resources=$5
app_dir=$6
encrypt_saves=$7
display_name=$8
icon=$9
shift 9

cmake -S "$project" -B "$build" -G Ninja \
    -U 'FETCHCONTENT_SOURCE_DIR_*' \
    -DCMAKE_BUILD_TYPE=Release \
    -DSFML_USE_SYSTEM_DEPS=OFF \
    -DLUDORK_TOOLCHAIN_DIRECTORY="$toolchain" \
    -DLUDORK_BUILD_PREVIEW_HOST=OFF \
    -DLUDORK_BUILD_STANDALONE=OFF \
    -DLUDORK_UI_REGISTRY_PATH="$registry" \
    -DLUDORK_RUNTIME_OUTPUT_DIRECTORY="$build/bin" \
    -DLUDORK_SAVE_AS_LDC="$encrypt_saves" "$@"
cmake --build "$build" --config Release --target Main --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-$(nproc)}"

rm -rf -- "$app_dir"
mkdir -p -- "$app_dir"
cmake --install "$build" --config Release --prefix "$app_dir" --component LudorkLinuxPlayer --strip
game="$app_dir/usr/game"
cp -R "$resources/." "$game/"
ffmpeg_build="$game/ThirdPartySource/FFmpeg-Build/build_linux.sh"
if [ -f "$ffmpeg_build" ]; then
    chmod 755 "$ffmpeg_build"
fi
while IFS= read -r library; do
    real_library=$(readlink -f "$library")
    if command -v dpkg-query >/dev/null 2>&1; then
        package=$(dpkg-query -S "$library" "$real_library" "${library#/usr}" "${real_library#/usr}" \
            2>/dev/null | sed -n '1s/:.*//p')
        notice="/usr/share/doc/$package/copyright"
        if [ -n "$package" ] && [ -f "$notice" ]; then
            install -D -m 644 "$notice" "$game/Licenses/Linux/$package/copyright"
            for text in /usr/share/common-licenses/*; do
                if [ -f "$text" ] && grep -Fqw -- "$text" "$notice"; then
                    install -D -m 644 "$text" "$game/Licenses/Linux/common-licenses/${text##*/}"
                fi
            done
        fi
    else
        package=
        license_files=
        if command -v rpm >/dev/null 2>&1; then
            package=$(rpm -qf --queryformat '%{NAME}' "$real_library") || package=
            if [ -n "$package" ]; then license_files=$(rpm -ql "$package"); fi
        elif command -v pacman >/dev/null 2>&1; then
            package=$(pacman -Qoq "$real_library") || package=
            if [ -n "$package" ]; then license_files=$(pacman -Qlq "$package"); fi
        fi
        if [ -n "$package" ] && [ -d "/usr/share/licenses/$package" ]; then
            mkdir -p "$game/Licenses/Linux/$package"
            cp -RL "/usr/share/licenses/$package/." "$game/Licenses/Linux/$package/"
        else
            printf '%s\n' "$license_files" | while IFS= read -r notice; do
                case "$notice" in
                    /usr/share/licenses/*)
                        if [ -f "$notice" ]; then
                            install -D -m 644 "$notice" "$game/Licenses/Linux/${notice#/usr/share/licenses/}"
                        fi
                        ;;
                esac
            done
        fi
    fi
done < "$build/linux-player-system-libraries.txt"
install -m 644 "$icon" "$app_dir/ludork-game.png"
ln -s ludork-game.png "$app_dir/.DirIcon"

cat > "$app_dir/AppRun" <<'APP_RUN'
#!/bin/sh
set -eu
game=$(dirname "$(readlink -f "$0")")/usr/game
cd "$game"
export LD_LIBRARY_PATH="$game/Binaries${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec "$game/Main" "$@"
APP_RUN
chmod 755 "$app_dir/AppRun"
desktop_name=$(printf '%s' "$display_name" | sed 's/\\/\\\\/g')
cat > "$app_dir/ludork-game.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=$desktop_name
Exec=AppRun
Icon=ludork-game
Categories=Game;
Terminal=false
DESKTOP

for executable in "$game/Main" "$game/Binaries/"*.so*; do
    case "${executable##*/}" in
        LudorkEditorBridge.*|libLudorkEditorBridge.*|LudorkLiveDebug.*|libLudorkLiveDebug.*|*PreviewHostRuntime.*)
            printf 'Editor module found in Linux player: %s\n' "$executable" >&2
            exit 1
            ;;
    esac
    [ ! -L "$executable" ] || continue
    dependencies=$(LC_ALL=C LD_LIBRARY_PATH="$game/Binaries" ldd "$executable")
    case "$dependencies" in
        *" => not found"*)
            printf 'Unresolved runtime dependencies in %s:\n%s\n' "$executable" "$dependencies" >&2
            exit 1
            ;;
    esac
done

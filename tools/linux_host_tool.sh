#!/usr/bin/env bash
set -eu

# CMake runs these host-side generators against the Linux working copy.
role=${1:-}
command=${2:-}
host_path() {
    local path=$1
    case "$role:$command:$path" in
        check:impl-boundary-check:"$LUDORK_GUEST_SOURCE")
            path=$LUDORK_HOST_INPUTS ;;
        codegen:core-bindgen*:"$LUDORK_GUEST_SOURCE"/Engine/*)
            local snapshot="$LUDORK_HOST_INPUTS${path#"$LUDORK_GUEST_SOURCE"}"
            if [[ -e "$snapshot" ]]; then path=$snapshot; fi ;;
    esac
    wslpath -w "$path"
}
args=()
for argument do
    case "$argument" in
        /*) argument=$(host_path "$argument") ;;
        *=/*) argument="${argument%%=*}=$(host_path "${argument#*=}")" ;;
    esac
    args+=("$argument")
done
exec "$LUDORK_WINDOWS_TOOLCHAIN/ludork-toolchain.exe" "${args[@]}"

#!/usr/bin/env sh
set -eu

source_dir=$1
build_dir=$2
install_dir=$3
make=$4
compiler=$5

mkdir -p "$build_dir" "$install_dir"
cd "$build_dir"
# Use relative paths in the generated Makefile so project names can contain spaces.
ln -sfn "$source_dir" src
sh src/configure \
    --prefix=../install --cc="$compiler" \
    --enable-shared --disable-static --enable-pic \
    --disable-gpl --disable-version3 --disable-nonfree \
    --disable-everything --disable-autodetect --disable-programs --disable-doc \
    --disable-network --disable-avdevice --disable-avfilter --disable-hwaccels \
    --disable-x86asm --disable-runtime-cpudetect --disable-debug --enable-small \
    --enable-protocol=file --enable-demuxer=mov --enable-decoder=h264,aac \
    --enable-parser=h264,aac --enable-swscale --enable-swresample
# FFmpeg expands its shared-library link rule twice before invoking the shell.
"$make" --always-make -j "${CMAKE_BUILD_PARALLEL_LEVEL:-$(nproc)}" \
    "LDSOFLAGS=-Wl,-rpath,'\$\$\$\$ORIGIN'" install

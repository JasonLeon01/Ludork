#!/usr/bin/env sh
set -eu

SOURCE_DIR=$1
BUILD_DIR=$2
INSTALL_DIR=$3
GNU_MAKE=$4
TOOLCHAIN_ROOT=$5
API=$6
HOST_CC=${7:-}
MAKE_SHELL=

TARGET=aarch64-linux-android
if [ -n "$HOST_CC" ]; then
    SOURCE_DIR=$(cygpath -u "$SOURCE_DIR")
    BUILD_DIR=$(cygpath -u "$BUILD_DIR")
    INSTALL_DIR=$(cygpath -u "$INSTALL_DIR")
    GNU_MAKE=$(cygpath -u "$GNU_MAKE")
    TOOLCHAIN_ROOT=$(cygpath -u "$TOOLCHAIN_ROOT")
    HOST_CC=$(cygpath -u "$HOST_CC")
fi

TOOLCHAIN_BIN="$TOOLCHAIN_ROOT/bin"
SYSROOT="$TOOLCHAIN_ROOT/sysroot"
for tool in clang clang++ llvm-ar llvm-ranlib llvm-nm llvm-strip; do
    if [ ! -x "$TOOLCHAIN_BIN/$tool" ]; then
        echo "Android NDK tool was not found: $TOOLCHAIN_BIN/$tool" >&2
        exit 1
    fi
done
if [ ! -d "$SYSROOT" ]; then
    echo "Android NDK sysroot was not found: $SYSROOT" >&2
    exit 1
fi

if [ -z "$HOST_CC" ]; then
    rm -rf "$BUILD_DIR" "$INSTALL_DIR"
fi
mkdir -p "$BUILD_DIR" "$INSTALL_DIR"
cd "$BUILD_DIR"

if [ -n "$HOST_CC" ]; then
    mkdir -p src
    if [ -L src ]; then
        echo "The FFmpeg work source must not be a symbolic link." >&2
        exit 1
    fi
    cp -R "$SOURCE_DIR/." src/
    CONFIGURE=src/configure
    PREFIX=$(realpath --relative-to=. "$INSTALL_DIR")
    export PATH="$TOOLCHAIN_BIN:$(dirname "$HOST_CC"):/usr/bin:$PATH"
    HOST_CC=$(basename "$HOST_CC")
    if [ "$HOST_CC" = clang.exe ]; then
        HOST_CC="$HOST_CC --target=x86_64-pc-windows-msvc"
    fi
    HOST_FLAGS=
    MAKE_SHELL=$(cygpath -m "$(command -v bash)")
    JOBS=${NUMBER_OF_PROCESSORS:-1}
    set --
else
    CONFIGURE="$SOURCE_DIR/configure"
    PREFIX="$INSTALL_DIR"
    export PATH="$TOOLCHAIN_BIN:$PATH"
    HOST_CC=$(xcrun --sdk macosx --find clang)
    HOST_FLAGS="--sysroot=$(xcrun --sdk macosx --show-sdk-path)"
    JOBS=$(sysctl -n hw.ncpu)
    set -- "--sysroot=$SYSROOT"
fi

sh "$CONFIGURE" "$@" \
    --prefix="$PREFIX" \
    --enable-cross-compile \
    --target-os=android \
    --arch=aarch64 \
    --cpu=armv8-a \
    --cc="clang --target=$TARGET$API" \
    --cxx="clang++ --target=$TARGET$API" \
    --ar=llvm-ar \
    --ranlib=llvm-ranlib \
    --nm=llvm-nm \
    --strip=llvm-strip \
    --enable-static \
    --disable-shared \
    --disable-gpl \
    --disable-version3 \
    --disable-nonfree \
    --disable-everything \
    --disable-autodetect \
    --disable-programs \
    --disable-doc \
    --disable-network \
    --disable-avdevice \
    --disable-avfilter \
    --disable-hwaccels \
    --disable-runtime-cpudetect \
    --disable-debug \
    --disable-jni \
    --disable-mediacodec \
    --disable-iconv \
    --enable-pthreads \
    --enable-small \
    --enable-pic \
    --disable-asm \
    --enable-protocol=file \
    --enable-demuxer=mov \
    --enable-decoder=h264,aac \
    --enable-parser=h264,aac \
    --enable-swscale \
    --enable-swresample \
    --host-cc="$HOST_CC" \
    --host-cflags="$HOST_FLAGS" \
    --host-ld="$HOST_CC" \
    --host-ldflags="$HOST_FLAGS"
if [ -n "${MAKE_SHELL:-}" ]; then
    set -- -f src/Makefile "SHELL=$MAKE_SHELL" "REVISION=$(cat src/RELEASE)" CCDEP= CXXDEP= ASDEP= HOSTCCDEP=
else
    set --
fi
"$GNU_MAKE" -j "${LUDORK_FFMPEG_BUILD_JOBS:-$JOBS}" "$@" install

for library in avutil avcodec avformat swscale swresample; do
    if [ ! -f "$INSTALL_DIR/lib/lib$library.a" ]; then
        echo "FFmpeg Android static library was not produced: lib$library.a" >&2
        exit 1
    fi
done

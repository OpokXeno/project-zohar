#!/bin/sh
# Builds the movie decoding library (FFmpeg, LGPL) as shared libraries with the
# small fixed set of components the project uses, and dav1d (BSD) inside it for
# AV1. The result goes to third_party/_cache/ffmpeg-<version>-<platform>/ and is
# picked up by cmake/FFmpeg.cmake. Nothing under the GPL and nothing non-free is
# enabled, and every network component is disabled.
#
# The libraries go into the release archive, so nothing of the build machine may stay
# inside them: the configure line, which the libraries keep as a string, names a neutral
# prefix, and the files are staged and moved into place. On macOS the libraries name
# themselves by @rpath, so that the program finds them in its own folder.
#
# On Windows the script runs in an MSYS2 shell of the CLANG64 (or UCRT64) environment, whose
# compiler builds for the system's universal C runtime: FFmpeg's configure then targets
# mingw32 and installs each library as bin/NAME-MAJOR.dll with the import libraries
# lib/libNAME.dll.a and lib/NAME.lib. The folder is named windows-AMD64 (or windows-ARM64)
# after CMake's names of the system and the processor, which cmake/FFmpeg.cmake looks for.
#
# Needs: git, a C compiler, make, nasm, meson, ninja, pkg-config (and on Windows diffutils).
# Usage: tools/build/build_ffmpeg.sh [jobs]
# ZOHAR_DEP_CACHE in the environment names another download cache than third_party/_cache.
set -eu

FFMPEG_TAG=n9.0.2
FFMPEG_COMMIT=946fcce07b6dcd0331c8cc609192aeff5e1924f8
DAV1D_TAG=1.5.4
DAV1D_COMMIT=54706fc6bc0cdecab7e9593974a4039cc038fca7
# The name of the set of components below. It is part of the folder's name, so that a build with
# another set never stands in for this one: change it with the configure line.
FFMPEG_COMPONENTS=c2

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
JOBS=${1:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)}
SYSTEM=$(uname -s)
case "$SYSTEM" in
MINGW*|MSYS*|CLANG*|UCRT*)
    # Windows, in an MSYS2 shell. CMake names the processor as the system does.
    case "$(uname -m)" in
    x86_64) PLATFORM=windows-AMD64 ;;
    aarch64|arm64) PLATFORM=windows-ARM64 ;;
    *) echo "error: no Windows build for the processor $(uname -m)" >&2; exit 1 ;;
    esac
    WINDOWS=1
    # The environment's own compiler (clang in CLANG64, gcc in UCRT64), for dav1d and FFmpeg.
    if [ -z "${CC:-}" ]; then
        if command -v clang >/dev/null 2>&1; then CC=clang; else CC=gcc; fi
    fi
    export CC
    ;;
*)
    PLATFORM="$(echo "$SYSTEM" | tr '[:upper:]' '[:lower:]')-$(uname -m)"
    WINDOWS=0
    ;;
esac
CACHE="${ZOHAR_DEP_CACHE:-$ROOT/third_party/_cache}"
PREFIX="$CACHE/ffmpeg-$FFMPEG_TAG-$FFMPEG_COMPONENTS-$PLATFORM"
WORK="$CACHE/ffmpeg-build-$PLATFORM"

if [ -f "$PREFIX/.complete" ]; then
    echo "already built: $PREFIX"
    exit 0
fi
rm -rf "$PREFIX" "$WORK"
mkdir -p "$WORK"

fetch() { # url tag commit directory
    git clone --quiet --depth 1 --branch "$2" "$1" "$4"
    actual=$(git -C "$4" rev-parse HEAD)
    if [ "$actual" != "$3" ]; then
        echo "error: $1 at $2 is $actual, expected $3" >&2
        exit 1
    fi
}

echo "== dav1d $DAV1D_TAG"
fetch https://code.videolan.org/videolan/dav1d.git "$DAV1D_TAG" "$DAV1D_COMMIT" "$WORK/dav1d"
meson setup "$WORK/dav1d/build" "$WORK/dav1d" --buildtype release --default-library static \
    --prefix "$WORK/deps" --libdir lib -Denable_tools=false -Denable_tests=false -Db_staticpic=true >/dev/null
ninja -C "$WORK/dav1d/build" -j "$JOBS" install >/dev/null

echo "== FFmpeg $FFMPEG_TAG"
fetch https://github.com/FFmpeg/FFmpeg.git "$FFMPEG_TAG" "$FFMPEG_COMMIT" "$WORK/ffmpeg"
cd "$WORK/ffmpeg"
EXTRA=""
if [ "$SYSTEM" = "Darwin" ]; then
    EXTRA="--install-name-dir=@rpath"
fi
if [ "$WINDOWS" = 1 ]; then
    # configure does not know the CLANG64 shell's system name, so the target is named. The
    # toolchain's POSIX threads stay off, so that its threading library never has to travel
    # beside the libraries: the configuration is otherwise the one of the other systems.
    EXTRA="--target-os=mingw32 --cc=$CC --disable-pthreads"
fi
# The configure line. Components: the readers and decoders of the games' own
# movies, royalty-free modern ones for replacement movies and their sound, and
# what the export of a movie writes (Matroska with the video copied or in FFV1,
# and the sound in FLAC).
PKG_CONFIG_PATH="$WORK/deps/lib/pkgconfig" ./configure \
    --prefix=/ffmpeg $EXTRA \
    --enable-shared --disable-static \
    --disable-everything \
    --disable-programs --disable-doc \
    --disable-network --disable-autodetect \
    --disable-avdevice --disable-avfilter --disable-swscale \
    --disable-debug \
    --enable-libdav1d \
    --enable-protocol=file \
    --enable-demuxer=mpegps,mpegvideo,ipu,matroska,ogg,flac \
    --enable-decoder=mpeg2video,mpeg1video,ipu,libdav1d,vp9,ffv1,opus,vorbis,flac \
    --enable-decoder=pcm_s16le,pcm_s24le,pcm_s32le,pcm_f32le \
    --enable-parser=mpegvideo,ipu,av1,vp9,opus,vorbis,flac \
    --enable-muxer=matroska \
    --enable-encoder=flac,ffv1 \
    --pkg-config-flags=--static \
    >"$WORK/configure.log"
make -j "$JOBS" >"$WORK/make.log" 2>&1
make install DESTDIR="$WORK/stage" >/dev/null
mkdir -p "$PREFIX"
mv "$WORK/stage/ffmpeg/"* "$PREFIX/"

# The license texts travel with the libraries.
mkdir -p "$PREFIX/licenses"
cp COPYING.LGPLv2.1 "$PREFIX/licenses/FFmpeg-COPYING.LGPLv2.1"
cp "$WORK/dav1d/COPYING" "$PREFIX/licenses/dav1d-COPYING"
grep -E "^(License|libavutil|libavcodec|libavformat|libswresample)" "$WORK/configure.log" >"$PREFIX/build-summary.txt" || true
touch "$PREFIX/.complete"
rm -rf "$WORK"
echo "done: $PREFIX"

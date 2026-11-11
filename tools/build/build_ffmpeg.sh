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
# Needs: git, a C compiler, make, nasm, meson, ninja, pkg-config.
# Usage: tools/build/build_ffmpeg.sh [jobs]
# ZOHAR_DEP_CACHE in the environment names another download cache than third_party/_cache.
set -eu

FFMPEG_TAG=n9.0.2
FFMPEG_COMMIT=946fcce07b6dcd0331c8cc609192aeff5e1924f8
DAV1D_TAG=1.5.4
DAV1D_COMMIT=54706fc6bc0cdecab7e9593974a4039cc038fca7

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
JOBS=${1:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)}
PLATFORM="$(uname -s | tr '[:upper:]' '[:lower:]')-$(uname -m)"
CACHE="${ZOHAR_DEP_CACHE:-$ROOT/third_party/_cache}"
PREFIX="$CACHE/ffmpeg-$FFMPEG_TAG-$PLATFORM"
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
if [ "$(uname -s)" = "Darwin" ]; then
    EXTRA="--install-name-dir=@rpath"
fi
# The configure line. Components: the readers and decoders of the games' own
# movies, and royalty-free modern ones for replacement movies.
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
    --enable-decoder=mpeg2video,mpeg1video,ipu,libdav1d,vp9,opus,vorbis,flac \
    --enable-parser=mpegvideo,ipu,av1,vp9,opus,vorbis,flac \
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

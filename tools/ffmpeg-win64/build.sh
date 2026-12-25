#!/bin/bash
# Build the small ffmpeg.exe that the Windows package of vice-grue ships: only
# what VICE's video and sound recording uses, GPL (no "nonfree" parts), static.
#
# Run in an MSYS2 MINGW64 shell with gcc, make, nasm, cmake, pkgconf:
#
#   tools/ffmpeg-win64/build.sh <work folder>
#
# The work folder gets src/ (the source archives, downloaded unless they are
# there already, checked against the checksums below), build/, and dist/:
# ffmpeg.exe, FFMPEG-README.txt and the licence texts, for the package's bin
# and doc/ffmpeg folders. The source archives and this script are the
# "corresponding source" the GPL asks for: publish them with the release.

set -e -o pipefail

if [ -z "$1" ]; then
    echo "usage: $0 <work folder>"
    exit 1
fi
mkdir -p "$1"/{src,build,dist/licenses}
W=$(cd "$1" && pwd)
HERE=$(cd "$(dirname "$0")" && pwd)
P=$W/build/prefix
J=${JOBS:-$(nproc)}

X264_COMMIT=b35605ace3ddf7c1a5d67a2eb553f034aef41d55

# file, sha256, address
SOURCES="
ffmpeg-9.1.tar.xz 1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433 https://ffmpeg.org/releases/ffmpeg-9.1.tar.xz
x264-b35605ace3dd.tar.bz2 6eeb82934e69fd51e043bd8c5b0d152839638d1ce7aa4eea65a3fedcf83ff224 https://code.videolan.org/videolan/x264/-/archive/$X264_COMMIT/x264-$X264_COMMIT.tar.bz2
x265_4.2.tar.gz 40b1ea0453e0309f0eba934e0ddf533f8f6295966679e8894e8f1c1c8d5e1210 https://bitbucket.org/multicoreware/x265_git/downloads/x265_4.2.tar.gz
lame-3.100.tar.gz ddfe36cab873794038ae2c1210557ad34857a4b6bdc515785d1da9e175b1da1e https://downloads.sourceforge.net/project/lame/lame/3.100/lame-3.100.tar.gz
libogg-1.3.6.tar.gz 83e6704730683d004d20e21b8f7f55dcb3383cdf84c0daedf30bde175f774638 https://downloads.xiph.org/releases/ogg/libogg-1.3.6.tar.gz
libtheora-1.2.0.tar.gz 279327339903b544c28a92aeada7d0dcfd0397b59c2f368cc698ac56f515906e https://downloads.xiph.org/releases/theora/libtheora-1.2.0.tar.gz
"

cd "$W/src"
while read -r file sum url; do
    [ -n "$file" ] || continue
    [ -e "$file" ] || curl -fL -o "$file" "$url"
    echo "$sum *$file" | sha256sum -c -
    [ -e "$W/build/.unpacked-$file" ] || { tar -xf "$file" -C "$W/build"; touch "$W/build/.unpacked-$file"; }
done <<< "$SOURCES"

export PKG_CONFIG_PATH=$P/lib/pkgconfig PKG_CONFIG_LIBDIR=$P/lib/pkgconfig
export CC=gcc CXX=g++

# step <name> <folder>: runs the function build_<name> there, once
step() {
    [ -e "$W/build/.done-$1" ] && return
    echo "== $1"
    ( cd "$W/build/$2" && "build_$1" ) > "$W/build/$1.log" 2>&1 || {
        echo "$1 failed:"; tail -25 "$W/build/$1.log"; exit 1; }
    touch "$W/build/.done-$1"
}

build_x264() {
    ./configure --prefix="$P" --enable-static --disable-cli --disable-opencl \
        --disable-avs --disable-swscale --disable-lavf --disable-ffms --disable-gpac --disable-lsmash
    make -j"$J"
    make install
}
build_x265() {
    cmake -G "Unix Makefiles" -S source -B b -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_C_COMPILER="$(cygpath -m "$(which gcc)")" -DCMAKE_CXX_COMPILER="$(cygpath -m "$(which g++)")" \
        -DCMAKE_MAKE_PROGRAM="$(cygpath -m "$(which make)")" \
        -DCMAKE_INSTALL_PREFIX="$(cygpath -m "$P")" -DENABLE_SHARED=OFF -DENABLE_CLI=OFF
    make -C b -j"$J"
    make -C b install
    # static C++ runtime, no libgcc_s DLL
    sed -i 's/-lgcc_s//g' "$P/lib/pkgconfig/x265.pc"
}
build_lame() {
    ./configure --prefix="$P" --build=x86_64-w64-mingw32 --disable-shared --enable-static --disable-frontend --disable-decoder
    make -j"$J"
    make install
}
build_ogg() {
    ./configure --prefix="$P" --disable-shared --enable-static
    make -j"$J"
    make install
}
build_theora() {
    ./configure --prefix="$P" --disable-shared --enable-static --disable-examples --disable-spec --disable-oggtest \
        --with-ogg="$P"
    make -j"$J"
    make install
}
build_ffmpeg() {
    ./configure --prefix="$P" --arch=x86_64 --target-os=mingw32 \
        --pkg-config=pkg-config --pkg-config-flags=--static \
        --extra-cflags="-I$P/include" --extra-ldflags="-static -L$P/lib" --extra-version=vice-grue \
        --enable-gpl --disable-autodetect --enable-w32threads --disable-network --disable-doc --disable-debug \
        --disable-ffplay --disable-ffprobe --disable-avdevice --disable-everything \
        --enable-libx264 --enable-libx265 --enable-libmp3lame --enable-libtheora \
        --enable-protocol=pipe,file \
        --enable-demuxer=matroska \
        --enable-decoder=rawvideo,pcm_s16le \
        --enable-encoder=libx264,libx265,libtheora,mpeg4,mpeg1video,ffv1,aac,ac3,mp2,libmp3lame,flac,pcm_s16le \
        --enable-muxer=mp4,ogg,avi,matroska,wav,mp3,mp2 \
        --enable-filter=scale,format,pad,setsar,setparams,null,aresample,aformat,anull
    make -j"$J"
}

# the libraries at the same time, theora needs ogg
export JOBS_ALL=$J; J=$(( (J + 3) / 4 ))
step x264 x264-$X264_COMMIT & a=$!
step x265 x265_4.2 & b=$!
step lame lame-3.100 & c=$!
{ step ogg libogg-1.3.6 && step theora libtheora-1.2.0; } & d=$!
wait $a; wait $b; wait $c; wait $d
J=$JOBS_ALL
step ffmpeg ffmpeg-9.1

cp "$W/build/ffmpeg-9.1/ffmpeg.exe" "$W/dist/ffmpeg.exe"
strip "$W/dist/ffmpeg.exe"
cp "$HERE/FFMPEG-README.txt" "$W/dist/"
L=$W/dist/licenses
cp "$W/build/ffmpeg-9.1/COPYING.GPLv2" "$L/GPLv2.txt"
cp "$W/build/ffmpeg-9.1/LICENSE.md" "$L/ffmpeg-LICENSE.md"
cp "$W/build/lame-3.100/COPYING" "$L/lame-LGPLv2.txt"
cp "$W/build/libogg-1.3.6/COPYING" "$L/libogg-COPYING.txt"
cp "$W/build/libtheora-1.2.0/COPYING" "$L/libtheora-COPYING.txt"
cp "$W/build/x264-$X264_COMMIT/COPYING" "$L/x264-COPYING.txt"
cp "$W/build/x265_4.2/COPYING" "$L/x265-COPYING.txt"
"$W/dist/ffmpeg.exe" -hide_banner -L | head -3
ls -l "$W/dist/ffmpeg.exe"

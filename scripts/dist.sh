#!/bin/sh
# Build the download: glance with its libraries inside, for a machine that has none of them.
#
#   scripts/dist.sh    writes to build/dist/out/
#     glance_<system>_<machine>.tar.gz   the tree `make install` makes, under one folder
#     glance_sources.tar                 the exact sources of the libraries inside
#
# The notcurses of Homebrew and Ubuntu brings a GPL ffmpeg and some twenty libraries more.
# Here every source is pinned by its checksum, and ffmpeg is built under the LGPL with only
# the decoders for the pictures a note can hold. Needs a C compiler, cmake, ninja and pkg-config.
set -eu
cd "$(dirname "$0")/.."
work=$PWD/build/dist
deps=$work/deps
out=$work/out
version=$(sed -n 's/^#define GLANCE_VERSION *"\(.*\)"$/\1/p' src/version.h)
system=$(uname -s)
jobs=${JOBS:-$(getconf _NPROCESSORS_ONLN)}
cflags="-O2 -fPIC"
if [ "$system" = Darwin ]; then
    export MACOSX_DEPLOYMENT_TARGET=11.0      # the first macOS of Apple's own chips
    cflags="$cflags -Werror=unguarded-availability-new"     # no function that came after it
fi
export PKG_CONFIG_LIBDIR="$deps/lib/pkgconfig" PKG_CONFIG_PATH=
rm -rf "$out" "$work/stage" "$work/glance"
mkdir -p "$work/sources" "$work/src" "$deps" "$out" "$work/stage"

die() { echo "dist: $*" >&2; exit 1; }

# The SHA-256 of a file.
sha() { if command -v sha256sum >/dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }

# library NAME VERSION SHA256 URL: get the source, check it, unpack it and build it with
# build_NAME, once for each version. The steps of a build_NAME are joined by &&: called like
# this, the shell would go on after one that failed.
library() {
    file=$work/sources/$1-$2.tar.${4##*.tar.}
    [ -f "$file" ] || curl -fsSL --retry 3 -o "$file" "$4"
    [ "$(sha "$file")" = "$3" ] || die "$file is not the source this script was written for"
    [ -f "$deps/built-$1-$2" ] && return
    echo "dist: building $1 $2"
    rm -rf "$work/src/$1"; mkdir -p "$work/src/$1"
    tar -xf "$file" -C "$work/src/$1" --strip-components=1
    (cd "$work/src/$1" && "build_$1") > "$work/$1.log" 2>&1 || { tail -40 "$work/$1.log"; die "$1 did not build"; }
    touch "$deps/built-$1-$2"
}

# cmake with what the CMake libraries have in common.
cmake_install() {
    cmake -G Ninja -S . -B dist-build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$deps" \
          -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_PREFIX_PATH="$deps" -DCMAKE_C_FLAGS="$cflags" "$@" &&
    cmake --build dist-build -j "$jobs" &&
    cmake --install dist-build
}

build_md4c() { cmake_install -DBUILD_SHARED_LIBS=OFF -DBUILD_MD2HTML_EXECUTABLE=OFF; }

build_zlib() { CFLAGS="$cflags" ./configure --static --prefix="$deps" && make -j "$jobs" install; }

# Terminal descriptions are read from the system, wherever each one keeps them.
build_ncurses() {
    CFLAGS="$cflags" ./configure --prefix="$deps" --enable-widec --with-normal --without-shared --without-debug \
        --without-ada --without-cxx --without-cxx-binding --without-manpages --without-progs --without-tests \
        --disable-db-install --enable-pc-files --with-pkg-config-libdir="$deps/lib/pkgconfig" \
        --with-default-terminfo-dir=/usr/share/terminfo \
        --with-terminfo-dirs=/etc/terminfo:/lib/terminfo:/usr/share/terminfo:/usr/lib/terminfo:/usr/local/share/terminfo &&
    make -j "$jobs" && make install
}

build_unistring() {
    CFLAGS="$cflags" ./configure --prefix="$deps" --disable-shared --enable-static --disable-dependency-tracking &&
    make -j "$jobs" -C lib install
}

build_ffmpeg() {
    ./configure --prefix="$deps" --enable-pic --disable-autodetect --disable-everything --disable-programs --disable-doc \
        --disable-network --disable-x86asm --extra-cflags="$cflags -I$deps/include" --extra-ldflags="-L$deps/lib" \
        --enable-zlib --enable-protocol=file \
        --enable-demuxer=gif,image2,image_bmp_pipe,image_jpeg_pipe,image_png_pipe,image_webp_pipe \
        --enable-parser=bmp,gif,mjpeg,png,webp --enable-decoder=bmp,gif,mjpeg,png,webp &&
    grep -q '^#define FFMPEG_LICENSE "LGPL' config.h &&
    make -j "$jobs" install
}

# Its static libraries only: the linker would prefer the shared ones.
build_notcurses() {
    cmake_install -DUSE_MULTIMEDIA=ffmpeg -DUSE_STATIC=ON -DUSE_DEFLATE=OFF -DUSE_CXX=OFF -DUSE_DOCTEST=OFF -DUSE_PANDOC=OFF \
        -DUSE_POC=OFF -DUSE_QRCODEGEN=OFF -DUSE_GPM=OFF -DBUILD_TESTING=OFF -DBUILD_EXECUTABLES=OFF -DBUILD_FFI_LIBRARY=OFF &&
    rm -f "$deps"/lib/libnotcurses*.dylib "$deps"/lib/libnotcurses*.so*
}

github=https://github.com
library md4c 0.6.0 4d151298125a81da3b2efa2e0eed8bdb7a9318569804e4fa4d7a2375ab83ef70 \
    $github/mity/md4c/archive/refs/tags/v0.6.0.tar.gz & builds=$!
{
    library zlib 1.4 02dd159783677a749c04adbdd02b55b8a2bcc7e054f51b76b549199a916ad584 \
        $github/madler/zlib/releases/download/v1.4/zlib-1.4.tar.gz
    library ffmpeg 9.1 1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433 \
        https://ffmpeg.org/releases/ffmpeg-9.1.tar.xz
} & builds="$builds $!"
library ncurses 6.6 355b4cbbed880b0381a04c46617b7656e362585d52e9cf84a67e2009b749ff11 \
    https://ftp.gnu.org/gnu/ncurses/ncurses-6.6.tar.gz & builds="$builds $!"
library unistring 1.5 5b0ecd46cbf225375f20ab4056197e66a7ac590e2684c069af407ae3383c9d81 \
    https://ftp.gnu.org/gnu/libunistring/libunistring-1.5.tar.gz & builds="$builds $!"
for build in $builds; do wait "$build" || die "a library is missing"; done
library notcurses 3.0.18 229c6ee7448019c1a4b277df2c47ec0bf3a2ea18bde4f91d96232fc9387a4ea1 \
    $github/dankamongmen/notcurses/archive/refs/tags/v3.0.18.tar.gz

# glance itself, from a copy: the binaries of the working tree stay as they are.
echo "dist: building glance $version"
tree=$work/stage/glance-$version
doc=$tree/share/doc/glance
mkdir -p "$work/glance" "$doc/licenses"
cp -R Makefile src macos "$work/glance/"
libs="-L$deps/lib -lnotcurses -lnotcurses-core -lavdevice -lavfilter -lavformat -lavcodec -lswresample -lswscale -lavutil"
libs="$libs -lunistring -lncursesw -lz -lm -lpthread"
if [ "$system" = Darwin ]; then libs="$libs -liconv"; cc=cc; else cc="cc -static-libgcc"; fi
make -C "$work/glance" install DESTDIR="$tree" PREFIX= CC="$cc" NC_LIBS="$libs" > "$work/glance.log" 2>&1 ||
    { tail -40 "$work/glance.log"; die "glance did not build"; }

# An app whose signature does not cover its icon counts as damaged on another Mac.
[ "$system" != Darwin ] || codesign --force --sign - "$tree/libexec/glance/Glance.app" 2>> "$work/glance.log"

# What an old or bare system lacks must not be needed: nothing but its own C library.
for program in "$tree/bin/glance" "$tree/bin/glance-render" "$tree/libexec/glance/Glance.app/Contents/MacOS/Glance"; do
    [ -f "$program" ] || { [ "$system" = Linux ] && continue; die "$program was not built"; }
    if [ "$system" = Darwin ]; then
        needs=$(otool -L "$program" | awk 'NR > 1 { print $1 }')
        own='^(/usr/lib|/System/Library)/'
        otool -l "$program" | grep -q "minos $MACOSX_DEPLOYMENT_TARGET\$" || die "$program wants a newer macOS"
    else
        needs=$(objdump -p "$program" | awk '$1 == "NEEDED" { print $2 }')
        own='^(libc|libm|libpthread|ld-linux[^.]*)\.so'
    fi
    [ -n "$needs" ] || die "cannot tell what $program needs"
    ! echo "$needs" | grep -Ev "$own" >&2 || die "$program needs the libraries above"
done

cp LICENSE README.md "$doc/"
for text in md4c/LICENSE.md zlib/LICENSE ncurses/COPYING unistring/COPYING unistring/COPYING.LIB \
            ffmpeg/COPYING.LGPLv2.1 notcurses/COPYRIGHT; do
    cp "$work/src/$text" "$doc/licenses/$(echo "$text" | tr / -)"
done
cat > "$doc/licenses/README" <<END
glance (MIT) has these libraries inside, unchanged, each under its own licence:

  md4c 0.6.0          MIT
  zlib 1.4            zlib
  ncurses 6.6         MIT-X11
  libunistring 1.5    LGPL 3 or later
  FFmpeg 9.1          LGPL 2.1 or later, only its picture decoders
  notcurses 3.0.18    Apache 2.0

Their sources are in glance_sources.tar, beside this download. To put a changed one inside
glance, change it in scripts/dist.sh of $github/LucaTamSapienza/glance and run that.
END

COPYFILE_DISABLE=1 tar -czf "$out/glance_${system}_$(uname -m).tar.gz" -C "$work/stage" "glance-$version"
tar -cf "$out/glance_sources.tar" -C "$work" sources
ls -l "$out" | awk 'NR > 1 { printf "dist: %s, %.1f MB\n", $9, $5 / 1e6 }'

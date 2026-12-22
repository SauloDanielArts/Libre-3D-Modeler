#!/bin/bash
# Compiles the libraries for each ABI into .cache/prefix/<abi>.
set -e
. "$(dirname "$0")/env.sh"
check_env

SRC="$CACHE_DIR/src"

for ABI in $ABIS; do
  PREFIX="$CACHE_DIR/prefix/$ABI"
  BUILD="$CACHE_DIR/build-deps/$ABI"
  mkdir -p "$PREFIX" "$BUILD"

  COMMON=(-G Ninja -DCMAKE_MAKE_PROGRAM="$NINJA"
    -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" -DANDROID_ABI="$ABI" -DANDROID_PLATFORM="android-$API_LEVEL"
    -DANDROID_STL=c++_static -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON -DCMAKE_BUILD_TYPE=Release
    -DCMAKE_INSTALL_PREFIX="$PREFIX" -DCMAKE_PREFIX_PATH="$PREFIX" -DCMAKE_FIND_ROOT_PATH="$PREFIX"
    -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DCMAKE_POLICY_VERSION_MINIMUM=3.5)

  # build <name> <source> [cmake options...]: configure, compile and install one library
  build() {
    local name="$1" src="$2"; shift 2
    if [ -f "$BUILD/$name.done" ]; then return; fi
    echo "== $ABI: $name"
    "$CMAKE" -S "$src" -B "$BUILD/$name" "${COMMON[@]}" "$@" > "$BUILD/$name.log" 2>&1 || { tail -n 30 "$BUILD/$name.log"; exit 1; }
    "$CMAKE" --build "$BUILD/$name" --target install >> "$BUILD/$name.log" 2>&1 || { grep -E "error|FAILED" "$BUILD/$name.log" | head -n 30; exit 1; }
    touch "$BUILD/$name.done"
  }

  build SDL2 "$SRC/SDL2-2.32.10" -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST=OFF
  build SDL2_image "$SRC/SDL2_image-2.8.12" -DBUILD_SHARED_LIBS=OFF -DSDL2IMAGE_SAMPLES=OFF -DSDL2IMAGE_TESTS=OFF \
    -DSDL2IMAGE_AVIF=OFF -DSDL2IMAGE_JXL=OFF -DSDL2IMAGE_QOI=OFF -DSDL2IMAGE_TIF=OFF -DSDL2IMAGE_WEBP=OFF -DSDL2IMAGE_VENDORED=OFF -DSDL2IMAGE_DEPS_SHARED=OFF
  build libpng "$SRC/libpng-1.6.59" -DPNG_SHARED=OFF -DPNG_STATIC=ON -DPNG_TESTS=OFF -DPNG_TOOLS=OFF -DPNG_FRAMEWORK=OFF
  # x86_64 SIMD code needs NASM: the emulator build goes without it
  SIMD=ON; [ "$ABI" = x86_64 ] && SIMD=OFF
  build libjpeg "$SRC/libjpeg-turbo-3.1.4.1" -DENABLE_SHARED=OFF -DENABLE_STATIC=ON -DWITH_TURBOJPEG=OFF -DWITH_SIMD=$SIMD
  build giflib "$ANDROID_DIR/cmake/giflib" -DGIFLIB_SRC="$SRC/giflib-5.2.2"
  build freetype "$SRC/freetype-VER-2-14-3" -DBUILD_SHARED_LIBS=OFF -DFT_DISABLE_BZIP2=ON -DFT_DISABLE_BROTLI=ON \
    -DFT_DISABLE_HARFBUZZ=ON -DFT_DISABLE_PNG=ON
  build libarchive "$SRC/libarchive-3.8.11" -DBUILD_SHARED_LIBS=OFF -DENABLE_TEST=OFF -DENABLE_TAR=OFF -DENABLE_CPIO=OFF \
    -DENABLE_CAT=OFF -DENABLE_UNZIP=OFF -DENABLE_OPENSSL=OFF -DENABLE_MBEDTLS=OFF -DENABLE_NETTLE=OFF -DENABLE_LIBB2=OFF \
    -DENABLE_LZ4=OFF -DENABLE_LZO=OFF -DENABLE_LZMA=OFF -DENABLE_ZSTD=OFF -DENABLE_BZip2=OFF -DENABLE_LIBXML2=OFF \
    -DENABLE_EXPAT=OFF -DENABLE_PCREPOSIX=OFF -DENABLE_PCRE2POSIX=OFF -DENABLE_ACL=OFF -DENABLE_XATTR=OFF -DENABLE_ICONV=OFF
  build vendored "$ANDROID_DIR/cmake/vendored" -DREPO_DIR="$REPO_DIR" -DBUILD_SHARED_LIBS=OFF
done
echo "Libraries in $CACHE_DIR/prefix"

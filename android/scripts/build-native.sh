#!/bin/bash
# Compiles the program (libmain.so) for each ABI into app/src/main/jniLibs and stages data/ as assets.
set -e
. "$(dirname "$0")/env.sh"
check_env

BUILD_TYPE="${BUILD_TYPE:-Release}"

# 1. The "gen" code generator runs on this computer while the program compiles
HOST="$CACHE_DIR/host-gen"
echo "== host: gen"
"$CMAKE" -S "$REPO_DIR" -B "$HOST" -G Ninja -DCMAKE_MAKE_PROGRAM="$NINJA" -DGEN_ONLY=ON -DCMAKE_BUILD_TYPE=Release > "$CACHE_DIR/host-gen.log" 2>&1 || { tail -n 30 "$CACHE_DIR/host-gen.log"; exit 1; }
"$CMAKE" --build "$HOST" --target gen >> "$CACHE_DIR/host-gen.log" 2>&1 || { grep -E "error|FAILED" "$CACHE_DIR/host-gen.log" | head -n 30; exit 1; }
GEN="$HOST/bin/gen"
[ -f "$GEN.exe" ] && GEN="$GEN.exe"

# Release builds give the version, as the desktop builds do
VERSION_ARGS=()
if [ -n "$RELEASE_VERSION" ]; then
  VERSION_ARGS=(-DRELEASE_TAG=ON -DRELEASE_VERSION="$RELEASE_VERSION")
fi

STRIP="$(ls "$ANDROID_NDK_HOME"/toolchains/llvm/prebuilt/*/bin/llvm-strip* | head -n 1)"

# 2. The program for each ABI
for ABI in $ABIS; do
  PREFIX="$CACHE_DIR/prefix/$ABI"
  BUILD="$CACHE_DIR/build-app/$ABI"
  OUT="$ANDROID_DIR/app/src/main/jniLibs/$ABI"
  mkdir -p "$CACHE_DIR/build-app"
  echo "== $ABI: libmain.so"
  "$CMAKE" -S "$REPO_DIR" -B "$BUILD" -G Ninja -DCMAKE_MAKE_PROGRAM="$NINJA" \
    -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" -DANDROID_ABI="$ABI" -DANDROID_PLATFORM="android-$API_LEVEL" \
    -DANDROID_STL=c++_static -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
    -DCMAKE_PREFIX_PATH="$PREFIX" -DCMAKE_FIND_ROOT_PATH="$PREFIX" -DSDL2_DIR="$PREFIX/lib/cmake/SDL2" \
    -DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=ON -DCMAKE_CXX_SCAN_FOR_MODULES=OFF -DL3D_HOST_GEN="$GEN" "${VERSION_ARGS[@]}" \
    > "$BUILD.log" 2>&1 || { tail -n 40 "$BUILD.log"; exit 1; }
  "$CMAKE" --build "$BUILD" --target libre3dmodeler >> "$BUILD.log" 2>&1 || { grep -E "error|FAILED|undefined" "$BUILD.log" | head -n 40; exit 1; }
  mkdir -p "$OUT"
  "$STRIP" --strip-unneeded -o "$OUT/libmain.so" "$BUILD/lib/libmain.so"
  "$STRIP" --strip-unneeded -o "$OUT/libSDL2.so" "$PREFIX/lib/libSDL2.so"
done

# 3. data/ goes in the APK; the activity copies it to the app's folder
ASSETS="$CACHE_DIR/assets"
rm -rf "$ASSETS"
mkdir -p "$ASSETS"
cp -r "$REPO_DIR/data" "$ASSETS/data"
# a list of the files: the activity reads it instead of walking the APK
(cd "$ASSETS" && find data -type f | sort > data/files.txt)
echo "Native libraries in app/src/main/jniLibs, assets in $ASSETS"

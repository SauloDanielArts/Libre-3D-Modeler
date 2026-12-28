#!/bin/bash
# Libre 3D Modeler: the Linux package of a release, made on Linux or in WSL.
#
#   bash packaging/linux/build-release.sh 1.2.3
#
# Copies the code to ~/l3d/src (WSL: a build in /mnt/c or /mnt/d is slow), compiles it with
# the tests, runs the tests and makes builds/Libre3DModeler-<version>-linux-x86_64.tar.gz in
# this repository. Without a version: the date. JOBS=n sets the parallel jobs (default 2).
# The packages it needs: docs/AMBIENTE-DE-DESENVOLVIMENTO.md, section 3.
set -e
# in WSL: no Windows folders in PATH (CMake would take their headers, e.g. from MSYS2)
PATH="$(printf %s "$PATH" | tr ':' '\n' | grep -v '^/mnt/' | paste -sd: -)"
REPO="$(cd "$(dirname "$0")/../.." && pwd)"
VERSION="$1"
JOBS="${JOBS:-2}"
WORK="${L3D_WORK:-$HOME/l3d}"
NAME="Libre3DModeler-${VERSION:-$(date +%Y%m%d)}-linux-x86_64.tar.gz"
TESTS="model3d_editor_tests model3d_anim_tests model3d_mesh_tests model3d_ops_tests model3d_import_tests model3d_serialize_tests model3d_render_tests"

echo "=== Linux: $REPO -> $WORK"
mkdir -p "$WORK"
rsync -a --delete --exclude .git --exclude /build --exclude /builds --exclude /signing --exclude /android/.cache \
  --exclude /android/app/build --exclude /android/app/.cxx --exclude /android/app/src/main/jniLibs \
  --exclude /android/out --exclude /android/.gradle "$REPO/" "$WORK/src/"

if [ -n "$VERSION" ]; then TAG="-DRELEASE_TAG=ON -DRELEASE_VERSION=$VERSION"; else TAG="-DRELEASE_TAG=OFF"; fi
echo "=== Configuring (version ${VERSION:-none})"
cmake -S "$WORK/src" -B "$WORK/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DENABLE_TESTS=ON $TAG \
  -DCMAKE_CXX_SCAN_FOR_MODULES=OFF > "$WORK/cmake.log" 2>&1 || { tail -n 30 "$WORK/cmake.log"; exit 1; }

echo "=== Compiling with $JOBS jobs (log: $WORK/ninja.log)"
ninja -j"$JOBS" -C "$WORK/build" libre3dmodeler $TESTS > "$WORK/ninja.log" 2>&1 ||
  { grep -E "error|FAILED" "$WORK/ninja.log" | head -n 30; exit 1; }

echo "=== Tests"
for t in $TESTS; do
  if "$WORK/build/bin/$t" > "$WORK/$t.log" 2>&1; then
    echo "$t: $(grep '\[  PASSED  \]' "$WORK/$t.log")"
  else
    echo "$t: FAILED"
    grep -E 'FAILED|Failure' "$WORK/$t.log" | head -n 20
    exit 1
  fi
done

echo "=== Package"
B="$WORK/build"
OUT="$WORK/builds/linux"
rm -rf "$OUT"
mkdir -p "$OUT/app"
cp -r "$B/bin/data" "$OUT/app/"
strip -o "$OUT/app/libre3dmodeler" "$B/bin/libre3dmodeler"
cp "$WORK/src/desktop/icons/hicolor/256x256/apps/libre3dmodeler.png" "$OUT/app/"
sed 's|^Exec=.*|Exec=libre3dmodeler %U|' "$WORK/src/desktop/libre3dmodeler.desktop" > "$OUT/app/libre3dmodeler.desktop"
cp "$WORK/src/packaging/linux/launcher.sh" "$OUT/Libre3DModeler"
chmod 755 "$OUT/Libre3DModeler" "$OUT/app/libre3dmodeler"
tar -C "$WORK/builds" -czf "$WORK/builds/$NAME" --transform 's|^linux|Libre3DModeler|' linux
"$OUT/app/libre3dmodeler" --version 2>/dev/null | head -n 1 || true

mkdir -p "$REPO/builds"
cp "$WORK/builds/$NAME" "$REPO/builds/"
echo "=== Done: builds/$NAME"

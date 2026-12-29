#!/bin/bash
# Builds the Android APK: sources, libraries, the program and the package.
#   ./build.sh            release APK (signed with the release key when there is one)
#   ./build.sh debug      debug APK
#   ./build.sh bundle     release App Bundle (.aab) for Google Play; needs the release key
# RELEASE_VERSION=1.2.3 sets the version. ABIS="arm64-v8a" builds one ABI only.
set -e
cd "$(dirname "$0")"
. scripts/env.sh
check_env

TYPE="${1:-release}"
case "$TYPE" in
  release) TASK=assembleRelease ;;
  debug) TASK=assembleDebug ;;
  bundle)
    TASK=bundleRelease
    # Google Play refuses a package signed with the debug key
    [ -f "${L3D_KEYSTORE_PROPERTIES:-$HOME/.android/libre3dmodeler-keystore.properties}" ] ||
      { [ -z "$L3D_KEYSTORE_PROPERTIES" ] && [ -f ../signing/libre3dmodeler-keystore.properties ]; } ||
      { echo "No release key: put it in signing/ or set L3D_KEYSTORE_PROPERTIES"; exit 1; }
    ;;
  *) echo "Unknown option: $TYPE"; exit 1 ;;
esac

bash scripts/fetch-deps.sh
bash scripts/build-deps.sh
bash scripts/build-native.sh

./gradlew "$TASK" --no-daemon -q -Pl3dVersion="${RELEASE_VERSION:-1.0.0}"

mkdir -p out
if [ "$TYPE" = bundle ]; then
  AAB="out/Libre3DModeler-${RELEASE_VERSION:-dev}-android.aab"
  cp app/build/outputs/bundle/release/app-release.aab "$AAB"
  echo "App Bundle: android/$AAB"
  exit 0
fi
APK="app/build/outputs/apk/$TYPE/app-$TYPE.apk"
cp "$APK" "out/Libre3DModeler-${RELEASE_VERSION:-dev}-android.apk"
echo "APK: android/out/Libre3DModeler-${RELEASE_VERSION:-dev}-android.apk"

#!/bin/bash
# Builds the Android APK: sources, libraries, the program and the package.
#   ./build.sh            release APK (signed with the release key when there is one)
#   ./build.sh debug      debug APK
# RELEASE_VERSION=1.2.3 sets the version. ABIS="arm64-v8a" builds one ABI only.
set -e
cd "$(dirname "$0")"
. scripts/env.sh
check_env

bash scripts/fetch-deps.sh
bash scripts/build-deps.sh
bash scripts/build-native.sh

TYPE="${1:-release}"
TASK=assembleRelease
[ "$TYPE" = debug ] && TASK=assembleDebug
./gradlew "$TASK" --no-daemon -q -Pl3dVersion="${RELEASE_VERSION:-1.0.0}"

APK="app/build/outputs/apk/$TYPE/app-$TYPE.apk"
mkdir -p out
cp "$APK" "out/Libre3DModeler-${RELEASE_VERSION:-dev}-android.apk"
echo "APK: android/out/Libre3DModeler-${RELEASE_VERSION:-dev}-android.apk"

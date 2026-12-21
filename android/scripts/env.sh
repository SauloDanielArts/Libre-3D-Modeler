# Paths of the tools for the Android build. Each one can be set before the scripts run.
# Sourced by the other scripts.

ANDROID_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
REPO_DIR="$(cd "$ANDROID_DIR/.." && pwd)"
CACHE_DIR="$ANDROID_DIR/.cache"

# ABIs to build: arm64-v8a for tablets, x86_64 for the emulator
ABIS="${ABIS:-arm64-v8a x86_64}"
# Lowest Android version: 8.0 (API 26)
API_LEVEL="${API_LEVEL:-26}"

# Android SDK, NDK and JDK. Default: the ones of an Android Studio install, else the ones of a Unity install.
UNITY_ANDROID="$(ls -d "/c/Program Files/Unity/Hub/Editor/"*/Editor/Data/PlaybackEngines/AndroidPlayer \
  "/c/Program Files/Unity "*/Editor/Data/PlaybackEngines/AndroidPlayer 2>/dev/null | tail -n 1)"
if [ -z "$ANDROID_HOME" ]; then
  if [ -d "$LOCALAPPDATA/Android/Sdk/platforms" ]; then ANDROID_HOME="$LOCALAPPDATA/Android/Sdk"
  elif [ -d "$HOME/Android/Sdk/platforms" ]; then ANDROID_HOME="$HOME/Android/Sdk"
  elif [ -n "$UNITY_ANDROID" ]; then ANDROID_HOME="$UNITY_ANDROID/SDK"
  fi
fi
if [ -z "$ANDROID_NDK_HOME" ]; then
  ANDROID_NDK_HOME="$(ls -d "$ANDROID_HOME"/ndk/27.* 2>/dev/null | tail -n 1)"
  [ -z "$ANDROID_NDK_HOME" ] && [ -n "$UNITY_ANDROID" ] && ANDROID_NDK_HOME="$UNITY_ANDROID/NDK"
fi
if [ -z "$JAVA_HOME" ] && [ -n "$UNITY_ANDROID" ]; then
  JAVA_HOME="$UNITY_ANDROID/OpenJDK"
fi
export ANDROID_HOME ANDROID_NDK_HOME JAVA_HOME

# On Windows the host tool (gen) uses MSYS2 UCRT64: its compiler needs its DLLs on PATH
if [ -d /c/msys64/ucrt64/bin ]; then
  PATH="/c/msys64/ucrt64/bin:$PATH"
fi

# CMake 4.1 or newer and Ninja
CMAKE="${CMAKE:-cmake}"
NINJA="${NINJA:-$(command -v ninja || echo /c/msys64/ucrt64/bin/ninja.exe)}"

TOOLCHAIN="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake"

check_env() {
  [ -f "$TOOLCHAIN" ] || { echo "Android NDK not found: set ANDROID_NDK_HOME (NDK r27)"; exit 1; }
  [ -d "$ANDROID_HOME/platforms" ] || { echo "Android SDK not found: set ANDROID_HOME"; exit 1; }
  [ -x "$JAVA_HOME/bin/java" ] || [ -x "$JAVA_HOME/bin/java.exe" ] || { echo "JDK 17 not found: set JAVA_HOME"; exit 1; }
  "$CMAKE" --version > /dev/null || { echo "CMake not found"; exit 1; }
  [ -x "$NINJA" ] || { echo "Ninja not found: set NINJA"; exit 1; }
}

#!/bin/bash
# Libre 3D Modeler: the packages of a release, and if asked its GitHub release.
# Run it on Windows in Git Bash or MSYS2, from any folder:
#
#   bash packaging/release.sh 1.2.3                 the three packages in builds/
#   bash packaging/release.sh 1.2.3 --publish       the same, then the tag v1.2.3 and the release
#
# Options:
#   --no-windows / --no-linux / --no-android   skip a package
#   --publish        pushes the tag and makes the GitHub release with the packages there are
#   --notes FILE     text of the release (Markdown); default builds/notes-<version>.md, else a short one
#   --jobs N         parallel jobs of each build (default 2: the builds use much memory)
#
# It needs: MSYS2 (build-windows.bat), WSL with the Linux packages, the Android SDK and NDK
# (android/scripts/env.sh), and for --publish the GitHub CLI (gh auth login) or a git login.
# See docs/PUBLICAR-VERSAO.md.
set -e
REPO="$(cd "$(dirname "$0")/.." && pwd)"
cd "$REPO"

VERSION=""
WIN=1 LIN=1 AND=1 PUBLISH=0 NOTES="" JOBS=2
while [ $# -gt 0 ]; do
  case "$1" in
    --no-windows) WIN=0 ;;
    --no-linux) LIN=0 ;;
    --no-android) AND=0 ;;
    --publish) PUBLISH=1 ;;
    --notes) NOTES="$2"; shift ;;
    --jobs) JOBS="$2"; shift ;;
    -h|--help) sed -n '2,19p' "$0"; exit 0 ;;
    *) VERSION="$1" ;;
  esac
  shift
done
if ! [[ "$VERSION" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
  echo "Give the version as X.Y.Z, e.g.: bash packaging/release.sh 1.2.3"
  exit 1
fi
if [ -n "$(git status --porcelain --untracked-files=no)" ]; then
  echo "There are changes not committed: commit them first, so the packages match the tag."
  exit 1
fi
COMMIT=$(git rev-parse HEAD)
mkdir -p builds
FILES=()
START=$(date +%s)
step() { echo; echo "##### $* ($(( ($(date +%s) - START) / 60 )) min)"; }

if [ $WIN = 1 ]; then
  step "Windows $VERSION"
  RELEASE_VERSION="$VERSION" JOBS="$JOBS" cmd.exe //c "$(cygpath -w "$REPO/build-windows.bat")"
  ZIP="builds/Libre3DModeler-$VERSION-windows-x64.zip"
  [ -f "$ZIP" ] || { echo "No $ZIP"; exit 1; }
  FILES+=("$ZIP")
fi

if [ $LIN = 1 ]; then
  step "Linux $VERSION (WSL)"
  MSYS_NO_PATHCONV=1 JOBS="$JOBS" WSLENV=JOBS wsl bash packaging/linux/build-release.sh "$VERSION"
  TGZ="builds/Libre3DModeler-$VERSION-linux-x86_64.tar.gz"
  [ -f "$TGZ" ] || { echo "No $TGZ"; exit 1; }
  FILES+=("$TGZ")
fi

if [ $AND = 1 ]; then
  step "Android $VERSION"
  (cd android && CMAKE_BUILD_PARALLEL_LEVEL="$JOBS" RELEASE_VERSION="$VERSION" ./build.sh)
  APK="builds/Libre3DModeler-$VERSION-android.apk"
  cp "android/out/Libre3DModeler-$VERSION-android.apk" "$APK"
  # the version and the signature: an update installs only with the same key
  ( . android/scripts/env.sh >/dev/null 2>&1
    BT=$(ls -d "$ANDROID_HOME"/build-tools/* | tail -n 1)
    "$BT/aapt" dump badging "$APK" | head -n 1 | cut -c1-120
    "$BT/apksigner.bat" verify --print-certs "$APK" 2>&1 | grep -i "SHA-256" ) || true
  FILES+=("$APK")
fi

step "Packages"
ls -la "${FILES[@]}"

if [ $PUBLISH = 1 ]; then
  step "GitHub release v$VERSION"
  [ -n "$NOTES" ] || NOTES="builds/notes-$VERSION.md"
  if [ ! -f "$NOTES" ]; then
    NOTES="builds/notes-$VERSION.md"
    printf '## Libre 3D Modeler %s\n\nSee docs/INSTALL.md for installation instructions.\n' "$VERSION" > "$NOTES"
  fi
  git push origin HEAD
  git tag "v$VERSION" "$COMMIT"
  git push origin "v$VERSION"
  if command -v gh >/dev/null; then
    gh release create "v$VERSION" "${FILES[@]}" --title "Libre 3D Modeler $VERSION" --notes-file "$NOTES"
  else
    # without gh: the GitHub API with the login git keeps
    TOKEN=$(printf "protocol=https\nhost=github.com\n\n" | git credential fill | sed -n 's/^password=//p')
    R=$(git remote get-url origin | sed -E 's#.*github.com[:/]##; s#\.git$##')
    BODY=$(python -c 'import json,sys; print(json.dumps({"tag_name":sys.argv[1],"name":"Libre 3D Modeler "+sys.argv[1][1:],"body":open(sys.argv[2],encoding="utf-8").read()}))' "v$VERSION" "$NOTES")
    ID=$(curl -s -X POST -H "Authorization: Bearer $TOKEN" -H "Accept: application/vnd.github+json" \
      "https://api.github.com/repos/$R/releases" -d "$BODY" | python -c 'import json,sys; print(json.load(sys.stdin)["id"])')
    for f in "${FILES[@]}"; do
      curl -s -X POST -H "Authorization: Bearer $TOKEN" -H "Content-Type: application/octet-stream" \
        --data-binary @"$f" "https://uploads.github.com/repos/$R/releases/$ID/assets?name=$(basename "$f")" > /dev/null
      echo "sent: $(basename "$f")"
    done
  fi
fi
step "Done"

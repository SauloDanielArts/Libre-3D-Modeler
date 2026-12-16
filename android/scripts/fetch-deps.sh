#!/bin/bash
# Downloads the sources of the libraries that the Android build compiles, into .cache/src.
set -e
. "$(dirname "$0")/env.sh"

SRC="$CACHE_DIR/src"
DL="$CACHE_DIR/downloads"
mkdir -p "$SRC" "$DL"

# name | url | sha256 | folder in the archive
DEPS="
SDL2|https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-2.32.10.tar.gz|5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165|SDL2-2.32.10
SDL2_image|https://github.com/libsdl-org/SDL_image/releases/download/release-2.8.12/SDL2_image-2.8.12.tar.gz|393f5efb50536ec13ca4f4affb69cc9966d3c3f969e6c5e701faddf9f9785381|SDL2_image-2.8.12
libpng|https://github.com/pnggroup/libpng/archive/refs/tags/v1.6.59.tar.gz|2540302a1844ad2b2b501977abecfa850f265f97b78f065a712ab4074a89f5b5|libpng-1.6.59
libjpeg-turbo|https://github.com/libjpeg-turbo/libjpeg-turbo/releases/download/3.1.4.1/libjpeg-turbo-3.1.4.1.tar.gz|ecae8008e2cc9ade2f2c1bb9d5e6d4fb73e7c433866a056bd82980741571a022|libjpeg-turbo-3.1.4.1
giflib|https://sourceforge.net/projects/giflib/files/giflib-5.2.2.tar.gz/download|be7ffbd057cadebe2aa144542fd90c6838c6a083b5e8a9048b8ee3b66b29d5fb|giflib-5.2.2
freetype|https://github.com/freetype/freetype/archive/refs/tags/VER-2-14-3.tar.gz|dc49de6b01a266eef4876a4dd34d9842c475d3e28ff2eff63bd2fb760ab56261|freetype-VER-2-14-3
libarchive|https://github.com/libarchive/libarchive/releases/download/v3.8.11/libarchive-3.8.11.tar.gz|900fe9fc7237c2b04f090f3c3648de8fe597525771f5035016537ce2d667d12b|libarchive-3.8.11
"

sha() { sha256sum "$1" | cut -d' ' -f1; }

echo "$DEPS" | while IFS='|' read -r name url hash dir; do
  [ -z "$name" ] && continue
  file="$DL/$name.tar.gz"
  if [ ! -f "$file" ]; then
    echo "Downloading $name"
    curl -fsSL --retry 3 -o "$file.part" "$url"
    mv "$file.part" "$file"
  fi
  got="$(sha "$file")"
  case "$hash" in
    SHA_*) echo "$name: sha256 $got (not pinned)";;
    *) [ "$got" = "$hash" ] || { echo "$name: checksum mismatch ($got)"; exit 1; };;
  esac
  if [ ! -d "$SRC/$dir" ]; then
    tar -xzf "$file" -C "$SRC"
  fi
done
echo "Sources in $SRC"

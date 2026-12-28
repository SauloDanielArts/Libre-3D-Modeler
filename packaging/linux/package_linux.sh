#!/bin/sh


out=$(pwd)
src=$(pwd)
APP="Libre3DModeler"
ARCH="$(uname -m)"

chmod +x libre3dmodeler

mkdir -p Libre3DModeler/usr/bin

mv ../../desktop/libre3dmodeler.desktop Libre3DModeler/
cp ../../desktop/icons/hicolor/256x256/apps/libre3dmodeler.png Libre3DModeler/libre3dmodeler.png

# Create AppImage with lib4bin and Sharun
(
export ARCH="$(uname -m)" # Just to be double sure
# lib4bin takes the current folder as sharun when it is not in PATH and coreutils is the Rust one
export SHARUN="https://github.com/VHSgunzo/sharun/releases/latest/download/sharun-$ARCH"
cd Libre3DModeler
wget "https://raw.githubusercontent.com/VHSgunzo/sharun/refs/heads/main/lib4bin" -O ./lib4bin
chmod +x ./lib4bin
xvfb-run -a -- ./lib4bin -p -v -e -k -w \
  ../libre3dmodeler \
  /usr/lib/libpthread.so* \
  /usr/lib/librt.so* \
  /usr/lib/libstdc++.so* 
ln ./sharun ./AppRun 
./sharun -g
)

# Maybe the data folder is being read during initial run
# This lets the run complete with expected original locations and then
# copies it over afterwards using the below command
mv "$out"/data "$out"/Libre3DModeler/bin

wget "https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-$ARCH.AppImage" -O appimagetool
chmod +x ./appimagetool
./appimagetool --comp zstd \
	--mksquashfs-opt -Xcompression-level --mksquashfs-opt 22 \
	-n "$out"/Libre3DModeler "$out"/"$APP"-anylinux-"$ARCH".AppImage

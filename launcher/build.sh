#!/bin/sh
# Build GoTVRLauncher.exe with MinGW-w64 and assemble the runnable package in dist/GoTVRLauncher/.
#   sh build.sh                         -> launcher + UI, no mod payload (Install then reports "no mod files")
#   PAYLOAD=/path/to/build sh build.sh  -> also copies a matched mod set into dist/GoTVRLauncher/payload/
# PAYLOAD must contain xinput1_4.dll and GoTVR/GoTVRHost.exe (plus GoTVR/openxr_loader.dll and GoTVR/fonts/ if present).
set -e
cd "$(dirname "$0")"
CC=${CC:-x86_64-w64-mingw32-gcc}
CXX=${CXX:-x86_64-w64-mingw32-g++}
WINDRES=${WINDRES:-x86_64-w64-mingw32-windres}
OUT=dist/GoTVRLauncher
mkdir -p build "$OUT"
$WINDRES res/launcher.rc -O coff -o build/launcher.res
for f in miniz miniz_tdef miniz_tinfl miniz_zip; do
  $CC -O2 -c third_party/miniz/$f.c -Ithird_party/miniz -DMINIZ_NO_STDIO -DMINIZ_NO_TIME -o build/$f.o
done
$CXX -std=c++17 -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -DNTDDI_VERSION=0x0A000002 -O2 -municode -mwindows -static -static-libgcc -static-libstdc++ \
  -Ithird_party/webview2/include -Ithird_party/miniz -Ithird_party/openxr/include -Wall -Wno-unknown-pragmas \
  src/main.cpp build/miniz.o build/miniz_tdef.o build/miniz_tinfl.o build/miniz_zip.o build/launcher.res -o "$OUT/GoTVRLauncher.exe" \
  -lole32 -loleaut32 -lshell32 -luuid -ldwmapi -lbcrypt -ladvapi32 -luser32 -lgdi32 -lwinhttp -lsetupapi -lwintrust -lcrypt32
x86_64-w64-mingw32-strip "$OUT/GoTVRLauncher.exe" 2>/dev/null || true
cp third_party/webview2/x64/WebView2Loader.dll "$OUT/"
cp third_party/webview2/LICENSE.txt "$OUT/WebView2-LICENSE.txt"
cp third_party/miniz/LICENSE "$OUT/miniz-LICENSE.txt"
cp third_party/openxr/LICENSE.txt "$OUT/OpenXR-LICENSE.txt"

# UI: only what the launcher serves.
rm -rf "$OUT/ui"; mkdir -p "$OUT/ui/launcher/assets" "$OUT/ui/launcher/defaults" "$OUT/ui/fonts"
cp ui/index.html ui/app.js ui/native.js ui/launcher.css ui/theme.css ui/catalog.js ui/grab-mannequin.js ui/grab-zones.js ui/grab-zones.css ui/crash-report.js ui/guide.js "$OUT/ui/launcher/"
python3 ../tools/launcher_buglog.py "$OUT/ui/launcher"
cp ui/assets/* "$OUT/ui/launcher/assets/"
cp ui/defaults/owner-defaults.ini ui/defaults/owner-defaults.js "$OUT/ui/launcher/defaults/"
cp fonts/* "$OUT/ui/fonts/"

if [ -n "$PAYLOAD" ]; then
  test -f "$PAYLOAD/xinput1_4.dll" && test -f "$PAYLOAD/GoTVR/GoTVRHost.exe" || { echo "PAYLOAD needs xinput1_4.dll and GoTVR/GoTVRHost.exe" >&2; exit 1; }
  rm -rf "$OUT/payload"; mkdir -p "$OUT/payload/GoTVR"
  if [ -f "$PAYLOAD/HID.DLL" ]; then cp "$PAYLOAD/HID.DLL" "$OUT/payload/"; fi
  cp "$PAYLOAD/xinput1_4.dll" "$OUT/payload/"
  cp "$PAYLOAD/GoTVR/GoTVRHost.exe" "$OUT/payload/GoTVR/"
  [ -f "$PAYLOAD/GoTVR/openxr_loader.dll" ] && cp "$PAYLOAD/GoTVR/openxr_loader.dll" "$OUT/payload/GoTVR/"
  [ -d "$PAYLOAD/GoTVR/fonts" ] && cp -r "$PAYLOAD/GoTVR/fonts" "$OUT/payload/GoTVR/"
fi
echo "built $OUT"

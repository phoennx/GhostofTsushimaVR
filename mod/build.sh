#!/bin/sh
# Cross-builds GoTVR (xinput1_4.dll) with MinGW-w64 on Linux. Deps: MinHook (src), OpenXR SDK headers.
set -e
D=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
MH=${MH:-"$D/../deps/minhook"}; OXR=${OXR:-"$D/../deps/openxr/include"}
CC=${CC:-x86_64-w64-mingw32-gcc}; CXX=${CXX:-x86_64-w64-mingw32-g++}; STRIP=${STRIP:-x86_64-w64-mingw32-strip}
mkdir -p "$D/build"
WINDRES=${WINDRES:-x86_64-w64-mingw32-windres}
"$WINDRES" -I "$D/sounds" "$D/sounds/contact.rc" -O coff -o "$D/build/contact_sounds.o"
"$CC" -O2 -fms-extensions -c "$D/src/fragment_call.c" -o "$D/build/fragment_call.o"
for f in buffer hook trampoline hde/hde64; do "$CC" -O2 -c "$MH/src/$f.c" -I"$MH/include" -o "$D/build/$(basename $f).o"; done
"$CXX" "-ffile-prefix-map=$D=mod" -O2 -std=c++17 -Wall -Wno-unused-function -Wno-cast-function-type -fno-exceptions -fno-rtti -I"$MH/include" -I"$OXR" -c "$D/src/gotvr.cpp" -o "$D/build/gotvr.o"
"$CXX" -shared -static -static-libgcc -static-libstdc++ -o "$D/build/xinput1_4.dll" "$D/build/gotvr.o" "$D/build/fragment_call.o" "$D/build/"buffer.o "$D/build/"hook.o "$D/build/"trampoline.o "$D/build/"hde64.o "$D/src/exports.def" "$D/build/contact_sounds.o" -lole32 -lbcrypt -ldxgi -ldxguid -luuid -Wl,--enable-stdcall-fixup -Wl,--kill-at
"$STRIP" "$D/build/xinput1_4.dll"
# GoTVRHost.exe: owns the OpenXR session out of process
"$CXX" "-ffile-prefix-map=$D=mod" -O2 -std=c++17 -Wall -Wno-unused-function -Wno-cast-function-type -fno-exceptions -fno-rtti -municode -mwindows -I"$OXR" -o "$D/build/GoTVRHost.exe" "$D/src/host.cpp" -static -static-libgcc -static-libstdc++ -ld3d12 -ldxgi -ldxguid -luuid -lshell32 -ladvapi32 -lgdi32 -lgdiplus
"$STRIP" "$D/build/GoTVRHost.exe"

"$CC" -O2 -shared -static "$D/src/early_loader.c" "$D/src/early_loader_hid.def" -o "$D/build/HID.DLL"
"$STRIP" "$D/build/HID.DLL"

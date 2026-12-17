#!/bin/sh
# Optional game-backed self-test. Never launches the game; loads the test DLL under Wine.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
MH=${MH:-"$ROOT/deps/minhook"}; OXR=${OXR:-"$ROOT/deps/openxr/include"}
CC=${CC:-x86_64-w64-mingw32-gcc}; CXX=${CXX:-x86_64-w64-mingw32-g++}
: "${GOTVR_TEST_GAME_EXE:?Set GOTVR_TEST_GAME_EXE to the Windows/Wine path of your game executable}"
WD="$ROOT/build/quicktest"; mkdir -p "$WD"
"$CC" -O2 -fms-extensions -c "$ROOT/mod/src/fragment_call.c" -o "$WD/fragment_call.o"
for f in buffer hook trampoline hde/hde64; do
  "$CC" -O2 -c "$MH/src/$f.c" -I"$MH/include" -o "$WD/$(basename "$f").o"
done
"$CXX" -O1 -std=c++17 -DGOTVR_SELFTEST -w -fno-exceptions -fno-rtti -I"$MH/include" -I"$OXR" -shared -static -static-libgcc -static-libstdc++ "$ROOT/mod/src/gotvr.cpp" "$WD/fragment_call.o" "$WD/buffer.o" "$WD/hook.o" "$WD/trampoline.o" "$WD/hde64.o" -lbcrypt -ldxgi -ldxguid -luuid -o "$WD/gotvr_selftest.dll"
"$CC" "$ROOT/test/qt.c" -o "$WD/qt.exe"
cd "$WD"
wine qt.exe "${1:-}" "$GOTVR_TEST_GAME_EXE"

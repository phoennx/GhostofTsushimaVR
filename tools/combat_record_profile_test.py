"""Round-trip the real combat INI reader/writer in a private fixture for each game build."""
import argparse
import configparser
import os
from pathlib import Path
import subprocess
import tempfile


root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--compiler", type=Path, required=True)
args = parser.parse_args()
source = (root / "mod/src/gotvr.cpp").read_text(encoding="utf-8")
# The codec needs the record layout and INI keys. The runtime-only live
# candidate sampler between them depends on the full training dispatch.
record = (source[source.index("struct RecT {"):source.index("static u64 measuredKatanaMove(",source.index("struct RecT {"))]
          + source[source.index("static const wchar_t *const kRecKey[5]"):source.index("static int recFind(")])
start = source.index("static void recSave(int kind, const RecT &R) {")
codec = source[start:source.index("// 0.19.82 BLOCK RECORD", start)]
driver = r"""
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#define GOTVR_GAME_MODULE
#define GOTVR_SELFTEST
#include "game_layout.h"
using u8=uint8_t; using u32=uint32_t; using u64=uint64_t;
namespace fp { static std::atomic<int> rigKind{0}; }
static wchar_t g_dir[MAX_PATH];
static void logf(const char*, ...) {}
""" + record + codec + r"""
int main(int argc, char **argv) {
    if (argc != 5 || !GetCurrentDirectoryW(MAX_PATH, g_dir)) return 2;
    const int kind = std::atoi(argv[1]);
    const auto expected = (u32)std::strtoul(argv[2], nullptr, 10);
    const auto saveAs = (u32)std::strtoul(argv[3], nullptr, 10);
    if (game_layout::updated != (std::atoi(argv[4]) != 0)) return 3;
    recLoad(kind);
    if (recs[kind].ok != (expected != 0) || recs[kind].vtRva != expected) return 4;
    if (saveAs) {
        recs[kind].vtRva = saveAs;
        recSave(kind, recs[kind]);
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, L".\\gotvr.ini");
    }
    return 0;
}
"""
defaults = configparser.ConfigParser(strict=False, interpolation=None)
defaults.read(root / "mod/gotvr.ini", encoding="utf-8-sig")
keys = ("cbt_rec_light", "cbt_rec_heavy", "cbt_rec_light_dog", "cbt_rec_heavy_dog", "cbt_rec_blocked")
records = [(i, key, defaults["gotvr"][key]) for i, key in enumerate(keys) if key in defaults["gotvr"]]
assert len(records) >= 3 and all(value.startswith("5;") for _, _, value in records)
build = root / "build"
build.mkdir(exist_ok=True)
with tempfile.TemporaryDirectory(dir=build) as directory:
    folder = Path(directory)
    test = folder / "combat_record.cpp"
    test.write_text(driver, encoding="utf-8")
    exe = folder / "check.exe"
    cxx = args.compiler / "clang++.exe" if args.compiler.is_dir() else args.compiler
    subprocess.run([cxx, "-std=c++17", "-O2", "-static", "-I", root / "mod/src", test, "-o", exe], check=True)
    ini = folder / "gotvr.ini"
    builds = ((1782230973, 0x11F3B40), (1794302536, 0x1205B60))

    def exercise(stamp, kind, key, value, expected, save_as=0):
        ini.write_bytes(f"[gotvr]\r\n{key}={value}\r\n".encode("ascii"))
        subprocess.run([exe, str(kind), str(expected), str(save_as), str(int(stamp == builds[1][0]))],
                       cwd=folder, env=dict(os.environ, GOTVR_TEST_IMAGE_STAMP=str(stamp)), check=True)
        return ini.read_text(encoding="ascii").split("=", 1)[1].strip()

    for stamp, native in builds:
        for kind, key, value in records:
            saved = exercise(stamp, kind, key, value, native, native)
            assert saved == value, (stamp, key, "portable record changed")
    kind, key, value = records[0]
    parts = value.split(";")
    for stamp, native in builds:
        # Truncation at either side of a field boundary must leave the slot empty.
        for pos in (15, 16):
            truncated = parts[:pos] + [parts[pos][:-1]]
            exercise(stamp, kind, key, ";".join(truncated), 0)
        bad = parts.copy()
        bad[16] = bad[16][:11] + "z" + bad[16][12:]
        exercise(stamp, kind, key, ";".join(bad), 0)
    new_stamp, new_native = builds[1]
    unknown_class = 0x12340
    tagged = exercise(new_stamp, kind, key, value, new_native, unknown_class)
    assert tagged.startswith(f"6@{new_stamp};") and tagged.split(";")[11] == str(unknown_class)
    exercise(new_stamp, kind, key, tagged, unknown_class)
    exercise(builds[0][0], kind, key, tagged, 0)
print(f"PASS saved combat records: {len(records)} original profiles round-trip byte for byte on both builds, "
      "damaged records refused, newly learned classes confined to their build")

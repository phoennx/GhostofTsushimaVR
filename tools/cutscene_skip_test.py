"""Check the cutscene hold-to-skip timing (mod/src/cutscene_skip.h)."""
from pathlib import Path
import argparse
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler', type=Path, required=True)
a = p.parse_args()

test = r'''
#include "cutscene_skip.h"
#include <cstdio>
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
int main() {
    using cutscene_skip::Hold; uint32_t p = 0;
    { Hold h; bool any = false;   // held under two seconds: A held back, the ring fills
      for (uint64_t t = 1000; t < 2990; t += 10) { any |= h.step(true, true, t, 2000, p); }
      CHECK(!any && p > 980 && p < 1000);
      CHECK(h.step(true, true, 3000, 2000, p) && p == 1000);              // full: the tap
      CHECK(!h.step(true, true, 3150, 2000, p) && p == 1000);             // the gap
      CHECK(h.step(true, false, 3300, 2000, p) && p == 1000);             // then held for the game, released or not
      CHECK(h.step(true, false, 6200, 2000, p));
      CHECK(!h.step(true, true, 6300, 2000, p) && p == 0);                // done; a button still down must be released
      CHECK(!h.step(true, true, 9000, 2000, p) && p == 0 && h.forward);   // fast-forward until the scene ends
      h.step(false, false, 9100, 2000, p); CHECK(!h.forward); }
    { Hold h;   // a quick tap reaches the game on release
      h.step(true, true, 1000, 2000, p); h.step(true, true, 1100, 2000, p);
      CHECK(h.step(true, false, 1150, 2000, p) && p == 0);
      CHECK(h.step(true, false, 1240, 2000, p));
      CHECK(!h.step(true, false, 1260, 2000, p)); }
    { Hold h;   // a long release before the end: nothing
      h.step(true, true, 1000, 2000, p);
      CHECK(!h.step(true, false, 2500, 2000, p) && p == 0);
      CHECK(!h.step(true, false, 2550, 2000, p) && !h.forward); }
    { Hold h;   // A down when the scene starts: no skip until released
      h.step(false, true, 1000, 2000, p);
      CHECK(!h.step(true, true, 1100, 2000, p) && p == 0);
      CHECK(!h.step(true, true, 4000, 2000, p) && p == 0);
      h.step(true, false, 4100, 2000, p);
      h.step(true, true, 4200, 2000, p); CHECK(p >= 1); }
    { Hold h;   // the scene ends mid-hold: reset
      h.step(true, true, 1000, 2000, p);
      CHECK(!h.step(false, true, 2000, 2000, p) && p == 0);
      CHECK(!h.step(true, false, 2100, 2000, p) && p == 0); }
    { Hold h; CHECK(!h.step(true, true, 1000, 0, p) && p == 0); }          // 0 = off
    { cutscene_skip::Playback b{10.0f, 10.0f};   // the scene's time: steps multiplied, jumps taken as they are
      CHECK(b.step(10.1f, 20.0f) > 11.99f && b.out < 12.01f);
      CHECK(b.step(10.2f, 20.0f) > 13.99f && b.out < 14.01f);
      CHECK(b.step(3.0f, 20.0f) == 3.0f);                                   // a new clip
      CHECK(b.step(30.0f, 20.0f) == 30.0f); }                               // a seek
    std::printf(fails ? "cutscene_skip: FAIL\n" : "cutscene_skip: PASS\n");
    return fails ? 1 : 0;
}
'''

compiler = a.compiler / 'clang++.exe' if a.compiler.is_dir() else a.compiler
with tempfile.TemporaryDirectory() as d:
    cpp = Path(d) / 'cutscene_skip_test.cpp'
    exe = Path(d) / 'cutscene_skip_test.exe'
    cpp.write_text(test)
    subprocess.run([str(compiler), '-std=c++17', '-O2', '-Wall', '-static', '-I', str(root / 'mod/src'), str(cpp), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)

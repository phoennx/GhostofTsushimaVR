"""Build and run the duel strike rhythm regression without loading the game."""
import argparse
import subprocess
from pathlib import Path

root = Path(__file__).resolve().parents[1]
ap = argparse.ArgumentParser()
ap.add_argument('--compiler', type=Path, required=True)
ap.add_argument('--out', type=Path, required=True)
args = ap.parse_args()
args.out.mkdir(parents=True, exist_ok=True)

# The C++ test repeats two decisions made by the game. Stop if they moved.
game = (root/'mod/src/gotvr.cpp').read_text(encoding='utf8')
for line in ('contactSamples.rhythm.active(now) || contactSamples.rhythm.rejected(h[k].stroke)',
             'rhythm.refuse(cbt::physicalStroke.load());'):
    assert game.count(line) == 1, line

exe = args.out/'duel-strike-rhythm.exe'
subprocess.run([str(args.compiler/'clang++.exe'), '-std=c++17', '-O2', '-static', '-I'+str(root/'mod/src'),
                str(root/'tools/duel_strike_rhythm_test.cpp'), '-o', str(exe)], check=True)
subprocess.run([str(exe)], check=True)

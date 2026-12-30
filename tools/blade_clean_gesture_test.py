"""Exercise the production gesture producer and game-thread cosmetic consumer."""
import argparse
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler', type=Path, required=True)
parser.add_argument('--output', type=Path, default=root/'build'/'blade-clean-gesture')
args = parser.parse_args()
args.output.mkdir(parents=True, exist_ok=True)
compiler = args.compiler/'clang++.exe' if args.compiler.is_dir() else args.compiler
source = root/'mod'/'src'
adapter = (source/'blade_clean_game.inc').read_text()
for forbidden in ('requestChord', 'sendAttack', 'setMode', 'kNativeCleanSheathAction',
                  'railShift', 'ap.pos', 'retainedDraw', 'launchAction', 'wristDone', 'clean_flick', 'cleanFlickCfg'):
    assert forbidden not in adapter, forbidden
game=(source/'gotvr.cpp').read_text()
assert 'cosmeticBladeGesture(ap,uc,gc,tc,bOk,fo.bladeHeld)' in game
assert 'blade_flick' not in game and 'cleanFlickCfg' not in (source/'vrinput.h').read_text()
assert 'clean_flick' not in (source/'wipe.h').read_text()
assert 'kNativeCleanSheathAction' in game and 'combat_policy::physicalSheath(' in game
tick=(source/'tutorial_frozen_pose_game.inc').read_text().split('static void tickStart(){',1)[1]
assert tick.index('katanaTick();') < tick.index('swd::drainCosmeticBladeGesture();',tick.index('katanaTick();'))
exe = args.output/'blade-clean-gesture.exe'
subprocess.run([str(compiler), '-std=c++17', '-O2', '-static', '-I'+str(source),
                str(root/'tools'/'blade_clean_gesture_test.cpp'), '-o', str(exe)], check=True)
subprocess.run([str(exe)], check=True)

motion = args.output/'blade-clean-motion.exe'
subprocess.run([str(compiler), '-std=c++17', '-O2', '-static', '-I'+str(source),
                str(root/'tools'/'blade_clean_motion_test.cpp'), '-o', str(motion)], check=True)
subprocess.run([str(motion)], check=True)

steel = args.output/'wipe-steel.exe'
subprocess.run([str(compiler), '-std=c++17', '-O2', '-static', '-I'+str(source),
                str(root/'tools'/'wipe_steel_test.cpp'), '-o', str(steel)], check=True)
subprocess.run([str(steel)], check=True)

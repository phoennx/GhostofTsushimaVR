"""Run the existing strike tests that share the duel strike headers, unmodified.

build_combat_checks.py runs these too, together with the whole combat suite.
"""
import argparse
import subprocess
from pathlib import Path

root = Path(__file__).resolve().parents[1]
ap = argparse.ArgumentParser()
ap.add_argument('--compiler', type=Path, required=True)
ap.add_argument('--out', type=Path, required=True)
args = ap.parse_args()
args.out.mkdir(parents=True, exist_ok=True)

failed = []
for name in ('repeated_arc_test', 'wounded_contact_test', 'combat_contact_identity_test',
             'melee_sweep_test', 'melee_two_enemies_test', 'melee_unhit_test', 'melee_stopped_cut_test'):
    exe = args.out/(name+'.exe')
    subprocess.run([str(args.compiler/'clang++.exe'), '-std=c++17', '-O2', '-static', '-I'+str(root/'mod/src'),
                    str(root/'tools'/(name+'.cpp')), '-o', str(exe)], check=True)
    code = subprocess.run([str(exe)], cwd=args.out).returncode
    print(name, 'exit', code, flush=True)
    if code:
        failed.append(name)
if failed:
    raise SystemExit('Failed: '+', '.join(failed))

"""Build the mod and host without installing or launching anything.

Windows: python tools/build.py --compiler <llvm-mingw>/bin
Linux: python3 tools/build.py (requires MinGW-w64 in PATH)
"""
import argparse
import os
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler', type=Path, help='llvm-mingw bin directory')
parser.add_argument('--output', type=Path)
profile = parser.add_mutually_exclusive_group()
profile.add_argument('--scripted-observer', action='store_true', help='build the isolated flat observer DLL')
profile.add_argument('--isolated-vr-test', action='store_true', help='build a DLL that only reads the GoTVR-vr-test profile')
args = parser.parse_args()
if (args.scripted_observer or args.isolated_vr_test) and args.output is None:
    parser.error('diagnostic builds require a separate --output directory')
out = (args.output or root / 'mod/build').resolve()
out.mkdir(parents=True, exist_ok=True)
if args.compiler and os.name == 'nt':
    cc, cxx = str(args.compiler.resolve() / 'clang.exe'), str(args.compiler.resolve() / 'clang++.exe')
elif args.compiler:   # llvm-mingw on Linux: the target-prefixed drivers (the plain ones build for the host)
    cc, cxx = (str(args.compiler.resolve() / ('x86_64-w64-mingw32-' + n)) for n in ('clang', 'clang++'))
else:
    cc, cxx = os.environ.get('CC', 'x86_64-w64-mingw32-gcc'), os.environ.get('CXX', 'x86_64-w64-mingw32-g++')
mh = Path(os.environ.get('MH', root / 'deps/minhook')).resolve()
oxr = Path(os.environ.get('OXR', root / 'deps/openxr/include')).resolve()
env = os.environ.copy()
env['TEMP'] = env['TMP'] = str(out)

def run(*argv):
    subprocess.run([str(a) for a in argv], check=True, cwd=root, env=env)

# Bundle the collision recordings in each DLL so isolated, normal and standalone installs share them.
sound_dir = root / 'mod/sounds'
if args.compiler:
    rc = args.compiler.resolve() / ('windres.exe' if os.name == 'nt' else 'x86_64-w64-mingw32-windres')
else:
    rc = os.environ.get('WINDRES', 'x86_64-w64-mingw32-windres')
audio_obj = out / 'contact_sounds.o'
run(rc, '-I', sound_dir, sound_dir / 'contact.rc', '-O', 'coff', '-o', audio_obj)
objects = [audio_obj]
effect_obj = out / 'fragment_call.o'
run(cc, '-O2', '-fms-extensions', '-c', root / 'mod/src/fragment_call.c', '-o', effect_obj)
objects.append(effect_obj)
for name in ('buffer', 'hook', 'trampoline', 'hde/hde64'):
    obj = out / (Path(name).name + '.o')
    run(cc, '-O2', '-c', mh / 'src' / (name + '.c'), '-I' + str(mh / 'include'), '-o', obj)
    objects.append(obj)
common = ['-ffile-prefix-map=' + str(root) + '=.', '-O2', '-std=c++17', '-w', '-fno-exceptions', '-fno-rtti', '-static', '-I' + str(oxr)]
test_define = []
if args.scripted_observer:
    test_define = ['-DGOTVR_SCRIPTED_OBSERVER']
elif args.isolated_vr_test:
    test_define = ['-DGOTVR_ISOLATED_VR_TEST']
run(cxx, *common, *test_define, '-shared', '-I' + str(mh / 'include'), 'mod/src/gotvr.cpp', *objects,
    root / 'mod/src/exports.def', '-lbcrypt', '-ldxgi', '-ldxguid', '-luuid', '-lole32', '-o', out / 'xinput1_4.dll')
run(cxx, *common, '-municode', '-mwindows', 'mod/src/host.cpp', '-ld3d12', '-ldxgi', '-ldxguid',
    '-luuid', '-lshell32', '-ladvapi32', '-lgdi32', '-lgdiplus', '-o', out / 'GoTVRHost.exe')
# The early loader (HID.DLL beside the game): loads GoTVR before the game creates its swapchain.
run(cc, '-O2', '-shared', '-static', root / 'mod/src/early_loader.c', root / 'mod/src/early_loader_hid.def', '-o', out / 'HID.DLL')
print('Built DLL and host in', out, '(not installed).')

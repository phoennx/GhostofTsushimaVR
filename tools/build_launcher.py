"""Build/package the current launcher on Windows without installing or launching it."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import zipfile
import launcher_buglog

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler', type=Path, required=True)
parser.add_argument('--output', type=Path, default=root / 'launcher/dist/GoTVRLauncher')
parser.add_argument('--buglog', type=Path, help='UTF-8 GIT-BUGLOG.txt for page one of First steps (auto-detected in the owner checkout)')
parser.add_argument('--tests', action='store_true', help='run isolated native tests against fixtures')
parser.add_argument('--test-dir', type=Path, help='parent for temporary fixture game folders, useful for long Windows checkout paths')
parser.add_argument('--cheeky-runtime', type=Path, help='package the verified v0.6.3 GoTVR runtime (afw3: AFW, native stereo and center motion)')
parser.add_argument('--payload', type=Path, help='a matched mod set to install from the launcher: xinput1_4.dll and GoTVR/GoTVRHost.exe (plus GoTVR/openxr_loader.dll and GoTVR/fonts/ when present)')
parser.add_argument('--release-tag', default='', help='the GitHub release this build is published as (shown in the launcher; the release workflow sets it)')
parser.add_argument('--release-commit', default='', help='the commit the release was built from')
parser.add_argument('--single-exe', type=Path, help='also write one self-contained GoTVRLauncher.exe to this path: the whole package embedded, unpacked on first start')
args = parser.parse_args()
if args.cheeky_runtime:
    digest = hashlib.sha256(args.cheeky_runtime.read_bytes()).hexdigest()
    if digest != '2a6a84ba82054d49d172b496f81fc47d39e079768ca225d8f1b8b477fe196c22':
        parser.error('--cheeky-runtime does not match the verified patched runtime')
src = root / 'launcher'
import re
expected_defaults = re.search(r'kOwnerDefaultsSha = "([a-f0-9]{64})"', (src / 'src/services.h').read_text())
if not expected_defaults or hashlib.sha256((src / 'ui/defaults/owner-defaults.ini').read_bytes()).hexdigest() != expected_defaults.group(1):
    parser.error('Owner defaults do not match their declared checksum; preserve the original bytes before packaging.')
out = args.output.resolve()
obj = root / 'build/launcher-native'
out.mkdir(parents=True, exist_ok=True)
obj.mkdir(parents=True, exist_ok=True)
env = dict(os.environ, TEMP=str(obj), TMP=str(obj))
import re
if not re.fullmatch(r'[A-Za-z0-9._-]{0,64}', args.release_tag) or not re.fullmatch(r'[0-9a-f]{0,40}', args.release_commit):
    parser.error('--release-tag / --release-commit: plain characters only')
tools = args.compiler.resolve()
if (tools / 'clang.exe').is_file():   # llvm-mingw on Windows
    cc, cxx, rc = tools / 'clang.exe', tools / 'clang++.exe', tools / 'llvm-windres.exe'
else:                                 # llvm-mingw on Linux: the target-prefixed drivers
    cc, cxx, rc = (tools / ('x86_64-w64-mingw32-' + n) for n in ('clang', 'clang++', 'windres'))

def run(*command):
    subprocess.run([str(x) for x in command], cwd=src, env=env, check=True)

includes = ['-Ithird_party/webview2/include', '-Ithird_party/miniz', '-Ithird_party/openxr/include']
objects = []
for name in ('miniz', 'miniz_tdef', 'miniz_tinfl', 'miniz_zip'):
    target = obj / (name + '.o')
    run(cc, '-O2', '-c', f'third_party/miniz/{name}.c', '-Ithird_party/miniz',
        '-DMINIZ_NO_STDIO', '-DMINIZ_NO_TIME', '-o', target)
    objects.append(target)
run(rc, 'res/launcher.rc', '-O', 'coff', '-o', obj / 'launcher.res')
common = ['-std=c++17', '-O2', '-static', '-D_WIN32_WINNT=0x0A00', '-DWINVER=0x0A00',
          '-DNTDDI_VERSION=0x0A000002', *includes,
          f'-DGOTVR_RELEASE_TAG="{args.release_tag}"', f'-DGOTVR_RELEASE_COMMIT="{args.release_commit}"']
libs = ['-lole32', '-loleaut32', '-lshell32', '-luuid', '-ldwmapi', '-lbcrypt', '-ldxgi',
        '-ladvapi32', '-luser32', '-lgdi32', '-lwinhttp', '-lsetupapi', '-lwintrust', '-lcrypt32']
run(cxx, *common, '-municode', '-mwindows', 'src/main.cpp', *objects,
    obj / 'launcher.res', '-o', out / 'GoTVRLauncher.exe', *libs)
loader = src / 'third_party/webview2/x64/WebView2Loader.dll'
if not loader.is_file():
    raise SystemExit('Fetch the verified WebView2 loader with tools/fetch_webview2.py first.')
shutil.copy2(loader, out / loader.name)
shutil.copy2(src / 'third_party/webview2/LICENSE.txt', out / 'WebView2-LICENSE.txt')
shutil.copy2(src / 'third_party/miniz/LICENSE', out / 'miniz-LICENSE.txt')
shutil.copy2(src / 'third_party/openxr/LICENSE.txt', out / 'OpenXR-LICENSE.txt')
# The embedded mod statically links MinHook and ships the Khronos loader/fonts.
# Keep their distribution notices with the single-executable package too.
shutil.copytree(root / 'mod/licenses', out / 'mod-licenses', dirs_exist_ok=True)
for component, name in (('tsushimavr', 'TsushimaVR'), ('cyberpunk-vr', 'CyberpunkVR')):
    shutil.copy2(root / 'mod/src/third_party' / component / 'LICENSE',
                 out / 'mod-licenses' / (name + '-LICENSE.txt'))
ui = out / 'ui/launcher'
ui.mkdir(parents=True, exist_ok=True)
for name in ('index.html', 'app.js', 'native.js', 'launcher.css', 'theme.css', 'catalog.js',
             'grab-mannequin.js', 'grab-zones.js', 'grab-zones.css', 'crash-report.js', 'guide.js'):
    shutil.copy2(src / 'ui' / name, ui / name)
launcher_buglog.build(ui, args.buglog)
shutil.copytree(src / 'ui/assets', ui / 'assets', dirs_exist_ok=True)
(ui / 'defaults').mkdir(exist_ok=True)
for name in ('owner-defaults.ini', 'owner-defaults.js'):
    shutil.copy2(src / 'ui/defaults' / name, ui / 'defaults' / name)
shutil.copytree(src / 'fonts', out / 'ui/fonts', dirs_exist_ok=True)
if args.cheeky_runtime:
    companion = out / 'cheeky-afw'
    companion.mkdir(exist_ok=True)
    shutil.copy2(args.cheeky_runtime, companion / 'CheekyFoveatedDLSSRuntime.dll')
    sources = root / 'mod/src/third_party/cheeky-afw'
    for name in ('LICENSE', 'BUILD.txt', 'v0.6.3-gotvr-afw2.patch', 'host_afw_api.hpp', 'host_afw_context.hpp'):
        shutil.copy2(sources / name, companion / name)
if args.payload:
    payload = args.payload.resolve()
    if not (payload / 'xinput1_4.dll').is_file() or not (payload / 'GoTVR/GoTVRHost.exe').is_file():
        raise SystemExit('--payload needs xinput1_4.dll and GoTVR/GoTVRHost.exe')
    target = out / 'payload'
    if target.exists():
        shutil.rmtree(target)
    (target / 'GoTVR').mkdir(parents=True)
    shutil.copy2(payload / 'xinput1_4.dll', target / 'xinput1_4.dll')
    shutil.copy2(payload / 'GoTVR/GoTVRHost.exe', target / 'GoTVR/GoTVRHost.exe')
    if (payload / 'HID.DLL').is_file():   # the early loader (mod/src/early_loader.c)
        shutil.copy2(payload / 'HID.DLL', target / 'HID.DLL')
    if (payload / 'GoTVR/openxr_loader.dll').is_file():
        shutil.copy2(payload / 'GoTVR/openxr_loader.dll', target / 'GoTVR/openxr_loader.dll')
    if (payload / 'GoTVR/fonts').is_dir():
        shutil.copytree(payload / 'GoTVR/fonts', target / 'GoTVR/fonts')
# The reviewed runtime is an application component, never a standalone release.
dlss = root / 'DLSS'
if hashlib.sha256((dlss/'nvngx_dlss.dll').read_bytes()).hexdigest() != '3975567b8943c53acce397f2b72380092f84f162d00b0d2c7d08a1025c563983':
    raise SystemExit('Unexpected DLSS runtime. Expected GoTVR 310.9.1.')
(out/'DLSS').mkdir(exist_ok=True)
for name in ('nvngx_dlss.dll','NVIDIA-LICENSE.txt','README.md'):
    shutil.copy2(dlss/name, out/'DLSS'/name)
(out/'DLSS/legacy').mkdir(exist_ok=True)
for name, digest in {
    'nvngx_dlss.dll':'8bea8eee99861d0cdc9b8b90e1fb915f5d96750c2d575ed8d2417452105581df',
    'NVIDIA-LICENSE.txt':'21b5daec892b12bea692e66bc8fe45cf5902ccaf3a7b831e78050d8859881c37',
}.items():
    legacy_file = dlss/'legacy'/name
    if hashlib.sha256(legacy_file.read_bytes()).hexdigest() != digest:
        raise SystemExit('Unexpected DLSS 3.7.0 component: ' + name)
    shutil.copy2(legacy_file,out/'DLSS/legacy'/name)
if args.single_exe:
    # One file to hand out: the package above (everything but the exe) as a ZIP resource; src/bundle.h unpacks it on first start.
    single = args.single_exe.resolve()
    bundle = obj / 'bundle.zip'
    names = sorted(p for p in out.rglob('*') if p.is_file() and p.name != 'GoTVRLauncher.exe')
    with zipfile.ZipFile(bundle, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for p in names:
            info = zipfile.ZipInfo(p.relative_to(out).as_posix(), date_time=(2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            z.writestr(info, p.read_bytes())
    rc_text = (src / 'res/launcher.rc').read_text(encoding='utf-8') + '\n100 RCDATA "' + bundle.as_posix() + '"\n'
    single_rc = obj / 'launcher_single.rc'
    single_rc.write_text(rc_text, encoding='utf-8')
    subprocess.run([str(rc), '-I', str(src / 'res'), str(single_rc), '-O', 'coff', '-o', str(obj / 'launcher_single.res')], cwd=src / 'res', env=env, check=True)
    single.parent.mkdir(parents=True, exist_ok=True)
    run(cxx, *common, '-municode', '-mwindows', 'src/main.cpp', *objects,
        obj / 'launcher_single.res', '-o', single, *libs)
    print(f'Single-file launcher written to {single} ({single.stat().st_size:,} bytes; {len(names)} files embedded).')
if args.tests:
    run(sys.executable, root / 'tools/launcher_buglog_test.py')
    runner = [] if os.name == 'nt' else ['wine']   # the tests are Windows programs
    test_parent = args.test_dir.absolute() if args.test_dir else obj
    test_parent.mkdir(parents=True, exist_ok=True)
    tests = Path(tempfile.mkdtemp(prefix='tests-', dir=test_parent))
    shutil.copytree(ui / 'defaults', tests / 'ui/launcher/defaults')
    run(sys.executable, 'tests/make_test_zips.py', tests / 'zips')
    run(cxx, '-shared', '-static', 'tests/ofxr_exports_fixture.cpp', '-o', tests / 'ofxr-fixture.dll')
    for name in ('ini_test', 'cheeky_center_save_test', 'svc_test', 'gamegfx_test', 'companions_test', 'update_test', 'update_order_test', 'report_test', 'webview_setup_test', 'uninstall_test'):
        exe = tests / (name + '.exe')
        unicode = [] if name in ('ini_test', 'update_order_test') else ['-municode']
        run(cxx, *common, '-DGOTVR_TEST_STATE', *unicode, f'tests/{name}.cpp', *objects, '-o', exe, *libs)
        extra = [tests / 'cheeky-center'] if name == 'cheeky_center_save_test' else []
        run(*runner, exe, *extra)
print(f'Launcher built at {out}; not installed or launched.')

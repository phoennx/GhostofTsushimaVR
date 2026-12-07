"""Build the manual download from the very same files as the launcher."""
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
import sys

package, out = map(Path, sys.argv[1:3])
payload = package / 'payload'
files = {'GoTVRLauncher.exe': out / 'GoTVRLauncher.exe'}
for name in ('xinput1_4.dll', 'HID.DLL', 'GoTVR/GoTVRHost.exe', 'GoTVR/openxr_loader.dll'):
    files[name] = payload / name
for item in (payload / 'GoTVR/fonts').glob('*.ttf'):
    files['GoTVR/fonts/' + item.name] = item
assert any(name.endswith('.ttf') for name in files)
files['GoTVR/fonts/OFL.txt'] = payload / 'GoTVR/fonts/OFL.txt'
for item in (package / 'mod-licenses').glob('*.txt'):
    files['GoTVR/licenses/' + item.name] = item
assert len([n for n in files if n.startswith('GoTVR/licenses/')]) >= 8
files['GoTVR/gotvr.ini'] = package / 'ui/launcher/defaults/owner-defaults.ini'
instructions = """GoTVR

Run Ghost of Tsushima DIRECTOR'S CUT once without the mod and quit.
Extract these files beside GhostOfTsushima.exe. When updating, keep your
existing GoTVR/gotvr.ini. Open GoTVRLauncher.exe and read First steps.
Start with Native Stereo. Use the launcher to change graphics settings.

VR ambient occlusion defaults to experimental XeGTAO when no value is saved, including on upgrades. Your explicit selection is preserved. Switch it off under Graphics if shading shows through your hands.

Help and known issues
https://github.com/YouBungy/GhostofTsushimaVR/releases/latest
"""
target = out / 'GoTVR-Manual.zip'
with ZipFile(target, 'w', ZIP_DEFLATED, compresslevel=9) as z:
    for name, path in sorted(files.items()):
        z.write(path, name)
    z.writestr('README.txt', instructions)
with ZipFile(target) as z:
    assert z.testzip() is None and len(z.namelist()) == len(files) + 1
    for name, path in files.items():
        assert z.read(name) == path.read_bytes()


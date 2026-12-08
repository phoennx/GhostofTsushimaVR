"""Check the complete proposed Git tree, including staged blobs, before publication."""
import argparse
import hashlib
import re
import subprocess
from pathlib import PurePosixPath

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--all', action='store_true', help='scan entire index (also the default)')
parser.add_argument('--revision', help='scan a committed tree instead of the index')
args = parser.parse_args()

def git(*argv):
    return subprocess.check_output(['git', *argv])

entries = []
if args.revision:
    records = git('ls-tree', '-r', '-z', args.revision).split(b'\0')
    for record in records:
        if not record:
            continue
        meta, name = record.split(b'\t', 1)
        mode, kind, oid = meta.split()
        entries.append((name.decode('utf-8'), oid.decode(), mode.decode()))
else:
    for record in git('ls-files', '--stage', '-z').split(b'\0'):
        if not record:
            continue
        meta, name = record.split(b'\t', 1)
        mode, oid, stage = meta.split()
        if stage != b'0':
            raise SystemExit('Resolve index conflicts before publishing.')
        entries.append((name.decode('utf-8'), oid.decode(), mode.decode()))

bad_extensions = {'.log', '.jpg', '.jpeg', '.gif', '.mp4', '.zip', '.dll', '.exe', '.bak', '.o', '.obj', '.pdb', '.bin', '.pyc'}
bad_dirs = {'receipts', 'third-partymods', '.tools', 'build', 'dist', 'release', 'installed_build', '__pycache__'}
# Names that belong to the owner's own PC are kept as salted SHA-256 digests, so this public file does not spell them out.
# A line is scanned as runs of letters and digits; a run, or two runs joined by one hyphen, that hashes to an entry is a finding.
private_digests = {'7e61cc5c626ff37eab85b30fddcbe70d74c200d25e097a43f1795461db5fb7dc', '75d945a35c53be793619cefc5959811f5b577f2524289b65a552276e70a6de47'}
private_lengths = {5, 15}
runs = re.compile(r'[A-Za-z0-9]+')
def private_word(line):
    previous = None
    for m in runs.finditer(line):
        candidates = [m.group()]   # a single name exactly as written (an identifier that differs in case is not it)
        if previous is not None and line[previous.end():m.start()] == '-':
            candidates.append((previous.group() + '-' + m.group()).lower())
        for c in candidates:
            if len(c) in private_lengths and hashlib.sha256(('gotvr-publish:' + c).encode()).hexdigest() in private_digests:
                return True
        previous = m
    return False
private = re.compile(r'(?i:[a-z]:[\\/]+Users[\\/]|E:[\\/]+Steam' + r'Library)')
email = re.compile(r'[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}')
# Only the four reviewed README images may pass outside runtime asset paths.
readme_images = {
    'docs/images/gotvr.png': '312c351b79a58424070c8064c36f7bc688bf73b3a5fbca6edc6ad2c04702f196',
    'docs/images/jogaku.png': 'd46e218a8617e6b2552b12762c2ea2544882947d1aa109b2a761584f91947b54',
    'docs/images/duel.png': 'fedaa15fb55be6c1ea180c97ef5da4dcd77052a606ba0c35d6f468ad8576d6b6',
    'docs/images/tengu.png': '0618b0ea071c13a6dff55b5e4b354c99089832793e99ae835e6a9faca92a74f4',
}
errors = []
proc = subprocess.Popen(['git', 'cat-file', '--batch'], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
total_bytes = 0
for name, oid, mode in entries:
    p = PurePosixPath(name)
    parts = [x.lower() for x in p.parts]
    asset = name in readme_images or name.startswith(('ui-kit/', 'launcher/res/', 'launcher/ui/assets/', 'launcher/fonts/', 'mod/install/GoTVR/fonts/'))
    # These are fixed product inputs. Diagnostic images and recordings stay local.
    cover = name == 'launcher/ui/assets/castle-shimura.jpg'
    sound = bool(re.fullmatch(r'mod/sounds/(blade|hand|scabbard)_(wood|metal|ground|stone|generic)_[01]\.wav', name))
    # Exact, signed Super Resolution component of the launcher. All other PE files stay blocked.
    dlss_runtime = name in ('DLSS/nvngx_dlss.dll','DLSS/legacy/nvngx_dlss.dll')
    forbidden = ((p.suffix.lower() in bad_extensions and not cover and not dlss_runtime) or any(x in bad_dirs or x.startswith(('handoff', 'gpthandoff')) for x in parts)
                 or 'handoff' in p.name.lower() or p.name == 'near.txt' or p.name.startswith('afwcap_')
                 or name.startswith(('docs/night_', 're/out/', 'docs/zdiff/', 'ui-kit/launcher/previews/'))
                 or (p.suffix.lower() in {'.png', '.webp'} and not asset))
    if forbidden:
        errors.append(name + ': diagnostic, binary or handoff path')
    if mode not in {'100644', '100755'}:
        errors.append(name + ': unsupported link/submodule; audit separately')
        continue
    proc.stdin.write((oid + '\n').encode()); proc.stdin.flush()
    header = proc.stdout.readline().split()
    if len(header) != 3 or header[1] != b'blob':
        raise SystemExit('Cannot read indexed blob: ' + name)
    size = int(header[2]); data = proc.stdout.read(size); proc.stdout.read(1)
    total_bytes += size
    if dlss_runtime or name in ('DLSS/NVIDIA-LICENSE.txt','DLSS/legacy/NVIDIA-LICENSE.txt'):
        approved = ('3975567b8943c53acce397f2b72380092f84f162d00b0d2c7d08a1025c563983' if dlss_runtime else
                    'd4216e39ebef5f9b50a6712ebb37beeb5379862a67733a9999c651f21592aaf0')
        if name.startswith('DLSS/legacy/'):
            approved = ('8bea8eee99861d0cdc9b8b90e1fb915f5d96750c2d575ed8d2417452105581df' if dlss_runtime else
                        '21b5daec892b12bea692e66bc8fe45cf5902ccaf3a7b831e78050d8859881c37')
        if hashlib.sha256(data).hexdigest() != approved:
            errors.append(name + ': unreviewed NVIDIA payload')
        continue
    if name in readme_images and hashlib.sha256(data).hexdigest() != readme_images[name]:
        errors.append(name + ": unreviewed README image")
    if cover and hashlib.sha256(data).hexdigest() != "cc64f46dc8d953b6aa49e5621365f5cb5e864a082ff7501ed8230462e8e35804":
        errors.append(name + ': unreviewed launcher background')
    if sound and data[:4] == b'RIFF' and data[8:12] == b'WAVE' and len(data) < 1000000:
        asset = True
    if data.startswith((b'MZ', b'\x7fELF')):
        errors.append(name + ': executable content')
    if b'\0' in data:
        if not asset:
            errors.append(name + ': binary content outside runtime asset directories')
        continue
    text = data.decode('utf-8', errors='replace')
    for number, line in enumerate(text.splitlines(), 1):
        # Preserve upstream author credits in the pinned miniz sources.
        vendor_credit = name in {'launcher/third_party/miniz/miniz.h', 'launcher/third_party/miniz/miniz_tdef.c'}
        if private.search(line) or private_word(line) or (email.search(line) and not vendor_credit):
            errors.append(f'{name}:{number}: private path, identity or email (content withheld)')
proc.stdin.close(); proc.wait()
if errors:
    print('\n'.join(errors))
    raise SystemExit(f'Publication blocked: {len(errors)} finding(s).')
print(f'Publication check passed: {len(entries)} files, {total_bytes:,} bytes; no forbidden paths or private text found.')

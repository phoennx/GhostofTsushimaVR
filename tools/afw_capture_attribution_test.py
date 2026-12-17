"""Verify AFW_INPUT against portable capture-v1 fixtures. No headset, game or live capture required."""
import argparse
import os
from pathlib import Path
import re
import struct
import subprocess

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
a = p.parse_args()
base = Path(__file__).resolve().parents[1]
out = a.output.resolve()
out.mkdir(parents=True, exist_ok=True)
exe = out / 'afwscore.exe'
env = {k:v for k,v in os.environ.items() if not k.startswith('AFW_')}
env.update(AFW_HDRONLY='1', TMP=str(out), TEMP=str(out))
src = base / 'mod/src'
shared = (src / 'gotvr_shared.h').read_text(encoding='utf-8')
assert re.search(r'GV_SLOT_AFW_SECOND\s*=\s*256u;', shared)
subprocess.run([str(a.compiler.resolve()), '-std=c++17', '-O2', '-static', '-I'+str(src),
                str(base / 'tools/afwscore/afwscore.cpp'), '-o', str(exe)], check=True, env=env)
tested = 0

def check(*, eye=0, second=True, tag=101, host=1902, ticket=203, own=202, older=200,
          old=False, good=True, has_b=True, entry=3, afw=True, mode=4, bad_depth=False,
          bad_id=False, offset=.375):
    global tested
    header = bytearray(272)
    struct.pack_into('<8s9I', header, 0, b'GVAFWCAP', 1, 3, 1, 1, 1, 28, mode, afw, 0)
    struct.pack_into('<I', header, 144, host)

    def image(e, frame, phase, stamp, ok=True):
        data = bytearray(168)
        struct.pack_into('<4IQ', data, 0, e, 0, e, frame, 123)
        struct.pack_into('<3If3I', data, 68, 1, 1, frame ^ int(bad_depth), .05,
                         0 if old else 128 + int(phase)*256, stamp, ok)
        struct.pack_into('<6I', data, 96, 1, 1, 28, 1, 1, 41)
        return data

    images = (image(1-eye, tag, second, ticket, good) + image(eye, tag, not second, own)
              + image(eye, (tag-2) & 0xFFFFFFFF, not second, older))
    ref = bytearray(416)
    struct.pack_into('<4i4I', ref, 0, eye, 0, 9 if bad_id else (2 if has_b else -1), 1, 1, 1, 28, has_b)
    for idx,value in [(11,offset),(15,-.25),(31,-.125),(35,.5)]:
        struct.pack_into('<f', ref, 32 + 4*idx, value)
    struct.pack_into('<I', ref, 384, entry)
    path = out / 'test.bin'
    path.write_bytes(header + images + ref + bytes(28))
    lines = subprocess.check_output([str(exe), str(path)], env=env, text=True).splitlines()
    assert len([s for s in lines if re.match(r'  img \d+: eye \d frame ',s)]) == 3
    metadata = [s for s in lines if s.startswith('  AFW_INPUT ')]
    assert len(metadata) == int(afw and mode==4)
    tested += 1
    return metadata[0] if metadata else ''

for eye in [0,1]:
    # Swapping physical eyes does not change the phase relation.
    s = check(eye=eye)
    assert 'renders A/T 102/101 A-T +1 B 99 A-B +3' in s
    assert 'pose tickets A/T 203/202 A-T +1 B 200 A-B +3' in s
    assert 'applied depth offset px A(+0.3750,-0.2500) B(-0.1250,+0.5000)' in s
    s = check(eye=eye, second=False, ticket=202, own=203, older=201)
    assert 'renders A/T 101/102 A-T -1 B 100 A-B +1' in s
    assert 'pose tickets A/T 202/203 A-T -1 B 201 A-B +1' in s
assert 'pose tickets A/T 207/202 A-T +5 B 200 A-B +7' in check(ticket=207)
assert 'pose tickets A/T 202/202 A-T +0' in check(ticket=202)
assert 'pose tickets A/T 0/202 B 200 |' in check(ticket=0)
assert 'renders A/T 0/4294967295 A-T +1 B 4294967293 A-B +3' in check(tag=0xFFFFFFFF)
assert 'pose tickets A/T 1/4294967295 A-T +2' in check(ticket=1, own=0xFFFFFFFF)
assert 'renders unknown' in check(old=True,host=1850)
assert 'unavailable' in check(good=False)
assert 'unavailable' in check(bad_id=True)
assert ' A-B ' not in check(has_b=False)
assert 'depth offset' not in check(host=1901)
assert 'depth offset' not in check(entry=1)
assert ' A(unknown) B(unknown)' in check(bad_depth=True)
assert ' A(unknown) B(-0.1250,+0.5000)' in check(offset=float('nan'))
assert ' A(unknown)' in check(offset=.85)
assert not check(afw=False) and not check(mode=3)
print(f'AFW capture attribution passed {tested} references with signed render and ticket spans, depth phase and legacy data')

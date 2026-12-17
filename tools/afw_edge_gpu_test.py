"""Test the production AFW mixed mesh and Resolve 3 against ray-traced edges.

Headless D3D11 hardware. No game or OpenXR session required. The quick run
uses 90 Hz at a 2:3 depth ratio. --full also tests 72 and 120 Hz and native
depth. Every run includes both eye orders, symmetric and asymmetric frusta,
a zero-jitter reference and eight matched and alternating jitter phases.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("--compiler",required=True,type=Path,help="llvm-mingw clang++ executable")
parser.add_argument("--shader",type=Path,help="alternate xrafw3.inc to test against the same oracle")
parser.add_argument("--full",action="store_true")
parser.add_argument("--ownership",action="store_true",help="run chest occlusion and independent grip color controls")
parser.add_argument("--controls",action="store_true",help="also report ignored and inverted jitter")
variant=parser.add_mutually_exclusive_group()
variant.add_argument("--dynamic",action="store_true",help="use the dynamic PS instead of the default specialization")
variant.add_argument("--no-quiet",action="store_true",help="use the specialization for frames with no single-grip hint")
args=parser.parse_args()
root=Path(__file__).resolve().parents[1]
src=root/"mod/src"
raw=(src/"xrafw.h").read_text()
start=raw.index("static const char kSrc[] =")
include='#include "xrafw3.inc"'
end=raw.index(";",raw.index(include,start))+1
shader=args.shader.resolve() if args.shader else src/"xrafw3.inc"
if not shader.is_file():
    raise FileNotFoundError(shader)
with tempfile.TemporaryDirectory(prefix="afw-edge-") as temp:
    out=Path(temp)
    initializer=raw[start:end].replace(include,f'#include "{shader.as_posix()}"')
    (out/"shader_initializer.inc").write_text(initializer)
    exe=out/"afw_edge_gpu_test.exe"
    env=dict(os.environ,TEMP=temp,TMP=temp)
    subprocess.run([str(args.compiler.resolve()),"-std=c++17","-O2","-static",
                    f"-I{src}",f"-I{out}",str(root/"tools/afw_edge_gpu_test.cpp"),
                    "-ld3d11","-ld3dcompiler","-o",str(exe)],check=True,env=env)
    flags=[flag for flag in ("--full","--controls","--dynamic","--ownership","--no-quiet") if getattr(args,flag[2:].replace("-","_"))]
    raise SystemExit(subprocess.run([str(exe),*flags],env=env).returncode)

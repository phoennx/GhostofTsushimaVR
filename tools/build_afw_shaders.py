"""Compile exact production AFW HLSL before shipping, without a GPU or VR session."""
from pathlib import Path
import argparse, os, subprocess

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',required=True,type=Path)
a=p.parse_args()
root=Path(__file__).resolve().parents[1]
out=root/'build/afw-precompile';out.mkdir(parents=True,exist_ok=True)
source=(root/'mod/src/xrafw.h').read_text()
start=source.index('static const char kSrc[] =')
end=source.index(';',source.index('#include "xrafw3.inc"'))+1
(out/'shader_initializer.inc').write_text(source[start:end].replace('#include "xrafw3.inc"',f'#include "{(root/"mod/src/xrafw3.inc").as_posix()}"'))
env=dict(os.environ,TEMP=str(out),TMP=str(out))
exe=out/'build_afw_shaders.exe'
subprocess.run([str(a.compiler),'-std=c++17','-O2','-static',f'-I{out}',f'-I{root/"mod/src"}',str(root/'tools/build_afw_shaders.cpp'),'-ld3dcompiler','-o',str(exe)],check=True,env=env)
target=root/'mod/src/afw_shader_cache.inc'
temp=target.with_suffix('.tmp')
subprocess.run([str(exe),str(temp)],check=True,env=env)
temp.replace(target)

"""Run the production hook installer through real PE imports and two detour owners.

No game, OpenXR, graphics device or real settings are used. The companion
fixture reproduces Cheeky's observed export detour plus executable IAT rewrite;
--runtime additionally checks the supplied Cheeky runtime in an isolated folder.
This tests interception/forwarding, not NVIDIA rendering or headset acceptance.
"""
from pathlib import Path
import argparse
import os
import subprocess

repo = Path(__file__).resolve().parents[1]
ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('--compiler', type=Path, required=True)
ap.add_argument('--source', type=Path, default=repo/'mod/src/gotvr.cpp')
ap.add_argument('--output', type=Path, default=repo/'build/streamline-route-check')
ap.add_argument('--runtime', type=Path, help='optional installed Cheeky runtime; isolated startup, no graphics')
args = ap.parse_args()
out = args.output.resolve()
out.mkdir(parents=True, exist_ok=True)
env = dict(os.environ, TEMP=str(out), TMP=str(out))
cc, cxx = args.compiler/'clang.exe', args.compiler/'clang++.exe'
mh = repo/'deps/minhook'
source = args.source.read_text()
install_start = source.index('static void resolveOptionsAfterDevice() {')
const_start = source.index('static int hSetConst(')
constants = source[const_start:source.index('typedef int (*FnEval)', const_start)]
install = source[install_start:source.index('// Cam_BuildSLConstants', install_start)]
iat_start = source.index('static void **iatSlot(u8 *mod, const char *dll, const char *fn) {')
iat = source[iat_start:source.index('static bool put(', iat_start)]

common = r'''
#include <windows.h>
#include <MinHook.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <cstdarg>
using u8=unsigned char;using u32=unsigned;using u64=unsigned long long;
using Tag=int(*)(const void*,const void*,u32,void*);
using Const=int(*)(const void*,const void*,const void*);
using Eval=int(*)(u32,const void*,const void**,u32,void*);
using GetFn=int(*)(u32,const char*,void*&);
'''
fake = common + r'''
static int count[4]{};
extern "C" __declspec(dllexport) int slSetTag(const void*,const void*,u32,void*) {++count[0];return 17;}
extern "C" __declspec(dllexport) int slSetConstants(const void*,const void* frame,const void*) {++count[1];return frame?0:18;}
extern "C" __declspec(dllexport) int slEvaluateFeature(u32,const void*,const void**,u32,void*) {++count[2];return 19;}
extern "C" __declspec(dllexport) int slGetFeatureFunction(u32,const char*,void*& out) {++count[3];out=nullptr;return -1;}
extern "C" __declspec(dllexport) int nativeCount(int i) {return count[i];}
'''
wrappers = r'''
static int calls[4]{};
static Tag oSetTag;static Const oSetConst;static Eval oEval;static GetFn oGetFn;
static int hSetTag(const void*a,const void*b,u32 n,void*c){++calls[0];return oSetTag(a,b,n,c);}
static int hSetConst(const void*a,const void*b,const void*c){++calls[1];return oSetConst(a,b,c);}
static int hEval(u32 f,const void*a,const void**b,u32 n,void*c){++calls[2];return oEval(f,a,b,n,c);}
static int hGetFn(u32 f,const char*n,void*&p){++calls[3];return oGetFn(f,n,p);}
'''
companion = common + wrappers + r'''
extern "C" __declspec(dllexport) int companionCount(int i){return calls[i];}
extern "C" __declspec(dllexport) bool companionStart(void*** slots){
 const char* names[]={"slSetTag","slSetConstants","slEvaluateFeature","slGetFeatureFunction"};
 void* hooks[]={(void*)hSetTag,(void*)hSetConst,(void*)hEval,(void*)hGetFn};
 void** originals[]={(void**)&oSetTag,(void**)&oSetConst,(void**)&oEval,(void**)&oGetFn};
 if(MH_Initialize()!=MH_OK)return false;
 for(int i=0;i<4;++i){auto fn=(void*)GetProcAddress(GetModuleHandleW(L"sl.interposer.dll"),names[i]);
  if(MH_CreateHook(fn,hooks[i],originals[i])!=MH_OK||MH_EnableHook(fn)!=MH_OK)return false;
  DWORD old;if(!slots[i]||!VirtualProtect(slots[i],sizeof(void*),PAGE_READWRITE,&old))return false;
  *slots[i]=hooks[i];DWORD ignored;VirtualProtect(slots[i],sizeof(void*),old,&ignored);
 }return true;
}
'''
main = common + r'''
extern "C" {
__declspec(dllimport) int slSetTag(const void*,const void*,u32,void*);
__declspec(dllimport) int slSetConstants(const void*,const void*,const void*);
__declspec(dllimport) int slEvaluateFeature(u32,const void*,const void**,u32,void*);
__declspec(dllimport) int slGetFeatureFunction(u32,const char*,void*&);
__declspec(dllimport) int nativeCount(int);
}
static void check(bool b,const char* why){if(!b){printf("FAIL: %s\n",why);ExitProcess(11);}}
static void logf(const char* f,...){va_list a;va_start(a,f);vprintf(f,a);puts("");va_end(a);}
static u8* g_base=(u8*)GetModuleHandleW(nullptr);
namespace regov {
''' + iat + '}\n' + wrappers.replace(
    'static int hSetConst(const void*a,const void*b,const void*c){++calls[1];return oSetConst(a,b,c);}',
    'struct VP{};static bool remapNow(){return false;}static void copyVp(VP&,const void*){}'
    'static int& nConst=calls[1];static int nRemap=0;static void resolveOptionsAfterDevice();'
    'static int submitSlConstants(const void*a,const void*b,const void*,const void*d){return oSetConst(a,b,d);}'
    'static void forceStockFgOff(const void*){}\n'+constants) + r'''
static std::atomic<bool> hooked{false};
namespace afwt {static u64 us(){return GetTickCount64()*1000;}}
static void hookFgOptions(void*){}
static void hookSetOptions(void*){}
namespace sl_fovea { static void install(){} }
''' + install + r'''
int main(int argc,char** argv){
 const char* names[]={"slSetTag","slSetConstants","slEvaluateFeature","slGetFeatureFunction"};
 int (*companionCount)(int)=nullptr;
 if(argc>2){
  wchar_t path[32768],dir[32768];MultiByteToWideChar(CP_UTF8,0,argv[2],-1,path,32768);GetCurrentDirectoryW(32768,dir);
  auto c=LoadLibraryExW(path,nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
  check(c!=nullptr,"pinned Cheeky runtime loads");
  // Cheeky's public runtime_host_api.hpp ABI v1. Start explicitly allows no device.
  struct Start {u32 size=sizeof(Start),abi=1;const wchar_t* directory;u32 renderer=1;
   void* device=nullptr;void* queue=nullptr;u64* attachment;u32 host=1;};
  u64 attachment=0;Start input;input.directory=dir;input.attachment=&attachment;
  auto start=(bool(*)(const Start*))GetProcAddress(c,"CheekyRuntime_Start");
  check(start&&start(&input)&&attachment,"pinned companion starts without graphics or XR");
 }else if(argc>1){
  auto c=LoadLibraryW(L"companion.dll");check(c!=nullptr,"fixture companion loads");
  auto start=(bool(*)(void***))GetProcAddress(c,"companionStart");
  companionCount=(int(*)(int))GetProcAddress(c,"companionCount");
  void** slots[4];for(int i=0;i<4;++i)slots[i]=regov::iatSlot(g_base,"sl.interposer.dll",names[i]);
  check(start&&start(slots),"companion detours exports and redirects game imports");
 }
 check(MH_Initialize()==MH_OK,"separate GoTVR detour owner initializes");install();
 check(hooked,"all production entry hooks installed");
 check(nativeCount(3)==0,"installation performs no feature lookup before the device");
 int before[4],nativeBefore[4],companionBefore[4]{};
 for(int i=0;i<4;++i){before[i]=calls[i];nativeBefore[i]=nativeCount(i);if(companionCount)companionBefore[i]=companionCount(i);}
 check(slSetTag(nullptr,nullptr,0,nullptr)==17,"tag result preserved");
 check(slSetConstants(nullptr,nullptr,nullptr)==18,"failed native constants result preserved");
 check(nativeCount(3)==0,"failed native constants cannot arm feature lookup");
 check(slEvaluateFeature(0,nullptr,nullptr,0,nullptr)==19,"evaluate result preserved");
 void* result=(void*)1;check(slGetFeatureFunction(0,"fixture",result)==-1&&!result,"feature result preserved");
 for(int i=0;i<4;++i){
  printf("%s: GoTVR=%d companion=%d native=%d\n",names[i],calls[i]-before[i],companionCount?companionCount(i)-companionBefore[i]:0,nativeCount(i)-nativeBefore[i]);
  check(calls[i]-before[i]==1,"game import traverses GoTVR exactly once");
  check(nativeCount(i)-nativeBefore[i]==1,"native call exactly once");
  if(companionCount)check(companionCount(i)-companionBefore[i]==1,"companion preserved exactly once");
 }
 int features=nativeCount(3);
 check(slSetConstants(nullptr,(void*)1,nullptr)==0,"first successful device constants forwarded");
 check(nativeCount(3)==features+2,"late-loaded DLSS and DLSSG option lookup each forwarded once");
 check(slSetConstants(nullptr,(void*)1,nullptr)==0&&nativeCount(3)==features+2,"no repeat probing on later frames");
 puts("Production Streamline hook route: PASS");return 0;
}
'''

def run(argv):
    subprocess.run([str(a) for a in argv], cwd=out, env=env, check=True)

objects = []
for name in ('buffer', 'hook', 'trampoline', 'hde/hde64'):
    obj = out/(Path(name).name+'.o')
    run([cc, '-O2', '-c', mh/'src'/(name+'.c'), '-I'+str(mh/'include'), '-o', obj])
    objects.append(obj)
opts = ['-std=c++17', '-O2', '-static', '-I'+str(mh/'include')]
for name, content in [('fake', fake), ('companion', companion), ('test', main)]:
    (out/(name+'.cpp')).write_text(content)
run([cxx, *opts, '-shared', out/'fake.cpp', '-Wl,--out-implib,sl-fixture.a', '-o', out/'sl.interposer.dll'])
run([cxx, *opts, '-shared', out/'companion.cpp', *objects, '-o', out/'companion.dll'])
run([cxx, *opts, out/'test.cpp', *objects, out/'sl-fixture.a', '-o', out/'test.exe'])
run([out/'test.exe'])
run([out/'test.exe', 'companion'])
if args.runtime:
    run([out/'test.exe', 'runtime', args.runtime.resolve()])

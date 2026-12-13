"""Compile the actual adult impact audio gate and queue against a clock and Wwise post recorder."""
from pathlib import Path
import argparse
import re
import subprocess

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler', type=Path, required=True)
parser.add_argument('--output', type=Path, default=root/'build/clean-hit-audio')
args = parser.parse_args()
src = (root/'mod/src/gotvr.cpp').read_text(encoding='utf-8')
ini = (root/'mod/gotvr.ini').read_text(encoding='utf-8-sig')

def extract(start, end):
    a = src.index(start)
    return src[a:src.index(end, a)]

gates = re.findall(r'ksnd::hitPlay\(ctc,\s*([^;]+)\);', src)
assert len(gates) == 2 and gates[0] == gates[1], 'record and fallback message delivery must agree'
mix = re.search(r'^sound_hit_set=(.*)$', ini, re.M)[1]
assert re.fullmatch(r'[0-9a-fA-Fx;, -]+', mix)
fixture = r'''
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <cstdio>
#include <tuple>
#include <vector>
using u32=uint32_t; using u64=uint64_t;
using Row=std::tuple<u64,u32,u64>;
static std::vector<Row> played;
static u64 clockMs=1000;
static u64 GetTickCount64(){return clockMs;}
static std::atomic<bool> g_feedbackTrial{true};
static bool g_playFlat=false,g_ctOn=false,ok=true,on=true,oPost=true;
namespace fp { static std::atomic<int> rigKind{655}; }
namespace vrin { static bool third=false; static bool manualThird(){return third;} }
namespace aud { static u64 objOfJoint(int j){return 2000u+j;} }
static struct {int xr=4;} g_cfg;
static constexpr int MAX_PATH=260;
static const wchar_t g_dir[]=L"fixture";
static bool badLog=false;
static void logf(const char *s,...) {if(strstr(s,"not learned yet"))badLog=true;}
static int GetPrivateProfileStringW(const wchar_t*,const wchar_t* key,const wchar_t*,wchar_t* out,int n,const wchar_t*){
 const wchar_t* value=wcscmp(key,L"sound_hit_set")?L"0x1458ee95,3":L"@MIX@";
 assert(wcslen(value)<(unsigned)n);wcscpy(out,value);return int(wcslen(value));
}
static void hitCxLoad(const wchar_t*){}
static void hitCxApply(u64){}
static void ensure(){}
static bool refuse=false;
static u32 hrPost(u32 ev,u64 obj,const char*,bool blow){
 assert(blow);played.emplace_back(clockMs,ev,obj);return refuse?0:1;
}
static float hitAtW[3]{}; static bool hitAtOk=false;
static u64 hitBlowAt=0,hitBlowObj=0;
''' + extract('struct HcC {', 'static Cx hitCx[') + extract('static void hitLoad() {','static void hitWindow(') + \
    extract('struct HrQ {', 'static HrQ hrQ[') + extract('static HrQ hitQ[96];', 'static void hrTick() {') + \
    extract('static void hitPlay(const float *atW, bool cleanAdult) {', '    u64 obj = hitJ.load()') + r'''
 assert(false && "expected the shipped multi-event mix");
}
static void contact(bool adultPhysicalCut=true,bool trainingPhysical=false,bool egSend=false,const char* src="katana",
                    float h0=70.f,float h1=46.5f,bool stale=false){
 int i=0,en=7,reg[]={7},regGen[]={stale?6:7};struct {int generation;} opening{7};
 float point[]={1,2,3};hitPlay(point,@GATE@);
}
static void reset(){
 played.clear();clockMs=1000;nHitQ=0;nHitPosted=0;nHitRefused=0;refuse=false;
}
int main(){
 hitLoad();assert(!badLog && nHitSet==22);
 std::vector<Row> expected;
 for(int k=0;k<nHitSet;++k)expected.emplace_back(clockMs+hitSetDt[k],hitSetE[k],
    hitSetJ[k]>=0?aud::objOfJoint(hitSetJ[k]):hitSetJ[k]==-3?2:0);
 contact();assert(played.size()==13 && nHitQ==9 && hitAtOk && hitAtW[0]==1);
 hitQTick();assert(played.size()==13);
 for(int ms=1;ms<=520;ms++){++clockMs;hitQTick();}
 std::sort(played.begin(),played.end());std::sort(expected.begin(),expected.end());
 assert(played==expected && !nHitQ && nHitPosted==22 && !nHitRefused);
 auto deferred=[](){assert(played.empty() && nHitQ==22);clockMs+=501;hitQTick();assert(played.size()==22);reset();};
 reset();g_feedbackTrial=false;contact();deferred();g_feedbackTrial=true;
 g_playFlat=true;contact();deferred();g_playFlat=false;
 g_cfg.xr=0;contact();deferred();g_cfg.xr=4;
 vrin::third=true;contact();deferred();vrin::third=false;
 fp::rigKind=634;contact();deferred();fp::rigKind=655;
 contact(false);deferred();contact(true,true);deferred();contact(true,false,true);deferred();
 contact(true,false,false,"katana (perfect-parry counter)");deferred();
 contact(true,false,false,"katana",50,50);deferred();contact(true,false,false,"katana",50,15,true);deferred();
 // Do not drain a prior blow on the second contact. A hot toggle affects only new blows.
 contact();clockMs+=20;contact();assert(played.size()==26&&nHitQ==18);
 g_feedbackTrial=false;clockMs+=501;hitQTick();assert(played.size()==44&&!nHitQ);
 g_feedbackTrial=true;reset();refuse=true;contact();assert(nHitRefused==13&&nHitQ==9);
 refuse=false;clockMs+=501;hitQTick();assert(played.size()==22&&nHitPosted==9);
 reset();nHitQ=96;contact();assert(played.size()==13 && nHitQ==96);
 reset();on=false;contact();assert(played.empty()&&!nHitQ);
 puts("PASS adult clean impact audio: exact learned mix and offsets, immediate 13 / deferred 9, no duplicate playback, pressure, refusal, opt-out and ownership.");
}
'''
out=args.output.resolve()
out.mkdir(parents=True,exist_ok=True)
cpp=out/'clean_hit_audio.cpp'
exe=out/'clean_hit_audio.exe'
cpp.write_text(fixture.replace('@MIX@',mix).replace('@GATE@',gates[0]),encoding='utf-8')
subprocess.run([args.compiler.resolve(),'-std=c++17','-O2','-static',cpp,'-o',exe],check=True)
subprocess.run([exe],check=True)

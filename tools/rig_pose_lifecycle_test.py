"""Exercise production pose-cache reset blocks across avatar/epoch transitions."""
import argparse
from pathlib import Path
import subprocess

root=Path(__file__).resolve().parents[1]
ap=argparse.ArgumentParser(description=__doc__)
ap.add_argument('--compiler',type=Path,required=True)
args=ap.parse_args()
source=(root/'mod/src/gotvr.cpp').read_text()
def block(first,last):
    a=source.index(first);b=source.index(last,a)
    return source[a:b]

pre=r'''
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include "avatar_rig.h"
#include "body_policy.h"
#include "spine_follow.h"
using u8=uint8_t;using u32=uint32_t;using u64=uint64_t;
enum{JOINT_CAP=4096};static u64 epoch=1;
static avatar_rig::Owner rigOwner(const u8 *nd,int count){return{(uintptr_t)nd,epoch,count};}
'''
fists=block('    // Model-space centres expire with the job.', '    // A later failed solve')
walk=block('static int pelv = -2, tFor = -1','if (tFor != cnt && legsReady.load()')
chest=block('static int chestJ = -1, chestFor = -1','if (chestFor != cnt)')
spine=block('static spine_follow::State sp; static spine_follow::Chain chain;','const float dts = poseDelta(spineClock);')
idle=block('static avatar_rig::Owner idleOwner{};','const u64 now = idleNow();')
mask=block('static avatar_rig::Owner maskOwner{};','const u64 now = GetTickCount64();')
code=pre+'\nstatic void fists(u8 *nd,int cnt,bool seed){\n'+r'''
static bool fistLocOk[2]{},fistMOk[2]{},drawnTgtOk=false;
static bool trainingItemPlaced=false;
static avatar_rig::Owner previous{};
const bool sameOwner=previous.matches(rigOwner(nd,cnt));
const bool calibrated=fistLocOk[0]&&fistLocOk[1];
'''+fists+r'''
assert(!fistMOk[0]&&!fistMOk[1]&&!drawnTgtOk&&!trainingItemPlaced);
if(sameOwner&&calibrated)assert(fistLocOk[0]&&fistLocOk[1]);
if(!sameOwner)assert(!fistLocOk[0]&&!fistLocOk[1]);
previous=rigOwner(nd,cnt);
if(seed){fistLocOk[0]=fistLocOk[1]=fistMOk[0]=fistMOk[1]=drawnTgtOk=trainingItemPlaced=true;}
else assert(!fistLocOk[0]&&!fistLocOk[1]&&!fistMOk[0]&&!fistMOk[1]&&!drawnTgtOk);
}
static void walk(u8 *nd,int cnt,bool seed){
'''+walk+r'''
if(seed){tFor=cnt;pelv=2;nT=40;leanJ=4;wn[0]=20;wn[1]=30;wn[2]=40;wi[0]=9;
curOk=lastFOk=true;lastSpd=3;wW=.9f;walkClock.initialized=true;walkClock.previous=99;}
else{assert(tFor==-1 && pelv==-2 && nT==0 && leanJ==-1);for(int n:wn)assert(n==0);
for(int n:wi)assert(n==0);assert(!curOk && !lastFOk && lastSpd==0 && wW==0 && !walkClock.initialized);}
}
static void chest(u8 *nd,int cnt,bool seed){
'''+chest+r'''
if(seed){chestFor=cnt;chS=1;chestClock.initialized=true;}
else assert(chestFor==-1 && chS==0 && !chestClock.initialized);
}
static void spine(u8 *nd,int cnt,bool seed){
'''+spine+r'''
if(seed){sp.have=true;sp.standCm=170;chain.n=4;chainFor=cnt;chainKey=9;spRef=4;spineClock.initialized=true;}
else assert(!sp.have && chain.n==0 && chainFor==-1 && chainKey==-1 && spRef==0 && !spineClock.initialized);
}
static void idle(u8 *nd,int cnt,bool seed){
static int idleCnt=0;static bool idleCap=false,idlePrevOk=false;
static float idleW=0,idleStill=0;static u64 idleLastMs=0;
'''+idle+r'''
if(seed){idleCnt=cnt;idleCap=idlePrevOk=true;idleW=1;idleStill=2;idleLastMs=99;}
else assert(idleCnt==0 && !idleCap && !idlePrevOk && idleW==0 && idleStill==0 && idleLastMs==0);
}
static void mask(u8 *nd,int cnt,bool seed){
static int maskRefCnt=0,maskStandCnt=0,maskExclFor=-2,maskExclCnt=0;
static float maskW=0;static u64 maskLastMs=0;static const float *maskUse=nullptr;
'''+mask+r'''
if(seed){maskRefCnt=maskStandCnt=cnt;maskExclFor=637;maskExclCnt=cnt;maskW=1;maskLastMs=99;maskUse=&maskW;}
else assert(maskRefCnt==0 && maskStandCnt==0 && maskExclFor==-2 && maskExclCnt==0 && maskW==0 && maskLastMs==0 && !maskUse);
}
int main(){
for(auto fn:{fists,walk,chest,spine,idle,mask}){
u8 *adult=(u8*)0x10000,*child=(u8*)0x20000;
fn(adult,655,false);fn(adult,655,true);fn(adult,655,true);
fn(child,634,false);fn(child,634,true);
fn(adult,655,false);fn(adult,655,true);
++epoch;fn(adult,655,false);fn(adult,655,true); // same address/count, new incarnation
fn(adult,634,false);fn(adult,634,true);       // model storage reused by child
fn(adult,655,false);
}
puts("PASS actual VRIK cache resets: fists/walking/chest/spine/idle/mask across adult-child-adult and reused model epochs");
}
'''
out=root/'build/rig-pose-lifecycle';out.mkdir(parents=True,exist_ok=True)
cpp=out/'test.cpp';cpp.write_text(code)
exe=out/'test.exe'
subprocess.run([str(args.compiler/'clang++.exe'),'-std=c++17','-static','-include','initializer_list','-I'+str(root/'mod/src'),str(cpp),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)

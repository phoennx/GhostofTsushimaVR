"""Replay measured blocked-swing posture and camera resets using the actual plugin code.
Run with --compiler PATH_TO_LLVM_MINGW_BIN. --source can select a prior version.
"""
import argparse
from pathlib import Path
import subprocess
import tempfile

p = argparse.ArgumentParser(description=__doc__)
p.add_argument("--compiler", type=Path, required=True)
p.add_argument("--source", type=Path, default=Path(__file__).resolve().parents[1] / "mod/src/gotvr.cpp")
args = p.parse_args()
s = args.source.read_text(encoding="utf-8")
def section(a, b, text=s):
    return text[text.index(a):text.index(b, text.index(a))]
def line(a):
    return next(v.strip() for v in s.splitlines() if a in v)
meter = ("static SRWLOCK guardMeterLock" in s)
camera = section("const float dz2 = poseDelta(hzClock);", "hzOut[0] = hzS[0]")
if meter:
    meter_code = section("static SRWLOCK guardMeterLock", "static bool perfectOpen(u8 *en, u64 now) {")
    pre = section("const bool readGuard=", "const float h0 = rdF(en + 0x1974)")
    post = line("if(readGuard)eg::guardedMeter")
    decl = line("const bool openGuard=")
    if "const bool brokenGuard=" in s:
        # Posture in this replay belongs to a melee fighter.
        decl = "const bool archer=false;\n" + line("const bool brokenGuard=") + "\n" + decl
    # The three real decisions that can consume or discard a follow-up.
    guard_plan = line("gdw::cfg.mode >= gdg::M_GAME && !g_playFlat && gdw::ready && guardApplies(src, false) && reg[i]").split("{")[0]
    dodge = line("&& sidestep::judge(i))").split("{")[0]
    fallback = line("!dyingGuardOpen(i)").split("{")[0]
else:
    meter_code = "void confirmedBreak(int,u8*,u64){} bool brokenFor(int,u64){return false;}"
    pre = post = decl = ""
    guard_plan = "if (plan)"
    dodge = "if(dodges)"
    fallback = "if(true)"
src = r"""
#include <cmath>
#include <array>
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include "guard.h"
#include "body_eye_anchor.h"
using u8=uint8_t;using u32=uint32_t;using u64=uint64_t;
constexpr int NR=3; alignas(16) static u8 actors[NR][0x1A00]{};
static u8* reg[]={actors[0],actors[1],actors[2]};static u32 regGen[]={4,5,6};
struct {bool due=false;}flurry;static bool g_playFlat=false;static u64 now=0;static u64 GetTickCount64(){return now;}
static bool readable(const void*p,int){return p!=nullptr;}
static float rdF(const void *p){float f;std::memcpy(&f,p,4);return f;}
static void put(u8 *p,float f){std::memcpy(p,&f,4);}
static std::atomic<u8*>fbEn{nullptr};using SRWLOCK=int;
#define SRWLOCK_INIT 0
void AcquireSRWLockExclusive(int*){} void ReleaseSRWLockExclusive(int*){}
void AcquireSRWLockShared(int*){} void ReleaseSRWLockShared(int*){}
namespace eg{int on=1,gameGuard=1,openMs=1500;
METER
}
static bool egSend=true,egRecBlock=true;
void block(int i,float decrease){
  u8*en=reg[i];int rk=4;
  PRE
  put(en+0x1980,std::max(0.f,rdF(en+0x1980)-decrease));
  POST
}
static bool plan=false,dodges=false, invulnerable=false;
namespace gdw{gdg::Cfg cfg;bool ready=true;}
namespace sidestep{bool judge(int){return dodges;}}
static bool guardApplies(const char*,bool flat){return !flat;}
static int clsOf(u8*){return 14;}static bool dyingGuardOpen(int){return false;}
enum{HIT,BLOCK,EVADE,PROTECTED};
static unsigned gRun[NR]{},cnt[NR]{},nGameBroken=0;static u64 last[NR]{};static int windowMs=2000;
static int contact(int i,float decrease=22.5f){
  if(invulnerable)return PROTECTED;
    const bool dodgeCounter=false,shieldContact=false,shieldOpening=false,physicalShield=false;
  u8 *en=reg[i];const char*src="katana";const auto broken=[](const char*){return HIT;};
  DECL
  PLAN {if(plan){block(i,decrease);return BLOCK;}}
  DODGE return EVADE;
  FALL {
    RESET
    { OLD_METER
    ++cnt[i];++gRun[i];last[i]=now;block(i,decrease);return BLOCK;
  }
  return HIT;
}
static int errors=0;
void check(bool ok,const char* msg){if(!ok){++errors;std::printf("FAIL %s\n",msg);}}
static int hzClock,poseEpoch=1,nHzSnap=0;static std::atomic<int> hzOk{0},ridingNow{0},g_jinMode{16},rigEpoch{1};
static float hzS[2]{};struct{float horizTau=1;}g_fp;struct{float unitsPerM=100;}g_cfg;
static float poseDelta(int){return 1.f/90;}static bool activityBody(){return false;}static void logf(const char*,...){}
void pose(u8*nd,int cnt,float x,float y,float z=0){
 const float H0[]={x,y,z},s=1;
 CAMERA
 hzOk=1;
}
int main(){
 alignas(16) u8 node[0x200]{};float *position=(float*)(node+0x150)+12;
 ++now;pose(node,655,7,0);int discontinuities=0;
 float peakLocal=0,peakWorld=0,oldWorld[2]{7,0},previous[2]{7,0};
 int expectedHits=0;
 // The pressure, turns and advances are authored separately. Yuna can stop,
 // sidestep and yield without getting authority over the player's position.
 for(int i=1;i<=420;i++){
   now+=11;g_jinMode=(i<250?16:1);
   const float a=i*.023f,physicalYaw=.25f*std::sin(i*.025f),turn=(i>110 && i<190?(i-110)*.012f:i>=190?.96f:0);
   const float yaw=physicalYaw+turn;
   const float oldRoot[2]={position[0],position[1]};
   if(i>100 && i<=200)position[0]+=.5f;
   if(i>200 && i<=250){position[0]+=2;position[1]+=.75f;}
   if(i>250 && i<=320)position[1]+=.6f;
   if(i>320)position[0]-=.5f;
   const bool displaced=(i>=50 && i<90)||(i>=120 && i<160)||(i>=190 && i<230)||(i>=260 && i<295)||(i>=350 && i<390);
   const float x=7+std::sin(a)*4+(displaced?56:0),y=std::cos(a)*3;
   pose(node,655,x,y);
   const float dx=hzS[0]-previous[0],dy=hzS[1]-previous[1];
   peakLocal=std::max(peakLocal,std::hypot(dx,dy));
   const float wx=position[0]+std::cos(yaw)*hzS[0]-std::sin(yaw)*hzS[1],wy=position[1]+std::sin(yaw)*hzS[0]+std::cos(yaw)*hzS[1];
   const float step=std::hypot((wx-oldWorld[0])-(position[0]-oldRoot[0]),(wy-oldWorld[1])-(position[1]-oldRoot[1]));
   if(step>10)++discontinuities;
   peakWorld=std::max(peakWorld,step);previous[0]=hzS[0];previous[1]=hzS[1];oldWorld[0]=wx;oldWorld[1]=wy;
 }
 std::printf("moving/blocked roots and turns: max offset step %.2f cm, world step beyond root travel %.2f cm, %d discontinuities\n",peakLocal,peakWorld,discontinuities);
 check(peakLocal<2 && peakWorld<3 && discontinuities==0,"no synthetic body/camera jumps during continuous native travel");
 check(std::fabs(position[0]-100)<.001f && std::fabs(position[1]-79.5f)<.001f,"legitimate constrained player displacement preserved");
 ++now;++poseEpoch;pose(node,655,450,1);check(hzS[0]==450,"new scene reset");
 ++now;position[0]+=105;pose(node,655,7,1);check(hzS[0]==7,"true native relocation reset");
 ++now;pose(node,634,85,1);check(hzS[0]==85,"child animation preserved");
 ++now;ridingNow=1;pose(node,655,3,1);check(hzS[0]==3,"riding preserved");
 for(int i=0;i<NR;i++){put(reg[i]+0x197C,50);put(reg[i]+0x1980,37.5f);}
 gdw::cfg.mode=gdg::M_GAME;now=100000;check(contact(0)==BLOCK && rdF(reg[0]+0x1980)==15,"the full shield blocks the first physical hit");
 now+=6328;fbEn=reg[0];check(contact(0)==BLOCK && rdF(reg[0]+0x1980)==0,"the second impact expends the native meter without health damage");
 now+=906;int actual=contact(0);std::printf("owner follow-up at +906 ms: %s\n",actual==HIT?"physical hit":"blocked");
 check(actual==HIT,"recorded owner follow-up reaches physical damage");check(!fbEn.load(),"the depleted actor loses its forced block");
 plan=true;dodges=true;check(contact(0)==HIT,"stale native guard and mod dodge cannot eat a fresh post-break contact");
 check(contact(1)==BLOCK && rdF(reg[1]+0x1980)==15,"second actor independently guards");
 invulnerable=true;check(contact(0)==PROTECTED,"existing attack/wind-up protection wins");invulnerable=false;
 now+=594;check(contact(0)==BLOCK,"original opening ends exactly at configured deadline");
 plan=false;dodges=false;put(reg[1]+0x1980,2.5f);now+=10;block(1,0);
 check(!eg::brokenFor(1,now),"low but nonempty shield can still block");
 put(reg[1]+0x1980,0);fbEn=reg[2];check(eg::brokenFor(1,now+5),"delayed native posture completion recognized");
 check(fbEn.load()==reg[2],"another actor's pending guard preserved");
 check(!eg::brokenFor(1,now-1) && !eg::brokenFor(1,now+1500),"time validity and original expiry");
 check(eg::brokeSince(1,reg[1],regGen[1],now,now+1610),"broken guard never returns for the end of the old combo");
 check(!eg::brokeSince(1,reg[1],regGen[1],now+1,now+1610),"older break cannot cancel a fresh block");
 ++regGen[1];check(!eg::brokenFor(1,now+6),"recycled record cannot inherit a break");
 check(!eg::brokeSince(1,reg[1],regGen[1],now,now+1610),"a recycled slot cannot inherit a prior break");
 put(reg[2]+0x1980,0);check(!eg::brokenFor(2,now),"an unobserved zero never opens a new enemy");
 put(reg[2]+0x1980,25);block(2,0);put(reg[2]+0x197C,100);put(reg[2]+0x1980,0);
 check(!eg::brokenFor(2,now+1),"changed meter cannot confirm delayed depletion");
 eg::confirmedBreak(2,reg[2],now);check(eg::brokenFor(2,now+1),"explicit game guard break creates the same opening");
 std::printf("%d failures\n",errors);return errors?1:0;
}
"""
code = (src.replace("METER\n}", meter_code + "\n}").replace("  PRE\n", pre + "\n")
    .replace("  POST\n", post + "\n").replace("  DECL\n", decl + "\n").replace("  PLAN ", guard_plan + " ")
    .replace("  DODGE ", dodge + " ").replace("  FALL ", fallback + " ")
    .replace("    RESET\n", line("last[i] && now - last[i] > (u64)windowMs) { cnt[i] = 0; gRun[i] = 0; }") + "\n")
    .replace("OLD_METER", line("gm <= gmax * 0.2f && gRun[i] >= 2"))
    .replace(" CAMERA\n", camera + "\n"))
with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    unit = root / "replay.cpp"
    unit.write_text(code, encoding="utf-8")
    output = root / "replay.exe"
    subprocess.run([str(args.compiler / "clang++.exe"), "-std=c++17", "-O2", "-static",
                    "-I" + str(args.source.parent), str(unit), "-o", str(output)], check=True)
    raise SystemExit(subprocess.run([str(output)]).returncode)

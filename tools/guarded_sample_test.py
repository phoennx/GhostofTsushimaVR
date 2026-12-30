"""Exercise the guarded-contact motion filter, actual sweep and final motion check.
Real game clocks, the native guard and controller samples are stand-ins.
"""
import argparse
from pathlib import Path
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler', type=Path, required=True)
args = parser.parse_args()
root = Path(__file__).resolve().parents[1]
src = root / 'mod/src'
out = root / 'build/guarded-sample'
out.mkdir(parents=True, exist_ok=True)
game = (src/'gotvr.cpp').read_text(encoding='utf8')
xt = game[game.index('static bool xtMotion('):].split('return true; }', 1)[0]+'return true; }'
share = next(line for line in game.splitlines() if 'inline bool shareRefuses(' in line)
gate = game[game.index('    if(!heavy && contactRules.rigidArc && g_cfg.xr==4'):game.index('    if(stageBlade(contactRules,')]
gate = gate[:gate.index('    if(woodenThrust')] + gate[gate.index('    if(!heavy && contactRules.rigidArc && nt'):]
judge = game[game.index('        const bool heldCharge=strikeKind==1'):game.index('        const float u = fminf(1.0f, fmaxf(0.0f, (h[k].speed - mcfg.minSpeed')]
review = game[game.index('static melee::MotionReview reviewBladeMotion('):].split('\n}',1)[0]+'\n}'
reject = game[game.index('const auto rejectSlow=[&](){'):].split('        float hv9', 1)[0]
hand = game[game.index('        float hv9 = -1.0f;'):game.index('        if(h[k].reviewedAt) logf("STRIKE: continued motion passed')]
cpp = r'''
// Verify the contact window from controller sample to the normal contact
// gate. Native state (the pending enemy guard) and poses are stand-ins.
#include "combat_style.h"
#include "combat_policy.h"
#include "combat_contact_identity.h"
#include "melee.h"
#include "strike_motion.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
using u64=uint64_t;
using u32=uint32_t;
using Motion=melee::MotionReview;
static bool owed=true;
static constexpr int NR=2;
static uint32_t regGen[NR]={1,2};
static std::atomic<u64> g_simTicks{},g_consumedLocalOrigin{2};
static std::atomic<bool> g_mythNoHits{},incoming{},dodging{},lunging{},protectedEnemy{};
static int actors[2]={1,2};
static int *reg[NR]={actors,actors+1};
static int *clashAtt=nullptr,*defAtt=nullptr;
static u64 clashAt=0,defAt=0;
static int stumbleMs=2500,ppOpenMs=600;
static float hitHandMin=1.2f,hitHandShare=.35f;
static std::atomic<int*> ppAtt{};
static std::atomic<u64> ppFirst{};
static u64 xtAt=0;
static bool activityBody(){return false;}
static bool bladeStepActive(){return lunging;}
static bool dodgeProtected(u64){return dodging;}
static bool bladeClaimed(int,u64){return false;}
static bool adultDefenseBlocks(int*,u64){return protectedEnemy;}
static u64 ctFor(int*){return 0;}
namespace gtr {static bool inCombo(int*){return false;}static int phase(int*){return incoming;}}
namespace fp {static std::atomic<u64> rigEpoch{1};}
static std::atomic<bool> g_playFlat=false,g_flatRender=false,g_mythStandoff=false,g_ghOn=false;
static struct {int xr=4;} g_cfg;
namespace fp { static std::atomic<int> rigKind=655; }
namespace vrin { static bool manualThird(){return false;} }
namespace eg { static bool guardedFollowUp(int i,u64){return i==0 && owed;} }
static u64 GetTickCount64(){return 1;}
static atk::Cfg acfg;
static atk::Intent intent;
static combat_contact::BladePass physicalPass;
static std::atomic<u64> physicalStroke;
static strike_motion::ContactSamples contactSamples;
static float swingLungeMinSpeed=4.f;
struct XTip {float p[3];u64 ms;float hp[3];};
static XTip xt[64];static int xtW=0,xtN=0;
static bool xtCurrent(){return true;}
@XT@
@SHARE@
namespace cbt {using ::shareRefuses;}
@REVIEW@
static void filters(melee::Cfg& contactRules,melee::Target *tg,int nt,u64 now,int strikeKind) {
    int idx[]={0,1};
    const bool heavy=strikeKind!=0;
@GATE@
}
static bool motionCheck(melee::Core& core,melee::Hit *h,u64 now,int strikeKind,melee::Target *tg,int nt,const melee::Edge *edge) {
    const bool heavy=strikeKind!=0;
    constexpr bool targetingLesson=false,liftOnPlate=false,counterCut=false;
    constexpr bool woodenThrust=false;
    constexpr u64 chargedMotion=0;
    int nHandDrops=0,nShareDrops=0;
    auto qpcMs=[&](){return now;};
    for(int k=0;k<1;++k){
        const int j=h[k].target==1 ? 0:1;
        const bool recovered=false,ownsStroke=physicalPass.id==h[k].stroke && physicalPass.recognizedPass && !physicalPass.rearmed;
#define logf(...) ((void)0)
@REJECT@
@HAND@
@JUDGE@
#undef logf
        return true;
    }
    return false;
}

enum class Mode {
    Regular, Reused, DistinctHold, Quantized, Stale, NoTime, Backward, Stationary,
    Short, Reverse, Inconsistent, Reach, Expired, Early, Interrupt, AntiWiggle, Cleared, Tiny,
    MovedBody, PacketHeld, SlowXR, SlowGame, GripShift, Double, Lift, Unsteady, Disabled,
    Source, Origin, Plate, NoReview, Limited, EnemyOnly, Replaced, Incoming, Defense, Dodge,
    Lunge, Cooldown, NoExit, Reentry, Refused, Stopped, SamePass, Pending, Charge, Count
};
enum class Lane { Original, Open, Exposed, World, Front, Late, Padding, Changed, ReadSwap, Unseen, Short, Reverse, Overlap, LongBody, LongPlate,
                  Turn, SlotSwap, DefSwap, ProxySwap, ScaleSwap, MovingPlate, Ramp, RampOpen, EarlierPlate,
                  MidSwap, MidPending, MidLimited, MidSource, MidNoShield, MidPoseJump };
struct Counts {int plate=0,body=0,solid=0;int first=0,other=0,events=0,eligible=0,endedInside=0,enter=0,room=0;};
struct Timing {float cm=85.f; int extraMm=0,restMs=0,frames=0;float start=0,travel=0,targetOffset=0;};
static Counts run(int hz,bool two,int dir,Mode mode,int surface,bool waiting,bool crowd,int skew,bool rest,
                  Lane lane=Lane::Original,Timing timing={}){
    Counts c{};
    acfg={};acfg.minSpeed=1.8f;acfg.minTravelCm=14.f;acfg.rearmSpeed=.8f;
    contactSamples={};physicalPass={};physicalStroke=0;intent={};owed=waiting;xtW=xtN=0;xtAt=g_simTicks=0;
    incoming=mode==Mode::Incoming;dodging=mode==Mode::Dodge;lunging=mode==Mode::Lunge;
    protectedEnemy=mode==Mode::Defense;
    melee::Cfg cfg{};cfg.minSpeed=acfg.minSpeed;cfg.minTravelCm=acfg.minTravelCm;
    cfg.oneTarget=0;cfg.sweepMs=1;cfg.contactCm=10;cfg.bladeSkipCm=15;cfg.rigidArc=true;
    melee::Core core{};u64 last=0;
    // Original fixtures travel 10 cm, then 7 cm. The final
    // packet either enters the torso and stops or just clips at the tip.
    const float start=surface==2?-3.f:-42.f;
    const float approach=mode==Mode::Short?6.8f:10.f;
    const bool duplicate=mode!=Mode::Regular && lane==Lane::Original;
    for(int i=-48;i<=11;i++){
        const auto at=[&](int n){return u64(20000+int(std::lround(1000.*n/hz))+(n<=-7?timing.restMs:0));};
        const u64 now=at(i)+(mode==Mode::SlowGame&&i>=0?35:0);
        ++g_simTicks;
        int pose=i;
        if(i==-1&&duplicate&&mode!=Mode::DistinctHold&&mode!=Mode::Quantized)pose=-2;
        if(mode==Mode::Double&&i>=-2&&i<0)pose=-3;
        if(mode==Mode::PacketHeld&&i==0)pose=-2;
        int64_t ns=50000000000LL+int64_t(std::llround(1.e9*pose/hz));
        if(mode==Mode::NoTime && i==-1)ns=0;
        if(mode==Mode::Backward && i==-1)ns-=50000000;
        if(mode==Mode::Stale && i==0)ns+=76000000;
        if(mode==Mode::SlowXR && i>=0)ns=50000000000LL+int64_t(std::llround(1.e9*(i-2)/hz))+44000000;
        const int n=i+2+int(mode==Mode::Double);
        float x=i>=0?start+7.f:i==-1&&!duplicate?start+3.f:start+std::clamp(n,rest?-1:-6,0)*approach;
        const bool direct=lane!=Lane::Original;
        const float baseX=lane==Lane::World?-184528.7f:0.f;
        const float baseY=lane==Lane::World?-289061.3f:0.f;
        if(direct){
            const float lead=(lane==Lane::Reverse?-.1f:.1f)*float(at(-2)-at(-3));
            const float from=lane==Lane::Short?-40.f:-43.f-.1f*timing.extraMm;
            const float end=lane==Lane::Padding?-26.35f:lane==Lane::Short?-25.9f:-25.8f;
            x=i>=0?end:i==-1?-36.2f:i==-2?from+lead:from;
            if(lane==Lane::LongBody || lane==Lane::LongPlate)
                x=i>=0?end:-36.2f+std::max(-9,i+1)*11.f;
            if(lane==Lane::Ramp || lane==Lane::RampOpen){
                const int packets=std::clamp(int(std::lround(.05*hz)),3,7);
                const float onset=.1f*float(at(1-packets)-at(-packets));
                const float f=float(i+packets-1)/float(packets-1);
                x=i<=-packets?from:i>=0?end:from+onset+(end-from-onset)*f*(.72f+.28f*f);
            }
            if(lane==Lane::Overlap)x+=18.f;
            if(lane==Lane::Turn)x=i>=0?end:i==-1?-35.f:i==-2?-31.f:-35.8f;
        }
        if(timing.frames)x=timing.start+timing.travel*float(std::clamp(i+timing.frames,0,timing.frames))/float(timing.frames);
        float tracked=x;
        if(mode==Mode::Inconsistent && i==-1)tracked+=.1f;
        if(mode==Mode::Quantized && i==-1)tracked+=.004f;
        if(mode==Mode::Early)tracked=i<0?start:start+7.f;
        if(mode==Mode::MovedBody)tracked=start;
        if(mode==Mode::Reverse && i>=0)tracked=start-7.f;
        if(mode==Mode::Stationary && i>=0)tracked=start;
        if(mode==Mode::Tiny && i>=0)tracked=start+.2f;
        const float z=mode==Mode::Lift ? 100.f+(tracked-start)*.6f:100.f;
        if(mode==Mode::Lift)tracked=start+(tracked-start)*.8f;
        const float shift=mode==Mode::GripShift&&i==-1?.3f:0.f;
        const atk::V3 grip{dir*tracked+shift,0,z},tip{dir*tracked,32,z},hands[]={{dir*tracked,-8,z},grip};
        const bool observe=mode!=Mode::Disabled || i!=-1;
        contactSamples.sample(intent,now,tip,grip,observe,mode!=Mode::Unsteady,ns);
        const float trigger=mode==Mode::Charge && i>=-3 ? 1.f:0.f;
        const bool recognized=intent.step(now,tip,hands,two,trigger,acfg,observe,false,!combat_style::classic())&atk::E_SWING;
        if(recognized){++c.events;last=now;}
        const auto pass=physicalPass.sample(now,intent.motionAt,intent.swingBeganAt,recognized,intent.armed,
                    intent.lastSpeed<acfg.rearmSpeed,intent.turns,cfg.rearmMs);
        physicalStroke=pass;
        if(mode==Mode::Interrupt && i==-1)contactSamples.trace={};
        if(mode==Mode::Cleared && i==0)physicalPass.rearmed=true;
        if(mode==Mode::AntiWiggle && i>=0){
            contactSamples.arcs.repeating=true;contactSamples.arcs.reversals=4;
            contactSamples.arcs.tick=now;
        }
        if(!xtN || now-xt[(xtW+63)%64].ms>=8){
            auto &q=xt[xtW];q.ms=xtAt=now;q.p[0]=dir*tracked*.01f;q.p[1]=timing.cm*.01f;q.p[2]=z*.01f;
            xtW=(xtW+1)%64;if(xtN<64)++xtN;
        }
        const float depth=surface==0?25.f:surface==1?72.f:surface==3?98.f:120.94f;
        melee::Target targets[2]{};
        const int count=crowd?2:1;
        regGen[0]=mode==Mode::Replaced && i>=0?3:1;
        for(int j=0;j<count;j++){
            auto &t=targets[j];
            t.id=melee::bodyOwnerId(j,regGen[j]);t.r=26.f;t.stroke=pass;
            t.a={baseX,baseY+depth,25};t.b={baseX,baseY+depth,170};
            if(timing.targetOffset)t.a.x=t.b.x=baseX+dir*timing.targetOffset;
            if(direct && lane!=Lane::Open && lane!=Lane::RampOpen && (lane!=Lane::Unseen || i>=0) &&
               !(lane==Lane::MidNoShield && i==-2)){
                auto& plate=t.shield;
                plate.slot=17;
                plate.item=(lane==Lane::Changed && i>=0) || (lane==Lane::MidSwap && i<=-2) ? 3:1;
                plate.definition=lane==Lane::DefSwap && i>=0 ? 3:2;
                if(lane==Lane::SlotSwap && i>=0)plate.slot=18;
                if(lane==Lane::ProxySwap && i>=0)t.r=27.f;
                if(lane==Lane::MidPending && i==-2)t.shieldPending=true;
                const float side=lane==Lane::MidPoseJump && i<=-2 ? 200.f:lane==Lane::Front || lane==Lane::LongPlate?-31.f:
                                 lane==Lane::EarlierPlate?-39.f:lane==Lane::Late?-23.9f:lane==Lane::MovingPlate && i<0 ? -49.f:40.f;
                const float plateX=timing.frames && lane==Lane::EarlierPlate?-21.f:timing.frames && lane==Lane::Front?-12.f:side;
                plate.center={baseX+dir*plateX,baseY+depth,100};
                plate.radius={2,34,34};
                if(lane==Lane::ScaleSwap && i>=0)plate.radius.y=35.f;
                plate.axis[0]={1,0,0};plate.axis[1]={0,1,0};plate.axis[2]={0,0,1};
            }
            if(mode==Mode::Reach)t.a.y=t.b.y=122.f;
            if(mode==Mode::EnemyOnly&&i>=0)t.a.x=t.b.x=dir*-7.f;
            t.swingAt=last?last+skew:0;t.swingClockNow=now+skew;
            t.reeval=t.reevalPass=last&&now-last<400;
            if(mode!=Mode::NoReview)t.review=reviewBladeMotion;
            if(mode==Mode::Plate)t.shieldPending=true;
        }
        const float hand=dir*((mode==Mode::EnemyOnly && i>=0)?start:x);
        melee::Edge edge{{hand+baseX,baseY,100},{hand+baseX,baseY+timing.cm,100}};
        edge.source=mode==Mode::Source&&i<0?melee::Edge::Published:melee::Edge::Fitted;
        if(lane==Lane::MidSource && i<=-2)edge.source=melee::Edge::Published;
        edge.limited=(mode==Mode::Limited&&i==-1) || (lane==Lane::MidLimited&&i==-2);
        edge.poseNs=ns;
        auto rules=cfg;
        filters(rules,targets,count,now+(i==0&&mode==Mode::Expired?51:0),0);
        if(i==0){
            if(lane==Lane::ReadSwap)targets[0].shield.item=5;
            if(mode==Mode::Origin)core.breakPath();
            if(mode==Mode::Cooldown)core.stamp(0,now-100,now+skew-100);
            if(mode==Mode::NoExit)core.needExit[0]=true;
            if(mode==Mode::Reentry)core.outSince[0]=now-15;
            if(mode==Mode::Refused||mode==Mode::Stopped||mode==Mode::Pending){
                core.refusedPass[0]=pass;core.refusedOwner[0]=targets[0].id;
                if(mode==Mode::Stopped){core.stoppedAt[0]=now-18;core.retryAt[0]=now+130;}
                if(mode==Mode::Pending)core.pendingMotion[0].at=now-18;
            }
            if(mode==Mode::SamePass){
                core.ownerAt[0]=now-400;core.hitOwner[0]=targets[0].id;core.ownerStroke[0]=pass;
            }
        }
        const melee::V3 body={mode==Mode::MovedBody?dir*x:baseX,baseY,0};
        melee::Hit h[2]{};
        const int nh=core.step(now,edge.guard,edge.tip,targets,count,rules,h,2,{},&body,0,&edge);
        for(int k=0;k<nh;++k){
            auto &hit=h[k];
            if(!motionCheck(core,&hit,now,0,targets,count,&edge))continue;
            if(hit.target!=targets[0].id){++c.other;continue;}
            ++c.first;c.enter=i;c.endedInside+=hit.endedInside;
            c.plate+=hit.shieldSlot==17;
            c.solid+=hit.clearedShield==17 && hit.bodyTime==0.f && hit.plateTime>1.f;
            c.body+=hit.clearedShield==17 && hit.bodyTime>0.f && hit.bodyTime<=1.f && hit.plateTime>1.f;
            c.room+=hit.cutFrom!=0;
            if(hit.speed>=cfg.minSpeed && hit.travel>=cfg.minTravelCm && hit.stroke &&
               !physicalPass.rearmed && (!waiting || physicalPass.recognizedPass))++c.eligible;
        }
    }
    return c;
}
int main(){
    int tests=0,failures=0,first=0,guarded=0,controls=0,accelerated=0,entered=0;
    for(bool classic:{false,true})for(int hz:{55,58,60,64,66,72,75,80,90,100,110,120,144,165,180,240})
    for(bool two:{false,true})for(int dir:{1,-1}){
        combat_style::useClassic=classic;
        const int skew=two?7234:-2533;
        auto check=[&](bool pass,Mode mode,int surface,Counts r,const char* label){
            ++tests;
            if(pass)return;
            if(++failures<=22)std::printf("%s style%d hz%d surface%d mode%d first%d other%d events%d room%d at%d\n",
                          label,classic,hz,surface,int(mode),r.first,r.other,r.events,r.room,r.enter);
        };
        for(int surface:{0,1,2}){
            const auto guard=run(hz,two,dir,Mode::Reused,surface,true,true,skew,false);
            const auto plain=run(hz,two,dir,Mode::Reused,surface,false,true,skew,false);
            check(guard.first==1 && guard.other==1 && guard.eligible==1 && guard.events==1 &&
                  !guard.room && guard.enter==0 && guard.endedInside==(surface!=2),Mode::Reused,surface,guard,"guard");
            check(plain.first==1 && plain.other==1 && plain.eligible==1 && plain.events==1 &&
                  !plain.room && plain.enter==0,Mode::Reused,surface,plain,"plain");
            guarded+=guard.first;
            if(surface!=2){
                for(auto mode:{Mode::Regular,Mode::Reused}){
                    const auto single=run(hz,two,dir,mode,surface,false,false,skew,true);
                    check(classic ? !single.first : (single.first==1 && single.eligible==1 &&
                        single.room==1 && single.enter==0 && single.events<=1),mode,surface,single,"from rest");
                    first+=single.first;
                }
            }
        }

        if(!classic){
            // XR reuse after rest must not rescue a withdrawal. The
            // blade moves from -52 to -42, repeats, then reaches -35.
            // The first two axes are crossed. The others lie behind it.
            for(int offset:{-35,-50,-60,-68,-70,-73,-79}){
                const Timing t{70.f,0,0,0,0,0,float(offset)};
                const auto r=run(hz,two,dir,Mode::Reused,1,false,false,skew,true,Lane::Original,t);
                if(offset>=-50){
                    check(r.first==1 && r.room==1 && r.enter==0 && r.eligible==1,
                          Mode::Reused,offset,r,"across axis");
                    ++first;
                }else{
                    check(!r.first,Mode::Reused,offset,r,"withdrawing");++controls;
                }
            }
            // The owner capture was paced at 72 Hz with a 70 cm blade.
            // Vary only the prior rest and stroke travel by millimetres.
            if(hz==72)for(int restMs=-3;restMs<=3;++restMs)for(int mm=0;mm<=8;++mm){
                const Timing timing{70.f,mm,restMs};
                for(auto lane:{Lane::Open,Lane::Exposed}){
                    const auto r=run(hz,two,dir,Mode::Regular,1,false,false,skew,true,lane,timing);
                    check(r.first==1 && r.eligible==1 && r.enter==0 && !r.plate &&
                          r.body==(lane==Lane::Exposed),Mode::Regular,int(lane),r,"72 Hz");
                    accelerated+=r.first;
                }
                for(auto lane:{Lane::EarlierPlate,Lane::Front,Lane::MidLimited,Lane::MidPending,
                               Lane::MovingPlate,Lane::Padding}){
                    const auto r=run(hz,two,dir,Mode::Regular,1,false,false,skew,true,lane,timing);
                    // Some full-speed entries pass through the existing
                    // long room check after a recovered read. Keep them.
                    const bool original=lane==Lane::MidLimited || lane==Lane::MidPending;
                    check(!r.room && (original ? r.first<=1 : !r.first),Mode::Regular,int(lane),r,"72 Hz control");
                    ++controls;
                }
            }
            // A 1 m/s lead-in precedes two or more strike-speed packets.
            // These packets independently travel over 14 cm and enter
            // the unpadded body. The shield is entirely clear of the cut.
            for(auto lane:{Lane::Open,Lane::Exposed,Lane::World,Lane::Ramp,Lane::RampOpen}){
                const auto r=run(hz,two,dir,Mode::Regular,1,false,false,skew,true,lane);
                check(r.first==1 && r.eligible==1 && r.room==1 && r.enter==0 &&
                      r.body==(lane!=Lane::Open && lane!=Lane::RampOpen) && !r.plate,Mode::Regular,int(lane),r,"acceleration");
                accelerated+=r.first;
            }
            for(auto lane:{Lane::Front,Lane::Late,Lane::Padding,Lane::Changed,Lane::ReadSwap,
                           Lane::Unseen,Lane::Short,Lane::Turn,Lane::Overlap,Lane::SlotSwap,
                           Lane::DefSwap,Lane::ProxySwap,Lane::ScaleSwap,Lane::MovingPlate,Lane::EarlierPlate,
                           Lane::MidSwap,Lane::MidPending,Lane::MidLimited,Lane::MidSource,Lane::MidNoShield,Lane::MidPoseJump}){
                const auto r=run(hz,two,dir,Mode::Regular,1,false,false,skew,true,lane);
                check(!r.first,Mode::Regular,int(lane),r,"shield control");
                ++controls;
            }
            // A small backswing followed by a full strike can register by
            // the original path. Never use the supplemental window here.
            const auto reverse=run(hz,two,dir,Mode::Regular,1,false,false,skew,true,Lane::Reverse);
            check(!reverse.room && reverse.first<=1,Mode::Regular,int(Lane::Reverse),reverse,"turn");
            ++controls;
            for(auto lane:{Lane::LongBody,Lane::LongPlate}){
                const auto r=run(hz,two,dir,Mode::Regular,1,false,false,skew,false,lane);
                check(r.first==1 && !r.room && r.enter==0 &&
                       r.body==(lane==Lane::LongBody) && r.plate==(lane==Lane::LongPlate),
                       Mode::Regular,int(lane),r,"original plate order");
                ++controls;
            }
            for(auto m:{Mode::Dodge,Mode::Lunge,Mode::Incoming,Mode::Defense,Mode::AntiWiggle,
                        Mode::Limited,Mode::NoReview,Mode::Lift,Mode::Source,Mode::Origin,
                        Mode::Cooldown,Mode::NoExit,Mode::Stopped,Mode::Cleared,Mode::Replaced,
                        Mode::Reentry,Mode::Refused,Mode::SamePass,Mode::Pending,Mode::Charge,
                        Mode::Unsteady,Mode::Disabled,Mode::Plate,Mode::Expired,Mode::MovedBody,
                        Mode::NoTime,Mode::Backward,Mode::Stale}){
                const auto r=run(hz,two,dir,m,1,false,false,skew,true,Lane::Exposed);
                check(!r.first,m,1,r,"exposed control");
                ++controls;
            }
        }
        if(!classic){
            // A solid inward cut in a clear shield path starts inside.
            // A fast update rate can evict a measured endpoint before
            // the room-speed check. Keep both cases separate from padding.
            for(bool overlap:{false,true}){
                if(!overlap && hz<144)continue;
                const auto lane=overlap?Lane::Exposed:Lane::Open;
                const Timing inside{70.f,0,0,overlap?(hz<120?3:4):8,-24.f,overlap?17.2f:15.4f};
                const auto good=run(hz,two,dir,Mode::Regular,1,false,false,skew,true,lane,inside);
                check(good.first==1 && good.enter==0 && !good.plate && good.room==1 && good.eligible==1 &&
                      good.endedInside && (!overlap||good.solid==1), Mode::Regular,int(lane),good,overlap?"inside":"evicted");
                entered+=good.first;
                const auto due=run(hz,two,dir,Mode::Regular,1,true,false,skew,true,lane,inside);
                check(!due.first,Mode::Regular,int(lane),due,"owed control");++controls;
                const auto near=run(hz,two,dir,Mode::Regular,3,false,false,skew,true,lane,inside);
                check(!near.first,Mode::Regular,int(lane),near,"padding control");++controls;
                auto withdrawal=inside;withdrawal.start=2.f;
                const auto out=run(hz,two,dir,Mode::Regular,1,false,false,skew,true,lane,withdrawal);
                check(!out.first,Mode::Regular,int(lane),out,"withdrawal");++controls;
                for(auto m:{Mode::Dodge,Mode::Lunge,Mode::Incoming,Mode::Defense,Mode::AntiWiggle,
                            Mode::Limited,Mode::NoReview,Mode::Lift,Mode::Source,Mode::Origin,Mode::Interrupt,
                            Mode::Cooldown,Mode::NoExit,Mode::Stopped,Mode::Cleared,Mode::Replaced,
                            Mode::Refused,Mode::SamePass,Mode::Pending,Mode::Charge,Mode::Unsteady,
                            Mode::Disabled,Mode::Plate,Mode::Expired,Mode::MovedBody,Mode::NoTime,Mode::Backward,Mode::Stale}){
                    const auto r=run(hz,two,dir,m,1,false,false,skew,true,lane,inside);
                    check(!r.first,m,int(lane),r,"inside control");++controls;
                }
                if(overlap){
                    for(auto shape:{Lane::EarlierPlate,Lane::Front,Lane::MidSwap,Lane::MidPending,
                                    Lane::Changed,Lane::SlotSwap,Lane::MidLimited,Lane::MidSource,Lane::MidPoseJump}){
                        const auto r=run(hz,two,dir,Mode::Regular,1,false,false,skew,true,shape,inside);
                        check(!r.first,Mode::Regular,int(shape),r,"covered");++controls;
                    }
                }
            }
        }
        for(int k=int(Mode::DistinctHold);k<int(Mode::Count);++k){
            auto mode=Mode(k);
            for(bool rest:{false,true}){
                if(!rest && mode==Mode::Short)continue;
                const auto r=run(hz,two,dir,mode,1,!rest,false,skew,rest);
                check(!r.first,mode,1,r,rest?"rest control":"guard control");
                ++controls;
            }
        }
    }
    std::printf("Short contacts %d checks, %d isolated first entries, %d guarded entries, %d accelerating, %d inside, %d controls, %d failures\n",
                 tests,first,guarded,accelerated,entered,controls,failures);
    return failures?1:0;
}
'''
test = out/'guarded_sample.cpp'
exe = out/'guarded_sample.exe'
test.write_text(cpp.replace('@XT@',xt).replace('@SHARE@',share).replace('@GATE@',gate)
               .replace('@JUDGE@',judge).replace('@REVIEW@',review).replace('@REJECT@',reject).replace('@HAND@',hand),encoding='utf8')
flags = getattr(subprocess,'BELOW_NORMAL_PRIORITY_CLASS',0)
cc = args.compiler / 'clang++.exe' if args.compiler.is_dir() else args.compiler
subprocess.run([cc,'-std=c++17','-O1','-static','-I',src,test,'-o',exe],check=True,creationflags=flags)
subprocess.run([exe],check=True,creationflags=flags,timeout=30)

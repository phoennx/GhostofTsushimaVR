"""Slow entry and acceleration through the real melee core and room-motion checks.
The game clock, registry and defense state are stand-ins. No game is launched.
"""
import argparse
from pathlib import Path
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler', type=Path, required=True)
args = parser.parse_args()
root = Path(__file__).resolve().parents[1]
src = root / 'mod/src'
out = root / 'build/contact-motion-retry'
out.mkdir(parents=True, exist_ok=True)
game = (src/'gotvr.cpp').read_text(encoding='utf8')
review = game[game.index('static melee::MotionReview reviewBladeMotion('):].split('\n}',1)[0]+'\n}'
measure = game[game.index('static bool xtMotion('):].split('return true; }',1)[0]+'return true; }'
share = next(line for line in game.splitlines() if 'inline bool shareRefuses(' in line)
reject = game[game.index('const auto rejectSlow=[&](){'):].split('        float hv9', 1)[0]
assert game.count('if (fp::rigKind.load()!=634) rejectSlow();') == 2
assert 'if(openContact && !dog && !heavy && !woodenLesson && !targetingLesson)' in game
assert 'if (low) { T.review=nullptr;' in game
cpp = r'''
#include "combat_style.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include "melee.h"
#include "combat_contact_identity.h"
#include "combat_policy.h"
#include "strike_motion.h"
using u64=uint64_t;
struct XTip {float p[3];u64 ms;float hp[3];};
static XTip xt[64];static int xtW=0,xtN=0;
static bool tracking=true;
static bool xtCurrent(){return tracking;}
static void logf(const char*,...){}
@SHARE@
@MEASURE@
struct Scalar {u64 value=0;u64 load()const{return value;}};
static constexpr int NR=1;
static int dummy=1;
static int* reg[]={&dummy};
static uint32_t regGen[]={1};
static int *clashAtt=nullptr,*defAtt=nullptr;
static u64 clashAt=0,defAt=0;
static int stumbleMs=2500,ppOpenMs=600;
static float hitHandMin=1.2f,hitHandShare=.35f,swingLungeMinSpeed=4.f;
struct P {int*load(){return nullptr;}}ppAtt;
static Scalar ppFirst,g_flatRender,g_mythStandoff,g_mythNoHits,g_ghOn,g_simTicks,g_consumedLocalOrigin;
static bool g_playFlat=false;
static struct {int xr=4;} g_cfg;
static bool veto=false,stepActive=false,claimed=false,dodging=false;
static int phaseNow=0;
static u64 GetTickCount64(){return g_simTicks.value*16+90000;}
static bool activityBody(){return false;}
static bool bladeStepActive(){return stepActive;}
static bool dodgeProtected(u64){return dodging;}
static bool bladeClaimed(int,u64){return claimed;}
static bool adultDefenseBlocks(int*,u64){return veto;}
static u64 ctFor(int*){return 0;}
namespace fp {static Scalar rigKind{655},rigEpoch{9};}
namespace gtr {static bool inCombo(int*){return false;}static int phase(int*){return phaseNow;}}
namespace vrin {static bool manualThird(){return false;}}

static atk::Cfg acfg;
static atk::Intent intent;
static combat_contact::BladePass physicalPass;
static u64 xtAt=0;

@REVIEW@

enum Change {
    None, Defense, Claim, Dodge, Step, Incoming, LostTracking, NewScene, Recenter,
    Generation, Source, MissedFrame, Exit, Brush, Assist, Shield, LostTarget, Suspended,
    BeforeRecognition, GapBeforeRecognition, StaleMotion, NewOrigin, Paused, Count
};
struct Trial {int first=-1,accepted=-1,retries=0,hits=0;};
static Trial replay(int hz,float start,float initial,float speed,int accel,
                    float targetV,float extra,int changeTime,Change change,bool two,
                    melee::Edge::Source source) {
    g_simTicks.value=xtAt=xtW=xtN=0;
    veto=claimed=stepActive=dodging=false;phaseNow=0;tracking=true;g_flatRender.value=0;
    g_consumedLocalOrigin.value=2;regGen[0]=1;fp::rigEpoch.value=9;
    acfg={};acfg.minSpeed=1.8f;acfg.minTravelCm=14;acfg.rearmSpeed=.8f;
    intent={};physicalPass={};
    melee::Cfg c;c.rigidArc=true;c.sweepMs=1;c.oneTarget=0;
    c.bladeSkipCm=15;c.contactCm=10;c.minTravelCm=14;c.minSpeed=1.8f;
    melee::Target t{};t.id=1;t.r=26;t.review=reviewBladeMotion;
    melee::Core core{};melee::V3 body{};melee::Hit h[4]{};
    u64 sw=0,refusal=0;Trial result;
    int after=0;
    for(int frame=-hz/2;frame<hz/4;++frame) {
        const int ms=(int)std::lround(1000.*frame/hz);
        const u64 now=10000+ms;
        const float dt=std::clamp(ms,0,accel);
        float x=start+.1f*(ms<0 ? initial*ms :
            (accel ? initial*dt+.5f*(speed-initial)*dt*dt/accel+speed*(ms-dt) : speed*ms));
        float y=-.1f*(targetV*ms+extra*std::max(0,ms-changeTime));
        const atk::V3 grip[2]={{x,0,100},{x,0,100}};
        const bool event=(intent.step(now,{x,85,100},grip,two,0.f,acfg)&atk::E_SWING)!=0;
        t.stroke=physicalPass.sample(now,intent.motionAt,intent.swingBeganAt,event,intent.armed,
                                    intent.lastSpeed<acfg.rearmSpeed,intent.turns,c.rearmMs);
        if(event)sw=now;
        t.reeval=t.reevalPass=sw && now-sw<400;t.swingAt=sw;t.swingClockNow=now;
        t.id=1;t.a={y,17,25};t.b={y,17,170};t.awaitMotion=false;t.owner=-1;
        melee::Edge edge{{x,0,100},{x,105,100}};edge.source=source;
        if(refusal)++after;
        if(now-xtAt>=8 && !(change==StaleMotion && refusal)){
            auto& q=xt[xtW];q.ms=xtAt=now;q.p[0]=x*.01f;q.p[1]=.85f;q.p[2]=1.f;
            xtW=(xtW+1)%64;if(xtN<64)++xtN;
        }
        ++g_simTicks.value;
        int nt=1;
        if(after==1){
            switch(change){
            case Defense:veto=true;break;
            case Claim:claimed=true;break;
            case Dodge:dodging=true;break;
            case Step:stepActive=true;break;
            case Incoming:phaseNow=1;break;
            case LostTracking:tracking=false;break;
            case NewScene:++fp::rigEpoch.value;break;
            case Recenter:core.breakPath();break;
            case Generation:regGen[0]+=4096;break;
            case Source:edge.source=melee::Edge::Physical;break;
            case MissedFrame:++g_simTicks.value;break;
            case Exit:t.a.x=t.b.x=140;break;
            case Brush:core.rejectStroke(1,t.stroke,now);break;
            case Assist:core.markStruck(1,now,now);break;
            case Shield:t.id=1024*4096+1;t.owner=1;t.review=nullptr;break;
            case LostTarget:nt=0;break;
            case Suspended:t.awaitMotion=true;break;
            case NewOrigin:++g_consumedLocalOrigin.value;break;
            case Paused:g_flatRender.value=1;break;
            default: break;
            }
        }
        if(after==2){veto=claimed=dodging=stepActive=false;phaseNow=0;tracking=true;g_flatRender.value=0;}
        if((change==BeforeRecognition || change==GapBeforeRecognition) && after && after<=2){
            t.reeval=t.reevalPass=false;
            if(change==GapBeforeRecognition && after==1)dodging=true;
        }
        const int n=core.step(now,edge.guard,edge.tip,&t,nt,c,h,4,{},&body,0,&edge);
        if(!n)continue;
        assert(n==1);
        float net=0,path=0,v=0;
        assert(xtMotion(now,150.f,net,path,v));
        if(v<hitHandMin || shareRefuses(v,h[0].speed,hitHandShare,swingLungeMinSpeed)){
            assert(!h[0].reviewedAt);
            if(result.first<0)result.first=ms;
            refusal=now;
            const bool heavy=false,targetingLesson=false;
            const int k=0,j=0;
            const auto *tg=&t;
            @REJECT@
            rejectSlow();
            continue;
        }
        if(h[0].reviewedAt){
            assert(h[0].reviewedAt==refusal && h[0].endedInside && !core.pendingMotion[0].at);
            ++result.retries;
        }
        result.accepted=ms;++result.hits;
        assert(result.hits==1);
    }
    return result;
}
int main(){
    for(auto source:{melee::Edge::Fitted,melee::Edge::Published}){
        for(bool two:{false,true}){
            auto a=replay(53,-32,.4f,4,65,.5f,5,65,None,two,source);
            assert(a.first==94 && a.accepted==113 && a.retries==1);
            auto b=replay(106,-32,.4f,3.5f,0,1.38f,0,0,None,two,source);
            assert(b.first==47 && b.accepted==57 && b.retries==1);
            for(int i=0;i<Count;++i){
                auto test=replay(120,-24,0,3.5f,0,0,0,0,(Change)i,two,source);
                assert(test.first==50);
                if(i==None)assert(test.accepted==58 && test.retries==1);
                else if(i==BeforeRecognition)assert(test.accepted==75 && test.retries==1);
                else if(test.hits){std::fprintf(stderr,"unexpected hit %d ms, change %d, source %d, two %d, retries %d\n",test.accepted,i,int(source),two,test.retries);return 2;}
            }
            for(int hz:{45,53,60,72,80,90,100,120,144}){
                auto slow=replay(hz,-26,.4f,5,0,0,0,0,None,two,source);
                assert(slow.hits==1);
                assert(!replay(hz,-32,0,0,0,2,0,0,None,two,source).hits);
            }
        }
    }
    std::puts("Contact acceleration, fresh tracked motion, delayed recognition, cancellation and single-hit checks passed");
}
'''
cpp = cpp.replace('@SHARE@',share).replace('@MEASURE@',measure).replace('@REVIEW@',review).replace('@REJECT@',reject)
fixture = out/'retry.cpp'
fixture.write_text(cpp,encoding='utf8')
exe = out/'retry.exe'
subprocess.run([args.compiler/'clang++.exe','-std=c++17','-O2','-static','-I'+str(src),fixture,'-o',exe],check=True)
subprocess.run([exe],check=True,timeout=30)

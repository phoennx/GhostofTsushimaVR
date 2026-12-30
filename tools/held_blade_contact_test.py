"""Exercise the real contact core and the final tracked-motion check.
The blade, controller and opponent histories are synthetic. No game or headset.
"""
import argparse
from pathlib import Path
import subprocess

p = argparse.ArgumentParser(description=__doc__)
root = Path(__file__).resolve().parents[1]
p.add_argument('--compiler', type=Path, required=True)
p.add_argument('--output', type=Path, default=root/'build/held-blade-contact')
p.add_argument('--source', type=Path, default=root/'mod/src/gotvr.cpp')
args = p.parse_args()
game = args.source.read_text(encoding='utf8')
judge = game[game.index('static int judgeBlade('):]
enqueue = judge.index('        const float u = fminf(1.0f, fmaxf(0.0f, (h[k].speed - mcfg.minSpeed)')
guard = judge.find('        const bool heldCharge=strikeKind==1')
# Running on the pre-fix code is a useful failing negative control.
check = '' if guard < 0 else judge[guard:enqueue]
if guard >= 0:
    assert judge.index('liftOnPlate=true;') < guard < enqueue < judge.index('Req &R = q[qn++];')
    assert judge.index('combat_contact::LateIntercept intercept{};') < guard
room = game[game.index('static bool xtMotion('):].split('return true; }', 1)[0] + 'return true; }'
share = next(s for s in game.splitlines() if 'inline bool shareRefuses(' in s)

cpp = r'''
#include "combat_style.h"
#include "combat_contact_identity.h"
#include "melee.h"
#include "strike_motion.h"
#include "heavy_thrust.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
using u32=uint32_t;
static constexpr int NR=1,j=0;
static u32 regGen[NR]{7};
using u64=uint64_t;
using combat_contact::BladePass;
static int tested=0;
static void require(bool ok,const char* message,int hz=0,int mode=0) {
    ++tested;
    if(!ok){std::fprintf(stderr,"FAIL %s at %d Hz, case %d\n",message,hz,mode);std::exit(1);}
}
static struct {int xr=4;} g_cfg;
static bool g_playFlat=false;
static std::atomic<bool> g_flatRender=false,g_mythStandoff=false,g_ghOn=false;
namespace fp {static std::atomic<int> rigKind{655};}
namespace vrin {static bool third=false;static bool manualThird(){return third;}}
static float swingLungeMinSpeed=4.f;
struct XTip {float p[3];u64 ms;float hp[3];};
static XTip xt[64];static int xtW=0,xtN=0;
static bool xtCurrent(){return true;}
@ROOM@
@SHARE@
static strike_motion::ContactSamples contactSamples;
static int queue(melee::Core &core,melee::Hit *h,int n,u64 now,const atk::Intent& intent,
                 const BladePass& physicalPass,const atk::Cfg& acfg,float hv9,
                 int strikeKind=0,bool targetingLesson=false,bool liftOnPlate=false,bool before=false,
                 bool ownStep=false) {
    const bool heavy=strikeKind!=0;
    int queued=0;
    for(int k=0;k<n;++k){
#define logf(...) (void)0
        if(!before) {
        const bool counterCut=false;
        // Ordinary tick. A missed-tick contact must also own this pass and
        // have an independent tracked trajectory (blade_hitch_contact_test).
        const bool recovered=false,ownsStroke=false;
@CHECK@
        }
#undef logf
        ++queued;
    }
    return queued;
}
enum Case {Wobble, Body, Previous, LastHold, Stationary, Shift, Slow, Early, Forward, Swing,
           Snap, Wrist, Slowing, Reversal, RepeatedPose, Minimum, MinWrist, ShortCut, ShortWrist, Compact, Arc, Accelerate, Mixed, Overlap, ChargedHold, PaidCut, PaidThrust, Grace, Count};
struct Trial {int candidates=0,contacts=0,passes=0,charged=0,okAfter=0,spends=0,strike=0;float room=0,closing=0,travel=0;};
static Trial trial(int hz,int kind,bool two,melee::Edge::Source source,
                   bool classic=false,int boundary=0,int continued=0,int lag=0,bool before=false) {
    combat_style::useClassic=classic;
    g_playFlat=boundary==4;g_flatRender=boundary==5;g_mythStandoff=boundary==6;
    g_ghOn=boundary==7;vrin::third=boundary==8;fp::rigKind=boundary==9?634:655;
    g_cfg.xr=boundary==10?0:4;
    contactSamples={};xtN=xtW=0;
    atk::Cfg acfg{};acfg.minSpeed=1.8f;acfg.minTravelCm=14.f;
    melee::Cfg cfg{};cfg.minSpeed=acfg.minSpeed;cfg.minTravelCm=acfg.minTravelCm;
    cfg.sweepMs=1;cfg.rigidArc=true;cfg.bladeSkipCm=15;cfg.contactCm=10;
    cfg.reevalInside=true;cfg.rearmMs=40;cfg.oneTarget=0;
    melee::Core core{};BladePass pass{};atk::Intent intent{};Trial result{};
    melee::Target t{};t.id=melee::bodyOwnerId(0,7);t.r=26;
    u64 last=0;heavy_thrust::Detector stab;
    const bool charging=kind>=ChargedHold;
    for(int i=-hz;i<=(continued?hz/4:0);++i){
        const int ms=int(std::lround(1000.*i/hz));
        const u64 now=41000+ms;
        // The target's closing velocity and the player's hand are separate
        // inputs. 4.2 m/s diagonally produces 3.36 closing, 40.7 cm in the
        // eight-sample window at 72 Hz. Full tracked poses were not recorded.
        const float active=std::max(0,ms);
        float dx=ms<=-210 ? 0.f : (i&1?1.f:-1.f)*(120.f/hz);
        float shift=0,advance=0;
        switch(kind){
        case Body: shift=dx;dx=0;break;
        case Stationary: case Shift: case Snap: dx=0;shift=ms*.24f;break;
        case LastHold: dx=std::clamp(float(ms+std::round(1000.f/hz))*.56f,-96.f,0.f);break;
        case Previous: dx=std::clamp(float(ms+40)*.56f,-96.f,0.f);break;
        case Slow: dx=std::clamp(float(ms)*.11f,-32.f,0.f);shift=ms*.13f;break;
        case PaidCut: dx=std::clamp(float(ms)*.8f,-20.f,0.f);break;
        case PaidThrust: dx=0;advance=std::clamp(float(ms)*.8f,-20.f,0.f);break;
        case Arc: case Accelerate: case Mixed: case Overlap: {
            // Incommensurate rates can present the preceding grip twice,
            // followed by a new sample on the very tick of contact.
            const bool repeated=kind==Mixed || kind==Overlap;
            const double packet=std::floor((i+1.)*72./hz-.02);
            const float elapsed=repeated?float(packet*1000./72.):float(ms);
            const float accelerating=std::clamp(1.f+elapsed/375.f,0.f,1.f);
            const float curve=kind==Accelerate ? 60.f*(accelerating*accelerating-1.f)
                : std::clamp((elapsed+(kind==Overlap?35.f:0.f))*(repeated?.29f:.1801f),-78.f,0.f);
            dx=85.f*std::sin(curve/85.f);
            advance=85.f*(std::cos(curve/85.f)-1.f);
            break;
        }
        case Minimum: case MinWrist: dx=std::clamp(float(ms)*.1801f,-67.f,0.f);break;
        case Compact: dx=std::clamp(float(ms)*.215f,-15.5f,0.f);shift=ms*.1f;break;
        case ShortCut: dx=std::clamp(float(ms)*.21f,-23.5f,0.f);break;
        case ShortWrist: dx=std::clamp(float(ms)*.43f,-24.f,0.f);break;
        case Early: dx=std::clamp(float(ms)*.56f,-23.f,0.f);break;
        case Forward: dx=0;advance=std::clamp(float(ms)*.67f,-90.f,0.f);break;
        case Swing: case Wrist: dx=std::clamp(float(ms)*.8f,-105.f,0.f);break;
        case Slowing: dx=i==0?0.f:std::clamp((float(ms)+std::round(1000.f/hz))*.8f-.06f*std::round(1000.f/hz),-105.f,0.f);break;
        case RepeatedPose: dx=std::clamp(float(std::lround(1000.*(i-(i&1))/hz))*.36f,-85.f,0.f);break;
        case Reversal: dx=std::clamp(float(ms)*-.8f,0.f,72.f);break;
        }
        if(continued==1 && i>0){dx=std::min(65.f,active*.56f);shift=0;}
        const bool wrist=kind==Wrist || kind==ShortWrist || kind==MinWrist || (kind>=Arc && kind<=Overlap);
        const atk::V3 hands[]={{wrist?0.f:dx,-10+(wrist?0.f:advance),110},
                               {wrist?0.f:dx,wrist?0.f:advance,110}};
        const auto stabEvent=stab.step(now,hands[1],{0,1,0},true,intent.charge==2);
        const bool trigger=charging && (kind!=Grace || ms<0);
        contactSamples.sample(intent,now,{dx,85+advance,110},hands[1],true,true,now*1000000ll);
        const auto ev=intent.step(now,{dx,85+advance,110},hands,two,trigger?1.f:0.f,
                                  acfg,true,stabEvent.thrust,!combat_style::classic());
        const bool event=ev&atk::E_SWING;
        if(event)last=now;
        t.stroke=pass.sample(now,intent.motionAt,intent.swingBeganAt,event,intent.armed,
            intent.lastSpeed<acfg.rearmSpeed,intent.turns,cfg.rearmMs);
        t.reeval=t.reevalPass=last && now-last<400;
        t.swingAt=last?last-2800:0;t.swingClockNow=now-2800;
        // Equivalent controller direction and actual 8 ms ring admission.
        if(!xtN || now-xt[(xtW+63)%64].ms>=8){
            auto& x=xt[xtW];x.ms=now;x.p[0]=.01f*(dx+shift);x.p[1]=.01f*advance;
            xtW=(xtW+1)%64;++xtN;
        }
        const float scale=std::max(1.f,hz/190.f);
        const float atX=35.f-.252f*scale*(continued==2?ms:std::min(0,ms));
        const float atY=47.f+.336f*scale*std::min(0,ms);
        t.a={atX,atY,25};t.b={atX,atY,175};
        // Keep the geometry fixed for an approaching opponent; turn/IK
        // and assisted movement can move the blade without controller input.
        const float wx=kind==Snap ? ms*.69f : kind==Shift ? ms*.55f :
                       kind==Body?shift:continued==2?0.f:std::min(55.f,active*.52f);
        const melee::V3 body={kind==Body?shift:0.f,0,0};
        melee::Edge edge{{wx,0,110},{wx,85,110}};edge.source=source;
        melee::Hit hit[2]{};
        int n=core.step(now,edge.guard,edge.tip,&t,1,cfg,hit,2,{},&body,0,
                        source==melee::Edge::Physical?nullptr:&edge);
        if(!n)continue;
        float net=0,path=0,room=0;
        require(xtMotion(now,150.f,net,path,room),"fresh tracking",hz,kind);
        if(room<1.2f || shareRefuses(room,hit[0].speed,.35f,4.f)){
            core.unhit(t.id,now,0);continue;
        }
        if(!i){
            result.room=room;result.closing=hit[0].speed;result.travel=hit[0].travel;
            result.passes=pass.recognizedPass;
        }
        ++result.candidates;
        if(ms==20)++result.okAfter;
        const int strikeKind=boundary==1?1:intent.strikeKind();
        if(!i){result.charged=intent.charge;result.strike=strikeKind;}
        const int accepted=queue(core,hit,n,now+lag,intent,pass,acfg,room,
                                 strikeKind,boundary==2,boundary==3,before);
        if(charging && accepted && intent.heavyReady()){intent.spend();++result.spends;}
        result.contacts+=accepted;
        if(!accepted)require(!core.passHit[0] && !core.needExit[0] && !core.ownerAt[0] &&
            !core.lastHit && !core.refusedPass[0],"no contact or cooldown spent",hz,kind);
    }
    return result;
}
enum ContactCase {Arrive,Stop,Carry,WorldOnly,BeforeTarget,TurnOnly,TurnCut,HeadOnly,Actor,NoBody,NoHistory,
                  DrawCut,DrawHold,SnapCut,SnapHold,FirstDraw,FirstSnap,LongStop,LostTracking,Lunge,FreshStamp,UnknownStamp,ThirdCopy,WrongSource,BlockedRail,FirstMute,DrawAgainst,SnapAgainst,OddDraw,OddSnap};
static int station(bool classic,int mode,bool before=false){
    combat_style::useClassic=classic;
    g_cfg.xr=4;fp::rigKind=655;vrin::third=g_playFlat=g_flatRender=g_mythStandoff=g_ghOn=false;
    xtN=xtW=0;contactSamples={};
    atk::Cfg acfg{};acfg.minSpeed=1.8f;acfg.minTravelCm=14.f;
    melee::Cfg cfg{};cfg.minSpeed=acfg.minSpeed;cfg.minTravelCm=acfg.minTravelCm;
    cfg.sweepMs=1;cfg.rigidArc=true;cfg.bladeSkipCm=15;cfg.contactCm=10;
    cfg.reevalInside=true;cfg.rearmMs=40;cfg.oneTarget=0;
    melee::Core core{}; BladePass pass{};atk::Intent intent{};
    melee::Target t{};t.id=melee::bodyOwnerId(0,7);t.r=26;
    const bool smooth=mode==TurnOnly || mode==TurnCut;
    const bool snap=mode==SnapCut || mode==SnapHold || mode==SnapAgainst || mode==OddSnap;
    const bool draw=mode==DrawCut || mode==DrawHold || mode==DrawAgainst || mode==OddDraw;
    const bool ordinary=mode==DrawCut || mode==SnapCut || mode==FirstDraw || mode==FirstSnap || mode==TurnCut || mode>=FirstMute;
    const bool odd=mode==OddDraw || mode==OddSnap;
    for(int i=-28;i<=0;++i){
        const int ms=odd?int(std::lround(1000.*i/85.)):i*14;
        const int packet=odd?int(std::lround(1000.*std::floor((i+1.)*72./85.-.02)/72.)):ms;
        const u64 now=41000+ms;
        auto advance=[](int x){return std::clamp(x*.7f,-107.f,0.f);};
        const float body=mode==Carry?advance(ms):0.f;
        const float dx=ordinary?advance(packet):mode==DrawHold||mode==SnapHold?0.f:
                       mode==LongStop||mode==HeadOnly?advance(ms+56):advance(ms+14);
        atk::V3 hands[]={{dx,-10,110},{dx,0,110}};
        const u64 turn=smooth?now:snap?40690:mode==FirstSnap?40650:mode==FirstMute&&!i?now:0;
        const auto gate=combat_contact::swingGate(now,draw?40500:mode==FirstDraw?40400:0,turn,smooth,true);
        if(mode==LostTracking && !i){intent.n=0;intent.motionAt=0;}
        else{
            contactSamples.sample(intent,now,{dx,85,110},hands[1],gate.observe,gate.assist,now*1000000ll);
            const auto ev=intent.step(now,{dx,85,110},hands,true,0.f,acfg,gate.observe,false,!classic);
            if(gate.observe)t.stroke=pass.sample(now,intent.motionAt,intent.swingBeganAt,ev&atk::E_SWING,
                intent.armed,intent.lastSpeed<acfg.rearmSpeed,intent.turns,cfg.rearmMs);
        }
        auto& x=xt[xtW];x.ms=now;
        x.p[0]=.01f*(mode==HeadOnly||mode==DrawHold||mode==SnapHold?advance(ms):dx);
        xtW=(xtW+1)%64;++xtN;
        const float actor=mode==Actor || mode==DrawAgainst || mode==SnapAgainst?.55f:mode==Carry?.275f:0.f;
        const float at=35.f-ms*actor;
        t.a={at,47,25};t.b={at,47,175};
        const float world=mode==WorldOnly || mode==Stop ? dx:advance(packet);
        melee::V3 root={body,0,0},hand={world,0,110},tip={world,85,110};
        // Fitted endpoint can still be moving when the controller is not.
        melee::Edge edge{{advance(ms),0,110},{advance(ms),85,110}};edge.source=melee::Edge::Fitted;
        // Tracking time belongs to the packet, separate from the game tick.
        const int stamped=mode==ThirdCopy ? std::min(i,-2) :
                          mode==FreshStamp || ordinary || mode==HeadOnly ? i : std::min(i,-1);
        edge.poseNs=mode==UnknownStamp?0:(41000ll+14*stamped)*1000000;
        if(mode==WrongSource && !i)edge.source=melee::Edge::Published;
        if(mode==BlockedRail && !i)edge.limited=true;
        if(mode==NoHistory && !i)core.breakPath();
        melee::Hit hit[2]{};
        const int n=core.step(now,hand,tip,&t,mode==BeforeTarget&&i?0:1,cfg,hit,2,{},
                              mode==NoBody?nullptr:&root,0,&edge);
        if(i)continue;
        if(mode==NoHistory){require(!n,"a first sample cannot supply station motion");return 0;}
        require(n==1,"station test geometrically reaches the actor",72,mode);
        float net=0,path=0,room=0;
        require(xtMotion(now,150.f,net,path,room) && room>=1.2f &&
                !shareRefuses(room,hit[0].speed,.35f,4.f),"station control reaches original gates",72,mode);
        return queue(core,hit,n,now,intent,pass,acfg,room,0,false,false,before,mode==Lunge);
    }
    return 0;
}
static void stationChecks(bool classic){
    for(int c:{Arrive,DrawCut,FirstDraw,SnapCut,FirstSnap,TurnCut,FirstMute,DrawAgainst,SnapAgainst,OddDraw,OddSnap}){
        require(station(classic,c,true)==1,"previous eligible incoming contact",72,c);
        require(station(classic,c)==1,"own motion preserved through a gate or one final repeat",72,c);
    }
    for(int c:{Stop,Carry,WorldOnly,BeforeTarget,TurnOnly,HeadOnly,Actor,NoBody,NoHistory,
               DrawHold,SnapHold,LongStop,LostTracking,Lunge,FreshStamp,UnknownStamp,ThirdCopy,WrongSource,BlockedRail})
        require(!station(classic,c),"station alone cannot convert a stationary guard",72,c);
}


static void traceChecks() {
    // A wrist cut can bend away from its initial tangent. Each segment
    // continues along the curve, and the chord still advances. Turning
    // around, a stationary endpoint or reaching the blade by walking do not.
    atk::Cfg cfg{};cfg.minSpeed=1.8f;cfg.minTravelCm=14.f;
    for(int hz:{36,45,72,90,120,144,165,240}) {
        const u64 start=41000;
        const int steps=std::max(3,int(std::lround(.1*hz)));
        for(int which=0;which<10;++which) {
            atk::Intent intent{};strike_motion::CutTrace tr{};
            u64 now=start;
            for(int i=0;i<=steps;++i) {
                const float f=float(i)/steps;
                // The tangent turns by about 25 degrees across the arc.
                atk::V3 point{4.f*f+6.f*f*(1.f-f),26.f*f,0};
                if(i==steps && which==1)point=tr.back(0).tip;
                if(i==steps && which==2)point=tr.back(2).tip;
                if(which==3)point={0.f,26.f*f,0.f};
                if(which==4)point=atk::mul(point,.4f);
                now=start+u64(std::llround(i*1000./hz));
                const long long stamp=41000000000LL+std::llround(i*1.e9/hz);
                tr.push(intent,now,i==steps && which==5?tr.back(0).ns:stamp,point,{});
                intent.lastNow=now;intent.n=std::min(i+1,atk::HN);
            }
            intent.sdir={.947f,.321f,0};
            intent.haveDir=true;intent.armed=which==6;
            if(which==7)intent.revCm=2;
            const bool allowed=tr.finishes(intent,now+(which==8?21:0),start,cfg,true,which==9?0.f:2.f);
            require(allowed==(which==0),"tracked wrist arc, direction, freshness and speed",hz,which);
        }
    }
    // 36 Hz simulation can straddle two 72 Hz packets. Full contact-point
    // speed, a continuous measured cut and a current forward step are required.
    for(int k=0;k<6;++k) {
        atk::Intent intent{};strike_motion::CutTrace tr{};
        const float end=k==1?0.f:k==2?.12f:.61f;
        const float x[]={0.f,11.f,k==3?32.f:22.f,33.f,33.f+end};
        for(int i=0;i<=4;++i) {
            const u64 now=61000+i*28;
            tr.push(intent,now,now*1000000LL,{x[i],0,0},{});
            intent.lastNow=now;intent.n=i+1;
        }
        intent.haveDir=true;intent.armed=false;intent.sdir={1,0,0};
        require(tr.finishes(intent,intent.lastNow,61000,cfg,k!=4,k==5?.7f:2.f)==(k==0),
                "braking at contact needs blade drive",36,k);
    }
}

static void replay(bool classic){
    using E=melee::Edge;
    stationChecks(classic);
    const auto control=trial(72,Wobble,true,E::Fitted,classic,0,0,0,true);
    std::printf("72 Hz %s precheck, candidates %d contacts %d recognized %d room %.3f closing %.2f travel %.2f\n",
                classic?"Classic":"Realism",control.candidates,control.contacts,control.passes,
                control.room,control.closing,control.travel);
    require(control.contacts==1 && !control.passes && std::fabs(control.room-2.4f)<.05f &&
            std::fabs(control.closing-3.36f)<.01f && std::fabs(control.travel-40.7f)<.1f,
            "control reaches prior room, share, geometry and queue conditions",72);
    const auto analogue=trial(72,Wobble,true,E::Fitted,classic);
    require(analogue.candidates==1 && !analogue.contacts,"unrecognized wobble during an enemy approach",72);
    const auto repeated=trial(50,Previous,true,E::Fitted,classic,0,2);
    require(repeated.candidates>1 && repeated.okAfter && !repeated.contacts,
            "same overlap still has no damage 20 ms later",50);
    for(bool two:{false,true})for(auto source:{E::Fitted,E::Published,E::Physical}){
        const auto stale=trial(72,ChargedHold,two,source,classic,0,0,0,true);
        require(stale.strike==1 && stale.charged==2 && !stale.passes && stale.contacts==1 &&
                stale.spends==1,"unreleased heavy control can consume charge before any swing",72);
        const auto held=trial(72,ChargedHold,two,source,classic,0,2);
        require(held.strike==1 && held.charged==2 && !held.passes && !held.contacts &&
                !held.spends,"held charge neither hits nor pays",72);
        for(int c:{PaidCut,PaidThrust,Grace}){
            const auto a=trial(72,c,two,source,classic);
            require(a.strike==(c==PaidThrust?2:1) && a.charged==(c==Grace?2:0) &&
                    a.contacts==1 && a.spends==1,"heavy strike, thrust and release-grace ownership",72,c);
        }
    }
    for(int hz:{30,36,45,50,53,60,72,80,85,90,100,106,120,144,165,180,240})
    for(bool two:{false,true})for(auto source:{E::Fitted,E::Published,E::Physical}){
        for(int c:{Wobble,Body,Stationary,Slow,Previous,LastHold,Shift,Snap}){
            const auto a=trial(hz,c,two,source,classic);
            require(a.contacts==0,"held blade, room path or stale recognition charged damage",hz,c);
            if(c==Previous)require(a.passes,"recognition remains latched after a stop",hz,c);
        }
        for(int c:{Early,Forward,Swing,Wrist,Slowing,Reversal,RepeatedPose,Minimum,MinWrist,ShortCut,ShortWrist,Compact,Arc,Accelerate}){
            const auto a=trial(hz,c,two,source,classic,0,false,1);
            const auto old=trial(hz,c,two,source,classic,0,false,1,true);
            require(old.contacts==1,"control reaches collision, hand and share gates",hz,c);
            require(a.contacts==old.contacts,"intentional contact must register once",hz,c);
            if(c==Early && hz==72)require(!a.passes,"early control precedes recognition",hz,c);
            require(!trial(hz,c,two,source,classic,0,false,51).contacts,"stale offer",hz,c);
        }
        if(hz>=80){
            const auto a=trial(hz,Mixed,two,source,classic);
            require(a.contacts==1,"cut continues across repeated packets and noninteger rates",hz);
            const auto b=trial(hz,Overlap,two,source,classic);
            require(!b.contacts,"no hit for held endpoint after repeated packets",hz);
        }
        const auto fresh=trial(hz,Wobble,two,source,classic,0,true);
        require(fresh.contacts==1,"fresh cut from an existing overlap",hz);
        for(int boundary=1;boundary<=10;++boundary)
            require(trial(hz,Stationary,two,source,classic,boundary).contacts==1,
                    "heavy, lesson, defensive plate and scripted contexts unchanged",hz,boundary);
    }
}
int main(){
    traceChecks();replay(false);replay(true);
    std::printf("PASS held-blade contact checks: %d, both styles, 17 update rates, fitted/published/fallback, one/two hands\n",tested);
}
'''
args.output.mkdir(exist_ok=True, parents=True)
fixture = args.output / 'held.cpp'
exe = args.output / 'held.exe'
fixture.write_text(cpp.replace('@ROOM@',room).replace('@SHARE@',share).replace('@CHECK@',check),encoding='utf-8')
cxx = args.compiler/'clang++.exe' if args.compiler.is_dir() else args.compiler
subprocess.run([cxx,'-std=c++17','-O2','-static','-I'+str(root/'mod/src'),fixture,'-o',exe],check=True)
subprocess.run([exe],check=True,timeout=30)

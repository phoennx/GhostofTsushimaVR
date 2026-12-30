"""Execute production lesson eligibility, blade admission, parry/offense and speed boundaries.

Only native memory/API boundaries are simulated. Extracted vrBlade fragments are
unmodified; the real lesson adapter and melee core execute in the fixture.
This does not establish native hit delivery or headset acceptance.
"""
from pathlib import Path
import argparse
import ast
import subprocess

root = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler', type=Path, required=True)
p.add_argument('--source', type=Path, default=root/'mod/src/gotvr.cpp')
p.add_argument('--output', type=Path, default=root/'build/prologue-target-reach-integration-check')
a = p.parse_args()
source = a.source.read_text()
cross_pulse = source[source.index('static void weaponCrossPulse('):source.index('static void noteBladeContact(')]
blade = source[source.index('static int vrBlade('):]
prefix = blade[:blade.index('    u8 *hero = fp::heroPtr(); float hp3[3];')]
split_defense = 'bool woodenDefenseOnly=' in prefix
prefix = prefix.replace('static int vrBlade(', 'static int admission(', 1)+(
    '    return woodenDefenseOnly?2:1;\n}\n' if split_defense else '    return 1;\n}\n')
# Admission now builds the same physical blade before seeding a young stroke.
# Reuse that construction and the real sweeps, with the fixture's own actor table.
geometry = blade[blade.index('    melee::V3 tip = melee::v3(tipW[0]'):blade.index('    if(woodenLesson || strikeKind==2 || targetingLesson)')]
geometry += blade[blade.index('    g_bA[0] = gd.x;'):blade.index('    return judgeBlade(')]
cap = blade[blade.index('        float hv9 = -1.0f;'):blade.index('        /* 0.19.51 (owner, v60:')]
assert geometry.index('if (pcMode == 3)') < geometry.index('if (pcMode != 3)') < geometry.index('prologue_target_reach::extend(')
assert 'core.step(now, gd, contactTip,' in geometry
# Independent data may be shared with the eligibility fixture; do not execute its
# Python runner/import side effects. Its C++ harness precedes its own main.
tree = ast.parse((root/'tools/prologue_targeting_game_test.py').read_text())
assignment = next(n for n in tree.body if isinstance(n, ast.Assign) and any(isinstance(t, ast.Name) and t.id == 'cpp' for t in n.targets))
runtime = assignment.value.func.value.value.split('int main(){', 1)[0]
memory = (root/'tools/prologue_targeting_test.cpp').read_text().split('int main(){', 1)[0]
runtime = runtime.replace('@MEMORY@', memory)
runtime = runtime.replace('static int resetReq=1,g_mythStandoff=1,',
                          'static std::atomic<int>g_mythStandoff{1};static int resetReq=1,')
start = source.index('static bool handoffToTargeting()')
tick = source.index('static void tick(int state, int prevState, bool onHilt', start)
entry = source.index('const int jm = cbt::gtr::jinMode.load()', tick)
arm = source.index('if (soOn && soState == 0 && nativeEntry)', entry)
runtime = runtime.replace('@HANDOFF@', source[start:tick]).replace('@ENTRY@', source[entry:arm])

cpp = runtime+r'''
#include "combat_style.h"
#include "melee.h"
#include "prologue_target_reach.h"
#include "training_defense.h"
#include "training_stroke.h"
#include <cstdlib>
static void check(bool ok,const char*why){if(!ok){std::printf("FAIL %s\n",why);std::exit(1);}}
static bool close(float a,float b){return std::abs(a-b)<.001f;}
#include "combat_contact_identity.h"
struct {float unitsPerM=100;int xr=4;}g_cfg;
#include "strike_motion.h"
static atk::Cfg acfg;
static std::atomic<bool> g_ghOn{false};
namespace eg { static bool guardedFollowUp(int,u64){return true;} }
static atk::Intent intent;
static strike_motion::ContactSamples contactSamples;
static const char* enemyLabel(u8*){return "lesson";}
static combat_contact::BladePass physicalPass;
static std::atomic<u64>g_lastSwingAt{1000};
static bool hitOn=true,strikeOk=true;
static melee::Core core;static melee::Cfg mcfg;
// Neither scripted lesson is eligible for the ordinary adult pose handoff.
static float tipVel[3]{};static bool tipVelOk=false,twoHands=false;
static const melee::Edge* edge=nullptr;
template<class... Args>static bool stageBlade(const melee::Cfg& rules,Args...){
    if(game::generation() || fp::rigKind.load()==634)check(!rules.rigidArc,"lessons never stage an adult query");
    return false;
}
static void shieldNote(int,int){}
static void reachNote(int,const float*,const float*,const melee::Target&,const melee::Target*){}   // 23 Nov: the telegraph's reach measure (onSwing; not part of this check)
static bool shieldCapsule(int,const float*,const melee::Target&,melee::Target&){return false;}   // 23 Nov: the guarding enemy's shield shape needs a live enemy skeleton
static bool dodgeTouchDrop(u8*,u64){return false;}   // 23 Nov: the dodged attacker's no-touch time is exercised by flank_rule_test
static bool dodgeFlankOpen(u8*,u64){return false;}   // 22 Nov: the dodge-then-flank rule is exercised by flank_rule_test
static void unhitTake(melee::Core&,u64){}   // 22 Nov: swallowed contacts given back to the blade test are exercised by melee_unhit_test
static float parryHiltCm=30,parryTipCm=12,bladeCutCm=72,hitTipExtCm=35,ppReachCm=30,secPeak=0;
static std::atomic<u8*>ppAtt{nullptr};static std::atomic<u64>ppAt{0};static int ppOpenMs=1500;
static bool nativePerfect=false;
static bool perfectGuardAllowed(u8 *en,u64){return en && en==ppAtt.load() && nativePerfect;}
static u64 bladeHistAt=0;static u64 qpcMs(){return now;}
static bool rdF3(u8*,float*out){out[0]=out[1]=out[2]=0;return true;}
struct History {melee::V3 guard,tip;unsigned n=0;void push(melee::V3 g,melee::V3 t,u64,melee::V3){guard=g;tip=t;++n;}}bladeHist;
static float assistGuard[3],assistTip[3];static unsigned assistCalls=0;
static void assist(const float*g,const float*t){std::memcpy(assistGuard,g,12);std::memcpy(assistTip,t,12);++assistCalls;}
static void guardAssistStep(const float*g,const float*t){assist(g,t);}
static void parryAssistStep(const float*g,const float*t){assist(g,t);}
static void outcomeZoneStep(const float*g,const float*t){assist(g,t);}
static float g_bA[3],g_bB[3];static u64 g_bAt=0;
static int pcMode=3;static u8*reg[1]={(u8*)0xbeef};
static constexpr int NR=1;static u32 regGen[1]={23};
static std::atomic<u32> g_renderEpoch{1},trainingGuardGeneration{1};
static float physicalSpeed=5;static bool motionValid=true;
static bool xtMotion(u64,float,float&net,float&path,float&avg){net=path=1;avg=physicalSpeed;return motionValid;}
static int clsOf(u8*){return 14;}
static melee::V3 enemyA{-10,300,100},enemyB{10,300,100};
static bool enemyBlade(u8*,melee::V3&a,melee::V3&b){a=enemyA;b=enemyB;return true;}
static float clashCm=10,clashAng=0,clashSpd=0,clashParrySpd=3,pcEnhCrossDeg=20;
static float defenseCrossDeg=20;
static training_defense::Intercept trainingIntercept{};
static int trainingInterceptLock=0;
// The targeting lesson has no incoming actor. Use the real attack
// history and its lock scope even in this single-threaded fixture.
static combat_contact::AttackBook observedAttacks;
struct AttackBookGuard {};
static bool adultBladeDefense(u8* a,bool=false){return pcMode==3 && fp::rigKind.load()==655 && clsOf(a)==14;}
namespace gtr {static u64 attackOccurrence(u8*){return 0;}}
namespace gtr::oz {static float minSpeed=2.f;}
namespace gtr::icpt {static struct {bool moving=false;u64 moveStart=0;} trk;static int leadMs=245;}
static u8*clashAtt=nullptr;static u64 clashAt=0,clashSwing=0;static unsigned nClashes=0;static int clashMs=700;
// The reach fixture starts with no previous hit on its target.
static bool weaponCrossedAfterHit(int){return false;}
namespace vrin {static bool manualThird(){return false;}static void pulse(int,float,int,bool=false){}}
static std::atomic<u64> physicalStroke{0};
namespace trainingNative {static training_stroke::Pass physicalIntent;}
// No incoming enemy attack is staged in this adult targeting lesson.
namespace gtr { static u64 incoming=0;static int phase(u8*,u64* =nullptr,float* =nullptr,u64* =nullptr,u64* start=nullptr){
    if(start)*start=incoming;return incoming?2:0;} }
namespace gtr::r6 { static bool guardedWeaponPass(int,u64){return false;} }
static float hitHandMin=1.2f;static unsigned nHandDrops=0;
''' + cross_pulse + prefix + r'''
namespace wounded_contact {
static unsigned scans=0;
static melee::V3 captured{};
static void scan(u64,melee::V3,melee::V3,melee::V3 tip,bool,const melee::Cfg& rules,const melee::Edge *edge){
    check(rules.rigidArc && !edge && !game::generation() && fp::rigKind.load()!=634,
          "only an unstaged adult contact can take the fallback path");
    captured=tip;++scans;
}
}
static int sampleBlade(const float*guardW,const float*tipW,int strikeKind,bool woodenDefenseOnly,melee::V3 &delivered){
    const unsigned scansBefore=wounded_contact::scans;
    const bool woodenLesson=fp::rigKind.load()==634;
    const bool heavy=strikeKind!=0;const u64 targetingLesson=game::generation();
    melee::Target tg[1];tg[0].id=1;tg[0].a=melee::v3(0,300,25);tg[0].b=melee::v3(0,300,170);tg[0].r=26;
    int idx[1]={0},nt=1,owner=-1;int *guardOwner=&owner;float guardLeadMs=60;melee::V3 sv;float hp3[3]{};
''' + geometry + r'''
    check(wounded_contact::scans==scansBefore+unsigned(contactRules.rigidArc),"one physical fallback check per eligible sample");
    if(wounded_contact::scans!=scansBefore)
        check(!std::memcmp(&wounded_contact::captured,&tip,sizeof tip),
              "fallback follows the ordinary adult contact segment before lesson extension");
    if(targetingLesson || heavy || woodenLesson || g_mythStandoff.load() || g_flatRender.load())
        check(!tg[0].awaitMotion,"follow-up timing cannot enter scripted or charged samples");
    if(targetingLesson || heavy || woodenLesson || g_mythStandoff.load() || g_flatRender.load() || !intent.n)
        check(!contactRules.measuredPass,"extra travel cannot enter training, scripted or untracked samples");
    check(core.hn>0&&close(core.ht[core.hn-1].x,contactTip.x)&&close(core.ht[core.hn-1].y,contactTip.y),"actual core.step consumes offensive tip");
    delivered=contactTip;return 1;
}
static melee::V3 offense(const float*guardW,const float*tipW,int strikeKind=0){
    melee::V3 result;check(sampleBlade(guardW,tipW,strikeKind,false,result)==1,"offensive sample reaches melee core");return result;
}
static bool contactSpeed(float candidate,float physical,float &result){
    const bool recovered=false,woodenThrust=false;const u64 chargedMotion=0;
    const u64 targetingLesson=game::generation();physicalSpeed=physical;
    melee::Hit h[1];h[0].speed=candidate;float guardW[3]{};int j=0;
    for(int k=0;k<1;++k){
        // This fixture samples scripted lessons, which cannot opt into adult motion retries.
        const auto rejectSlow=[&](){core.rejectStroke(h[k].target,h[k].stroke,now);};
''' + cap + r'''
        result=h[k].speed;return true;
    }
    return false;
}
static float guard[3]={0,0,100},tip[3]={0,100,100};
static int admit(int kind=0){float pos[3],speed;return admission(guard,tip,false,kind,pos,&speed);}
static void freshStroke(){
    intent.n=2;intent.swings=1;g_lastSwingAt=now;
    physicalPass.id=intent.motionAt=intent.swingBeganAt=now-48;physicalPass.recognizedPass=true;
    intent.lastNow=now;intent.lastSpeed=4.f;
}
int main(){
    resetRuntime();hitOn=strikeOk=true;intent.n=intent.swings=0;g_lastSwingAt=0;
    core.hn=7;check(admit()==1&&core.hn==7,"ordinary adult light retains existing admission");
    const unsigned assist0=assistCalls;
    auto ordinary=offense(guard,tip);check(close(ordinary.y,135),"ordinary adult tip keeps only existing extension");
    check(wounded_contact::scans==1 && close(wounded_contact::captured.y,135),"crawler fallback uses existing adult reach");
    check(assistCalls==assist0,"offense never invokes physical assists again");
    check(close(bladeHist.guard.y,-30)&&close(bladeHist.tip.y,112),"physical parry history uses original whole sword");
    check(!std::memcmp(assistGuard,guard,12)&&!std::memcmp(assistTip,tip,12),"all parry assists receive original geometry");
    // Exact native creation and fresh frozen publication, not task presence alone.
    ppAtt=reg[0];ppAt=now;
    check(close(offense(guard,tip).y,135),"an unconfirmed parry cannot grant reach");
    nativePerfect=true;
    check(close(offense(guard,tip).y,165),"native perfect keeps the counter extension");
    nativePerfect=false;ppAtt=nullptr;ppAt=0;
    head=(uintptr_t)&a;game::tick();check(!game::generation(),"retrospective frozen node cannot arm extra reach");
    check(close(offense(guard,tip).y,135),"unowned frozen clock keeps ordinary reach");
    resetRuntime();const auto generation=createLesson();freshStroke();core.hn=7;
    check(admit()==1&&core.hn==0,"entry clears prior physical-length sweep history");
    core.hn=7;check(admit()==1&&core.hn==7,"same generation does not reset each frame");
    core.reset();auto extended=offense(guard,tip);
    check(close(extended.y,828)&&close(extended.x,0)&&close(extended.z,100),"800cm offensive segment along actual direction (22 Nov)");
    check(close(g_bA[1],28)&&close(g_bB[1],135),"hybrid parry cache remains normal-length");
    check(!clashAtt&&nClashes==0,"enhanced physical cannot clash with distant weapon via offensive reach");
    pcMode=0;now+=20;game::tick();freshStroke();check(admit()==1,"second recognized stroke accepted");
    offense(guard,tip);check(!clashAtt&&nClashes==0,"legacy weapon-contact sweep also keeps physical length");
    check(close(bladeHist.tip.y,112)&&!std::memcmp(assistTip,tip,12),"extra reach never enters parry history/assist geometry");
    // Geometry alone must never manufacture an attack from animation/IK motion.
    for(int missing=0;missing<5;++missing){freshStroke();
        if(missing==0)intent.n=1;if(missing==1)intent.swings=0;if(missing==2)g_lastSwingAt=0;
        if(missing==3)g_lastSwingAt=now+1;if(missing==4)g_lastSwingAt=now-401;
        // 22 Nov: in the lesson the blade's own path is kept for the stroke about to be recognised (one fresh sample here: the
        // stale history is dropped as a hitch); no target is looked at or remembered and offense is still refused.
        core.hn=7;core.nt=3;check(admit()==0&&core.hn==1&&core.nt==0,"missing/stale/future real stroke refuses offense and keeps only the blade's path");
    }
    freshStroke();float value=0;check(contactSpeed(30,5,value)&&close(value,5),"extended geometric speed capped to physical motion");
    check(contactSpeed(3,5,value)&&close(value,3),"cap never increases a slower real contact");
    check(!contactSpeed(30,-1,value),"unknown physical speed refuses lesson hit");
    check(!contactSpeed(30,std::numeric_limits<float>::quiet_NaN(),value),"nonfinite physical speed refuses lesson hit");
    check(!contactSpeed(30,.5f,value),"slow hand still fails original minimum");
    motionValid=false;check(!contactSpeed(30,5,value),"failed raw-motion read refuses lesson hit");motionValid=true;
    // Unlink and replaced generation invalidate old extended sweep samples.
    game::unlink(manager,(uintptr_t)&a);core.hn=7;
    check(admit()==1&&core.hn==0&&!game::generation(),"exit resets extended sweep history");
    check(close(offense(guard,tip).y,135),"exit immediately restores ordinary reach");
    check(contactSpeed(30,5,value)&&close(value,30),"ordinary adult speed policy is unchanged");
    resetRuntime();createLesson();freshStroke();admit();core.hn=7;
    ++game::serial;game::tick();check(game::generation()!=generation,"new published generation");
    check(admit()==1&&core.hn==0,"replacement generation clears history");
    // Lifetime/pose/scene/rig invalidity cannot preserve lesson reach.
    void(*deny[])()={[](){now+=101;},[](){fp::rigKind=634;},[](){++fp::rigEpoch;},[](){g_playFlat=true;},
        [](){ui::pausedTick=1;},[](){ui::loadingTick=1;},[](){vrin::cinematic=true;},[](){hostLive=false;},[](){shared.poseValid=0;}};
    for(auto block:deny){resetRuntime();createLesson();freshStroke();admit();block();
        check(!game::generation(),"exact ownership/freshness gate rejects context");
        core.reset();check(close(offense(guard,tip).y,135),"rejected context never extends geometry");
    }
    resetRuntime();intent.n=intent.swings=0;fp::rigKind=634;check(admit()==0,"child real-stroke gate retained");
    pcMode=3;physicalSpeed=0;clashAtt=nullptr;now+=30;gtr::incoming=now-60;unsigned contactsBefore=nClashes;
    melee::V3 untouched{9,8,7};
    auto defendOnly=[&]{
        check(admit()==2,"defense still samples a pose rejected as an offensive stroke");
        check(sampleBlade(guard,tip,0,true,untouched)==0&&untouched.y==8,"defensive weapon crossing cannot enter offensive delivery");
    };
    // Neither pair overlaps at either endpoint. Shimura's sword passes
    // through Jin's stationary guard during this one game tick.
    enemyA={-20,70,70};enemyB={20,70,70};defendOnly();
    check(nClashes==contactsBefore,"separated blades stay separated");
    now+=14;enemyA.z=enemyB.z=130;defendOnly();
    check(clashAtt==reg[0]&&nClashes==contactsBefore+1&&clashAng>89&&clashSpd==0,"fresh incoming sweep sees the held guard without promoting it to a parry");
    now+=14;defendOnly();check(nClashes==contactsBefore+1,"same defended swing gives one clash");
    for(int gap=0;gap<4;++gap){
        now+=150;clashAtt=nullptr;enemyA.z=enemyB.z=70;defendOnly();
        if(gap==0)++fp::rigEpoch;if(gap==1)++gtr::incoming;if(gap==2)++regGen[0];if(gap==3)++trainingGuardGeneration;
        now+=14;enemyA.z=enemyB.z=130;defendOnly();check(!clashAtt,"new rig, incoming blow, actor slot or tracking epoch cannot sweep old poses");
    }
    hitOn=false;now+=14;defendOnly();hitOn=true;
    physicalSpeed=4;clashAtt=nullptr;now+=150;++gtr::incoming;
    guard[2]=tip[2]=65;enemyA.z=enemyB.z=95;defendOnly();
    now+=14;guard[2]=tip[2]=125;enemyA.z=enemyB.z=155;defendOnly();
    check(!clashAtt,"two blades moving together remain separated even when they visit the same places at different times");
    now+=150;guard[2]=tip[2]=65;enemyA.z=enemyB.z=125;defendOnly();
    gtr::icpt::trk={true,now-30};
    now+=14;guard[2]=tip[2]=125;enemyA.z=enemyB.z=65;defendOnly();
    check(clashAtt==reg[0]&&clashAng>89&&clashSpd==4,"real moving transverse defense reaches the native parry rules without an offensive input");
    auto witness=[&](u64 move,u64 occurrence,u64 clock){return trainingIntercept.atFor((uintptr_t)reg[0],occurrence,
        fp::rigEpoch.load(),g_renderEpoch.load(),trainingGuardGeneration.load(),move,clock,400);};
    const u64 hit=witness(gtr::icpt::trk.moveStart,gtr::incoming,now);
    check(hit&&hit<now&&hit>=now-14,"qualified crossing keeps its measured instant between both render samples");
    check(witness(0,gtr::incoming,now+50)==hit,"native query after deceleration keeps the original interception");
    check(!witness(now+1,gtr::incoming,now+50)&&!witness(0,gtr::incoming+1,now+50)&&!witness(0,gtr::incoming,hit+400),"new movement, opponent attack or expired contact cannot borrow a parry");
    guard[2]=tip[2]=100;
    fp::rigKind=655;check(admit(2)==0,"adult thrust real-stroke gate retained");
    puts("PASS actual vrBlade integration: exact native lesson generation, physical parry geometry, real stroke admission, physical speed cap, entry/exit/replacement sweep reset; ordinary adult and child gates preserved");
}
'''
a.output.mkdir(parents=True, exist_ok=True)
src, exe = a.output/'actual.cpp', a.output/'actual.exe'
src.write_text(cpp)
compiler = a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
subprocess.run([str(compiler), '-std=c++17', '-O2', '-static', '-I', str(root/'mod/src'), str(src), '-o', str(exe)], check=True)
result = subprocess.run([str(exe)], capture_output=True, text=True)
(a.output/'result.txt').write_text(result.stdout+result.stderr)
print(result.stdout+result.stderr, end='')
raise SystemExit(result.returncode)

"""Replay the production adult Contact -> Outcomes -> vrWant path and native receipts offline."""
import argparse
import os
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--compiler", type=Path, required=True, help="llvm-mingw bin folder or clang++.exe")
parser.add_argument("--source", type=Path, default=root / "mod/src/gotvr.cpp")
parser.add_argument("--out", type=Path, default=root / "build/tests/adult-defense")
parser.add_argument("--parry-only", action="store_true", help="replay sampled parry movements in the same harness")
args = parser.parse_args()
src = args.source.resolve()
s = src.read_text(encoding="utf-8")
out = args.out.resolve()
out.mkdir(parents=True, exist_ok=True)


def section(start, stop="\n"):
    """Extract complete source regions. Missing anchors should fail the build."""
    i = s.index(start)
    j = s.index(stop, i + len(start))
    line = s.count("\n", 0, i) + 1
    return f'\n#line {line} "gotvr.cpp"\n{s[i:j]}\n'


# Mock only engine services, time, memory-backed input and unrelated callbacks.
# The native query, accepted proposal, native receipt and repeated query are
# four separate events in this test. A proposal never synthesizes a receipt.
mounted = 'shield_gadget::PoleLine' in s
cpp = r'''
#include "combat_style.h"
#ifdef TEST_MOUNTED_POLE
#include "shield_gadget.h"
#endif
#include "training_defense.h"
#include "combat_contact_identity.h"
#include "guard.h"
#include "attack.h"
#include "blade_contact_pose.h"
#include "defense_recoil.h"
#ifdef TEST_ADULT_STEEL
#include "adult_intercept.h"
#include "guard_leg_view.h"
#endif
#ifdef TEST_ADULT_PARRY
#include "adult_parry.h"
#endif
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
using u8=unsigned char;
using u32=uint32_t;
using u64=uint64_t;
using SRWLOCK=int;
#define SRWLOCK_INIT 0
static void AcquireSRWLockExclusive(int*){}
static void ReleaseSRWLockExclusive(int*){}
static void AcquireSRWLockShared(int*){}
static void ReleaseSRWLockShared(int*){}
static u64 uptime=90000;
static u64 GetTickCount64(){return uptime;}
static int qpcOffset=-25000;
static u64 qpcMs(){return uptime+qpcOffset;}
static void logf(const char*,...){}
static bool readable(const void *p,size_t){return p!=nullptr;}

// The targets in this replay are melee duelists. The ranged role
// table and its guard paths run against a full actor in training_request_test.
static bool archerRole(const u8*){return false;}
#include "guard_focus.h"
static guard_focus::Read guardTarget=guard_focus::Read::Unknown;
static guard_focus::Read outgoingGuardFocus(u8*){return guardTarget;}
static bool g_playFlat=false, scriptedClash=false;
static bool activityBody(){return scriptedClash;}
static std::atomic<int> g_mythStandoff{0};
static std::atomic<u64> g_lastSwingAt{0}, g_lastSwingBeganTick{0}, g_simTicks{0};
static std::atomic<u64> physicalStroke{};
static std::atomic<u32> g_renderEpoch{7}, g_consumedLocalOrigin{1};
static std::atomic<float> g_flatParkCm{-1.f};
static struct {float unitsPerM=100.f;} g_cfg;
static float g_nativeUnitsPerM=100;
static std::atomic<int> g_freezeNow{0}, g_zPhase{0}, g_flatRender{0}, g_vrKatanaDrawn{1};
static struct {int theaterRecenter=0;} ctx,*S=&ctx;
static defense_recoil::Confirmations g_defenseConfirmations;
alignas(8) static u8 hero[0x1980]{}, enemies[2][0x9d0]{}, ai[2][0x578]{}, comps[2][0x658]{};
static float positions[2][3]={{200,0,0},{200,100,0}};
static float heroAt[3]={0,0,0};
static int slot(u8* e){return e==enemies[1];}
namespace fp {
static std::atomic<int> rigKind{655};
static std::atomic<u64> rigEpoch{1};
static u8* heroPtr(){return hero;}
static u8* node=hero;
static int nJ=655;
#ifdef TEST_MOUNTED_POLE
static constexpr int JOINT_CAP=1024;
static u8* modelOf(u8 *p){return p;}
struct Arm {int hand=561,el=553;};
static Arm armsD[2]{};
#endif
static avatar_rig::Owner rigOwner(const u8 *p,int count){return {(uintptr_t)p,rigEpoch.load(),count};}
static int classId(u8* actor){return actor==hero?15:14;}
static void heightDefended(int){}
}
namespace vrin {
static std::atomic<bool> headYawOk{true};
static std::atomic<float> headYawNow{0};
static std::atomic<u64> turnSeq{1};
static std::atomic<u64> turnAt{0};
static struct {int turnSmooth=0;} cfg;
static bool third=false;
static bool manualThird(){return third;}
}
namespace hapx {enum {BLOCK,PARRY}; static void play(int,float){}}
namespace hscan {static bool qWas=false;}
namespace cbt {
constexpr int NR=2;
static u8* reg[NR]={enemies[0],enemies[1]};
static u32 regGen[NR]={1,1};static u64 regBornAt[NR]{};
static int regIdx(const u8 *e){return e==reg[0]?0:e==reg[1]?1:-1;}
static int clsOf(u8 *e){return e?fp::classId(e):-1;}
static bool alive(u8 *e){return !!e;}
static bool hostile(int){return true;}
static bool rdF3(u8 *e,float *p){
    if(e==hero)std::memcpy(p,heroAt,3*sizeof(float));
    else std::memcpy(p,positions[slot(e)],3*sizeof(float));
    return true;
}
static const char *enemyLabel(u8*){return "fixture";}
static bool weaponKnown=true;
static melee::V3 from{112,0,123},to{20,0,123};
static bool rolePending=false;
static int extraRole=0;
static impact_guard::Feet testLegs;
static impact_guard::Feet readGuardFeet(u8 *en,melee::V3,float){return en==reg[0]?testLegs:impact_guard::Feet{};}
'''
if mounted:
    cpp += r'''
namespace mounted {
static bool active=false;
static std::atomic<u32> t_tick{1};
static u32 GetCurrentThreadId(){return 1;}
static bool safeCopy(void* dst,const void* src,size_t bytes){
    std::memcpy(dst,src,bytes);return true;
}
namespace katana_gadget {static constexpr uintptr_t gadgetVtableRva=0x11f6c90;}
static constexpr uintptr_t g_base=0x140000000;
namespace part_view {static uintptr_t effectiveDefinition(const death_fx::Memory&,uintptr_t){return 0;}}
struct Log {void note(uintptr_t,int,float){}};static Log enemyLog[2];
struct Recoil {void observe(uintptr_t,u64,u64,melee::V3,melee::V3){}};static Recoil g_recoilEnemy;
'''
    cpp += section("static float enemyBladeCm = ")
    cpp += section("static u64 ebWhy[6]", "// 0.19.51 (v60 WEAPON/total:")
    cpp += section("static int enemyGripRole(u8 *en,bool knownOnly,", '#include "adult_intercept_game.inc"')
    cpp += section("struct GripSnapshot {", "static void readHeldShield(")
    cpp += "} // mounted\n"
cpp += r'''
static int enemyGripRole(u8* e,bool known){
#ifdef TEST_MOUNTED_POLE
    if(mounted::active)return mounted::enemyGripRole(e,known);
#endif
    return extraRole;
}
static bool enemyBlade(u8 *e,melee::V3 &a,melee::V3 &b,bool known=false,int* pending=nullptr,const void *owner=nullptr,u64 attack=0,melee::V3 *pair=nullptr,uintptr_t *second=nullptr,bool impact=false){
#ifdef TEST_MOUNTED_POLE
    if(mounted::active)return mounted::enemyBlade(e,a,b,known,pending,owner,attack,pair,second,impact);
#endif
    if(pending)*pending=rolePending?-1:extraRole;
    a=from;b=to;return weaponKnown && e==reg[0];
}
namespace trainingNative {
static struct {bool training=false;} lesson;
static auto context(){return lesson;}
static u64 outgoingTouchAt(u8*,u64,int){return 0;}
}
static u64 nParry[3]{};
static bool g_guardRes=false;
static std::atomic<u32> trainingGuardGeneration{1};
static std::atomic<u8*> parriedAtt{nullptr};
static std::atomic<u64> parriedAt{0},g_parriedFirst{0};
'''
cpp += section("static parry::Cfg pcfg;")
cpp += section("static int parryEngine = ")
cpp += section("static float parryHiltCm = ")
cpp += section("static int guardPoseGraceMs = ")
cpp += section("static float clashAng = ", "static int guardPoseGraceMs")
cpp += section("static std::atomic<u8 *> fbEn{")
cpp += section("static gdg::ParOpen g_parOpen;", "static int g_parOpenMs")
cpp += section("static int g_parOpenMs")
cpp += section("static float g_touchHand = ")
cpp += section("static u8 *clashAtt = ")
cpp += section("static u64 defTail = ")
cpp += section("static u8 *ctAtt = ")
cpp += section("static int g_parryImpact = ")
cpp += section("static std::atomic<u8 *> ppAtt{")
cpp += section("static std::atomic<u64> ppFirst{")
cpp += section("static bool parryTurns(const u8 *att, u64 t, const u8 *pp, u64 ppT) {")
cpp += "namespace gtr {static void comboEndByParry(u8*,u64=0);}\n"
cpp += section("struct DefStream {", "static u64 lastNativeParry(")
cpp += section("struct AttackProof {", "static bool perfectFollowThrough(")
cpp += section("static bool confirmedPerfect(u8 *en,u64 now) {", "// 30 Nov 13:57 (combat_policy::impactOwner)")
cpp += section("static std::atomic<u8 *> g_defFirstAtt{")
cpp += section("static u8 *defAtt = nullptr;")
cpp += section("namespace grd {", "static bool flashFor(")
cpp += "static void flash(int){}\n"
cpp += section("static bool lessonGuard();", "static bool parryTry(u8 *rec) {")
cpp += r'''
namespace gtr {
static bool on=false;
static void observeAdultAttackComponent(u8*,u8*){}
static void noteContactWindup(u8*){}
static bool learnMeleeDef(u64){return false;}
static u64 defKey(u64){return 0;}
static std::atomic<int> nMeleeDef{0};
static int enemyGuardNow(u8*){return 0;}
static const char *guardTxt(int){return "";}
namespace gres {static void contact(u8*,u64,u8*,u64,u8*,u8*,int,u8*,u8*,const char*){}}
namespace r6 {
static bool enemySidestep(u8*,const float*){std::abort();}
static void jinContact(u8*,u64,int){}
}
namespace glint {static const char *mark(u8*,u64){return "";}}
'''
cpp += section("struct Ph { u8 *own;")
cpp += section("static int phase(u8 *own, u64 *sinceStart = ", "static bool comboOf(")
cpp += section("static u64 strikeStart(u8 *own) {", "static void noteContactWindup(")
cpp += section("typedef void (*FnOutc)", "// 0.19.89 GAME GUARD")
cpp += section("static std::atomic<u64> sigBlockUntil{", "static void classify(u8 *o, u8 *own) {")
cpp += r'''
} // gtr
#ifdef TEST_ADULT_STEEL
#include "adult_intercept_game.inc"
#endif
#ifdef TEST_ADULT_PARRY
static adult_parry::Motion readAdultParryMotion();
#endif
namespace gtr {
'''
cpp += section("namespace oz { static std::atomic<u64> heldAt", "namespace gres {")
cpp += section("static int defenseCandidates(", "// the game's own parry route, for comparison")

cpp += r'''
} // gtr
#ifdef TEST_ADULT_PARRY
#include "adult_parry_game.inc"
#endif
'''
cpp += section("struct XTip { float p[3];")
cpp += "static bool xtCurrent(){return true;}\n"
cpp += section("static bool xtHandDir(", "// 0.22.145 parry_contact_mode")
cpp += section("static int gaOn = ")
cpp += section("static void outcomeZoneStep(", "// the VR blade (game thread, swd::frame)")
cpp += r'''
} // cbt
using namespace cbt;
using namespace cbt::gtr;
static int errors, checks, queries;
static void check(bool ok,const char *what){
    ++checks;
    if(!ok){++errors;std::fprintf(stderr,"FAIL at %llu ms: %s\n",(unsigned long long)uptime,what);}
}

struct Native {
    int eligibility=0, choice=-1, primary=0, alternate=0, callbacks=0;
    bool unblockable=false, unparryable=false;
    u32 support=(1u<<9)|(1u<<10)|(1u<<11);
} native;
static void install(){
    pAtkL=[](u8*,u64,int code){return (native.support & (1u<<code))!=0;};
    pGEval=[](u8*,u64,u8*){return native.eligibility;};
    pAtkQ=[](u8*,u64,TagL *list){
        const u64 tag=list->p[0];
        return (tag==0xc1e15444821be6a5ull && native.unblockable) ||
               (tag==0xe17e19a0f0094653ull && native.unparryable);
    };
    pLGrow=[](u8*,u64){std::abort();};
    outcOk=true;
    oOutc=[](u8*,u64,u8*,u8*,u8*,u8*,u8 *list){
        // Two real native candidates follow any injected defenses.
        auto *codes=*(int**)list;
        codes[0]=4;codes[1]=0;
        *(int*)(list+8)=2;
        ++native.callbacks;
    };
    oContact=[](u8 *comp,u64 key,u8*,u64,u8 *res){
        alignas(8) u8 list[0x18]{};
        int codes[8]{},*data=codes;
        std::memcpy(list,&data,sizeof data);
        *(int*)(list+0x14)=8;
        u8 *att=*(u8**)(comp+0x28);
#ifdef TEST_MOUNTED_POLE
        // An item component owns its definition. The native call also
        // supplies the attacking character as a distinct argument.
        if(mounted::active)att=enemies[0];
#endif
        hOutc(comp,key,att,hero,hero,nullptr,list);
        const int n=*(int*)(list+8);
        check(n>=2 && n<=5 && codes[n-2]==4 && codes[n-1]==0,"native candidate order");
        native.primary=n>2 ? codes[0] : 0;
        native.alternate=n>3 ? codes[1] : 0;
        *(int*)(res+0x28)=native.choice<0 ? codes[0] : native.choice;
    };
    for(int i=0;i<NR;++i){
        auto *actor=enemies[i], *component=comps[i], *ctx=ai[i];
        std::memcpy(actor+0x9c8,&ctx,8);
        std::memcpy(ctx+0x570,&component,8);
        std::memcpy(component+0x28,&actor,8);
    }
}
static void begin(int i=0,int stage=2){
    auto &p=ph[i];
    p={}; p.own=reg[i]; p.occurrence=++phOccurrence;
    p.start=p.blowStart=p.at=uptime; p.st=stage;
    if(stage==2)p.strikeAt=uptime;
    *(u32*)(comps[i]+0x650)=u32(p.occurrence);
    startAttackWindup(reg[i],uptime);
}
static void reset(int stage=2){
    uptime+=5000; ++fp::rigEpoch; ++g_renderEpoch;
    fp::rigKind=655; g_playFlat=false; g_mythStandoff=0; scriptedClash=false;
    g_vrKatanaDrawn=1; g_flatRender=0; g_zPhase=0; g_freezeNow=0; ctx.theaterRecenter=0;
    vrin::headYawNow=0; vrin::third=false;
    parryEngine=5; parryOn=1; pcMode=3; vrParryCode=0;
    pcfg.tolCm=40; pcEnhCrossDeg=defenseCrossDeg=20;
    oz::minSpeed=3; oz::minNetCm=20; oz::parryMs=200; oz::perfectMs=57;
    oz::motionAt=0; oz::motionStart=0; oz::heldAt=0; oz::zoneUntil=0;
    icpt::trk={}; icpt::on=1; xtN=xtW=0; xtAt=0; gaReachCm=110;
    weaponKnown=true; from={112,0,123}; to={20,0,123};
    clashAtt=nullptr; clashAt=0; clashSpd=0; clashAng=90;
    bladeHist={}; bladeHistAt=0; g_bAt=0;
    for(auto &l:latch)l={};
    for(auto &r:ctTab)r={};
    for(auto &p:ph)p={};
    for(auto &a:ak)a={};
    for(auto &turn:nativeTurns)turn={};
    observedAttacks={}; g_defStream={}; g_parOpen={}; g_parOpenOld={};
    ppAtt=nullptr; ppAt=0; ppFirst=0; ctAtt=nullptr; ctAt=0;
    g_lastSwingAt=0; g_lastSwingBeganTick=0;
    grd::n=0; grd::armed=false; grd::brkAt=grd::brkAtk=0; grd::lastAt=0;
    sigBlockUntil=0; sigParryUntil=0; native={};
    begin(0,stage);
}
static void frame(float height=123,float side=0,bool axial=false){
    uptime+=16;
    const u64 tick=++g_simTicks;
    const blade_contact::Stamp stamp{{(uintptr_t)hero,fp::rigEpoch.load(),655},tick,tick,
        int64_t(uptime+7000)*1000000,g_renderEpoch.load(),g_consumedLocalOrigin.load(),0};
    const float datum[]={48,side+(axial?0.f:-38.f),height};
    const float back[]={axial?-1.f:0.f,axial?0.f:-1.f,0};
    for(int k=0;k<3;++k){g_bA[k]=datum[k]; g_bB[k]=datum[k]-76*back[k];}
    g_bAt=uptime; bladeHistAt=qpcMs();
    bladeHist.push({g_bA[0],g_bA[1],g_bA[2]},{g_bB[0],g_bB[1],g_bB[2]},bladeHistAt);
#ifdef TEST_ADULT_STEEL
    const auto guardChain=publishAdultBlade(stamp,datum,back,0);
#endif
#ifdef TEST_ADULT_PARRY
    publishAdultParryMotion(stamp,{g_bA[0],g_bA[1],height-160},{g_bB[0],g_bB[1],height-160},guardChain);
#endif
    // The input ring uses meters. The contact and local hand history use cm.
    auto &sample=xt[xtW];
    for(int k=0;k<3;++k){sample.p[k]=g_bB[k]*.01f;sample.hp[k]=g_bA[k]*.01f;}
    sample.ms=xtAt=qpcMs();
    xtW=(xtW+1)%64;
    if(xtN<64)++xtN;
    outcomeZoneStep(g_bA,g_bB);
}
static int ask(int i=0,u64 key=7){
    alignas(8) u8 result[0x40]{};
    native.callbacks=0;
    hContact(comps[i],key,nullptr,0,result);
    check(native.callbacks==1,"one native query");
    ++queries;
    return native.primary;
}
static void expect(int code,const char *what,int i=0,u64 key=7){
    const int got=ask(i,key);
    if(got!=code)std::fprintf(stderr,"Expected %d, offered %d. ",code,got);
    check(got==code,what);
}
static AttackProof proof(int i=0,u64 key=7){
    return attackProof(reg[i],key,firstAttackQuery(reg[i],key,uptime),0);
}
static void commit(int outcome,int i=0){
    nativeDefenseEvidence(reg[i],outcome,uptime,"offline");
    const auto p=proof(i);
    check(p.impact==uptime && (p.plain!=0)==(outcome==10) && p.perfect==(outcome==11),
          "native receipt tracks the actual outcome");
}
static void ready(){for(int i=0;i<8;++i)frame();}
static void aside(){for(int i=0;i<8;++i)frame(123,130);}
static void intercept(){
    // Measured 4 m/s sweep. XR ns, QPC ms and uptime have different origins.
    frame(174.2f);
    expect(0,"blade initially above the chest line");
    for(int i=7;i>=0;--i)frame(123+6.4f*i);
}

static void guardCases(){
    reset(); ready();
    expect(9,"a transverse stationary blade in the path blocks");
    check(ctRec(reg[0]) && ctRec(reg[0])->outcome==9 && !proof().impact,
          "an accepted offer has no authority to confirm impact");
    frame(); expect(9,"the same live guard remains available");
    aside(); expect(0,"a withdrawn guard loses its unconfirmed block despite repeated contact");
    reset(); ready(); native.choice=4;
    expect(9,"a candidate is visible even if the game declines it");
    check(!ctRec(reg[0]) && !proof().impact,"declined candidate never enters the contact record");
    native.choice=-1; aside(); expect(0,"a declined guard cannot reappear from history");
    reset(); ready(); uptime+=175;
    expect(0,"no new tracked blade sample to renew a held crossing");
    reset(); ready(); ++g_renderEpoch;
    expect(0,"a render epoch change invalidates the old crossing");
    reset(); ready(); ++fp::rigEpoch;
    expect(0,"an avatar change invalidates the old crossing");
    reset(); ready(); ++g_consumedLocalOrigin;
    expect(0,"a LOCAL origin change invalidates the old crossing");
    reset(); ready(); ++ctx.theaterRecenter;
    expect(0,"a recenter invalidates the old crossing");
    reset(); ready(); ++vrin::turnSeq;
    expect(0,"a turn invalidates the old world crossing");
    reset(); ready(); ++g_simTicks;
    expect(9,"native query immediately before the next input still sees the held guard");
    ++g_simTicks;
    expect(0,"another tick without hand tracking cannot extend a block");
    reset(); ready(); g_zPhase=1;
    expect(0,"the other stereo view cannot establish a guard");
    reset(); ready(); g_freezeNow=1;
    expect(0,"a frozen eye cannot establish a guard");
    reset(); ready(); g_vrKatanaDrawn=0;
    expect(0,"a sheathed sword cannot lend a previous pose");
    reset(); weaponKnown=false; ready();
    expect(9,"a real transverse guard can still defend an unavailable weapon on the chest line");
    reset(); weaponKnown=false;
    for(int i=0;i<8;++i)frame(123,77);
    expect(0,"a held blade 39 cm beside the chest line gives no fallback");
    reset();
    for(int i=0;i<8;++i)frame(123,0,true);
    expect(0,"parallel blades along the line are a glance");
    reset(1); aside();
    // Side contact on an outstretched windup is far from the incoming path.
    from.y=to.y=130;
    clashAtt=reg[0]; clashAt=uptime;
    expect(0,"early lateral weapon contact cannot bank a block");
    ph[0].st=2; ph[0].strikeAt=uptime;
    for(int i=0;i<18;++i){frame(123,130); clashAt=uptime;}
    expect(0,"even persistent side contact outside the path must miss");
    reset(); ready(); grd::armed=true; grd::lastAt=uptime;
    expect(9,"Realism ignores a stale guard counter");
    frame();expect(9,"Realism still guards a repeated query");
    begin();frame();expect(9,"Realism guards the following attack",0,8);
}
// Two ordinary guards inside three seconds used to break the next guard.
// Exercise actual queries, repeated callbacks and both contact clocks.
static void guardStreakCases(){
    const int oldImpact=g_parryImpact, oldOn=grd::on, limit=grd::maxBlocks;
    const u64 window=grd::windowMs;
    const bool keep=combat_style::useClassic;
    for(bool old:{false,true})for(int timing:{0,1})for(int on:{0,1}){
        reset(); combat_style::useClassic=old; g_parryImpact=timing;
        grd::on=on; grd::maxBlocks=2; grd::windowMs=3000;
        for(int j=1;j<=6;++j){
            if(j>1)begin();
            ready();
            const u64 id=20+j;
            const bool broken=old && on && j%3==0;
            expect(broken?0:9,"ordinary block on six consecutive strikes",0,id);
            expect(broken?0:9,"a repeated callback gives the same defense",0,id);
            if(!broken){
                nativeDefenseEvidence(reg[0],9,uptime,"offline");
                grd::onBlock(reg[0],id,"fixture");
                grd::onBlock(reg[0],id,"repeat");
            }
            check(grd::n==(old && on?j%3:0),"only Classic counts distinct guarded attacks");
            check(grd::breakingAtt(reg[0],id)==broken,"only the spent Classic guard can deny the same attack");
            uptime+=245;
        }
    }
    g_parryImpact=oldImpact; grd::on=oldOn; grd::maxBlocks=limit; grd::windowMs=window;
    combat_style::useClassic=keep; reset();
}
static void modeCases(){
    reset(); ready(); native.eligibility=1;
    expect(0,"native blue attacks deny held block");
    native.eligibility=0;native.unblockable=true;
    expect(0,"blue attack tag denies held block even with a block reaction");
    native.unparryable=true;
    expect(0,"red attack denies all defense");
    native={};native.eligibility=-1;
    expect(0,"native rejection overrides reaction support");
    native={};native.support=0;
    expect(0,"missing reaction is not supplied by a previous classification");
    reset();ready();vrin::headYawNow=135;
    expect(0,"attacker behind the view");
    vrin::headYawNow=0;scriptedClash=true;
    expect(0,"scripted sword clash");
    scriptedClash=false;g_mythStandoff=1;
    expect(0,"standoff");
    g_mythStandoff=0;vrin::third=true;
    expect(0,"manual third person");
    vrin::third=false;parryOn=0;
    expect(0,"disabled parry engine");
    reset();ready();g_playFlat=true;
    expect(0,"flat mode ignores adult geometry");
    sigBlockUntil=uptime+50;expect(9,"original flat guard signal");
    sigParryUntil=uptime+50;sigParryCode=10;expect(10,"original flat parry signal");
    reset();fp::rigKind=634;ready();expect(9,"held training guard still uses the child route");
    check(ctRec(reg[0]) && ctRec(reg[0])->physicalClock,"training gets its own physical clock");
    for(int mode:{0,1,2}){
        reset();pcMode=mode;aside();
        clashAtt=reg[0];clashAt=uptime;
        expect(9,"alternate contact modes preserve their original clash rules");
    }
}
static void repeatedSweepCases(){
    for(bool old:{false,true}){
        combat_style::useClassic=old;
        reset();ready();
        combat_style::oscillationAt=qpcMs();
        expect(0,"no automatic block during repeated sweeps");
        reset();intercept();
        combat_style::oscillationAt=qpcMs();
        expect(0,"no parry or perfect parry during repeated sweeps");
        combat_style::oscillationAt=0;
        if(!old){
            reset();intercept();
            expect(11,"new intended intercept remains valid");
            frame();combat_style::oscillationAt=qpcMs();
            expect(0,"previous provisional parry cannot revive on a flail");
            combat_style::oscillationAt=0;
            reset();ready();
            expect(9,"new settled block remains valid");
            frame();combat_style::oscillationAt=qpcMs();
            expect(0,"no provisional block during flail");
            combat_style::oscillationAt=qpcMs()-76;
            expect(9,"stale denial expires");
        }
        combat_style::oscillationAt=0;
    }
    combat_style::useClassic=false;
}
static void parryCases(){
    reset(1);intercept();
    // The initial answer can be a parry, but never a receipt. Keep simulating
    // overlap as the player stops. The earlier speed and offer must both expire.
    ask();
    for(int i=0;i<20;++i){
        frame();clashAtt=reg[0];clashAt=uptime;clashSpd=4;ask();
    }
    ph[0].st=2;ph[0].strikeAt=uptime;
    frame();expect(9,"early movement then a stationary ready guard can only block");
    check(!proof().impact,"query repetition cannot commit a defense");
    aside();expect(0,"the early motion cannot follow a withdrawn blade");
    reset();intercept();
    expect(11,"a deliberate late intercept can perfect parry");
    check(native.alternate==10,"normal parry backs up a perfect candidate");
    check(!proof().impact && !confirmedPlainAt(reg[0],uptime),"a proposal cannot spend a native opening");
    frame();expect(11,"deceleration immediately after crossing preserves the accepted intercept");
    aside();expect(0,"an expired parry cannot revive when the current guard misses");
    reset();intercept();native.eligibility=1;
    expect(11,"a deliberate intercept still handles a blue attack");
    native.eligibility=-1;expect(0,"hostile native eligibility vetoes even an existing parry offer");
    reset();intercept();native.unblockable=true;native.unparryable=true;
    expect(0,"a deliberate intercept cannot defend a tagged red attack");
    reset();intercept();native.support&=~(1u<<11);
    expect(10,"ordinary reaction when perfect unsupported");
    check(!g_parOpen.en,"a proposed ordinary parry does not open the target");
    native.support|=1u<<11;
    frame();expect(10,"a repeated query cannot promote the same ordinary parry");
    reset();intercept();grd::armed=true;grd::lastAt=uptime;
    expect(11,"spent guard does not cancel a deliberate parry");
    reset();intercept();++g_renderEpoch;
    expect(0,"an intercept cannot be reused across render ownership");
    reset(); intercept(); expect(11,"parry before a discontinuity");
    frame(123,130);
    expect(0,"a 130 cm jump in one sample breaks provisional delivery");
    reset(); intercept(); expect(11,"parry before a turn");
    ++vrin::turnSeq; frame();
    expect(9,"post-turn stationary steel retains a guard without inheriting the old parry");
    for(bool known:{true,false}){
        reset(); weaponKnown=known;
        // At y=54..130 even the nearest visible point is outside the
        // configured 40 cm line tolerance. A virtual hilt cannot close that gap.
        for(int i=9;i>=0;--i){frame(123,92+6.4f*i);if(i)ask();}
        expect(0,"a lateral miss beyond the visible sword cannot parry");
    }
}
static void fallbackCases(){
    reset(); intercept(); native.support=1u<<9;
    expect(9,"block-only reaction and genuine crossed steel");
    reset(); intercept(); native.support=1u<<9; grd::armed=true; grd::lastAt=uptime;
    expect(9,"Realism may fall back to a block even with a stale counter");
    reset(); weaponKnown=false;
    for(int i=10;i>=0;--i){
        // Stop 12.6 cm above this chest line, inside the moving corridor
        // and outside the stricter stationary allowance.
        frame(135+6.4f*i);
        if(i)ask();
    }
    check(ask()>=10,"approaching a missing weapon on the attack line is parry eligible");
    native.support=1u<<9;
    expect(0,"a line-only approach is insufficient when the only native reaction is a block");
}
static void receiptCases(){
    for(int receipt:{9,10,11}){
        reset();intercept();expect(11,"perfect proposal before a native decision");
        const u64 first=firstAttackQuery(reg[0],7,uptime);
        check(!perfectGuardAllowed(reg[0],uptime) && perfectDamageMultiplier(reg[0],uptime)==1.f,
              "perfect proposal alone is no guard exemption or bonus damage");
        commit(receipt);
        check(perfectGuardAllowed(reg[0],uptime)==(receipt==11) &&
              perfectDamageMultiplier(reg[0],uptime)==(receipt==11 ? ppMult : 1.f),
              "only the matching perfect receipt grants its counter");
        check(confirmedPlainAt(reg[0],uptime)==(receipt==10?uptime:0),
              "a proposed perfect which settles ordinary uses the ordinary opening");
        aside();expect(receipt,"the same committed native result owns repeated queries");
        check(proof().impact && firstAttackQuery(reg[0],7,uptime)==first,"same attack identity retained");
        expect(0,"another enemy cannot borrow a receipt",1);
        begin();frame(123,130);
        expect(0,"a new occurrence of the same authored attack has no receipt or old answer");
        check(!proof().impact,"receipt expires on a new windup");
    }
    reset();ready();expect(9,"proposed block");commit(9);
    aside();expect(9,"a real block remains committed when the weapon moves away");
    vrin::headYawNow=160;expect(0,"latch view rule still rejects a turned-away attacker");
    reset();intercept();expect(11,"proposed parry");commit(10);
    aside();expect(0,"a different attack key cannot inherit a native parry",0,8);
    reset();intercept();expect(11,"proposed parry");commit(11);
    aside();uptime+=600;expect(0,"a broken query stream cannot keep a past receipt");
    // Simulate a missed wind-up callback. The same memory or authored key is
    // not sufficient to identify the live interaction in the next query.
    for(int change=0;change<3;++change){
        reset(); intercept(); expect(11,"initial answer before a new interaction"); commit(10);
        if(change==0)++regGen[0];
        if(change==1){++fp::rigEpoch;++g_renderEpoch;}
        if(change==2)++*(u32*)(comps[0]+0x650);
        ph[0]={};
        aside();
        expect(0,change==0?"enemy address reuse invalidates receipt":
                 change==1?"a prior avatar cannot lend a receipt":"new native instance cannot borrow a receipt");
    }
}
#ifdef TEST_ADULT_PARRY
#include "adult_parry_test.inc"
#ifdef TEST_MOUNTED_POLE
#include "adult_pole_test.inc"
#endif
#endif

static void competingCases(){
#ifdef TEST_ADULT_PARRY
    using namespace parry_replay;
    for(int hz:{20,24,30,36,40,45,48,60,72,80,90,100,120,144,240}){
        // Two targets at 34 and 7 degrees, a recent recognized swing,
        // and a current perpendicular crossing with the actual attacker.
        for(int age:{0,31,150,297,484,500})for(Path path:{Body,Down,Late}){
            Clip clip(hz,path,true,2,true);
            const int expected=path==Body?9:(path==Down?10:11);
            ph[0].strikeAt=uptime-125;
            vrin::headYawNow=34;g_lastSwingAt=uptime-age;
            expect(expected,"a current central crossing beats a bystander");
            check(!proof().impact,"a crossing alone cannot grant a counter");
            clip.sample(llround(1.e9/hz),false);
            expect(expected,"a second native query preserves block or parry grade");
            commit(expected);
            clip.sample(llround(2.e9/hz),false);
            expect(expected,"committed defense retains its grade");
            check(proof().impact!=0,"the native receipt is preserved");
        }
    }
    for(int mode=0;mode<14;++mode){
        reset(mode==0?0:mode==1?1:2);
        vrin::headYawNow=34;
        if(mode==2)weaponKnown=false;
        if(mode==3)from.z=to.z=129;
        if(mode==4)from.y=to.y=35;
        if(mode==5)vrin::headYawNow=46;
        if(mode==6)fp::rigKind=634;
        if(mode==7)native.eligibility=1;
        if(mode==8)native.unblockable=native.unparryable=true;
        if(mode==9)ph[0].strikeAt=uptime-401;
        if(mode==10)ph[0].strikeAt=0;
        if(mode==11)g_vrKatanaDrawn=0;
        for(int j=0;j<8;++j)frame(123,mode==4?35:0,mode==12);
        if(mode==13)++g_renderEpoch;
        g_lastSwingAt=uptime-20;
        expect(0,"other-apparent-target veto requires real central and eligible strike");
    }
    reset();ready();g_lastSwingAt=uptime;vrin::headYawNow=34;
    expect(9,"central guard with a bystander");
    from.y=to.y=80;
    for(int k=0;k<7;++k)frame();
    expect(0,"an earlier proposal cannot lend a new guard to empty air");
    reset();ready();g_lastSwingAt=uptime;vrin::headYawNow=34;
    expect(9,"central guard before new attack");
    begin(0,1);frame();
    expect(0,"another windup from the same actor cannot borrow the central guard");
#endif
}

'''

# The last fallback runs in HitProc, after the game has finished polling
# contact. Reuse the same attack book, clock, owner, view and blade history.
if 'static bool guardImpactTarget(' in s:
    cpp += r'''
#define TEST_ADULT_IMPACT
static float rdF(u8 *p){return *(const float*)p;}
static std::atomic<int> g_noGameDraw{0};
static std::atomic<u64> g_drawChordAt{0};
namespace fp {
static std::atomic<int> gameDrawn{1};
static std::atomic<u64> maskUntil{0};
}
namespace vrin {
enum {XB_RIGHT=1,OX_RSR=2,XB_LB=4};
static void requestChord(int){}
static int forcePressFresh(int,u32,int){return 0;}
static void forcePress(int,u32){}
}
namespace sfx {static void event(int,float){}}
namespace cbt {
static void regNote(u8*,bool,u64){}
static void chip(u8*,const char*){}
static u64 nParryMissed=0;
namespace gtr {
'''
    cpp += section("static std::atomic<u64> nComboLanded{", "static bool inCombo(u8 *own,")
    cpp += "} // gtr\n"
    cpp += section("static u8 *hitAtt = nullptr;")
    cpp += section("static u64 lastBlowAt = ")
    cpp += section("struct PPend {")
    cpp += "static PPend ppend;\n"
    cpp += section("static int hybKind = ")
    cpp += section("static u8 *staggerAt = ")
    cpp += section("static float enemyBladeCm = ")
    cpp += section("static bool parryTry(u8 *rec) {", "static bool strike(int i,")
    if 'static void guardedSignal(' in s:
        # Exercise the production replay branch and its actual noteHit fields.
        # Stub only the original game code between them and the HP restore.
        cpp += '\n#define TEST_SIGNAL_GUARD\n'
        cpp += section('static void guardedSignal(', 'namespace gtr {')
        cpp += section('static thread_local combat_contact::SignalGuard *activeSignal=')
        cpp += section('static bool parryReplay = false, parrySeen = false;')
        cpp += 'static void observeComposed(u8 *ch,u8 *d){\n'
        cpp += section('    if (parryReplay && d && ch == fp::heroPtr()', '    if (d && ch == fp::heroPtr()')
        cpp += r'''
}
static void (*oHitProc)(u8 *,void *);
static bool hybPutBack(u8 *target,float before,float after){
    if(after<=0 || after>=before)return false;
    *(float*)(target+0x1974)=before;
    return true;
}
static void submitGuardedRecord(u8 *rec,void *list=nullptr){
'''
        cpp += section('        if (hybKind == 4) {', '        if (hybKind) {')
        cpp += '}\n'
    cpp += "} // cbt\n"
    cpp += '#include "adult_impact_test.inc"\n'
    cpp += '#include "fast_guard_cases.inc"\n'

cpp += r'''

// Every case starts from its own reset. An argument runs one group alone, so
// the groups can run side by side. Without one they all run here in order.
int main(int argc,char **argv){
    const int part=argc>1?std::atoi(argv[1]):0;
    const auto turn=[&](int n){return !part || part==n;};
    install();
#ifndef PARRY_ONLY
    if(turn(1)){
    guardCases(); guardStreakCases(); modeCases(); repeatedSweepCases(); parryCases(); fallbackCases(); receiptCases(); competingCases();
    // A previously armed force-block cannot prepend outcome 9 once the
    // actor turns away or switches targets. Keep the native candidates.
    {
        using R=guard_focus::Read;
        alignas(8) u8 owner[0x80]{},list[0x18]{};
        u8 *jin=hero;std::memcpy(owner+0x28,&jin,8);
        int codes[8]{},*data=codes;std::memcpy(list,&data,sizeof data);
        *(int*)(list+0x14)=8;fbEn=enemies[0];fbUntil=uptime+500;
        native={};g_playFlat=false;
        for(bool classic:{true,false})for(auto focus:{R::Other,R::DefendingOther,R::Rear,R::Hero,R::Unknown}){
            combat_style::useClassic=classic;guardTarget=focus;
            hOutc(owner,17,hero,enemies[0],nullptr,nullptr,list);
            const int n=*(int*)(list+8);
            check(n==(guard_focus::noRun(focus)?2:3) && codes[n-2]==4 && codes[n-1]==0 &&
                  (n==2 || codes[0]==9),"guard injection respects the current actor focus in either style");
        }
        fbEn=fbInjEn=nullptr;fbUntil=fbInjAt=0;t_fb=false;
    }
    if(!errors)std::printf("PASS production adult defense, %d native queries and %d checks. Held guards, parry timing, native rules and receipts.\n",queries,checks);
    }
#endif
#ifdef TEST_ADULT_PARRY
    if(turn(2))runAdultParryCases();
#ifdef TEST_MOUNTED_POLE
    if(turn(3))runMountedPoleCases();
#endif
#endif
#ifdef TEST_ADULT_IMPACT
#ifndef PARRY_ONLY
    if(turn(4))runAdultImpactCases();
    if(turn(5))runFastGuardCases();
#endif
#endif
    if(part)std::printf("Group %d: %d checks, %d native queries, %d failures\n",part,checks,queries,errors);
    if(errors){std::fprintf(stderr,"%d failures in %d checks, %d native queries\n",errors,checks,queries); return 1;}
}
'''

compiler = args.compiler / "clang++.exe" if args.compiler.is_dir() else args.compiler
name = "adult_parry" if args.parry_only else "adult_defense"
if args.parry_only:
    if '#include "adult_parry_game.inc"' not in s:
        parser.error("source does not include adult_parry_game.inc")
    cpp = "#define PARRY_ONLY\n" + cpp
fixture = out / (name + ".cpp")
exe = out / (name + ".exe")
# Running the same fixture on a pre-change source tree isolates regressions.
for name, flag in (("adult_intercept", "TEST_ADULT_STEEL"), ("adult_parry", "TEST_ADULT_PARRY")):
    if f'#include "{name}_game.inc"' in s:
        cpp = f"#define {flag}\n" + cpp
if mounted:
    cpp = "#define TEST_MOUNTED_POLE\n" + cpp
fixture.write_text(cpp, encoding="utf-8")
env = dict(os.environ, TMP=str(out), TEMP=str(out))
subprocess.run([str(compiler.resolve()), "-std=c++17", "-O2", "-static", "-I", str(src.parent),
                "-I", str(root / "tools"), str(fixture), "-o", str(exe)], cwd=out, env=env, check=True)
if args.parry_only:
    subprocess.run([str(exe)], cwd=out, env=env, check=True)
else:
    jobs = []
    for part in range(1, 6):
        log = open(out / f"group{part}.log", "w+", encoding="utf-8", errors="replace")
        jobs.append((part, log, subprocess.Popen([str(exe), str(part)], cwd=out, env=env,
                                                 stdout=log, stderr=subprocess.STDOUT)))
    failed = []
    for part, log, job in jobs:
        if job.wait():
            failed.append(part)
        log.seek(0)
        print(log.read(), end="", flush=True)
        log.close()
    if failed:
        raise SystemExit(f"adult defense groups {failed} failed")

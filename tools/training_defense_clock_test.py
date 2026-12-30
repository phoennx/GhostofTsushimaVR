"""Replay actual candidate/latch/accepted-defense and outgoing delivery source."""
from pathlib import Path
import argparse,re,subprocess
root=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--compiler',type=Path,required=True)
p.add_argument('--output',type=Path)
p.add_argument('--source',type=Path,default=root/'mod/src/gotvr.cpp');a=p.parse_args();s=a.source.read_text()
def block(start):
    first=s.index('{',start);depth=0
    for i in range(first,len(s)):
        depth+=(s[i]=='{')-(s[i]=='}')
        if depth==0:return s[start:i+1]
ct=s[s.index('struct CtRec {'):s.index('// a queued touch at its release:')]
adult=block(s.index('static bool adultDefenseBlocks(u8 *en, u64 now) {'))
if "releasedTouch.early" in adult:
    ct="static u64 deliveringStroke=0,deliveringTouch=0;static combat_contact::DeferredTouch releasedTouch;\n"+ct
latches=s[s.index('struct Latch {'):s.index('static u64 childDefenseAt(') if 'static u64 childDefenseAt(' in s else s.index('static thread_local bool t_eoOn')]
sample=block(s.index('static u64 childDefenseAt(')) if 'static u64 childDefenseAt(' in s else ''
cts_start=s.index('struct CtS {');cts=s[cts_start:s.index('// 0.22.117 GUARD RESEARCH',cts_start)]
outc=s.index('static void hOutc(')
tail=s[s.index('    const u64 now = GetTickCount64(); int want = 0, pc = 11;',outc):s.index('\nnamespace r6 {',outc)]
commit_start=s.index('    if (!g_playFlat && c.ninj && (got == 9 || got == 10 || got == 11)) { latchSet')
commit=s[commit_start:s.index('\n      if (got == 11)',commit_start)]+'\n}'
strike=s.index('static bool strike(int i, float mult, bool kill, int kind, const char *src, const float *ctc = nullptr) {')
gate_start=s.index('        const CtRec *defense = ctRec(en);',strike)
gate_end=s.index('\n    // A rejected/guarded hit',gate_start)
gate=s[gate_start:gate_end] # includes outer scope closing brace
request=s.index('static void request(int i, float mult, bool kill, int kind, const char *src, const float *ctc = nullptr')
prefix=s[s.index('    const bool trainingPhysical=',request):s.index('    eg::noGuardNow',request)]
ordinary_start=re.search(r'    if \((?:!trainingPhysical && )?\(pcMode == 1 \|\| pcMode == 3\) && !ppCut',s[request:]).start()+request
ordinary=block(ordinary_start)
stream_start=s.index('    if (!g_playFlat && c.ninj && (got == 9 || got == 10 || got == 11)) { static u8 *la')
stream=block(stream_start)
impact_marker='    if(g_parryImpact && d.resolvedAt && fp::rigKind.load()==634)'
impact=s[s.index(impact_marker):s.index('\n    if (g_parryImpact && d.resolvedAt && !d.restamped',s.index(impact_marker))] if impact_marker in s else ''
restamp=re.search(r'for \(int i = 0; i < 8; i\+\+\) if \(ctTab\[i\]\.att == a[^\n]+',s[s.index('static void parryImpactTick()'):]).group()
touch=block(s.index('static u64 outgoingTouchAt('))
proof=s[s.index('static bool defenseOwnerCurrent('):s.index('static void queryAttack(u8 *actor,')]+s[s.index('struct AttackProof {'):s.index('static DefStream g_defStream;')]
impact_select=s[s.index('    const bool training=contact && contact->physicalClock;'):s.index('    if (!d.resolvedAt && impact',s.index('static void parryImpactTick()'))]
line_branch=block(s.index('                if(lesson) {',s.index('const auto enemyChest=',s.index('static int vrWant('))))
pre=r'''
#include "combat_style.h"
#include "training_defense.h"
#include "shield_gadget.h"
#include "adult_parry.h"
#include "adult_intercept.h"
#include "training_contact.h"
#include "combat_contact_identity.h"
#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstdlib>
using u8=unsigned char;using u32=uint32_t;using u64=uint64_t;
static int enemyGripRole(u8*,bool){return shield_gadget::Separate;} // Training fixtures carry no pole.
static u64 now=1000,clockStep=0;static u64 GetTickCount64(){u64 t=now;now+=clockStep;return t;}
static bool g_playFlat=false,g_parryImpact=true;static int pcPostDefMs=300,ppInvulnMs=100,pcMode=3,pcHybridCm=45;
static float clashCm=18,pcEnhHoldCm=20,pcEnhCrossDeg=25;
static std::atomic<u64>g_lastSwingBeganAt{0},g_lastSwingAt{0};static std::atomic<u32>g_renderEpoch{1};
static std::atomic<u64>g_lastSwingBeganTick{0};static int g_freshMs=1000;   // 27 Nov: the fresh test's own start time (tick clock) and its window
static u64 began(u64 t){g_lastSwingBeganAt=t;g_lastSwingBeganTick=t;return t;}   // one clock in this fixture
static std::atomic<u8*>g_defFirstAtt{nullptr};static std::atomic<u64>g_defFirst{0},g_defLast{0},g_defAtk{0};
static std::atomic<int>g_defKind{0};
static std::atomic<u8*>ppAtt{nullptr};static std::atomic<u64>ppFirst{0};static float ppMult=2.5f;
static void logf(const char*,...){}static u64 nDeflectDrops=0;
static bool dyingGuardOpen(int){return false;}   // 23 Nov: the death-range rule reads the game's guard tag on a live enemy
static bool windupOpenFor(int,u64){return false;}   // 23 Nov: the wind-up's first two thirds needs a live defence stream (not part of this check; its rule is combat_policy::windupOpen, held by combat_policy_test)
static bool noDefDropFor(int){return false;}   // 22 Nov: the Khotun exemption from the after-defence rule (a full-health test on a game object; not part of this check)
static bool earlyWindup=false,exemptKhotun=false;
static int stumbleMs=2500;
static bool khotunDefFree(u8*){return exemptKhotun;}
static bool windupOpenEnemy(u8*,u64){return earlyWindup;}
static void unhitAskFor(int,u64=0){}   // 22 Nov: the pass given back to the blade test (melee_unhit_test)
static void deflectFeedback(u8*,const float*,u64){}   // 22 Nov: the swallowed touch's clang / rumble (game objects; not part of this check)
static bool readable(const void*,size_t){return true;}
using SRWLOCK=int;
#define SRWLOCK_INIT 0
static void AcquireSRWLockShared(int*){}static void ReleaseSRWLockShared(int*){}
static void AcquireSRWLockExclusive(int*){}static void ReleaseSRWLockExclusive(int*){}
struct AttackBookGuard {};
static combat_contact::AttackBook observedAttacks;
@FIRST_QUERY@
static std::atomic<u64> physicalStroke{0},defenseSampleStroke{0};static void acceptedAttack(u8*,u64,int,u64,u64=0){}
static u8 enemy[8],other[8];static u8*reg[1]={enemy};static constexpr int NR=1;
namespace fp{static std::atomic<int>rigKind{634};static std::atomic<u64>rigEpoch{1};static u8*heroPtr(){return other;}static void heightDefended(int){}}
static u64 regBornAt[NR]{};static u32 regGen[NR]={1};static int regIdx(const u8 *e){return e==enemy?0:-1;}
@PROOF@
namespace vrin{static std::atomic<u64>nForced{0};static bool manualThird(){return false;}}
static std::atomic<u64> g_mode16At{0};static std::atomic<int>g_ghOn{0},g_mythNoHits{0};
static int ppOpenMs=2000,ripMinMs=250;
namespace trainingNative{static int lock;static training_contact::Gate contactGate;static std::atomic<u64>recognizedStroke{0};
@TOUCH@
}
namespace gtr{static u64 occurrence=1;static int activePhase=2;static int phase(u8*,u64* = nullptr,float* = nullptr,u64* = nullptr,u64* began = nullptr){
    if(began)*began=0; // Scripted training contacts have no adult movement clock.
    return activePhase;
}
static void comboEndByParry(u8*){}static u64 attackOccurrence(u8*){return occurrence;}}
static float g_latchViewDeg=90.f;static thread_local float t_vrViewOff=0.f;static float viewOffDeg(u8*){return -1.f;}   // 30 Nov: a kept answer is not given for an attacker behind the view (the view itself is not part of this check)
namespace icpt{static int on=1;struct Track{bool moving=false;u64 moveStart=0;void rearm(){}};static Track trk;static int leadMs=245;}
namespace gtr{namespace icpt=::icpt;}
static u64 defAt=0,defTail=0;static u8*defAtt=nullptr;
static float parryRumble=1;namespace hapx{enum{PARRY,BLOCK};static void play(int,float){}}
static int nParry[3]{};
struct DefStream{u8*att=nullptr;u64 atk=0,first=0,last=0,hapAt=0;bool played=false;u64 queryFirst=0;};static DefStream g_defStream;
static void defStreamBegin(u8*att,u64 atk,u64 t,int){g_defStream={att,atk,t,t,0,false};}
static void defStreamTouch(u8*att,u64 atk,u64 t,int){if(g_defStream.att==att&&g_defStream.atk==atk)g_defStream.last=t;}
static u8 *ctAtt=nullptr;static u64 ctAt=0,nLatched=0;
static std::atomic<int>sigParryCode{10};static std::atomic<u64>sigParryUntil{0},sigBlockUntil{0};
static std::atomic<int>g_mythStandoff{0};static int parryEngine=5,parryOn=1;
static int rawWant=2,rawCode=10;
// Input is a scripted verdict here. adult_defense_test.py exercises live steel and motion.
static bool adultBladeDefense(u8*){return fp::rigKind.load()==655 && pcMode==3;}
static int guardPoseGraceMs=120;
using gtr::phase;
static bool adultGuardView(u8*){return true;}
static adult_intercept::Witness adultIntercept(u8*,u64,u64){adult_intercept::Witness w;w.held=true;return w;}
static void noteAdultGuard(u8*,u64,u64,u64,const adult_intercept::Witness&,int,int){}
static adult_parry::Motion readAdultParryMotion(){return {};}
static u64 qpcMs(){return now;}
static int vrWant(u8*,int*pc,u64,adult_intercept::Witness* = nullptr,bool* = nullptr){*pc=rawCode;return rawWant;}
namespace grd{static void onBlock(u8*,u64,const char*){}static bool spendNow(u8*,u64){return false;}}
static int contactKind=0;static u8*vic=other;
static int defenseCandidates(u8*,u64,u8*,u8*,int,int want,int pc,int*codes){codes[0]=want==1?9:pc;return 1;}
static u64 nNoCode=0,nInj=0;static void pLGrow(u8*,u64){assert(false);}
static u64 g_bAt=1000;static float g_bA[3]={-50,0,0},g_bB[3]={50,0,0};
static struct{float unitsPerM=100;}g_cfg;
static bool weaponAvailable=true;static int weaponReads=0;
static melee::V3 wa{0,-50,0},wb{0,50,0};
static bool enemyBlade(u8*,melee::V3&a,melee::V3&b,bool knownOnly){assert(knownOnly);++weaponReads;a=wa;b=wb;return weaponAvailable;}
@RECORDS@
// 29 Nov: the adult gate counts its timers from a real blow on the blade (gotvr.cpp recImpact / blowDueRec read game state). In this fixture a
// record's first contact IS the real blow, unless the scenario says the enemy is still early in its wind-up (earlyWindup): then no blow has landed.
static int g_realBlowOnly=1,g_windupThird=1;
static u64 recImpact(const CtRec*r,u64){return r&&!earlyWindup?r->first:0;}
static bool blowDueRec(const CtRec*,u8*,u64,u64* =nullptr,u32* =nullptr){return !earlyWindup;}
@ADULT@
@LATCHES@
@SAMPLE@
@CTS@
static void candidates(u8*comp,u64 atk,u8*att,u8*list){
 CtS &c=t_ct;c={};c.on=true;c.comp=comp;c.atk=atk;c.att=att;int*d=*(int**)list;int n=0;
 @TAIL@
static void accept(const CtS&c,int got){
 @COMMIT@
 @STREAM@
}
static bool delivery(bool trainingPhysical){
 u8*en=enemy;{
 @GATE@
 return true;
}
static bool requestPass=false;
static void requestGate(bool child,u64 touchedAt=0,u64 stroke=0){
 const auto trainingRoute=child?training_contact::Route::Native:training_contact::Route::Other;int i=0;
 @PREFIX@
 const bool ppCut=false;const char*src="katana";const float*ctc=nullptr;
 @ORDINARY@
 requestPass=true;
}
static void impact(u64 at,u64 first){
 struct{u8*att=enemy;u64 atk=7,resolvedAt=0,first=0;}d;d.resolvedAt=at;d.first=first;
 @IMPACT@
}
static void check(bool b,const char*m){if(!b){fprintf(stderr,"FAIL %s\n",m);std::exit(1);}}
static int proposal(u8 *actor,u64 time,int fresh,int code){
    now=time;rawWant=fresh;rawCode=code;
    alignas(8) u8 comp[64]{},list[32]{};int codes[16]{};int *ptr=codes;
    memcpy(list,&ptr,8);*(int*)(list+0x14)=16;memcpy(comp+0x28,&actor,8);
    candidates(comp,7,actor,list);return t_ct.ninj?t_ct.inj[0]:0;
}
static u64 reaction(u64 first,u64 m16,bool child) {
    struct {u8 *att=enemy;u64 atk=7;} d;
    struct {bool physicalClock;} record{child};const auto *contact=&record;
    const u64 observedFirst=first;
    @IMPACT_SELECT@
    return impact;
}
namespace oz{static std::atomic<u64>motionAt{0},motionStart{0};static int parryMs=300;}
static int lineProposal(const parry::Hist &bladeHist,u64 qn9,u64 now,u64 incoming) {
    const bool lesson=true;const auto enemyChest=melee::v3(200,0,0),heroChest=melee::v3(0,0,0);
    parry::Cfg pcfg;pcfg.tolCm=20;auto pick=[](u64){return 2;};
    @LINE_BRANCH@
    return 0;
}
static void recordedTraining(){
    for(auto &r:latch)r={};for(auto &r:ctTab)r={};observedAttacks={};
    fp::rigKind=634;auto &attack=observedAttacks.forActor(enemy);
    const u64 first=91973703,touch=91974140,ownMode=91974156,accepted=91974234;
    attack.query(7,first);attack.query(7,touch);attack.query(7,accepted);
    gtr::activePhase=1;trainingNative::contactGate={};
    training_thrust::Context actor{(uintptr_t)fp::heroPtr(),fp::rigEpoch.load(),true};
    trainingNative::recognizedStroke=130;vrin::nForced=19;
    check(trainingNative::contactGate.arm(actor,touch,(uintptr_t)enemy,130,19,1),"captured outgoing heavy owns Shimura");
    icpt::trk={true,touch-110};g_bAt=0;
    now=touch-5;latchSet(enemy,7,10,gtr::occurrence); // prior proposed answer, still awaiting actual native acceptance
    check(proposal(enemy,touch,2,10)==0,"same outgoing stroke cannot issue or borrow provisional parry");
    check(proposal(other,touch,2,10)==10,"a different incoming enemy keeps its defenses");
    check(reaction(first,ownMode,true)==0,"outgoing native mode cannot mark incoming impact or windup");
    check(reaction(first,ownMode,false)==ownMode,"adult mode fallback preserved");
    attack.nativeParry=accepted;
    check(reaction(first,ownMode,true)==accepted && accepted-first==531,"incoming commit at 531 ms supersedes unrelated 453 ms mode");
    check(proposal(enemy,accepted,0,0)==10,"Shimura's committed parry remains latched");
    attack.nativeParry=0;gtr::activePhase=0;trainingNative::contactGate={};
    check(proposal(enemy,accepted,0,0)==0,"ended interaction cannot lend a provisional parry");
    gtr::activePhase=2;for(auto &r:latch)r={};
    check(trainingNative::contactGate.arm(actor,touch,(uintptr_t)enemy,130,19,1),"rebuild authenticated heavy");
    icpt::trk={true,touch+20};
    check(proposal(enemy,touch+60,2,11)==11,"fresh intercept after outgoing body hit can perfect parry");
    icpt::trk={false,touch};weaponAvailable=true;wa={0,-50,0};wb={0,50,0};g_bAt=touch+70;
    check(proposal(enemy,touch+70,2,11)==9,"stopped hand with live crossed steel can hold block");
    icpt::trk={true,touch};++fp::rigEpoch;check(proposal(enemy,touch+80,2,10)==10,"another rig cannot inherit a body hit");--fp::rigEpoch;
    ++trainingNative::recognizedStroke;check(proposal(enemy,touch+80,2,10)==10,"a separately recognized stroke can defend");
    --trainingNative::recognizedStroke;++vrin::nForced;check(proposal(enemy,touch+80,2,10)==10,"replaced native input does not own another defense");--vrin::nForced;
    check(proposal(enemy,touch+246,2,10)==10,"expired stroke releases the candidate");
    parry::Hist h;
    auto blade=[&](u64 q,float x,float y){h.push({x,y,0},{x+40,y,0},q);};
    const u64 cpu=91891265,tracker=cpu-25000;
    icpt::trk={true,cpu-80};oz::motionAt=cpu;oz::motionStart=cpu-80;
    blade(tracker-100,5,5);blade(tracker-30,40,5);blade(tracker,75,5);
    check(lineProposal(h,tracker,cpu,cpu-109)==1,"fast axial cut inside corridor yields only held line evidence");
    h={};blade(tracker-100,30,50);blade(tracker-40,30,42);blade(tracker,30,2);
    check(lineProposal(h,tracker,cpu,cpu-109)==2,"moving across the current attack line retains a parry");
    icpt::trk.moving=false;check(lineProposal(h,tracker,cpu,cpu-109)==1,"held crossing stays a block");
    h={};icpt::trk={true,cpu-80};blade(tracker-219,30,50);blade(tracker-180,30,2);blade(tracker-40,30,50);blade(tracker,30,55);
    check(lineProposal(h,tracker,cpu,cpu-109)==0,"prior occurrence's overlap cannot sponsor a new movement");
    check(lineProposal(h,tracker+150,cpu,cpu-109)==0,"stale blade publication cannot establish a new guard");
}
static void evaluate(u64 time,int fresh,int got){
 now=time;rawWant=fresh;rawCode=got;alignas(8) u8 comp[64]{},list[32]{};int codes[16]{};int*ptr=codes;
 memcpy(list,&ptr,8);*(int*)(list+0x14)=16;memcpy(comp+0x28,&reg[0],8);
 candidates(comp,7,enemy,list);check(t_ct.ninj>0,"native latch/candidate remains accepted");accept(t_ct,got);
}
static void freshCounter(u64 time){now=time;began(time-80);g_lastSwingAt=time-20;}
static void gates(bool allowed,bool child=true){requestPass=false;requestGate(child);check(requestPass==allowed,"actual request uses correct defense clock");check(delivery(child)==allowed,"actual final delivery agrees");}
int main(){
 evaluate(1000,2,10);freshCounter(1100);gates(false);
 weaponAvailable=false;g_bAt=1020;evaluate(1020,0,10);
 for(u64 t=1050;t<=1900;t+=50){g_bAt=t;evaluate(t,0,10);}
 freshCounter(1950);gates(true); // old source renews at1900 and refuses
 check(ctRec(enemy)->first==1000&&ctRec(enemy)->at==1900,"query identity remains continuous");
 // Ordinary parry tails no longer renew an adult's unconditional window.
 gates(true,false);
 // An actual current held crossing extends the same physical safety window.
 weaponAvailable=true;g_bAt=2000;evaluate(2000,1,9);freshCounter(2050);gates(false);
 // No geometry read more than once for a blade sample; stale blade time refuses.
 int reads=weaponReads;
 @SAMPLE_TEST@
 freshCounter(2401);gates(true);
 // A real reaction starts the protection once, even after many native queries.
 impact(2450,1000);freshCounter(2500);gates(false);
 impact(2600,1000);freshCounter(2760);gates(true);
 // A known occurrence survives a native query gap without a new safety window.
 g_bAt=2700;weaponAvailable=false;evaluate(2700,2,10);
 @GAP_TEST@
 // Reused attack ID with a new native occurrence gets independent protection.
 ++gtr::occurrence;g_bAt=2800;weaponAvailable=false;evaluate(2800,2,10);
 freshCounter(2850);gates(false);freshCounter(3150);gates(true);
 began(2750);g_lastSwingAt=3120;gates(false); // original defensive stroke
 // Perfect defense has its own shorter window and fresh-stroke requirements.
 ++gtr::occurrence;g_bAt=4000;evaluate(4000,2,11);
 freshCounter(4050);gates(false);began(4010);g_lastSwingAt=4110;now=4120;gates(true);
 began(3990);gates(false);
 @BOUNDARY_TEST@
 // Actual ordinary request AND delivery: captured lethal same-stroke case.
 // 29 Nov: a real parry at 1125 (the game's own reaction) - the stroke that parried still cannot cut 203 ms later.
 for(auto &r:ctTab)r={};fp::rigKind=655;earlyWindup=false;
 ctNote(enemy,1125,7,10,100,false,0);ctNote(enemy,1312,7,10,100,false,0);
 now=1328;began(800);g_lastSwingAt=812;gates(false,false);
 // 29 Nov (owner; tester's run of 28 Nov 04:01): the same touch when NO blow has reached the blade - the game has only asked, the mod has only
 // answered - and the wind-up is in its first two thirds: it lands, whenever the stroke began.
 earlyWindup=true;gates(true,false);earlyWindup=false;
 // Another enemy becoming the global most-recent defense cannot replace this one.
 ctNote(other,1320,8,9,101,false,0);g_defFirstAtt=other;g_defKind=9;
 gates(false,false);
 earlyWindup=false;freshCounter(1500);gates(true,false);
 now=1900;began(800);g_lastSwingAt=812;gates(false,false);
 // Promotion starts the ordinary window once; subsequent queries preserve it.
 ctNote(enemy,3000,9,9,102,false,0);ctNote(enemy,3400,9,10,102,false,0);
 ctNote(enemy,3450,9,10,102,false,0);check(ctRec(enemy)->first==3400,"block-to-parry promotion starts one new window");
 freshCounter(3500);gates(false,false);freshCounter(3750);gates(true,false);
 exemptKhotun=true;began(800);g_lastSwingAt=812;gates(true,false);
 // Tracker QPC milliseconds and Windows uptime need not share an origin.
 // Exercise BOTH actual child callers, not just the portable clock policy.
 for(auto &r:ctTab)r={};fp::rigKind=634;exemptKhotun=false;earlyWindup=false;
 for(int outcome:{9,10,11}){
   ctNote(enemy,100000,77,outcome,200+outcome,true,100000);
   now=100400;g_lastSwingAt=100380;g_lastSwingBeganTick=100320;
   g_lastSwingBeganAt=75320;gates(true); // lower QPC origin must not lose a new stroke
   g_lastSwingBeganAt=125320;gates(true);
   g_lastSwingBeganTick=99900;g_lastSwingBeganAt=124900;gates(false); // higher origin cannot free defensive follow-through
   for(auto &r:ctTab)r={};
 }
 recordedTraining();
 // Same partner and authored attack id on all three strokes. Keep the blade
 // crossed without a fresh wrist swing. Only the native occurrences advance.
 for(auto& r:latch)r={};for(auto& r:ctTab)r={};
 observedAttacks={};trainingNative::contactGate={};gtr::activePhase=2;
 icpt::trk={false,0};weaponAvailable=true;wa={0,-50,0};wb={0,50,0};fp::rigKind=634;
 for(int k=0;k<3;k++){
    const u64 hit=93000000+190*k;g_bAt=hit;++gtr::occurrence;
    observedAttacks.forActor(enemy).query(7,hit);
    check(proposal(enemy,hit,1,9)==9,"held guard can answer this distinct incoming lesson strike");
    accept(t_ct,9);
    const auto* row=ctRec(enemy);
    check(row&&row->first==hit&&row->outcome==9&&row->occurrence==gtr::occurrence,
          "each of three native blocks gets its own contact and incoming occurrence");
 }
 gtr::activePhase=0;++gtr::occurrence;weaponAvailable=false;
 check(proposal(enemy,g_bAt+190,0,0)==0,"released guard cannot be borrowed by a later blow");
 puts("PASS three distinct rapid tutorial blows with a held block, followed by a released guard");
 puts("PASS actual child defense candidate/latch/record/request/delivery: independent clocks, captured outgoing heavy and 78 ms early mode, genuine native commits, held blocks, transverse intercepts, stale and axial cuts, and adult control");
}
'''
sample_test=r'''
 check(childDefenseAt(enemy,2020)==2000&&weaponReads==reads,"same sample memoized");
 check(childDefenseAt(enemy,2200)==0&&weaponReads==reads,"stale pose cannot refresh physical time");
 g_bAt=2200;wa={0,-50,0};wb={0,50,0};check(childDefenseAt(other,2200)==2200,"current crossing retained");
 g_bAt=2201;wa={-50,0,0};wb={50,0,0};check(childDefenseAt(other,2201)==0,"parallel blades rejected");
 g_bAt=2202;wa={0,-50,80};wb={0,50,80};check(childDefenseAt(other,2202)==0,"distant weapon rejected");
 g_bAt=2203;wa.x=std::numeric_limits<float>::quiet_NaN();check(childDefenseAt(other,2203)==0,"invalid geometry rejected");
'''
pre=pre.replace('#include <cstdlib>','#include <cstdlib>\n#include <limits>')
pre=pre.replace('@STREAM@',stream)
pre=pre.replace('static bool delivery(bool trainingPhysical){',
    'static void adultImpact(u8*a,u64 attack,u64 T){struct{u64 atk;}d{attack};'+restamp+'}\nstatic bool delivery(bool trainingPhysical){')
pre=pre.replace('freshCounter(3500);gates(false,false);',
    'adultImpact(enemy,9,3200);check(ctRec(enemy)->first==3400,"older impact cannot rewind promoted parry protection");'
    'adultImpact(enemy,8,3600);check(ctRec(enemy)->first==3400,"other attack impact cannot restamp this defense");'
    'freshCounter(3500);gates(false,false);')
pre=pre.replace('@GAP_TEST@','check(ctRec(enemy)->physical.began==1000&&g_defStream.first==1000,"same occurrence across query gap keeps contact identity");' if sample else '')
boundary_test=r'''
 training_defense::Clock clock;clock.note(1000,false,false,0);clock.note(1300,true,true,0);clock.impact(1100,1000);check(clock.first==1300,"late old reaction cannot shorten perfect safety");
 clock={};clock.note(1000,false,false,0);clock.impact(1200,1001);check(clock.impactAt==0,"mismatched stream identity rejected");
 ++gtr::occurrence;clockStep=1;g_bAt=5000;evaluate(5000,2,10);clockStep=0;
 check(g_defStream.first==ctRec(enemy)->physical.began,"tick boundary uses accepted contact timestamp for child stream");
 impact(5100,g_defStream.first);check(ctRec(enemy)->physical.impactAt==5100,"real impact retained across clock boundary");
'''
pre=pre.replace('@BOUNDARY_TEST@',boundary_test if sample else '')
for key,value in {'FIRST_QUERY':block(s.index('static u64 firstAttackQuery(u8 *actor,u64 key,u64 now) {')),'PROOF':proof,'TOUCH':touch,'IMPACT_SELECT':impact_select,'LINE_BRANCH':line_branch,'RECORDS':ct,'ADULT':adult,'LATCHES':latches,'SAMPLE':sample,'CTS':cts,'TAIL':tail,'COMMIT':commit,'GATE':gate,'PREFIX':prefix,'ORDINARY':ordinary,'IMPACT':impact,'SAMPLE_TEST':sample_test if sample else ''}.items():pre=pre.replace('@'+key+'@',value)
out=a.output or root/'build/tests/training-defense-clock';out.mkdir(parents=True,exist_ok=True)
cpp=out/'test.cpp';exe=out/'test.exe';cpp.write_text(pre)
compiler=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
subprocess.run([str(compiler),'-std=c++17','-O2','-static','-I',str(root/'mod/src'),str(cpp),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)

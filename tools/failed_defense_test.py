"""Build the actual HP loss and failed-guard adapters without loading the game."""
import argparse
import subprocess
from pathlib import Path

root = Path(__file__).resolve().parents[1]
ap = argparse.ArgumentParser()
ap.add_argument('--compiler', type=Path, required=True)
ap.add_argument('--out', type=Path, required=True)
ap.add_argument('--log', type=Path, help='Optional source of the recorded 1:04 event sequence')
args = ap.parse_args()
if args.log:
    # Use the original private log only when supplied. No raw addresses or
    # headset footage are needed by the public regression suite.
    import re
    rows=args.log.read_text(encoding="utf-8",errors="replace").splitlines()
    scene=[r for r in rows if re.match(r"\[1391(?:09\d\d|10[0-3]\d)\]",r)]
    def moment(*terms):
        return next(i for i,s in enumerate(scene) if all(t in s for t in terms))
    met=moment('[13910906]', 'STRIKE (enhanced):', 'pass 13910481')
    start=moment('[13910984] BLADE START: pass 13910996', 'kind 0')
    summary=moment('[13910984] GUARD SUMMARY:', 'first 13910750', 'nearest hilt 11.0 cm', 'committed 0')
    miss=moment('[13910984] GUARD MISS:', 'f6aebc2dfcb7f457')
    injury=moment('[13910984] COMBAT hit on JIN', '0x03800041', 'health 160.0 -> 60.0')
    first_check=moment('[13911000] BLADE CHECK: pass 13910996', 'result 0')
    body=moment('[13911031] STRIKE: the blade met enemy ', 'pass 13910996', '47 ms ago')
    dealt=moment('[13911031] STRIKE katana', 'health 255.0 -> 159.9','blade pass 13910996')
    attacker=scene[met].split('met enemy ')[1].split("'")[0].lower()
    assert met<start<summary<miss<injury<first_check<body<dealt
    assert all(attacker in scene[i].lower() for i in (summary,miss,body,dealt))
    assert scene[injury+1].split('|')[2].split()[1].lower()==attacker
    print('1:04 log order, incoming HP receiver, actor and old / new passes verified')
args.out.mkdir(parents=True, exist_ok=True)
src = root/'mod/src'
s = (src/'gotvr.cpp').read_text(encoding='utf8')
hook = s[s.index('    const bool hero = ch == fp::heroPtr(); if (hero) nHitsHero++;'):]
hook = hook[:hook.index('   // 0.18.45 the enemy to watch')]
# Include the actual sweep-side receipt writer too. Native phase can be
# cleared just before the HP callback reaches our receiver.
sweep = s[s.index('                    if(!woodenLesson && avg>=gtr::oz::minSpeed && ang>=defenseCrossDeg &&'):]
sweep = sweep[:sweep.index('                    if (fresh) { clashSwing')]
adapter = s[s.index('static failed_defense::Receipt failedGuards'):s.index('static bool interruptedGuard(')]
for site in ('contact', 'request', 'delivery'):
    assert any('failedGuardCarry(' in x and f'"{site}"' in x for x in s.splitlines())
preamble = r'''
#include "combat_style.h"
#include "failed_defense.h"
#include "adult_intercept.h"
#include <cstdio>
#include <cstdlib>
#include <atomic>
#include <cstring>
using u8=unsigned char; using u32=uint32_t; using u64=uint64_t;
static constexpr int NR=2;
constexpr u64 wound=13910984,pass=13910996,first=13910750,earlier=13910481;
constexpr u64 key=0xf6aebc2dfcb7f457ull;
u8 player[8],enemy[8],other[8],component[8];
u8* reg[NR]{enemy,other};
u32 regGen[NR]{4,1};
u64 regBornAt[NR]{wound-2000,wound-2000};
std::atomic<u64> g_drawnAt{wound-2500},g_lastSwingBeganAt{pass},g_lastSwingAt{wound},
    defenseSampleStroke{pass},physicalStroke{pass},physicalSampleAt{pass+17},lastRecognizedPhysical{0};
std::atomic<u32> g_renderEpoch{7},t_tick{5};
std::atomic<bool> g_flatRender{false},g_ghOn{false},g_mythStandoff{false},g_mythNoHits{false};
int parryOn=1,g_atkInvuln=1,nHitsHero=0;
bool g_playFlat=false,injecting=false,parryReplay=false,living=true;
u8* hitAtt=enemy;u64 hitAt=wound;
struct {int xr=4;} g_cfg;
namespace fp{std::atomic<int> rigKind{655};std::atomic<u64> rigEpoch{4};u8* heroPtr(){return player;}}
namespace vrin{bool third=false;bool manualThird(){return third;}}
namespace obs{u8* enemyPtr=nullptr;}
namespace gtr{
    int phLock=0;
    struct Phase{u8* own=enemy;u64 blowStart=first-15,occurrence=5,def=6;};
    Phase ph[1]; int kind=1,livePhase=1;
    namespace oz{constexpr float minSpeed=3.f;}
    int phase(u8*){return livePhase;}
    u64 attackOccurrence(u8*){return ph[0].occurrence;}
    bool isMeleeDef(u64 d){return d==6;}
    int kindOf(u8*,u64* k){*k=key;return kind;}
}
int regIdx(u8* en){return en==enemy?0:1;}
int GetCurrentThreadId(){return 5;}
u64 GetTickCount64(){return wound;}
bool alive(u8*){return living;}
bool readable(u8*,size_t){return true;}
bool adultBladeDefense(u8*,bool both){return both&&!g_playFlat&&fp::rigKind==655;}
void AcquireSRWLockShared(int*){}
void ReleaseSRWLockShared(int*){}
struct AttackBookGuard{};
combat_contact::AttackBook observedAttacks;
struct {std::mutex lock;adult_intercept::Track rows[2];adult_intercept::Frame hand,trail[10];unsigned cursor=0;}adultGuard;
u64 qNow=pass+22;
u64 qpcMs(){return qNow;}
const char* enemyLabel(const u8*){return "";}
void logf(const char*,...){}
void steelSample(float avg=4.f,float ang=44.f,bool woodenLesson=false){
    int j=0;u64 ts=wound;constexpr float defenseCrossDeg=25.f;
'''+sweep+r'''
}
'''
test = r'''
}
static int checks=0;
static void expect(bool pass,const char* label){
    ++checks;
    if(!pass){std::fprintf(stderr,"FAILED %s\n",label);std::exit(1);}
}
auto& row=observedAttacks.rows[0];
auto& contact=observedAttacks.contact.recent[0];
void setup(bool classic){
    combat_style::useClassic=classic;
    combat_style::failedDefenseProtection=true;
    observedAttacks={};
    failedGuards[0]={};failedGuards[1]={};
    interruptedMotion[0]={};interruptedMotion[1]={};
    combat_style::oscillationAt=0;
    adultGuard.rows[0]={};adultGuard.hand={};
    combat_contact::AttackOwner owner{component,4,5,7,4,2};
    row.actor=enemy;row.query(key,first,classic?combat_contact::AttackOwner{}:owner);
    row.last=wound-16;
    if(classic)row.liftOwner=owner;
    observedAttacks.contact.note({enemy,4,5,earlier,wound-78,0,7,4,false,key,first,component,2});
}
void hp(float old=160,float health=60,u32 flags=0x03800041){
    alignas(8) u8 msg[0xb0]{};memcpy(msg+0x48,&reg[0],8);memcpy(msg+0x90,&flags,4);
    healthCallback(player,msg,old,health);
}
bool gated(){return failedGuardCarry(0,wound+47,pass,"test");}
// Both trade events from the duel. Exact event deltas and measured
// guard positions. The missing player pose history is reconstructed.
void duel(){
    enum { Live, Turning, Rest, Accepted, Inactive, Recycled, OtherSwing, ChangedDraw,
           NoHurt, WrongTarget, Old, Glance, Parallel, NoGrip, Behind, AtLeg, NoScope,
           OtherMode, Redrawn, Pause, Prior, NewCut, LateDelivery, NoPass, LateQuery,
           RealParry, Continued, StaleOwner, NotGuarding, ChangedWorld, StaleTrack, Nested };
    for(int hz:{20,24,30,36,40,45,48,60,72,80,90,100,120,144,165,240})
    for(int offset:{-25000,0,31,17000})
    for(bool firstTrade:{true,false})for(int fault=Live;fault<=Nested;++fault){
        setup(fault==OtherMode);gtr::kind=0;observedAttacks.contact={};
        const u64 impact=wound+offset,stroke=firstTrade?impact-188:impact-11;
        const u64 touch=wound+(firstTrade?62:110);
        const u64 prev=stroke-320;
        qNow=impact;
        const u64 passAtImpact=fault==NoPass?0:(!firstTrade && (fault==Turning || fault==Rest))?prev:stroke;
        physicalSampleAt=impact-std::min(50,1000/hz);
        physicalStroke=defenseSampleStroke=passAtImpact;
        if(physicalSampleAt<passAtImpact)physicalSampleAt=passAtImpact;
        if(fault==Rest || fault==NoPass)defenseSampleStroke=0;
        g_lastSwingBeganAt=prev;g_lastSwingAt=wound-320;
        lastRecognizedPhysical=fault==Accepted?stroke:prev;
        row.attack=firstTrade?0x70651e10836d1840ull:0xdbf00989836b4bbfull;
        row.first=wound-(firstTrade?797:297);row.last=wound-(firstTrade?16:15);
        auto &hand=adultGuard.hand;
        hand.trackedAt=qNow-3;hand.draw=3;hand.chain=7;
        hand.stamp.actor.epoch=4;hand.stamp.epoch=7;
        const adult_intercept::Swing swing{uintptr_t(enemy),row.attack,row.first,5,4,component,2};
        adult_intercept::Witness w{};
        w.weaponRole=3;w.valid=w.continuous=w.weaponKnown=true;
        w.generation=4;w.instance=2;w.draw=3;w.chain=7;
        w.gapCm=firstTrade?42.7f:67.5f;w.hiltGapCm=firstTrade?20.8f:53.6f;
        w.heightCm=firstTrade?128.5f:138.2f;w.aheadCm=firstTrade?68.3f:27.5f;
        w.sideCm=firstTrade?-31.8f:29.5f;w.absoluteCos=firstTrade?.609f:.404f;
        w.previousPlayer=w.player={{56,15,114},{56,15,190}};
        switch(fault){
        case Inactive:combat_style::failedDefenseProtection=false;break;
        case Recycled:++row.owner.generation;break;
        case OtherSwing:++row.owner.occurrence;break;
        case ChangedDraw:++hand.draw;break;
        case WrongTarget:hitAtt=other;break;
        case Old:physicalSampleAt=impact-61;break;
        case Glance:w.glanced=true;break;
        case Parallel:w.absoluteCos=.99f;break;
        case NoGrip:w.weaponRole=-1;break;
        case Behind:w.aheadCm=-5;break;
        case AtLeg:w.heightCm=45;break;
        case Pause:++hand.chain;break;
        case LateQuery:row.last=wound-66;break;
        case RealParry:row.nativeParry=wound;break;
        case Continued:row.nextWindup=true;break;
        case StaleOwner:++row.owner.instance;break;
        case NotGuarding:w.player.tip.z=38.f;break;
        case ChangedWorld:++row.owner.world;break;
        case StaleTrack:hand.trackedAt=impact-61;break;
        }
        {
            adult_intercept::MissedGuard attempt;
            if(fault!=NoScope)attempt.observe(swing,w,wound,4,7);
            if(fault==Nested){
                adult_intercept::MissedGuard next;
                hp();
            }else hp(firstTrade?136.f:82.9f,fault==NoHurt?160.f:1.f);
        }
        hitAtt=enemy;
        if(fault==Redrawn)++g_drawnAt;
        const auto when=fault==Prior?wound-1:fault==LateDelivery?wound+121:touch;
        const auto id=fault==NewCut?impact+70:stroke;
        const bool want=fault<=Rest || (fault==NoPass && !firstTrade);
        if(failedGuardCarry(0,when,id,"contact")!=want){
            std::fprintf(stderr,"trade %d rate %d fault %d. ",int(firstTrade),hz,fault);
            expect(false,"failed posture vs genuine return");
        }
        ++checks;
        if(want){
            expect(failedGuardCarry(0,when,id,"request"),"same pass on deferred request");
            expect(failedGuardCarry(0,when,id,"delivery"),"same pass on final dispatch");
            expect(!failedGuardCarry(0,when+1,impact+21,"contact"),"one interrupted passage only");
            expect(!failedGuardCarry(1,when,id,"contact"),"other target unaffected");
        }
        if(fault==Redrawn)--g_drawnAt;
    }
}
// Same actor hit at 16527781, blade 16527480, tracked in controller
// time; recognition at +31, contact at +94. Then a repeat at 16586890
// was cleared on the next poll and re-recognized under its original ID.
void rematches(){
    for(int hz:{20,24,30,36,40,45,48,60,72,80,90,100,120,144,165,240})
    for(int offset:{-25000,0,31,17000}) {
        const u64 impact=wound+offset, stroke=impact-334;
        for(int fault=0;fault<8;++fault) {
            setup(false);gtr::kind=0;observedAttacks.contact={};
            qNow=impact; physicalSampleAt=impact-1000/hz;
            physicalStroke=defenseSampleStroke=stroke;
            g_lastSwingBeganAt=stroke-222;g_lastSwingAt=wound-480;
            lastRecognizedPhysical=fault==2?stroke:stroke-222;
            row.attack=0xdbf00989836b4b5aull;row.first=wound-258;row.last=wound-16;
            auto &hand=adultGuard.hand;
            hand.trackedAt=qNow-3;hand.draw=3;hand.chain=7;
            hand.stamp.actor.epoch=4;hand.stamp.epoch=7;
            const adult_intercept::Swing swing{uintptr_t(enemy),row.attack,row.first,5,4,component,2};
            adult_intercept::Witness w{};
            w.weaponRole=3;w.valid=w.continuous=w.weaponKnown=true;
            w.generation=4;w.instance=2;w.draw=3;w.chain=7;
            w.gapCm=45.8f;w.hiltGapCm=fault==3?65.f:36.5f;
            w.heightCm=109.4f;w.aheadCm=36.4f;w.sideCm=21.1f;
            w.absoluteCos=fault==4?.98f:.84151f;
            w.previousPlayer=w.player={{56,15,114},{56,15,190}};
            if(fault==5)w.player.tip.z=31;
            if(fault==6)++hand.draw;
            if(fault==7)physicalSampleAt=impact-61;
            adult_intercept::MissedGuard attempt;
            attempt.observe(swing,w,wound,4,7);
            hp(123.5f,1.f);
            lastRecognizedPhysical=g_lastSwingBeganAt=stroke;g_lastSwingAt=wound+31;
            expect(failedGuardCarry(0,wound+94,stroke+(fault==1?413:0),"contact")==
                   (fault==0),"94 ms unreleased posture vs real return");
        }
        for(int fault=0;fault<10;++fault) {
            setup(fault==2);observedAttacks.contact={};gtr::kind=0;
            physicalSampleAt=impact-1000/hz; qNow=impact;
            physicalStroke=defenseSampleStroke=lastRecognizedPhysical=g_lastSwingBeganAt=stroke;
            g_lastSwingAt=wound-94;
            if(fault==3)combat_style::failedDefenseProtection=false;
            if(fault==4)hitAtt=other;
            if(fault==5)physicalSampleAt=impact-61;
            const bool repeated=fault!=1;
            if(repeated)combat_style::oscillationAt=impact-47;
            hp(35,fault==6?35:1);
            hitAtt=enemy;combat_style::oscillationAt=0;
            if(fault==7)++regGen[0];
            if(fault==8)++g_drawnAt;
            const u64 id=fault==9?impact+81:stroke;
            expect(failedGuardCarry(0,wound+125,id,"request")==(!fault),"repeat expired before same pass");
            expect(!failedGuardCarry(0,wound+125,impact+81,"request"),"new pass scores");
            expect(!failedGuardCarry(1,wound+125,id,"contact"),"different opponent");
            expect(!failedGuardCarry(0,wound-1,id,"delivery"),"queued before damage");
            expect(!failedGuardCarry(0,wound+281,id,"contact"),"same-pass repeat expiry");
            for(auto elapsed:{219,234,235,250}) {
                expect(interruptedPass(0,wound+elapsed,id,true)==(fault<=1),"duelist at floor height");
                expect(!interruptedPass(0,wound+elapsed,impact+93,true),"fresh downed hit");
                expect(!interruptedPass(1,wound+elapsed,id,true),"different low target");
            }
            if(fault==7)--regGen[0];
            if(fault==8)--g_drawnAt;
        }
    }
}
int main(){
    for(bool classic:{false,true}){
        for(int kind:{0,1}){
            gtr::kind=kind;
            for(int hz:{30,45,60,72,80,90,120,144,165,240}){
                setup(classic);
                physicalSampleAt=pass+(1000+hz/2)/hz;
                qNow=physicalSampleAt+3;
                hp();
                expect(gated(),"1:04 reversal already active at HP loss");
                expect(gated(),"same injury still binds after the first contact query missed");
                expect(!failedGuardCarry(1,wound+47,pass,"test"),"other actor");
                expect(!failedGuardCarry(0,wound+1,pass+1,"test"),"new immediate counter");
                expect(!failedGuardCarry(0,wound+47,earlier,"test"),"earlier pass");
                expect(!failedGuardCarry(0,wound-1,pass,"test"),"queued pre-injury hit");
                expect(!failedGuardCarry(0,wound+121,pass,"test"),"expires");
                expect(!failedGuardCarry(0,0,pass,"test"),"no contact time");
                ++regGen[0];expect(!gated(),"registry reused");--regGen[0];
                ++g_drawnAt;expect(!gated(),"new draw");--g_drawnAt;
                ++fp::rigEpoch;expect(!gated(),"rig replaced");--fp::rigEpoch;
                ++g_renderEpoch;expect(!gated(),"new world");--g_renderEpoch;
                physicalStroke=pass+47;
                expect(gated(),"original queue still refers to interrupted pass");
                physicalStroke=pass;
            }
        }
        // The weapon was struck on the very tick of HP loss. Controller
        // time ran 34 ms ahead of the game. The reversal started only 5 ms
        // later but was recognized at +109 ms and hit at +141 ms.
        constexpr u64 oldPass=wound-154, recoilPass=wound+39;
        auto crossedAtImpact=[&](){
            setup(classic);contact.stroke=oldPass;contact.at=wound;
            physicalStroke=defenseSampleStroke=oldPass;physicalSampleAt=wound+20;
            qNow=wound+34;g_lastSwingBeganAt=oldPass;g_lastSwingAt=wound-125;
        };
        for(int kind:{0,1}){
            gtr::kind=kind;
            for(int hz:{30,45,60,72,80,90,120,144,165,240}){
                for(u64 offset:{0ull,34ull,17000ull}){
                    crossedAtImpact();qNow=wound+offset;physicalSampleAt=qNow-(1000+hz/2)/hz;
                    const u64 src=qNow-188, next=qNow+5;
                    contact.stroke=src;physicalStroke=defenseSampleStroke=g_lastSwingBeganAt=src;
                    hp(25,1);
                    physicalStroke=defenseSampleStroke=g_lastSwingBeganAt=next;g_lastSwingAt=wound+109;
                    expect(failedGuardCarry(0,wound+141,next,"contact"),"impact reversal carried through delayed recognition");
                    expect(failedGuardCarry(0,wound+141,next,"delivery"),"same reversal on queued delivery");
                    expect(!failedGuardCarry(1,wound+141,next,"contact"),"other enemy stays hittable");
                    expect(!failedGuardCarry(0,wound+152,next+25,"contact"),"one reversal only");
                    expect(!failedGuardCarry(0,wound+190,next,"contact"),"no general post-damage lock");
                    ++g_drawnAt;expect(!failedGuardCarry(0,wound+141,next,"request"),"no carry across redraw");--g_drawnAt;
                }
            }
        }
        const auto keep=[&](const char* msg){hp();expect(!failedGuardCarry(0,wound+141,recoilPass,"test"),msg);};
        for(int phase:{0,1,2})for(bool moving:{false,true}){
            gtr::livePhase=phase;
            crossedAtImpact();observedAttacks.contact={};
            if(!moving)defenseSampleStroke=0;
            steelSample();
            expect(phase || !observedAttacks.contact.next,"inactive steel cannot reopen the attack");
            hp(25,1);
            expect(failedGuardCarry(0,wound+141,recoilPass,"request"),"last steel sample survives phase exit and stop at reversal");
            expect(!failedGuardCarry(0,wound+4,oldPass,"request"),"committed original cut stays live");
            crossedAtImpact();observedAttacks.contact={};steelSample(1.f);keep("no slow contact");
            crossedAtImpact();observedAttacks.contact={};steelSample(4.f,5.f);keep("no glance");
            crossedAtImpact();observedAttacks.contact={};steelSample(4.f,44.f,true);keep("no lesson");
            crossedAtImpact();observedAttacks.contact={};row.last=wound-66;steelSample();keep("no expired poll");
            crossedAtImpact();observedAttacks.contact={};steelSample();++row.owner.instance;++row.liftOwner.instance;
            keep("steel cannot transfer to another instance");
            crossedAtImpact();observedAttacks.contact={};steelSample();++g_drawnAt;g_drawnAt=wound+1;
            keep("steel cannot transfer to later draw");g_drawnAt=wound-2500;
        }
        gtr::livePhase=1;
        crossedAtImpact();contact={};keep("no crossing, ordinary trade");
        crossedAtImpact();contact.at=wound-54;keep("earlier brush cannot veto a new strike");
        crossedAtImpact();contact.actor=other;keep("must be the attacking weapon");
        crossedAtImpact();contact.occurrence++;keep("wrong combo blow");
        crossedAtImpact();contact.instance++;keep("wrong native attack instance");
        crossedAtImpact();g_lastSwingAt=first-1;keep("pre-existing committed offense");
        crossedAtImpact();row.nativePerfect=wound;keep("perfect parry stays open");
        crossedAtImpact();combat_style::failedDefenseProtection=false;keep("setting off");
        crossedAtImpact();hp();expect(!failedGuardCarry(0,wound+141,qNow+64,"test"),"fresh counter inside 141 ms");
        crossedAtImpact();hp();expect(!failedGuardCarry(0,wound-1,recoilPass,"test"),"already queued before taking damage");
        crossedAtImpact();hp(25,25);expect(!failedGuardCarry(0,wound+141,recoilPass,"test"),"no damage confirmed");
        crossedAtImpact();physicalSampleAt=qNow-101;keep("no inheritance from tracking loss");
        physicalStroke=defenseSampleStroke=g_lastSwingBeganAt=pass;g_lastSwingAt=wound;
        physicalSampleAt=pass+17;qNow=pass+22;
        const auto reject=[&](const char* msg){hp();expect(!gated(),msg);};
        setup(classic);hp(160,160);expect(!gated(),"no HP loss");
        setup(classic);hp(60,160);expect(!gated(),"healing");
        setup(classic);hp(160,60,0x60000041);expect(!gated(),"spawn adjustment");
        setup(classic);injecting=true;reject("own record");injecting=false;
        setup(classic);parryReplay=true;reject("replayed hit");parryReplay=false;
        setup(classic);t_tick=4;reject("not on tick thread");t_tick=5;
        setup(classic);combat_style::failedDefenseProtection=false;reject("disabled");
        setup(classic);g_mythStandoff=true;reject("standoff");g_mythStandoff=false;
        setup(classic);fp::rigKind=634;reject("child");fp::rigKind=655;
        setup(classic);g_playFlat=true;reject("flat");g_playFlat=false;
        setup(classic);vrin::third=true;reject("third person");vrin::third=false;
        setup(classic);living=false;reject("dead attacker");living=true;
        setup(classic);gtr::ph[0].def=0;reject("not melee");gtr::ph[0].def=6;
        setup(classic);gtr::kind=2;reject("unparryable");gtr::kind=1;
        setup(classic);row.nextWindup=true;reject("new attack");
        setup(classic);row.nativeBlock=wound;reject("committed block");
        setup(classic);row.nativeParry=wound;reject("committed parry");
        setup(classic);row.nativePerfect=wound;reject("committed perfect");
        setup(classic);contact={};row.offer(10,wound-16,pass);reject("offer alone");
        setup(classic);contact.occurrence++;reject("old combo contact");
        setup(classic);contact.attack++;reject("other move");
        setup(classic);contact.instance++;reject("other instance");
        setup(classic);contact.at=wound-96;reject("stale steel");
        setup(classic);contact.actor=other;reject("different steel");
        setup(classic);contact.hurt=true;reject("another injury is not steel");
        setup(classic);row.owner.generation++;row.liftOwner.generation++;reject("actor respawned before callback");
        setup(classic);regBornAt[0]=wound-10;reject("slot repopulated after wind-up");regBornAt[0]=wound-2000;
        setup(classic);hitAtt=other;std::swap(reg[0],reg[1]);hp();
        std::swap(reg[0],reg[1]);expect(!gated(),"other actor caused HP loss");hitAtt=enemy;
        setup(classic);physicalStroke=earlier;defenseSampleStroke=earlier;hp();
        physicalStroke=pass;defenseSampleStroke=pass;expect(!gated(),"later recognition cannot inherit injury");
        setup(classic);hitAtt=other;reject("different source");hitAtt=enemy;
        setup(classic);g_lastSwingAt=first-1;reject("offense already underway");g_lastSwingAt=wound;
        setup(classic);defenseSampleStroke=0;reject("stationary controller");defenseSampleStroke=pass;
        setup(classic);qNow=pass+95;physicalSampleAt=pass+90;reject("old pre-impact pass");
        setup(classic);contact.stroke=pass;hp();expect(gated(),"same pass met the weapon");
        physicalSampleAt=pass+17;qNow=pass+22;
        setup(classic);contact={};auto& r=adultGuard.rows[0];
        r.last.swing={uintptr_t(enemy),key,first,5,4,component,2};
        r.last.known=true;r.last.at=qNow-16;
        r.last.hand.trackedAt=qNow-24;r.last.hand.draw=adultGuard.hand.draw=3;
        r.last.hand.stamp.actor.epoch=4;r.last.hand.stamp.epoch=7;
        r.result.valid=r.result.weaponKnown=r.result.continuous=true;
        r.result.approachAt=qNow-76;r.result.hiltGapCm=15.1f;r.result.absoluteCos=.656f;
        hp();expect(gated()==!classic,"paired guard evidence only in realism");
    }
    duel();
    rematches();
    std::printf("verified failed-defense callback and pass attribution, %d checks passed\n",checks);
}
'''
cpp=args.out/'failed-defense.cpp'
cpp.write_text(preamble+adapter+'\nvoid healthCallback(u8* ch,u8* d,float before,float after){\n'+hook+'\n'+test,encoding='utf8')
exe=args.out/'failed-defense.exe'
subprocess.run([str(args.compiler/'clang++.exe'),'-std=c++17','-O2','-static','-I'+str(src),
                str(cpp),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)

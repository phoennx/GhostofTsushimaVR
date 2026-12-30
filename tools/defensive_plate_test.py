"""Replay physical shield lifts against the shipping outgoing decision and plate gate."""
import argparse
import subprocess
from pathlib import Path

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument("--compiler", required=True, type=Path)
parser.add_argument("--output", type=Path, default=root / "build/defensive-plate")
args = parser.parse_args()
args.output.mkdir(parents=True, exist_ok=True)
source = (root / "mod/src/gotvr.cpp").read_text(encoding="utf-8")


def between(start, end):
    i = source.index(start)
    return source[i:source.index(end, i + len(start))]


fixture = r'''
#include "combat_style.h"
#include <atomic>
#include <cassert>
#include "combat_policy.h"
#include "defensive_raise.h"
#include "dodge_recovery.h"
#include "guard.h"

#define main shield_test_main
#include "shield_contact_test.cpp"
#undef main
namespace playback {
using u8=unsigned char;
using u64=uint64_t;
using guard_focus::Read;
struct {int xr=4;float unitsPerM=100;} g_cfg;
struct Control {
    bool forward=false,lesson=false,heavy=false,opened=false,perfect=false,parried=false,khotun=false;
    bool dodge=false,rearmed=false,changed=false,view=true,meleeWu=true,before=false;
    int hz=0,rig=655,slot=0,aph=1,kind=0;
    Read focus=Read::Hero;
    u64 age=453,obs=12,timing=0;
} state;
int reject=0,settled=0,nDeflectDrops=0;
struct { void rejectStroke(int,u64,u64){++reject;} } core;
struct BladeDelivery { BladeDelivery(u64,u64){} };
void settleBlade(int){++settled;}
combat_contact::BladePass physicalPass{};
namespace fp { std::atomic<int> rigKind{655}; }
namespace vrin { bool manualThird(){return false;} }
float clashCm=18.f;
uint32_t windupMsFor(u64){return 900;}
namespace gtr {
int dueMs=200,dueDiv=4;
namespace icpt { bool on=true; }
bool adultGuardView(u8*){return state.view;}
int kindOf(u8*,u64* key){*key=54321;return state.kind;}
}
bool ordinaryDamageGateEnabled(){return true;}
bool adultBladeDefense(u8*,bool=false){return true;}
int shieldId(int){return 11;}
int clsOf(u8*){return 14;}
bool activityBody(){return false;}
Read guardFocus(u8*,bool=false){return state.focus;}
bool ppCutOk(u8*){return state.perfect;}
bool khotunDefFree(u8*){return state.khotun;}
bool dodgeFlankOpen(u8*,u64){return state.dodge;}
bool g_playFlat=false,parryOn=true,g_atkInvuln=true;
std::atomic<bool> g_mythStandoff=false,g_mythNoHits=false,g_flatRender=false,g_ghOn=false;
gdg::ParOpen opened{};
gdg::ParOpen& parOf(u8*){return opened;}
int g_parOpenMs=4000,g_parOpenHits=2,pcMode=3;
namespace eg { bool perfectOpen(u8*,u64){return state.perfect;} int ppNoGuardMs=2000; }
bool receiptOpensPlate(u8*,u64,int){return false;}
bool guardApplies(const char*,bool){return true;}
struct AttackBookGuard{};
struct {combat_contact::EnemyAttack rows[1];} observedAttacks;
alignas(8) u8 actor[0x1000],weapon[0x900],weapon2[0x900],ai[0x900];
u8* reg[]={actor};u64 regBornAt[]={9000};unsigned regGen[]={2};
combat_contact::AttackOwner adultAttackOwner(u8*,const u8* component,bool=false){return {component,2,4,1,2,42};}
bool readable(const void*x,size_t){return x;}
const char* enemyLabel(u8*){return "test";}
#define logf(...) (void)0
enum class Route { Lift, Plate, Pass };
Route trial(){
    *reinterpret_cast<u8**>(actor+0x9c8)=ai;
    *reinterpret_cast<u8**>(ai+0x570)=state.changed?weapon2:weapon;
    opened={};
    if(state.opened)gdg::parNote(opened,actor,12345,9200,1);
    physicalPass={};physicalPass.id=4000;physicalPass.rearmed=state.rearmed;
    fp::rigKind=state.rig;
    int j=0,k=0,i=0;
    melee::Hit h[1]{};h[0].target=melee::bodyOwnerId(0,regGen[0]);h[0].stroke=4000;
    h[0].shieldSlot=state.slot;
    bool targetingLesson=state.lesson,heavy=state.heavy;
    bool checkBrush=false,checkDefensePass=false,incomingMelee=false,liftOnPlate=false,meleeWu=state.meleeWu;
    u64 previousOpeningAt=0,previousOccurrence=0;
    int aph=state.aph;
    bool parriedOpen=state.parried;
    combat_contact::LateIntercept guardProbe{};
    const bool ownsStroke=physicalPass.recognizedPass && !physicalPass.rearmed;
    struct {u64 load()const{return 0;}}g_lastSwingAt,g_lastSwingBeganAt;
    float bladeGapCm=0,wD=62;
    const float atCm=27.f;
    melee::V3 gd{},tip{6,18,72};
    melee::Target* tg=nullptr;int nt=0;
    const auto stopLifting=[](int j,const melee::Hit& h,auto*,int,const auto&,const auto&,bool,u64 now,u64){
        core.rejectStroke(h.target,h.stroke,now);settleBlade(j);
    };
    atk::Cfg acfg{};acfg.minTravelCm=14.f;
    bool wOk=true;
    u64 touchTick=10000,tpo=touchTick+state.timing,now=4060,wu=state.age,windupBegan=touchTick-wu;
    atk::Intent intent{};intent.n=4;intent.lastNow=now;intent.motionAt=4000;
    for(int l=0;l<4;l++){
        intent.tms[l]=4000+20*l;
        intent.grip[l]={0,0,-40.f+4*l};intent.tp[l]={0,0,-28.f+8*l};
    }
    shield_impact::Witness saved{};
    if(state.hz){
        auto t=::enemy();
        t.id=h[0].target;t.stroke=4000;t.swingAt=4000;
        if(state.slot!=17){
            const float y=state.slot==18?64.f:10.f,z=state.slot==18?41.f:17.f;
            const float b[]={-2.f,-y,-z,1.f,6.f,y,z,1.f};
            native::put(native::definition+0x330,state.slot);
            native::put(native::definition+0x290,b);t.shield=native::read();
        }
        t.shield.center.z=115+t.shield.radius.z;
        assert(t.shield.slot==state.slot);
        melee::Core sweep{};
        bool found=false;
        intent={};
        for(int l=0;l<50;l++){
            const int dt=(l*1000+state.hz/2)/state.hz;
            now=4000+dt;
            const float z=67+dt*.55f;
            const auto e=::blade(55,z);
            atk::V3 hands[]={{0,0,0},{55,-65,z-150.f}};
            intent.step(now,{55,65,z-150.f},hands,false,0,{},true,false,true);
            if(!::step(sweep,now,e,t,h[0]))continue;
            saved=shield_impact::sample(h[0],t.shield,e.guard,100,2,1,1);
            assert(saved.slot==state.slot && defensive_raise::measure(intent,now,h[0].stroke).raised);
            // An 800 ms old parry releases the original 300 ms protection.
            assert(!combat_policy::adultDroppedTouch(touchTick,9200,9200,10,
                touchTick-dt,touchTick-10,300,200,500,false,touchTick-dt,9200,false));
            found=true;break;
        }
        assert(found);
    }
    if(state.forward){
        for(int l=0;l<intent.n;l++){
            intent.grip[l]={0,5.f*l,-36};intent.tp[l]={0,5.f*l,-15};
        }
    }
    auto& a=observedAttacks.rows[0];
    a={};a.actor=actor;a.attack=54321;a.first=state.before?9980:windupBegan;
    a.last=touchTick-state.obs;a.owner=adultAttackOwner(actor,weapon);
    if(state.parried)a.nativeParry=9990;
    reject=settled=nDeflectDrops=0;
    for(int q=0;q<1;q++){
''' + between('            const bool defender = !heavy && !targetingLesson', '            // 0.18.91')
fixture += between('            const bool firstThreat=checkBrush', '            const bool inAtk = pcMode')
fixture += between('            const bool stoppedCut=defender', '            if (prot) {')
fixture += between('            // A body may enter reach before', '            const bool sameStrokeClash')
fixture += r'''
        const bool kill=false;
        const char* src="katana";
        const int shieldSlot=h[k].shieldSlot;
        const u64 feedbackAt=touchTick;
        struct {int shieldSlot;shield_impact::Witness plate;} R{shieldSlot,saved};
''' + between('              if(R.shieldSlot)R.plate.defensiveLift=', '              if(!targetingLesson && strikeKind!=2)') + r'''
        const shield_impact::Witness* plate=shieldSlot?&R.plate:nullptr;
''' + between('    const bool shieldContact=shieldSlot','    // A clean evasion') + r'''
        return physicalShield?Route::Plate:Route::Pass;
    }
    assert(reject==1 && settled==1 && nDeflectDrops==1);
    return Route::Lift;
}
namespace cbt {
struct {int shieldSlot;shield_impact::Witness plate;} q[3]{};
int qn=3;
}
bool stepSuppressed(int firstFeedbackContact){
''' + between('            bool liftingOnShield=false;', 'if (!liftingOnShield && cbt::lungeOn') + r'''
    return liftingOnShield;
}
void run(){
    cbt::q[1].plate.defensiveLift=true;
    assert(!stepSuppressed(0)); // stale witness on a recycled non-plate request
    cbt::q[1].shieldSlot=17;
    assert(stepSuppressed(0) && stepSuppressed(1)); // low-target assist precedes this plate
    assert(!stepSuppressed(2) && !stepSuppressed(-1)); // outside this feedback batch
    cbt::q[1].plate.defensiveLift=false;
    assert(!stepSuppressed(0)); // real strikes keep normal assistance
    for(int slot:{17,18,56})for(int hz:{24,30,36,45,60,72,80,90,120,144}){
        state={};state.slot=slot;state.hz=hz;
        assert(trial()==Route::Plate);
        state.opened=true;assert(trial()==Route::Plate);
        state.parried=true;assert(trial()==Route::Pass);
        state.parried=false;state.perfect=true;assert(trial()==Route::Pass);
        state.perfect=false;state.focus=Read::Other;assert(trial()==Route::Pass);
    }
    state={};
    auto expect=[](Route expected){assert(trial()==expected);state={};};
    expect(Route::Lift);
    state.focus=Read::Unknown;expect(Route::Lift);
    state.focus=Read::Other;expect(Route::Pass);
    state.lesson=true;expect(Route::Pass);
    state.rig=634;expect(Route::Pass);
    state.aph=0;expect(Route::Pass);
    state.aph=2;expect(Route::Lift);
    state.meleeWu=false;expect(Route::Pass);
    state.khotun=true;expect(Route::Pass);
    state.perfect=true;expect(Route::Pass);
    state.parried=true;expect(Route::Pass);
    state.opened=true;expect(Route::Lift);
    state.changed=true;expect(Route::Pass);
    state.timing=16;state.age=60;expect(Route::Lift);
    state.kind=2;expect(Route::Pass);
    state.obs=180;expect(Route::Pass);
    state.before=true;state.focus=Read::Unknown;expect(Route::Pass);
    state.before=true;expect(Route::Lift);
    state.view=false;expect(Route::Pass);
    state.dodge=true;expect(Route::Pass);
    state.heavy=true;expect(Route::Pass);
    state.rearmed=true;expect(Route::Pass);
    state.forward=true;expect(Route::Pass);
    state.forward=state.opened=true;state.slot=17;expect(Route::Pass);
}
} // namespace playback
int main(){
    playback::run();
    std::puts("PASS 150 physical shield crossings at 24-144 Hz and 24 lift/counter cases");
}
'''
cpp = args.output / "defensive-plate.cpp"
exe = args.output / "defensive-plate.exe"
cpp.write_text(fixture, encoding="utf-8")
subprocess.run([str(args.compiler / "clang++.exe"), "-std=c++17", "-O2", "-static",
                "-I", str(root / "mod/src"), "-I", str(root / "tools"),
                str(cpp), "-o", str(exe)], check=True)
subprocess.run([str(exe)], check=True)

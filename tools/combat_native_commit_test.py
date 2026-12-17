"""Exercise the deployed combat adapters with native objects and outcomes in memory."""
import argparse
import subprocess
from pathlib import Path

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument("--compiler", required=True, type=Path)
parser.add_argument("--output", required=True, type=Path)
args = parser.parse_args()
args.output.mkdir(parents=True, exist_ok=True)
source = (root / "mod/src/gotvr.cpp").read_text(encoding="utf-8")


def between(first, last):
    return source[source.index(first):source.index(last, source.index(first))]


# Former near-body and direct-contact routes could both queue an untargeted
# native attack. A moving zero-health body must have no route to that press.
assert "crawlFinisher" not in source
assert "!alive(reg[i]) || !hostile(i)" in between("static int vrBlade(", "if (nt < 16 && !dog && shieldCapsule")

native_block=between("if (v == gdg::V_BLOCK) { settleBlade(i);","if (v == gdg::V_MISS)")
assert "guardImpact(en,feedbackAt,eg::rumble,true,ctc,true)" in native_block and "queueSilentClash" not in native_block
assert "droppedClang" not in source and "clash_audio_output" not in source
assert "PlaySoundW" not in between("namespace sfx {", "static u64 lastBlowAt")

frame=between("static void combatFrame(bool bOk", "const bool heavy = cbt::intent.heavyReady();")
assert frame.index("earlyResult=cbt::vrBlade") < frame.index("else afterSwingContact(action,hb);")
assert "cbt::gdw::onSwing(" in between("static void afterSwingContact(const SwingAction& action,const float *hb){","static void impactCue(")
finish=between("static void finishBladeContact(){","static void trainingFrame(")
assert finish.index("cbt::judgeBlade(")<finish.index("afterSwingContact(response.action,hb);")
assert "vrin::guardButtonUntil=0" in between("static void noteBladeContact(", "static melee::Core core;")

fixture = r'''
#include <windows.h>
#include <atomic>
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <cmath>
#include <vector>
#include "game_layout.h"
#include "chain_prompt.h"
static std::atomic<uint64_t> c_present{};
#include "combat_contact_identity.h"
#include "combat_policy.h"
#include "parry_recovery_walk.h"
#include "blade_clash_policy.h"
#include "guard.h"
#include "defense_recoil.h"
#include "sword.h"
using u8=unsigned char; using u32=uint32_t; using u64=uint64_t;
alignas(16) static u8 jin[0x2000], enemy[0x2000], second[0x2000], playerAI[0x2000], enemyAI[0x2000], combat[0xb00], incoming[0xb00], result[0x300], cache[0x300];
static u8 *g_base=nullptr;
static bool readable(const void *p,size_t){return p!=nullptr;}
static u64 tick=1000;
#define GetTickCount64() tick
namespace fp {
static std::atomic<int> rigKind{655};static std::atomic<u64> rigEpoch{5};static u8 *node=jin;static int nJ=655;
static u8 *heroPtr(){return jin;}
static avatar_rig::Owner rigOwner(const u8 *nd,int count){return {(uintptr_t)nd,rigEpoch.load(),count};}
struct SwordPub {avatar_rig::Owner owner{};int state=0;bool twoHand=false;float twoW=0;};
static bool drawn=true;
static int swordSnapshot(SwordPub &held){held={rigOwner(node,nJ),drawn?sword::S_DRAWN:sword::S_SHEATHED};return 0;}
}
static defense_recoil::Mailbox g_defenseRecoil;
static std::atomic<bool> g_feedbackTrial{false};
static defense_recoil::Confirmations g_defenseConfirmations;
static defense_recoil::TrackedBlade g_recoilBlade;
static defense_recoil::EnemyMotion g_recoilEnemy;
static struct {float unitsPerM=100;} g_cfg;
static bool rdF3(u8 *actor,float *v){if(actor!=jin&&actor!=enemy&&actor!=second)return false;v[0]=actor==jin?0.f:100.f;v[1]=v[2]=0.f;return true;}
static std::atomic<int> g_mythStandoff{},g_ghOn{};
static std::atomic<u64> adultGuardPress{},g_jinActAt{},fbUntil{},ppAt{},g_plainTurnAt{},parAt{};
static std::atomic<u64> g_mode16At{},g_jinActStopAt{},g_jinActId{};
static std::atomic<u32> g_renderEpoch{};
static std::atomic<int> g_jinMode{1};
static std::atomic<u8*> g_jinAct{};
static parry_recovery_walk::Witness observedWitness;
static void witnessRecovery(const parry_recovery_walk::Witness &w){observedWitness=w;}
static std::atomic<u8*> fbEn{},ppAtt{},g_plainTurnAtt{},parAtt{};
static int g_turnGamePlain=1,nTurnGamePlain=0,ripOn=1;
static std::atomic<u64> nativeTurnMeleeAt{},ripAt{},swingLastSL{}; static std::atomic<u8*> ripAtt{};
static const char* enemyLabel(const void*){return "test opponent";}
static void logf(const char*,...){}
static gdg::Cfg cfg;static gdg::Tel tel;
static bool enemyGuard=false;
static bool g_playFlat=false,injecting=false,parryReplay=false,scripted=false;
static bool activityBody(){return scripted;}
static constexpr int NR=2;static u8 *reg[NR]={enemy,second};static u32 regGen[NR]={9,12};static u64 regBornAt[NR]={1,1};
static std::atomic<u8*> helperEnemy{}; static std::atomic<int> helperSlot{-1};
static std::atomic<u32> helperGeneration{}; static std::atomic<u64> helperScene{},helperButtonEnd{};
namespace gtr { static bool secondGuard=false; int enemyGuardNow(u8 *e){return (e==enemy && enemyGuard) || (e==second && secondGuard);} }
// The child observer has its own production chooser and cache replay. This
// guard test verifies its boundary still forwards the game's selection once.
namespace trainingNative {
struct Choice {void cacheTest(bool) {assert(false);}};static Choice *writingChoice=nullptr;
static unsigned forwarded=0;
template<class Native> static void observeReturnedChoice(u8*,u8*,u8**,bool,Native choose){++forwarded;choose();}
}
'''
pad=(root/"mod/src/vrinput.h").read_text(encoding="utf-8")
fixture += "namespace pad { enum : u32 { XB_X=0x4000 }; static std::atomic<int> bowHeld{0}; static bool manualThird(){return false;}\n"
fixture += pad[pad.index("static std::atomic<u32> forceMask"):pad.index("static std::atomic<u32> blockMask")]
fixture += pad[pad.index("static std::atomic<u64> lSecAt"):pad.index("static void beginAssn(")]
fixture += "}\nnamespace vrin = pad;\n"
fixture += between("static combat_contact::AttackBook observedAttacks;", "static DefStream g_defStream;")
fixture += "namespace defenseHapticFixture {\n"
fixture += between("struct DefStream {","static combat_contact::AttackBook observedAttacks;")
fixture += r'''
namespace hapx {enum{PARRY=1,BLOCK=2};static int last=0,count=0;static void play(int kind,float){last=kind;++count;}}
static float parryRumble=1;static u64 nImpactHap=0;static bool enemyAlive=true;
static bool alive(u8*){return enemyAlive;}
'''
fixture += between("static void defStreamHap(DefStream &d, u64 t)", "static void defStreamBegin(")
fixture += "}\n"
fixture += between("using PrepareFn=", "static bool chainRead(")
# Test the actual post-compose/dispatch boundary. Only the verified native
# callback sequence and the existing downstream health handler are modeled.
fixture += r'''
static int zeroCalls=0;
static bool dropWanted(u8 *who,u8 *msg){
    return who!=jin && *(u8**)(msg+0x48)==jin && gdg::dropWindow(tel,tick,cfg,g_jinActAt.load());
}
static bool zero(u8*,u8 *msg){++zeroCalls;for(int i=0;i<5;++i)*(float*)(msg+0x94+4*i)=0;return true;}
'''
fixture += between("static bool retireComposed(u8 *record,u8 *message) {","// A native block can present")
fixture += "namespace gdw { using ::retireComposed; }\n"
fixture += between("struct GuardHitDispatch {","using ComposeHitFn=")
fixture += between("static void readCommittedDefense(u8 *att,u64 now) {", "static void parryImpactTick()")
fixture += r'''
namespace reactionFixture {
static bool on=false;
static int kindOf(u8*){return 0;}
static const char *kindStr(int){return "";}
static int nextState=3,calls=0;
static void oParried(u8 *ai,int){++calls;if(ai)*(int *)(ai+0x500)=nextState;}
'''
fixture += between("static void hParried(u8 *ai, int idx) {", "namespace r6 { static void capture(")
fixture += "}\n"
fixture += r'''
namespace physicalDamage {
static constexpr int NR=3;
static unsigned regGen[NR]{4,8,12};static u8 *reg[NR]={enemy,second,jin};
static int health[NR]{100,100,100};
static bool nest=false,refuseFirst=false;
'''
fixture += between("static combat_contact::StrokeReceipts settledBlade[NR];", "static bool strikeImpl(int i, float mult, bool kill, int kind, const char *src, const float *ctc) {")
fixture += r'''
static bool strikeImpl(int i,float m,bool k,int kind,const char *src,const float *pos) {
    if (refuseFirst) {refuseFirst=false;return false;}
    if (nest) {nest=false;assert(!strike(i,m,k,kind,src,pos));assert(strike(1,m,k,kind,src,pos));}
    health[i]-=10;return true;
}
static void run() {
    { BladeDelivery delivery(2000);nest=true;
      assert(strike(0,1,false,0,"physical") && !strike(0,1,false,0,"assist"));
      assert(!strike(1,1,false,0,"shield") && health[0]==90 && health[1]==90);
      refuseFirst=true;assert(!strike(2,1,false,0,"refused") && strike(2,1,false,0,"retry")); }
    { BladeDelivery delivery(2010);assert(strike(0,1,false,0,"next swing") && health[0]==80); }
    ++regGen[0]; {BladeDelivery delivery(2000);assert(strike(0,1,false,0,"new actor"));}
}
}
namespace cbt { static u64 deliveringStroke=0; namespace sfx {static float vol=0;} namespace eg { static float vol=0.6f,rumble=1; }
namespace gtr { namespace r6 {static int g_bfxVrHook=1;} }
namespace gdw {
namespace fp {static std::atomic<u64> rigEpoch{3};}
static u64 helperStroke=0,helperScene=0;static u8 *helperEnemy=nullptr;
static std::atomic<u64> planAt{};static std::atomic<int> planCode{0};
'''
fixture += between("static bool maySupplyClash(const void *enemy,u64 stroke,u64 now) {","// at your blade's contact")
fixture += r'''
} }
namespace audioFixture {
namespace fp { using ::fp::heroPtr;static std::atomic<u64> rigEpoch{3}; }
static bool queueSilentClash(u8*,u64,const float*,bool confirmedGuard=false,u64 stroke=0);
static bool on=true,ok=true,oPost=true,accept=true,placed=true;
static void (*onWeapon)()=nullptr,(*onPlacement)()=nullptr;
static u64 lastObj,weaponObj,exemptObj;static u32 lastCue;static int posts;
static u64 jinWeaponObj(){if(onWeapon)onWeapon();return weaponObj;}
static std::atomic<u64> g_muteJinUntil{};
static bool ourSndAudible(u64 object,u64){return object==exemptObj;}
static std::atomic<u64> g_gameClangAt{},g_simTicks{50};
namespace rigidst {static std::atomic<u64> bladeAt{0};static float guard[3]{1,2,3},tip[3]{1,3,4};}
static int registerObject(u64,const char*){return 1;}
static auto pReg=registerObject;
static bool place(u64,const float*){if(onPlacement)onPlacement();return placed;}
static void volume(u64,u64,float){} static auto pVol=volume;
static u32 postRaw(u32 ev,u64 obj){++posts;lastObj=obj;lastCue=ev;return accept?1:0;}
'''
fixture += between("static constexpr u32 droppedGuardCue=", "static std::atomic<u32> evDraw")
fixture += r'''
static auto &silentClash=silentClashes[0];
static u64 latestGuardPost(){
    u64 at=0;for (auto &r:guardPosts) at=std::max(at,r.at.load());return at;
}
// Run the exact tail of the hooked PostEvent with a controlled result and completion time.
static bool ours(u64 obj){return obj==OBJ_CLASH;}
// The production swing observer returns immediately for these guard events.
// Check that assumption if the fixture is expanded to exercise other cues.
static void noteNativeLight(u32 event,u64 object,u32 playing){
    assert(!playing || (event!=0x8481183bu && event!=0xdd32780eu) || !object || ours(object));
}
template<class During> static u32 gamePost(u32 ev,u64 obj,u32 result,During during) {
    const bool learnedGuard=ev==0x05fc0af6u && !ours(obj);
    u32 fl=0,n=0,pid=0;void *cb=nullptr,*ck=nullptr,*ext=nullptr;
    auto oPost=[&](auto...){during();return result;};
'''
fixture += between("    const u32 playing=postWithGuardEvidence(ev,obj", "// ---- learning")
fixture += between("static bool queueSilentClash(u8 *enemy,u64 impact,const float *world,bool confirmedGuard,u64 stroke) {", "static std::atomic<u64> nOwnThroughMute")
fixture += r'''
}
namespace effectsFixture {
static bool g_deflectFeedback=true,g_playFlat=false;static int made=2,attempts=0;
namespace eg = cbt::eg;namespace ksnd = audioFixture;
namespace fp { using ::fp::heroPtr; using audioFixture::fp::rigEpoch; static int classId(u8*){return 0;} }
static bool rdF3(u8*,float *v){v[0]=v[1]=v[2]=0;return true;}
namespace gtr { namespace r6 {
static u8 *g_bfxTpl=enemy,*sparkPs=nullptr;static const int RVA_PSYS=0;
using FnPsys=void(*)(u8*,int);static FnPsys oPsys=nullptr;
static bool bfxMake(const char*,bool,bool *created,u64,bool=false){++attempts;*created=made==2;return made!=0;}
'''
fixture += between("struct ClashFx {","static int g_bfxJinFb=")
fixture += r'''
static bool g_parryImpact=true,g_bfxOn=true,g_bfxVrHook=true;
static std::atomic<u64> g_bfxGameAt{},g_bfxNativeParryAt{},g_bfxOursAt{},g_touchHandAt{},g_defAtk{},g_defFirst{},g_defLast{};
static std::atomic<u8*> g_defFirstAtt{};
static struct{u8 *att=nullptr;u64 resolvedAt=0;u64 atk=0,queryFirst=0,first=0;int got=0;}g_defStream;
static struct TestProof{u64 plain=0,impact=0;bool perfect=false;}defenseProof;
static TestProof attackProof(u8 *att,u64 atk,u64 first,u64 edge) {
    assert(att==g_defStream.att&&atk==g_defStream.atk&&first==(g_defStream.queryFirst?g_defStream.queryFirst:g_defStream.first)&&!edge);
    return defenseProof;
}
namespace vrin {static std::atomic<bool> blockByKatana{true};}
namespace gdw {static u8 *currentPlan=::combat;static int code=9;static bool chainRead(u8*&p,int&c){p=currentPlan;c=code;return p!=nullptr;}}
'''
fixture += between("static int g_bfxJinFb=", "static blade_clash::GuardKey nativeGuardIdentity(")
fixture += r'''
static int nGbAnim=0,nGbAnimRefused=0;static bool animation=false;
static char pbWhy[10]{};static bool blockAnim(u8*){return animation;}
static bool bfxSpawn(const char*){return false;}static bool clangNow(){return false;}
'''
fixture += between("static int gameBlockFx(u8 *en, bool anim,", "static void tick() {   // game thread")
fixture += r'''
}}
namespace hapx {enum{EBLOCK=1};static int haptics=0;static void play(int,float){++haptics;}}
static void guardImpact(u8*,u64,float g,bool,const float*){hapx::play(hapx::EBLOCK,g);}
'''
fixture += between("static void deflectFeedback(u8 *en, const float *ctc, u64 tn) {","static void request(int i, float mult, bool kill, int kind, const char *src, const float *ctc = nullptr")
fixture += r'''
}
namespace recoilFixture {
namespace gtr {namespace r6 {
'''
fixture += between("static blade_clash::GuardContacts guardEffects;", "static bool guardedWeaponPass(")
fixture += r'''
}}
static bool g_playFlat=false;
static u64 deliveringStroke=0;
static defense_recoil::Mailbox g_defenseRecoil;
static defense_recoil::TrackedBlade g_recoilBlade;
static int raises=0;
static void raiseBlockLevel(const blade_clash::GuardKey&,u64,float){++raises;}
static blade_clash::GuardKey currentGuardKey(u8 *actor,u64 at){return {actor,fp::rigEpoch.load(),deliveringStroke,at,12};}
namespace hapx {enum{EBLOCK=1};static unsigned masks=0;static void play(int,float,unsigned mask,u32){masks|=mask;}}
'''
fixture += between("static void outgoingRecoil(u8 *en,u64 touched,const float *ctc){","static void deflectFeedback(u8 *en, const float *ctc, u64 tn) {")
fixture += r'''
static void run(){
    gtr::r6::guardEffects={};
    const auto who=fp::rigOwner(fp::node,fp::nJ);
    const u64 touched=tick;
    g_recoilBlade={who,tick,{0,0,0},{0,0,70},{0,1,0}};
    const float point[]={0,0,50,400,0,0};
    fp::drawn=true;fp::rigKind=655;g_feedbackTrial=false;
    const auto rejected=[&](bool blocked,const float *ctc){
        ++deliveringStroke;guardImpact(enemy,touched,.5f,blocked,ctc);
        assert(!g_defenseRecoil.checkActive(tick));
    };
    rejected(true,point);g_feedbackTrial=true;
    fp::rigKind=634;rejected(true,point);fp::rigKind=655;
    fp::drawn=false;rejected(true,point);fp::drawn=true;
    g_playFlat=true;rejected(true,point);g_playFlat=false;
    rejected(false,point);rejected(true,nullptr);
    ++deliveringStroke;hapx::masks=0;raises=0;
    gtr::r6::touchedGuard(currentGuardKey(enemy,touched),3);
    tick+=16;guardImpact(enemy,touched,.5f,true,point,true);
    guardImpact(enemy,touched,.5f,true,point,true);
    assert(g_defenseRecoil.checkActive(tick)&&!g_defenseRecoil.active(tick)&&!hapx::masks&&raises==1);
    defense_recoil::Events e{};g_defenseRecoil.read(e);
    assert(defense_recoil::angleAt(e,who,tick).y<-.04f&&e.back().at==touched);
    puts("PASS production visual guard route: first confirmed block only, two hands already pulsed, original contact time, flat/training/missing contact/drop/disabled refused");
}
}
namespace guardInput {
static gdg::Cfg cfg; static gdg::Tel tel; static gdg::ParOpen opening;
static gdg::ParOpen &parOf(u8*){return opening;}
static bool g_telForcedDue=true,telNeedsGuard=true,g_parryImpact=true;
static int g_parOpenMs=4000; static std::atomic<u64> physicalStroke{},helperStroke{};
static combat_contact::ContactMotion bladeContact; static combat_contact::GuardRequest guardRequests[NR];
static struct {u64 swingBeganAt=0;}intent;
static struct {int cooldownMs=220,rearmMs=40;}mcfg;
static bool guardPassSettled(int,u64){return false;}static u64 qpcMs(){return tick;}
static bool bladeReaches(int,u64,float){return true;}
static u8 *telRes0;static int telCode0;
static bool chainRead(u8*&,int&){return false;}
namespace trainingNative {static bool startHeavy(u64,u32){return false;}static void noteInput(int,u64){}}
static u64 nTel=0;
namespace eg {
static bool g_stunBlock=true;
static unsigned gen[NR]{9,12};static u64 last[NR]{};static int cnt[NR]{},need[NR]{2,2},windowMs=2000;
'''
fixture += between("static u64 stunBlockHitAt(int i,u64 at) {","static int judge(int i,")
fixture += r'''
}
static void swing(u64 now,u64 strokeID,bool fbForced,int best=0,int nearby=1,int guardOwner=-1) {
    tick=now;physicalStroke=strokeID;
    gdg::TelIn in{};in.now=now;in.swing=true;in.allowed=true;in.targetGate=true;in.target=best;in.targetHp=140;
    int strikeKind=0;float bestD=210,bestA=0;
'''
fixture += between("    const u64 soon=now+400;","static bool dropWanted(u8 *ch, u8 *d) {")
fixture += r'''
static void run() {
    cfg.mode=gdg::M_GAME;cfg.pressMs=60;cfg.windowMs=900;cfg.noTelHp=0;
    pad::forceUntil=0;pad::guardButtonUntil=0;enemyGuard=false;
    swing(85085000,100,false);assert(!nTel && !pad::guardButtonUntil); // Unguarded ordinary attack.
    opening.en=enemy;opening.at=85085078;opening.generation=9;opening.guardDue=true;
    eg::last[0]=85086234;eg::cnt[0]=2;
    swing(85086359,101,true);assert(!nTel && !pad::guardButtonUntil); // Actual 125 ms recovery.
    // Dec 12, E003.2. A helper X 47 ms before contact selected assassination.
    pad::publishAssnOffers((u64)enemy,0,0,85087100,0);
    swing(85086937,102,true);assert(!nTel && !tel.at && !pad::guardButtonUntil);
    pad::publishAssnOffers((u64)second,0,0,85087100,0);
    swing(85086937,102,true);assert(!nTel && !tel.at && !pad::guardButtonUntil);
    pad::publishAssnOffers(0,0,0,0,0);
    swing(85086937,102,true);assert(nTel==1 && pad::guardButtonUntil==85086997);
    swing(85087515,103,true);assert(nTel==1); // No second native request for the same owed block.
    opening={};eg::cnt[0]=0;enemyGuard=true;swing(85088300,105,false);assert(nTel==2);
    enemyGuard=false;eg::gen[0]=8;eg::last[0]=85089000;eg::cnt[0]=2;
    swing(85089300,106,true);assert(nTel==2); // Reused enemy slot cannot inherit a flurry.
    // Dec 1: a killing contact on one actor, then X at another 94 ms later.
    // Independent swing IDs cannot turn that follow-through into a second target.
    enemyGuard=true;gtr::secondGuard=true;bladeContact.touch(131703042,131701609,enemy,regGen[0],fp::rigEpoch.load());
    swing(131701703,131703357,false,1,1,4108);assert(nTel==2);
    swing(131701921,131703570,false,1,1,-1);assert(nTel==2);
    swing(131702010,131703810,false,1,2,9);assert(nTel==2);
    swing(131702120,131703890,false,1,2,4108);assert(nTel==3);
    assert(!cancelledGuard(tel.at) && pad::forcedButtons(tick)==pad::XB_X);
    pad::publishAssnOffers((u64)second,0,0,tick+300,0);
    assert(cancelledGuard(tel.at) && !pad::forcedButtons(tick+1) && !guardedPlayerComponent(combat));
    pad::publishAssnOffers(0,0,0,0,0);
    assert(!pad::forcedButtons(tick+2));
    puts("PASS contextual X is never requested over an assassination prompt, including late offers");
    bladeContact={}; // Even before first contact, hot targets outside the blade path get no helper.
    swing(131704130,131705860,false,1,2,-1);assert(nTel==3);
    puts("PASS recorded 94 ms cross-target follow-through, ambiguous crowd and deliberate target switch");
    puts("PASS production guard input: ordinary lowered guard, 125 ms recovery, earned block, overlapping retry, guarding enemy and recycled slot");
}
}
static combat_contact::Reaction rows[]={{1,2},{1,0},{1,7},{1,9}};
static ReactionView view{}; static ActionView desc{nullptr,&view};
static u8 target[0x50]; static int wanted=2, chosen=-1; static bool sawCache=false;
template<class T>static void put(u8 *p,size_t off,T value){memcpy(p+off,&value,sizeof value);}
static void choose(u8 *,const void *v,u8 *,u64 *,u8 *,u8 *,u8 **out) {
    const auto *d=((const ActionView*)v)->definition;
    sawCache=ignoreHelperCache; chosen=d->rows[0].outcome;
    for(int i=0;i<d->count;++i)if(d->rows[i].outcome==wanted)chosen=wanted;
    *out=result;
}
static u8 *preselected=nullptr;
static void prepare(u8 *,u8 *request,u8 *,u8 *,u8 *) {
    auto *r=*(u8**)(request+0x40);
    preselected=r;
    if(r)chosen=*(int*)(r+0x28);else {u8 *out=nullptr;u64 key=17;chooseGuardAction(combat,&desc,nullptr,&key,target,nullptr,&out);}
}
'''
fixture += r'''
namespace lateFixture {
static bool g_realBlowOnly=true,g_windupThird=true,g_parryImpact=true;
static std::atomic<bool> g_flatRender{},g_mythNoHits{};
static bool alive(u8*){return true;}
static unsigned nDeflectDrops=0,released=0,returned=0;
static bool khotunDefFree(u8*){return false;}
static u32 learnedLength=1281;
static u32 windupMsFor(u64){return learnedLength;}
namespace gtr{static int dueMs=200,dueDiv=4;}
using physicalDamage::BladeDelivery;
using physicalDamage::settleBlade;
using physicalDamage::deliveringStroke;
using physicalDamage::deliveringTouch;
struct CtRec {u64 atk,queryBegan,first,at;int outcome;};
static CtRec testRecord{};
static const CtRec *ctRec(u8*){return &testRecord;}
static std::atomic<u64> g_lastSwingBeganAt{},g_lastSwingAt{},g_lastSwingBeganTick{};
static u64 pcPostDefMs=300,ppInvulnMs=40,g_freshMs=1000,realImpact=0;
static u64 recImpact(const CtRec*,u64){return realImpact;}
static bool windupOpenEnemy(u8*,u64){return false;}
static bool blowDueRec(const CtRec *r,u8 *,u64 now){
    return combat_policy::blowDue(now,r->queryBegan,learnedLength,200,4);
}
'''
fixture += "using physicalDamage::releasedTouch;\n"
fixture += between("static bool adultDefenseBlocks(u8 *en, u64 now) {","static bool noDefDropFor(int i) {")
fixture += r'''
static void unhitAskFor(int slot,u64 pass){assert(slot==0 && pass);++returned;}
static void request(int i,float mult,bool kill,int kind,const char *src,const float *c,u64 stroke,u64 at,u64 physicalBegan=0){
    assert(!i && !kill && !kind && !strcmp(src,"katana") && c && c[4]==11.f && mult==1.02f);
    if(stroke==373658726) {
        const BladeDelivery delivery(stroke,at);
        const u64 later=at+63;
        testRecord={0x5aaff71d1cecac23ULL,373652906,373652906,later,10};
        assert(blowDueRec(&testRecord,enemy,later));
        assert(!adultDefenseBlocks(enemy,later));
        auto deferred=releasedTouch.forPass(enemy,stroke,at,fp::rigEpoch.load());
        assert(deferred.early && !deferred.forPass(second,stroke,at,fp::rigEpoch.load()).actor);
        assert(!deferred.forPass(enemy,stroke,at,fp::rigEpoch.load()+1).actor);
        { const combat_contact::DeferredScope unrelated(releasedTouch,{});
          assert(adultDefenseBlocks(enemy,later));
          { const combat_contact::DeferredScope held(releasedTouch,deferred);
            assert(!adultDefenseBlocks(enemy,later));
          }
          assert(adultDefenseBlocks(enemy,later));
        }
        assert(!adultDefenseBlocks(enemy,later));
        assert(adultDefenseBlocks(second,later));
        { const BladeDelivery next(stroke+1,at);assert(adultDefenseBlocks(enemy,later)); }
        ++testRecord.queryBegan;assert(adultDefenseBlocks(enemy,later));--testRecord.queryBegan;
        realImpact=later;assert(adultDefenseBlocks(enemy,later));realImpact=0;
    } else assert((stroke==371462466 && at==371457875) || (stroke==376503336 && at==376499531));
    ++released;
}
'''
fixture += between('struct Req { int i; float mult;', ' static Req q[8];')
fixture += between('struct InterceptQueue {','static std::atomic<int> swingArmed{0};')
fixture += r'''
static void run(){
    constexpr u64 first=371455984,touch=371457875,commit=371457921,key=0x5aaff71d1cecac23ULL;
    put(playerAI,0x10b0,1);put(playerAI,0x10b8,enemy);put(playerAI,0x1644,547u);
    put(incoming,0x650,547u);put(incoming,0x678,result);put(result,0x28,10);
    for(u64 t=first;t<touch;t+=28)queryAttack(enemy,key,t);
    queryAttack(enemy,key,touch);acceptedAttack(enemy,key,10,touch);
    Req hit{0,1.02f,0,0,{0,0,0,0,11.f,0},true,regGen[0],371462466,touch};
    combat_contact::BladePass pass{};pass.id=hit.stroke;pass.recognizedPass=true;
    hit.intercept=combat_contact::LateIntercept::candidate(observedAttacks.forActor(enemy),
        enemy,key,first,touch,10,touch,pass,hit.stroke,touch-32,3.4f,8.4f,4.f);
    InterceptQueue queue{};
    assert(queue.hold(hit,touch+15) && queue.count==1);
    queue.drain(touch+31);assert(queue.count==1 && !released && !returned);
    put(playerAI,0x1644,548u);readCommittedDefense(enemy,commit);
    queue.drain(commit);assert(queue.count==1 && !returned);
    queue.drain(touch+63);queue.drain(touch+94);
    assert(!queue.count && released==1 && !returned);
    assert(queue.hold(hit,touch+15));++regGen[0];queue.drain(touch+64);--regGen[0];
    assert(!queue.count && released==1 && !returned);
    assert(queue.hold(hit,touch+15));++fp::rigEpoch;queue.drain(touch+64);--fp::rigEpoch;
    assert(!queue.count && released==1 && !returned);
    assert(queue.hold(hit,touch+15));put(playerAI,0x1644,547u);
    readCommittedDefense(enemy,commit);
    queue.drain(touch+84);queue.drain(touch+128);
    assert(!queue.count && nDeflectDrops==1 && returned==1 && released==1);
    hit.intercept={};hit.stroke++;assert(!queue.hold(hit,touch+84));
    puts("PASS native delayed parry 547, stale instance, changed owner, unconfirmed attack returned once and new pass");

    // .227: proposal 11 became 10. A light contact at 7.5 m/s
    // previously spent 71.1 HP before native instance 225 was resolved.
    // .226: instance 216 was just outside the estimated final quarter.
    auto simulate=[&](u64 start,u64 touched,u64 stamp,u64 receipt,u64 stroke,u32 expected,u32 instance,bool downgrade) {
        learnedLength=expected;
        put(playerAI,0x1644,instance);put(incoming,0x650,instance);
        for(u64 n=start;n<stamp;n+=16) {
            queryAttack(enemy,key,n);acceptedAttack(enemy,key,downgrade && n-start<312?11:10,n);
        }
        queryAttack(enemy,key,stamp);acceptedAttack(enemy,key,10,stamp);
        auto &row=observedAttacks.forActor(enemy);
        hit.touchedAt=touched;hit.stroke=stroke;
        hit.intercept=combat_contact::LateIntercept::overlap(row,enemy,key,start,stamp,touched,stroke);
        assert(hit.intercept.actor==enemy && hit.intercept.ordinaryOffer);
        const unsigned dropped=returned, sent=released;
        assert(queue.hold(hit,touched) && queue.count==1);
        Req dup=hit;dup.intercept={};
        Req order[]={dup,hit};InterceptQueue::preferContact(order,2);
        assert(order[0].intercept.actor && !order[1].intercept.actor);
        assert(queue.hold(dup,touched) && queue.count==1);
        ++dup.stroke;assert(!queue.hold(dup,touched));
        --dup.stroke;dup.i=1;dup.gen=regGen[1];assert(!queue.hold(dup,touched));
        queue.drain(receipt-1);
        assert(queue.count==1 && returned==dropped && released==sent);
        readCommittedDefense(enemy,receipt);
        // Simulate a newer windup before a slow game tick drained contact.
        if(downgrade) { row.startWindup(receipt+1);queryAttack(enemy,key,receipt+1); }
        queue.drain(receipt+32);
        assert(!queue.count && returned==dropped+1 && released==sent);
        assert(physicalDamage::bladeClaimed(0,stroke) && !physicalDamage::bladeClaimed(1,stroke));
        assert(!physicalDamage::bladeClaimed(0,stroke+1));
    };
    simulate(373652906,373654093,373654093,373654156,373658726,1617,216,false);
    simulate(376498328,376499531,376499515,376499562,376503336,1263,225,true);

    // A hit near a prediction may only be canceled by a matching receipt.
    // A different actor and an early cut must get through unaffected.
    hit.intercept={enemy,key,376498328,true};
    hit.i=0; hit.gen=regGen[0];hit.stroke=376503336;hit.touchedAt=376499531;
    for(auto &e:nativeTurns)e={};
    observedAttacks={};
    for(u64 a=376498328;a<=376499515;a+=30)queryAttack(enemy,key,a);
    queryAttack(enemy,key,376499515);acceptedAttack(enemy,key,10,376499515);
    assert(queue.hold(hit,376499531));
    nativeDefenseEvidence(second,10,376499562);
    queue.drain(376499593);assert(queue.count==1);
    queue.drain(376499594);queue.drain(376499800);
    assert(!queue.count && released==2);
    hit.intercept.first=376499531-719;learnedLength=1412;
    assert(!queue.hold(hit,376499531));
    // No receipt. The 63 ms timeout must not shift an early contact
    // into the due window by itself. No accepted offer after this touch.
    observedAttacks={};
    for(u64 n=373652906;n<373654093;n+=16)queryAttack(enemy,key,n);
    queryAttack(enemy,key,373654093);acceptedAttack(enemy,key,10,373654093);
    learnedLength=1617;
    hit.intercept={enemy,key,373652906,true};
    hit.touchedAt=373654093;hit.stroke=373658726;
    assert(queue.hold(hit,hit.touchedAt));
    queue.drain(hit.touchedAt+63);assert(!queue.count && released==3 && !releasedTouch.actor);
    // .229: the mod delivered 86.6 damage in spite of an ordinary response
    // at +703 ms. There was no committed result, and no perfect counter.
    {
        constexpr u64 first=380992703,atk=0xb345122913721652ULL,stamp=380993343,passId=380998135;
        observedAttacks={};
        for(u64 n=first;n<stamp;n+=16){queryAttack(enemy,atk,n);acceptedAttack(enemy,atk,10,n);}
        queryAttack(enemy,atk,stamp);acceptedAttack(enemy,atk,10,stamp);
        auto &row=observedAttacks.forActor(enemy);
        Req h2=hit;h2.stroke=passId;h2.touchedAt=stamp;
        h2.intercept=combat_contact::LateIntercept::overlap(row,enemy,atk,first,stamp,stamp,passId);
        assert(h2.intercept.actor==enemy && h2.intercept.ordinaryOffer);
        learnedLength=927;
        const unsigned before=returned;
        assert(queue.hold(h2,stamp) && queue.count==1);
        for(u64 n:{stamp+16,stamp+32,stamp+47,stamp+63}){
            queryAttack(enemy,atk,n);acceptedAttack(enemy,atk,10,n);
            queue.drain(n);
            if(n<stamp+63) assert(queue.count==1 && returned==before);
        }
        assert(!queue.count && released==3 && returned==before+1);
        assert(physicalDamage::bladeClaimed(0,passId) && !physicalDamage::bladeClaimed(1,passId));
        assert(!physicalDamage::bladeClaimed(0,passId+1) && !releasedTouch.actor);
        assert(!row.nativeParry && !row.nativeBlock && !row.nativePerfect && !row.learned);
        h2.intercept.early=true;
        assert(InterceptQueue::continuedOrdinary(h2,stamp+63));
        const auto saved=row;
        row.latestPlain=stamp;assert(!InterceptQueue::continuedOrdinary(h2,stamp+63));
        row=saved;row.latestPlain=row.last=stamp+47;assert(!InterceptQueue::continuedOrdinary(h2,stamp+63));
        row=saved;assert(InterceptQueue::continuedOrdinary(h2,stamp+117));
        row=saved;row.query(atk,stamp+64);row.offer(10,stamp+64);
        assert(!InterceptQueue::continuedOrdinary(h2,stamp+64));
        assert(!InterceptQueue::continuedOrdinary(h2,stamp+117));
        row=saved;g_windupThird=false;assert(!InterceptQueue::continuedOrdinary(h2,stamp+63));g_windupThird=true;
        g_realBlowOnly=false;assert(!InterceptQueue::continuedOrdinary(h2,stamp+63));g_realBlowOnly=true;
        row=saved;row.offer(11,stamp+63);assert(!InterceptQueue::continuedOrdinary(h2,stamp+63));
        row=saved;row.offer(9,stamp+63);assert(!InterceptQueue::continuedOrdinary(h2,stamp+63));
        row=saved;row.nativePerfect=stamp+63;assert(!InterceptQueue::continuedOrdinary(h2,stamp+63));
        row=saved;row.nextWindup=true;assert(!InterceptQueue::continuedOrdinary(h2,stamp+63));
        row=saved;row.first++;assert(!InterceptQueue::continuedOrdinary(h2,stamp+63));
        row=saved;row.query(atk,stamp+64);assert(!InterceptQueue::continuedOrdinary(h2,stamp+64));
        row=saved;row.attack++;assert(!InterceptQueue::continuedOrdinary(h2,stamp+63));
        row=saved;row.actor=second;assert(!InterceptQueue::continuedOrdinary(h2,stamp+63));
        observedAttacks={};
        puts("PASS same ordinary query renewed within the native damage window, wrong actor and perfect excluded");
    }
    queryAttack(enemy,key,376516000);acceptedAttack(enemy,key,10,376516000);
    auto &perfectRow=observedAttacks.forActor(enemy);
    auto overlap=[&](){return combat_contact::LateIntercept::overlap(perfectRow,enemy,key,376516000,376516000,
                                                                 376516031,376521261);};
    assert(overlap().actor);
    nativeDefenseEvidence(enemy,11,376516031);
    assert(!overlap().actor);
    puts("PASS ordinary overlap 225 and 216, new windup, duplicate shape, early cut, timeout and perfect exemption");
}
}
int main() {
    put(jin,0x9c8,playerAI);put(playerAI,0x570,combat);put(combat,0x28,jin);
    put(enemy,0x9c8,enemyAI);put(enemyAI,0x570,incoming);
    put(incoming,0x650,41u);put(incoming,0x678,result);
    put(target,0x30,0);put(target,0x38,enemy);
    alignas(16) u8 request[0x60]{};put(request,0,combat);put(request,0x50,1);
    u64 preparedMove=17;put(request,8,&preparedMove);put(request,0x28,target);
    put(request,0x40,cache);put(cache,0x28,2);put(combat,0x8a8,cache);
    view.rows=rows;view.count=4; originalPrepare=prepare;originalChoose=choose;
    cfg.mode=gdg::M_GAME;tel.at=adultGuardPress=950;guardedPlannerReady=true;
    auto run=[&]{chosen=-1;prepareGuardAction(playerAI,request,nullptr,nullptr,nullptr);};
    run();assert(!preselected && chosen==0 && sawCache && *(u8**)(request+0x40)==cache);
    enemyGuard=true;run();assert(chosen==9);
    wanted=7;run();assert(chosen==7);
    wanted=9;run();assert(chosen==9);
    view.count=1;run();assert(chosen==-1);view.count=4;
    assert(trainingNative::forwarded==0);fp::rigKind=634;run();
    assert(preselected==cache && chosen==2 && trainingNative::forwarded==0);
    put(request,0x40,(u8*)nullptr);run();assert(!preselected && chosen==wanted && trainingNative::forwarded==1);
    put(request,0x40,cache);fp::rigKind=655;
    // Replay two counters, lowered guard, and a native chooser preferring Damage.
    enemyGuard=false; wanted=0; fbEn=enemy; fbUntil=1900;
    helperEnemy=enemy; helperSlot=0; helperScene=fp::rigEpoch.load(); helperGeneration=regGen[0];
    helperButtonEnd=1010;
    put(cache,0x28,0);run();assert(preselected==cache && chosen==0); // Queued X was never received.
    pad::guardButtonReadUntil=1010;run();
    assert(!preselected && chosen==9 && sawCache && *(u8**)(request+0x40)==cache);
    combat_contact::Reaction noKill[]={{1,0},{1,1},{1,3},{1,4},{1,7}};
    view.rows=noKill;view.count=5;run();assert(!preselected && chosen==7);
    view.count=4;run();assert(!preselected && chosen==-1); // No eligible native reaction.
    view.rows=rows;view.count=4;
    put(cache,0x28,9);run();assert(preselected==cache && chosen==9); // The actual native block survives.
    put(cache,0x28,0);helperGeneration=regGen[0]+1;run();assert(preselected==cache && chosen==0);
    helperGeneration=regGen[0];preparedMove=99;run();assert(preselected==cache && chosen==0);
    preparedMove=17;helperScene=fp::rigEpoch.load()+1;run();assert(chosen==0 && preselected==cache);
    helperScene=fp::rigEpoch.load();scripted=true;run();assert(chosen==0 && preselected==cache);scripted=false;
    helperEnemy=second;run();assert(preselected==cache && chosen==0); // Different target.
    helperEnemy=nullptr;helperSlot=-1;helperButtonEnd=0;pad::guardButtonReadUntil=0;
    fbEn=nullptr;fbUntil=0;put(cache,0x28,2);wanted=2;
    alignas(16) u8 rec[0x120]{}, msg[0xb0]{};
    auto dispatch=[&](int outcome,u8 *victim,u64 move,float delta,u8 *owner,bool expected,u32 flags=0x10000001u) {
        put(rec,0x40,outcome);put(rec,0x48,victim);put(rec,0x58,jin);
        put(rec,0x60,combat);put(rec,0x78,owner);put(rec,0x80,move);
        put(msg,0x30,victim);put(msg,0x48,jin);put(msg,0x90,flags);put(msg,0x94,delta);
        const int before=zeroCalls;
        {
            GuardHitDispatch hit(rec);
            { GuardHitDispatch inner(nullptr);inner.afterCompose(rec,msg);assert(!inner.retired); }
            assert(GuardHitDispatch::active==&hit);
            hit.afterCompose(rec,msg);
            int callbacks=0, delivers=0;
            if(*(u8**)(rec+0x60))++callbacks;
            if(*(u8**)(rec+0x78))++callbacks;
            if(*(u32*)(msg+0x90)&0x9fffffffu){
                if(*(u8**)(rec+0x60))++callbacks;
                if(*(u8**)(rec+0x78))++callbacks;
                ++delivers;
            }
            const bool deliver=(flags&0x9fffffffu)!=0;
            assert(hit.retired==expected && callbacks==(expected?0:(owner?2:1)*(deliver?2:1)) && delivers==(!expected && deliver));
        }
        assert(!GuardHitDispatch::active && *(u8**)(rec+0x60)==combat && *(u8**)(rec+0x78)==owner);
        assert(zeroCalls-before==(expected?1:0));
    };
    dispatch(0,enemy,17,-112.5f,combat,true);dispatch(2,enemy,17,-1000.f,combat,true);
    for(int outcome:{5,6,7,8,9,10,11})dispatch(outcome,enemy,17,-25.f,combat,false);
    dispatch(0,second,17,-25.f,combat,false);dispatch(0,enemy,18,-25.f,combat,false);
    helperEnemy=enemy;helperSlot=0;helperButtonEnd=1010;pad::guardButtonReadUntil=1010;
    put(cache,0x28,9);
    put(target,0x38,second);run();assert(!preselected && chosen==-1); // Same received X and move, second victim.
    preparedMove=99;run();assert(preselected==cache && chosen==9); // Another move still uses its own result.
    preparedMove=17;put(target,0x38,enemy);
    dispatch(0,second,17,-25.f,combat,true); // A late damaging callback for that explicitly identified secondary plan.
    dispatch(0,second,18,-25.f,combat,false);
    helperEnemy=nullptr;helperSlot=-1;helperButtonEnd=0;pad::guardButtonReadUntil=0;
    put(cache,0x28,2);
    dispatch(0,enemy,17,0.f,combat,true);dispatch(0,enemy,17,-25.f,incoming,false);
    dispatch(0,enemy,17,0.f,combat,true,0); // Native calls two reaction callbacks even with zero flags.
    dispatch(0,enemy,17,0.f,combat,false,0x03800000u); // Authored block in the composed message.
    dispatch(0,enemy,17,4.f,combat,false);
    dispatch(0,enemy,17,-15.f,nullptr,true);
    injecting=true;dispatch(0,enemy,17,-25.f,combat,false);injecting=false;
    scripted=true;dispatch(0,enemy,17,-25.f,combat,false);scripted=false;
    parryReplay=true;dispatch(0,enemy,17,-25.f,combat,false);parryReplay=false;
    fp::rigKind=634;dispatch(0,enemy,17,-25.f,combat,false);fp::rigKind=655;
    g_playFlat=true;dispatch(0,enemy,17,-25.f,combat,false);g_playFlat=false;
    adultGuardPress=0;run();assert(chosen==2);dispatch(0,enemy,17,-25.f,combat,false);

    queryAttack(enemy,17,1000);acceptedAttack(enemy,17,10,1000);
    assert(!attackProof(enemy,17,1000,1000).plain);
    publishNativeParryTurn();assert(!parAtt.load());
    put(playerAI,0x10b0,1);put(playerAI,0x10b8,enemy);put(playerAI,0x1644,41u);
    put(result,0x28,9);readCommittedDefense(enemy,1004);publishNativeParryTurn();assert(!parAtt.load());
    put(result,0x28,10);put(playerAI,0x10b8,second);readCommittedDefense(enemy,1006);publishNativeParryTurn();assert(!parAtt.load());
    put(playerAI,0x10b8,enemy);put(playerAI,0x1644,42u);readCommittedDefense(enemy,1007);publishNativeParryTurn();assert(!parAtt.load());
    put(playerAI,0x1644,41u);readCommittedDefense(enemy,1010);publishNativeParryTurn();
    assert(parAtt==enemy && parAt==1010 && nativeTurnMeleeAt==1010 && !ripAtt.load());
    // Declaring a new motion or consuming the turn cannot open ordinary
    // impact protection. These are the five reversal ages in the live run.
    for(u64 ms : {0,125,141,187,188,297,299})
        assert(ordinaryWindowAt(0,1010+ms,2010,300)==1010);
    assert(!ordinaryWindowAt(0,1009,1010,300));
    assert(!ordinaryWindowAt(0,1310,1310,300));
    assert(!ordinaryWindowAt(0,1011,1011,0));
    assert(!ordinaryWindowAt(1,1050,1050,300));
    regBornAt[0]=1011;assert(!ordinaryWindowAt(0,1025,1025,300));regBornAt[0]=1;
    ++fp::rigEpoch;assert(!ordinaryWindowAt(0,1025,1025,300));--fp::rigEpoch;
    const auto oldTick=tick;tick=1010;
    g_recoilBlade={fp::rigOwner(fp::node,fp::nJ),tick,{0,0,0},{0,0,1},{0,1,0}};
    fp::drawn=false;publishNativeRecoil();assert(!g_defenseRecoil.active(tick));
    fp::drawn=true;publishNativeRecoil();assert(g_defenseRecoil.active(tick));
    defense_recoil::Events receipts{};g_defenseRecoil.read(receipts);
    assert(std::any_of(receipts.begin(),receipts.end(),[](const auto &r){return r.attacker==(uintptr_t)enemy && r.stream==1000 && r.at==1004 && r.profile==defense_recoil::profileFor(10,false);}));tick=oldTick;
    nativeDefenseEvidence(enemy,10,1020);publishNativeParryTurn();assert(parAt==1010);
    assert(!ordinaryWindowAt(0,1311,1311,300)); // duplicate receipts never move the start
    nativeDefenseEvidence(enemy,11,1021);publishNativeParryTurn();assert(!parAtt.load());
    assert(!ordinaryWindowAt(0,1050,1050,300)); // same occurrence resolved perfect
    assert(ripAtt==enemy && ripAt==1010); // Only the committed perfect reaction armed this riposte.
    queryAttack(enemy,18,1060);nativeDefenseEvidence(enemy,10,1070);publishNativeParryTurn();
    assert(!ripAtt.load() && parAtt==enemy && nativeTurnMeleeAt==1070);
    // The native parried-state transition is independent of the cached hit result.
    // Exercise the actual callback; every case must still call the game once.
    queryAttack(enemy,19,1200);tick=1210;
    assert(ordinaryWindowAt(0,1200,1210,300)==1070); // next query doesn't erase the committed result
    put(enemyAI,0x28,enemy);put(enemyAI,0x530,jin);put(enemyAI,0x564,123);put(enemyAI,0x56c,4);
    put(result,0x28,9);
    auto reaction=[&](int kind,int oldState,int nextState){
        put(enemyAI,0x500,oldState);reactionFixture::nextState=nextState;
        const int before=reactionFixture::calls;
        reactionFixture::hParried(enemyAI,kind);publishNativeParryTurn();
        assert(reactionFixture::calls==before+1);
    };
    reaction(4,2,2);assert(parAt==1070);
    reaction(4,3,3);assert(parAt==1070);
    reaction(6,2,3);assert(parAt==1070);
    put(enemyAI,0x530,second);reaction(4,2,3);assert(parAt==1070);
    put(enemyAI,0x530,jin);put(enemyAI,0x56c,5);reaction(4,2,3);assert(parAt==1070);
    put(enemyAI,0x56c,4);put(enemyAI,0x564,-14400);reaction(4,2,3);assert(parAt==1070);
    put(enemyAI,0x564,123);injecting=true;reaction(4,2,3);injecting=false;assert(parAt==1070);
    parryReplay=true;reaction(4,2,3);parryReplay=false;assert(parAt==1070);
    put(enemy,0x9c8,playerAI);reaction(4,2,3);assert(parAt==1070);put(enemy,0x9c8,enemyAI);
    reaction(4,2,3);assert(parAtt==enemy && parAt==1210 && nativeTurnMeleeAt==1210);
    tick=1220;reaction(4,3,3);assert(parAt==1210);
    tick=1230;put(enemyAI,0x56c,5);reaction(5,2,3);assert(!parAtt.load());
    namespace dh=defenseHapticFixture;
    dh::DefStream stream;stream.att=enemy;stream.atk=20;stream.queryFirst=2000;stream.got=10;stream.played=false;
    queryAttack(enemy,20,2000);acceptedAttack(enemy,20,10,2000);
    dh::enemyAlive=false;dh::defStreamHap(stream,2350);assert(stream.played && !stream.hapAt && !dh::hapx::count);
    stream.played=false;nativeDefenseEvidence(enemy,9,2040);
    dh::defStreamHap(stream,2351);assert(dh::hapx::last==dh::hapx::BLOCK && dh::hapx::count==1);
    stream.played=false;nativeDefenseEvidence(enemy,10,2050);
    dh::defStreamHap(stream,2352);dh::defStreamHap(stream,2353);
    assert(dh::hapx::last==dh::hapx::PARRY && dh::hapx::count==2);
    puts("PASS actual native parry reaction with stale hit result; block, perfect, repeated, outgoing and wrong-target controls");
    pad::guardButtonUntil=tick+80; assert(pad::forcedButtons(tick)==pad::XB_X);
    pad::guardButtonUntil=0; assert(!pad::forcedButtons(tick+16));
    pad::guardButtonUntil=tick+80;pad::forcePress(0x100,180); // Physical block takes priority.
    assert(pad::forcedButtons(tick)==0x100 && !pad::guardButtonUntil.load());
    pad::guardButtonUntil=0;assert(pad::forcedButtons(tick+16)==0x100);
    physicalDamage::run();
    puts("PASS production damage delivery: one loss per enemy for a reentrant hit, multi-target swing, retry and new stroke");
    tick=3000;float point[3]{1,2,3};
    namespace e=effectsFixture;namespace f=e::gtr::r6;namespace a=audioFixture;
    assert(a::guardCue(0x02862143) && a::guardCue(0x180ac5d1) && a::guardCue(0xe0c92435));
    assert(!a::guardCue(0x8072c8ac) && !a::guardCue(0x00a07c66)); // Haptics only, Jin's voice.
    auto wait=[&](u64 ms){tick+=ms;a::finishSilentClash(tick);};
    auto accepted=[](){assert(a::gamePost(a::droppedGuardCue,7331,217,[](){})==217);};
    e::deflectFeedback(enemy,point,tick);
    assert(a::silentClash.impact==tick && a::posts==0 && e::hapx::haptics==1);
    wait(96);assert(a::posts==0);wait(8);assert(a::posts==1 && a::lastCue==a::droppedGuardCue && a::lastObj==a::OBJ_CLASH);
    wait(16);assert(a::posts==1);
    auto impact=[&](int made){wait(350);e::made=made;e::deflectFeedback(enemy,point,tick);};
    impact(1);wait(110);assert(a::posts==1 && !a::silentClash.impact); // Existing native visual, including a silent one.
    impact(0);wait(110);assert(a::posts==1 && !a::silentClash.impact);
    impact(2);wait(55);accepted();wait(55);assert(a::posts==1);
    wait(320);e::made=2;accepted();wait(30);e::deflectFeedback(enemy,point,tick);wait(110);assert(a::posts==1);
    impact(2);wait(70);accepted();wait(40);assert(a::posts==1);
    impact(2);a::nativeGuardPosting=1;wait(100);a::nativeGuardPosting=0;assert(a::posts==1);
    impact(2);++a::fp::rigEpoch;wait(101);assert(a::posts==1);
    impact(2);wait(375);assert(a::posts==1); // No catch-up after hitch.
    impact(2);a::placed=false;wait(105);a::placed=true;assert(a::posts==1);
    impact(2);assert(!a::queueSilentClash(enemy,tick-10,point));wait(110);assert(a::posts==1); // Ambiguous overlapping contacts.
    wait(350);e::made=2;e::deflectFeedback(enemy,point,tick-375);assert(!a::silentClash.impact);
    e::deflectFeedback(enemy,nullptr,tick);wait(110);assert(a::posts==1);
    a::rigidst::bladeAt=49;wait(350);e::deflectFeedback(enemy,nullptr,tick);assert(a::silentClash.impact==tick);
    assert(a::silentClash.world[1]==2.5f);accepted();wait(110);a::rigidst::bladeAt=0;
    namespace g=cbt::gdw;
    wait(350);cbt::deliveringStroke=g::helperStroke=900;g::helperEnemy=enemy;g::helperScene=g::fp::rigEpoch;
    adultGuardPress=tel.at=tick-15;g::planAt=tick;g::planCode=9;
    const int beforeNative=e::attempts;
    assert(f::gameBlockFx(enemy,true,point,tick)==2 && e::attempts==beforeNative && !f::nGbAnim);
    e::deflectFeedback(enemy,point,tick);wait(110);assert(a::posts==2); // Plan code 9 by itself is not sound evidence.
    wait(350);g::planAt=tick;adultGuardPress=tel.at=tick-15;
    e::deflectFeedback(enemy,point,tick);wait(40);accepted();wait(70);assert(a::posts==2);
    assert(!g::maySupplyClash(second,900,tick) && !g::maySupplyClash(enemy,901,tick));
    g::planCode=0;assert(!g::maySupplyClash(enemy,900,tick));g::planAt=0;assert(g::maySupplyClash(enemy,900,tick));
    g::helperStroke=0;cbt::deliveringStroke=0;
    wait(350);f::animation=true;assert(f::gameBlockFx(enemy,true,point,tick)==1);
    assert(!a::anySilentClash && f::nGbAnim==1);
    wait(120);assert(a::posts==2); // Starting a guard animation alone cannot request a fallback.
    f::animation=false;assert(f::gameBlockFx(enemy,false,point,tick-125)==2 && !a::silentClash.impact);
    assert(f::gameBlockFx(enemy,false,point,tick)==2&&!a::silentClash.impact);
    assert(a::queueSilentClash(enemy,tick,point,true));wait(105);assert(a::posts==3);
    blade_clash::Defense defense{1000,3,enemy};
    assert(!defense.ready(1063,200) && defense.ready(1064,200));
    tick+=1000;f::g_defStream={enemy,0};f::bfxJinImpact(enemy,tick);tick+=65;f::bfxJinDueTick(tick);
    assert(f::nBfxJinMod==0 && !a::silentClash.impact); // Query with no committed impact.
    f::g_defStream.resolvedAt=tick;f::bfxJinImpact(enemy,tick);tick+=375;f::bfxJinDueTick(tick);
    assert(f::nBfxJinMod==0);
    f::g_defStream.resolvedAt=tick;f::bfxJinImpact(enemy,tick);tick+=64;f::g_bfxNativeParryAt=tick;f::bfxJinDueTick(tick);
    assert(f::nBfxJinGame==1 && f::nBfxJinMod==0 && !a::silentClash.impact);
    tick+=400;f::g_defStream.resolvedAt=tick;f::bfxJinImpact(enemy,tick);tick+=65;f::bfxJinDueTick(tick);
    assert(f::nBfxJinMod==1 && !a::silentClash.impact); // Never add audio to an incoming native parry.
    // The two ordinary incoming block sparks from the recording were 625 ms
    // apart. Neither their native reaction nor their particle proves audio.
    a::rigidst::bladeAt=50;
    auto defenseSpark=[&](int result,int proof,int made,int latency){
        const u64 original=tick;
        f::g_defStream={enemy,original,73,original-420,original-415,result};
        f::defenseProof={proof==10?original:0,proof?original:0,proof==11};
        e::made=made;f::bfxJinImpact(enemy,original);tick+=latency;f::bfxJinDueTick(tick);
    };
    const int beforeDefense=a::posts;
    wait(350);defenseSpark(9,9,2,78);
    assert(a::anySilentClash&&a::silentClash.impact==tick-78);
    wait(31);assert(a::posts==beforeDefense);wait(1);assert(a::posts==beforeDefense+1);
    wait(515);defenseSpark(9,0,2,65);
    assert(a::gamePost(a::droppedGuardCue,7331,0,[](){})==0);wait(36);
    assert(a::posts==beforeDefense+2); // refused native event
    wait(350);defenseSpark(9,9,2,65);accepted();wait(36);
    assert(a::posts==beforeDefense+2&&!a::anySilentClash); // native Wwise supplied it
    for(int outcome:{10,11}){
        wait(350);defenseSpark(9,outcome,2,65);assert(!a::anySilentClash); // a parry won despite a stale block query
        wait(350);defenseSpark(outcome,0,2,65);assert(!a::anySilentClash);
    }
    for(int made:{0,1}){wait(350);defenseSpark(9,9,made,65);assert(!a::anySilentClash);}
    a::rigidst::bladeAt=0;wait(350);defenseSpark(9,9,2,65);assert(!a::anySilentClash);
    puts("PASS incoming ordinary guard sparks only, two blocks, refused and accepted posts, stale query parries exempt");
    wait(350); e::made=2; a::weaponObj=7331;
    e::deflectFeedback(enemy,point,tick-57);
    const int beforeAudio=a::posts;
    wait(32); assert(a::posts==beforeAudio);
    wait(13); assert(a::posts==beforeAudio+1 && a::lastObj==7331);
    // The owner's saved learned event contains movement_arm_lift_01..11.
    // Passing it through on the learned joint still provides the separate sheath observation.
    const auto nothing=[](){};
    const u64 heroEmitter=7331;
    const u32 regularBlock=0x02862143u,spearBlock=0x25b59548u,armLift=0x05fc0af6u;
    auto guardContact=[&](){wait(400);assert(a::queueSilentClash(enemy,tick,point,true));};
    auto exercise=[&](u32 ev,u64 obj,u32 value,int expected){
        guardContact();const int previous=a::posts;
        wait(95);const u32 actual=a::gamePost(ev,obj,value,[&]{wait(8);});
        assert(actual==value);
        wait(8);wait(12);
        assert(!a::silentClash.impact);
        return a::posts-previous==expected;
    };
    assert(exercise(armLift,heroEmitter,18,1));  // Arm motion during the guard has no acoustic ownership.
    assert(a::g_gameClangAt.load());             // The existing sheath observation still ran.
    assert(exercise(regularBlock,heroEmitter,0,1)); // A refused native request leaves one fallback.
    assert(exercise(spearBlock,heroEmitter,83,0));  // Successful native request owns the sound.
    assert(exercise(0x8072c8acu,heroEmitter,19,1)); // Haptics-only event.
    assert(exercise(regularBlock,a::OBJ_CLASH,86,1)); // A mod emitter cannot veto its own fallback.
    guardContact();
    const int timingBase=a::posts;
    a::gamePost(regularBlock,heroEmitter,0,[&]{wait(205);});
    wait(1);assert(a::posts==timingBase && !a::silentClash.impact);
    // An older request completed after a new contact. Match its original request time.
    wait(400);const u64 oldRequest=tick;
    a::gamePost(regularBlock,heroEmitter,93,[&]{
        wait(90);assert(a::queueSilentClash(enemy,tick,point,true));wait(10);
    });
    wait(91);assert(a::posts==timingBase+1 && a::latestGuardPost()==oldRequest);
    wait(400);
    const u64 newRequest=tick+4;
    a::gamePost(regularBlock,heroEmitter,44,[&]{
        wait(4);a::gamePost(spearBlock,heroEmitter,48,nothing);wait(6);
    });
    assert(a::latestGuardPost()==newRequest); // A later, valid timestamp survives out-of-order completion.
    for(int stage=0;stage<2;++stage){
        guardContact();const int previous=a::posts;
        auto pending=[](){a::nativeGuardPosting=1;};
        a::weaponObj=stage==0?heroEmitter:0;
        if(stage==0)a::onWeapon=pending;else a::onPlacement=pending;
        wait(103);assert(a::posts==previous && a::silentClash.impact);
        a::onWeapon=nullptr;a::onPlacement=nullptr;a::nativeGuardPosting=0;
        wait(8);assert(a::posts==previous+1 && !a::silentClash.impact);
    }
    a::weaponObj=heroEmitter;guardContact();a::g_muteJinUntil=tick+1000;
    wait(104);assert(a::lastObj==a::OBJ_CLASH);
    guardContact();a::exemptObj=heroEmitter;wait(104);assert(a::lastObj==heroEmitter);
    a::g_muteJinUntil=0;a::exemptObj=0;
    // Two newly made sparks within one observation window. One accepted native
    // block must cover only the closest original impact and cannot silence both.
    for(int who=0;who<3;++who){
        wait(350);const int previous=a::posts;
        const u64 first=tick;
        assert(a::queueSilentClash(enemy,first,point,true,301));
        if(who==0)accepted();
        wait(45);assert(a::queueSilentClash(enemy,first,point,true,301)); // no deadline renewal
        assert(a::queueSilentClash(enemy,tick,point,true,302));
        if(who==1)accepted();
        wait(56);assert(a::posts==previous+(who==0?0:1));
        wait(46);assert(a::posts==previous+(who==2?2:1));assert(!a::anySilentClash);
    }
    // Delayed simulation ticks and a different actor. Accepted native posts for
    // two different contacts survive out-of-order completion and scene changes.
    wait(350);const int settled=a::posts;
    assert(a::queueSilentClash(enemy,tick,point,true,401));
    a::gamePost(regularBlock,heroEmitter,72,[&]{
        wait(50);assert(a::queueSilentClash(second,tick,point,true,402));accepted();
    });
    wait(105);assert(a::posts==settled&&!a::anySilentClash);
    // Both posts may cluster close to the second guard, e.g. on one long frame.
    // A later strike must not reserve both while the earlier spark adds a third.
    wait(350);assert(a::queueSilentClash(enemy,tick,point,true,410));
    wait(45);assert(a::queueSilentClash(second,tick,point,true,411));
    wait(4);accepted();wait(20);accepted();wait(35);wait(48);
    assert(a::posts==settled&&!a::anySilentClash);
    wait(350);accepted();++a::fp::rigEpoch;
    assert(a::queueSilentClash(enemy,tick,point,true,403));wait(105);assert(a::posts==settled+1);
    puts("PASS repeated confirmed guards, no animation-only clang, independent post receipts and scene reset");
    puts("PASS authored guard audio: arm lift, refused/in-flight and stale native posts, real spear block, mute and emitter priority");
    puts("PASS game audio only for a new silent mod-owned spark; native guard/parry, overlap, refused and late cases silent");
    guardInput::run();
    recoilFixture::run();
    lateFixture::run();
    puts("PASS received guard-only input: damage, cached damage and damage-only choices refused; native block/dodge allowed; unrelated moves retained");
    puts("PASS native guard selection, cached finishers, pre-callback duplicate suppression, native blocks, training isolation and committed incoming parries");
}
'''
cpp = args.output / "native-commit.cpp"
exe = args.output / "native-commit.exe"
cpp.write_text(fixture, encoding="utf-8")
subprocess.run([str(args.compiler / "clang++.exe"), "-std=c++17", "-O2", "-static",
                "-I", str(root / "mod/src"), str(cpp), "-o", str(exe)], check=True)
subprocess.run([str(exe)], check=True)

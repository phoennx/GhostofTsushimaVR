"""Compile actual request() with controlled native outcomes; never launch the game."""
from pathlib import Path
import argparse, subprocess
root=Path(__file__).resolve().parents[1]
out=root/'build/training-request-check'
ap=argparse.ArgumentParser()
ap.add_argument('--source',type=Path,default=root/'mod/src/gotvr.cpp')
ap.add_argument('--compiler',type=Path,required=True)
args=ap.parse_args()
source=args.source.read_text()
start=source.index('static void request(int i, float mult, bool kill, int kind, const char *src, const float *ctc = nullptr')
end=source.index('// The normal attack path never waits.',start)
request=source[start:end]
strike_start=source.index('static bool strike(int i, float mult, bool kill, int kind, const char *src, const float *ctc = nullptr) {')
strike_end=source.index('    // The child route authorizes',strike_start)
strike_prefix=source[strike_start:strike_end]
if 'const auto trainingRoute=' in strike_prefix:
    classifier=strike_prefix[strike_prefix.index('    const auto trainingRoute='):]
else: # --source also reproduces the rejected classifier from an older checkout.
    classifier=strike_prefix[strike_prefix.index('    const bool trainingPhysical='):]
prelude=r'''
#include <atomic>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include "combat_contact_identity.h"
#include "training_contact.h"
#include "guard_response.h"
#include "training_defense.h"
using u8=unsigned char;using u32=uint32_t;using u64=uint64_t;static constexpr int NR=2;
static u64 now=10000;static u64 GetTickCount64(){return now;}
static void logf(const char*,...){} static void refuse(const char*){}
static bool lethal=false;static bool dyingGuardOpen(int){return lethal;}   // 23 Nov: the death-range rule reads the game's guard tag on a live enemy
static bool windupOpenFor(int,u64){return false;}   // 23 Nov: the wind-up's first two thirds needs a live defence stream (not part of this check; its rule is combat_policy::windupOpen, held by combat_policy_test)
static bool noDefDropFor(int){return false;}   // 22 Nov: the Khotun exemption from the after-defence rule (a full-health test on a game object; not part of this check)
static int refunds=0;static void unhitAskFor(int,u64=0){++refunds;}
static void deflectFeedback(u8*,const float*,u64){}   // 22 Nov: the swallowed touch's clang / rumble (game objects; not part of this check)
static combat_contact::StrokeReceipts settledBlade[NR];static u64 activeStroke=0;
struct BladeDelivery{u64 old;explicit BladeDelivery(u64 s,u64=0):old(activeStroke){activeStroke=s;}~BladeDelivery(){activeStroke=old;}};
static u64 firstAttackQuery(u8*,u64,u64){return 0;}
static u8 storage[0x9000]{};static u8 *reg[NR]={storage,storage+0x4400};static u32 regGen[NR]={1,11};
static bool bladeClaimed(int i,u64 s){return i>=0 && i<NR && settledBlade[i].claimed(regGen[i],s);}
static void settleBlade(int i){settledBlade[i].settle(regGen[i],activeStroke);}
static bool targetAlive=true;static bool alive(u8 *enemy){return enemy && targetAlive;}static bool readable(const void*,size_t){return true;}
static float hp=300,loss=0;static float rdF(const void*){return hp;}static int clsOf(u8*){return 14;}
static bool willDie(int){return lethal;}
static bool child=false,trainingAvailable=true,cut=false,clash=false,combo=false,defended=false;
static bool adultDefenseBlocks(u8*,u64){return defended;}
static u32 windupMsFor(u64){return 1327;}
struct CtRec;static int g_realBlowOnly=0,g_windupThird=1;static u64 recImpact(const CtRec*,u64){return 0;}static bool blowDueRec(const CtRec*,u8*,u64,u64* =nullptr,u32* =nullptr){return false;}   // 29 Nov: the drop line's wording only (the gate itself is the stub above)
namespace fp {struct Rig{int load() const{return child?634:655;}};static Rig rigKind;static std::atomic<u64> rigEpoch{1};}
namespace trainingNative {struct Context{bool training;};static Context context(){return {child&&trainingAvailable};}
'''+source[source.index('static training_contact::Route contactRoute(bool kill,const char* source) {'):source.index('static u64 viewStroke(u8* hero) {')]+r'''
}
struct AttackProof{bool perfect=false;u64 impact=0,plain=0;};static AttackProof receipt;static AttackProof attackProof(u8*,u64,u64,u64){return receipt;}
static int cbtMode=2;static bool forceMsg=false,g_playFlat=false;
struct AttackBookGuard {};
static combat_contact::AttackBook observedAttacks;
static std::atomic<u64>g_mode16At{0},g_mythStandoff{0};static int ripMinMs=250;
namespace vrin {static bool manualThird(){return false;}enum{XB_X=1,XB_Y=2};static void forcePress(int,u32){}static void pulseHeld(int,float,unsigned){}static void pulse(int,float,int){}}
static int nativeCalls=0,adultCalls=0,refusedCalls=0;static const char*lastSource=nullptr;
static bool strike(int,float,bool kill,int,const char*src,const float* = nullptr){
    lastSource=src;
    if(clash||combo||defended){++refusedCalls;return false;}
'''+classifier+r'''
    if(trainingPhysical)++nativeCalls;else {++adultCalls;if(!strstr(src,"block record"))hp-=loss;}return true;
}
static combat_contact::DeferredTouch releasedTouch{};
static bool assistOn=false;static int assistPressMs=90,assistDelayMs=100;
static u64 assistUntil=0,swingUntil=0;struct Pend{bool countDelivery=false;int i=-1;float mult=0;u8 kill=0,kind=0;u64 at=0,stroke=0,touched=0;u32 generation=0;const char*src=nullptr;combat_contact::DeferredTouch deferred{};}pend;
static std::atomic<int>g_ghOn{0},g_mythNoHits{0},g_defKind{0};static std::atomic<u8*>g_ghComp{nullptr};
static void ghostKilled(u8*,int){}
static std::atomic<u8*>ppAtt{nullptr},g_defFirstAtt{nullptr},parriedAtt{nullptr};
static std::atomic<u64>ppAt{0},ppFirst{0},g_defFirst{0},g_defLast{0},parriedAt{0},g_parriedFirst{0},g_lastSwingAt{0},g_lastSwingBeganAt{0};static std::atomic<u64>g_lastSwingBeganTick{0};static int g_freshMs=1000;   // 27 Nov: named by the dropped touch's log line (the rule itself: adultDefenseBlocks, stubbed above; combat_policy_test / training_defense_clock_test)
static int ppInvulnMs=100,ppOpenMs=2000,pcPostDefMs=300,stumbleMs=1500,ppNewSwingMs=150,parryStrokeMs=700,pcMode=0;
static bool g_parryImpact=false;static u64 defAt=0,ctAt=0;static u8 *defAtt=nullptr;
static u64 nDeflectDrops=0,nStrokeDeflect=0,nCtDrops=0,nDefStrokeDrops=0,nPpCounters=0;
static u8 *ppCtrOn=nullptr;static u64 ppCtrAt=0;static float ppMult=2;
static bool ppCutOk(u8*){return cut;}
@DEFENSE_RECORDS@
static bool newSwingAfter(u64,u64,int){return true;}
static bool defStrokeDrop(u64,u64,u64,int,int){return false;}
#include "guard.h"
static gdg::ParOpen g_parOpen,g_parOpenOld;static auto &par=g_parOpen;
static gdg::ParOpen &parOf(const void *e){return g_parOpen.en!=e && g_parOpenOld.en==e ? g_parOpenOld : g_parOpen;}
static int g_parOpenMs=4000,g_parOpenHits=2;
static std::atomic<u8*>fbEn{nullptr},fbInjEn{nullptr};static std::atomic<u64>fbUntil{0},fbInjAt{0},g_gameClangAt{0};
static u64 nFbPlanBlock=0,nFbPlanHit=0,nFbArm=0;static int g_stunBlock=0,g_guardReplay=0;
static bool egRecOn=true,egSend=false,egRecBlock=false;struct Record{bool ok=true;}recs[5];static void recLoad(int){}

namespace gdw {
static void sample(){}
struct Cfg{int mode=2,windowMs=700,waitMs=80;}cfg;
static bool ready=true,t_resume=false;struct HeldBlow{int i=-1;u8*enemy=nullptr;u32 generation=0;float mult=0;bool kill=false;int kind=0;const char*src=nullptr;bool hasCtc=false;float ctc[6]{};u64 contactAt=0,stroke=0,feedbackAt=0;combat_contact::DeferredTouch deferred{};}held;
struct Tel{u64 at=0;int target=0;}tel;static std::atomic<u64>planAt{0};static std::atomic<int>planCode{0};
static u64 nHold=0,nNoPlan=0,nRewritten=0,nHeavyBreak=0,nBlock=0,nMiss=0,nHit=0,nToday=0;
static int verdict=gdg::V_BLOCK;
static int judge(int,int,u64,bool*){return verdict;}static bool active=false,gate=true;static bool attackingNow(u8*){return active;}static bool mayJudge(int,u64){return gate;}
}
namespace gtr {
static u64 lastActivity=0;
static bool attacking(u8*,u64 within){return lastActivity && now>=lastActivity && now-lastActivity<within;}
}
namespace eg {
static bool staleBreak=false;
static bool brokeSince(int,u8*,u32,u64,u64){return staleBreak;}
static bool noGuardNow=false,noEmuNow=false,on=true,countOn=false,heavyBreaks=false,gameGuard=true;
static bool broken=false;static bool brokenFor(int,u64){return broken;}
static void confirmedBreak(int,u8*,u64){}
static int cnt[NR]{},need[NR]{},gRun[NR]{},gen[NR]{},windowMs=2000,guardMs=700,gameAnim=1;static float rumble=1;
static u64 last[NR]{},guardUntil[NR]{},evadeUntil[NR]{},defSeen[NR]{},openSince[NR]{},brokenUntil[NR]{};
static bool perfectOpen(u8*,u64){return false;}static int minN=1,maxN=2,next=2;static int roll(){return next;}static unsigned rollU(){return next<=0?0u:next==1?0x60000000u:0xc0000000u;}static int verdict=4,repeatDecision=4;
static int judge(int i,int,bool,bool=false,bool held=false){
    if(!held)return verdict;
    if(repeatDecision==4)++gRun[i];
    else {guardUntil[i]=0;gRun[i]=0;}
    return repeatDecision;
}
static int nGuarded=0,nLanded=0;
@EG_FLURRY@
static void feedback(){}
}
namespace gtr {static std::atomic<u64>nGgUp{0},nGgDown{0},nGgUnk{0};static int enemyGuardNow(u8*){return 1;}static const char*guardTxt(int){return "up";}
namespace r6 {static int ghRd(u8*,int){return 0;}static bool clangNow(){return false;}struct Fx{u8*tpl=nullptr;};static Fx contactFx(u8*,const float*,u64,const char*,bool){return {};}static void rememberOutgoingFx(u8*,u64,u8*){}static int gameBlockFx(u8*,bool,const float*,u64){return 2;}
static guard_response::Response animation[NR];
static bool requestBlockResponse(int i,const blade_clash::GuardKey &key,bool enabled){
    if(enabled)animation[i].start(key,now);
    return true;
}}}
static blade_clash::GuardKey currentGuardKey(u8 *en,u64 at){return {en,1,activeStroke,at,regGen[en==reg[1]?1:0]};}
static int guardCues;static bool engineAudio;static bool markNativeGuard=false;
static void guardImpact(u8*,u64,float,bool v,const float*,bool reserve=false){if(v)++guardCues;engineAudio=reserve;}
namespace gdw{static bool nativeGuardWillPlay(u8*){return markNativeGuard;}}
namespace gtr {namespace r6 {struct GuardEffectScope {explicit GuardEffectScope(const blade_clash::GuardKey&){} };}}
namespace ksnd {namespace gsnd {static bool play(const float*){return false;}}}
namespace hapx {enum{EBLOCK=1};static void play(int,float){}}
namespace sidestep {static bool judge(int){return false;}}
static bool guardAnimWanted(int gameAnim,int replay){return gameAnim!=0&&replay!=0;}
static bool guardApplies(const char*src,bool flat){return src&&(!strcmp(src,"katana")||(flat&&!strcmp(src,"hotkey")));}
'''
tests=r'''
static int errors=0;
static void check(bool value,const char*name){if(!value){++errors;std::printf("FAIL %s: native=%d adult=%d refused=%d source=%s\n",name,nativeCalls,adultCalls,refusedCalls,lastSource?lastSource:"none");}}
static void reset(){guardCues=0;engineAudio=false;markNativeGuard=false;eg::heavyBreaks=false;for(auto&r:ctTab)r={};refunds=0;nativeCalls=adultCalls=refusedCalls=0;lastSource=nullptr;child=true;trainingAvailable=true;cut=false;g_ghOn=0;clash=combo=defended=false;g_mythNoHits=0;gdw::ready=true;gdw::verdict=gdg::V_BLOCK;eg::verdict=4;}
int main(){
    reset();child=false;targetAlive=false;request(0,1,false,0,"katana");
    check(!adultCalls && !nativeCalls,"a queued contact whose victim died cannot start an attack");targetAlive=true;
    reset();request(0,1,false,0,"katana");check(nativeCalls==1&&adultCalls==0,"child physical light against native guarded target must reach native gate");
    check(refunds==0,"accepted native hit keeps its consumed contact pass");
    reset();ctNote(reg[0],now-20,7,9,1,true,now-20);
    request(0,1,false,0,"katana");check(nativeCalls==0&&refunds==1,"protected contact cannot land or consume the next eligible pass");
    request(0,1,false,0,"katana");check(nativeCalls==0&&refunds==2,"retry does not bypass defense");
    for(auto&r:ctTab)r={};g_lastSwingBeganAt=now-10;g_lastSwingAt=now-5;
    request(0,1,false,0,"katana");check(nativeCalls==1&&refunds==2,"later eligible stroke reaches native receiver route");
    g_lastSwingBeganAt=g_lastSwingAt=0;
    reset();clash=true;request(0,1,false,0,"katana");check(nativeCalls==0&&refunds==1,"delivery refusal returns an unused training contact pass");
    reset();gdw::ready=false;request(0,1,false,1,"katana");check(nativeCalls==1&&adultCalls==0,"child ordinary heavy must not use decorated adult block record");
    reset();cut=true;request(0,1,false,2,"katana");check(nativeCalls==1&&adultCalls==0,"child physical thrust counter must retain native tutorial path");
    reset();gdw::verdict=gdg::V_HOLD;request(0,1,false,0,"katana");check(nativeCalls==1,"child cannot wait on a telegraph whose own contact is not yet authorized");
    reset();g_ghOn=1;request(0,1,false,0,"katana");check(nativeCalls==1&&adultCalls==0,"stale adult Ghost Stance must not inject lethal adult record as child");
    reset();trainingAvailable=false;gdw::ready=false;eg::verdict=0;request(0,1,false,0,"katana");check(nativeCalls==0&&adultCalls==0,"child context loss must refuse instead of falling back to adult injection");
    reset();gdw::verdict=gdg::V_HIT;request(0,1,false,2,"katana");check(nativeCalls==1&&adultCalls==0,"child plain hit route");
    reset();g_mythNoHits=1;request(0,1,false,0,"katana");check(nativeCalls==0&&adultCalls==0,"native standoff still owns combat");
    reset();clash=true;request(0,1,false,0,"katana");check(nativeCalls==0&&adultCalls==0&&refusedCalls==1,"strike still checks scripted activity");
    reset();combo=true;request(0,1,false,0,"katana");check(nativeCalls==0&&adultCalls==0&&refusedCalls==1,"strike still checks target combo");
    reset();defended=true;request(0,1,false,0,"katana");check(nativeCalls==0&&adultCalls==0&&refusedCalls==1,"strike still checks final defended touch");
    reset();ppAtt=reg[0];ppFirst=now-10;request(0,1,false,0,"katana");check(nativeCalls==0&&adultCalls==0,"actual request perfect-parry invulnerability still applies");ppAtt=nullptr;ppFirst=0;
    reset();pcMode=1;g_defFirstAtt=reg[0];g_defFirst=now-20;g_defLast=now-20;ctNote(reg[0],now-20,7,9,1,true,now-20);request(0,1,false,0,"katana");check(nativeCalls==0&&adultCalls==0,"actual request recent defense still applies");pcMode=0;g_defFirstAtt=nullptr;
    reset();child=false;request(0,1,false,0,"katana");check(nativeCalls==0&&adultCalls==0&&guardCues==1&&engineAudio,"adult native block remains blocked; one visual receipt, native audio owns the contact");
    reset();child=false;gdw::verdict=gdg::V_MISS;request(0,1,false,0,"katana");check(!guardCues&&!adultCalls,"a native miss gets no guard effect");
    reset();child=false;eg::heavyBreaks=true;request(0,1,false,1,"katana");check(!guardCues&&adultCalls==1,"a heavy that breaks the guard does not produce a blocked blow");
    reset();child=false;gdw::ready=false;eg::verdict=3;request(0,1,false,0,"katana");check(!guardCues,"an evading opponent gets no guard effect");
    reset();child=false;gdw::ready=false;eg::verdict=4;request(0,1,false,0,"katana");check(guardCues==1&&!engineAudio,"an actual raised guard gets one eligible fallback");
    reset();child=false;gdw::ready=false;eg::verdict=4;markNativeGuard=true;request(0,1,false,0,"katana");check(guardCues==1&&engineAudio,"accepted native sound keeps ownership even when the visual sink was absent");
    reset();child=false;gdw::ready=false;request(0,1,false,1,"katana");check(nativeCalls==0&&adultCalls==1,"adult guarded record retained");
    reset();child=false;g_ghOn=1;request(0,1,false,0,"katana");check(nativeCalls==0&&adultCalls==1,"adult Ghost Stance retained");
    reset();child=false;cut=true;ppAtt=reg[0];ppFirst=now-500;ctNote(reg[0],now-500,7,11,8);
    request(0,1,false,0,"katana");check(guardCues==1&&adultCalls==0,"no guard bypass on an unconfirmed prediction");
    receipt={true,now-300,0};request(0,1,false,0,"katana");check(nativeCalls==0&&adultCalls==1&&strstr(lastSource,"perfect-parry counter"),"adult confirmed perfect counter retained");
    receipt={};ppAtt=nullptr;ppFirst=0;
    reset();gdw::ready=false;request(0,1,false,0,"hotkey");check(nativeCalls==0&&adultCalls==1,"nonphysical source is not child contact");
    reset();gdw::ready=false;request(0,1,false,0,"katana (enemy guard)");check(nativeCalls==0&&adultCalls==0,"queued decorated child request cannot inject adult record");
    reset();request(0,1,true,0,"katana");check(nativeCalls==0&&adultCalls==0,"child forced kill cannot enter adult record path");
    // Direct queued delivery bypasses request(), so test strike's actual route
    // classifier independently rather than assuming the first gate suffices.
    reset();trainingAvailable=false;strike(0,1,false,0,"katana",nullptr);check(nativeCalls==0&&adultCalls==0,"direct child contact refuses context loss");
    reset();strike(0,1,false,0,"katana (perfect-parry counter)",nullptr);check(nativeCalls==0&&adultCalls==0,"direct decorated child callback refuses adult record");
    reset();strike(0,1,true,0,"katana",nullptr);check(nativeCalls==0&&adultCalls==0,"direct child forced kill refused");
    // Only one enemy can have a pending native helper, but two independent
    // opponents can each earn their own guard on the same physical stroke.
    reset();child=false;gdw::verdict=gdg::V_HIT;eg::verdict=0;eg::next=1;
    eg::countOn=true;g_stunBlock=1;hp=300;loss=20;lethal=false;
    request(0,1,false,0,"katana",nullptr,772);request(1,1,false,0,"katana",nullptr,772);
    check(!guardCues && adultCalls==2 && fbEn==reg[1],"one flurry allowance per enemy on a shared stroke");
    now+=310;lethal=true;
    request(0,1,false,0,"katana",nullptr,773);
    check(guardCues==1 && adultCalls==2 && fbEn==reg[1],"guarding the first leaves the other helper intact");
    request(0,1,false,0,"katana",nullptr,773);
    request(1,1,false,0,"katana",nullptr,773);
    check(guardCues==2 && adultCalls==2 && !fbEn,"one guard each, no duplicate or damage callback");
    lethal=false;eg::countOn=false;g_stunBlock=0;loss=0;
    // Each new ordinary run draws once. Whiffs and re-entry inside the
    // chain must not reroll. An interrupted two-hit sequence can draw one.
    reset();child=false;g_stunBlock=1;eg::countOn=true;eg::verdict=0;eg::next=2;
    regGen[0]++;now=107301000;hp=300;loss=20;lethal=false;gdw::verdict=gdg::V_HIT;
    request(0,1,false,0,"katana",nullptr,801);
    eg::next=1;now+=250;
    eg::Flurry(0,true,802).delivered(false,hp);
    check(eg::cnt[0]==1&&eg::need[0]==2,"failed delivery preserves the first draw");
    now+=eg::windowMs+1;
    request(0,1,false,0,"katana",nullptr,803);
    check(eg::cnt[0]==1&&eg::need[0]==1&&eg::stunBlockHitAt(0,now),"independent one-hit draw after a gap");
    now+=250;eg::next=2;
    request(0,1,false,0,"katana",nullptr,804);
    check(guardCues==1&&hp==260,"one-hit draw guards the next stroke");
    now+=250;request(0,1,false,0,"katana",nullptr,805);
    check(guardCues==2&&hp==260,"next roll cannot release an active guard");
    eg::countOn=false;g_stunBlock=0;loss=0;
    // Dec 12 E009.2: a genuine block at 107313656, then another distinct
    // light contact 469 ms later on the same enemy at 44.2 health.
    for(int plan:{gdg::V_TODAY,gdg::V_HIT,gdg::V_BLOCK}){
        reset();child=false;g_stunBlock=1;eg::countOn=true;eg::verdict=0;eg::next=2;
        now=107312687;regGen[0]++;hp=84.2f;loss=20;lethal=false;gdw::verdict=gdg::V_TODAY;
        request(0,1,false,0,"katana");now=107313140;request(0,1,false,0,"katana");
        float before=hp;lethal=true;fbEn=nullptr;gdw::verdict=plan;now=107313656;
        request(0,1,false,0,"katana");check(guardCues==1&&hp==before,"reported third blow blocks");
        gdw::verdict=gdg::V_HIT;now+=469;request(0,1,false,0,"katana");
        check(guardCues==2&&hp==before&&adultCalls==2,"469 ms follow-up blocked, no lethal injection");
        now+=230;request(0,1,false,0,"katana");
        check(guardCues==3&&hp==before,"699 ms follow-up covered");
        ++now;request(0,1,false,0,"katana");
        check(guardCues==3&&hp<before,"guard expires without perpetual renewal");
        eg::countOn=false;g_stunBlock=0;loss=0;
    }
    // E003.2. Two blocks of different blade passes 578 ms apart with
    // one AI press. A new light attack 562 ms later used to outlast
    // the original clock. Keep the actor neutral here to isolate pressure.
    reset();child=false;g_stunBlock=1;eg::countOn=true;eg::verdict=0;eg::next=2;
    ++regGen[0];hp=53;loss=75;lethal=true;gdw::tel={109770734,0};gdw::planAt=109770765;
    gdw::verdict=gdg::V_BLOCK;now=109771000;
    request(0,1,false,0,"katana",nullptr,109771641,109770984);
    check(guardCues==1 && engineAudio && hp==53,"first native decision");
    now=109771578;request(0,1,false,0,"katana",nullptr,109772314,109771562);
    check(guardCues==2 && !engineAudio && hp==53,"separate guard reaction on second swing, no second AI plan");
    const auto deadline=eg::guardUntil[0];
    now+=180;request(0,1,false,0,"katana",nullptr,109772314);
    check(guardCues==2 && deadline==eg::guardUntil[0],"same stroke cannot renew the window");
    gdw::verdict=gdg::V_HIT;now=109772140;
    request(0,1,false,0,"katana",nullptr,109772934,109772125);
    check(guardCues==3 && hp==53 && adultCalls==0 && eg::gRun[0]==3,"third light stroke during continuing guard cannot kill through it");
    gdw::tel={};gdw::planAt=0;
    now+=eg::windowMs;request(0,1,false,0,"katana",nullptr,109774000);
    check(guardCues==3 && adultCalls==1 && hp<53,"after final guard expires a fresh opening is allowed");
    // Dec 12. E004.4 steps out for 1234 ms, E006.4 for 1032 ms.
    // Next contact was a real light strike, with no new game plan.
    for(int gap:{1234,1032,700,1999})for(int plan:{gdg::V_TODAY,gdg::V_HIT,gdg::V_BLOCK,gdg::V_HOLD}){
        reset();child=false;eg::verdict=0;++regGen[0];hp=231.6f;loss=68.f;lethal=true;
        gdw::verdict=gdg::V_BLOCK;now+=3000;
        request(0,1,false,0,"katana",nullptr,771);
        gdw::verdict=plan;now+=gap;request(0,1,false,0,"katana",nullptr,772);
        check(guardCues==2 && !adultCalls && eg::gRun[0]==2 && hp==231.6f && gdw::held.i<0,"follow-up across retreat must block");
        const u64 until=eg::guardUntil[0];
        now+=200;request(0,1,false,0,"katana",nullptr,772);
        check(guardCues==2 && eg::guardUntil[0]==until,"repeated sample cannot renew a retreat block");
        now+=425;gdw::verdict=gdg::V_TODAY;request(0,1,false,0,"katana",nullptr,773);
        check(guardCues==3 && eg::gRun[0]==3 && hp==231.6f,"next physical stroke still requires a response");
    }
    for(int cause=0;cause<10;++cause){
        reset();child=false;eg::verdict=0;++regGen[0];hp=150;loss=30;lethal=true;
        gdw::verdict=gdg::V_BLOCK;now+=3000;request(0,1,false,0,"katana",nullptr,781);
        if(cause==0)++fp::rigEpoch;
        if(cause==1)++regGen[0];
        if(cause==2)eg::staleBreak=true;
        if(cause==3)gtr::lastActivity=now+400;
        if(cause==4){par={};par.en=reg[0];par.generation=regGen[0];par.at=now+250;}
        if(cause==5)hp-=10;
        if(cause==6)eg::evadeUntil[0]=now+750;
        if(cause==7)eg::guardMs=0;
        if(cause==8){now+=750;gdw::verdict=gdg::V_MISS;request(0,1,false,0,"katana",nullptr,782);}
        now+=cause==8?780:1610;gdw::verdict=gdg::V_HIT;
        request(0,1,false,cause==9?1:0,"katana",nullptr,783);
        check(guardCues==1 && adultCalls==1,"an interrupted block or heavy is not a retreat follow-up");
        eg::staleBreak=false;gtr::lastActivity=0;par={};eg::guardMs=700;
    }
    eg::countOn=false;g_stunBlock=0;loss=0;lethal=false;
    for(int result:{0,3}){
        reset();child=false;g_stunBlock=1;eg::countOn=true;eg::verdict=0;
        ++regGen[0];hp=52;loss=60;lethal=true;gdw::verdict=gdg::V_BLOCK;
        now+=2000;request(0,1,false,0,"katana",nullptr,222);
        now+=250;gdw::verdict=gdg::V_TODAY;eg::repeatDecision=result;
        request(0,1,false,0,"katana",nullptr,223);
        check(guardCues==1 && adultCalls==(result==0) && !eg::guardUntil[0],"a repeat honours escape and break rather than forcing another block");
        eg::countOn=false;g_stunBlock=0;loss=0;lethal=false;eg::repeatDecision=4;
    }
    // When both earned parry hits are spent, do not telegraph a finisher
    // on a low-health target. Its next light contact can be blocked locally.
    reset();child=false;gdw::verdict=gdg::V_HIT;eg::verdict=0;g_stunBlock=1;eg::countOn=true;
    now+=5000;hp=40;loss=20;lethal=true;
    par={};par.en=reg[0];par.guardDue=true;par.generation=regGen[0];par.hits=2;par.at=now-900;fbEn=nullptr;
    request(0,1,false,0,"katana");
    check(!par.guardDue && guardCues==1 && adultCalls==0 && hp==40,"spent parry opening protects low-health guard without attack");
    now+=380;gdw::verdict=gdg::V_HOLD;request(0,1,false,0,"katana");
    check(guardCues==2 && gdw::held.i<0,"guard followthrough does not wait for second AI plan");
    par={};eg::countOn=false;g_stunBlock=0;loss=0;
    // A low-health guard can use presentation only, with no injected record.
    for(int plan:{gdg::V_TODAY,gdg::V_HIT})for(int need:{1,2}){
        reset();child=false;gdw::verdict=plan;eg::verdict=0;eg::next=need;
        g_stunBlock=1;eg::countOn=true;regGen[0]++;hp=70;loss=0;lethal=false;
        request(0,1,false,0,"katana"); // reported success with no actual loss
        check(eg::cnt[0]==0 && !guardCues,"zero damage does not spend an opening");
        loss=20;
        for(int j=0;j<need;j++){now+=220;request(0,1,false,0,"katana");}
        check(!guardCues && hp==70-need*20,"allow one or two confirmed cuts");
        fbEn=nullptr;lethal=true;const int calls=adultCalls;now+=220;
        request(0,1,false,0,"katana");
        check(guardCues==1 && adultCalls==calls && !eg::cnt[0],"guard stops lethal repeat even without a safe native telegraph");
        lethal=false;eg::cnt[0]=need;eg::last[0]=now;gdw::active=true;
        request(0,1,false,0,"katana");gdw::active=false;
        check(guardCues==1 && adultCalls==calls+1,"mid-attack does not acquire a guard");
        eg::broken=true;request(0,1,false,0,"katana");eg::broken=false;
        check(guardCues==1 && adultCalls==calls+2,"guard break stays open");
        hp=70;now+=2500;request(0,1,false,0,"katana");
        check(guardCues==1 && adultCalls==calls+3,"expired streak permits a fresh opening");
        ++regGen[0]; request(0,1,false,0,"katana");
        check(guardCues==1 && adultCalls==calls+4,"new occupant cannot inherit a block");
        eg::countOn=false;g_stunBlock=0;loss=0;
    }
    // 16:45 run, E003.2. First two counter hits took 170.7 to 24.9.
    // A new parry query, 141 ms into a 1327 ms wind-up, must not refill it.
    for(int plan:{gdg::V_TODAY,gdg::V_HIT,gdg::V_HOLD,gdg::V_BLOCK}){
        reset();child=false;pcMode=3;g_parryImpact=true;eg::countOn=true;g_stunBlock=1;eg::next=2;
        eg::verdict=0;gdw::planCode=0;gdw::verdict=gdg::V_TODAY;gdw::active=false;
        ++regGen[0];hp=24.9f;loss=75;lethal=true;receipt={};fbEn=nullptr;
        par={};g_parOpenOld={};ppAtt=nullptr;ppFirst=0;
        par.en=reg[0];par.guardDue=true;par.generation=regGen[0];par.hits=2;par.at=137555906;
        now=137558406;request(0,1,false,0,"katana",nullptr,137559138,137558390);
        check(guardCues==1 && !adultCalls,"third contact blocked on last 24.9 HP");
        const u64 incoming=0x5aaff71d1cecac23ull;
        ctNote(reg[0],137558890,incoming,10,1171);
        ctNote(reg[0],137559015,incoming,10,1171);
        gdw::active=true;gtr::lastActivity=137559015;gdw::verdict=plan;
        now=137559031;
        check(deferredPlain(ctRec(reg[0])),"ordinary prediction needs native receipt");
        request(0,1,false,0,"katana",nullptr,137559692,137559015);
        check(hp==24.9f && guardCues==2 && !adultCalls && par.hits==2,"fourth remains blocked during unconfirmed query");
        ctNote(reg[0],137559410,incoming,10,1171);
        now=137559426;gtr::lastActivity=now-16;
        request(0,1,false,0,"katana",nullptr,137560087,137559410);
        check(hp==24.9f && guardCues==3 && !adultCalls,"same ongoing early query cannot erase the following guard");
        gdw::active=false;gtr::lastActivity=0;now=137560210;receipt={false,now,now};
        eg::Flurry::reconcile(0,now);
        check(par.at==now && !par.hits,"a real new parry opens its own counter");
        par.hits=1;eg::Flurry::reconcile(0,++now);
        check(par.hits==1,"repeated receipt cannot refresh a consumed counter");
        par={};receipt={};g_parryImpact=false;pcMode=0;
    }
    // Three actual failure sequences from the Dec 12 fight.
    {
        reset();child=false;eg::countOn=true;g_stunBlock=1;eg::next=2;
        eg::verdict=0;gdw::verdict=gdg::V_HIT;lethal=false;par={};g_parOpenOld={};
        ++regGen[0];hp=255;loss=86.6f;now=116830921;
        ppAtt=reg[0];ppFirst=now-400;cut=true;
        ctNote(reg[0],now-400,15,11,604);ctTab[0].queryBegan=116829546;
        gdw::active=true;g_lastSwingAt=now-31;request(0,1,false,0,"katana",nullptr,9001);
        check(guardCues==0 && adultCalls==1 && eg::cnt[0]==1,"attacking enemy takes the hit, without forgetting it");
        receipt={false,now,now};gdw::active=false;
        now=116832421;loss=58.1f;g_lastSwingAt=now-31;
        request(0,1,false,0,"katana",nullptr,9002);
        check(adultCalls==2 && par.hits==1 && par.at==116830921 && !strcmp(lastSource,"katana"),"delayed ordinary receipt carries the one real hit, not a second perfect bypass");
        // Simulate the actual LandedOpening destructor at the damage boundary.
        gdg::parHit(par,reg[0],g_lastSwingAt.load());par.generation=regGen[0];par.guardDue=true;
        now=116832953;cut=false;lethal=true;float atGuard=hp;
        request(0,1,false,0,"katana",nullptr,9003);
        now=116833515;request(0,1,false,0,"katana",nullptr,9004);
        check(hp==atGuard && guardCues==2 && par.hits==2,"third and fourth attacks cannot reopen the same ordinary parry");
        receipt={};ppAtt=nullptr;ppFirst=0;par={};fbEn=nullptr;
        reset();child=false;eg::verdict=0;gdw::verdict=gdg::V_HIT;
        ++regGen[0];hp=216;loss=63;lethal=false;
        now=116836593;ppAtt=reg[0];ppFirst=now-437;ctNote(reg[0],now-437,42,11,605);
        cut=true;gdw::active=true;request(0,1,false,0,"katana",nullptr,9011);
        gdw::active=false;now=116837515;loss=85;request(0,1,false,0,"katana",nullptr,9012);
        now=116838453;cut=false;lethal=true;request(0,1,false,0,"katana",nullptr,9013);
        check(hp==68 && guardCues==1 && adultCalls==2,"unconfirmed 11 cannot excuse the third hit after recovery");
        ppAtt=nullptr;ppFirst=0;fbEn=nullptr;
        reset();child=false;eg::verdict=0;gdw::verdict=gdg::V_BLOCK;
        ++regGen[0];lethal=false;hp=442.5f;loss=48.3f;now=116854078;
        request(0,1,false,0,"katana",nullptr,9021);
        hp-=.25f;now=116854515;gdw::verdict=gdg::V_HIT;
        request(0,1,false,0,"katana",nullptr,9022);
        check(hp==442.25f && guardCues==2 && adultCalls==1 && strstr(lastSource,"block record"),"fractional HP loss cannot remove a repeat block at +437 ms");
        ++regGen[0];eg::countOn=false;g_stunBlock=0;loss=0;par={};fbEn=nullptr;
    }
    // E003.2. A pending flurry plan held the first guard until 113031875.
    // Use the real clip admission clock and the original contact timestamps.
    reset();child=false;eg::countOn=true;g_stunBlock=1;eg::next=1;eg::verdict=0;
    ++regGen[0];hp=300;loss=86.6f;lethal=false;gdw::held={};gdw::tel={};gdw::planAt=0;
    auto &animation=gtr::r6::animation[0];animation={};
    now=113031218;gdw::verdict=gdg::V_TODAY;
    request(0,1,false,0,"katana",nullptr,113031878,113031203);
    check(adultCalls==1 && hp<214 && eg::cnt[0]==1 && fbEn==reg[0] && !guardCues,
          "the opening hit spends the one-hit allowance");
    const float remaining=hp;
    loss=0; // The native BLOCKED record costs posture only.
    gdw::tel={113031593,0};gdw::verdict=gdg::V_HOLD;now=113031656;
    request(0,1,false,0,"katana",nullptr,113032419,113031640);
    check(gdw::held.i<0 && guardCues==1 && eg::gRun[0]==1 && hp==remaining &&
          animation.pending && animation.key.stroke==113032419 && animation.key.at==113031640 &&
          animation.step(113031703)==guard_response::Step::Replay,
          "first owed guard reaches playback while the native plan is pending");
    animation.pending=false; // Simulate a successful launch.
    gdw::verdict=gdg::V_TODAY;now=113032125;
    request(0,1,false,0,"katana",nullptr,113032799,113032109);
    check(gdw::held.i<0 && guardCues==2 && eg::gRun[0]==2 && hp==remaining &&
          animation.pending && animation.key.stroke==113032799 && animation.key.at==113032109 &&
          animation.step(113032171)==guard_response::Step::Replay,
          "next physical pass gets its own guard at the recorded 62 ms tick");
    // Control: the same pending verdict on a new actor with no spent allowance.
    reset();child=false;++regGen[0];gdw::held={};animation={};fbEn=nullptr;
    now=113033125;gdw::tel={now-63,0};gdw::verdict=gdg::V_HOLD;
    releasedTouch={reg[0],7,now-800,113033799,now-16,fp::rigEpoch.load(),true};
    request(0,1,false,0,"katana",nullptr,113033799,now-16);
    check(gdw::held.deferred.early && gdw::held.deferred.matches(reg[0],113033799,now-16,fp::rigEpoch.load()),
          "guard-plan delay retains the same early blade touch");
    releasedTouch={};
    check(gdw::held.i==0 && gdw::held.stroke==113033799 && gdw::held.feedbackAt==now-16 &&
          !guardCues && !animation.pending && !adultCalls,"ordinary pending guard still waits for its native plan");
    ++fp::rigEpoch;
    gdwHeldTick();
    check(gdw::held.i==-1 && !adultCalls && !guardCues,
        "held overlap discarded on hero replacement even if plan never came");
    --fp::rigEpoch;
    gdw::held={};gdw::tel={};eg::countOn=false;g_stunBlock=0;
    reset();child=false;strike(0,1,true,0,"katana (Ghost Stance: lethal, unblockable)",nullptr);check(nativeCalls==0&&adultCalls==1,"direct adult lethal path preserved");
    // Dec 15. Native ordinary result despite a speculative perfect offer.
    // A reversed pass, a shield retry and a late guard plan share one target.
    reset();child=false;pcMode=3;g_parryImpact=true;eg::countOn=false;g_stunBlock=0;
    ++regGen[0];loss=10;hp=300;par={};g_parOpenOld={};gdw::active=false;
    const u64 impact=373864937;
    ctNote(reg[0],impact-344,102,11,2675);
    ppAtt=reg[0];ppFirst=impact;ctTab[0].first=impact;cut=true;ppInvulnMs=40;
    nativeTurns[0]={reg[0],nullptr,2675,impact-562,impact,10,false,fp::rigEpoch.load()};
    receipt={false,impact,impact};
    gdw::verdict=gdg::V_HIT;
    for(int delay : {125,141,187,188,297}){
        now=impact+delay;g_lastSwingBeganTick=now-32;g_lastSwingAt=now-16;
        const auto id=now+4800;
        request(0,1,false,0,"katana",nullptr,id,now);
        check(!adultCalls && !guardCues && hp==300 && !par.hits && bladeClaimed(0,id),
              "fresh reversed touch cannot bypass an ordinary receipt with a speculative perfect");
        now=impact+430;request(0,1,false,0,"katana",nullptr,id,now);
        check(!adultCalls,"a retry of the same pass cannot land through the shield");
    }
    now=impact+470;
    request(0,1,false,2,"katana",nullptr,now+6000,impact+299);
    check(!adultCalls && !par.hits && !guardCues,"hold expiry cannot transform a protected touch into a hit");
    request(0,1,false,0,"katana",nullptr,now+6020,impact+300);
    check(adultCalls==1 && hp==290,"new ordinary touch at the boundary still reaches the victim");
    ++regGen[0];nativeTurns[0].outcome=11;receipt={true,impact,0};
    now=impact+109;request(0,1,false,0,"katana",nullptr,now+6230,now);
    check(adultCalls==2 && strstr(lastSource,"perfect-parry counter"),"confirmed +109 ms perfect counter stays eligible");
    now=impact+187;request(0,1,false,0,"katana",nullptr,now+6300,now);
    check(adultCalls==3 && strstr(lastSource,"perfect-parry counter"),"genuine perfect receipt retains its faster counter");
    reset();child=false;++regGen[0];eg::countOn=false;eg::on=0;gdw::ready=false;gdw::active=false;eg::verdict=0;
    g_parryImpact=false;pcMode=0;ppAtt=nullptr;ppFirst=0;receipt={};for(auto &t:nativeTurns)t={};
    assistOn=true;pend={};releasedTouch={reg[0],7,now-800,113035000,now-63,fp::rigEpoch.load(),true};
    request(0,1,false,0,"katana",nullptr,113035000,now-63);
    check(pend.i==0 && pend.deferred.early && pend.deferred.matches(reg[0],113035000,now-63,fp::rigEpoch.load()),
          "optional native assist retains the original blade touch");
    releasedTouch={};const auto oldAssist=pend;
    now=pend.at+1;++fp::rigEpoch;assistTick();
    check(pend.i==-1 && !adultCalls,"assist cannot replay old avatar hit against reused actor");
    --fp::rigEpoch;pend=oldAssist;assistTick();
    check(pend.i==-1 && adultCalls==1 && !releasedTouch.actor,"same-avatar assist executes exactly once");
    assistOn=false;releasedTouch={};
    std::printf("request routing: %d failures\n",errors);return errors?1:0;
}
'''
if 'static u64 ordinaryWindowAt(' in source:
    prelude+=r"""
static const char* enemyLabel(u8*){return "target";}
static bool khotunDefFree(u8*){return false;}
static u64 regBornAt[NR]{};
"""
    prelude+=source[source.index("struct NativeTurn {"):source.index("static std::atomic<bool> nativeTurnPending")]
    prelude+=source[source.index("static u64 ordinaryWindowAt("):source.index("struct AttackProof {")]
    i=source.index("static bool ordinaryParryProtected(")
    prelude+=source[i:source.index("\n}",i)+2]
records=source[source.index('struct CtRec {'):source.index('// a queued touch at its release:')]
prelude=prelude.replace('@DEFENSE_RECORDS@',records)
if 'struct Flurry {' in source:
    guard=source[source.index('static u64 stunBlockHitAt(int i,u64 at) {'):source.index('static int judge(int i,',source.index('static u64 stunBlockHitAt(int i,u64 at) {'))]
    guard+=source[source.index('struct Flurry {'):source.index('} // namespace eg',source.index('struct Flurry {'))]
    prelude=prelude.replace('@EG_FLURRY@',guard)
else:
    prelude=prelude.replace('@EG_FLURRY@','')

if 'static bool takeDodgeCounter(' in source:
    prelude+=r"""
#include "dodge_recovery.h"
namespace fp { static u8 *heroPtr(){return storage+0x8100;} }
static int g_rollActionLock;
static void AcquireSRWLockShared(int*){} static void ReleaseSRWLockShared(int*){}
static std::atomic<u64> g_dodgeAt{0},g_jinHurtAt{0},g_jinDownAt{0},g_dodgeHealthLossAt{0};
static std::atomic<int>g_jinMode{1};
static dodge_recovery::Cycle g_dodgeCycle;
static int g_dodgeFlank=1,g_dodgeFlankMs=3000;
static u64 dgMark[NR]{}; static u32 dgGen[NR]{};
"""
    prelude+=source[source.index('static int g_dodgeNoHitMs ='):source.index('// Use the original contact on the game clock.')]
    prelude+=source[source.index('static bool takeDodgeCounter('):source.index('static void unhitAskFor(int i,u64 stroke=0) {')]
    tests=tests.replace('    std::printf("request routing:', r"""
    // Reproduce the .232 duel and its earlier failed dodge. The native
    // reaction can match a last query from before the dodge press.
    const u64 base=403807609, attack=0x1a2a1c118ae54915ull;
    auto prepareDodge=[&](u64 t){
        reset();child=false;pcMode=3;g_parryImpact=true;eg::on=true;eg::countOn=true;
        ++regGen[0];g_stunBlock=1;gdw::t_resume=false;gdw::tel={};gdw::held={};gdw::active=false;
        gdw::gate=true;gdw::ready=true;gdw::verdict=gdg::V_TODAY;eg::verdict=4;eg::broken=false;
        eg::next=2;g_jinMode=1;hp=300;loss=10;par={};g_parOpenOld={};ppAtt=nullptr;
        cut=false;ppFirst=0;receipt={};g_dodgeCycle={};g_dodgeAt=t;g_jinHurtAt=0;
        g_jinDownAt=0;g_dodgeHealthLossAt=0;dgMark[0]=t;dgGen[0]=regGen[0];
        g_dodgeCycle.launch(fp::heroPtr(),fp::rigEpoch.load(),dodge_recovery::sidestepId,t,t);
        g_dodgeCycle.mode(fp::heroPtr(),fp::rigEpoch.load(),1,16,t);
        g_dodgeCycle.mode(fp::heroPtr(),fp::rigEpoch.load(),16,1,t+531);
        observedAttacks={};auto& a=observedAttacks.forActor(reg[0]);
        a.query(attack,t-422);a.query(attack,t-31);a.nativeParry=t+62;
        nativeTurns[0]={reg[0],nullptr,58,t-422,t+62,10,false,fp::rigEpoch.load(),attack};
        now=t+969;g_lastSwingBeganTick=now-57;g_lastSwingAt=now-32;
    };
    prepareDodge(base);
    for(u64 delay : {78,109,699}){
        request(0,1,false,0,"katana",nullptr,base+delay+4800,base+delay,base+delay-32);
        check(hp==300 && !adultCalls && !guardCues,"a delayed dodge touch cannot deal damage or consume the counter");
    }
    request(0,1,false,0,"katana",nullptr,403813341,403808578,403808522);
    check(hp==290 && !guardCues && adultCalls==1 && !par.en && eg::cnt[0]==1,
          "fresh contact beats raised guard once and counts as one normal hit");
    now=403809046;g_lastSwingAt=now-31;
    request(0,1,false,0,"katana",nullptr,403813809,now,now-56);
    check(hp==290 && guardCues==1,"second slash cannot reuse the dodge to ignore normal guard");
    for(int fault=0;fault<16;fault++){
        const auto t=base+10000*(fault+1);prepareDodge(t);
        auto &a=observedAttacks.forActor(reg[0]);u64 began=now-56;
        switch(fault){
            case 0: dgMark[0]=0;break;
            case 1: ++dgGen[0];break;
            case 2: ++g_dodgeCycle.scene;break;
            case 3: g_dodgeCycle.hero=nullptr;break;
            case 4: g_dodgeHealthLossAt=t+93;break; // HP recovered, but he was hit
            case 5: g_jinHurtAt=t+93;break;
            case 6: g_jinDownAt=t+93;break;
            case 7: a.nativeBlock=t+51;break;
            case 8: a.nativePerfect=t+56;break;
            case 9: a.startWindup(t+731);break;
            case 10: a.query(attack+1,t+690);break;
            case 11: a.nativeParry=0;break; // old query alone
            case 12: began=0;break; // assisted, no measured contact
            case 13: began=t+401;break; // started inside the dodge animation
            case 14: g_dodgeCycle.recovered=false;break;
            case 15: ++g_dodgeAt;break;
        }
        request(0,1,false,0,"katana",nullptr,now+4750,now,began);
        check(hp==300 && guardCues==1,"only a matched clean evasion and measured swing open a guard");
    }
    prepareDodge(base+180000);
    gdw::verdict=gdg::V_MISS;
    request(0,1,false,0,"katana",nullptr,now+4750,now,now-56);
    check(!adultCalls && !guardCues && hp==300,"opponent's native dodge remains a miss");
    prepareDodge(base+190000);
    gdw::verdict=gdg::V_BLOCK;
    request(0,1,false,0,"katana",nullptr,now+4750,now,now-56);
    check(adultCalls==1 && !guardCues && hp==290,"matching counter also defeats a planned block");
    prepareDodge(base+200000);
    nativeTurns[1]={reg[0],nullptr,80,now-340,now-299,10,false,fp::rigEpoch.load(),attack+1};
    request(0,1,false,0,"katana",nullptr,now+4750,now,now-56);
    check(!adultCalls && !guardCues && hp==300,"another parry's 300ms protection wins after dodge cooldown");
    nativeTurns[1]={};
    prepareDodge(base+210000);
    now=g_dodgeAt.load()+699;g_jinMode=1;
    request(0,1,false,1,"katana",nullptr,now+4750,now,now-56);
    check(!adultCalls && !guardCues && hp==300,"active dodge cooldown covers the heavy contact");
    ++now;
    request(0,1,false,0,"katana",nullptr,now+4770,now,now-56);
    check(adultCalls==1 && !guardCues && hp==290,"fresh stroke contacting exactly at cooldown exit allowed");
    prepareDodge(base+220000);
    child=true;now=g_dodgeAt.load()+120;
    request(0,1,false,0,"katana",nullptr,now+4750,now,now-56);
    check(nativeCalls==1 && !adultCalls,"adult dodge state never routes Young Jin");
    std::printf("request routing:""")
    assert "fresh contact beats raised guard" in tests

out.mkdir(parents=True,exist_ok=True)
name='request'
cpp=out/(name+'.cpp');exe=out/(name+'.exe');cpp.write_text(prelude+request+tests)
subprocess.run([str(args.compiler/'clang++.exe'),'-std=c++17','-O0','-static','-I'+str(root/'mod/src'),str(cpp),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)

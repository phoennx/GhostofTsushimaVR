#include "training_defense.h"
#include "combat_contact_identity.h"
#if __has_include("windup_cut.h")
#include "windup_cut.h"
#else
namespace windup_cut { struct Stamp {}; } // Historical source replay.
#endif
#include "guard.h"
#include "dodge_recovery.h"
#include "parry_recovery_walk.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
using u8=unsigned char;using u64=uint64_t;using u32=uint32_t;
using SRWLOCK=int;
#define SRWLOCK_INIT 0
static void AcquireSRWLockExclusive(int *p){if(*p)std::abort();*p=1;}
static void ReleaseSRWLockExclusive(int *p){*p=0;}
static void AcquireSRWLockShared(int *p){AcquireSRWLockExclusive(p);}
static void ReleaseSRWLockShared(int *p){ReleaseSRWLockExclusive(p);}
static SRWLOCK g_rollActionLock=SRWLOCK_INIT;
static dodge_recovery::Cycle g_dodgeCycle;
static std::atomic<u64> g_dodgeAt{0};
static u64 uptime=90000;
static u64 GetTickCount64(){return uptime;}
static std::atomic<u32> t_tick{42};
static u32 GetCurrentThreadId(){return 42;}
static void logf(const char*,...){}
static bool readable(const void* p,size_t){return p!=nullptr;}
static bool g_playFlat=false;
static std::atomic<u64> g_lastSwingAt{0},g_lastSwingBeganTick{0},g_lastSwingBeganAt{0},g_mode16At{0};
static std::atomic<int> g_mythStandoff{0},g_ghOn{0},g_mythNoHits{0},g_flatRender{0};
static std::atomic<u8*> ppAtt{nullptr},parriedAtt{nullptr};
static std::atomic<u64> ppAt{0},ppFirst{0},parriedAt{0},g_parriedFirst{0};
static int g_parryImpact=1,g_realBlowOnly=1,g_windupThird=1,g_freshMs=500,pcPostDefMs=300;
static int ppInvulnMs=40,ripMinMs=250,ppOpenMs=2000,parriedOpenMs=1500,pcMode=3,g_atkInvuln=1;
static float ppMult=2.5f;
static u32 windupMs=900;
static u32 windupMsFor(u64){return windupMs;}
static bool windupOpenEnemy(u8*,u64){return false;}
static bool khotunDefFree(u8*){return false;}
static bool activityBody(){return false;}
static int clsOf(u8*){return 14;}
static const char *enemyLabel(u8*){return "fixture";}
alignas(8) static u8 heroBody[0x9d0]{},defense[0x1648]{},nativeResult[0x30]{};
namespace fp {static u8* heroPtr(){return heroBody;}static std::atomic<int> rigKind{655};static std::atomic<u64> rigEpoch{1};}
namespace vrin {static bool third=false;static bool manualThird(){return third;}}
alignas(8) static u8 enemies[2][0x1978]{}, ai[2][0x578]{},comps[2][0x680]{};
static constexpr int NR=2;
static u8* reg[NR]={enemies[0],enemies[1]};
static u32 regGen[NR]={1,1};
static u64 regBornAt[NR]={1000,1000};
static int regIdx(const u8 *a){return a==reg[0]?0:a==reg[1]?1:-1;}
static u64 deliveringStroke=0,deliveringTouch=0;
static combat_contact::DeferredTouch releasedTouch{};
static struct { void record(uintptr_t,uintptr_t,u32,u64,u64,u64,int){} } g_defenseConfirmations;
struct TestQuery {
    u8 *att;u64 atk;int ninj=1;bool physicalClock=false;u64 physicalAt=0,defendingPass=0;
    struct Delivery {u64 query=0;} earned{};u64 pending=0;
};
static std::atomic<u64> fixturePass{0},physicalStroke{0},lastRecognizedPhysical{0};
static auto& defenseSampleStroke=fixturePass;
static void latchSet(u8*,u64,int,u64,const TestQuery::Delivery* = nullptr){}
namespace fp {static void heightDefended(int){} }
static u8* ctAtt=nullptr;
static u64 ctAt=0;
static std::atomic<u8*> g_pendTurnAtt{nullptr},g_defFirstAtt{nullptr};
static std::atomic<u64> g_defAtk{0},g_defLast{0},g_defFirst{0};static std::atomic<int> g_defKind{0};
namespace icpt {static struct {void rearm(){}} trk; }
#include <algorithm>
static constexpr int bladeQueueSize=16;
static u64 nDeflectDrops=0,refusedCount=0,releasedCount=0,releasedPass=0,releasedAt=0;
static bool alive(const u8 *p){return p!=nullptr;}
static void unhitAskFor(int,u64){}
static void settleBlade(int){++refusedCount;}
struct Req { int i;float mult;u8 kill,kind;float ctc[6];bool hasC;u32 gen;u64 stroke,touchedAt;combat_contact::LateIntercept intercept;u64 physicalBegan;int shieldSlot;int plate;windup_cut::Stamp window{};
    const int *surface() const {return shieldSlot ? &plate : nullptr;}
};
static bool replayDefense=false,replayRefused=false,replayBonus=false;
static combat_contact::DeferredTouch replaySeen{};
static void request(int,float,bool,int,const char*,const float*,u64,u64,u64,int=0,const int* =nullptr,windup_cut::Stamp = {});
static bool fixtureDodge=false;
static bool dodgeFlankOpen(u8*,u64){return fixtureDodge;}

static int shieldId(int i){return 2+i*3;}
static std::atomic<u32> g_renderEpoch{1};
static struct {float unitsPerM=1.f;int xr=4;} g_cfg;
namespace contact {struct Input {int target=1;u64 stroke=0;int shieldSlot=0;float speed=12.f;};}
static int ripOn=1,g_turnGamePlain=1,nTurnGamePlain=0;
static std::atomic<u8*> ripAtt{nullptr},parAtt{nullptr},g_plainTurnAtt{nullptr};
static std::atomic<u64> ripAt{0},swingLastSL{0},g_jinMode{0},g_jinActStopAt{0},g_jinAct{0},g_jinActId{0},g_jinActAt{0},nativeTurnMeleeAt{0},g_plainTurnAt{0},parAt{0};
static void witnessRecovery(parry_recovery_walk::Witness){}
namespace gtr {
static int dueMs=200,dueDiv=4;
static bool isMeleeDef(u64 d){return d!=0;}
namespace icpt {static int leadMs=245,on=1;}

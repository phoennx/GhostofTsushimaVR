#include <cassert>
#include <cstdio>
#include <cstring>
#include "../mod/src/contact_runtime.h"
#include "../mod/src/world_sparks_math.h"
#include "../mod/src/world_sparks_view.h"
#include <windows.h>
#include "../mod/src/gotvr_shared.h"
using u64=uint64_t;using u32=uint32_t;
static GvShared shared{};static GvShared *S=&shared;static u32 g_consumedLocalOrigin=3;
#include "../mod/src/contact_world_sparks.inc"
#include "../mod/src/fragment_runtime.h"
#include "../mod/src/combat_blood.h"
#include <atomic>
namespace combat_fixture {
namespace game_layout { static bool updated=true; }
static uintptr_t g_base=0x140000000ull;
static std::atomic<u32> t_tick{0},g_renderEpoch{7},g_consumedLocalOrigin{11};
static bool g_playFlat=false,readable=true;
static std::atomic<bool> g_flatRender{false};
static struct { int xr=4; } g_cfg;
static float g_nativeUnitsPerM=100.f;
static unsigned char preference=1;
static int reads=0;
static bool safeCopy(void *d,const void *p,size_t n){
    ++reads;
    assert(n==1 && uintptr_t(p)==g_base+(game_layout::updated?death_fx::november:death_fx::june).preference);
    if(!readable)return false;
    std::memcpy(d,&preference,1);return true;
}
#include "../mod/src/combat_blood_game.inc"
static void verify(){
    auto send=[](bool cut=true){return publishCombatBlood({125,230,146},{3,4,0},cut);};
    maintainCombatBlood();assert(!reads);
    assert(!send()); // No writer outside the simulation thread.
    t_tick=GetCurrentThreadId();
    g_playFlat=true;assert(!send());g_playFlat=false;
    g_flatRender=true;assert(!send());g_flatRender=false;
    g_cfg.xr=0;assert(!send());g_cfg.xr=4;
    readable=false;assert(!send());readable=true;
    preference=0;assert(!send());preference=1;
    assert(!publishCombatBlood({1,2,NAN},{1,0,0},true));
    assert(!publishCombatBlood({1,2,3},{},true));
    assert(!S->combatBloodSeq);
    S->wipeDroplet.id=120;S->worldSpark.id=121;
    assert(send(false)==1);
    game_layout::updated=false;
    assert(send()==2 && send()==3);
    assert(S->combatBloodSeq==6);
    world_spark_event::Event entries[GV_COMBAT_BLOOD]{};
    assert(gvRead(&S->combatBloodSeq,[&]{memcpy(entries,S->combatBlood,sizeof entries);}));
    for(unsigned i=0;i<GV_COMBAT_BLOOD;++i){
        auto &e=entries[i];
        assert(e.id==i+1 && e.epoch==7 && e.localOrigin==11);
        assert(e.point[0]==1.25f && fabsf(e.point[2]-1.46f)<.0001f && e.units==100);
        assert(fabsf(e.normal[0]-.6f)<.0001f && fabsf(e.normal[1]-.8f)<.0001f);
        assert(e.power==(i?1.f:.7f));
    }
    assert(send()==4 && S->combatBlood[0].id==4 && S->combatBlood[1].id==2);
    assert(S->wipeDroplet.id==120 && S->worldSpark.id==121);
    preference=0;maintainCombatBlood();
    for(auto &e:S->combatBlood)assert(!e.id);
    assert(S->wipeDroplet.id==120 && S->worldSpark.id==121);
    float blade[]{150,210,160,0,350,40},base[]{160,208,15},player[]{35,208,12};
    assert(!publishWindupBlood(blade,base,player)); // Blood disabled.
    preference=1;
    assert(!publishWindupBlood(nullptr,base,player));
    blade[3]=NAN;assert(!publishWindupBlood(blade,base,player));blade[3]=0;
    blade[0]+=300;assert(!publishWindupBlood(blade,base,player));blade[0]-=300;
    const auto serial=publishWindupBlood(blade,base,player);
    assert(serial==5);
    auto &w=S->combatBlood[1];assert(w.id==serial && w.power==.7f);
    assert(fabsf(w.point[0]-1.46f)<.0001f && fabsf(w.point[1]-2.10f)<.0001f && w.normal[0]<0 && w.normal[1]>0);
    preference=0;maintainCombatBlood();
    auto e=entries[0];e.issuedMs=0xffffffffull-100u;
    gvPublishCombatBlood(S,e);
    assert(gvCombatBloodPending(S,e.issuedMs));
    assert(gvCombatBloodPending(S,e.issuedMs+359));
    assert(!gvCombatBloodPending(S,e.issuedMs+360));
    assert(!gvCombatBloodPending(S,e.issuedMs+2024));
    S->combatBloodSeq=0;S->wipeDroplet={};S->worldSpark={};
    world_sparks::Burst burst{{.1f,1.2f,1.4f},{1,0,0},1,13};
    int checks=0;
    for(int hz:{20,30,36,45,60,72,80,90,120,144,240}){
        for(int id=1;id<=64;++id){
            burst.seed=id;
            for(int k=0;k<10;++k){
                const float age=.01f*k;
                const auto a=combat_blood::sample(burst,0,age);
                const float dt=1.f/hz;
                const auto b=combat_blood::sample(burst,0,age+dt);
                const auto c=combat_blood::sample(burst,0,age+2*dt);
                assert(a.opacity>.5f && b.opacity>.5f && c.opacity>.5f);
                assert(a.head[0]<b.head[0] && b.head[0]<c.head[0]);
                assert(b.head[2]-a.head[2]>c.head[2]-b.head[2]);
                assert(b.head[0]>b.tail[0] && b.radius>.003f);
                ++checks;
            }
        }
    }
    printf("PASS %d combat blood motion checks plus publication, lifetime, ring, setting and writer ownership\n",checks);
}
}
using namespace contact_constraints;
struct World {Kind kind=Kind::World;bool known=true,enabled=true;};
static bool query(void *opaque,const Sweep *s,unsigned n,Hit *out){
 auto w=*static_cast<World*>(opaque);
 for(unsigned i=0;i<n;++i){out[i]={};if(w.enabled&&s[i].to.x+s[i].radius>0){
 out[i].touching=true;out[i].surface=123;out[i].point={0,s[i].to.y,s[i].to.z};out[i].normal={-1,0,0};out[i].kind=w.kind;out[i].motionKnown=w.known;
 out[i].fraction=.5f;}}return true;
}
static Result strike(Part part,Kind kind,bool hardware=false,bool known=true){
 State state;World world{kind,known,true};Point p{{-.1f,0,0},.01f,part};p.gripHardware=hardware;
 Frame f;f.valid=true;f.hands=f.weapons=true;f.epoch=1;f.sample=1000000000;f.points=&p;f.count=1;
 auto clear=state.step(f,query,&world);assert(clear.valid);
 p.position.x=.01f;f.sample+=16000000;auto hit=state.step(f,query,&world);return hit;
}
int main(){
 combat_fixture::verify();
 {
  int world, hud, fade, effect;
  int* layers[4]={&world,&hud,&fade,nullptr};
  uint32_t count=3;
  assert(!world_spark_event::placeBelowOverlays(layers,count,3,1,&effect));
  assert(count==3&&layers[0]==&world&&layers[1]==&hud&&layers[2]==&fade);
  assert(world_spark_event::placeBelowOverlays(layers,count,4,1,&effect));
  assert(count==4&&layers[0]==&world&&layers[1]==&effect&&layers[2]==&hud&&layers[3]==&fade);
  assert(!world_spark_event::placeBelowOverlays(layers,count,24,1,&effect));
 }

 worldSparkOutput=+[](world_spark_event::Event e){gvPublishWorldSpark(S,e,g_consumedLocalOrigin);};
 auto blade=strike(Part::Weapon,Kind::World);assert(blade.valid&&blade.bladeWorldCount==1&&blade.bladeWorld[0].speed>1.5f&&blade.bladeWorld[0].point[0]==0);
 assert(strike(Part::Hand,Kind::World).bladeWorldCount==0);
 assert(strike(Part::Weapon,Kind::World,true).bladeWorldCount==0);
 assert(strike(Part::Weapon,Kind::Player).bladeWorldCount==0);
 assert(strike(Part::Weapon,Kind::Living).bladeWorldCount==0);
 assert(strike(Part::Weapon,Kind::ActorAttachment).bladeWorldCount==0);
 assert(!strike(Part::Weapon,Kind::World,false,false).bladeWorld[0].known);
 contact_runtime::Group g;contact_runtime::Capsule c{{0,0,0},{0,.1f,0},.01f,.1f,true};
 assert(g.capsule(c));for(unsigned i=0;i<g.count;++i)assert(g.points[i].gripHardware);
 world_spark_event::Gate gate;world_spark_event::Contact event;u64 id=0;
 auto step=[&](u64 t,bool verified,bool metal,const world_spark_event::Contact *a,unsigned n){return gate.step(1,77,t,verified,metal,a,n,event,id);};
 const auto fast=blade.bladeWorld[0];auto slow=fast;slow.speed=.2f;
 assert(!step(1000000000,true,true,nullptr,0));
 assert(step(1016000000,true,true,&fast,1)&&event.point[0]==0&&id);
 assert(!step(1016000000,true,true,&fast,1)); // duplicate/paired pose
 assert(!step(1032000000,true,true,&fast,1)); // pressure
 assert(!step(1048000000,true,true,&slow,1));
 assert(!step(1064000000,true,true,&fast,1)); // speeding up while held is not onset
 assert(!step(1160000000,true,true,nullptr,0));
 assert(step(1176000000,true,true,&fast,1));
 assert(!step(1192000000,false,true,&fast,1)); // unverified scene revokes
 assert(!step(1208000000,true,true,&fast,1)); // reenable in contact
 assert(!step(1224000000,true,false,&fast,1)); // wooden/training
 assert(!step(1240000000,true,true,nullptr,0));
 assert(!step(1256000000,true,true,&slow,1)); // slow onset consumed
 assert(!step(1272000000,true,true,&fast,1));
 assert(!step(1000000000,true,true,&fast,1)); // rollback
 Result empty;worldSparksStop();
 worldSparksSample(5,88,2000000000,2000,9,100,true,true,empty);
 worldSparksSample(5,88,2016000000,2016,9,100,true,true,blade);
 assert(shared.worldSpark.id&&shared.worldSpark.issuedMs==2016&&shared.worldSpark.point[0]==0&&shared.worldSpark.epoch==9);
 auto saved=shared.worldSpark;
 worldSparksSample(5,88,2032000000,2032,9,100,true,true,blade);assert(shared.worldSpark.id==saved.id);
 worldSparksSample(5,88,2048000000,2048,9,100,false,true,blade);assert(!shared.worldSpark.id);
 assert(world_spark_event::live(saved,2020,9,3));assert(!world_spark_event::live(saved,2276,9,3));assert(!world_spark_event::live(saved,2020,10,3));assert(!world_spark_event::live(saved,2020,9,4));
 world_spark_event::Eye eyes[2]={{true,true,9,3,false},{true,true,9,3,false}};
 assert(world_spark_event::pair(saved,2020,9,3,true,eyes));
 for(unsigned eye=0;eye<2;++eye){
  const auto original=eyes[eye];
  eyes[eye].anchor=false;assert(!world_spark_event::pair(saved,2020,9,3,true,eyes));eyes[eye]=original;
  eyes[eye].epoch=10;assert(!world_spark_event::pair(saved,2020,9,3,true,eyes));eyes[eye]=original;
  eyes[eye].origin=4;assert(!world_spark_event::pair(saved,2020,9,3,true,eyes));eyes[eye]=original;
  eyes[eye].flat=true;assert(!world_spark_event::pair(saved,2020,9,3,true,eyes));eyes[eye]=original;
 }
 assert(!world_spark_event::pair(saved,2020,9,3,false,eyes));
 assert(world_spark_event::occluded(.1f,.1f,2)); // wall 1m ahead of spark 2m
 assert(!world_spark_event::occluded(.1f,.02f,2));
 assert(!world_spark_event::occluded(.1f,.05f,2)); // contact surface bias
 assert(!world_spark_event::occluded(0,.1f,2)); // missing depth never guessed
 world_sparks::Camera cam;cam.units=100;cam.basis[0]=cam.basis[4]=cam.basis[8]=100;
 cam.fov[0]=-.7f;cam.fov[1]=.9f;cam.fov[2]=.8f;cam.fov[3]=-.6f;
 float at[3]={0,0,-1},x,y,scale,z;assert(world_sparks::ToImage(at,cam,0,&x,&y,&scale,&z)&&fabsf(z-1)<1e-6);
 auto right=cam;cam.p[0]=-.032f;right.p[0]=.032f;float xr,yr,sr,zr;
 assert(world_sparks::ToImage(at,cam,0,&x,&y,&scale,&z)&&world_sparks::ToImage(at,right,0,&xr,&yr,&sr,&zr));assert(x>xr&&fabsf(y-yr)<1e-6);
 auto moved=cam;moved.origin[0]=30;float shifted[3]={.3f,0,-1};float xx,yy,ss;assert(world_sparks::ToImage(shifted,moved,0,&xx,&yy,&ss)&&fabsf(xx-x)<1e-5);
 // Rebased image pose moved a metre and turned 90 degrees, while the
 // original captured world camera and its projected contact are unchanged.
 auto rebased=cam;const float rawQ[4]={0,0,0,1},rawP[3]={cam.p[0],0,0};
 const float publishedQ[4]={0,.70710678f,0,.70710678f},publishedP[3]={1,0,0};
 memcpy(rebased.q,publishedQ,16);memcpy(rebased.p,publishedP,12);
 assert(world_sparks::InCaptureAnchor(rebased,rawQ,rawP,publishedQ,publishedP));
 assert(world_sparks::ToImage(at,rebased,0,&xx,&yy,&ss)&&fabsf(xx-x)<1e-5&&fabsf(yy-y)<1e-5);
 // The synthesized other eye is offset from A in A's capture anchor;
 // giving it an older B origin would produce an incorrect disparity.
 auto synthetic=right;memcpy(synthetic.q,publishedQ,16);
 synthetic.p[0]=publishedP[0];synthetic.p[1]=0;synthetic.p[2]=-.064f;
 assert(world_sparks::InCaptureAnchor(synthetic,rawQ,rawP,publishedQ,publishedP));
 assert(world_sparks::ToImage(at,synthetic,0,&xx,&yy,&ss)&&fabsf(xx-xr)<1e-5);
 auto bad=cam;bad.basis[8]=0;assert(!world_sparks::ToImage(at,bad,0,&x,&y,&scale));
 world_sparks::Burst b;memcpy(b.at,at,12);b.away[1]=1;b.power=.5f;b.seed=7;
 world_sparks::Shown a{},bb{};assert(world_sparks::Project(b,.05f,cam,1,1,&a));assert(world_sparks::Project(b,.05f,right,1,1,&bb));
 assert(a.strength&&bb.strength);assert(!world_sparks::Project(b,.3f,cam,1,1,&a));
 float pos[3],pos2[3];world_sparks::Place(b,0,.05f,pos);world_sparks::Place(b,0,.05f,pos2);assert(!memcmp(pos,pos2,sizeof(pos)));
 puts("world sparks: actual solver provenance + onset/publisher + stereo projection controls PASS");
}

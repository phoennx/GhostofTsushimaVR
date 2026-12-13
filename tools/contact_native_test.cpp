#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cassert>
#include <vector>
using u8=unsigned char;using u32=uint32_t;using u64=uint64_t;
static std::atomic<u32> t_tick{0};
static u32 tickFrame=10;
static u32 frameCtr(){return tickFrame;}
static u8 *g_base=nullptr;static bool g_playFlat=false;
static wchar_t g_dir[MAX_PATH]{};static struct {int xr=4;}g_cfg;
static void logf(const char*,...){}
static bool readable(const void *p,size_t bytes){
    MEMORY_BASIC_INFORMATION m{};
    return p&&VirtualQuery(p,&m,sizeof m)&&m.State==MEM_COMMIT&&!(m.Protect&(PAGE_NOACCESS|PAGE_GUARD))&&
        uintptr_t(p)>=uintptr_t(m.BaseAddress)&&bytes<=m.RegionSize&&uintptr_t(p)-uintptr_t(m.BaseAddress)<=m.RegionSize-bytes;
}
enum MH_STATUS{MH_OK};
static MH_STATUS MH_CreateHook(void*,void*,void**){return MH_OK;}
static const char *MH_StatusToString(MH_STATUS){return "fixture";}
namespace fp {static u8 hero[0x40];static u8 *heroPtr(){return hero;}}
namespace grapple_game {static void afterWorldQuery(u8*){}}   // the grappling hook's hook on the world queries is not under test
// This test exercises the real collision collector without opening an audio device.
static HMODULE g_self=nullptr;
namespace contact_sound {
static std::atomic<float> bladeVolume{1};
static void start(HMODULE){}
static void geometryReady(){}
}
#include "contact_native_scenery_fixture.h"
#include "../mod/src/contact_native.h"
alignas(16) static u8 collider[0x28],shape[0xb0];
static float transform[16];
static unsigned engineCalls=0,privateCalls=0,observations=0;static uintptr_t observedCaller=0;
static bool failQuery=false;
static int engine(u8 *manager,unsigned flags,unsigned count,const float *rays,const void *filter,u8 **heads,unsigned capacity,u8 *storage){
    assert((manager==(u8*)0x12340000 || manager==g_base+0x1eddcc0) && flags==0);
    if(count==4){++engineCalls;assert(rays&&filter&&heads&&storage&&capacity==256);return 2;}
    ++privateCalls;assert(count==1&&capacity==segment_query::Scratch::capacity);
    const auto f=(const segment_query::Filter*)filter;
    assert(!f->accepts(f->context,collider)); // enum only, no native narrowphase
    return failQuery?-1:0;
}
static int observer(u8 *manager,unsigned flags,unsigned count,const float *rays,const void *filter,u8 **heads,unsigned capacity,u8 *storage){
    ++observations;observedCaller=contact_native::caller();
    return contact_native::original(manager,flags,count,rays,filter,heads,capacity,storage);
}
static unsigned singleCalls=0;
static bool rayFound=false;
static bool nativeRay(void *,const float *from,const float *to,const void *filter,float *hit,float *normal,void **object,int *part,float *fraction){
    ++singleCalls;assert(from && to && filter);
    hit[0]=from[0];normal[2]=to[2];*object=collider;*part=7;*fraction=.375f;return rayFound;
}
template<class T>static void put(u8 *p,T value){memcpy(p,&value,sizeof value);}
int main(){
    std::vector<u8> image(0x3400000);g_base=image.data();
    auto dos=(IMAGE_DOS_HEADER*)g_base;dos->e_lfanew=0x100;
    auto nt=(IMAGE_NT_HEADERS64*)(g_base+0x100);nt->OptionalHeader.SizeOfImage=(DWORD)image.size();
    put(collider,uintptr_t(shape));put(collider+0x18,uintptr_t(transform));
    put(shape+0xa4,1u<<28);put(shape+0x68,8u);put(shape+0xc,20.f);
    for(unsigned i=0;i<4;++i)transform[i*5]=1;
    transform[12]=10000;transform[13]=20000;transform[14]=30000;
    contact_native::original=engine;contact_native::observer=observer;
    float rays[32]{};u8 *heads[4]{};u8 storage[128]{};
    uintptr_t nativeFilter[2]{uintptr_t(g_base)+0x66e430,0};
    assert(contact_native::hook((u8*)0x12340000,0,4,rays,nativeFilter,heads,256,storage)==2);
    assert(engineCalls==1&&observations==1&&observedCaller&&contact_native::caller()==0&&!privateCalls);
    const auto request=[](){const auto now=contact_native::nowNs();return contact_service::Request{1,now,0,uintptr_t(fp::hero),uintptr_t(fp::hero),100,
        {10000,20000,30000},{9900,19900,29900},{10100,20100,30100}};};
    auto r=request();assert(contact_native::service.submit(r));contact_native::enabled=true;
    contact_native::callerAddress=uintptr_t(g_base)+0x5944c1;
    contact_native::acquire((u8*)0x12340000,0,4,nativeFilter,256,2);
    assert(!privateCalls&&!contact_native::service.read(1,contact_native::nowNs()));
    contact_native::callerAddress=uintptr_t(g_base)+0x66b0ae;
    contact_native::acquire((u8*)0x12340000,0,4,nativeFilter,256,2);
    assert(privateCalls==1&&contact_native::captures==1);
    contact_native::poll();auto scene=contact_native::service.read(1,contact_native::nowNs());assert(scene);
    contact_scene::QueryContext context{scene.get(),scene->epoch,scene->time,true,true};
    contact_constraints::Sweep sweep{{99.5f,200,300},{100.5f,200,300},.05f,contact_constraints::Part::Hand};contact_constraints::Hit hit;
    assert(contact_scene::query(&context,&sweep,1,&hit)&&hit.touching&&fabsf(hit.fraction-.25f)<.0001f);
    assert(!hit.motionKnown); // one source copy is not motion history
    r=request();assert(contact_native::service.submit(r));failQuery=true;
    contact_native::acquire((u8*)0x12340000,0,4,nativeFilter,256,2);contact_native::poll();
    assert(!contact_native::service.read(1,contact_native::nowNs()));
    assert(scene->surfaces.size()==1); // previous consumer owns its immutable data
    // A normal game ray can service hand movement even when no foot ray runs.
    // Preserve all the game's own outputs, including misses. Only the real
    // main-thread world may acquire and at most one request per frame.
    failQuery=false;contact_native::originalWorldRay=nativeRay;t_tick=GetCurrentThreadId();
    auto world=g_base+0x1eddcc0;
    auto cast=[&](void *manager) {
        float from[4]{2},to[4]{0,0,3},point[4]{},normal[4]{},fraction=0;
        void *object=nullptr;int part=-1;
        const bool result=contact_native::worldRay(manager,from,to,nativeFilter,point,normal,&object,&part,&fraction);
        assert(result==rayFound && point[0]==2 && normal[2]==3 && object==collider && part==7 && fraction==.375f);
    };
    r=request();assert(contact_native::service.submit(r));const auto before=privateCalls;
    cast(world);assert(privateCalls==before); // primary succeeded this frame
    tickFrame+=3;cast(fp::hero);assert(privateCalls==before);
    t_tick=0;cast(world);assert(privateCalls==before);t_tick=GetCurrentThreadId();
    cast(world);assert(privateCalls==before+1 && contact_native::worldRayCaptures==1);
    contact_native::poll();scene=contact_native::service.read(1,contact_native::nowNs());assert(scene);
    r=request();assert(contact_native::service.submit(r));rayFound=true;cast(world);assert(privateCalls==before+1);
    ++tickFrame;cast(world);assert(privateCalls==before+2 && contact_native::worldRayCaptures==2 && singleCalls==6);
    contact_native::poll();
    puts("PASS: ordinary world ray supplies scenery without foot checks, preserves native hits/misses and skips other threads, worlds and duplicate frames");
    contact_native::batchReady=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    assert(contact_native::batchReady);
    ++tickFrame;r=request();r.maximum.x+=45;
    assert(contact_native::service.submit(r));cast(world);
    assert(WaitForSingleObject(contact_native::batchReady,0)==WAIT_OBJECT_0);
    const auto last=contact_native::service.publications();
    SetEvent(contact_native::batchReady);
    contact_native::waitForWork(2);
    assert(contact_native::service.publications()==last+1);
    assert(WaitForSingleObject(contact_native::batchReady,0)==WAIT_TIMEOUT);
    CloseHandle(contact_native::batchReady);
    contact_native::batchReady=nullptr;
    puts("PASS: completed native copy wakes scene preparation before the diagnostics poll");
    // Reproduce the two filter callbacks captured at the same native return on
    // the same game thread, and the variable-count branch of that caller.
    t_tick=GetCurrentThreadId();
    const auto completeBatch=[&](unsigned returnRva,unsigned count,const void *filter,int reported){
        contact_native::callerAddress=uintptr_t(g_base)+returnRva;
        contact_native::acquire(world,0,count,filter,256,reported);
    };
    const auto submitPose=[&](){auto next=request();assert(contact_native::service.submit(next));++contact_control::requests;};
    const auto markCall=[&](unsigned returnRva,unsigned to){
        g_base[returnRva-5]=0xe8;
        put<int32_t>(g_base+returnRva-4,int32_t(to)-int32_t(returnRva));
    };
    const auto checkSurface=[&](){
        contact_native::poll();
        auto published=contact_native::service.read(1,contact_native::nowNs());assert(published);
        contact_scene::QueryContext query{published.get(),published->epoch,published->time,true,true};
        for(auto part:{contact_constraints::Part::Hand,contact_constraints::Part::Weapon}){
            contact_constraints::Sweep path{{99.5f,200,300},{100.5f,200,300},.012f,part};
            contact_constraints::Hit hit;assert(contact_scene::query(&query,&path,1,&hit));
            assert(hit.touching&&hit.surface==uintptr_t(collider)&&fabsf(hit.fraction-.288f)<.0001f);
        }
    };
    uintptr_t alternate[2]{uintptr_t(g_base)+0x66e440,0};
    put(shape+0x68,0x3bu); // live native capture: canonical scenery accepted by both callbacks
    tickFrame+=3;submitPose();
    unsigned atStart=privateCalls;
    t_tick=0;completeBatch(0x66b0ae,4,alternate,2);
    assert(privateCalls==atStart);t_tick=GetCurrentThreadId();
    completeBatch(0x66b0ae,4,alternate,2);
    assert(privateCalls==atStart+1);checkSurface();
    ++tickFrame;submitPose();completeBatch(0x66b0ae,2,nativeFilter,0);
    assert(privateCalls==atStart+2);checkSurface();
    // No foot query and no ordinary single ray. These same world queries use
    // other direct callers of the engine's batched entry on the main thread.
    markCall(0x9c26a3,0x593cf0);markCall(0x9c2fb3,0x593cf0);
    markCall(0x5944c1,0x593cf0);markCall(0x9c6356,0x594f80);
    tickFrame+=3;submitPose();t_tick=0;
    completeBatch(0x9c26a3,1,nativeFilter,0);t_tick=GetCurrentThreadId();
    completeBatch(0x5944c1,1,nativeFilter,0); // asynchronous worker dispatcher
    completeBatch(0x9c6356,1,nativeFilter,0); // not a call to the installed query
    assert(privateCalls==atStart+2);
    completeBatch(0x9c26a3,1,nativeFilter,0);
    assert(privateCalls==atStart+3);checkSurface();
    submitPose();completeBatch(0x9c2fb3,1,alternate,0);completeBatch(0x66b0ae,2,nativeFilter,0);
    assert(privateCalls==atStart+3); // one actual copy per game frame
    ++tickFrame;completeBatch(0x9c2fb3,1,alternate,0);
    assert(privateCalls==atStart+4);checkSurface();
    // The first ordinary ray ran before animation submitted a pose. A later
    // query in this game frame can now service it without waiting a whole tick.
    ++tickFrame;cast(world);assert(privateCalls==atStart+4);
    submitPose();cast(world);assert(privateCalls==atStart+5);checkSurface();
    puts("PASS: both observed filters, short batches, alternate main-thread world queries, late pose and one-copy limit; surface reaches both hand and blade");
    contact_native::enabled=false;contact_native::callerAddress=0;
    puts("actual native contact adapter: untouched original return, diagnostic caller forwarding, verified phase gate, owned scene hand sweep, failed-query invalidation PASS");
}

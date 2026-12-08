// Pass the game executable to additionally check the verified routines against
// the original Xbox poll. LoadLibraryEx does not run the game or its entrypoint.
#include <windows.h>
#include <xinput.h>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <vector>
#include "gotvr_shared.h"
#include "native_touch_pad.h"
using u8=unsigned char;
struct XS {DWORD packet;XINPUT_GAMEPAD g;};
static unsigned checks=0;
#define CHECK(a) do{++checks;if(!(a)){std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#a);std::exit(1);}}while(0)
static u8 *g_base;
static GvShared shared;static GvShared *S=&shared;
static std::atomic<int> g_freezeNow{0};
static bool g_playFlat=false;
static struct {int xr=4;} g_cfg;
static uint32_t g_vrPadReads=0,g_vrPadRumbles=0;
static uint64_t clockMs=1000;
static uint64_t fakeTick(){return clockMs;}
static XS virtualPad,physicalPad;
static bool physicalConnected=false;
static bool failBuild=false;
static unsigned nativeCalls=0,builds=0,polls=0,vibrations=0,physicalVibrations=0;
static bool padImpl(DWORD,u8 *out,bool physical){
    ++builds;auto &v=*reinterpret_cast<XS*>(out);
    if(failBuild)return false;
    if(!physical)v={};
    v.g.wButtons|=virtualPad.g.wButtons;
    if(virtualPad.g.sThumbLX)v.g.sThumbLX=virtualPad.g.sThumbLX;
    if(virtualPad.g.sThumbLY)v.g.sThumbLY=virtualPad.g.sThumbLY;
    if(virtualPad.g.sThumbRX)v.g.sThumbRX=virtualPad.g.sThumbRX;
    if(virtualPad.g.sThumbRY)v.g.sThumbRY=virtualPad.g.sThumbRY;
    v.g.bRightTrigger=virtualPad.g.bRightTrigger;v.packet+=virtualPad.packet<<16;return true;
}
static auto g_padHook=padImpl;
static unsigned cleanups=0;
static void inactiveRecoveredController(){++cleanups;}
static void rumbleImpl(DWORD,const void*){++vibrations;}
static DWORD WINAPI alternate(DWORD,XS*x){++polls;if(physicalConnected)*x=physicalPad;return physicalConnected?0:ERROR_DEVICE_NOT_CONNECTED;}
static DWORD WINAPI forwarded(DWORD i,XS*x){++g_vrPadReads;return padImpl(i,(u8*)x,alternate(i,x)==0)?0:ERROR_DEVICE_NOT_CONNECTED;}
static DWORD WINAPI motors(DWORD,const XINPUT_VIBRATION*){++physicalVibrations;return 0;}
static DWORD WINAPI downstream(DWORD,XS*x){*x=physicalPad;return 0;}
static bool originalFake(u8*pad){++nativeCalls;XS state{};if(!g_base[native_touch_pad::nativeGateRva()])return false;
    return native_touch_pad::read<decltype(&alternate)>(g_base+native_touch_pad::getStateRva())(native_touch_pad::read<DWORD>(pad+0x11c),&state)==0;}
struct Sig{const char *name;unsigned rva;const char *sig;};
static bool checkSig(const Sig& s) {const char *p=s.sig;unsigned i=0;
    while(*p){unsigned v=0;int used=0;if(std::sscanf(p,"%x%n",&v,&used)!=1||g_base[s.rva+i++]!=v){
        std::fprintf(stderr,"signature %s at %x failed on byte %u, expected %02x got %02x\n",s.name,s.rva,i,v,g_base[s.rva+i-1]);return false;
    }p+=used;while(*p==' ')++p;}return true;}
#ifdef GOTVR_TOUCH_MINHOOK_TEST
#include "MinHook.h"
#else
static unsigned hookCount=0;
constexpr int MH_OK=0;
static int MH_CreateHook(void*target,void*,void**original){*original=target;++hookCount;return 0;}
static const char* MH_StatusToString(int){return "OK";}
#endif
static void logf(const char *fmt,...){
    va_list args;va_start(args,fmt);std::vfprintf(stdout,fmt,args);va_end(args);std::puts("");
}
#define GetTickCount64 fakeTick
#include "quest2_native_pad.inc"
#undef GetTickCount64
// Ordinary tests use their own native object with the same down/edge contract.
static void advance(u8*,u8*st){for(int i=0;i<14;++i){auto v=native_touch_pad::read<uint32_t>(st+4*i);native_touch_pad::write(st+4*i,v&4);}}
static bool button(u8*,bool held,u8*st,unsigned id){
    u8*p=st+4*(id-0x190);const auto v=native_touch_pad::read<uint32_t>(p);
    const auto out=held?((v&4)?4u:6u):((v&4)?9u:0u);native_touch_pad::write(p,out);return held || (v&4);
}
static bool axis(u8*pad,unsigned i,short x,short y){native_touch_pad::write(pad+0xb8+i*4,x);native_touch_pad::write(pad+0xba+i*4,y);return x||y;}
static void provider(decltype(&alternate) fn){native_touch_pad::write(g_base+native_touch_pad::getStateRva(),fn);}
static void focused(const char*profile="/interaction_profiles/oculus/touch_controller"){
    ++S->inSamples;S->inActive=1;std::snprintf(S->inProfile[0],sizeof(S->inProfile[0]),"%s",profile);
    std::snprintf(S->inProfile[1],sizeof(S->inProfile[1]),"%s",profile);
}
static void routing(){
    using namespace native_touch_pad;using namespace touchConsumer;
    api={advance,button,axis};original=originalFake;g_base[loaderReadyRva()]=1;
    provider(alternate);write(g_base+GV_RVA(0x19b2690),&motors);
    alignas(16) u8 pad[0x140]{};focused();g_base[nativeGateRva()]=0;
    virtualPad.packet=1;virtualPad.g.wButtons=XINPUT_GAMEPAD_A;virtualPad.g.sThumbLX=23480;
    CHECK(poll(pad));CHECK(builds==1 && polls==0 && nativeCalls==0 && pad[connectedOffset]);
    CHECK(read<DWORD>(pad+0x80+10*4)==6 && read<short>(pad+0xb8+2*4)==23480);
    ++S->inSamples;CHECK(poll(pad));CHECK(read<DWORD>(pad+0x80+10*4)==4);
    ++S->inSamples;++virtualPad.packet;virtualPad.g={};CHECK(poll(pad));CHECK(read<DWORD>(pad+0x80+10*4)==9);
    virtualPad.g.wButtons=XINPUT_GAMEPAD_B;++virtualPad.packet;g_freezeNow=1;
    CHECK(poll(pad));CHECK(!(read<DWORD>(pad+0x80+11*4)&4));g_freezeNow=0;
    pad[0xfc]=1;write(pad+0xec,.6f);CHECK(poll(pad));CHECK(vibrations==1 && !physicalVibrations);
    physicalConnected=true;physicalPad.g.wButtons=XINPUT_GAMEPAD_X;
    CHECK(poll(pad));CHECK(!(read<DWORD>(pad+0x80+12*4)&4));
    const auto first=builds;write(pad+slotOffset,DWORD(1));CHECK(!poll(pad));CHECK(builds==first);
    write(pad+slotOffset,DWORD(0));S->inActive=0;CHECK(poll(pad));CHECK(builds==first);
    CHECK(pad[connectedOffset] && gotvrTouchOwnedDevice==pad);CHECK(cleanups==1);
    CHECK(read<DWORD>(pad+0x80+11*4)==9); // B released once on loss of focus
    CHECK(poll(pad));CHECK(read<DWORD>(pad+0x80+11*4)==0);CHECK(cleanups==1);
    focused();g_freezeNow=1;CHECK(poll(pad));CHECK(read<DWORD>(pad+0x80+11*4)==6);g_freezeNow=0;
    // The interaction profile is selected by the runtime. Both failing
    // reports had active controls, but neither advertised legacy Touch.
    for(const auto *name:{"/interaction_profiles/meta/touch_plus_controller",
                          "/interaction_profiles/valve/index_controller",
                          "/interaction_profiles/valve/frame_controller_valve",
                          "/interaction_profiles/htc/vive_controller",
                          "/interaction_profiles/microsoft/motion_controller",
                          "/interaction_profiles/khr/simple_controller",""}){
        const auto n=builds;
        focused(name);virtualPad.g={};++virtualPad.packet;
        if(!*name){CHECK(poll(pad));CHECK(builds==n);S->hand[1].poseValid=1;}
        CHECK(poll(pad));CHECK(gotvrTouchOwnedDevice==pad);
        virtualPad.g.wButtons=XINPUT_GAMEPAD_A;virtualPad.g.sThumbLY=27100; ++virtualPad.packet;
        CHECK(poll(pad));CHECK(builds==n+2);
        CHECK(read<DWORD>(pad+0x80+10*4)==6 && read<short>(pad+0xba+2*4)==27100);
        CHECK(poll(pad));CHECK(read<DWORD>(pad+0x80+10*4)==4);
        virtualPad.g={};++virtualPad.packet;CHECK(poll(pad));
        CHECK(read<DWORD>(pad+0x80+10*4)==9 && read<short>(pad+0xba+2*4)==0);
    }
    S->hand[1].poseValid=0;const auto old=builds;
    g_playFlat=true;CHECK(!poll(pad));CHECK(!gotvrTouchOwnedDevice);g_playFlat=false;
    g_cfg.xr=0;CHECK(!poll(pad));g_cfg.xr=4;
    S->inSamples=0;CHECK(!poll(pad));CHECK(builds==old);
    g_base[loaderReadyRva()]=0;provider(nullptr);focused();CHECK(poll(pad));CHECK(gotvrTouchOwnedDevice==pad);
    g_base[loaderReadyRva()]=1;provider(alternate);virtualPad.g.wButtons=XINPUT_GAMEPAD_B;++virtualPad.packet;
    const auto baseline=builds;
    focused("/interaction_profiles/meta/touch_controller_quest_2");CHECK(poll(pad));CHECK(builds==baseline+1);
    const auto lossCount=cleanups;
    S->inSeq=1;CHECK(poll(pad));CHECK(cleanups==lossCount && builds==baseline+1);
    CHECK(read<DWORD>(pad+0x80+11*4)==9);
    S->inSeq=2;clockMs+=300;CHECK(poll(pad));CHECK(builds==baseline+1);
    CHECK(cleanups==lossCount+1);CHECK(poll(pad));CHECK(cleanups==lossCount+1);focused();
    g_base[nativeGateRva()]=1;provider(alternate);classified=nullptr;
    const auto priorPolls=polls;
    CHECK(poll(pad));CHECK(builds==baseline+2 && polls==priorPolls+1);
    CHECK((read<DWORD>(pad+0x80+11*4)&4) && (read<DWORD>(pad+0x80+12*4)&4));
    CHECK(poll(pad));CHECK(builds==baseline+3);CHECK((read<DWORD>(pad+0x80+12*4)&4)!=0);
    CHECK(gotvrTouchOwnedDevice==pad);
    pad[0xfc]=1;CHECK(poll(pad));CHECK(vibrations==2 && physicalVibrations==1);
    // Steam may wrap our export normally. The adapter must never map a sample twice.
    provider(forwarded);auto before=builds;CHECK(poll(pad));CHECK(builds==before+1);
    CHECK(poll(pad));CHECK(builds==before+2);CHECK(!bypassesProxy);
    CHECK(gotvrTouchOwnedDevice==pad);
    S->inActive=0;CHECK(poll(pad));CHECK(!gotvrTouchOwnedDevice);
    // The native loader and gate can remain true while its provider is
    // unavailable. Never call the original's unguarded indirect GetState.
    const auto originalCount=nativeCalls;
    provider(nullptr);CHECK(!poll(pad));CHECK(!pad[connectedOffset]);
    write(pad+slotOffset,DWORD(2));CHECK(!poll(pad));write(pad+slotOffset,DWORD(0));
    focused("/interaction_profiles/valve/index_controller");
    failBuild=true;CHECK(!poll(pad));CHECK(!gotvrTouchOwnedDevice);failBuild=false;
    CHECK(poll(pad));CHECK(gotvrTouchOwnedDevice==pad);CHECK(nativeCalls==originalCount);
    provider(forwarded);CHECK(poll(pad));CHECK(nativeCalls==originalCount+1);
}
__attribute__((naked)) static int accepted(){__asm__ volatile("movl $2,%eax\n\tretq");}
__attribute__((naked)) static int originalSelection(){__asm__ volatile("movl $1,%eax\n\tretq");}
__attribute__((naked)) static int branch(void*,u8*,unsigned){
    __asm__ volatile("pushq %rdi\n\tmovq %rdx,%rdi\n\tmovl %r8d,%edx\n\tsubq $32,%rsp\n\tcallq *%rcx\n\taddq $32,%rsp\n\tpopq %rdi\n\tretq");
}
static void filterChecks(){
    using namespace touchConsumer;u8 virtualSlot{},physicalSlot{};
    gotvrTouchFilterKeep=(void*)accepted;gotvrTouchFilterOriginal=(void*)originalSelection;
    gotvrTouchOwnedDevice=&virtualSlot;gotvrTouchAdditionalFilter=0;
    CHECK(branch((void*)selectVirtualDevice,&physicalSlot,0)==1 && !gotvrTouchAdditionalFilter);
    CHECK(branch((void*)selectVirtualDevice,&virtualSlot,1)==1 && !gotvrTouchAdditionalFilter);
    CHECK(branch((void*)selectVirtualDevice,&virtualSlot,0)==2 && gotvrTouchAdditionalFilter);
    gotvrTouchOwnedDevice=nullptr;CHECK(branch((void*)selectVirtualDevice,&virtualSlot,0)==1);
}
static void compareInstalledGame(wchar_t *file){
    using namespace native_touch_pad;
    std::printf("Game layout %s, native controller poll RVA %x\n",game_layout::updated?"November":"June",pollRva());
    CHECK(pollRva()==GV_RVA(0x498030));
    HMODULE image=LoadLibraryExW(file,nullptr,DONT_RESOLVE_DLL_REFERENCES);CHECK(image);
    g_base=(u8*)image;
#ifdef GOTVR_TOUCH_MINHOOK_TEST
    CHECK(MH_Initialize()==MH_OK);
#endif
    touchConsumer::install();
#ifdef GOTVR_TOUCH_MINHOOK_TEST
    CHECK(touchConsumer::original && touchConsumer::gotvrTouchFilterOriginal);
#else
    CHECK(hookCount==2);
#endif
    // Only this test process's private mapped data is touched.
    write(g_base+getStateRva(),&downstream);g_base[loaderReadyRva()]=1;g_base[nativeGateRva()]=1;
    alignas(16)u8 normal[0x140]{},vr[0x140]{};normal[connectedOffset]=vr[connectedOffset]=1;
    for(unsigned i=1;i<85;++i){
        physicalPad={};physicalPad.packet=(i+1)/2;
        auto&g=physicalPad.g;const unsigned n=physicalPad.packet;
        g.wButtons=n%5?WORD(1u<<(n%16)):0;g.bLeftTrigger=BYTE((n%3)*113);g.bRightTrigger=BYTE((n%4)*63);
        g.sThumbLX=SHORT((n*4567)%65535-32767);g.sThumbLY=SHORT((n*2971)%65535-32767);
        g.sThumbRX=SHORT((n*2367)%65535-32767);g.sThumbRY=SHORT((n*4163)%65535-32767);
        CHECK(touchConsumer::original(normal));
        deliver(vr,touchConsumer::api,physicalPad.packet,g,false);
        CHECK(!std::memcmp(vr,normal,sizeof vr));
    }
#ifdef GOTVR_TOUCH_MINHOOK_TEST
    CHECK(MH_EnableHook(MH_ALL_HOOKS)==MH_OK);
    auto native=(touchConsumer::Poll)(g_base+pollRva());
    for(auto name:{"/interaction_profiles/valve/frame_controller_valve",
                   "/interaction_profiles/valve/index_controller",
                   "/interaction_profiles/oculus/touch_controller"}){
        std::memset(vr,0,sizeof(vr));g_base[nativeGateRva()]=0;focused(name);touchConsumer::supplied=false;
        virtualPad={};virtualPad.packet=23;virtualPad.g.wButtons=XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_Y;
        virtualPad.g.sThumbLX=28000;virtualPad.g.bRightTrigger=251;
        CHECK(native(vr));CHECK(touchConsumer::gotvrTouchOwnedDevice==vr);
        CHECK((read<uint32_t>(vr+0x80+10*4)&4) && (read<uint32_t>(vr+0x80+13*4)&4));
        ++virtualPad.packet;virtualPad.g={};focused(name);CHECK(native(vr));CHECK(read<uint32_t>(vr+0x80+10*4)==9);
    }
    CHECK(MH_DisableHook(MH_ALL_HOOKS)==MH_OK);CHECK(MH_Uninitialize()==MH_OK);
#endif
    std::printf("84 input records identical to the original game poll (all button edges, both triggers and sticks).\n");
}
int wmain(int argc,wchar_t**argv){
    std::vector<u8>scratch(GV_RVA(0x19b2690)+sizeof(void*));g_base=scratch.data();routing();
    filterChecks();
    if(argc>1)compareInstalledGame(argv[1]);
    std::printf("Quest Touch native input: %u checks passed.\n",checks);return 0;
}


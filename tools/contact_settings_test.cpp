// Real production settings/hook adapter, with private INI and native-call stubs.
// Does not launch a game, touch owner settings, or install a hook.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>
#include <cwchar>
#include <cstdint>
#include <atomic>
using u8=uint8_t;using u32=uint32_t;using u64=uint64_t;
static std::atomic<u32> t_tick{0};
static u32 frameCtr(){return 0;}
static u8 *g_base=nullptr;
static wchar_t g_dir[MAX_PATH]{};
static bool g_playFlat=false;
static struct {int xr=4;}g_cfg;
static bool readable(const void *p,size_t n){
    MEMORY_BASIC_INFORMATION m{};
    return p&&VirtualQuery(p,&m,sizeof m)&&m.State==MEM_COMMIT&&
        !(m.Protect&(PAGE_NOACCESS|PAGE_GUARD))&&n<=uintptr_t(m.BaseAddress)+m.RegionSize-uintptr_t(p);
}
static void logf(const char*,...){}
static constexpr int MH_OK=0;
static int hooks=0,hookResult=0;
static int nativeQuery(u8*,unsigned,unsigned,const float*,const void*,u8**,unsigned,u8*){return 0;}
static int MH_CreateHook(void*,void*,void**out){++hooks;if(!hookResult)*out=(void*)nativeQuery;return hookResult;}
static const char *MH_StatusToString(int){return "fixture";}
namespace fp {static u8 *heroPtr(){return nullptr;}}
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
static std::string contents(const wchar_t *path){
    FILE *f=_wfopen(path,L"rb");assert(f);std::string result;char text[128];size_t n;
    while((n=fread(text,1,sizeof text,f)))result.append(text,n);fclose(f);return result;
}
int main(){
    wchar_t cwd[MAX_PATH],ini[MAX_PATH];assert(GetCurrentDirectoryW(MAX_PATH,cwd));
    swprintf(g_dir,MAX_PATH,L"%ls\\contact-settings-%lu",cwd,GetCurrentProcessId());
    assert(CreateDirectoryW(g_dir,nullptr));swprintf(ini,MAX_PATH,L"%ls\\gotvr.ini",g_dir);
    constexpr u8 signature[]={0x48,0x8b,0xc4,0x48,0x89,0x58,0x08,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57};
    std::vector<u8> image(0x596000);g_base=image.data();memcpy(g_base+0x593cf0,signature,sizeof signature);
    const auto run=[&](const char *options,bool hands,bool weapons,bool active,int expectedHooks){
        FILE *f=_wfopen(ini,L"wb");assert(f);
        fprintf(f,"; private fixture only\r\n[gotvr]\r\nunknown_key=keep\r\nfp_hand_up_cm=12.5\r\n%s",options);fclose(f);
        const auto before=contents(ini);contact_native::init();
        assert(contact_control::hands==hands&&contact_control::weapons==weapons&&contact_control::enabled==active);
        assert(hooks==expectedHooks&&contents(ini)==before);
    };
    run("environment_collisions=1\r\nhand_collisions=0\r\nweapon_collisions=0\r\n",true,true,true,1);
    run("environment_collisions=0\r\nhand_collisions=1\r\nweapon_collisions=1\r\n",false,false,false,1);
    run("weapon_collisions=0\r\n",false,false,false,1);
    run("",true,true,true,1); // a fresh VR profile enables both without rewriting the file
    run("hand_collisions=1\r\nweapon_collisions=0\r\n",true,true,true,1);
    run("hand_collisions=0\r\nweapon_collisions=1\r\n",true,true,true,1); // shared detour reused
    run("hand_collisions=1\r\nweapon_collisions=1\r\n",true,true,true,1);
    run("hand_collisions=0\r\nweapon_collisions=0\r\n",false,false,false,1);
    g_playFlat=true;run("hand_collisions=1\r\nweapon_collisions=1\r\n",false,false,false,1);g_playFlat=false;
    g_cfg.xr=0;run("weapon_collisions=1\r\n",false,false,false,1);g_cfg.xr=4;
    contact_native::original=nullptr;image[0x593cf0]=0;
    run("hand_collisions=1\r\n",false,false,false,1); // unsupported exe fails closed
    memcpy(g_base+0x593cf0,signature,sizeof signature);hookResult=1;
    run("weapon_collisions=1\r\n",false,false,false,2);assert(!contact_native::original);
    hookResult=0;run("hand_collisions=0\r\nweapon_collisions=1\r\n",true,true,true,3);
    const u8 ray[]={0x4c,0x8b,0xdc,0x55,0x53,0x57,0x41,0x55,0x49,0x8d,0xab,0xa8,0xfe,0xff,0xff};
    const u8 sharedQuery[]={0xe8,0x64,0x12,0x00,0x00};
    memcpy(g_base+0x594f80,ray,sizeof ray);
    run("hand_collisions=1\r\nweapon_collisions=0\r\n",true,true,true,3); // shared broad phase still mismatches
    memcpy(g_base+0x5950e7,sharedQuery,sizeof sharedQuery);
    // Loose scabbard recovery also consumes the ray. It installs once when
    // supported, even with both environment switches off, and remains idle
    // until requested. No extra hook is installed when collisions turn on.
    run("hand_collisions=0\r\nweapon_collisions=0\r\n",false,false,false,4);
    assert(contact_native::originalWorldRay && !scabbard_scene_link::link.neededNow());
    run("hand_collisions=0\r\nweapon_collisions=1\r\n",true,true,true,4);
    run("hand_collisions=1\r\nweapon_collisions=0\r\n",true,true,true,4); // ordinary world ray reused too
    assert(DeleteFileW(ini)&&RemoveDirectoryW(g_dir));
    puts("contact settings: fresh collisions on, single setting and older split profiles, shared hook, mode/signature/failure gates and byte-preserved INI PASS");
}

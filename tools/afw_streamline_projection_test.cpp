// Exercise the actual SL -> NGX projection bridge. No hooks or GPU calls.
#include <windows.h>
#include "../deps/minhook/include/MinHook.h"
#include "../mod/src/cheeky_center.h"
#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
using u8=uint8_t;using u32=uint32_t;using u64=uint64_t;
using FnNgxEval=u32(*)(void*,void*,void*,void*);
static void logf(const char*,...){}
static bool readable(const void *p,size_t){return p!=nullptr;}
static constexpr u8 kVpGuid[16]={1};
static struct {int xr=4;} g_cfg;
static struct {int phase=0;u32 frame=9,epoch=2;bool valid=true,flat=false,afwRender=true;} g_cur;
static bool g_playFlat=false,g_cheekyNative=true;
static std::atomic<int> g_afw{1},mode{1};
static std::atomic<bool> g_flatRender{false},optsSecond{true},slCenterK{true};
static std::atomic<int> slPreset{11};
static int g_dlssPreset=11,dlssMajor=310,dlssMinor=9;
static std::atomic<u32> t_tick{0},g_renderEpoch{2},slEpoch{5};
static std::atomic<u64> slOptionsKey{(u64(3)<<32)|(u64(1600)<<16)|1200};
static u32 frameCtr(){return 9;}
static int begins,ends,calls;
namespace render_addons {
static std::atomic<bool> ready{true};
static struct {bool foveated=true,autoCenterMotion=true;} cfg;
static bool beginHostAfw=true,endHostAfw=true;
struct AfwEvaluationScope {
    AfwEvaluationScope(void*,void*,void*,int phase,u32 frame,u32 epoch,u32 w,u32 h,bool warp,int native,cheeky_center::View model,unsigned grid=0){
        assert(grid==0);
        const bool center=cfg.foveated && cfg.autoCenterMotion && model.pack(0);
        ++begins;assert(w==1600 && h==1200 && phase==g_cur.phase);
        if(g_afw)assert(warp && center==(cfg.foveated && cfg.autoCenterMotion && slCenterK.load()) && native==-1 && frame==9 && epoch==2);
        else assert(!warp && center && native==phase && !frame && !epoch);
    }
    ~AfwEvaluationScope(){++ends;}
};
}
// No engine or GPU in this test. The real AER adapter is exercised separately.
struct ID3D12Resource {};
static bool g_zSF=true;
static std::atomic<int> g_zPhase{0},g_camEye{0};
static bool streamlineHistory(){return false;}
struct ID3D12GraphicsCommandList {};
static bool mvApplyOk(){return false;}
namespace dep {
static ID3D12Resource *scratch=nullptr;
static std::atomic<ID3D12Resource *> zRes{};
static std::atomic<u32> seq{}, captureRenderFrame{};
static u32 sw=0,sh=0;
}
namespace trans {
static std::atomic<u64> coverSeq{UINT64_MAX};
static std::atomic<int> enabled{0};
static void onEvalParams(void*){assert(false);}
static void fold(void*,void*,u32,u32){assert(false);}
static void invalidateCover(){assert(false);}
}
namespace mvfix {
static std::atomic<int> moveBit{0};
static std::atomic<u64> moveSeq{UINT64_MAX};
static bool fullEvaluation(void*,void**,void*,u32,u32,bool,bool){assert(false);return false;}
static void markStreamline(void*,void*,int,void*,u32,u32,u32,u32,ID3D12Resource**,bool){assert(false);}
static void afwEvaluated(u32,u32,int,bool){assert(false);}
static std::atomic<int> enabled{1},aerFix{1};
static ID3D12Resource *before(void*,void*,int,bool,bool,ID3D12Resource*,u32,u32,u32){assert(false);return nullptr;}
static void after(void*,ID3D12Resource*,bool){assert(false);}
}
#include "../mod/src/cheeky_sl_projection.h"
static int resource,other;
static void* output=&resource;
static unsigned get(void*,const char *name,void **p){assert(!strcmp(name,"Output"));*p=output;return 1;}
int main(){
    using namespace sl_fovea;
    installed=true;t_tick=GetCurrentThreadId();
    original=[](void*,void*,void*,void*)->u32{++calls;return 42;};
    Header viewport{};memcpy(viewport.type,kVpGuid,16);viewport.version=1;
    Resource data{};memcpy(data.header.type,resourceType,16);data.header.version=1;data.native=&resource;
    Tag tag{};memcpy(tag.header.type,tagType,16);tag.header.version=1;tag.kind=4;
    tag.width=1600;tag.height=1200;tag.resource=&data;
    const void *inputs[]={&viewport,&tag,&tag};void *vt[10]{};vt[8]=reinterpret_cast<void*>(get);void **params=vt;
    auto run=[&](int eye,bool expect,auto change,int count=2) {
        const int start=begins,n=calls;
        Evaluation outer(eye,slEpoch,&tag,&data,inputs,count);
        change();
        for(int i=0;i<2;i++){
            const auto result=evaluate(&data,&tag,&params,nullptr);
            assert(result==42 && calls==n+i+1 && begins==start+expect && ends==begins);
        }
    };
    auto noop=[]{};run(0,true,noop);g_cur.phase=1;run(1,true,noop);
    run(0,false,noop);run(1,false,noop,3);run(1,false,noop,1);
    slCenterK=false;run(1,true,noop);slCenterK=true;
    render_addons::cfg.autoCenterMotion=false;run(1,true,noop);render_addons::cfg.autoCenterMotion=true;
    output=&other;run(1,false,noop);output=&resource;
    tag.left=1;run(1,false,noop);tag.left=0;
    t_tick=0;run(1,false,noop);t_tick=GetCurrentThreadId();
    g_cur.afwRender=false;run(1,false,noop);g_cur.afwRender=true;
    g_cur.valid=false;run(1,false,noop);g_cur.valid=true;
    g_cur.flat=true;run(1,false,noop);g_cur.flat=false;
    run(1,false,[]{++slEpoch;});
    run(1,false,[]{++g_cur.frame;});g_cur.frame=9;
    run(1,false,[]{++g_cur.epoch;++g_renderEpoch;});g_cur.epoch=g_renderEpoch=2;
    run(1,false,[]{g_flatRender=true;});g_flatRender=false;
    run(1,false,[]{g_afw=0;});run(1,true,noop);
    run(1,false,[]{g_afw=1;});
    g_cheekyNative=false;run(1,true,noop);
    g_afw=0;run(1,false,noop);
    printf("SL projection: AFW + native, %d scopes paired, %d evaluations forwarded exactly once\n",begins,calls);
}

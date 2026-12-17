// Included after fp and taa. Only the synchronous non-instanced AADBD0 draw
// owns a record; AADA00/AAE2C0 instance batches do not prove actor ownership.
#include "headwear_clip.h"
namespace headwear_clip {
using Draw=void(*)(void*,void*,void*);
static Draw originalDraw=nullptr;
static bool installed=false;
static thread_local Bound bound;
static thread_local KeyScope *top=nullptr;
static std::atomic<u64> applied{0};
template<class T>static T field(const void *p,size_t off){T v;memcpy(&v,(const u8*)p+off,sizeof v);return v;}
static bool sceneDepth(const u8 *ctx){
    if(!ctx||!readable(ctx+0x2a60,8)||field<const u8*>(ctx,0x2a60)!=g_base+GV_RVA(0x1edc030)||
       !readable(ctx+0x308,8)||!readable(g_base+GV_RVA(0x33761e0),8))return false;
    const auto att=field<const u8*>(ctx,0x308);
    if(!att||!readable(att,0x20))return false;
    const auto rec=field<const u8*>(att,0x18);
    // AA_Velocity 61475E..47B4 reads this exact scene-depth SRV. A viewport
    // size/pass number cannot distinguish a shadow map from the scene depth.
    const auto frame=field<const u8*>(g_base,GV_RVA(0x33761e0));
    if(!frame||!readable(frame+0x18,8))return false;
    const auto target=field<const u8*>(frame,0x18);
    if(!target||!readable(target+0x620,4))return false;
    const int index=field<int>(target,0x620);
    if(index<0||index>=8)return false;
    const auto handle=target+size_t(index)*0xa8+0x88;
    if(!readable(handle+0x10,8))return false;
    // Exact native resource-record equality is intentionally conservative.
    // Aliased but different records stay native until their ownership is proven.
    const auto scene=field<const u8*>(handle,0x10);
    return rec&&rec==scene;
}
static bool shadowDepth(const u8 *ctx){
    // The native RenderView starts with its camera pointer. Kind 1 is the
    // orthographic shadow camera (main perspective is kind 2). Require a
    // different view AND a depth-only draw; neither a square viewport nor
    // "not scene depth" alone establishes a shadow pass.
    if(!ctx||!readable(ctx,0x2a68))return false;
    const auto view=field<const u8*>(ctx,0x2a60);
    if(!view||view==g_base+GV_RVA(0x1edc030)||!readable(view,8))return false;
    const auto camera=field<const u8*>(view,0);
    if(!camera||!readable(camera+0x660,4)||field<int>(camera,0x660)!=1)return false;
    for(unsigned i=0;i<8;++i)if(field<uintptr_t>(ctx,0x2c8+i*8))return false;
    const auto depth=field<const u8*>(ctx,0x308);
    return depth&&readable(depth,0x20)&&field<uintptr_t>(depth,0x18)!=0;
}
static bool owns(void *renderer,void *ctx,void *record){
    // Almost every draw is not our last privately bound hat. Refuse those
    // using the thread-local identity before any memory-protection queries.
    if(!bound.owner||bound.context!=(uintptr_t)ctx||bound.renderer!=(uintptr_t)renderer||
       !installed||g_playFlat||g_cfg.xr!=4||!headwear::on.load(std::memory_order_relaxed)||
       bound.frame!=frameCtr()||bound.renderEpoch!=g_renderEpoch.load()||bound.rig!=fp::rigEpoch.load())return false;
    if(!record||!readable(record,0x20)||!ctx||!readable(ctx,0x172))return false;
    const auto hero=fp::heroPtr();fp::HidePub hidden{};
    if(!hero||bound.owner!=(uintptr_t)hero||!fp::hideSnapshot(hidden)||hidden.node!=hero||
       !hasFirstPersonSample(frameCtr(),g_zPhase.load(),fp::hideFrame.load()))return false;
    const auto binding=field<const u8*>(record,0x10),part=field<const u8*>(record,0x18);
    if((uintptr_t)binding!=bound.binding||(uintptr_t)part!=bound.part||!binding||!part||
       !readable(binding,0x70)||!readable(part,8))return false;
    const auto mesh=field<const u8*>(part,0),link=field<const u8*>(binding,0x20);
    const auto current=field<const u8*>(binding,8);
    return (uintptr_t)mesh==bound.mesh&&mesh&&readable(mesh+0x50,8)&&
        current&&(uintptr_t)current==bound.current&&readable(current,8)&&field<uintptr_t>(current,0)==bound.source&&
        headwear_ids::contains(field<u64>(mesh,0x50))&&field<const u8*>(binding,0x68)==hero&&
        (link==hero+0x500||link==hero+0x518)&&sceneDepth((const u8*)ctx);
}
static void draw(void *renderer,void *ctx,void *record){
#ifdef GOTVR_GAME_MODULE
    if(!top && part_view::draw(renderer,ctx,record,originalDraw))return;
#endif
    const bool eligible=owns(renderer,ctx,record);
    if(!eligible&&!top){originalDraw(renderer,ctx,record);return;}
    if(eligible)++applied;
    auto *safe=ctx&&readable(ctx,0x172)?(u8*)ctx:nullptr;
    KeyScope key(safe,eligible,top);
    originalDraw(renderer,ctx,record);
    key.finish(top);
}
static void install(){
    const u8 signature[]={0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57};
    if(memcmp(g_base+GV_RVA(0xaadbd0),signature,sizeof signature)){logf("HATS: owned draw signature mismatch; near clipping remains native");return;}
    const auto status=MH_CreateHook(g_base+GV_RVA(0xaadbd0),(void*)draw,(void**)&originalDraw);
    installed=status==MH_OK;
    logf("HATS: owned scene-depth near-clip scope %s; shadow and instanced draws remain native",MH_StatusToString(status));
}
}

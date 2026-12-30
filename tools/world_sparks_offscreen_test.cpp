// Offscreen regression: real world_sparks_host::init/record, no OpenXR runtime.
#define NOMINMAX
#define WIDL_EXPLICIT_AGGREGATE_RETURNS
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <d3dcompiler.h>
#include <cstdio>
#include <cstdlib>
#include <cassert>
#include <cstring>
#include <cmath>
#include <vector>
#include <openxr/openxr.h>
#include "../mod/src/gotvr_shared.h"
using u32=uint32_t;using u64=uint64_t;
static ID3D12Device *dev;
static GvShared shared{},*S=&shared;
static void logf(const char *s,...){printf("%s\n",s);}
static void ok(HRESULT h){if(FAILED(h)){fprintf(stderr,"D3D12 error %08lx\n",h);abort();}}
struct Chain {XrSwapchain sc=XR_NULL_HANDLE;u32 w=0,h=0;ID3D12Resource *img[1]{};ID3D12DescriptorHeap *rtv=nullptr;u32 step=0;DXGI_FORMAT fmt=DXGI_FORMAT_UNKNOWN;bool broken=false;};
struct Shown {bool valid=false;u32 epoch=0,localOrigin=0,flags=0,ancOk=0,frame=0,imgFrame=0,ticket=0;GvPose pose{},raw{},imgPose{};float fov[4]{},imgFov[4]{},ancO[3]{},ancL[9]{};};
static D3D12_RESOURCE_BARRIER barrier(ID3D12Resource *r,D3D12_RESOURCE_STATES a,D3D12_RESOURCE_STATES b){D3D12_RESOURCE_BARRIER v{};v.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;v.Transition={r,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,a,b};return v;}
static ID3D12Resource *resource(D3D12_RESOURCE_DESC d,D3D12_HEAP_TYPE type,D3D12_RESOURCE_STATES state){
 D3D12_HEAP_PROPERTIES h{};h.Type=type;ID3D12Resource *r=nullptr;ok(dev->CreateCommittedResource(&h,D3D12_HEAP_FLAG_NONE,&d,state,nullptr,IID_PPV_ARGS(&r)));return r;
}
static int failChainAt=0,chainCalls=0;
static bool makeChain(Chain &c,u32 w,u32 h,DXGI_FORMAT format){
 c.w=w;c.h=h;c.fmt=format;c.sc=(XrSwapchain)(uintptr_t)1;
 D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;d.Width=w;d.Height=h;d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;d.Format=format;d.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
 c.img[0]=resource(d,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_RENDER_TARGET);
 D3D12_DESCRIPTOR_HEAP_DESC hd{};hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;hd.NumDescriptors=1;
 ok(dev->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&c.rtv)));c.step=dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);dev->CreateRenderTargetView(c.img[0],nullptr,c.rtv->GetCPUDescriptorHandleForHeapStart());return ++chainCalls!=failChainAt;
}
static void killChain(Chain &c){if(c.img[0])c.img[0]->Release();if(c.rtv)c.rtv->Release();c={};}
static bool acquire(Chain &,u32 &index){index=0;return true;}
static bool release(Chain &){return true;}
// A runtime compiler/library lookup reintroduced into the actual header must
// fail this fixture's compilation, even if an event path has not run yet.
#define LoadLibraryW SPARK_RUNTIME_SHADER_COMPILER_IS_FORBIDDEN
#define GetProcAddress SPARK_RUNTIME_SHADER_COMPILER_LOOKUP_IS_FORBIDDEN
#define D3DCompile SPARK_RUNTIME_SHADER_COMPILATION_IS_FORBIDDEN
#include "../mod/src/xrworldsparks.h"
#undef D3DCompile
#undef GetProcAddress
#undef LoadLibraryW

struct Measure {bool recorded=false;unsigned maxRed=0;u64 colored=0,alpha=0,energy=0,red=0,opaqueRed=0;double cx=0,cy=0;};
int main(){ setvbuf(stdout,nullptr,_IONBF,0); setvbuf(stderr,nullptr,_IONBF,0); puts("starting WARP fixture");
 IDXGIFactory4 *factory=nullptr;ok(CreateDXGIFactory1(IID_PPV_ARGS(&factory)));
 IDXGIAdapter *warp=nullptr;ok(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp)));
 ok(D3D12CreateDevice(warp,D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&dev)));
 DXGI_ADAPTER_DESC ad{};warp->GetDesc(&ad);wprintf(L"adapter: %ls\n",ad.Description);warp->Release();factory->Release();
 ID3D12CommandQueue *queue=nullptr;D3D12_COMMAND_QUEUE_DESC qd{};ok(dev->CreateCommandQueue(&qd,IID_PPV_ARGS(&queue)));
 ID3D12CommandAllocator *allocator=nullptr;ok(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator)));
 ID3D12GraphicsCommandList *cmd=nullptr;ok(dev->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator,nullptr,IID_PPV_ARGS(&cmd)));
 ID3D12Fence *fence=nullptr;ok(dev->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)));HANDLE finished=CreateEventW(nullptr,FALSE,FALSE,nullptr);
 puts("device and queue ready; spark resources remain unallocated");
 constexpr UINT n=world_sparks_host::size;
 D3D12_RESOURCE_DESC image{};image.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;image.Width=image.Height=n;image.DepthOrArraySize=image.MipLevels=image.SampleDesc.Count=1;image.Format=DXGI_FORMAT_R32_FLOAT;image.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
 auto depth=resource(image,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_RENDER_TARGET);
 ID3D12DescriptorHeap *depthRtv=nullptr;D3D12_DESCRIPTOR_HEAP_DESC hd{};hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;hd.NumDescriptors=1;ok(dev->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&depthRtv)));dev->CreateRenderTargetView(depth,nullptr,depthRtv->GetCPUDescriptorHandleForHeapStart());
 D3D12_RESOURCE_DESC buffer{};buffer.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;buffer.Width=UINT64(n)*n*4;buffer.Height=buffer.DepthOrArraySize=buffer.MipLevels=buffer.SampleDesc.Count=1;buffer.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
 ID3D12Resource *readback[2]={resource(buffer,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST),resource(buffer,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST)};
 Shown eyes[2]{};
 for(int e=0;e<2;++e){auto &s=eyes[e];s.valid=true;s.ancOk=1;s.epoch=4;s.localOrigin=2;s.pose.q[3]=1;s.pose.p[0]=e?.032f:-.032f;s.pose.p[1]=1.3f;s.raw=s.imgPose=s.pose;
 s.ancL[0]=100;s.ancL[5]=-100;s.ancL[7]=100;
 const float f[2][4]={{-.75f,.95f,.85f,-.65f},{-.9f,.7f,.72f,-.78f}};memcpy(s.fov,f[e],16);memcpy(s.imgFov,f[e],16);}
 auto inactive=[&](const char *label,bool eligible,u64 now){
  world_sparks_host::Depth depths[2]{};
  auto f=world_sparks_host::record(cmd,eyes,depths,eligible,4,2,now,0);
  assert(!f.recorded&&!f.acquired[0]&&!f.acquired[1]);
  assert(!world_sparks_host::tried&&!world_sparks_host::ready&&!world_sparks_host::root&&!world_sparks_host::pipeline&&!world_sparks_host::heap);
  assert(chainCalls==0);
  for(auto &c:world_sparks_host::chains)assert(!c.sc&&!c.img[0]&&!c.rtv);
  printf("%s: no output, no initialization, zero spark GPU allocations PASS\n",label);
 };
 inactive("absent-before-first-event",true,1035);
 shared.worldSparkSeq=2;
 shared.worldSpark={};shared.worldSpark.id=19;shared.worldSpark.issuedMs=1000;shared.worldSpark.epoch=4;shared.worldSpark.localOrigin=2;shared.worldSpark.units=100;shared.worldSpark.power=.8f;shared.worldSpark.point[1]=.75f;shared.worldSpark.point[2]=1.3f;shared.worldSpark.normal[1]=-1;
 inactive("disabled-before-first-event",false,1035);
 inactive("expired-before-first-event",true,1300);
 eyes[1].valid=false;inactive("invalid-eye-before-first-event",true,1035);eyes[1].valid=true;
 u64 serial=0;int slot=0;
 Chain sceneEyes[2]{},exposure{};
 float gray=0;
 world_sparks_host::SceneLight probe{};
 world_sparks_host::DirectEyes *direct=nullptr;
 bool depthCenter=false;
 world_sparks_host::Frame last{};
 auto run=[&](const char *label,float depthValue,bool depthOn,u64 now,bool eligible,int depthEye=-1){
   auto &targets=direct?sceneEyes:world_sparks_host::chains;
   const float clear[4]={0,0,direct?.001f:0.f,direct?1.f:0.f};
   for(auto &s:targets)if(s.rtv)cmd->ClearRenderTargetView(s.rtv->GetCPUDescriptorHandleForHeapStart(),clear,0,nullptr);
   float zclear[4]={depthValue,0,0,0};
   const auto depthTarget=depthRtv->GetCPUDescriptorHandleForHeapStart();
   const D3D12_RECT center{260,230,764,794};
   const float zero[4]{};
   if(depthCenter)cmd->ClearRenderTargetView(depthTarget,zero,0,nullptr);
   cmd->ClearRenderTargetView(depthTarget,zclear,depthCenter?1:0,depthCenter?&center:nullptr);
   auto db=barrier(depth,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COMMON);cmd->ResourceBarrier(1,&db);
   world_sparks_host::Depth depths[2]{};
   if(depthOn)for(int eye=0;eye<2;++eye)if(depthEye<0||eye==depthEye)depths[eye]={depth,D3D12_RESOURCE_STATE_COMMON,n,n,.1f};
   D3D12_RESOURCE_BARRIER source{};
   if(probe.image){
     const float tone[]={gray,gray,gray,1.f};
     cmd->ClearRenderTargetView(exposure.rtv->GetCPUDescriptorHandleForHeapStart(),tone,0,nullptr);
     source=barrier(probe.image,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COMMON);
     cmd->ResourceBarrier(1,&source);
   }
   auto frame=world_sparks_host::record(cmd,eyes,depths,eligible,4,2,now,slot++%3,direct,&probe);
   if(probe.image){
     std::swap(source.Transition.StateBefore,source.Transition.StateAfter);cmd->ResourceBarrier(1,&source);
   }
   last=frame;
   if(direct){
    assert(frame.inScene==frame.recorded);
    for(int e=0;e<2;++e)assert(!frame.acquired[e]&&!frame.views[e].subImage.swapchain);
   }
   for(int e=0;e<2;++e){auto *src=targets[e].img[0];auto b=barrier(src,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE);cmd->ResourceBarrier(1,&b);
    D3D12_TEXTURE_COPY_LOCATION input{src,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};D3D12_TEXTURE_COPY_LOCATION output{readback[e],D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,{}};
    output.PlacedFootprint.Footprint={targets[e].fmt,n,n,1,n*4};cmd->CopyTextureRegion(&output,0,0,0,&input,nullptr);
    std::swap(b.Transition.StateBefore,b.Transition.StateAfter);cmd->ResourceBarrier(1,&b);}
   std::swap(db.Transition.StateBefore,db.Transition.StateAfter);cmd->ResourceBarrier(1,&db);
   ok(cmd->Close());ID3D12CommandList *lists[]={cmd};queue->ExecuteCommandLists(1,lists);ok(queue->Signal(fence,++serial));ok(fence->SetEventOnCompletion(serial,finished));
   assert(WaitForSingleObject(finished,10000)==WAIT_OBJECT_0);
   Measure result[2]{};
   for(int e=0;e<2;++e){unsigned char *p=nullptr;ok(readback[e]->Map(0,nullptr,(void**)&p));
    for(UINT y=0;y<n;++y)for(UINT x=0;x<n;++x){const auto i=(size_t(y)*n+x)*4;const u32 energy=p[i]+p[i+1]+p[i+2];
     if(direct && (!x||!y||x==n-1||y==n-1))assert(!p[i]&&!p[i+1]&&p[i+2]&&p[i+3]==255);
     if(p[i]>result[e].maxRed)result[e].maxRed=p[i];
     if(p[i]>35&&p[i]>3u*p[i+1]&&p[i]>3u*p[i+2]){
        ++result[e].red;
        if(p[i+3]>192)++result[e].opaqueRed;
     }
     if(energy){result[e].colored++;result[e].energy+=energy;result[e].cx+=double(x)*energy;result[e].cy+=double(y)*energy;}if(p[i+3])result[e].alpha++;}
    readback[e]->Unmap(0,nullptr);if(result[e].energy){result[e].cx/=result[e].energy;result[e].cy/=result[e].energy;}
    result[e].recorded=frame.recorded;
    printf("%s eye=%d recorded=%d rgbPixels=%llu alphaPixels=%llu energy=%llu centroid=(%.3f,%.3f)\n",label,e,int(frame.recorded),(unsigned long long)result[e].colored,(unsigned long long)result[e].alpha,(unsigned long long)result[e].energy,result[e].cx,result[e].cy);
   }
   world_sparks_host::release(frame);ok(allocator->Reset());ok(cmd->Reset(allocator,nullptr));return std::vector<Measure>{result[0],result[1]};
 };
 // Before lazy initialization the missing frozen eye used to reject a blood
 // event even though the simulated eye retained the exact shared AER anchor.
 shared.wipeDropletSeq=2;shared.wipeDroplet=shared.worldSpark;shared.worldSparkSeq=0;
 for(auto &eye:eyes){eye.frame=eye.imgFrame=7959;eye.ticket=237;}
 eyes[1].ancOk=0;memset(eyes[1].ancL,0,sizeof eyes[1].ancL);
 inactive("frozen-eye-anchor-absent",true,1035);
 assert(!world_spark_event::restoreFrozenAnchor(eyes,false,4,2));
 eyes[1].ticket++;assert(!world_spark_event::restoreFrozenAnchor(eyes,true,4,2));eyes[1].ticket--;
 eyes[1].localOrigin++;assert(!world_spark_event::restoreFrozenAnchor(eyes,true,4,2));eyes[1].localOrigin--;
 eyes[1].frame--;assert(!world_spark_event::restoreFrozenAnchor(eyes,true,4,2));eyes[1].frame++;
 assert(!world_spark_event::restoreFrozenAnchor(eyes,true,5,2));
 assert(world_spark_event::restoreFrozenAnchor(eyes,true,4,2));
 auto pairedDrop=run("restored-frozen-eye-anchor",0,false,1035,true);
 for(const auto &m:pairedDrop)assert(m.red>20&&m.recorded);
 // Compare with both original eye anchors independently present.
 assert(eyes[0].pose.p[0]<0&&eyes[1].pose.p[0]>0);
 shared.wipeDroplet={};shared.wipeDropletSeq=0;shared.worldSparkSeq=2;
 auto visible=run("visible-no-depth",0,false,1035,true);for(auto &m:visible)assert(m.colored>100&&m.alpha>100);assert(fabs(visible[0].cx-visible[1].cx)>10);
 assert(world_sparks_host::ready&&chainCalls==2);puts("first valid live event lazily initialized the real embedded pipeline PASS");
 auto leftWall=run("near-wall-left-only",.4f,true,1035,true,0);assert(leftWall[0].colored==0&&leftWall[1].energy==visible[1].energy);
 auto rightWall=run("near-wall-right-only",.4f,true,1035,true,1);assert(rightWall[1].colored==0&&rightWall[0].energy==visible[0].energy);
 auto farWall=run("far-wall-5m",.02f,true,1035,true);for(int e=0;e<2;++e)assert(farWall[e].energy==visible[e].energy);
 auto nearWall=run("near-wall-0.25m",.4f,true,1035,true);for(auto &m:nearWall)assert(m.colored==0&&m.alpha==0);
 auto expired=run("expired",0,false,1300,true);for(auto &m:expired)assert(m.colored==0&&m.alpha==0);
 auto unverified=run("unverified-context",0,false,1035,false);for(auto &m:unverified)assert(m.colored==0&&m.alpha==0);
 auto spray=shared.worldSpark;spray.id=33;spray.point[0]=.20f;spray.normal[0]=1;spray.normal[1]=0;
 gvPublishWipeDroplets(S,spray);
 auto both=run("sparks-and-droplets",0,false,1035,true);
 for(int e=0;e<2;++e)assert(both[e].energy>visible[e].energy && both[e].red>5);
 const auto contact=shared.worldSpark;
 shared.worldSpark={};
 auto drops=run("droplets-without-contact",0,false,1035,true);
 for(int e=0;e<2;++e){
    assert(drops[e].red>5 && drops[e].alpha>5);
    assert(drops[e].energy+visible[e].energy==both[e].energy);
 }
 assert(std::fabs(drops[0].cx-drops[1].cx)>10);
 auto hiddenDrops=run("droplets-behind-left-wall",.4f,true,1035,true,0);
 assert(hiddenDrops[0].colored==0&&hiddenDrops[1].energy==drops[1].energy);
 shared.wipeDroplet.epoch++;auto stale=run("droplets-prior-scene",0,false,1035,true);
 for(auto &m:stale)assert(!m.colored&&!m.alpha);
 shared.wipeDroplet.epoch--;shared.wipeDroplet.localOrigin++;
 auto recentered=run("droplets-prior-origin",0,false,1035,true);
 for(auto &m:recentered)assert(!m.colored&&!m.alpha);
 shared.wipeDroplet.localOrigin--;auto aged=run("droplets-expired",0,false,1260,true);
 for(auto &m:aged)assert(!m.colored&&!m.alpha);
 shared.worldSpark=contact;auto concurrent=run("sparks-with-live-droplets",0,false,1035,true);
 shared.wipeDroplet={};auto onlySpark=run("sparks-after-droplets",0,false,1035,true);
 for(int e=0;e<2;++e)assert(onlySpark[e].energy==visible[e].energy && concurrent[e].energy==both[e].energy);
 shared.worldSpark={};auto absent=run("no-event",0,false,1035,true);for(auto &m:absent)assert(m.colored==0&&m.alpha==0);
 // A 31 ms crawler-to-cut gap occurred in a single fight. The two
 // independent emitters must coexist without replacing a wipe or spark.
 auto cut=contact;
 cut.id=1;cut.issuedMs=1031;cut.point[1]=1.25f;cut.normal[0]=1;cut.normal[1]=0;cut.power=1;
 shared.worldSparkSeq=0;shared.wipeDropletSeq=0;
 gvPublishCombatBlood(S,cut);
 auto solo=run("cut-only",0,false,1110,true);
 for(int e=0;e<2;++e){
   assert(solo[e].red>100 && solo[e].opaqueRed>20);
   assert(last.blood[0].id==1 && last.blood[0].cut && last.blood[0].draws[e]>0);
   assert(!last.wipeId && !last.dropDraws[e]);
 }
 assert(fabs(solo[0].cx-solo[1].cx)>10);
 // Real GPU samples on the production pipeline. No encoded signal from
 // another eye, an invalid anchor, a menu, the previous scene, or depth.
 assert(!last.blood[0].sceneSample);
 assert(!probe.bind(depth,eyes[0],0));
 auto badView=eyes[0];badView.flags=GV_SLOT_THEATER;
 assert(makeChain(exposure,n,n,DXGI_FORMAT_R8G8B8A8_UNORM));
 assert(!probe.bind(exposure.img[0],badView,0));
 badView=eyes[0];badView.ancOk=0;
 assert(!probe.bind(exposure.img[0],badView,0));
 assert(probe.bind(exposure.img[0],eyes[0],0));
 gray=.025f;
 auto night=run("night-spray",.02f,true,1110,true);
 assert(last.blood[0].sceneSample);
 gray=.80f;
 auto sun=run("sunlit-spray",.02f,true,1110,true);
 assert(last.blood[0].sceneSample);
 for(int e=0;e<2;++e){
   printf("exposure eye %d, red peak %u/%u/%u\n",e,night[e].maxRed,solo[e].maxRed,sun[e].maxRed);
   assert(night[e].maxRed>8 && night[e].maxRed<44 && sun[e].maxRed<128);
   assert(night[e].alpha==sun[e].alpha && night[e].alpha==solo[e].alpha);
   assert(night[e].energy<solo[e].energy && sun[e].energy>solo[e].energy);
   assert(sun[e].maxRed>2*night[e].maxRed);
 }
 auto covered=run("sunlit-near-wall",.4f,true,1110,true);
 for(auto &m:covered)assert(m.colored==0 && m.alpha==0);
 probe.camera.p[0]=100.f;
 auto outOfFrame=run("offscreen-light-probe",0,false,1110,true);
 assert(!last.blood[0].sceneSample);
 for(int e=0;e<2;++e)assert(outOfFrame[e].energy==solo[e].energy);
 probe={};killChain(exposure);
 for(auto fmt:{DXGI_FORMAT_B8G8R8A8_UNORM_SRGB,DXGI_FORMAT_R10G10B10A2_UNORM,DXGI_FORMAT_R16G16B16A16_FLOAT}){
   assert(makeChain(exposure,n,n,fmt));
   if(fmt==DXGI_FORMAT_R10G10B10A2_UNORM)assert(!probe.bind(exposure.img[0],eyes[0],0));
   assert(probe.bind(exposure.img[0],eyes[0],200.f));
   gray=.01f;auto dim=run("dim-exposure",0,false,1110,true);
   gray=.62f;auto bright=run("bright-exposure",0,false,1110,true);
   assert(last.blood[0].sceneSample);
   for(int e=0;e<2;++e)assert(dim[e].energy<bright[e].energy && bright[e].maxRed<128);
   probe={};killChain(exposure);
 }
 puts("PASS wound probe SDR/sRGB/HDR, dark, bright, offscreen, flat, behind occluder");
 // Every velocity in a narrow forward cone remains inside the
 // sleeve. Both cut faces can eject liquid. Exercise the return fan
 // through the actual shader with an opaque plane 7 cm nearer than
 // the joint, including a stroke pointing directly away from the eyes.
 auto forwardCut=cut;forwardCut.normal[0]=0;forwardCut.normal[1]=1;
 gvPublishCombatBlood(S,forwardCut);
 auto exposed=run("forward-cut-clearing-sleeve",.1f/1.18f,true,1151,true);
 for(auto &m:exposed)assert(m.red>35 && m.opaqueRed>8);
 gvPublishCombatBlood(S,cut);
 auto late=run("cut-tail",0,false,1305,true);
 for(auto &m:late)assert(m.red>8);
 auto nearCut=run("cut-behind-left-wall",.4f,true,1110,true,0);
 assert(!nearCut[0].alpha && nearCut[1].energy==solo[1].energy);
 auto farCut=run("cut-before-far-wall",.02f,true,1110,true);
 auto gone=run("cut-expired",0,false,1391,true);
 for(int e=0;e<2;++e)assert(farCut[e].energy==solo[e].energy && !gone[e].recorded && !gone[e].alpha);
 eyes[0].ancOk=0;
 auto bad=run("cut-missing-eye-anchor",0,false,1110,true);
 for(auto &m:bad)assert(!m.recorded && !m.alpha);
 eyes[0].ancOk=1;
 for(auto &eye:eyes)eye.localOrigin++;
 bad=run("cut-after-recenter",0,false,1110,true);
 for(auto &m:bad)assert(!m.recorded && !m.alpha);
 for(auto &eye:eyes){--eye.localOrigin;eye.epoch++;}
 bad=run("cut-prior-scene",0,false,1110,true);
 for(auto &m:bad)assert(!m.recorded && !m.alpha);
 for(auto &eye:eyes)--eye.epoch;
 ++shared.combatBloodSeq;
 bad=run("cut-torn-write",0,false,1110,true);
 for(auto &m:bad)assert(!m.recorded && !m.alpha);
 ++shared.combatBloodSeq;
 auto wound=cut;wound.id=2;wound.issuedMs=1000;wound.point[0]=-.3f;wound.power=.7f;
 wound.normal[0]=0;wound.normal[2]=1;
 gvPublishCombatBlood(S,wound);
 auto two=run("cut-and-wound",0,false,1110,true);
 for(int e=0;e<2;++e){
   assert(last.blood[0].draws[e]>0 && last.blood[1].draws[e]>0 && !last.blood[1].cut);
   assert(two[e].red>solo[e].red && two[e].energy>solo[e].energy);
 }
 auto farBurst=cut;farBurst.id=3;farBurst.point[1]=2.3f;farBurst.point[2]=.85f;
 gvPublishCombatBlood(S,farBurst);
 gvPublishWipeDroplets(S,spray);gvPublishWorldSpark(S,contact,2);
 auto all=run("three-bursts-wipe-shield",0,false,1110,true);
 for(int e=0;e<2;++e){
   assert(last.blood[2].draws[e]>0 && last.dropDraws[e]>0 && all[e].energy>two[e].energy);
   assert(last.wipeId==spray.id && all[e].red>two[e].red);
 }
 for(auto &b:shared.combatBlood)b={};
 shared.worldSpark={};shared.wipeDroplet={};
 auto eyeCut=cut;eyeCut.point[1]=.1f;
 gvPublishCombatBlood(S,eyeCut);
 auto close=run("cut-near-eye-suppressed",0,false,1070,true);
 for(auto &m:close)assert(!m.recorded && !m.alpha);
 shared.combatBloodSeq=0;
 printf("PASS paired cut red pixels %llu/%llu, high opacity %llu/%llu, concurrent wounds, stale/torn rejection, per-eye depth and near-eye suppression\n",
       (unsigned long long)solo[0].red,(unsigned long long)solo[1].red,
       (unsigned long long)solo[0].opaqueRed,(unsigned long long)solo[1].opaqueRed);
 // Actual both-eye game images of packet 7959, archived capture afwcap_7.bin.
 // Guard and tip are a controlled blade pose across the right frustum edge.
 // The old single emitter at 85% produces no pixels in either image, although
 // part of the blade is clearly visible. Keep the direction along +X in both
 // controls so choosing the visible physical steel must account for the repair.
 const float capturedEye[2][3]={{-.0322758332f,1.7000048161f,.0003596973f},
                                {.0317771770f,1.7000012398f,.0002714479f}};
 const float capturedFov[4]={-.9948376417f,.9948376417f,.9995500445f,-.9995500445f};
 world_sparks::Camera tested[2]{};
 for(int e=0;e<2;++e){auto &v=eyes[e];
     memcpy(v.pose.p,capturedEye[e],12);v.raw=v.imgPose=v.pose;memcpy(v.fov,capturedFov,16);
     memcpy(tested[e].basis,v.ancL,36);memcpy(tested[e].p,v.pose.p,12);memcpy(tested[e].fov,v.fov,16);
     tested[e].units=100;
 }
 const float grip[3]={.15f,.34f,1.60f},tip[3]={.85f,.34f,1.60f};
 auto emitAt=[&](float t){for(int k=0;k<3;++k)spray.point[k]=grip[k]+t*(tip[k]-grip[k]);gvPublishWipeDroplets(S,spray);};
 emitAt(.85f);auto oldEdge=run("actual-pair-tip-offscreen",0,false,1035,true);
 for(const auto &m:oldEdge)assert(!m.alpha && !m.recorded);
 const float section=world_sparks::bladeEmission(grip,tip,tested,.85f);assert(section<.7f && section>=.12f);
 emitAt(section);auto edge=run("actual-pair-visible-steel",0,false,1035,true);
 for(const auto &m:edge)assert(m.alpha>20 && m.red>20);
 const float backTip[3]={.28f,-.45f,1.56f};
 auto behindEmission=[&](float t){for(int k=0;k<3;++k)spray.point[k]=grip[k]+t*(backTip[k]-grip[k]);gvPublishWipeDroplets(S,spray);};
 behindEmission(.85f);auto oldBehind=run("actual-pair-tip-behind-eye",0,false,1035,true);
 for(const auto &m:oldBehind)assert(!m.alpha&&!m.recorded);
 const float visibleSection=world_sparks::bladeEmission(grip,backTip,tested,.85f);
 behindEmission(visibleSection);auto front=run("actual-pair-steel-crosses-near-plane",0,false,1035,true);
 for(const auto &m:front)assert(m.red>20 && m.recorded);
 const float visibleTip[3]={.12f,.80f,1.55f};
 assert(std::fabs(world_sparks::bladeEmission(grip,visibleTip,tested,.85f)-.85f)<1e-5f);
 puts("PASS real spark VS/PS + real init/record on D3D12 WARP: paired asymmetric views, depth occlusion, expiry and attribution controls");
 world_sparks_host::stop();
 for(int failure:{1,2}){
  world_sparks_host::tried=false;chainCalls=0;failChainAt=failure;
  assert(!world_sparks_host::init());
  assert(!world_sparks_host::ready&&!world_sparks_host::root&&!world_sparks_host::pipeline&&!world_sparks_host::heap);
  for(auto &chain:world_sparks_host::chains)assert(!chain.sc&&!chain.img[0]&&!chain.rtv);
  printf("partial creation failure %d: every owned chain/heap/pipeline released PASS\n",failure);
 }
 // The second partial allocation above occurred before any XR work was
 // submitted to these targets. A distinct visible shield impact, wipe
 // or cut may retry. Ordinary scenery must not trigger allocation.
 shared.worldSpark={};shared.wipeDroplet={};
 world_sparks_host::Depth emptyDepths[2]{};
 auto idleTick=[&](u64 at){return world_sparks_host::record(cmd,eyes,emptyDepths,true,4,2,at,0);};
 assert(!idleTick(1035).recorded && chainCalls==2);
 shared.worldSpark=contact;
 assert(!idleTick(1035).recorded && chainCalls==2);
 shared.worldSpark={};
 spray.id=71;spray.issuedMs=1000;
 gvPublishWipeDroplets(S,spray);
 failChainAt=4;
 assert(!idleTick(1035).recorded && chainCalls==4);
 for(u64 t=1040;t<1190;t+=10)assert(!idleTick(t).recorded && chainCalls==4);
 spray.id=72;spray.issuedMs=1300;gvPublishWipeDroplets(S,spray);
 assert(!idleTick(1335).recorded && chainCalls==4);
 spray.id=73;spray.issuedMs=8000;gvPublishWipeDroplets(S,spray);
 auto recoveredDrop=run("wet gesture after transient eye allocation refusal",0,false,8035,true);
 assert(recoveredDrop[0].red>20 && recoveredDrop[1].red>20 && chainCalls==6);
 world_sparks_host::stop();

 // Simulate a failed warm-up followed by a shield-only fight.
 world_sparks_host::tried=false;chainCalls=0;failChainAt=2;
 assert(!world_sparks_host::init() && chainCalls==2);
 auto savedWipe=shared.wipeDroplet;shared.wipeDroplet={};
 shared.worldSpark=contact;shared.worldSparkSeq=2;
 shared.worldSpark.id=(1ull<<63)|71u;shared.worldSpark.issuedMs=9000;
 failChainAt=4;
 auto failed=idleTick(9035);
 assert(failed.shield.id==shared.worldSpark.id && !failed.recorded && chainCalls==4);
 for(u64 t=9040;t<9180;t+=10)assert(!idleTick(t).recorded && chainCalls==4);
 ++shared.worldSpark.id;shared.worldSpark.issuedMs=10000;
 assert(!idleTick(10035).recorded && chainCalls==4);
 ++shared.worldSpark.id;shared.worldSpark.issuedMs=15000;
 auto recoveredShield=run("shield after transient eye allocation refusal",0,false,15035,true);
 assert(last.shield.id==shared.worldSpark.id && last.shield.draws[0] && last.shield.draws[1]);
 for(auto& m:recoveredShield)assert(m.recorded && m.colored>20);
 assert(chainCalls==6);
 shared.worldSpark={};shared.wipeDroplet=savedWipe;
 world_sparks_host::stop();

 // A projection-only recorder sees the last projection. In a mirror session
 // there must be no second scene, no extra XR acquisitions, no transparent
 // clear, and the published eye viewports must drive the depth lookup.
 world_sparks_host::tried=false;
 world_sparks_host::directMode=true;
 world_sparks_host::DirectEyes inlineEyes{};
 direct=&inlineEyes;
 direct->format=world_sparks_host::projectionFormat=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
 for(int e=0;e<2;++e){
  assert(makeChain(sceneEyes[e],n,n,direct->format));
  direct->rt[e]=sceneEyes[e].rtv->GetCPUDescriptorHandleForHeapStart();
  direct->rect[e]={0,0,LONG(n),LONG(n)};
 }
 assert(makeChain(exposure,n,n,DXGI_FORMAT_R8G8B8A8_UNORM));
 assert(probe.bind(exposure.img[0],eyes[0],0));gray=.54f;
 const auto calls=chainCalls;
 auto sceneCut=cut;sceneCut.issuedMs=8000;sceneCut.id=4;sceneCut.point[2]=1.6f;
 gvPublishCombatBlood(S,sceneCut);
 auto heldWipe=shared.wipeDroplet;shared.wipeDroplet={};
 auto inlineCut=run("OBS cut",0,false,8075,true);
 for(auto &m:inlineCut)assert(m.recorded&&m.red>40&&m.alpha==n*n&&m.colored==n*n);
 assert(last.inScene && last.blood[0].id==4 && last.blood[0].sceneSample && !last.wipeId);
 auto inlineWall=run("OBS cut behind wall",.4f,true,8075,true);
 for(auto &m:inlineWall)assert(!m.red&&m.alpha==n*n);
 shared.wipeDroplet=heldWipe;shared.combatBloodSeq=0;
 auto inlineBlood=run("OBS droplets",0,false,8035,true);
 for(auto &m:inlineBlood)assert(m.recorded&&m.red>20&&m.alpha==n*n&&m.colored==n*n);
 shared.worldSpark=contact;shared.worldSparkSeq=2;shared.wipeDroplet={};
 shared.worldSpark.id|=1ull<<63;
 auto inlineSpark=run("OBS sparks",0,false,1035,true);
 assert(last.shield.id==shared.worldSpark.id && last.shield.draws[0] && last.shield.draws[1]);
 for(auto &m:inlineSpark)assert(m.recorded&&m.alpha==n*n&&m.colored==n*n);
 auto held=direct->rt[1];direct->rt[1]={};
 auto skipped=run("OBS missing right image",0,false,1035,true);
 for(int e=0;e<2;++e){
   assert(!skipped[e].recorded&&skipped[e].alpha==n*n&&skipped[e].colored==n*n);
   assert(inlineSpark[e].energy>skipped[e].energy);
 }
 direct->rt[1]=held;
 direct->rect[0]={12,30,328,512};direct->rect[1]={710,532,1014,1000};
 const auto sub=run("OBS distinct eye rects",0,false,1035,true);
 depthCenter=true;
 const auto wall=run("OBS subrect near wall",.4f,true,1035,true);
 for(int e=0;e<2;++e){
   assert(wall[e].energy==skipped[e].energy&&sub[e].energy>wall[e].energy);
   assert(!world_sparks_host::chains[e].sc);
 }
 assert(chainCalls==calls);
 world_sparks_host::stop();
 probe={};killChain(exposure);
 for(auto &eye:sceneEyes)killChain(eye);
 puts("PASS OBS scene blend, no clear, no auxiliary projection, distinct subrect depth, paired ownership");
 for(auto &r:readback)r->Release();depthRtv->Release();depth->Release();cmd->Release();allocator->Release();fence->Release();queue->Release();CloseHandle(finished);dev->Release();
}


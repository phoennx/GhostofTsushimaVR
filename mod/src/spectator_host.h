#pragma once
#include "spectator_gpu.h"
#include "spectator_exchange.h"

namespace spectator_host {
using namespace spectator;
struct Target {ComPtr<ID3D12Resource> screen,gaugeUpload,held[7];HANDLE nameHandle=nullptr;uint32_t serial=0;uint64_t written=0;ComPtr<ID3D12CommandAllocator> allocator;};
static Connection connection;static Target targets[slotCount];static ComPtr<ID3D12GraphicsCommandList> list;
static ComPtr<ID3D12Fence> writtenFence;static HANDLE fenceHandle=nullptr;static Pipeline pipeline;
static ComPtr<ID3D12Resource> gaugeTexture;
static uint64_t gaugeSignature=0;static bool gaugeCopied=false;
static host_pipeline_startup::Once warm;
static bool preparePipeline(unsigned fmt,bool){return pipeline.prepare(dev,(DXGI_FORMAT)fmt);}
// Only AFW can pair a native PQ source with an XR-tonemapped sRGB result.
// Prepare this optional desktop pipeline off the XR thread on first use.
static host_pipeline_startup::Once warmAfwPq;
static ComPtr<ID3D12PipelineState> afwPq;
static bool prepareAfwPq(unsigned fmt,bool){
    return fmt==DXGI_FORMAT_R10G10B10A2_UNORM && pipeline.createAfwPq(dev,&afwPq);
}
static uint32_t nextSerial=1;static uint64_t nextFence=1,lastScene[2]{},lastUI=0,lastMade=0;
static ViewStamp lastStereo{},lastPreferred[2]{};
static Request req{},lastRequest{};static LONG lastConsumer=0;static uint64_t retryAfter=0;
inline Q quat(const GvPose& p){return {p.q[0],p.q[1],p.q[2],p.q[3]};}
inline V3 pos(const GvPose& p){return {p.p[0],p.p[1],p.p[2]};}
static EyeImage sourceEye(const Shown& s){
    EyeImage im{};if(!s.valid||s.tex>=GV_TEXCOUNT||!borrowed_images::owns(s.tex))return im;
    im.color.tex=tex[s.tex];im.camera.q=quat(s.imgPose);im.camera.p=pos(s.imgPose);std::memcpy(im.camera.side,s.imgFov,16);
    if(dtex[s.tex]&&s.dFrame==s.imgFrame&&s.dW&&s.dH&&s.dNear>0){
        im.depth.tex=dtex[s.tex];im.camera.dw=s.dW;im.camera.dh=s.dH;im.camera.nearM=s.dNear;
    }
    return im;
}
struct Capture {ComPtr<ID3D12Resource> color,depth;native_candidate::Snapshot source{};Eye camera{};uint64_t hmdFence=0;bool submitted=false;};
static Capture captures[2];
static LONG capturedRequest=0;
static void captureSubmitted(uint64_t fence,bool queued){
    for(auto &eye:captures)if(eye.hmdFence==fence)eye.submitted=queued;
}
static EyeImage native(const Shown& s){
    if(!s.valid || s.source.eye>1 || !ownFence)return {};
    const auto &copy=captures[s.source.eye];
    const auto done=ownFence->GetCompletedValue();
    // Both private reads run on this same graphics queue after the headset copy.
    // A CPU completion check here discards every new pair on a one-frame-late GPU.
    if(!copy.submitted || !copy.hmdFence || done==UINT64_MAX || !native_candidate::same(copy.source,s.source))return {};
    EyeImage out{};out.camera=copy.camera;out.color.tex=copy.color.Get();
    if(out.camera.dw)out.depth.tex=copy.depth.Get();
    return out;
}
static bool texture(ComPtr<ID3D12Resource>& out,UINT w,UINT h,DXGI_FORMAT f,bool share,ID3D12Device* device=dev){
    D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;d.Width=w;d.Height=h;d.Format=f;d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;
    d.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;if(share)d.Flags|=D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS;
    return SUCCEEDED(device->CreateCommittedResource(&hp,share?D3D12_HEAP_FLAG_SHARED:D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_COMMON,nullptr,IID_PPV_ARGS(out.ReleaseAndGetAddressOf())));
}
struct CaptureSize {Size size{};DXGI_FORMAT format=DXGI_FORMAT_UNKNOWN;};
static CaptureSize wanted[2];
static bool matches(ID3D12Resource* image,const CaptureSize& target){
    if(!image)return false;const auto d=image->GetDesc();
    return d.Width==target.size.w && d.Height==target.size.h && d.Format==target.format;
}
// The graphics thread only records requested dimensions. The optional worker
// is started after xrEndFrame; device allocations never run on the headset list.
struct CaptureAllocator {
    struct Job {
        std::atomic<unsigned> owners{2};std::atomic<bool> finished{false};
        ComPtr<ID3D12Device> device;CaptureSize plan[2]{};Capture ready[2]{};
        void release(){if(owners.fetch_sub(1,std::memory_order_acq_rel)==1)delete this;}
    };
    Job* pending=nullptr;uint64_t retryAt=0;
    static DWORD WINAPI allocate(void* arg){
        auto& self=*static_cast<Job*>(arg);
        SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
        for(int e=0;e<2;++e){
            auto p=self.plan[e];if(!p.size.w)continue;
            auto& eye=self.ready[e];
            if(!texture(eye.color,p.size.w,p.size.h,p.format,false,self.device.Get())||
               !texture(eye.depth,p.size.w,p.size.h,DXGI_FORMAT_R32_FLOAT,false,self.device.Get()))eye={};
        }
        self.finished.store(true,std::memory_order_release);self.release();return 0;
    }
    void prepare(DXGI_FORMAT format,uint64_t completed){
        if(pending){
            if(!pending->finished.load(std::memory_order_acquire))return;
            for(int e=0;e<2;++e){
                auto& eye=pending->ready[e];
                if(pending->plan[e].size.w&&!eye.depth)retryAt=GetTickCount64()+1000;
                if(eye.depth&&wanted[e].format==format&&matches(eye.color.Get(),wanted[e])){
                    if(captures[e].hmdFence>completed)return;
                    captures[e]=std::move(eye);pending->plan[e]={};
                }
            }
            pending->release();pending=nullptr;
        }
        bool needed=false;CaptureSize plan[2]{};
        for(int e=0;e<2;++e){
            if(wanted[e].size.w&&wanted[e].format==format&&!matches(captures[e].color.Get(),wanted[e])){plan[e]=wanted[e];needed=true;}
        }
        if(!needed||GetTickCount64()<retryAt)return;
        auto* job=new(std::nothrow) Job;if(!job){retryAt=GetTickCount64()+1000;return;}
        job->device=dev;job->plan[0]=plan[0];job->plan[1]=plan[1];
        HANDLE worker=CreateThread(nullptr,0,allocate,job,0,nullptr);
        if(worker){pending=job;CloseHandle(worker);}
        else{delete job;retryAt=GetTickCount64()+1000;}
    }
    void finishOnExit(){if(pending){pending->release();pending=nullptr;}}
};
static CaptureAllocator captureAllocator;
// Resample only the eyes the headset has already acquired for this normal
// submission. After xrEndFrame the optional desktop pass reads these private
// resources and never holds a game buffer in the headset's three-image ring.
static bool afwPreferred(const Shown& view,const Shown& fresh){
    return view.valid && fresh.valid && !view.afwSyntheticOnly && view.fence && view.fence<=fresh.fence &&
        view.epoch==fresh.epoch && view.localOrigin==fresh.localOrigin &&
        view.guideCutSerial==fresh.guideCutSerial &&
        !((view.imgFlags|fresh.imgFlags)&(GV_SLOT_THEATER|GV_SLOT_FLAT|GV_SLOT_NATIVE)) &&
        uint32_t(afw_frame::actual(fresh.imgFrame,fresh.imgFlags)-
                 afw_frame::actual(view.imgFrame,view.imgFlags))<=3;
}
static void captureEyes(ID3D12GraphicsCommandList* c,const Shown pick[2],const bool acquired[2],
                        int afwA,bool flat,bool active,uint32_t origin){
    if(!active || !connection.view || !writtenFence || !ownFence || !gameFence || !warm.available())return;
    const LONG demand=connection.view->requestSeq;
    Request live{};if(!readRequest(connection.view,live) || demand!=connection.view->requestSeq || demand==lastConsumer || demand==capturedRequest ||
        live.format!=(uint32_t)pipeline.format || (!flat&&live.origin!=origin))return;
    const uint64_t done=ownFence->GetCompletedValue(),desk=writtenFence->GetCompletedValue(),gameDone=gameFence->GetCompletedValue();
    if(done==UINT64_MAX || desk==UINT64_MAX || gameDone==UINT64_MAX || desk+1<nextFence)return;
    bool space=false;
    for(unsigned i=0;i<slotCount;++i){
        auto &slot=connection.view->slots[i];
        if(!slot.lock && targets[i].written<=desk && uint64_t(InterlockedCompareExchange64(&slot.readUntil,0,0))<=gameDone){space=true;break;}
    }
    if(!space)return;
    for(int e=0;e<2;++e){
        const auto &s=pick[e];
        // A single-eye recording uses only the requested eye. The flat
        // and AFW paths independently decide which source is current.
        if(!flat && afwA<0 && !S->afwOn && live.single() && e!=live.eye())continue;
        if(!flat && afwA>=0){
            // A 30 Hz recording request can always land on the opposite
            // phase. Stage only the requested native eye, or keep demand
            // pending if that image was not available to the headset.
            const int wanted=live.single() ? ((S->afwDebug&16)?0:live.eye()) : afwA;
            if(e!=wanted || !afwPreferred(s,pick[afwA]))continue;
        }
        if(!acquired[e] || (flat&&e!=newestEye(live.eye(),pick[0].valid,pick[1].valid,pick[0].fence,pick[1].fence)) || !s.valid || s.source.eye!=uint32_t(e) ||
           s.epoch!=live.epoch || (!flat&&s.localOrigin!=origin))continue;
        auto &dst=captures[e];EyeImage eyes[2]={sourceEye(s),{}};
        if(!eyes[0].color.tex || (!flat&&!sane(eyes[0].camera)))continue;
        const auto desc=eyes[0].color.tex->GetDesc();
        const auto shape=captureSize((unsigned)desc.Width,desc.Height,live.w,live.h);
        if(!shape.w||!shape.h)continue;
        wanted[e]={shape,pipeline.format};
        if(!dst.depth || !matches(dst.color.Get(),wanted[e]))continue;
        if(dst.hmdFence && native_candidate::same(dst.source,s.source))continue;
        if(dst.hmdFence>done)continue;
        SceneCB cb{};cb.eye[0].depth[1]=(float)eyes[0].camera.dw;cb.eye[0].depth[2]=(float)eyes[0].camera.dh;
        cb.eye[0].depth[3]=srgb(desc.Format)&&!srgb(pipeline.format);
        // The game sources allow simultaneous access and implicit read promotion.
        // The headset is already reading them on this exact command list.
        transPair(c,dst.color.Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_RENDER_TARGET,
                    dst.depth.Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_RENDER_TARGET);
        ID3D12Resource* noLayers[3]{};Cuts noCuts{};
        pipeline.begin(dev,c,Pipeline::screenSlots+ring*2+e,dst.color.Get(),cb,noCuts,eyes,noLayers,dst.depth.Get());
        transPair(c,dst.color.Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COMMON,
                    dst.depth.Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COMMON);
        dst.source=s.source;dst.camera=eyes[0].camera;
        if(eyes[0].depth.tex){dst.camera.dw=shape.w;dst.camera.dh=shape.h;}
        dst.hmdFence=ownNext;dst.submitted=false; // Confirm after this headset command list is queued.
        capturedRequest=demand;
    }
}
static bool readyExchange(LONG& sequence){
    if(!dev||!connection.open(g_pid,false)||!readRequest(connection.view,req,&sequence)||GetTickCount64()<retryAfter)return false;
    if(writtenFence)return true;
    ComPtr<ID3D12Fence> fence;wchar_t path[96];name(path,g_pid,GetCurrentProcessId(),0,-1);
    if(FAILED(dev->CreateFence(0,D3D12_FENCE_FLAG_SHARED,IID_PPV_ARGS(&fence)))||
        FAILED(dev->CreateSharedHandle(fence.Get(),nullptr,GENERIC_ALL,path,&fenceHandle))){retryAfter=GetTickCount64()+2000;return false;}
    writtenFence=fence;return true;
}
static bool targetFor(unsigned i){
    Target& t=targets[i];const DXGI_FORMAT f=(DXGI_FORMAT)req.format;
    if(t.screen){
        const auto desc=t.screen->GetDesc();
        if(desc.Width==req.w&&desc.Height==req.h&&desc.Format==f)return true;
    }
    ComPtr<ID3D12Resource> image;if(!texture(image,req.w,req.h,f,true))return false;
    const auto generation=nextSerial++;wchar_t path[96];name(path,g_pid,GetCurrentProcessId(),generation,int(i));
    HANDLE h=nullptr;if(FAILED(dev->CreateSharedHandle(image.Get(),nullptr,GENERIC_ALL,path,&h)))return false;
    if(t.nameHandle)CloseHandle(t.nameHandle);t.nameHandle=h;t.screen=image;t.serial=generation;return true;
}
// Render the normal UI key shader once, using a private target while a recorder is consuming
// frames. The headset receives an identical GPU copy. The mirror never rereads the game's
// rotating UI ring after xrEndFrame and never reads an OpenXR swapchain.
struct UiTarget {ID3D12Resource* image=nullptr;D3D12_CPU_DESCRIPTOR_HANDLE rtv{};bool captured=false, deferred=false;};
static ComPtr<ID3D12Resource> hudAtlas,wristArt;
static ComPtr<ID3D12DescriptorHeap> hudRtv;
static uint64_t hudTag=0,wristTag=0,atlasRetire=0;
static LONG hudGeneration=0;
// Keep AFW wrist ownership separate from the ordinary mirror path. hudEnd
// has already advanced atlasRetire to this pending list before wristCopy.
// A small, unrelated image must only wait for its own previous use.
static ComPtr<ID3D12Resource> afwWristArt;
static uint64_t afwWristRetire=0;
static bool afwWristCurrent=false;
// Only a failed optional allocation can delay another attempt. Keep
// the headset copy and all desktop requests on their ordinary schedule.
static struct AfwWristFailure {
    uint64_t retryAt=0;LONG generation=0;unsigned w=0,h=0;DXGI_FORMAT fmt{};
} afwWristFailure;
static bool sized(ComPtr<ID3D12Resource>& image,unsigned w,unsigned h,DXGI_FORMAT fmt){
    if(image){const auto d=image->GetDesc();if(d.Width==w&&d.Height==h&&d.Format==fmt)return true;}
    if(ownFence&&ownFence->GetCompletedValue()<atlasRetire)return false;
    return texture(image,w,h,fmt,false);
}
// Mixed and odd requests always use the full redraw path.
static bool hudIdle(bool afw=false,bool* freshRequest=nullptr){
    if(freshRequest)*freshRequest=false;
    if(!connection.view || !writtenFence)return true;
    Request live{};LONG sequence=0;bool expired=false;
    // A minimized consumer can leave its last coherent request mapped.
    // Never let an odd, changed or invalid request authorize a repeat.
    if(readRequest(connection.view,live,&sequence,afw?&expired:nullptr)){
        if(freshRequest)*freshRequest=afw && sequence!=lastConsumer;
        return sequence==lastConsumer;
    }
    return expired;
}
// AFW can retain exact released XR layers even on a new desktop request.
// Only reuse existing private targets. No allocation or CPU/GPU wait.
static bool afwMirrorReady(const Chain& chain,const int* wristBox){
    if(!ownFence || !writtenFence || !hudAtlas || !hudRtv ||
       !hudRtv->GetCPUDescriptorHandleForHeapStart().ptr)return false;
    const auto done=writtenFence->GetCompletedValue();
    if(done==UINT64_MAX || done+1<nextFence || ownFence->GetCompletedValue()==UINT64_MAX)return false;
    const auto d=hudAtlas->GetDesc();
    if(d.Width!=chain.w || d.Height!=chain.h || d.Format!=chain.fmt)return false;
    if(!wristBox)return true;
    if(!afwWristArt || wrist::sc.fmt!=chain.fmt)return false;
    const auto b=afwWristArt->GetDesc();
    return b.Width==unsigned(wristBox[2]) && b.Height==unsigned(wristBox[3]) && b.Format==chain.fmt;
}
static UiTarget afwMirrorBegin(ID3D12GraphicsCommandList* c){
    trans(c,hudAtlas.Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_RENDER_TARGET);
    return {hudAtlas.Get(),hudRtv->GetCPUDescriptorHandleForHeapStart(),true,false};
}
static void recordAfwWrist(ID3D12GraphicsCommandList* c,const Shown& ui,
                           const D3D12_TEXTURE_COPY_LOCATION& src,const D3D12_BOX& box){
    D3D12_TEXTURE_COPY_LOCATION art{afwWristArt.Get(),D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};
    trans(c,afwWristArt.Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_COPY_DEST);
    c->CopyTextureRegion(&art,0,0,0,&src,&box);
    trans(c,afwWristArt.Get(),D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_COMMON);
    wristTag=ui.fence;afwWristRetire=ownNext;afwWristCurrent=true;
    afwWristFailure.retryAt=0;
}
static void captureAfwWrist(ID3D12GraphicsCommandList* c,const Shown& ui,
                            const D3D12_TEXTURE_COPY_LOCATION& src,const D3D12_BOX& box){
    if(!ownFence || !writtenFence || box.left>=box.right || box.top>=box.bottom)return;
    const auto desk=writtenFence->GetCompletedValue(),done=ownFence->GetCompletedValue();
    if(desk==UINT64_MAX || desk+1<nextFence || done==UINT64_MAX)return;
    const unsigned w=box.right-box.left,h=box.bottom-box.top;
    const auto fmt=wrist::sc.fmt;
    if(afwWristArt){
        const auto d=afwWristArt->GetDesc();
        if(d.Width==w && d.Height==h && d.Format==fmt){
            recordAfwWrist(c,ui,src,box);return;
        }
        if(done<afwWristRetire)return;
    }
    ComPtr<ID3D12Resource> image;
    auto& failure=afwWristFailure;
    if(failure.retryAt && failure.generation==uiGenOpen && failure.w==w && failure.h==h &&
       failure.fmt==fmt && GetTickCount64()<failure.retryAt)return;
    if(!texture(image,w,h,fmt,false)){
        failure={GetTickCount64()+1000,uiGenOpen,w,h,fmt};
        return;
    }
    afwWristArt=image;
    recordAfwWrist(c,ui,src,box);
}
static void afwMirrorEnd(ID3D12GraphicsCommandList* c,const Shown& ui,
                         const D3D12_TEXTURE_COPY_LOCATION& src,const int* p){
    // Leave the private atlas uncut. The desktop applies its own cuts.
    trans(c,hudAtlas.Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COMMON);
    hudGeneration=uiGenOpen;hudTag=ui.fence;atlasRetire=ownNext;wristTag=0;afwWristCurrent=false;
    if(!p)return;
    // Same raw wrist rectangle as forwardWrist. Converted sources never enter.
    const D3D12_BOX box{UINT(p[0]),UINT(p[1]),0,UINT(p[0]+p[2]),UINT(p[1]+p[3]),1};
    recordAfwWrist(c,ui,src,box);
}
static UiTarget hudBegin(ID3D12GraphicsCommandList* c,Chain& chain,unsigned index,bool onDemand){
    UiTarget result{chain.img[index],{},false};
    if(chain.rtv){result.rtv=chain.rtv->GetCPUDescriptorHandleForHeapStart();result.rtv.ptr+=size_t(index)*chain.step;}
    LONG sequence=0; Request live{};
    if(!result.rtv.ptr||!connection.view||!writtenFence)return result;
    // A request is a seqlock. If demand changes during the read, keep it
    // pending until we have a coherent frame instead of consuming it without UI.
    if(!readRequest(connection.view,live,&sequence)){
        result.deferred=onDemand;
        return result;
    }
    // No new desktop sample needed. Key directly into the acquired XR image.
    // Also defer eye capture and publish together, so a request arriving after
    // this point can never consume the previous atlas with the new eyes. Leave
    // the request pending. FG can reuse a released HUD and needs its atlas.
    if(onDemand && sequence==lastConsumer){result.deferred=true;return result;}
    // Both lists execute in order on the same direct queue. A prior HUD
    // transfer may still be in flight. sized() retires its resources before
    // replacing them. Reusing the existing atlas needs no extra CPU wait.
    if(!ownFence||writtenFence->GetCompletedValue()+1<nextFence||
       (!onDemand&&ownFence->GetCompletedValue()<ownVal[(ring+2)%3])){
        result.deferred=onDemand;
        return result;
    }
    if(!hudRtv){D3D12_DESCRIPTOR_HEAP_DESC d{};d.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;d.NumDescriptors=1;
        if(FAILED(dev->CreateDescriptorHeap(&d,IID_PPV_ARGS(&hudRtv))))return result;}
    auto previous=hudAtlas.Get();if(!sized(hudAtlas,chain.w,chain.h,chain.fmt))return result;
    const auto privateRtv=hudRtv->GetCPUDescriptorHandleForHeapStart();
    if(hudAtlas.Get()!=previous)dev->CreateRenderTargetView(hudAtlas.Get(),nullptr,privateRtv);
    trans(c,hudAtlas.Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_RENDER_TARGET);
    return {hudAtlas.Get(),privateRtv,true};
}
static void hudEnd(ID3D12GraphicsCommandList* c,const UiTarget& target,ID3D12Resource* xrImage,const Shown& ui){
    if(!target.captured)return;
    forwardHud(c,target.image,xrImage);
    hudGeneration=uiGenOpen;hudTag=ui.fence;atlasRetire=ownNext;wristTag=0;afwWristCurrent=false;
}
static bool wristCopy(ID3D12GraphicsCommandList* c,const UiTarget& target,const Shown& ui,const D3D12_BOX& box,
                      const D3D12_TEXTURE_COPY_LOCATION& src,const D3D12_TEXTURE_COPY_LOCATION& dst){
    if(!target.captured||!sized(wristArt,box.right-box.left,box.bottom-box.top,wrist::sc.fmt))return false;
    // Copy the unkeyed rectangle once from the same native source the game selected. The
    // ordinary wrist and the spectator wrist subsequently read these exact bytes.
    forwardWrist(c,wristArt.Get(),src,dst,box);
    wristTag=ui.fence;return true;
}
struct Ui {
    const XrCompositionLayerBaseHeader*const* layers=nullptr;unsigned n=0;
    const XrCompositionLayerQuad *panel=nullptr,*secondPanel=nullptr,*wrist=nullptr,*gaugeQuad=nullptr;
    const GvShared::Wui* pieces=nullptr;unsigned count=0,flags=0;bool cutting=false,cutWrist=false,haveUi=false,flat=false,afw=false;
    XrSpace localSpace=XR_NULL_HANDLE;const Shown* image=nullptr;bool hurt=false,looking=false;
};
static ID3D12Resource* gaugeImage(ID3D12GraphicsCommandList* c,Target& t,const Ui& ui){
    bool visible=false;for(unsigned j=0;j<ui.n;j++)visible|=ui.layers[j]==(const XrCompositionLayerBaseHeader*)ui.gaugeQuad;
    if(!visible||!gauge::haveImage||!gauge::px)return nullptr;
    if(!gaugeTexture&&!texture(gaugeTexture,gauge::W,gauge::H,gauge::sc.fmt,false))return nullptr;
    if(gaugeCopied&&gaugeSignature==gauge::sigDrawn)return gaugeTexture.Get();
    if(!t.gaugeUpload){D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_UPLOAD;
        D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;d.Width=gauge::upSize;d.Height=d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if(FAILED(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&t.gaugeUpload))))return nullptr;}
    unsigned char* m;D3D12_RANGE empty{};if(FAILED(t.gaugeUpload->Map(0,&empty,(void**)&m)))return nullptr;
    for(unsigned y=0;y<gauge::H;y++)memcpy(m+gauge::fp.Offset+size_t(y)*gauge::fp.Footprint.RowPitch,gauge::px+y*gauge::W,gauge::W*4);
    t.gaugeUpload->Unmap(0,nullptr);
    trans(c,gaugeTexture.Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_COPY_DEST);
    D3D12_TEXTURE_COPY_LOCATION from{t.gaugeUpload.Get(),D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,{}};from.PlacedFootprint=gauge::fp;
    D3D12_TEXTURE_COPY_LOCATION to{gaugeTexture.Get(),D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};
    c->CopyTextureRegion(&to,0,0,0,&from,nullptr);trans(c,gaugeTexture.Get(),D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_COMMON);
    gaugeCopied=true;gaugeSignature=gauge::sigDrawn;return gaugeTexture.Get();
}
static unsigned makeCuts(Cuts& cuts,const Ui& u){
    if(!u.haveUi||!uiSc.w||!uiSc.h)return 0;unsigned n=0;
    auto insert=[&](const int* p){if(n>=18||p[2]<=0||p[3]<=0)return;float* v=cuts.rect[n++];v[0]=float(p[0])/uiSc.w;v[1]=float(p[1])/uiSc.h;v[2]=float(p[0]+p[2])/uiSc.w;v[3]=float(p[1]+p[3])/uiSc.h;};
    if(u.cutWrist)insert(wrist::px);
    if(u.cutting)for(unsigned i=0;i<u.count;i++)if(u.pieces[i].kind<8||u.pieces[i].kind>10)insert(u.pieces[i].px);
    return n;
}
static void paintUi(ID3D12GraphicsCommandList* c,unsigned slot,const View& camera,const Ui& u,unsigned cuts,ID3D12Resource*const textures[3]){
    if(!u.image)return;
    const unsigned fullAtlas=0;
    // With a hidden AFW panel the actual submitted world pieces are the
    // only visible HUD. A fullscreen branch would discard every one.
    const bool fullscreenPanel=u.flat || ((u.flags&(GV_UI_HEAD|GV_UI_FULL)) &&
        !(u.afw && (u.flags&GV_UI_NOPANEL)));
    auto paint=[&](const XrCompositionLayerQuad* quad,unsigned atlas,bool flat,int cutCount,int color){
        if(!textures[atlas]||(!flat&&(!quad||quad->space!=u.localSpace)))return;
        QuadCB q{};
        if(flat)fullscreen(q);
        else{if(!quad||quad->space!=u.localSpace)return;
            const auto& x=quad->pose;const auto& p=x.position;const auto& v=x.orientation;
            if(!place(q,camera,{v.x,v.y,v.z,v.w},{p.x,p.y,p.z},quad->size.width,quad->size.height))return;}
        if(quad&&atlas==fullAtlas){if(!uiSc.w||!uiSc.h)return;const auto& r=quad->subImage.imageRect;q.uv[0]=float(r.offset.x)/uiSc.w;q.uv[1]=float(r.offset.y)/uiSc.h;
            q.uv[2]=float(r.extent.width)/uiSc.w;q.uv[3]=float(r.extent.height)/uiSc.h;}
        else{q.uv[2]=q.uv[3]=1;}
        q.flags[0]=atlas==2||S->uiPremul?0.f:1.f;q.flags[1]=float(cutCount);
        q.flags[3]=srgb(textures[atlas]->GetDesc().Format)&&!srgb(pipeline.format);
        if(color>=8&&color<=10){static const float rgb[3][4]={{1,.85f,.3f,.95f},{.35f,1,.4f,.9f},{1,.35f,.25f,.9f}};
            memcpy(q.tint,rgb[color-8],16);q.flags[2]=1;}
        pipeline.layer(c,slot,atlas,q);
    };
    auto classify=[&](unsigned i){
        auto* base=u.layers[i];if(!base||base->type!=XR_TYPE_COMPOSITION_LAYER_QUAD)return HudPart::Hidden;
        auto* q=(const XrCompositionLayerQuad*)base;
        if(q==u.panel||q==u.secondPanel)return HudPart::Panel;
        if(q==u.wrist)return HudPart::Wrist;
        if(q==u.gaugeQuad)return HudPart::Gauge;
        return q->subImage.swapchain&&q->subImage.swapchain==wuiSc.sc?HudPart::Cutout:HudPart::Hidden;
    };
    hudDrawOrder(u.n,fullscreenPanel,u.flat,u.haveUi,u.flags&GV_UI_NOPANEL,classify,[&](HudPart part,unsigned i){
        if(part==HudPart::Fullscreen){paint(nullptr,fullAtlas,true,0,0);return;}
        auto* q=(const XrCompositionLayerQuad*)u.layers[i];
        if(part==HudPart::Panel)paint(q,fullAtlas,false,cuts,0);
        else if(part==HudPart::Wrist)paint(q,1,false,0,0);
        else if(part==HudPart::Gauge)paint(q,2,false,0,0);
        else if(part==HudPart::Cutout){
            int kind=0;const auto& rect=q->subImage.imageRect;
            for(unsigned j=0;j<u.count;j++){const auto& e=u.pieces[j];
                if(e.px[0]==rect.offset.x&&e.px[1]==rect.offset.y&&e.px[2]==rect.extent.width&&e.px[3]==rect.extent.height){kind=e.kind;break;}}
            paint(q,fullAtlas,false,0,kind);
        }
    });
}
// A stable recording needs the two cameras from the same presentation.
// In image-space AFW the shader target stays in the original local frame
// while displayDst follows the published world anchor. Late AFW moves BOTH
// eyes to display time, so never pair its result with a game-time capture.
static bool afwViews(EyeImage (&images)[2],int source,const Shown& fresh,const bool transparent[2]){
    if(source<0 || source>1 || !fresh.valid || !fresh.fence || !(fresh.dNear>0))return false;
    EyeImage pair[2]{};
    for(int e=0;e<2;++e){
        const auto& view=shown[e];
        if(!view.valid || view.localOrigin!=fresh.localOrigin || view.epoch!=fresh.epoch ||
           view.frame!=fresh.frame || view.ticket!=fresh.ticket || (view.flags&(GV_SLOT_FLAT|GV_SLOT_THEATER)))return false;
        const auto& trace=afw::trace[e];
        if(e==source && !trace.called){
            if(!images[e].color.tex || !images[e].depth.tex ||
               memcmp(&fresh.imgPose,&view.pose,sizeof(GvPose)) || memcmp(fresh.imgFov,view.fov,sizeof view.fov))return false;
            pair[e]=images[e];
            continue;
        }
        const auto& k=afw::lastKey[e];
        // A pair requested after the warp may expose its extra nasal
        // margin. Never publish that as stereo; use the existing native
        // fallback until a complete full-quality pair is available.
        if(k.guarded)return false;
        if(!(k.ok&&k.fa==fresh.fence) || !trace.success || trace.a.fence!=fresh.fence ||
           trace.a.tex!=int(fresh.tex) || memcmp(&trace.dst,&k.dst,sizeof(GvPose)) ||
           memcmp(&k.displayDst,&view.pose,sizeof(GvPose)) || memcmp(trace.dfov,view.fov,sizeof view.fov) ||
           !afw::outT[e] || !afw::outD[e] || !afw::outW || !afw::outH)return false;
        auto& out=pair[e];
        out.camera.q=quat(view.pose);out.camera.p=pos(view.pose);
        memcpy(out.camera.side,view.fov,sizeof view.fov);
        out.camera.dw=afw::outW;out.camera.dh=afw::outH;out.camera.nearM=fresh.dNear;
        out.color={transparent[e]&&afw::compT[e]?afw::compT[e]:afw::outT[e],D3D12_RESOURCE_STATE_COPY_SOURCE};
        out.depth={afw::outD[e],D3D12_RESOURCE_STATE_COPY_SOURCE};
    }
    if(!sane(pair[0].camera)||!sane(pair[1].camera))return false;
    images[0]=pair[0];images[1]=pair[1];return true;
}
static void publish(const Shown pick[2],int afwA,const bool transparent[2],bool flat,bool active,uint32_t origin,const Ui& u,bool afwProjection){
    LONG consumer=0;
    if(!active||!readyExchange(consumer)||!gameFence||consumer==lastConsumer)return;
    const uint64_t completed=writtenFence->GetCompletedValue(),readDone=gameFence->GetCompletedValue();
    // At most one optional desktop command list can be in flight. A late consumer, slow GPU, or disabled
    // window never leads to a queue wait or multiple frames of optional work ahead of the headset.
    if(completed==UINT64_MAX||readDone==UINT64_MAX||completed+1<nextFence)return;
    if(warm.begin(req.format,false,preparePipeline)||!warm.available())return;
    if(!ownFence)return;
    const auto headsetDone=ownFence->GetCompletedValue();if(headsetDone==UINT64_MAX)return;
    captureAllocator.prepare((DXGI_FORMAT)req.format,headsetDone);
    if(pipeline.format!=(DXGI_FORMAT)req.format){
        for(auto& eye:captures)if(eye.hmdFence>headsetDone)return;
        if(!pipeline.prepare(dev,(DXGI_FORMAT)req.format)){retryAfter=GetTickCount64()+2000;return;}
    }
    const DWORD host=GetCurrentProcessId();const bool fixed=S->afwOn && (S->afwDebug&16);
    const int pref=fixed?0:req.eye();
    int anchor=afwA>=0?afwA:spectator::newestEye(pref,pick[0].valid,pick[1].valid,pick[0].fence,pick[1].fence);
    if(!pick[anchor].valid||req.epoch!=pick[anchor].epoch||(!flat&&req.origin!=origin))return;
    const auto& fresh=pick[anchor];EyeImage im[2]={native(pick[0]),native(pick[1])};
    bool pair=!flat&&!S->afwOn&&im[0].color.tex&&im[1].color.tex&&pick[0].ticket==pick[1].ticket&&pick[0].imgFrame==pick[1].imgFrame&&pick[0].epoch==pick[1].epoch&&
        pick[0].localOrigin==pick[1].localOrigin&&pick[0].guideCutSerial==pick[1].guideCutSerial&&!(pick[0].imgFlags&(GV_SLOT_FLAT|GV_SLOT_THEATER))&&!(pick[1].imgFlags&(GV_SLOT_FLAT|GV_SLOT_THEATER));
    const bool needPq=afwA>=0 && !flat && afwProjection && !req.single() && g_eyeBlit;
    const bool pqReady=!needPq || (pipeline.format==DXGI_FORMAT_R10G10B10A2_UNORM &&
        eyeblit::paperWhite>=40 && eyeblit::paperWhite<=1000 &&
        !warmAfwPq.begin(req.format,false,prepareAfwPq) && warmAfwPq.available() && afwPq);
    if(afwA>=0&&!flat)
        pair=pqReady && afwProjection && !req.single() && afwViews(im,afwA,fresh,transparent);
    pair=pair&&!req.single()&&sane(im[0].camera)&&sane(im[1].camera);
    if(pair&&(!im[0].depth.tex||!im[1].depth.tex)){
        // Apply the same rotation-only projection on both sides of the seam.
        for(auto& eye:im){eye.depth={};eye.camera.dw=eye.camera.dh=0;eye.camera.nearM=0;}
    }
    const uint64_t now=GetTickCount64();
    const Eye otherCamera=im[1-pref].camera;
    if(!pair){
        if(!flat){
            // Leave an already-completed midpoint on screen through one missed
            // pair. Never alternate a right-only image with a recent left fallback.
            const bool readyPreferred=afwA>=0 ? afwPreferred(pick[pref],fresh) && im[pref].color.tex :
                pick[pref].valid&&pick[pref].epoch==fresh.epoch&&pick[pref].localOrigin==fresh.localOrigin&&
                pick[pref].guideCutSerial==fresh.guideCutSerial&&unsigned(fresh.imgFrame-pick[pref].imgFrame)<=3&&native(pick[pref]).color.tex;
            anchor=req.single()?(readyPreferred?pref:-1):singleEye(anchor,pref,readyPreferred,lastStereo.recent(fresh.epoch,origin,fresh.imgFrame,fresh.guideCutSerial,now,2,50),lastPreferred[pref].recent(fresh.epoch,origin,fresh.imgFrame,fresh.guideCutSerial,now,12,160));
            if(anchor<0||anchor!=pref)return;
        }
        im[0]=native(pick[anchor]);im[1]={};
        // The camera is already at the requested eye. No depth reconstruction
        // or opposite-eye coverage is needed, even for a narrow foreground edge.
        if(req.single()&&!flat){
            im[0].depth={};im[0].camera.dw=im[0].camera.dh=0;im[0].camera.nearM=0;
        }
    }
    const auto& ref=pick[anchor];if(!im[0].color.tex||(!flat&&!sane(im[0].camera)))return;
    const uint64_t uiFence=u.haveUi&&u.image?u.image->fence:0;
    const uint64_t tag0=ref.fence,tag1=pair?(afwA>=0?ref.fence:pick[1-anchor].fence):0;
    if(!memcmp(&req,&lastRequest,sizeof req)&&lastScene[0]==tag0&&lastScene[1]==tag1&&lastUI==uiFence&&now-lastMade<120)return;
    unsigned i=0;Slot* slot=nullptr;
    for(unsigned j=0;j<slotCount;j++){
        const unsigned index=(unsigned(nextFence)+j)%slotCount;
        if(targets[index].written>completed)continue;
        auto& s=connection.view->slots[index];if(InterlockedCompareExchange(&s.lock,1,0)!=0)continue;
        if(uint64_t(InterlockedCompareExchange64(&s.readUntil,0,0))<=readDone){i=index;slot=&s;break;}
        InterlockedExchange(&s.lock,0);
    }
    if(!slot)return;struct Unlock{Slot* slot;~Unlock(){InterlockedExchange(&slot->lock,0);}} unlock{slot};
    if(!targetFor(i)){retryAfter=now+2000;return;}
    auto& t=targets[i];if(!t.allocator&&FAILED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&t.allocator))))return;
    if(!list){if(FAILED(dev->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,t.allocator.Get(),nullptr,IID_PPV_ARGS(&list))))return;}
    else if(FAILED(t.allocator->Reset())||FAILED(list->Reset(t.allocator.Get(),nullptr)))return;
    auto* cmd=list.Get();SceneCB cb{};View center;
    if(flat){cb.view[3]=1;cb.eye[0].bounds[2]=cb.eye[0].bounds[3]=1;
        if(ref.imgFlags&GV_SLOT_CROP169){const auto d=im[0].color.tex->GetDesc();float h=(float(d.Width)/d.Height)/(16.f/9.f);
            h=std::min(1.f,h);cb.eye[0].bounds[1]=.5f*(1-h);cb.eye[0].bounds[3]=h;}}
    else{const bool knownCenter=!req.single()&&!pair&&anchor==pref&&sane(otherCamera)&&pick[1-pref].epoch==ref.epoch&&pick[1-pref].localOrigin==ref.localOrigin&&pick[1-pref].imgFrame==ref.imgFrame;
        center=camera(im[0].camera,pair?&im[1].camera:knownCenter?&otherCamera:nullptr);cb.view[0]=center.tx;cb.view[1]=center.ty;cb.view[2]=pair?(pref?3.f:2.f):1.f;
        cb.eye[0]=pack(center,im[0].camera);if(pair)cb.eye[1]=pack(center,im[1].camera);}
    framePicture(cb,req.bars,flat?nullptr:&center,flat?nullptr:&im[pair?pref:0].camera);
    for(int e=0;e<2;e++)if(im[e].color.tex)cb.eye[e].depth[3]=srgb(im[e].color.tex->GetDesc().Format)&&!srgb(pipeline.format);
    const bool hdrPair=needPq && pair;
    // The AFW target already carries the XR grade, either as sRGB (which
    // the SRV linearizes) or as linear UNORM on runtimes without that view.
    // Only the native ten-bit capture still needs to be decoded from PQ.
    if(hdrPair)for(int e=0;e<2;++e)
        cb.eye[e].depth[3]=eyeblit::tenBit(im[e].color.tex->GetDesc().Format)?-eyeblit::paperWhite:eyeblit::paperWhite;
    const bool hudMatches=u.haveUi&&u.image&&u.image->fence==hudTag&&hudGeneration==uiGenOpen;
    auto* wristImage=afwWristCurrent ? (u.afw ? afwWristArt.Get() : nullptr) : wristArt.Get();
    ID3D12Resource* layers[3]={hudMatches?hudAtlas.Get():nullptr,hudMatches&&wristTag==hudTag?wristImage:nullptr,gaugeImage(cmd,t,u)};
    for(int e=0;e<2;e++){t.held[2*e]=im[e].color.tex;t.held[2*e+1]=im[e].depth.tex;}
    for(int a=0;a<3;a++)t.held[4+a]=layers[a];
    auto states=[&](bool begin){
        for(auto& eye:im)for(Input a:{eye.color,eye.depth})if(a.tex)trans(cmd,a.tex,begin?a.state:D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,begin?D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE:a.state);
        for(auto* art:layers)if(art)trans(cmd,art,begin?D3D12_RESOURCE_STATE_COMMON:D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,begin?D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE:D3D12_RESOURCE_STATE_COMMON);
    };
    Cuts cuts{};const unsigned cutCount=makeCuts(cuts,u);
    states(true);trans(cmd,t.screen.Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_RENDER_TARGET);
    pipeline.begin(dev,cmd,i,t.screen.Get(),cb,cuts,im,layers,nullptr,hdrPair?afwPq.Get():nullptr);paintUi(cmd,i,center,u,cutCount,layers);
    trans(cmd,t.screen.Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COMMON);states(false);
    if(FAILED(cmd->Close())){retryAfter=now+2000;return;}
    ID3D12CommandList* lists[]={cmd};queue->ExecuteCommandLists(1,lists);
    const auto submit=nextFence++;if(FAILED(queue->Signal(writtenFence.Get(),submit))){retryAfter=UINT64_MAX;return;}
    t.written=submit;
    slot->image={host,t.serial,ref.epoch,flat?UINT32_MAX:origin,ref.imgFrame,flat?1u:0u,ref.guideCutSerial,submit,now,req.bars};
    if(flat){lastStereo={};lastPreferred[0]=lastPreferred[1]={};}
    else {
        const ViewStamp stamp{ref.epoch,origin,ref.imgFrame,ref.guideCutSerial,now};
        if(pair)lastStereo=stamp;
        if(pair||anchor==pref)lastPreferred[pref]=stamp;
    }
    lastMade=now;lastRequest=req;lastConsumer=consumer;lastUI=uiFence;lastScene[0]=tag0;lastScene[1]=tag1;
}
}

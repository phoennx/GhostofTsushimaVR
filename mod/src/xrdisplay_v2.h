// GoTVRHost: the optional display overlays (hud_katana_v2, hud_ranged_v2, hud_sight_v2).
// Three small images of our own on quad layers directly above the scene and below every
// existing HUD layer. They are added last and only into layers nothing else needed, so the
// wrist, the room HUD, the prompts and the menus are never covered, cut or left out.
// Everything is placed with the record of the eye image actually shown (gotvr_shared.h,
// GvDisplayTail). No record, no spare layer or a failed call: that overlay is not drawn.
#pragma once
#include <cstdlib>
#include "vr_display_v2.h"
namespace display_hud {
static display_v2::Settings cfg;
static GvSharedBlock *block=nullptr;   // a second, read-only view that includes the tail

static void load(const wchar_t *dir,HANDLE mapping) {   // reads the settings, never writes them
    wchar_t ini[MAX_PATH];swprintf(ini,MAX_PATH,L"%ls\\gotvr.ini",dir);
    cfg=display_v2::readSettings([&](const wchar_t *name,int fallback){return (int)GetPrivateProfileIntW(L"gotvr",name,fallback,ini);});
    if(!cfg.any())return;
    block=(GvSharedBlock *)MapViewOfFile(mapping,FILE_MAP_READ,0,0,sizeof(GvSharedBlock));
    if(!block||!gvDisplayReady(&block->display)) {
        logf("display overlays: the game DLL does not publish display data v%u -> off",GV_DISPLAY_VERSION);
        if(block)UnmapViewOfFile(block);
        block=nullptr;return;
    }
    logf("display overlays: blade %d, ranged %d (after %d ms, %d %%), sight %d (drop marks %d, size %d %%, %d %%)",(int)cfg.katana,
         (int)cfg.ranged,cfg.rangedDelayMs,cfg.rangedOpacity,(int)cfg.sight,(int)cfg.drop,cfg.sightSize,cfg.sightOpacity);
}

// ---- an image painted on the CPU, uploaded only when it changes (as xrgauge.h) ----
struct Painted {
    const char *name;u32 w,h;
    Chain chain{};ID3D12Resource *up[3]={};D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
    u32 *px=nullptr,idx=0;bool tried=false,swapRB=false,acquired=false,written=false,image=false;
    bool shown()const{return image&&chain.sc&&!chain.broken&&chain.everReleased;}
    display_v2::Canvas canvas(){return {px,(int)w,(int)h};}
    void drop() {
        for(auto &u:up)if(u){u->Release();u=nullptr;}
        killChain(chain);free(px);px=nullptr;image=false;
    }
    void init() {
        tried=true;bool good=makeOverlayChain(chain,w,h)&&chain.n&&chain.img[0];
        if(good) {
            swapRB=typeless(chain.fmt)!=DXGI_FORMAT_B8G8R8A8_TYPELESS;
            D3D12_RESOURCE_DESC td=chain.img[0]->GetDesc();u32 rows=0;u64 row=0,size=0;
            dev->GetCopyableFootprints(&td,0,1,0,&fp,&rows,&row,&size);
            D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_UPLOAD;
            D3D12_RESOURCE_DESC bd{};bd.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;bd.Width=size;bd.Height=1;bd.DepthOrArraySize=1;
            bd.MipLevels=1;bd.SampleDesc.Count=1;bd.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            for(auto &u:up)good=good&&SUCCEEDED(dev->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&bd,
                D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&u)));
        }
        if(good)px=(u32 *)calloc((size_t)w*h,4);
        if(!px){logf("display overlays: no image for the %s -> not shown",name);drop();}
    }
    bool start() {
        written=false;
        return acquired=px&&chain.sc&&acquire(chain,idx);
    }
    void record(ID3D12GraphicsCommandList *c) {
        if(!acquired)return;
        void *to=nullptr;D3D12_RANGE none{0,0};if(FAILED(up[ring]->Map(0,&none,&to))||!to)return;
        for(u32 y=0;y<h;++y) {
            u32 *row=(u32 *)((uint8_t *)to+fp.Offset+(u64)y*fp.Footprint.RowPitch);const u32 *from=px+(size_t)y*w;
            if(!swapRB)memcpy(row,from,(size_t)w*4);
            else for(u32 x=0;x<w;++x){const u32 p=from[x];row[x]=(p&0xff00ff00u)|((p>>16)&255u)|((p&255u)<<16);}
        }
        up[ring]->Unmap(0,nullptr);
        auto br=barrier(chain.img[idx],D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_DEST);c->ResourceBarrier(1,&br);
        D3D12_TEXTURE_COPY_LOCATION dst{chain.img[idx],D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}},src{up[ring],D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,{}};
        src.PlacedFootprint=fp;c->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
        br=barrier(chain.img[idx],D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_RENDER_TARGET);c->ResourceBarrier(1,&br);
        written=true;
    }
    // A released image without its picture must not be shown: it is painted again first.
    void finish(bool queued) {
        if(!acquired)return;
        acquired=false;image=release(chain)&&written&&queued;
    }
};
static Painted bladeImage{"blade",display_v2::kBladeW,display_v2::kBladeH},sightImage{"sight",display_v2::kSightW,display_v2::kSightH};
static display_v2::BladeView bladeShown;static u64 bladeSeen=0;
static display_v2::SightView sightShown,sightNext;static bool sightWanted=false;

// ---- the ammo panel: the game's own art out of its HUD image, at our opacity ----
static const u32 kAmmoPx=512;
static const char kAmmoShader[]=
    "Texture2D<float4> T : register(t0); SamplerState L : register(s0);\n"
    "cbuffer C : register(b0) { float4 area; float2 inset; float level; float opacity; float hurt; float premul; };\n"
    "struct V { float4 p : SV_Position; float2 t : TEXCOORD0; };\n"
    "V vs(uint id : SV_VertexID) { float2 p = float2((id << 1) & 2, id & 2); V o;\n"
    "  o.p = float4(p * float2(2, -2) + float2(-1, 1), 0, 1); o.t = p; return o; }\n"
    "float3 lin(float3 c) { return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4); }\n"
    "float4 ps(V v) : SV_Target {\n"
    "  float4 c = T.SampleLevel(L, clamp(area.xy + v.t * area.zw, area.xy + inset, area.xy + area.zw - inset), 0);\n"
    "  c.rgb = max(c.rgb, 0); float k = max(c.r, max(c.g, c.b));\n"
    // The same two keys as xrkey.h: the hit overlay's dark and red, and opaque black.
    "  if (hurt > 0 && (k < 0.12 || (k < 0.8 && c.r > 1.6 * max(c.g, c.b)))) c = 0;\n"
    "  if (level > 0 && c.a > 0.97 && k < level) c.a = k / level;\n"
    "  return float4(lin(c.rgb) * (premul > 0 ? opacity : 1.0), c.a * opacity); }\n";
static Chain ammoSc;static ID3D12RootSignature *ammoRs=nullptr;static ID3D12PipelineState *ammoPso=nullptr;static ID3D12DescriptorHeap *ammoHeap=nullptr;
static u32 ammoHeapSerial=UINT32_MAX;   // the uiTexSerial whose images ammoHeap's views name
static u32 ammoIdx=0;static bool ammoTried=false,ammoAcquired=false,ammoDrawn=false,ammoImage=false;
struct AmmoSource{u32 tex=0;u64 fence=0;int32_t px[4]{};float ratio=1;int w=0,h=0;bool premul=true;};
static AmmoSource ammoNext,ammoShown;static u64 ammoAt=0;static bool ammoWanted=false;static display_v2::Dwell ammoDwell;

static void dropAmmo() {
    if(ammoPso){ammoPso->Release();ammoPso=nullptr;}
    if(ammoRs){ammoRs->Release();ammoRs=nullptr;}
    if(ammoHeap){ammoHeap->Release();ammoHeap=nullptr;}
    killChain(ammoSc);ammoImage=false;ammoHeapSerial=UINT32_MAX;
}
static bool buildAmmo() {
    if(!makeOverlayChain(ammoSc,kAmmoPx,kAmmoPx))return false;
    HMODULE dc=LoadLibraryW(L"d3dcompiler_47.dll");
    const auto compile=dc?(key::FnCompile)(void *)GetProcAddress(dc,"D3DCompile"):nullptr;
    ID3DBlob *vs=nullptr,*ps=nullptr,*err=nullptr,*sig=nullptr,*sigErr=nullptr;
    bool good=compile&&SUCCEEDED(compile(kAmmoShader,sizeof kAmmoShader-1,"ammo",nullptr,nullptr,"vs","vs_5_0",0,0,&vs,&err));
    good=good&&SUCCEEDED(compile(kAmmoShader,sizeof kAmmoShader-1,"ammo",nullptr,nullptr,"ps","ps_5_0",0,0,&ps,&err));
    if(!good)logf("display overlays: ammo panel shader: %s",err?(const char *)err->GetBufferPointer():"no compiler");
    if(good) {
        D3D12_DESCRIPTOR_RANGE range{};range.RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_SRV;range.NumDescriptors=1;
        D3D12_ROOT_PARAMETER rp[2]{};
        rp[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;rp[0].DescriptorTable={1,&range};rp[0].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        rp[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;rp[1].Constants.Num32BitValues=10;rp[1].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_STATIC_SAMPLER_DESC sampler{};sampler.Filter=D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT;
        sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D12_TEXTURE_ADDRESS_MODE_CLAMP;sampler.ComparisonFunc=D3D12_COMPARISON_FUNC_NEVER;
        sampler.MaxLOD=D3D12_FLOAT32_MAX;sampler.ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_ROOT_SIGNATURE_DESC rd{};rd.NumParameters=2;rd.pParameters=rp;rd.NumStaticSamplers=1;rd.pStaticSamplers=&sampler;
        good=SUCCEEDED(D3D12SerializeRootSignature(&rd,D3D_ROOT_SIGNATURE_VERSION_1,&sig,&sigErr))&&
            SUCCEEDED(dev->CreateRootSignature(0,sig->GetBufferPointer(),sig->GetBufferSize(),IID_PPV_ARGS(&ammoRs)));
    }
    if(good) {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC pd{};pd.pRootSignature=ammoRs;
        pd.VS={vs->GetBufferPointer(),vs->GetBufferSize()};pd.PS={ps->GetBufferPointer(),ps->GetBufferSize()};
        pd.BlendState.RenderTarget[0].RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;pd.SampleMask=0xFFFFFFFFu;
        pd.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;pd.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;pd.RasterizerState.DepthClipEnable=TRUE;
        pd.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;pd.NumRenderTargets=1;pd.RTVFormats[0]=ammoSc.fmt;pd.SampleDesc.Count=1;
        D3D12_DESCRIPTOR_HEAP_DESC hd{};hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;hd.NumDescriptors=GV_UITEX;hd.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        good=SUCCEEDED(dev->CreateGraphicsPipelineState(&pd,IID_PPV_ARGS(&ammoPso)))&&SUCCEEDED(dev->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&ammoHeap)));
    }
    for(ID3DBlob *b:{vs,ps,err,sig,sigErr})if(b)b->Release();
    if(dc)FreeLibrary(dc);
    return good;
}
static DXGI_FORMAT ammoViewFormat(DXGI_FORMAT f) {   // as key::draw
    switch(f) {
    case DXGI_FORMAT_R8G8B8A8_TYPELESS:return DXGI_FORMAT_R8G8B8A8_UNORM;
    case DXGI_FORMAT_B8G8R8A8_TYPELESS:return DXGI_FORMAT_B8G8R8A8_UNORM;
    case DXGI_FORMAT_R10G10B10A2_TYPELESS:return DXGI_FORMAT_R10G10B10A2_UNORM;
    case DXGI_FORMAT_R16G16B16A16_TYPELESS:return DXGI_FORMAT_R16G16B16A16_FLOAT;
    default:return f;
    }
}
static void drawAmmo(ID3D12GraphicsCommandList *c,bool readable,bool hurt) {
    D3D12_CPU_DESCRIPTOR_HANDLE rtv=ammoSc.rtv->GetCPUDescriptorHandleForHeapStart();rtv.ptr+=(SIZE_T)ammoIdx*ammoSc.step;
    const float zero[4]={};c->ClearRenderTargetView(rtv,zero,0,nullptr);
    AmmoSource &a=ammoNext;ID3D12Resource *from=a.tex<GV_UITEX?uiTex[a.tex]:nullptr;
    if(!readable||!from)return;
    const u32 step=dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    // openUi and destroyChains release the images only after every list that read them has finished, so no list still
    // uses these views. The generation is no test of that: the same one can come back as other objects.
    if(ammoHeapSerial!=uiTexSerial) {
        const auto start=ammoHeap->GetCPUDescriptorHandleForHeapStart();
        for(u32 i=0;i<GV_UITEX;++i)if(uiTex[i]) {
            D3D12_SHADER_RESOURCE_VIEW_DESC sd{};sd.Format=ammoViewFormat(uiTex[i]->GetDesc().Format);sd.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;
            sd.Texture2D.MipLevels=1;sd.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            dev->CreateShaderResourceView(uiTex[i],&sd,{start.ptr+(SIZE_T)i*step});
        }
        ammoHeapSerial=uiTexSerial;
    }
    const auto size=from->GetDesc();const float iw=1.f/(float)size.Width,ih=1.f/(float)size.Height;const int32_t *r=a.px;
    if(!display_v2::rectInside(r,size.Width,size.Height))return;
    const float constants[10]={r[0]*iw,r[1]*ih,r[2]*iw,r[3]*ih,.5f*iw,.5f*ih,key::on?key::level:0.f,cfg.rangedOpacity*.01f,hurt?1.f:0.f,a.premul?1.f:0.f};
    c->SetGraphicsRootSignature(ammoRs);c->SetPipelineState(ammoPso);ID3D12DescriptorHeap *heaps[]={ammoHeap};c->SetDescriptorHeaps(1,heaps);
    auto view=ammoHeap->GetGPUDescriptorHandleForHeapStart();view.ptr+=(u64)a.tex*step;c->SetGraphicsRootDescriptorTable(0,view);
    c->SetGraphicsRoot32BitConstants(1,10,constants,0);c->OMSetRenderTargets(1,&rtv,FALSE,nullptr);
    const D3D12_VIEWPORT vp{0,0,(float)a.w,(float)a.h,0,1};const D3D12_RECT all{0,0,a.w,a.h};c->RSSetViewports(1,&vp);c->RSSetScissorRects(1,&all);
    c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);c->DrawInstanced(3,1,0,0);
    ammoDrawn=true;
}

// ---- one frame: begin, record, finish (after the command list is queued), compose ----
static display_v2::BladeView bladeNow(u64 now) {
    display_v2::BladeView v;float hp=0,hpMax=0,res=0,resMax=0;u32 known=0;
    if(!gvRead(&S->vitSeq,[&]{hp=S->vitHp;hpMax=S->vitHpMax;res=S->vitRes;resMax=S->vitResMax;known=S->vitOk;}))return bladeShown;
    display_v2::setVitals(v,known!=0,hp,hpMax,res,resMax,wrist::gcfg.low);
    GvDisplayStatus s={};GvDisplayStatus &from=block->display.status;
    if(!gvRead(&from.seq,[&]{memcpy((void *)&s,(const void *)&from,sizeof s);}))return bladeShown;
    // The game may have written after this frame took its time: a small negative age is fresh.
    if(s.stampMs&&(int32_t)((u32)now-s.stampMs)<1000) {
        v.stance=s.stance>=0&&s.stance<=4?s.stance:-1;
        for(int i=0;i<2;++i)v.item[i]=display_v2::itemView(s.item[i].kind,s.item[i].count,s.item[i].capacity);
    }
    return v;
}
// Called with the command list open, once the frame knows whether it reads the game's HUD image. uiRead: it does, and holds
// that image for this list (in AFW the pieces the ammo panel needs are themselves a reason to read it, afw_hud::hiddenRegion).
// False = the ammo image is not acquired at all, so its last picture stays.
static void begin(u64 now,bool ready,bool uiRead,u32 uiTexture,u64 uiFence,const GvShared::Wui *pieces,u32 count) {
    if(!block||!ready)return;
    // One piece of set-up a frame, early in the session instead of at the first draw of a weapon.
    if(cfg.katana&&!bladeImage.tried){bladeImage.init();return;}
    if(cfg.sight&&!sightImage.tried){sightImage.init();return;}
    if(cfg.ranged&&!ammoTried) {
        ammoTried=true;
        if(!buildAmmo()){logf("display overlays: no image for the ammo panel -> not shown");dropAmmo();}
        return;
    }
    if(cfg.katana&&bladeSeen&&now-bladeSeen<1000) {
        const auto view=bladeNow(now);
        if(!(bladeImage.image&&view==bladeShown)&&bladeImage.start()){bladeShown=view;auto canvas=bladeImage.canvas();display_v2::paintBlade(canvas,view);}
    }
    if(sightWanted&&!(sightImage.image&&sightNext==sightShown)&&sightImage.start()) {
        sightShown=sightNext;auto canvas=sightImage.canvas();display_v2::paintSight(canvas,sightShown,cfg.sightOpacity);
    }
    int icon=-1,panel=-1;
    if(ammoWanted&&ammoPso&&ammoHeap&&uiRead&&!(ammoImage&&ammoShown.fence==uiFence)&&display_v2::ammoPanel(pieces,count,icon,panel)) {
        const auto &p=pieces[panel];AmmoSource a;
        a.tex=uiTexture;a.fence=uiFence;memcpy(a.px,p.px,sizeof a.px);a.ratio=p.size[1]/p.size[0];a.premul=S->uiPremul!=0;
        a.w=a.ratio>1?(int)(kAmmoPx/a.ratio):(int)kAmmoPx;a.h=a.ratio>1?(int)kAmmoPx:(int)(kAmmoPx*a.ratio);
        // Acquiring replaces the picture on show, so only for one that can really be drawn.
        ID3D12Resource *from=uiTexture<GV_UITEX?uiTex[uiTexture]:nullptr;const auto size=from?from->GetDesc():D3D12_RESOURCE_DESC{};
        ammoDrawn=false;ammoAcquired=from&&display_v2::rectInside(a.px,size.Width,size.Height)&&acquire(ammoSc,ammoIdx);
        if(ammoAcquired)ammoNext=a;
    }
}
static void record(ID3D12GraphicsCommandList *c,bool uiReadable,bool hurt) {
    if(!block)return;
    bladeImage.record(c);sightImage.record(c);
    if(ammoAcquired)drawAmmo(c,uiReadable,hurt);
}
static void finish(bool queued,u64 now) {
    if(!block)return;
    bladeImage.finish(queued);sightImage.finish(queued);
    if(ammoAcquired) {
        ammoAcquired=false;ammoImage=release(ammoSc)&&ammoDrawn&&queued;
        if(ammoImage){ammoShown=ammoNext;ammoAt=now;}
    }
}

struct Submit {
    bool allowed=false;                  // tracked first-person gameplay with a scene layer
    bool uiPicked=false;u32 uiFlags=0;u64 uiFence=0;
    const Shown *eyes=nullptr;int native=-1;   // AFW: the eye the game rendered; the other is warped from it
    const GvShared::Wui *pieces=nullptr;u32 count=0;   // the world UI shown this submit, already in this space
    XrSpace space=XR_NULL_HANDLE;XrPosef head{};u64 now=0;
};
static const GvDisplayImage *recordOf(const Shown &s,int eye) {
    static GvDisplayImage found[2];
    if(!s.valid||!s.fence||(s.flags&(GV_SLOT_FLAT|GV_SLOT_THEATER)))return nullptr;
    GvDisplayImage &f=found[eye];
    if(f.fence!=s.fence||f.generation!=(u32)texGen) {
        f.fence=0;
        for(auto &r:block->display.image) {
            GvDisplayImage v={};
            if(r.fence!=s.fence||!gvRead(&r.seq,[&]{memcpy((void *)&v,(const void *)&r,sizeof v);})||
               v.fence!=s.fence||v.generation!=(u32)texGen)continue;
            memcpy((void *)&f,(const void *)&v,sizeof f);break;
        }
    }
    return f.fence==s.fence&&f.epoch==s.epoch&&f.localOrigin==s.localOrigin?&f:nullptr;
}
// The records are in the space of the image's raw pose. The scene is shown at imgPose.
static bool inScene(const Shown &s,const float point[3],float out[3]) {
    return world_ui_frame::handPoint(point,r3m::P(s.raw),r3m::P(s.imgPose),out);
}
static XrCompositionLayerQuad layerOf(const display_v2::Quad &q,const Chain &chain,int w,int h,XrSpace space,XrEyeVisibility eyes) {
    XrCompositionLayerQuad out{XR_TYPE_COMPOSITION_LAYER_QUAD};
    out.layerFlags=XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;out.space=space;out.eyeVisibility=eyes;
    out.subImage.swapchain=chain.sc;out.subImage.imageRect={{0,0},{w,h}};
    out.pose.orientation={q.q[0],q.q[1],q.q[2],q.q[3]};out.pose.position={q.center[0],q.center[1],q.center[2]};
    out.size={q.width,q.height};return out;
}
// at: the first layer above the scene. Call once every other layer of the frame is in place.
template<unsigned N> static void compose(const XrCompositionLayerBaseHeader *(&layers)[N],u32 &count,u32 at,const Submit &in) {
    if(!block)return;
    static u64 last=0,hudAt=0;
    const float seconds=last&&in.now>last?(in.now-last<100?(float)(in.now-last):100.f)*.001f:0.f;last=in.now;
    // Follow the game's own HUD: hidden, cinematic, letterboxed and activity images show none of this.
    // A submit without any HUD image keeps the last answer for a moment.
    const u32 without=GV_UI_FULL|GV_UI_INTACT|GV_UI_ACTIVITY|GV_UI_AFW_PAUSE;
    if(in.uiPicked)hudAt=(in.uiFlags&(GV_UI_HEAD|GV_UI_WORLD))&&!(in.uiFlags&without)?in.now:0;
    if(!in.allowed||!in.eyes||!hudAt||in.now-hudAt>150){ammoDwell.clear();ammoWanted=sightWanted=false;return;}

    static XrCompositionLayerQuad quads[4];u32 used=0,room=display_v2::spareLayers(count,g_maxLayers,N);
    const auto add=[&](const XrCompositionLayerQuad &q) {
        if(!room||used>=4)return;
        quads[used]=q;
        if(world_spark_event::placeBelowOverlays(layers,count,g_maxLayers,at,reinterpret_cast<const XrCompositionLayerBaseHeader *>(&quads[used]))){++at;++used;--room;}
    };
    const auto &p=in.head.position;const auto &o=in.head.orientation;
    const float eye[3]={p.x,p.y,p.z},turn[4]={o.x,o.y,o.z,o.w};
    const bool one=in.native>=0;const int first=one?in.native:0,second=one?in.native:1;
    const Shown &a=in.eyes[first],&b=in.eyes[second];
    const GvDisplayImage *ra=recordOf(a,first),*rb=one?ra:recordOf(b,second);

    if(cfg.katana&&ra&&rb&&(ra->mask&rb->mask&GV_DISPLAY_BLADE)) {
        float guard[2][3],tip[2][3];
        if(inScene(a,ra->guard,guard[0])&&inScene(a,ra->tip,tip[0])&&inScene(b,rb->guard,guard[1])&&inScene(b,rb->tip,tip[1])) {
            bladeSeen=in.now;
            static int side=1;const float ex[3]={1,0,0};float right[3];display_v2::rotate(turn,ex,right);
            side=display_v2::bladeSide(guard[0],tip[0],right,side);
            const float aspect=(float)display_v2::kBladeW/display_v2::kBladeH;
            const auto qa=display_v2::bladeQuad(guard[0],tip[0],eye,aspect,side),qb=display_v2::bladeQuad(guard[1],tip[1],eye,aspect,side);
            // Alternate-eye images show the blade at two moments: each eye gets the panel on its own.
            const bool same=one||display_v2::sameBlade(guard[0],tip[0],guard[1],tip[1]);
            if(bladeImage.shown()&&!bladeShown.empty()&&qa.ok&&qb.ok&&room>=(same?1u:2u)) {
                add(layerOf(qa,bladeImage.chain,(int)bladeImage.w,(int)bladeImage.h,in.space,same?XR_EYE_VISIBILITY_BOTH:XR_EYE_VISIBILITY_LEFT));
                if(!same)add(layerOf(qb,bladeImage.chain,(int)bladeImage.w,(int)bladeImage.h,in.space,XR_EYE_VISIBILITY_RIGHT));
            }
        }
    }
    // The bow: the newer of the two images. One picture for both eyes, so it cannot double.
    const bool later=!one&&rb&&(!ra||(int32_t)(rb->frame-ra->frame)>0);
    const GvDisplayImage *bow=later?rb:ra;const Shown &scene=later?b:a;
    const bool held=bow&&(bow->mask&GV_DISPLAY_BOW),drawn=held&&(bow->mask&GV_DISPLAY_DRAWN);
    ammoWanted=false;
    if(cfg.ranged) {
        int icon=-1,panel=-1;const bool have=held&&!drawn&&in.pieces&&display_v2::ammoPanel(in.pieces,in.count,icon,panel);
        const bool looking=have&&display_v2::lookingAt(eye,turn,in.pieces[icon].pos,ammoDwell.shown?22.f:15.f,1.5f);
        if(!held||drawn)ammoDwell.clear();   // nothing beside the bow while aiming
        else ammoWanted=ammoDwell.step(looking,seconds,(float)cfg.rangedDelayMs*.001f)||looking;
        if(have&&ammoDwell.shown&&ammoImage&&!ammoSc.broken&&(ammoShown.fence==in.uiFence||in.now-ammoAt<250)) {
            const auto q=display_v2::ammoQuad(in.pieces[icon].pos,in.pieces[icon].size[1],ammoShown.ratio,eye);
            if(q.ok) {
                auto l=layerOf(q,ammoSc,ammoShown.w,ammoShown.h,in.space,XR_EYE_VISIBILITY_BOTH);
                if(!ammoShown.premul)l.layerFlags|=XR_COMPOSITION_LAYER_UNPREMULTIPLIED_ALPHA_BIT;
                add(l);
            }
        }
    }
    sightWanted=false;
    if(cfg.sight&&held) {
        float ahead[3],hand[3],to[3];for(int i=0;i<3;++i)ahead[i]=bow->bowHand[i]+bow->bowDirection[i];
        if(inScene(scene,bow->bowHand,hand)&&inScene(scene,ahead,to)) {
            for(int i=0;i<3;++i)to[i]-=hand[i];
            const auto s=display_v2::aimSight(hand,to,eye,bow->bowZeroM,bow->bowPower,cfg.drop&&drawn&&!(bow->mask&GV_DISPLAY_TUBE),bow->arrowZeroM);
            if(s.ok) {
                sightNext=display_v2::sightView(s,cfg.sightSize);sightWanted=true;
                if(sightImage.shown())add(layerOf(display_v2::sightQuad(s),sightImage.chain,(int)sightImage.w,(int)sightImage.h,in.space,XR_EYE_VISIBILITY_BOTH));
            }
        }
    }
}
static void stop() {   // after the last submitted list has finished
    if(!block)return;
    bladeImage.drop();sightImage.drop();dropAmmo();
    UnmapViewOfFile(block);block=nullptr;
}
}

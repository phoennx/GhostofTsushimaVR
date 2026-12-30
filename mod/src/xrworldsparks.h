// Stereo-only world overlay. Adapted spark stroke rasterization:
// endynamoo/tsushimavr @9ddd89e7c23edc17d029be7d778239dab74da671,
// src/render/Sparks.cpp; full MIT notice retained in world_sparks_math.h.
#pragma once
#include "world_sparks_math.h"
#include "world_sparks_view.h"
#include "combat_blood.h"
#include "world_sparks_shader_cache.inc"
namespace world_sparks_host {
static Chain chains[2];
static Shown mappings[2];
static ID3D12RootSignature *root=nullptr;
static ID3D12PipelineState *pipeline=nullptr;
static ID3D12DescriptorHeap *heap=nullptr;
static bool tried=false,ready=false;
static DXGI_FORMAT projectionFormat=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
// OBS Mirror reads each projection as a complete scene. In a session
// with that layer, blend into the acquired eyes, never a second projection.
static bool directMode=false;
struct DirectEyes {
    D3D12_CPU_DESCRIPTOR_HANDLE rt[2]{};
    D3D12_RECT rect[2]{};
    DXGI_FORMAT format=DXGI_FORMAT_UNKNOWN;
    bool valid() const {
        if(format==DXGI_FORMAT_UNKNOWN || format!=projectionFormat)return false;
        for(int e=0;e<2;++e){
            const auto &r=rect[e];
            if(!rt[e].ptr||r.left<0||r.top<0||r.right<=r.left||r.bottom<=r.top)return false;
        }
        return true;
    }
};
static bool retryEyeCreation=false;
static u64 lastFailedWipe=0,retryAfterMs=0;
static constexpr u32 size=1024;
struct Depth {ID3D12Resource *image=nullptr;D3D12_RESOURCE_STATES state=D3D12_RESOURCE_STATE_COMMON;u32 w=0,h=0;float nearM=0;};
// Only for a missing native animation effect. Sample one already-leased
// game image at the wound. Both eyes share the exposure, including AFW's
// generated view. Never read the output, a compositor surface or a history.
struct SceneLight {
    ID3D12Resource* image=nullptr;
    DXGI_FORMAT format=DXGI_FORMAT_R8G8B8A8_UNORM;
    u32 w=0,h=0;
    float encoding=0; // 1 encoded SDR, 2 linear view, HDR10 paper white otherwise
    world_sparks::Camera camera{};

    bool bind(ID3D12Resource* source,const Shown& view,float paperWhite){
        *this={};
        if(!source || !view.valid || !view.ancOk || (view.flags&(GV_SLOT_FLAT|GV_SLOT_THEATER)))return false;
        const auto d=source->GetDesc();
        if(d.Dimension!=D3D12_RESOURCE_DIMENSION_TEXTURE2D || d.DepthOrArraySize!=1 ||
           d.SampleDesc.Count!=1 || !d.MipLevels || (d.Flags&D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE) ||
           d.Width<32 || d.Height<32 || d.Width>16384 || d.Height>16384)return false;
        format=d.Format;
        switch(d.Format){
            case DXGI_FORMAT_B8G8R8A8_TYPELESS:format=DXGI_FORMAT_B8G8R8A8_UNORM;encoding=1;break;
            case DXGI_FORMAT_R8G8B8A8_TYPELESS:format=DXGI_FORMAT_R8G8B8A8_UNORM;encoding=1;break;
            case DXGI_FORMAT_B8G8R8A8_UNORM:case DXGI_FORMAT_R8G8B8A8_UNORM:encoding=1;break;
            case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
            case DXGI_FORMAT_R16G16B16A16_FLOAT:encoding=2;break;
            case DXGI_FORMAT_R10G10B10A2_TYPELESS:case DXGI_FORMAT_R10G10B10A2_UNORM:
                if(!(paperWhite>=40.f && paperWhite<=1000.f))return false;
                format=DXGI_FORMAT_R10G10B10A2_UNORM;encoding=paperWhite;break;
            default:return false;
        }
        w=u32(d.Width);h=d.Height;image=source;
        // This texture precedes any late warp. Its world anchor is at raw.
        memcpy(camera.origin,view.ancO,12);memcpy(camera.basis,view.ancL,36);
        memcpy(camera.q,view.raw.q,16);memcpy(camera.p,view.raw.p,12);
        memcpy(camera.fov,view.imgFov,16);
        return true;
    }
    bool project(const world_sparks::Burst& event,float units,float (&probe)[4])const{
        if(!image)return false;
        auto c=camera;c.units=units;
        float x,y,scale;
        if(!world_sparks::ToImage(event.at,c,0,&x,&y,&scale))return false;
        const float aspect=(tanf(c.fov[1])-tanf(c.fov[0]))/(tanf(c.fov[2])-tanf(c.fov[3]));
        const float u=(.5f+.5f*x/aspect)*w,v=(.5f-.5f*y)*h;
        // A five-centimetre cross. Skip off-image probes instead of treating
        // a missing sample as darkness or wrapping onto the opposite edge.
        const float r=fminf(.04f*h,fmaxf(2.f,.025f*h*scale));
        if(!(u>=r+1 && v>=r+1 && u+r+1<w && v+r+1<h))return false;
        probe[0]=u;probe[1]=v;probe[2]=r;probe[3]=encoding;
        return true;
    }
};
struct CombatReceipt { u64 id=0;u32 draws[2]{};bool cut=false,sceneSample=false; };
struct Frame {CombatReceipt shield{},blood[GV_COMBAT_BLOOD]{};bool acquired[2]{},recorded=false,inScene=false;u32 index[2]{},dropDraws[2]{};u64 wipeId=0;XrCompositionLayerProjectionView views[2]{};};
struct Constants {float streak[4][4]{},look[4][2]{},flash[4]{},info[4]{},box[4]{},depth[4]{},tailDepth[4]{},occlusion[4]{};};
static_assert(sizeof(Constants)==48*4);

static void stop(){
    for(auto &s:chains)killChain(s);
    if(pipeline){pipeline->Release();pipeline=nullptr;}if(root){root->Release();root=nullptr;}
    if(heap){heap->Release();heap=nullptr;}ready=false;
}
static bool init(u64 wipeId=0,u64 now=0){
    if(ready)return true;
    if(tried && (!retryEyeCreation || !wipeId || wipeId==lastFailedWipe || now<retryAfterMs))return false;
    tried=true;
    retryEyeCreation=false;
    ID3DBlob *sig=nullptr;
    bool good=true;
    D3D12_DESCRIPTOR_RANGE range{};range.RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_SRV;range.NumDescriptors=2;
    D3D12_ROOT_PARAMETER parameters[2]{};parameters[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;parameters[0].Constants.Num32BitValues=48;
    parameters[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;parameters[1].DescriptorTable={1,&range};parameters[1].ShaderVisibility=D3D12_SHADER_VISIBILITY_ALL;
    D3D12_ROOT_SIGNATURE_DESC desc{};desc.NumParameters=2;desc.pParameters=parameters;
    if(good)good=SUCCEEDED(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&sig,nullptr))&&
       SUCCEEDED(dev->CreateRootSignature(0,sig->GetBufferPointer(),sig->GetBufferSize(),IID_PPV_ARGS(&root)));
    if(good && !directMode){
        auto makePair=[](DXGI_FORMAT format){
            return makeChain(chains[0],size,size,format) && makeChain(chains[1],size,size,format) &&
                   chains[0].fmt==chains[1].fmt;
        };
        good=makePair(projectionFormat);
        // A runtime may accept BGRA at the eye resolution but reject the
        // smaller effect surface. Keep the original RGBA path as a fallback.
        if(!good && projectionFormat==DXGI_FORMAT_B8G8R8A8_UNORM_SRGB){
            for(auto &s:chains)killChain(s);
            good=makePair(DXGI_FORMAT_R8G8B8A8_UNORM_SRGB);
        }
        // A runtime can refuse an eye at startup. Release the partial pair and
        // retry on a distinct visible impact or wipe, never each frame.
        retryEyeCreation=!good;
    }
    if(good){
        D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};p.pRootSignature=root;p.VS={worldSparksVS,sizeof(worldSparksVS)};p.PS={worldSparksPS,sizeof(worldSparksPS)};
        auto &b=p.BlendState.RenderTarget[0];b.BlendEnable=TRUE;b.SrcBlend=D3D12_BLEND_ONE;b.DestBlend=D3D12_BLEND_INV_SRC_ALPHA;b.BlendOp=D3D12_BLEND_OP_ADD;
        b.SrcBlendAlpha=D3D12_BLEND_ONE;b.DestBlendAlpha=D3D12_BLEND_INV_SRC_ALPHA;b.BlendOpAlpha=D3D12_BLEND_OP_ADD;b.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        p.SampleMask=UINT_MAX;p.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;p.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;p.RasterizerState.DepthClipEnable=TRUE;
        p.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;p.NumRenderTargets=1;p.RTVFormats[0]=directMode?projectionFormat:chains[0].fmt;p.SampleDesc.Count=1;
        good=SUCCEEDED(dev->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&pipeline)));
    }
    if(good){D3D12_DESCRIPTOR_HEAP_DESC h{};h.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;h.NumDescriptors=12;h.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        good=SUCCEEDED(dev->CreateDescriptorHeap(&h,IID_PPV_ARGS(&heap)));}
    if(sig)sig->Release();
    if(!good){
        lastFailedWipe=wipeId;
        retryAfterMs=wipeId ? now+5000 : 0;
        stop();logf("world sparks: unavailable; eye allocation retry %d",int(retryEyeCreation));return false;
    }
    ready=true;return true;
}
static Frame record(ID3D12GraphicsCommandList *cmd,const Shown (&shown)[2],const Depth (&depths)[2],
                    bool eligible,u32 epoch,u32 origin,u64 now,int slot,const DirectEyes *direct=nullptr,const SceneLight *light=nullptr){
    Frame out{};
    if(directMode!=(direct!=nullptr)||(direct&&!direct->valid()))return out;
    const bool pending=gvCombatBloodPending(S,now);
    if(slot<0||slot>2||(!S->worldSparkSeq&&!S->wipeDropletSeq&&!pending))return out;
    // Read all active cuts once before either eye. A newer wound arriving
    // between eye draws must not change their event set or particle age.
    world_spark_event::Event battle[GV_COMBAT_BLOOD]{};
    const bool combatLive=pending && gvRead(&S->combatBloodSeq,[&]{
        memcpy(battle,S->combatBlood,sizeof battle);
    });
    world_spark_event::Eye eyes[2]{};
    for(int e=0;e<2;++e)eyes[e]={shown[e].valid,shown[e].ancOk!=0,shown[e].epoch,shown[e].localOrigin,
                                (shown[e].flags&(GV_SLOT_FLAT|GV_SLOT_THEATER))!=0};
    constexpr int effectCount=2+GV_COMBAT_BLOOD;
    struct Effect {
        bool active=false;
        combat_blood::Depth depths[2]{};
        float probe[4]{};
        float age=0;
        world_sparks::Burst burst{};
        world_sparks::Shown images[2]{};
        world_sparks::Camera cameras[2]{};
    } effects[effectCount];
    bool any=false,sampleScene=false;
    u64 retryId=0;
    for(int kind=0;kind<effectCount;++kind){
        const bool combat=kind>=2,drops=kind!=0;
        world_spark_event::Event event{};
        if(combat){
            if(!combatLive)break;
            event=battle[kind-2];
            if(!event.id || !event.issuedMs || now<event.issuedMs ||
               now-event.issuedMs>=world_spark_event::bloodDurationMs)continue;
            auto &receipt=out.blood[kind-2];
            receipt.id=event.id;receipt.cut=event.power>.9f;
        }else{
            auto &seq=drops?S->wipeDropletSeq:S->worldSparkSeq;
            if(!seq||!gvRead(&seq,[&]{event=drops?S->wipeDroplet:S->worldSpark;})||!event.id)continue;
            if(event.issuedMs && now>=event.issuedMs && now-event.issuedMs<260){
                if(drops)out.wipeId=event.id;
                else if(event.id&(1ull<<63))out.shield.id=event.id;
            }
        }
        if(!world_spark_event::pair(event,now,epoch,origin,eligible,eyes,
                                    combat?world_spark_event::bloodDurationMs:260u))continue;
        auto &effect=effects[kind];
        auto &burst=effect.burst;
        memcpy(burst.at,event.point,12);memcpy(burst.away,event.normal,12);
        burst.power=event.power;burst.seed=(u32)event.id;
        effect.age=float(now-event.issuedMs)*.001f;
        for(int e=0;e<2;++e){
            auto &camera=effect.cameras[e];const auto &s=shown[e];
            memcpy(camera.origin,s.ancO,12);memcpy(camera.basis,s.ancL,36);memcpy(camera.q,s.pose.q,16);memcpy(camera.p,s.pose.p,12);memcpy(camera.fov,s.fov,16);camera.units=event.units;
            if(!world_sparks::InCaptureAnchor(camera,s.raw.q,s.raw.p,s.imgPose.q,s.imgPose.p))return out;
            const float th=(tanf(s.fov[1])-tanf(s.fov[0]))*.5f,tv=(tanf(s.fov[2])-tanf(s.fov[3]))*.5f;
            if(combat)combat_blood::project(burst,effect.age,camera,th,tv,effect.images[e],effect.depths[e]);
            else if(drops)world_sparks::ProjectDrops(burst,effect.age,camera,th,tv,&effect.images[e]);
            else world_sparks::Project(burst,effect.age,camera,th,tv,&effect.images[e]);
        }
        effect.active=effect.images[0].strength||effect.images[1].strength;
        if(drops && effect.active){
            float bounds[4];
            const int count=combat?combat_blood::count:world_sparks::kDrops;
            const float reach=combat?combat_blood::reach:world_sparks::kStreakReach;
            effect.active=world_sparks::Box(effect.images[0],0,count,false,bounds,reach)||
                          world_sparks::Box(effect.images[1],0,count,false,bounds,reach);
            // Keep retry identities separate from normal blade wipes.
            if(effect.active && !retryId)retryId=combat?(event.id|(1ull<<63)):event.id;
        }
        // Ordinary scenery stays ineligible. A shield-only fight may
        // have neither a wipe nor blood to recover a lost projection.
        if(!drops && out.shield.id && effect.active){
            float bounds[4];
            effect.active=world_sparks::Box(effect.images[0],0,world_sparks::kSparks,true,bounds) ||
                          world_sparks::Box(effect.images[1],0,world_sparks::kSparks,true,bounds);
            // Use a distinct retry identity even when both channels have
            // the same serial. Preserve the existing five-second backoff.
            if(effect.active)retryId=(event.id&~(1ull<<63))|(1ull<<62);
        }
        if(combat && effect.active && light && light->image!=depths[0].image &&
           light->image!=depths[1].image && light->project(burst,event.units,effect.probe)){
            sampleScene=out.blood[kind-2].sceneSample=true;
        }
        any|=effect.active;
    }
    if(!any||(!ready&&!init(retryId,now)))return out;
    if(!direct)for(int e=0;e<2;++e){if(chains[e].broken||!acquire(chains[e],out.index[e]))return out;out.acquired[e]=true;}
    D3D12_RESOURCE_BARRIER lb{};
    if(sampleScene){
        lb=barrier(light->image,D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        cmd->ResourceBarrier(1,&lb);
    }
    const u32 step=dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    for(int e=0;e<2;++e){
        auto &sc=chains[e];
        D3D12_CPU_DESCRIPTOR_HANDLE rt{};
        D3D12_RECT rect{0,0,LONG(size),LONG(size)};
        if(direct){
            rt=direct->rt[e];rect=direct->rect[e];
        }else{
            rt=sc.rtv->GetCPUDescriptorHandleForHeapStart();rt.ptr+=SIZE_T(out.index[e])*sc.step;
            const float clear[4]{};cmd->ClearRenderTargetView(rt,clear,0,nullptr);
        }
        cmd->OMSetRenderTargets(1,&rt,FALSE,nullptr);
        D3D12_VIEWPORT vp{float(rect.left),float(rect.top),float(rect.right-rect.left),float(rect.bottom-rect.top),0,1};
        cmd->RSSetViewports(1,&vp);cmd->RSSetScissorRects(1,&rect);
        const auto &z=depths[e];const bool depthOk=z.image&&z.w&&z.h&&z.nearM>0&&std::isfinite(z.nearM);
        D3D12_RESOURCE_BARRIER db{};if(depthOk){db=barrier(z.image,z.state,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);cmd->ResourceBarrier(1,&db);}
        D3D12_SHADER_RESOURCE_VIEW_DESC srv{};srv.Format=DXGI_FORMAT_R32_FLOAT;srv.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;srv.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;srv.Texture2D.MipLevels=1;
        const u32 n=(slot*2+e)*2;auto cpu=heap->GetCPUDescriptorHandleForHeapStart();cpu.ptr+=SIZE_T(n)*step;dev->CreateShaderResourceView(depthOk?z.image:nullptr,&srv,cpu);
        cpu.ptr+=step;
        srv.Format=sampleScene?light->format:DXGI_FORMAT_R8G8B8A8_UNORM;
        dev->CreateShaderResourceView(sampleScene?light->image:nullptr,&srv,cpu);
        auto gpu=heap->GetGPUDescriptorHandleForHeapStart();gpu.ptr+=UINT64(n)*step;ID3D12DescriptorHeap *heaps[]={heap};cmd->SetDescriptorHeaps(1,heaps);
        cmd->SetGraphicsRootSignature(root);cmd->SetPipelineState(pipeline);cmd->SetGraphicsRootDescriptorTable(1,gpu);cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        for(int kind=0;kind<effectCount;++kind){
            const auto &effect=effects[kind];if(!effect.active)continue;
            const bool combat=kind>=2,drops=kind!=0;
            const int count=combat?combat_blood::count:drops?world_sparks::kDrops:world_sparks::kSparks;
            const auto &image=effect.images[e];const auto &camera=effect.cameras[e];
            const auto &burst=effect.burst;
            const float age=effect.age,tailAge=fmaxf(0,age-(drops?world_sparks::kDropTail:world_sparks::kStreak));
            for(int first=0;first<count;first+=4){
                Constants c{};memcpy(c.streak,image.streak+first,sizeof(c.streak));memcpy(c.look,image.look+first,sizeof(c.look));
                if(!first&&!drops)memcpy(c.flash,image.flash,16);
                c.info[0]=image.aspect;c.info[1]=world_sparks::kThinnest;c.info[3]=combat?2.f:drops?1.f:0.f;
                if(combat){
                    memcpy(c.flash,effect.probe,sizeof c.flash);
                memcpy(c.depth,effect.depths[e].head+first,sizeof c.depth);
                    memcpy(c.tailDepth,effect.depths[e].tail+first,sizeof c.tailDepth);
                }else{
                    float unusedX,unusedY,scale;
                    world_sparks::ToImage(burst.at,camera,0,&unusedX,&unusedY,&scale,&c.info[2]);
                    for(int k=0;k<4;++k){
                        float head[3],tail[3];
                        if(drops){world_sparks::PlaceDrop(burst,first+k,age,head);world_sparks::PlaceDrop(burst,first+k,tailAge,tail);}
                        else {world_sparks::Place(burst,first+k,age,head);world_sparks::Place(burst,first+k,tailAge,tail);}
                        world_sparks::ToImage(head,camera,0,&unusedX,&unusedY,&scale,&c.depth[k]);
                        world_sparks::ToImage(tail,camera,0,&unusedX,&unusedY,&scale,&c.tailDepth[k]);
                    }
                }
                if(depthOk){c.occlusion[0]=z.nearM;c.occlusion[1]=float(z.w);c.occlusion[2]=float(z.h);}
                if(world_sparks::Box(image,first,4,!first&&!drops,c.box,
                                     combat?combat_blood::reach:world_sparks::kStreakReach)){
                    cmd->SetGraphicsRoot32BitConstants(0,48,&c,0);cmd->DrawInstanced(4,1,0,0);
                    if(combat)++out.blood[kind-2].draws[e];
                    else if(drops)++out.dropDraws[e];
                    else if(out.shield.id)++out.shield.draws[e];
                }
            }
        }
        if(depthOk){std::swap(db.Transition.StateBefore,db.Transition.StateAfter);cmd->ResourceBarrier(1,&db);}
        if(direct)continue;
        auto &view=out.views[e];view={XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};const auto &s=shown[e];
        view.pose.orientation={s.pose.q[0],s.pose.q[1],s.pose.q[2],s.pose.q[3]};view.pose.position={s.pose.p[0],s.pose.p[1],s.pose.p[2]};
        view.fov={s.fov[0],s.fov[1],s.fov[2],s.fov[3]};view.subImage.swapchain=sc.sc;view.subImage.imageRect={{0,0},{(int32_t)size,(int32_t)size}};
    }
    if(sampleScene){
        std::swap(lb.Transition.StateBefore,lb.Transition.StateAfter);
        cmd->ResourceBarrier(1,&lb);
    }
    if(direct){cmd->OMSetRenderTargets(0,nullptr,FALSE,nullptr);out.inScene=true;}
    out.recorded=true;return out;
}
static void release(Frame &f){
    // The auxiliary projection needs two current images. Always retire
    // both acquired eyes, including when the first release failed.
    for(int e=0;e<2;++e)if(f.acquired[e]){
        if(!::release(chains[e]))f.recorded=false;
        f.acquired[e]=false;
    }
}
} // namespace world_sparks_host

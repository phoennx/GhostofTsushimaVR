#pragma once
#include <windows.h>
#include <d3d12.h>
#include <wrl/client.h>
#include <cstring>
#include "spectator_view.h"
#include "spectator_bytecode.h"
namespace spectator {
using Microsoft::WRL::ComPtr;
inline bool srgb(DXGI_FORMAT f){return f==DXGI_FORMAT_R8G8B8A8_UNORM_SRGB||f==DXGI_FORMAT_B8G8R8A8_UNORM_SRGB||f==DXGI_FORMAT_B8G8R8X8_UNORM_SRGB;}
inline DXGI_FORMAT colorFormat(DXGI_FORMAT f){
    if(f==DXGI_FORMAT_R8G8B8A8_TYPELESS)return DXGI_FORMAT_R8G8B8A8_UNORM;
    if(f==DXGI_FORMAT_B8G8R8A8_TYPELESS)return DXGI_FORMAT_B8G8R8A8_UNORM;
    if(f==DXGI_FORMAT_R10G10B10A2_TYPELESS)return DXGI_FORMAT_R10G10B10A2_UNORM;
    if(f==DXGI_FORMAT_R16G16B16A16_TYPELESS)return DXGI_FORMAT_R16G16B16A16_FLOAT;
    return f;
}
inline void trans(ID3D12GraphicsCommandList* c,ID3D12Resource* r,D3D12_RESOURCE_STATES from,D3D12_RESOURCE_STATES to){
    if(!r||from==to)return;D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition={r,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,from,to};c->ResourceBarrier(1,&b);
}
// Both resources are independent and present at every call site.
inline void transPair(ID3D12GraphicsCommandList* c,ID3D12Resource* a,D3D12_RESOURCE_STATES a0,D3D12_RESOURCE_STATES a1,
                      ID3D12Resource* b,D3D12_RESOURCE_STATES b0,D3D12_RESOURCE_STATES b1){
    D3D12_RESOURCE_BARRIER barriers[2]{};
    barriers[0].Type=barriers[1].Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barriers[0].Transition={a,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,a0,a1};
    barriers[1].Transition={b,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,b0,b1};
    c->ResourceBarrier(2,barriers);
}
inline void forwardHud(ID3D12GraphicsCommandList* c,ID3D12Resource* atlas,ID3D12Resource* xrImage){
    transPair(c,atlas,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE,
                xrImage,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_DEST);
    D3D12_TEXTURE_COPY_LOCATION dst{xrImage,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}},src{atlas,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};
    c->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
    transPair(c,xrImage,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_RENDER_TARGET,
                atlas,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_COMMON);
}
inline void forwardWrist(ID3D12GraphicsCommandList* c,ID3D12Resource* art,const D3D12_TEXTURE_COPY_LOCATION& src,
                         const D3D12_TEXTURE_COPY_LOCATION& dst,const D3D12_BOX& box){
    trans(c,art,D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_COPY_DEST);
    D3D12_TEXTURE_COPY_LOCATION image{art,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};
    c->CopyTextureRegion(&image,0,0,0,&src,&box);trans(c,art,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_COPY_SOURCE);
    c->CopyTextureRegion(&dst,box.left,box.top,0,&image,nullptr);trans(c,art,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_COMMON);
}
struct Input {ID3D12Resource* tex=nullptr;D3D12_RESOURCE_STATES state=D3D12_RESOURCE_STATE_COMMON;};
struct EyeImage {Eye camera;Input color,depth;};
struct Pipeline{
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> scene,hud,capture;
    ComPtr<ID3D12DescriptorHeap> srvs,rtvs;
    ComPtr<ID3D12Resource> constants;
    unsigned char* mapped=nullptr;
    UINT stride=0,rtvStep=0;
    DXGI_FORMAT format=DXGI_FORMAT_UNKNOWN;
    static constexpr unsigned descriptorCount=7,bufferStride=768,screenSlots=3,slots=9;
    // Optional AFW desktop grade. Build off the XR thread against the
    // already published root signature, independent of later SDR requests.
    bool createAfwPq(ID3D12Device* d,ID3D12PipelineState** out)const{
        if(!root||!d||!out)return false;
        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature=root.Get();
        desc.VS={shader::sceneVS,sizeof shader::sceneVS};
        desc.PS={shader::afwScenePqPS,sizeof shader::afwScenePqPS};
        desc.SampleMask=UINT_MAX;desc.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;
        desc.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;desc.RasterizerState.DepthClipEnable=TRUE;
        desc.BlendState.RenderTarget[0].RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        desc.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;desc.NumRenderTargets=1;
        desc.RTVFormats[0]=DXGI_FORMAT_R10G10B10A2_UNORM;desc.SampleDesc.Count=1;
        return SUCCEEDED(d->CreateGraphicsPipelineState(&desc,IID_PPV_ARGS(out)));
    }
    bool prepare(ID3D12Device* d,DXGI_FORMAT fmt){
        if(hud&&format==fmt)return true;
        D3D12_DESCRIPTOR_RANGE rng[2]={{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,4,0,0,0},{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,1,4,0,0}};
        D3D12_ROOT_PARAMETER p[5]{};
        p[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;p[0].DescriptorTable={1,rng};
        p[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;p[1].DescriptorTable={1,rng+1};
        p[2].ParameterType=D3D12_ROOT_PARAMETER_TYPE_CBV;p[2].Descriptor.ShaderRegister=0;
        p[3].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;p[3].Constants={1,0,sizeof(QuadCB)/4};
        p[4].ParameterType=D3D12_ROOT_PARAMETER_TYPE_CBV;p[4].Descriptor.ShaderRegister=2;
        D3D12_STATIC_SAMPLER_DESC sm{};sm.Filter=D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        sm.AddressU=sm.AddressV=sm.AddressW=D3D12_TEXTURE_ADDRESS_MODE_CLAMP;sm.MaxLOD=D3D12_FLOAT32_MAX;sm.ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        if(!root){
            D3D12_ROOT_SIGNATURE_DESC desc{5,p,1,&sm,D3D12_ROOT_SIGNATURE_FLAG_NONE};ComPtr<ID3DBlob> b;
            if(FAILED(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&b,nullptr))||
               FAILED(d->CreateRootSignature(0,b->GetBufferPointer(),b->GetBufferSize(),IID_PPV_ARGS(&root))))return false;
            D3D12_DESCRIPTOR_HEAP_DESC hd{};hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;hd.NumDescriptors=slots*descriptorCount;hd.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
            if(FAILED(d->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&srvs))))return false;
            hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;hd.NumDescriptors=slots*2;hd.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
            if(FAILED(d->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&rtvs))))return false;
            stride=d->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);rtvStep=d->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
            D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_UPLOAD;
            D3D12_RESOURCE_DESC bd{};bd.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;bd.Width=slots*bufferStride;bd.Height=bd.DepthOrArraySize=bd.MipLevels=bd.SampleDesc.Count=1;bd.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            if(FAILED(d->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&bd,D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&constants)))||
               FAILED(constants->Map(0,nullptr,(void**)&mapped)))return false;
        }
        if(!srvs||!rtvs||!mapped)return false;
        D3D12_GRAPHICS_PIPELINE_STATE_DESC pd{};pd.pRootSignature=root.Get();pd.VS={shader::sceneVS,sizeof shader::sceneVS};pd.PS={shader::scenePS,sizeof shader::scenePS};
        pd.SampleMask=UINT_MAX;pd.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;pd.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;pd.RasterizerState.DepthClipEnable=TRUE;
        pd.BlendState.RenderTarget[0].RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;pd.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;pd.NumRenderTargets=1;pd.RTVFormats[0]=fmt;pd.SampleDesc.Count=1;
        ComPtr<ID3D12PipelineState> a,b;if(FAILED(d->CreateGraphicsPipelineState(&pd,IID_PPV_ARGS(&a))))return false;
        ComPtr<ID3D12PipelineState> eyeCopy;
        pd.PS={shader::capturePS,sizeof shader::capturePS};pd.NumRenderTargets=2;pd.RTVFormats[1]=DXGI_FORMAT_R32_FLOAT;
        if(FAILED(d->CreateGraphicsPipelineState(&pd,IID_PPV_ARGS(&eyeCopy))))return false;
        pd.NumRenderTargets=1;pd.RTVFormats[1]=DXGI_FORMAT_UNKNOWN;
        pd.VS={shader::quadVS,sizeof shader::quadVS};pd.PS={shader::quadPS,sizeof shader::quadPS};
        auto& alpha=pd.BlendState.RenderTarget[0];alpha.BlendEnable=TRUE;alpha.SrcBlend=alpha.SrcBlendAlpha=D3D12_BLEND_ONE;alpha.DestBlend=alpha.DestBlendAlpha=D3D12_BLEND_INV_SRC_ALPHA;alpha.BlendOp=alpha.BlendOpAlpha=D3D12_BLEND_OP_ADD;
        if(FAILED(d->CreateGraphicsPipelineState(&pd,IID_PPV_ARGS(&b))))return false;
        scene=a;hud=b;capture=eyeCopy;format=fmt;return true;
    }
    D3D12_CPU_DESCRIPTOR_HANDLE cpu(unsigned slot,unsigned i)const{auto h=srvs->GetCPUDescriptorHandleForHeapStart();h.ptr+=(slot*descriptorCount+i)*stride;return h;}
    D3D12_GPU_DESCRIPTOR_HANDLE gpu(unsigned slot,unsigned i)const{auto h=srvs->GetGPUDescriptorHandleForHeapStart();h.ptr+=(slot*descriptorCount+i)*stride;return h;}
    void set(ID3D12Device* d,unsigned slot,unsigned i,ID3D12Resource* r,DXGI_FORMAT format)const{
        D3D12_SHADER_RESOURCE_VIEW_DESC sd{};sd.Format=format;sd.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;sd.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;sd.Texture2D.MipLevels=1;d->CreateShaderResourceView(r,&sd,cpu(slot,i));
    }
    void begin(ID3D12Device* d,ID3D12GraphicsCommandList* c,unsigned slot,ID3D12Resource* target,const SceneCB& cb,const Cuts& cuts,const EyeImage* eyes,ID3D12Resource* const layers[3],ID3D12Resource* captureDepth=nullptr,ID3D12PipelineState* afwPq=nullptr){
        auto desc=target->GetDesc();auto size=bufferStride*slot;std::memcpy(mapped+size,&cb,sizeof cb);std::memcpy(mapped+size+256,&cuts,sizeof cuts);
        for(unsigned i=0;i<2;i++){
            auto color=eyes[i].color.tex;auto depth=eyes[i].depth.tex;
            set(d,slot,i,color,color?colorFormat(color->GetDesc().Format):DXGI_FORMAT_R8G8B8A8_UNORM);set(d,slot,i+2,depth,DXGI_FORMAT_R32_FLOAT);
        }
        for(unsigned i=0;i<3;++i)set(d,slot,4+i,layers[i],layers[i]?colorFormat(layers[i]->GetDesc().Format):DXGI_FORMAT_R8G8B8A8_UNORM);
        auto rt=rtvs->GetCPUDescriptorHandleForHeapStart();rt.ptr+=2*slot*rtvStep;d->CreateRenderTargetView(target,nullptr,rt);
        if(captureDepth){auto depthHandle=rt;depthHandle.ptr+=rtvStep;d->CreateRenderTargetView(captureDepth,nullptr,depthHandle);}
        const auto address=constants->GetGPUVirtualAddress()+size;ID3D12DescriptorHeap* heap=srvs.Get();c->SetDescriptorHeaps(1,&heap);
        c->SetGraphicsRootSignature(root.Get());c->SetGraphicsRootDescriptorTable(0,gpu(slot,0));c->SetGraphicsRootDescriptorTable(1,gpu(slot,4));
        c->SetGraphicsRootConstantBufferView(2,address);c->SetGraphicsRootConstantBufferView(4,address+256);
        c->OMSetRenderTargets(captureDepth?2:1,&rt,TRUE,nullptr);D3D12_VIEWPORT vp{0,0,float(desc.Width),float(desc.Height),0,1};D3D12_RECT sc{0,0,(LONG)desc.Width,(LONG)desc.Height};
        c->RSSetViewports(1,&vp);c->RSSetScissorRects(1,&sc);
        c->SetPipelineState(captureDepth?capture.Get():afwPq?afwPq:scene.Get());c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);c->DrawInstanced(3,1,0,0);
    }
    void layer(ID3D12GraphicsCommandList* c,unsigned slot,unsigned i,const QuadCB& q)const{
        c->SetPipelineState(hud.Get());c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);c->SetGraphicsRootDescriptorTable(1,gpu(slot,4+i));c->SetGraphicsRoot32BitConstants(3,sizeof q/4,&q,0);c->DrawInstanced(4,1,0,0);
    }
};
}

#pragma once
#include <windows.h>
#include <d3d12.h>
#include <cmath>
#include <wrl/client.h>
#include "spectator_bytecode.h"

// OpenXR treats an opaque quad as alpha=1. OBS Mirror beta.15 instead
// blends the raw swapchain alpha (dx11mirror.cpp, quad Blend). Make them
// agree on the displayed theatre image without changing its RGB. The
// recorder-only aspect correction below uses a separate, spare surface.
namespace theatre_capture {
inline bool needed(bool recorder, bool game, bool acquired, bool leftChain,
                   bool valid, bool theatre) {
    return recorder && game && acquired && leftChain && valid && theatre;
}
// The game can squeeze a 16:9 panel into a nearly square eye image. OBS
// Mirror ignores quad sizes for projections. Keep its texture extent stable
// across gameplay and menus, fitting the complete rectangle into that extent.
struct Fit { float x=0,y=0,w=0,h=0; };
inline Fit fit(UINT w,UINT h,float aspect) {
    if(!w || !h || !(aspect>0 && std::isfinite(aspect)))return {};
    const float width=std::fmin(float(w),h*aspect),height=std::fmin(float(h),w/aspect);
    return {(w-width)*.5f,(h-height)*.5f,width,height};
}
class Picture {
    Microsoft::WRL::ComPtr<ID3D12RootSignature> root;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> pso;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> heap;
    DXGI_FORMAT format=DXGI_FORMAT_UNKNOWN;
    UINT stride=0;
    static bool srgb(DXGI_FORMAT f) {
        return f==DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || f==DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    }
public:
    bool prepare(ID3D12Device *device,DXGI_FORMAT fmt) {
        if(!device || fmt==DXGI_FORMAT_UNKNOWN)return false;
        if(pso && format==fmt)return true;
        if(!root){
            D3D12_DESCRIPTOR_RANGE range{};range.NumDescriptors=1;range.BaseShaderRegister=5;
            range.RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
            D3D12_ROOT_PARAMETER param[2]{};
            param[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
            param[0].Constants={1,0,28};
            param[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
            param[1].DescriptorTable={1,&range};param[1].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
            D3D12_STATIC_SAMPLER_DESC sampler{};sampler.Filter=D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT;
            sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            sampler.ComparisonFunc=D3D12_COMPARISON_FUNC_ALWAYS;sampler.MaxLOD=D3D12_FLOAT32_MAX;
            sampler.ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
            D3D12_ROOT_SIGNATURE_DESC desc{};desc.NumParameters=2;desc.pParameters=param;
            desc.NumStaticSamplers=1;desc.pStaticSamplers=&sampler;
            Microsoft::WRL::ComPtr<ID3DBlob> blob;
            if(FAILED(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&blob,nullptr)) ||
               FAILED(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&root))))return false;
        }
        if(!heap){
            D3D12_DESCRIPTOR_HEAP_DESC d{};d.NumDescriptors=3;d.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
            d.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
            if(FAILED(device->CreateDescriptorHeap(&d,IID_PPV_ARGS(&heap))))return false;
            stride=device->GetDescriptorHandleIncrementSize(d.Type);
        }
        D3D12_GRAPHICS_PIPELINE_STATE_DESC pd{};pd.pRootSignature=root.Get();
        pd.VS={spectator::shader::quadVS,sizeof spectator::shader::quadVS};
        pd.PS={spectator::shader::theatreCopyPS,sizeof spectator::shader::theatreCopyPS};
        pd.SampleMask=~0u;pd.SampleDesc.Count=1;pd.NumRenderTargets=1;pd.RTVFormats[0]=fmt;
        pd.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;pd.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
        pd.RasterizerState.DepthClipEnable=TRUE;
        pd.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        pd.BlendState.RenderTarget[0].RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> next;
        if(FAILED(device->CreateGraphicsPipelineState(&pd,IID_PPV_ARGS(&next))))return false;
        pso=next;format=fmt;return true;
    }
    // One use per retired host command-list slot. The input is the same
    // leased simultaneous-access game image as the normal theatre copy.
    bool record(ID3D12Device* device,ID3D12GraphicsCommandList* cmd,int slot,ID3D12Resource* image,
                D3D12_RECT crop,float aspect,float paperWhite,DXGI_FORMAT fmt,D3D12_CPU_DESCRIPTOR_HANDLE target,
                D3D12_RECT dst) const {
        if(!device || !cmd || !image || slot<0 || slot>=3 || !pso || fmt!=format || !target.ptr ||
           dst.left<0 || dst.top<0 || dst.right<=dst.left || dst.bottom<=dst.top)return false;
        const auto d=image->GetDesc();
        if(d.Dimension!=D3D12_RESOURCE_DIMENSION_TEXTURE2D || d.SampleDesc.Count!=1 || d.DepthOrArraySize!=1 ||
            (d.Flags&D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE) || crop.left<0 || crop.top<0 ||
            crop.right<=crop.left || crop.bottom<=crop.top || UINT64(crop.right)>d.Width || UINT(crop.bottom)>d.Height)return false;
        const auto fitRect=fit(dst.right-dst.left,dst.bottom-dst.top,aspect);
        if(fitRect.w<1 || fitRect.h<1)return false;
        auto input=d.Format;
        if(input==DXGI_FORMAT_R8G8B8A8_TYPELESS)input=DXGI_FORMAT_R8G8B8A8_UNORM;
        if(input==DXGI_FORMAT_B8G8R8A8_TYPELESS)input=DXGI_FORMAT_B8G8R8A8_UNORM;
        if(input==DXGI_FORMAT_R10G10B10A2_TYPELESS)input=DXGI_FORMAT_R10G10B10A2_UNORM;
        const bool hdr=input==DXGI_FORMAT_R10G10B10A2_UNORM && paperWhite>0;
        if(!srgb(input) && input!=DXGI_FORMAT_R8G8B8A8_UNORM && input!=DXGI_FORMAT_B8G8R8A8_UNORM &&
           input!=DXGI_FORMAT_R10G10B10A2_UNORM && input!=DXGI_FORMAT_R16G16B16A16_FLOAT)return false;
        const bool decode=srgb(fmt) && !srgb(input) && !hdr;
        const bool encode=!srgb(fmt) && (srgb(input) || hdr);
        float constants[28]={-1,1,0,1, 1,1,0,1, -1,-1,0,1, 1,-1,0,1,
            float(crop.left)/d.Width,float(crop.top)/d.Height,float(crop.right-crop.left)/d.Width,
            float(crop.bottom-crop.top)/d.Height,float(decode),float(encode),hdr?paperWhite:0.f,0};
        D3D12_SHADER_RESOURCE_VIEW_DESC srv{};srv.Format=input;srv.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;
        srv.Texture2D.MipLevels=1;srv.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        auto cpu=heap->GetCPUDescriptorHandleForHeapStart();cpu.ptr+=SIZE_T(stride)*slot;
        auto gpu=heap->GetGPUDescriptorHandleForHeapStart();gpu.ptr+=UINT64(stride)*slot;
        device->CreateShaderResourceView(image,&srv,cpu);
        const float black[4]={0,0,0,1};
        cmd->ClearRenderTargetView(target,black,0,nullptr);
        const D3D12_VIEWPORT vp{dst.left+fitRect.x,dst.top+fitRect.y,fitRect.w,fitRect.h,0,1};
        cmd->RSSetViewports(1,&vp);cmd->RSSetScissorRects(1,&dst);cmd->OMSetRenderTargets(1,&target,FALSE,nullptr);
        ID3D12DescriptorHeap* heaps[]={heap.Get()};cmd->SetDescriptorHeaps(1,heaps);
        cmd->SetGraphicsRootSignature(root.Get());cmd->SetPipelineState(pso.Get());
        cmd->SetGraphicsRoot32BitConstants(0,28,constants,0);cmd->SetGraphicsRootDescriptorTable(1,gpu);
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);cmd->DrawInstanced(4,1,0,0);
        cmd->OMSetRenderTargets(0,nullptr,FALSE,nullptr);return true;
    }
};
class OpaqueAlpha {
    Microsoft::WRL::ComPtr<ID3D12RootSignature> root;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> pso;
    DXGI_FORMAT format=DXGI_FORMAT_UNKNOWN;
public:
    // Only on chain creation, after outstanding GPU work has retired.
    bool prepare(ID3D12Device* dev,DXGI_FORMAT fmt) {
        if(!dev || fmt==DXGI_FORMAT_UNKNOWN)return false;
        if(pso && format==fmt)return true;
        if(!root){
            D3D12_ROOT_SIGNATURE_DESC desc{};
            Microsoft::WRL::ComPtr<ID3DBlob> blob;
            if(FAILED(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&blob,nullptr))||
               FAILED(dev->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&root))))return false;
        }
        D3D12_GRAPHICS_PIPELINE_STATE_DESC pd{};
        pd.pRootSignature=root.Get();
        pd.VS={spectator::shader::sceneVS,sizeof spectator::shader::sceneVS};
        pd.PS={spectator::shader::theatreAlphaPS,sizeof spectator::shader::theatreAlphaPS};
        pd.SampleMask=~0u;pd.SampleDesc.Count=1;
        pd.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        pd.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;
        pd.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
        pd.RasterizerState.DepthClipEnable=TRUE;
        pd.NumRenderTargets=1;pd.RTVFormats[0]=fmt;
        pd.BlendState.RenderTarget[0].RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALPHA;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> next;
        if(FAILED(dev->CreateGraphicsPipelineState(&pd,IID_PPV_ARGS(&next))))return false;
        pso=next;format=fmt;return true;
    }
    bool record(ID3D12GraphicsCommandList* c,DXGI_FORMAT fmt,D3D12_CPU_DESCRIPTOR_HANDLE target,UINT w,UINT h) const {
        if(!c || !pso || fmt!=format || !target.ptr || !w || !h)return false;
        const D3D12_VIEWPORT vp{0,0,float(w),float(h),0,1};
        const D3D12_RECT sc{0,0,LONG(w),LONG(h)};
        c->SetGraphicsRootSignature(root.Get());
        c->SetPipelineState(pso.Get());
        c->OMSetRenderTargets(1,&target,FALSE,nullptr);
        c->RSSetViewports(1,&vp);c->RSSetScissorRects(1,&sc);
        c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        c->DrawInstanced(3,1,0,0);
        c->OMSetRenderTargets(0,nullptr,FALSE,nullptr);
        return true;
    }
};
}

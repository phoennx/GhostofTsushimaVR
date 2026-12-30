// hud_menu_mips (gotvr.ini [gotvr], read only, 1 when absent, a saved 0 wins): filtered smaller levels for the floating HUD / menu image.
// Seen from far away, several texels of that image fall into one headset pixel. With a single level the runtime reads only
// a few of them, and thin text flickers as the head moves. With this on, the same OpenXR image also carries levels at 1/2,
// 1/4 and 1/8 size for the runtime to read instead. Nothing else changes: level 0, its keying, its cutouts, the panel's
// size and pose are the ones the ordinary path makes.
//
// Every texel of a smaller level is the exact area average of the texels it covers. An odd side does not divide by two, so
// there a texel covers part of a third one, weighted by how much of it lies inside. Nothing is skipped or counted twice.
// The average is taken in the light the runtime blends in (an sRGB view decodes on read and encodes on write).
//
// Setup is complete before a multi-level image is asked for. Anything missing keeps the ordinary single-level image, so a
// level nobody wrote is never shown. The caller owns the lifetime rule: attach() and detach() only once the GPU has
// finished every list that recorded this filter (openUi's uiRetireFence, dropShared's drain).
#pragma once
#include <windows.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cstdint>
#include <cwchar>

namespace hud_menu_mips {
constexpr uint32_t maxLevels=4,maxImages=8;   // makeChain keeps at most eight images
constexpr uint32_t smallestSide=16,largestSide=16384;   // the D3D12 texture limit also bounds the integer weights below 2^31

// Levels worth having, level 0 included. 1 = leave the image as it is.
constexpr uint32_t levelsFor(uint32_t w,uint32_t h){
    if(!w || !h || w>largestSide || h>largestSide)return 1;
    uint32_t n=1;
    while(n<maxLevels && (w>>n)>=smallestSide && (h>>n)>=smallestSide)++n;
    return n;
}
constexpr uint32_t sideAt(uint32_t side,uint32_t level){return (side>>level)>1 ? side>>level : 1;}
constexpr int smaller(int a,int b){return a<b ? a : b;}
constexpr int larger(int a,int b){return a>b ? a : b;}
// How much of source texel 2*d+k lies inside texel d of the next level, in 1/dst of a source texel (dst = src/2). The
// shader below uses the same integers.
constexpr int part(int d,int k,int src,int dst){
    return larger(0,smaller((d+1)*src,(2*d+k+1)*dst)-larger(d*src,(2*d+k)*dst));
}
// The weights of one side: each texel adds up to exactly one, and all source texels count the same.
inline bool selfTest(){
    for(int src=2;src<=4099;++src){
        const int dst=src/2,taps=2+(src&1);
        int spill[2]={0,0};   // what texel d-1 already took from source texels 2*d and 2*d+1
        for(int d=0;d<dst;++d){
            int sum=0,own[3]={0,0,0};
            for(int k=0;k<taps;++k){own[k]=part(d,k,src,dst);sum+=own[k];}
            if(sum!=src || part(d,taps,src,dst)!=0)return false;
            if(own[0]+spill[0]!=dst || own[1]+spill[1]!=dst)return false;
            spill[0]=own[2];spill[1]=0;
        }
        if(spill[0]!=((src&1) ? dst : 0))return false;
    }
    return levelsFor(2688,2880)==4 && levelsFor(2280,2432)==4 && levelsFor(64,64)==3 && levelsFor(4096,31)==1 &&
           levelsFor(16,16)==1 && levelsFor(0,64)==1 && levelsFor(16385,64)==1 && sideAt(285,1)==142 && sideAt(1,3)==1;
}

static const char source[]=
    "Texture2D<float4> T : register(t0);\n"
    "cbuffer C : register(b0) { int2 src; int2 dst; uint straight; };\n"
    "float4 vs(uint id : SV_VertexID) : SV_Position { float2 p = float2((id << 1) & 2, id & 2);\n"
    "  return float4(p * float2(2, -2) + float2(-1, 1), 0, 1); }\n"
    "float4 ps(float4 at : SV_Position) : SV_Target {\n"
    "  int2 d = int2(at.xy), lo = d * src, hi = lo + src, taps = 2 + (src & 1);\n"
    "  float4 sum = 0; float3 tint = 0;\n"
    "  [loop] for (int y = 0; y < taps.y; ++y) [loop] for (int x = 0; x < taps.x; ++x) {\n"
    "    int2 t = 2 * d + int2(x, y);\n"
    "    float2 part = float2(max(0, min(hi, (t + 1) * dst) - max(lo, t * dst))) / float2(src);\n"
    "    float4 c = T.Load(int3(t, 0)); float w = part.x * part.y;\n"
    "    sum += c * w; tint += c.rgb * (c.a * w);\n"
    "  }\n"
    // Straight alpha only: a see-through texel must not bleed its hidden colour into the edge of a letter.
    "  if (straight != 0 && sum.a > 0) sum.rgb = tint / sum.a;\n"
    "  return sum; }\n";

static bool enabled=false;
struct State {
    Microsoft::WRL::ComPtr<ID3D12RootSignature> root;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> pipeline;
    // Allocated once at a fixed size and kept: an image change only rewrites the views.
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> views,targets;
    UINT viewStep=0,targetStep=0;
    DXGI_FORMAT format=DXGI_FORMAT_UNKNOWN;
    bool rejected=false;   // one refusal keeps the ordinary image for the rest of the session
    ID3D12Resource* images[maxImages]={};   // compared only; the swapchain owns them
    uint32_t count=0,levels=1,w=0,h=0;
};
static State state;

static void load(const wchar_t* dir){
    wchar_t ini[MAX_PATH];swprintf(ini,MAX_PATH,L"%ls\\gotvr.ini",dir);
    enabled=GetPrivateProfileIntW(L"gotvr",L"hud_menu_mips",1,ini)!=0;
}
static void reject(const char* why){
    if(!state.rejected)logf("HUD menu mips: %s -> the ordinary single-level HUD image for this session",why);
    state.rejected=true;
}
// No image carries smaller levels (any more): record() does nothing.
static void detach(){
    for(auto& image:state.images)image=nullptr;
    state.count=0;state.levels=1;state.w=state.h=0;
}
static bool prepare(ID3D12Device* device,DXGI_FORMAT format){
    using Microsoft::WRL::ComPtr;
    if(state.pipeline && state.format==format)return true;
    if(!device || format==DXGI_FORMAT_UNKNOWN)return false;
    state.pipeline.Reset();state.format=format;
    if(!state.root){
        D3D12_DESCRIPTOR_RANGE range{};range.RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_SRV;range.NumDescriptors=1;
        D3D12_ROOT_PARAMETER p[2]{};
        p[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;p[0].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        p[0].DescriptorTable.NumDescriptorRanges=1;p[0].DescriptorTable.pDescriptorRanges=&range;
        p[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;p[1].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        p[1].Constants.Num32BitValues=5;
        D3D12_ROOT_SIGNATURE_DESC desc{};desc.NumParameters=2;desc.pParameters=p;
        ComPtr<ID3DBlob> blob;
        if(FAILED(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&blob,nullptr)) ||
           FAILED(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&state.root)))){
            reject("the root signature failed");return false;
        }
    }
    const auto heap=[&](ComPtr<ID3D12DescriptorHeap>& out,D3D12_DESCRIPTOR_HEAP_TYPE type,D3D12_DESCRIPTOR_HEAP_FLAGS flags,UINT& step){
        if(out)return true;
        D3D12_DESCRIPTOR_HEAP_DESC desc{};desc.Type=type;desc.Flags=flags;desc.NumDescriptors=maxImages*(maxLevels-1);
        if(FAILED(device->CreateDescriptorHeap(&desc,IID_PPV_ARGS(&out))))return false;
        step=device->GetDescriptorHandleIncrementSize(type);return true;
    };
    if(!heap(state.views,D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE,state.viewStep) ||
       !heap(state.targets,D3D12_DESCRIPTOR_HEAP_TYPE_RTV,D3D12_DESCRIPTOR_HEAP_FLAG_NONE,state.targetStep)){
        reject("a descriptor heap failed");return false;
    }
    // Windows' own compiler, as for the HUD key (xrkey.h).
    struct Compiler {HMODULE module;~Compiler(){if(module)FreeLibrary(module);}} compiler{LoadLibraryW(L"d3dcompiler_47.dll")};
    using Compile=HRESULT (WINAPI*)(LPCVOID,SIZE_T,LPCSTR,const D3D_SHADER_MACRO*,ID3DInclude*,LPCSTR,LPCSTR,UINT,UINT,ID3DBlob**,ID3DBlob**);
    const auto compile=compiler.module ? (Compile)(void*)GetProcAddress(compiler.module,"D3DCompile") : nullptr;
    if(!compile){reject("d3dcompiler_47.dll not found");return false;}
    ComPtr<ID3DBlob> vs,ps,error;
    if(FAILED(compile(source,sizeof source-1,"hud_menu_mips",nullptr,nullptr,"vs","vs_5_0",0,0,&vs,&error)) ||
       FAILED(compile(source,sizeof source-1,"hud_menu_mips",nullptr,nullptr,"ps","ps_5_0",0,0,&ps,error.ReleaseAndGetAddressOf()))){
        if(error)logf("HUD menu mips: %s",(const char*)error->GetBufferPointer());
        reject("the shader did not compile");return false;
    }
    D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};desc.pRootSignature=state.root.Get();
    desc.VS={vs->GetBufferPointer(),vs->GetBufferSize()};desc.PS={ps->GetBufferPointer(),ps->GetBufferSize()};
    desc.BlendState.RenderTarget[0].RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;desc.SampleMask=0xffffffffu;
    desc.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;desc.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
    desc.RasterizerState.DepthClipEnable=TRUE;desc.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    desc.NumRenderTargets=1;desc.RTVFormats[0]=format;desc.SampleDesc.Count=1;
    if(FAILED(device->CreateGraphicsPipelineState(&desc,IID_PPV_ARGS(&state.pipeline)))){
        state.pipeline.Reset();reject("the pipeline failed");return false;
    }
    return true;
}
// How many levels to ask the runtime for. 1 unless the option is on and this filter can already fill them.
static uint32_t plan(ID3D12Device* device,DXGI_FORMAT format,uint32_t w,uint32_t h){
    if(!enabled || state.rejected)return 1;
    const uint32_t n=levelsFor(w,h);
    return n>1 && prepare(device,format) ? n : 1;
}
// Take over a new multi-level image set. False = do not show it (nothing would write its smaller levels).
static bool attach(ID3D12Device* device,ID3D12Resource* const* images,uint32_t count,uint32_t w,uint32_t h,
                   uint32_t levels,DXGI_FORMAT format){
    detach();
    if(!images || !count || count>maxImages || levels<2 || levels>levelsFor(w,h))return false;
    for(uint32_t i=0;i<count;++i){
        if(!images[i])return false;
        const auto d=images[i]->GetDesc();
        if(d.Dimension!=D3D12_RESOURCE_DIMENSION_TEXTURE2D || d.Width!=w || d.Height!=h || d.MipLevels!=levels ||
           d.SampleDesc.Count!=1 || !(d.Flags&D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET) ||
           (d.Flags&D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE))return false;
    }
    if(!prepare(device,format))return false;   // the runtime may have picked the other format of the same family
    const auto view0=state.views->GetCPUDescriptorHandleForHeapStart();
    const auto target0=state.targets->GetCPUDescriptorHandleForHeapStart();
    for(uint32_t i=0;i<count;++i)for(uint32_t m=1;m<levels;++m){
        const SIZE_T slot=i*(maxLevels-1)+m-1;
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};view.Format=format;view.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;
        view.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.Texture2D.MostDetailedMip=m-1;view.Texture2D.MipLevels=1;
        device->CreateShaderResourceView(images[i],&view,{view0.ptr+slot*state.viewStep});
        D3D12_RENDER_TARGET_VIEW_DESC target{};target.Format=format;target.ViewDimension=D3D12_RTV_DIMENSION_TEXTURE2D;
        target.Texture2D.MipSlice=m;
        device->CreateRenderTargetView(images[i],&target,{target0.ptr+slot*state.targetStep});
    }
    for(uint32_t i=0;i<count;++i)state.images[i]=images[i];
    state.count=count;state.levels=levels;state.w=w;state.h=h;
    logf("HUD menu mips: ON (hud_menu_mips 1): %ux%u and %u smaller levels, area average, %u images",w,h,levels-1,count);
    return true;
}
// After the last write to level 0. The image enters and leaves with every level in RENDER_TARGET, as OpenXR requires at
// acquire and release. Each level is read only once its own draw is complete.
static bool record(ID3D12GraphicsCommandList* c,uint32_t index,ID3D12Resource* image,bool premultiplied){
    if(state.levels<2 || !c || !image || index>=state.count || state.images[index]!=image)return false;
    c->SetGraphicsRootSignature(state.root.Get());c->SetPipelineState(state.pipeline.Get());
    ID3D12DescriptorHeap* heaps[]={state.views.Get()};c->SetDescriptorHeaps(1,heaps);
    c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    const auto view0=state.views->GetGPUDescriptorHandleForHeapStart();
    const auto target0=state.targets->GetCPUDescriptorHandleForHeapStart();
    D3D12_RESOURCE_BARRIER restore[maxLevels-1]{};
    for(uint32_t m=1;m<state.levels;++m){
        const uint32_t slot=index*(maxLevels-1)+m-1;
        D3D12_RESOURCE_BARRIER read{};read.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        read.Transition={image,m-1,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE};
        c->ResourceBarrier(1,&read);
        restore[m-1]=read;
        restore[m-1].Transition.StateBefore=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        restore[m-1].Transition.StateAfter=D3D12_RESOURCE_STATE_RENDER_TARGET;
        const uint32_t w=sideAt(state.w,m),h=sideAt(state.h,m);
        const D3D12_CPU_DESCRIPTOR_HANDLE target{target0.ptr+SIZE_T(slot)*state.targetStep};
        c->OMSetRenderTargets(1,&target,FALSE,nullptr);
        c->SetGraphicsRootDescriptorTable(0,{view0.ptr+UINT64(slot)*state.viewStep});
        const uint32_t constants[5]={sideAt(state.w,m-1),sideAt(state.h,m-1),w,h,premultiplied ? 0u : 1u};
        c->SetGraphicsRoot32BitConstants(1,5,constants,0);
        const D3D12_VIEWPORT viewport{0,0,float(w),float(h),0,1};const D3D12_RECT scissor{0,0,LONG(w),LONG(h)};
        c->RSSetViewports(1,&viewport);c->RSSetScissorRects(1,&scissor);
        c->DrawInstanced(3,1,0,0);
    }
    c->ResourceBarrier(state.levels-1,restore);
    return true;
}
} // namespace hud_menu_mips

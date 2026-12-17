// Offscreen D3D12 test. Run normally for the default adapter or with --warp
// for Microsoft's software renderer. No OpenXR runtime or game needed.
#include <windows.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgi1_6.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#define NEED(x) do { if(!(x)){std::fprintf(stderr,"Failed at line %d: %s\n",__LINE__,#x); std::abort();} } while(0)
#define OK(x) NEED(SUCCEEDED(x))
static const char shader[]=R"(
float4 vs(uint i : SV_VertexID) : SV_POSITION {
    float2 p=float2((i<<1)&2,i&2);
    return float4(p*float2(2,-2)+float2(-1,1),.375,1);
}
float4 ps(float4 p:SV_POSITION) : SV_Target0 {
    return float4(frac(p.xy/27.),.75,.5);
}
)";
int main(int argc,char** argv) {
    const bool software=argc>1&&!std::strcmp(argv[1],"--warp");
    IDXGIFactory4* factory=nullptr;
    IDXGIAdapter* adapter=nullptr;
    OK(CreateDXGIFactory1(IID_PPV_ARGS(&factory)));
    if(software)OK(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter)));
    ID3D12Device* dev=nullptr;
    OK(D3D12CreateDevice(adapter,D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&dev)));
    ID3D12CommandQueue* q=nullptr;D3D12_COMMAND_QUEUE_DESC qd{};
    OK(dev->CreateCommandQueue(&qd,IID_PPV_ARGS(&q)));
    ID3D12CommandAllocator* a=nullptr;
    OK(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&a)));
    ID3D12GraphicsCommandList* c=nullptr;
    OK(dev->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,a,nullptr,IID_PPV_ARGS(&c)));
    ID3D12Fence* fence=nullptr;OK(dev->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)));
    HANDLE event=CreateEventW(nullptr,FALSE,FALSE,nullptr);NEED(event);
    UINT64 serial=0;
    auto submit=[&] {
        OK(c->Close());ID3D12CommandList* lists[]={c};q->ExecuteCommandLists(1,lists);
        OK(q->Signal(fence,++serial));OK(fence->SetEventOnCompletion(serial,event));
        NEED(WaitForSingleObject(event,10000)==WAIT_OBJECT_0&&fence->GetCompletedValue()!=UINT64_MAX);
        OK(a->Reset());OK(c->Reset(a,nullptr));
    };
    const UINT w=384,h=256;
    auto resource=[&](D3D12_RESOURCE_DESC d,D3D12_HEAP_TYPE type,D3D12_RESOURCE_STATES state){
        D3D12_HEAP_PROPERTIES hp{};hp.Type=type;ID3D12Resource* r=nullptr;
        OK(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,state,nullptr,IID_PPV_ARGS(&r)));
        return r;
    };
    D3D12_RESOURCE_DESC td{};td.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    td.Width=w;td.Height=h;td.DepthOrArraySize=td.MipLevels=td.SampleDesc.Count=1;
    td.Format=DXGI_FORMAT_D24_UNORM_S8_UINT;td.Flags=D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
    auto depth=resource(td,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_DEPTH_WRITE);
    ID3D12DescriptorHeap *rtv=nullptr,*dsv=nullptr;
    D3D12_DESCRIPTOR_HEAP_DESC heap{};heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_DSV;heap.NumDescriptors=1;
    OK(dev->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&dsv)));
    auto z=dsv->GetCPUDescriptorHandleForHeapStart();dev->CreateDepthStencilView(depth,nullptr,z);
    heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;heap.NumDescriptors=2;
    OK(dev->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&rtv)));
    auto real=rtv->GetCPUDescriptorHandleForHeapStart(),discard=real;
    discard.ptr+=dev->GetDescriptorHandleIncrementSize(heap.Type);
    ID3D12RootSignature* rs=nullptr;D3D12_ROOT_SIGNATURE_DESC rd{};
    ID3DBlob *sig=nullptr,*vs=nullptr,*ps=nullptr;
    OK(D3D12SerializeRootSignature(&rd,D3D_ROOT_SIGNATURE_VERSION_1,&sig,nullptr));
    OK(dev->CreateRootSignature(0,sig->GetBufferPointer(),sig->GetBufferSize(),IID_PPV_ARGS(&rs)));
    OK(D3DCompile(shader,strlen(shader),"discard",nullptr,nullptr,"vs","vs_5_0",0,0,&vs,nullptr));
    OK(D3DCompile(shader,strlen(shader),"discard",nullptr,nullptr,"ps","ps_5_0",0,0,&ps,nullptr));
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pd{};pd.pRootSignature=rs;
    pd.VS={vs->GetBufferPointer(),vs->GetBufferSize()};pd.PS={ps->GetBufferPointer(),ps->GetBufferSize()};
    pd.BlendState.RenderTarget[0].RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
    pd.SampleMask=UINT_MAX;pd.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;
    pd.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;pd.RasterizerState.DepthClipEnable=TRUE;
    pd.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;pd.NumRenderTargets=1;
    pd.SampleDesc.Count=1;pd.DSVFormat=td.Format;
    auto& st=pd.DepthStencilState;
    st.DepthEnable=TRUE;st.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;st.DepthFunc=D3D12_COMPARISON_FUNC_ALWAYS;
    st.StencilEnable=TRUE;st.StencilReadMask=st.StencilWriteMask=255;
    st.FrontFace={D3D12_STENCIL_OP_KEEP,D3D12_STENCIL_OP_KEEP,D3D12_STENCIL_OP_REPLACE,D3D12_COMPARISON_FUNC_ALWAYS};
    st.BackFace=st.FrontFace;

    const auto read=[&](ID3D12Resource* image,UINT sub=0){
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};UINT64 size=0,wbytes=0;UINT rows=0;
        const auto desc=image->GetDesc();dev->GetCopyableFootprints(&desc,sub,1,0,&fp,&rows,&wbytes,&size);
        D3D12_RESOURCE_DESC bd{};bd.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;bd.Width=size;
        bd.Height=bd.DepthOrArraySize=bd.MipLevels=bd.SampleDesc.Count=1;bd.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        auto rb=resource(bd,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
        const auto state=image==depth?D3D12_RESOURCE_STATE_DEPTH_WRITE:D3D12_RESOURCE_STATE_RENDER_TARGET;
        D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition={image,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,state,D3D12_RESOURCE_STATE_COPY_SOURCE};
        c->ResourceBarrier(1,&b);
        D3D12_TEXTURE_COPY_LOCATION src{image,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};
        D3D12_TEXTURE_COPY_LOCATION dst{rb,D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,{}};
        src.SubresourceIndex=sub;dst.PlacedFootprint=fp;c->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
        b.Transition.StateBefore=D3D12_RESOURCE_STATE_COPY_SOURCE;b.Transition.StateAfter=state;
        c->ResourceBarrier(1,&b);submit();
        unsigned char* p=nullptr;OK(rb->Map(0,nullptr,(void**)&p));std::vector<unsigned char> data;
        data.reserve(wbytes*rows);
        for(UINT i=0;i<rows;++i)data.insert(data.end(),p+i*fp.Footprint.RowPitch,p+i*fp.Footprint.RowPitch+wbytes);
        rb->Unmap(0,nullptr);rb->Release();return data;
    };
    td.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    for(auto fmt:{DXGI_FORMAT_R8G8B8A8_UNORM,DXGI_FORMAT_B8G8R8A8_UNORM,DXGI_FORMAT_R10G10B10A2_UNORM,
                  DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,DXGI_FORMAT_B8G8R8A8_UNORM_SRGB,DXGI_FORMAT_R16G16B16A16_FLOAT}){
        pd.RTVFormats[0]=td.Format=fmt;ID3D12PipelineState* pso=nullptr;
        OK(dev->CreateGraphicsPipelineState(&pd,IID_PPV_ARGS(&pso)));
        auto live=resource(td,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_RENDER_TARGET);
        D3D12_RENDER_TARGET_VIEW_DESC rv{};rv.Format=fmt;rv.ViewDimension=D3D12_RTV_DIMENSION_TEXTURE2D;
        dev->CreateRenderTargetView(live,&rv,real);dev->CreateRenderTargetView(nullptr,&rv,discard);
        const auto clear=[&] {
            const float sentinel[]={.9f,.7f,.3f,.4f};
            c->ClearRenderTargetView(real,sentinel,0,nullptr);
            c->ClearDepthStencilView(z,D3D12_CLEAR_FLAG_DEPTH|D3D12_CLEAR_FLAG_STENCIL,.75f,11,0,nullptr);
        };
        const auto draw=[&](D3D12_CPU_DESCRIPTOR_HANDLE rtv){
            D3D12_VIEWPORT vp{0,0,float(w),float(h),0,1};RECT crop{14,17,LONG(w-17),LONG(h-14)};
            c->RSSetViewports(1,&vp);c->RSSetScissorRects(1,&crop);
            c->SetPipelineState(pso);c->SetGraphicsRootSignature(rs);
            c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            c->OMSetRenderTargets(1,&rtv,TRUE,&z);c->OMSetStencilRef(57);
            c->DrawInstanced(3,1,0,0);
        };
        clear();const auto untouched=read(live),z0=read(depth),s0=read(depth,1);
        draw(real);const auto expected=read(live),z1=read(depth),s1=read(depth,1);
        NEED(z1!=z0 && s1!=s0 && expected!=untouched);
        clear();draw(real);clear();draw(discard);
        NEED(untouched==read(live)&&z1==read(depth)&&s1==read(depth,1));
        draw(discard);draw(real);NEED(expected==read(live));
        live->Release();pso->Release();
    }
    OK(dev->GetDeviceRemovedReason());
    c->Release();a->Release();q->Release();fence->Release();CloseHandle(event);
    sig->Release();vs->Release();ps->Release();rs->Release();
    depth->Release();dsv->Release();rtv->Release();dev->Release();factory->Release();
    if(adapter)adapter->Release();
    std::printf("PASS %s D3D12 null RTV, six typed formats, identical depth and stencil, prior color intact and next draw restored\n",
                software?"WARP":"default");
}

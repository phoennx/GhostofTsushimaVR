// Synthetic D3D12 eye images, real production shaders and descriptor setup.
// Run as a console binary with the host's libraries. No game or OpenXR session.
#pragma once
#define wWinMain unusedHostEntry
#include "../mod/src/host.cpp"
#undef wWinMain
#include <cassert>

namespace {
constexpr unsigned W=192, H=128;
using Image=std::vector<u32>;
void check(HRESULT hr) {
    if(FAILED(hr)){fprintf(stderr,"D3D12 failure %08lx\n",hr);exit(2);}
}
void endFrame() {
    if(!submitCl() || !afw::gpuIdle()){fprintf(stderr,"submission failed\n");exit(2);}
    check(dev->GetDeviceRemovedReason());
}
ID3D12Resource* image(DXGI_FORMAT fmt, const void* data=nullptr) {
    D3D12_HEAP_PROPERTIES hp{}; hp.Type=D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC d{};
    d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width=W; d.Height=H; d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1; d.Format=fmt;
    if(!data)d.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    ID3D12Resource* t=nullptr;
    check(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,
            data?D3D12_RESOURCE_STATE_COPY_DEST:D3D12_RESOURCE_STATE_RENDER_TARGET,nullptr,IID_PPV_ARGS(&t)));
    if(!data)return t;
    // 32 bits per pixel, pitch aligned to 256 bytes.
    static_assert(W*4%256==0);
    auto* upload=afw::buffer(D3D12_HEAP_TYPE_UPLOAD,W*H*4,D3D12_RESOURCE_STATE_GENERIC_READ,D3D12_RESOURCE_FLAG_NONE);
    assert(upload);
    void* m=nullptr;check(upload->Map(0,nullptr,&m));memcpy(m,data,W*H*4);upload->Unmap(0,nullptr);
    auto* c=beginCl();
    D3D12_TEXTURE_COPY_LOCATION src{upload,D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,{}},dst{t,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};
    src.PlacedFootprint.Footprint={fmt,W,H,1,W*4};
    c->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
    auto b=barrier(t,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_COMMON);
    c->ResourceBarrier(1,&b);endFrame();upload->Release();return t;
}
void initTestDevice(int resolve){
    g_log=stdout;
    static GvShared shared{}; S=&shared; S->mode=4; S->afwAgree=.03f;
    g_afwResolve=resolve;
    check(D3D12CreateDevice(nullptr,D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&dev)));
    D3D12_COMMAND_QUEUE_DESC q{};
    check(dev->CreateCommandQueue(&q,IID_PPV_ARGS(&queue)));
    for(auto& a:alloc)check(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&a)));
    check(dev->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,alloc[0],nullptr,IID_PPV_ARGS(&cl)));check(cl->Close());
    check(dev->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&ownFence)));
    ownEv=CreateEventW(nullptr,FALSE,FALSE,nullptr);assert(ownEv);
    check(dev->CreateFence(100,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&gameFence)));
}
} // namespace

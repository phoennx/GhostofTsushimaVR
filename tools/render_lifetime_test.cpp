// Standalone Windows regression. No game, OpenXR runtime or visible window.
#include <windows.h>
#include <dxgi1_4.h>
#include <d3d12.h>
#include <cassert>
#include <initializer_list>
#include <cstdio>
#include "../mod/src/render_lifetime.h"
using namespace render_lifetime;
static int unwrap(void* p,void** out) {
    auto* sc=static_cast<IDXGISwapChain1*>(p);
    sc->AddRef(); *out=sc; return 0;
}
static int fail(void*,void**) {return 1;}
int main() {
    // Include the terminal record in the two sizes observed in report 205356.
    for(int total : {1124,1062,1025,1024,1023,512,1}) {
        LightCounts used{};
        for(int left=total-1;left>0;) {
            int n=clip(left,407);
            unsigned char a[512*16]{},b[512*24]{},c[3*64+4]{};
            for(int i=0;i<n;i++) {
                const int idx=n-1-i;
                std::memcpy(a+i*16,&idx,2); std::memcpy(b+i*24,&idx,4);
                a[i*16+15]=b[i*24+23]=static_cast<unsigned char>(idx);
            }
            for(int i=0;i<3;i++) std::memcpy(c+i*64,&i,4);
            c[192]=0xab;
            const auto got=fitBatch(used,{n,n,n,9},1024,512,a,b,c);
            assert(got.lights==got.small && got.lights==got.large);
            assert(got.inlineCount<=3-used.inlineCount && c[192]==0xab);
            for(int i=0;i<got.lights;i++) {
                std::uint16_t x; unsigned y;
                std::memcpy(&x,a+i*16,2); std::memcpy(&y,b+i*24,4);
                assert(x==y && x==got.lights-1-i && x+used.lights<1023);
                assert(a[i*16+15]==(x&255) && b[i*24+23]==(x&255));
            }
            used.lights+=got.lights; used.small+=got.small;
            used.large+=got.large; used.inlineCount+=got.inlineCount;
            left-=n;
        }
        assert(used.lights==clip(total-1,1023));
    }
    unsigned char records[192]{};
    const auto full=fitBatch({0,1024,1024,3},{10,1,2,3},1024,512,records,records,records);
    assert(full.lights==10 && !full.small && !full.large && !full.inlineCount);
    const auto small=fitBatch({1,0,0,0},{22,0,0,17},4,512,nullptr,nullptr,records);
    assert(small.lights==2 && small.inlineCount==3);
    const auto bad=fitBatch({1123,0,0,0},{512,10,10,10},1024,512,nullptr,nullptr,records);
    assert(!bad.lights && !bad.small && !bad.large && !bad.inlineCount);
    puts("Scene light batch, reference lists, terminal slot and reported overflows: PASS");
    for (auto s:sites) {
        assert(strideFor(s.after,s.destination)==s.stride);
        assert(!strideFor(s.after+1,s.destination) && !strideFor(s.after,s.destination+1));
        const Size limit=1024*s.stride;
        for(Size n=0;n<=2048;n++) {
            const Size len=n*s.stride;
            assert(bounded(len,s.stride,limit,0,limit,0)==(len>limit?limit:len));
        }
        assert(bounded(UINT64_MAX,s.stride,limit,0,limit,0)==limit);
        assert(bounded(limit,s.stride,limit,1,limit,0)==limit-s.stride);
        assert(bounded(limit,s.stride,limit,0,limit/2,0)==limit/2);
        assert(bounded(limit,s.stride,limit,0,limit,UINT64_MAX)==0);
        assert(bounded(limit,s.stride,0,0,limit,0)==0);
        assert(bounded(limit+1,0,limit,0,limit,0)==limit+1);
    }
    puts("All four upload sites, 0..2048 entries, asymmetric widths and overflow: PASS");
    ID3D12Device *device=nullptr; IDXGIFactory4 *factory=nullptr;
    assert(SUCCEEDED(D3D12CreateDevice(nullptr,D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&device))));
    assert(SUCCEEDED(CreateDXGIFactory2(0,IID_PPV_ARGS(&factory))));
    ID3D12CommandQueue *queue=nullptr; D3D12_COMMAND_QUEUE_DESC qd{};
    assert(SUCCEEDED(device->CreateCommandQueue(&qd,IID_PPV_ARGS(&queue))));
    HWND w=CreateWindowExW(0,L"STATIC",L"GoTVR test",WS_OVERLAPPEDWINDOW,0,0,128,128,
                           nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    assert(w);
    DXGI_SWAP_CHAIN_DESC1 d{}; d.Width=d.Height=64;d.BufferCount=2;
    d.Format=DXGI_FORMAT_R8G8B8A8_UNORM; d.SampleDesc.Count=1;
    d.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;d.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
    IDXGISwapChain1 *sc=nullptr;
    auto create=[&]{return factory->CreateSwapChainForHwnd(queue,w,&d,nullptr,nullptr,&sc);};
    assert(SUCCEEDED(create()));
    void* leaked=nullptr; unwrap(sc,&leaked);sc->Release();sc=nullptr;
    const auto hr=create();
    printf("Old unbalanced reference: recreation HRESULT 0x%08lx\n",(unsigned long)hr);
    assert(FAILED(hr));static_cast<IDXGISwapChain1*>(leaked)->Release();
    for(int i=0;i<32;i++){
        assert(SUCCEEDED(create()));
        assert(borrow<IUnknown>(fail,sc)==sc);
        for(int j=0;j<10;j++) assert(borrow<IUnknown>(unwrap,sc)==sc);
        IDXGISwapChain3 *check=nullptr;
        assert(SUCCEEDED(sc->QueryInterface(IID_PPV_ARGS(&check))));check->Release();
        sc->Release();sc=nullptr;
    }
    puts("Balanced reference: 32 consecutive swapchain recreations passed");
    DestroyWindow(w);factory->Release();queue->Release();device->Release();
}

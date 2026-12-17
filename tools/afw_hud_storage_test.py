"""Compile the actual HUD image allocation path with counting D3D12 substitutes."""
from pathlib import Path
import argparse,subprocess
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',type=Path,required=True)
p.add_argument('--out',type=Path,required=True)
a=p.parse_args()
a.out.mkdir(parents=True,exist_ok=True)
cc=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
src=Path(__file__).resolve().parents[1]/'mod/src'
game=(src/'gotvr.cpp').read_text(encoding='utf-8')
begin=game.index('static ID3D12Resource *uiSh[GV_UITEX];')
end=game.index('    // 0.16.2 (BUG-64b):',begin)
final=game.index('    made = src; madeD = d; ui::shReady = 1;',end)
path=game[begin:end]+game[final:game.index('\n}',final)+2]
t=r'''
#include "afw_hud.h"
#include <d3d12.h>
#include <cstdio>
#include <cassert>
#include <atomic>
#include <cstdint>
#include <initializer_list>
using u64=uint64_t;using u32=uint32_t;
static GvShared shared{},*S=&shared;
static std::atomic<int> g_afw{0};
static int sharedCount=0,handles=0,nullViews=0;
static bool uiRefused=false;
static DXGI_FORMAT lastFormat=DXGI_FORMAT_UNKNOWN;
static void logf(const char*,...){}
struct Image{
    D3D12_RESOURCE_DESC desc{};
    D3D12_RESOURCE_DESC GetDesc(){return desc;}
    void Release(){
        assert(sharedCount>0);--sharedCount;
        delete this;
    }
};
struct Heap{
    D3D12_CPU_DESCRIPTOR_HANDLE GetCPUDescriptorHandleForHeapStart(){return {1000};}
} heap,*uiHeap=nullptr;
struct Device{
    HRESULT CreateDescriptorHeap(D3D12_DESCRIPTOR_HEAP_DESC* hd,Heap** out){
        assert(!uiHeap && hd->NumDescriptors==GV_UITEX+2 && hd->Type==D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        *out=&heap;return S_OK;
    }
    UINT GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE){return 16;}
    HRESULT CreateCommittedResource(D3D12_HEAP_PROPERTIES*,D3D12_HEAP_FLAGS flags,D3D12_RESOURCE_DESC* d,
          D3D12_RESOURCE_STATES state,void*,Image** out){
        assert(d->MipLevels==1 && d->DepthOrArraySize==1 && d->SampleDesc.Count==1);
        // No private resource should be allocated, even during mode changes.
        assert(flags==D3D12_HEAP_FLAG_SHARED && state==D3D12_RESOURCE_STATE_COMMON);
        assert(d->Flags&D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS);
        ++sharedCount;*out=new Image{*d};
        return S_OK;
    }
    HRESULT CreateSharedHandle(Image* resource,void*,DWORD,const wchar_t*,HANDLE* out){
        assert(resource);++handles;*out=nullptr;return S_OK;
    }
    void CreateRenderTargetView(Image* resource,D3D12_RENDER_TARGET_VIEW_DESC* rv,D3D12_CPU_DESCRIPTOR_HANDLE h){
        assert(h.ptr>=1000 && h.ptr<=1000+16*(GV_UITEX+1));
        if(!resource){
            assert(h.ptr==1000+16*(GV_UITEX+1));
            assert(rv && rv->Format!=DXGI_FORMAT_UNKNOWN && rv->ViewDimension==D3D12_RTV_DIMENSION_TEXTURE2D);
            assert(!rv->Texture2D.MipSlice&&!rv->Texture2D.PlaneSlice);
            ++nullViews;lastFormat=rv->Format;
        }else assert(h.ptr<=1000+16*GV_UITEX);
    }
} device,*dev=&device;
namespace taa{void bury(Image*x){assert(x);x->Release();}}
namespace ui{
    static std::atomic<Image*> probeNat{},sh[GV_UITEX+1]{};
    static std::atomic<SIZE_T> shRtv[GV_UITEX+1]{},engRtv{};
    static std::atomic<int> shReady{0};
}
#undef IID_PPV_ARGS
#define IID_PPV_ARGS(out) (out)
#define ID3D12Resource Image
''' +path+r'''
static bool descriptorReady(){
    const auto k=afw_hud::scratch;
    assert(!ui::sh[k]);
    return ui::shRtv[k] && ui::shRtv[k]!=ui::engRtv;
}
static Image make(UINT width,DXGI_FORMAT format){
    Image r{};r.desc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;r.desc.SampleDesc.Count=1;
    r.desc.Height=2432;r.desc.Width=width;r.desc.Format=format;return r;
}
int main(){
    Image a=make(2280,DXGI_FORMAT_R8G8B8A8_UNORM),b=a,
          c=make(2904,DXGI_FORMAT_B8G8R8A8_TYPELESS),d=make(2304,DXGI_FORMAT_R8G8B8A8_TYPELESS);
    ui::probeNat=&a;ensureUiTex();assert(nullViews==1 && descriptorReady() && sharedCount==3 && handles==3);
    g_afw=1;ensureUiTex();assert(nullViews==1 && descriptorReady()); // menu, AFW configured but idle
    // No Present between leaving the menu and the first AFW draw. Every
    // combination of in-flight legacy reads must preserve its samples.
    for(int mask=0;mask<8;++mask)for(int next=0;next<3;++next)for(int eye=0;eye<2;++eye){
        GvShared state{};state.uiGen=1;
        afw_hud::Readers reads{};
        assert(afw_hud::begin(state,false,false,89,next,descriptorReady())==next);
        for(int k=0;k<3;++k)if(mask&(1<<k)){
            auto& s=state.ui[k];s.gen=1;s.frame=90+k;s.fence=91+k;s.tex=k;s.flags=GV_UI_WORLD;
            assert(reads.holdLegacy(state,1,k,s.frame,s.fence));reads.legacySubmitted(k,40);
        }
        state.afwOn=1;
        const int k=afw_hud::begin(state,true,!eye,100,next,descriptorReady());
        if(eye||mask==7)assert(k==GV_UITEX);
        else assert(k>=0 && k<GV_UITEX && !(mask&(1<<k)));
        for(int j=0;j<3;++j)if(mask&(1<<j)){
            auto& s=state.ui[j];
            assert(s.uiAccess==afw_hud::token(1,afw_hud::LegacyRead));
            assert(s.frame==90u+j && s.fence==91u+j);
        }
    }
    S->afwOn=1;ensureUiTex();assert(descriptorReady() && nullViews==1 && S->uiGen==1);
    for(int i=0;i<300;++i){
        ui::probeNat=i&1 ? &a : &b;
        S->afwOn=i%6!=0;ensureUiTex();
        assert(descriptorReady() && handles==3 && sharedCount==3 && nullViews==1);
    }
    // The resize invalidation must not overwrite the interlocked ownership
    // word in the adjacent alignment gap, even with optimized slot stores.
    const LONG held=afw_hud::token(1,afw_hud::Reading);
    shared.ui[1].uiAccess=held;shared.ui[1].gen=1;shared.ui[1].fence=41;
    ui::probeNat=&c;ensureUiTex();
    assert(descriptorReady() && nullViews==2 && S->uiGen==2 && shared.ui[1].uiAccess==held && !shared.ui[1].fence);
    assert(lastFormat==DXGI_FORMAT_B8G8R8A8_UNORM);
    ui::probeNat=&d;ensureUiTex();
    assert(descriptorReady() && nullViews==3 && S->uiGen==3 && sharedCount==3 && handles==9);
    assert(lastFormat==DXGI_FORMAT_R8G8B8A8_UNORM);
    g_afw=0;S->afwOn=0;ensureUiTex();assert(descriptorReady() && nullViews==3);
    g_afw=1;S->afwOn=1;assert(descriptorReady() && nullViews==3 && handles==9 && ui::shReady);
    struct Format{DXGI_FORMAT input,output;};
    const Format formats[]={
        {DXGI_FORMAT_R10G10B10A2_TYPELESS,DXGI_FORMAT_R10G10B10A2_UNORM},
        {DXGI_FORMAT_R16G16B16A16_TYPELESS,DXGI_FORMAT_R16G16B16A16_FLOAT},
        {DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,DXGI_FORMAT_R8G8B8A8_UNORM_SRGB},
        {DXGI_FORMAT_B8G8R8A8_UNORM_SRGB,DXGI_FORMAT_B8G8R8A8_UNORM_SRGB},
        {DXGI_FORMAT_R16G16B16A16_FLOAT,DXGI_FORMAT_R16G16B16A16_FLOAT},
        {DXGI_FORMAT_R10G10B10A2_UNORM,DXGI_FORMAT_R10G10B10A2_UNORM},
        {DXGI_FORMAT_B8G8R8A8_UNORM,DXGI_FORMAT_B8G8R8A8_UNORM}};
    Image imgs[7]{};
    for(int i=0;i<7;++i){
        imgs[i]=make(2280,formats[i].input);ui::probeNat=&imgs[i];ensureUiTex();
        assert(descriptorReady()&&lastFormat==formats[i].output&&nullViews==4+i);
        assert(sharedCount==3&&S->uiGen==4+i);
    }
    Image unsupported=make(2280,DXGI_FORMAT_R8_UNORM);ui::probeNat=&unsupported;
    for(int i=0;i<300;++i)ensureUiTex();
    assert(!descriptorReady()&&nullViews==10&&!uiRefused&&ui::shReady&&sharedCount==3);
    assert(afw_hud::begin(shared,true,false,300,0,descriptorReady())==GV_UITEX-1);
    ui::probeNat=&a;ensureUiTex();assert(descriptorReady()&&nullViews==11&&sharedCount==3);
    puts("PASS AFW null RTV: no private allocation, 10 source formats, unsupported fallback, 48 first AFW draws after menu, off/on, 300 rotations, live ownership word and immediate resize");
}
'''
cpp=a.out/'afw_hud_storage.cpp';exe=cpp.with_suffix('.exe')
cpp.write_text(t,encoding='utf-8')
subprocess.run([cc,'-std=c++17','-O2','-static',cpp,'-I'+str(src),'-o',exe],check=True)
subprocess.run([exe],check=True)

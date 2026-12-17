"""CPU lifecycle tests of the AFW layer producer and late host open with mocked D3D handles."""
from pathlib import Path
import argparse
import subprocess
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',type=Path,required=True)
p.add_argument('--output',type=Path,required=True)
args=p.parse_args()
args.output.mkdir(exist_ok=True,parents=True)
src=Path(__file__).resolve().parents[1]/'mod/src'
read=lambda name:(src/name).read_text(encoding='utf8')
game,ob,nh,host=map(read,('gotvr.cpp','afwob.h','nhero.h','host.cpp'))
def between(t,a,b):
    i=t.index(a)
    return t[i:t.index(b,i)]
def line(t,s):
    return next(row for row in t.splitlines() if s in row)
assert game.index('stageLayers(w,h);') < game.index('InterlockedIncrement(&S->texGen);',game.index('stageLayers(w,h);'))
assert game.index('demandLayers(frame);') < game.index('nh::record(dev, cl')
assert host.index('openDeferredLayers();') < host.index('const auto hero=borrowAfwLayer(')
body=r'''
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <cassert>
#include <atomic>
#include <cstdio>
#include <string>
#include <map>
#include "afw_layer_lease.h"
using u32=uint32_t;using u64=uint64_t;
static GvShared shared,*S=&shared;
static u32 W=2274,H=2432;
static u64 now=10000,bytes=0;
static unsigned resources=0,handles=0,alloc=0,opened=0;
static int failOp=0,failAt=0;
struct Resource{
    unsigned refs=1;u64 n;
    explicit Resource(u64 size):n(size){bytes+=n;resources++;}
    void Release(){assert(refs);if(!--refs){bytes-=n;--resources;delete this;}}
};
struct Token{Resource *r;std::wstring name;};
static std::map<std::wstring,Resource*> names;
static void releaseToken(HANDLE h){
    Token*t=(Token*)h;
    if(!t->name.empty())assert(names.erase(t->name));
    t->r->Release();delete t;--handles;
}
struct Device{
    int index=-1,openIndex=-1;
    HRESULT CreateCommittedResource(const D3D12_HEAP_PROPERTIES* hp,int flags,const D3D12_RESOURCE_DESC* d,int state,void*,Resource**r){
        assert(hp->Type==D3D12_HEAP_TYPE_DEFAULT&&flags==D3D12_HEAP_FLAG_SHARED&&state==D3D12_RESOURCE_STATE_COMMON);
        assert((d->Flags&D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS)&&(d->Flags&D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS));
        ++index;++alloc;
        if(failOp==1 && failAt==index)return E_FAIL;
        assert(d->Width==W&&d->Height==H);
        *r=new Resource(d->Width*d->Height*(d->Format==DXGI_FORMAT_R32_FLOAT?4:8));return S_OK;
    }
    HRESULT CreateSharedHandle(Resource*r,void*,unsigned,const wchar_t*n,HANDLE*h){
        if(failOp==2 && failAt==index)return E_FAIL;
        assert(names.emplace(n,r).second);++r->refs;++handles;*h=new Token{r,n};return S_OK;
    }
    HRESULT OpenSharedHandleByName(const wchar_t*n,unsigned,HANDLE*h){
        ++openIndex;++opened;
        if(failOp==3 && failAt==openIndex)return E_FAIL;
        auto it=names.find(n);if(it==names.end())return E_FAIL;
        auto*r=it->second;++r->refs;++handles;*h=new Token{r,{}};return S_OK;
    }
    HRESULT OpenSharedHandle(HANDLE h,Resource**out){
        if(failOp==4 && failAt==openIndex)return E_FAIL;
        auto*r=((Token*)h)->r;++r->refs;*out=r;return S_OK;
    }
};
static Device device,*dev=&device;
static DWORD g_pid=GetCurrentProcessId();
#define GetTickCount64() now
#define ID3D12Resource Resource
#define ID3D12Device Device
#undef IID_PPV_ARGS
#define IID_PPV_ARGS(t) (t)
#define CloseHandle(t) releaseToken(t)
#define logf(...) ((void)0)
static LONG texGen=0;
static bool layOpen=false;
static Resource *ltex[GV_LAYCOUNT]{},*lztex[GV_LAYCOUNT]{};
static std::atomic<int> g_afw{1};
struct Config{int xr=4;}g_cfg;
namespace nh{
    static std::atomic<int> on{0},mask{1},dumpReq{0},disabled{0};
    static std::atomic<u32> repFrame{0};
    static bool layerAtArm=false,dumpRb=false;
''' + between(nh,'static bool want()', 'static bool frameOn()') +r'''
}
namespace ob{
    static std::atomic<int> on{0},nearMode{0};
''' +line(ob,'static ID3D12Resource *lay[GV_LAYCOUNT]') +'\n'+between(ob,'static void releaseShared()', 'static bool csInit(')+r'''
}
namespace nh{
    static bool capture(){
''' +line(nh,'const bool publishMaskOnly=!layerAtArm')+r'''
        return captureLayer;
    }
}
''' + between(game,'static LONG deferredLayerGen=', 'static void releaseTextures()') +r'''
static void present(bool stereo=false,bool valid=true,bool afw=true,bool flat=false){
    const bool st=stereo;u32 frame=11;
    struct Packet{bool valid,afwRender,flat;}pk{valid,afw,flat};
''' +line(game,'demandLayers(frame);')+r'''
}
''' +between(host,'static void openLayerImages(', 'static void openShared()')+r'''
static void releaseGame(){
''' +between(game,'    deferredLayerGen=0;retryLayersAt=0;', 'static bool makeTextures(')+r'''
static void releaseHost(){
''' +line(host,'for (auto &t : ltex) if (t) { t->Release(); t = nullptr; } for (auto &t : lztex)')+r'''
}
static void reset(){
    releaseGame();releaseHost();assert(!resources&&!handles&&!bytes&&names.empty()&&!deferredLayerGen&&!retryLayersAt);
    *S={};S->depthOn=1;S->afwOn=1;S->imagesOk=1;
    S->texGen=++texGen-1;
    g_cfg.xr=4;g_afw=1;nh::mask=1;nh::on=0;nh::dumpReq=0;nh::disabled=0;nh::repFrame=0;nh::layerAtArm=false;
    ob::on=0;ob::nearMode=0;
    failOp=0;alloc=opened=0;device={};now+=5000;
}
static void start(){stageLayers(W,H);InterlockedIncrement(&S->texGen);assert(S->texGen==texGen);}
static void publish(u32 f=110){
    auto&x=S->layer[1];gvWriteBegin(&x.seq);x.tex=1;x.w=W;x.h=H;x.fence=f;x.gen=texGen;
    x.flags=GV_LAYER_HERO;x.eyeA=0;x.eyeB=1;x.frameA=11;gvWriteEnd(&x.seq);
}
static void checkActive(){
    assert(!deferredLayerGen&&ob::layOk&&S->layerOn&&resources==6&&handles==6&&names.size()==6);
    assert(bytes==u64(W)*H*3*(8+4));for(auto&x:S->layer)assert(!x.fence&&!x.gen);
}
int main(){
    unsigned count=0;
    for(int b=0;b<512;++b){
        reset();bool live=b&1;g_afw=live;g_cfg.xr=b&2?4:3;S->depthOn=!!(b&4);
        nh::mask=!!(b&8);nh::on=!!(b&16);ob::on=!!(b&32);ob::nearMode=!!(b&64);nh::dumpReq=!!(b&128);nh::disabled=!!(b&256);
        const bool previous=S->depthOn&&(ob::on||ob::nearMode||nh::want());
        const bool defer=live&&g_cfg.xr==4&&previous&&nh::maskOnly()&&!ob::on&&!ob::nearMode&&!nh::dumpReq;
        start();assert(bool(deferredLayerGen)==defer);
        assert(bool(ob::layOk)==(previous&&!defer));assert(alloc==(previous&&!defer?6:0));
        ++count;
    }
    reset();start();
    for(int i=0;i<100000;i++){present();openDeferredLayers();}
    assert(!resources&&!handles&&!alloc&&!opened&&deferredLayerGen==texGen);
    for(int action=0;action<4;++action){
        reset();start();
        if(action==0)nh::dumpReq=7;
        if(action==1)nh::on=1;
        if(action==2)ob::on=1;
        if(action==3){nh::layerAtArm=true;nh::repFrame=11;}
        present(true);present(false,false);present(false,true,false);present(false,true,true,true);
        S->texGen++;present();S->texGen--;g_afw=0;present();g_afw=1;
        assert(!alloc&&deferredLayerGen==texGen);
        present();checkActive();assert(nh::capture()==(action==0));
        openDeferredLayers();assert(!opened); // dump-only needs no host resources
        nh::on=0;ob::on=0;nh::dumpReq=0;present();nh::on=1;present();assert(alloc==6);
        publish(0);openDeferredLayers();publish();auto& x=S->layer[1];x.gen++;openDeferredLayers();x.gen--;
        gvWriteBegin(&x.seq);openDeferredLayers();gvWriteEnd(&x.seq);
        S->imagesOk=0;openDeferredLayers();S->imagesOk=1;S->afwOn=0;openDeferredLayers();S->afwOn=1;
        S->texGen++;openDeferredLayers();S->texGen--;assert(!opened);
        openDeferredLayers();openDeferredLayers();assert(layOpen&&opened==6&&handles==6);
        for(int i=0;i<GV_LAYCOUNT;++i)assert(ltex[i]==ob::lay[i]&&lztex[i]==ob::lzd[i]);
        releaseGame();assert(resources==6&&!handles);releaseHost();assert(!resources);
    }
    for(int op=1;op<=4;++op)for(int index=0;index<6;++index){
        reset();start();nh::dumpReq=71;failOp=op;failAt=index;present();
        if(op<=2){
            assert(!resources&&!handles&&!S->layerOn&&!ob::layOk&&!nh::capture()&&nh::dumpReq==71&&deferredLayerGen);
            const unsigned prev=alloc;failOp=0;now+=1999;present();assert(alloc==prev);
            ++now;present();checkActive();assert(nh::capture()&&nh::dumpReq==71);
        }else{
            checkActive();publish();openDeferredLayers();
            assert(!layOpen&&handles==6&&resources==6);
            const unsigned prev=opened;failOp=0;now+=1999;openDeferredLayers();assert(opened==prev);
            ++now;openDeferredLayers();assert(layOpen&&opened==prev+6);
        }
    }
    reset();start();nh::dumpReq=1;failOp=1;failAt=0;present();assert(retryLayersAt);reset();start();
    nh::on=1;present();checkActive();reset();
    std::printf("PASS %u settings, 100000 dormant frames, 4 live activations, 24 partial failures with cleanup, generation and retry checks. Logical bytes avoided %llu\n",count,(unsigned long long)W*H*36);
}
'''
cpp=args.output/'afw_layer_startup.cpp'
cpp.write_text(body,encoding='utf8')
exe=cpp.with_suffix('.exe')
cc=args.compiler/'clang++.exe' if args.compiler.is_dir() else args.compiler
subprocess.run([cc,'-std=c++17','-O2','-static',cpp,'-I'+str(src),'-o',exe],check=True)
subprocess.run([exe],check=True)

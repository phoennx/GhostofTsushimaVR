"""Run actual AFW render IDs, mask projections and D3D12 publish/cleanup across two queues."""
import argparse
import subprocess
from pathlib import Path

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler',type=Path,required=True)
parser.add_argument('--output',type=Path,required=True)
args=parser.parse_args()
args.output.mkdir(exist_ok=True,parents=True)
root=Path(__file__).resolve().parents[1]
src=root/'mod/src'
read=lambda p:p.read_text(encoding='utf8')
game=read(src/'gotvr.cpp')
hero=read(src/'nhero.h')
bias=read(src/'dlsshm.h')
trans=read(src/'trans.h')
rows=read(root/'tools/aer_native_jitter_test.cpp')

def block(text,first,after):
    start=text.index(first)
    return text[start:text.index(after,start)]

# Retail GameTick runs Cam_TemporalUpdate (identity pass, restored pass)
# before FrameView -> hFvList -> nh::tick. Validate the producer call sites.
assert game.index('g_afwCuts.note(')<game.index('oCamT(cam);')
assert 'pk.phase==g_pairPhase && (u64)cam==camA()' in game
assert 'g_afwCuts.raster(pk.frame,pk.epoch,pk.phase,jx,jy,sw);' in game
assert 'nh::tick((u8 *)frame);' in game
assert 'nh::clearSkipped(dev,producerOrder.producer,frame);' in game
assert game.index('q->ExecuteCommandLists(1, l);',game.index('static void copyFrame('))<game.index('nh::submitted(')
assert 'dep::captureRenderFrame.load(std::memory_order_relaxed)==frame' in game
assert 'pk.valid, depthThisFrame, nhBit, fineNear)' in game
replay=block(hero,'static int replay(', 'static bool csInit(')
assert replay.index('!want()')<replay.index('replayScratch()')<replay.index('if(!scratch)return 0;')<replay.index('scratch->keys')

code=r'''
#define WIDL_EXPLICIT_AGGREGATE_RETURNS
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <wrl/client.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstdint>
#include <cassert>
#include <initializer_list>
#include <utility>
#include <cstring>
#include "shadow_history_copy.h"
#include "afw_frame.h"
#include "render_policy.h"
#include "afw_source_view.h"
#include "swapchain_queue.h"
using Microsoft::WRL::ComPtr;
using u8=unsigned char;using u32=uint32_t;using u64=uint64_t;
static void check(HRESULT hr) { if(FAILED(hr)){printf("FAILED 0x%08x\n",unsigned(hr));std::exit(1);} }
static GvShared shared,*S=&shared;
static std::atomic<int> g_zPhase{-1};static bool g_zSF=false;
static bool g_stFrameOn=true;static u32 g_stFrame=0;
static u64 g_base=0;enum{RVA_FRAMECTR=0};
''' +block(game,'static bool g_zVirt = false;', 'static u32 g_stFrame =').split('#if')[0]+r'''
''' +next(line for line in game.splitlines() if line.startswith('static u32 frameCtrNow()') and 'g_stFrameOn' in line)+r'''
''' +next(line for line in game.splitlines() if line.startswith('static std::atomic<u32> g_frameAhead{'))+r'''
''' +next(line for line in game.splitlines() if line.startswith('static u32 frameCtr()'))+r'''
''' +block(rows,'static constexpr float ngxX[8]', 'using Rows=')+r'''
static afw_frame::Cuts g_afwCuts;
struct View{
    u32 dW=1520,dH=1624,dFrame{},imgFrame{};
    bool guideJitterValid=false;
    float guideJitter[2]{};
};
struct Packet { bool afwRender=true; u32 epoch=9; int phase=0; }g_cur;
namespace dep{
    static u32 sw=80,sh=48;
    static ID3D12Resource* scratch=nullptr;
    static float nearM=.1f;
}
namespace ob{
    static std::atomic<int> on{0};
    static bool layOk=true;
    static u32 layW=dep::sw,layH=dep::sh,nextLay=0;
    static ID3D12Resource* lay[GV_LAYCOUNT]{};
}
namespace taa {static void bury(ID3D12Resource* r){r->Release();}}
namespace trans{
'''+block(trans,'typedef HRESULT (WINAPI *FnCompile)', 'static DXGI_FORMAT srvOf')+r'''
}
namespace nh {
static void logf(const char*,...){}
''' +block(hero,'static std::atomic<int> on{0}', '// ---- the hero set')+r'''
''' +block(hero,'static SRWLOCK lk =', 'static DXGI_FORMAT rtvFmtOf')+r'''
''' +block(hero,'static bool matchesTwin(', '// ---- the camera copies')+r'''
static thread_local int allocations;
static void* testAlloc(size_t n,size_t alignment){
    assert(n==512*sizeof(u64)+0x1600 && alignment==64);
    return ++allocations==1 ? nullptr : _aligned_malloc(n,alignment);
}
#define _aligned_malloc testAlloc
''' +block(hero,'struct ReplayScratch {', '// Parallel batch workers')+r'''
#undef _aligned_malloc
''' +block(hero,'static std::atomic<u64> velocityGrid', 'static bool sceneDepth(')+r'''
''' +block(hero,'static bool want()', 'static bool frameOn()')+r'''
''' +block(hero,'static ID3D12RootSignature *rs =', 'static void dumpPoll(')+r'''
''' +block(hero,'static void commit(', 'static void log10s(')+r'''
static void arm(u32 fr){
''' +block(hero,'    rasterA[0]=rasterA[1]=0;', '    camFrame = 0xFFFFFFFFu; armFrame')+r'''
}
static bool camera(u8*dst,float*g,float l,float r,float u,float d) {
    const float sw=g[11];
''' +block(hero,'    g[0] = 2 / (r - l);', '    float t2[2]')+r'''
    return true;
}
}
static DWORD WINAPI tryScratch(void* arg){
    assert(!nh::replayScratch() && nh::allocations==1);
    auto* p=nh::replayScratch();
    assert(p && !(uintptr_t(p->view)&63) && !(uintptr_t(p->keys)&63));
    assert(nh::replayScratch()==p && nh::allocations==2);
    auto* out=static_cast<nh::ReplayScratch**>(arg);
    *out=p;
    return 0;
}
static void testScratch(){
    nh::ReplayScratch* slot[2]{};
    HANDLE workers[2];
    for(int i=0;i<2;++i){
        workers[i]=CreateThread(nullptr,0,tryScratch,&slot[i],0,nullptr);
        assert(workers[i]);
    }
    assert(WaitForMultipleObjects(2,workers,TRUE,5000)==WAIT_OBJECT_0);
    assert(slot[0] && slot[1] && slot[0]!=slot[1]);
    for(int i=0;i<2;++i){CloseHandle(workers[i]);_aligned_free(slot[i]);}
    puts("AFW mask worker allocation failure, retry, alignment and isolated reuse passed");
}
static void testGrid(){
    D3D12_RESOURCE_DESC a{};a.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;a.SampleDesc.Count=1;
    a.DepthOrArraySize=1;a.Width=1520;a.Height=1624;
    auto b=a;b.Width=2274;b.Height=2432;
    int reads=0;
    auto first=[&](auto& out){++reads;out=a;return true;};
    auto second=[&](auto& out){++reads;out=b;return true;};
    assert(nh::matchesMotionGrid(7,a,first));
    assert(!nh::matchesMotionGrid(7,b,second)&&reads==1);
    // A missing source cannot reuse the previously observed matching size.
    assert(!nh::matchesMotionGrid(8,a,[](auto&){return false;}));
    assert(nh::matchesMotionGrid(8,b,second));
    // Deterministic worker overlap. A later observation publishes between
    // another worker's descriptor query and its atomic publish.
    assert(!nh::matchesMotionGrid(9,a,[&](auto& out){
        assert(nh::matchesMotionGrid(10,b,second));out=a;return true;
    }));
    assert(nh::matchesMotionGrid(10,b,first)&&reads==3);
    auto wrong=a;wrong.Height=b.Height;
    assert(!nh::matchesMotionGrid(10,wrong,first));
    wrong=a;wrong.SampleDesc.Count=4;
    assert(!nh::matchesMotionGrid(11,wrong,first));
    assert(!nh::matchesMotionGrid(11,a,[&](auto& out){out=wrong;return true;}));
    assert(nh::matchesMotionGrid(UINT32_MAX,a,first));
    assert(nh::matchesMotionGrid(0,b,second));
}
static void testPhase() {
    View view;
    nh::twDesc.Width=view.dW;nh::twDesc.Height=view.dH;
    nh::on=0;nh::mask=1;
    int n=0,oldDisagree=0,checks=0;
    double peak=0;
    for(int route:{0,1,2,3,4}) {
        // Toggle through same-frame virtual IDs, then return to AFW with an
        // offset. Both ordinary phases and fixed eye use the real render ID.
        g_zSF=route!=0;
        if(g_zSF){
            g_zVirt=true;g_zPhase=0;
            zSwitch(100,true);zNote(100,true);g_stFrame=100;
            assert(zPresentId(100)==frameCtr());
            g_zPhase=1;assert(zPresentId(100)==frameCtr());
            zSwitch(101,false);g_zVirt=false;g_zPhase=-1;
        }
        ++g_cur.epoch;
        for(int i=0;i<64;++i) {
            const int phase=g_cur.phase=(route==2?0:i&1);
            const int eye=phase^(route==3);
            g_stFrame=101+i;
            if(g_zSF)zNote(g_stFrame,false);
            const u32 render=frameCtr(),present=g_zSF?zPresentId(g_stFrame):g_stFrame;
            assert(render==present);
            view.dFrame=view.imgFrame=present-phase;
            assert(render==afw_frame::actual(view.imgFrame,afw_frame::metadata(true,phase,true)));
            const int row=(route==2?i:i/2)&7;
            const float radius=(i&16)?1.0f:.85f;
            const float sw=(i&32)?-1.f:1.f;
            const float jx=ngxX[row]*radius*2.f/view.dW,jy=-ngxY[row]*radius*2.f/view.dH;
            const float l=eye?-1.2f:-.93f,r=eye?.89f:1.15f,u=1.1f,d=-1.02f;
            float g[16]{},a[16]{},b[16]{};
            g[11]=a[11]=b[11]=sw;
''' +block(game,'                g[0] = 2 / (r - l); g[8]', '                nearp::apply(')+r'''
            g_afwCuts.note(render,g_cur.epoch,phase,1);
            g_afwCuts.raster(render,g_cur.epoch,phase,jx,jy,sw);
            nh::arm(render);
            assert(nh::camera(nh::camA2,a,l,r,u,d)&&nh::camera(nh::camB,b,l,r,u,d));
            assert(a[8]==g[8] && a[9]==g[9]);
            u64 cut=0;float ndc[2]{},uv[2]{};
            assert(g_afwCuts.read(present,g_cur.epoch,phase,cut,ndc));
            view.guideJitterValid=render_policy::depthJitter(render,present,ndc[0],ndc[1],
                view.dW,view.dH,view.guideJitter);
            assert(afw_source_view::phase(view,uv));
            for(int axis=0;axis<2;++axis){
                const float size=axis?view.dH:view.dW;
                const float delta=(a[8+axis]-b[8+axis])/sw*(axis?-.5f:.5f)*size;
                assert(std::abs(delta-uv[axis]*size)<.00005f);
                peak=std::fmax(peak,std::fabs(delta));
                for(int step=0;step<256;++step){
                    const float edge=32+(step+.5f)/256;
                    oldDisagree+=int(std::floor(edge)!=std::floor(edge+delta));
                    ++checks;
                }
            }
            ++n;
        }
    }
    g_cur.afwRender=false;nh::arm(frameCtr());
    assert(nh::rasterA[0]==0 && nh::rasterA[1]==0);
    g_cur.afwRender=true;++g_cur.epoch;nh::arm(frameCtr());
    assert(nh::rasterA[0]==0 && nh::rasterA[1]==0);
    float invalid[16]{};invalid[11]=1;
    for(float v:{.002f,NAN,INFINITY}) {
        float shift[2]{v,0};
        assert(!afw_source_view::maskProjection(invalid,shift,1520,1624));
        assert(!invalid[8] && !invalid[9]);
    }
    assert(oldDisagree>checks/5);
    printf("AFW raster: %d cameras, %.4f px peak. Old shifted edges %d/%d, new projection differences 0\n",n,peak,oldDisagree,checks);
}

// Exercise the exact replay target changes around a rectangular depth draw.
// Synthetic fragments replace only the engine's batch callback.
static void drawHero(ID3D12GraphicsCommandList* gl,int x) {
    using namespace nh;
    D3D12_CPU_DESCRIPTOR_HANDLE ds[2]{};
    for(int t=0;t<2;++t){ds[t]=dsvH->GetCPUDescriptorHandleForHeapStart();ds[t].ptr+=t*dsvStep;}
    int nrt=0;D3D12_CPU_DESCRIPTOR_HANDLE*rt=nullptr;
    u8 *local=nullptr;u8** tl_view=&local;void**obj2=nullptr;u8**r2=nullptr;
    auto draw=[&](void**,u8**){
        int t=local==camA2?1:0;
        D3D12_RECT r{x,2,x+7,26};
        gl->ClearDepthStencilView(ds[t],D3D12_CLEAR_FLAG_DEPTH,t?.25f:.5f,0,1,&r);
    };
''' +block(hero,'    {   for (int t = layerAtArm ?', '    tl_in = 0;') +r'''
    gl->OMSetRenderTargets(0,nullptr,FALSE,nullptr);
}
// Optional DLSS bias reads the very same depth twin before publication.
// The engine's NGX parameter callbacks are represented by two typed slots.
namespace hbm {
struct Tok{bool set=false;ID3D12Resource*was=nullptr;};
static void logf(const char*,...){}
static bool readable(const void*p,size_t){return p!=nullptr;}
''' +block(bias,'static std::atomic<int> mode', 'static void loadCfg()')+r'''
''' +block(bias,'static bool tex(ID3D12Resource', 'static void log10s()')+r'''
}
struct Params{
    void**vt;
    ID3D12Resource *z=nullptr,*mask=nullptr,*mv=nullptr;
    static int get(void*p,const char*key,ID3D12Resource**r){
        Params&t=*static_cast<Params*>(p);
        *r=!strcmp(key,hbm::kName)?t.mask:!strcmp(key,"Depth")?t.z:!strcmp(key,"MotionVectors")?t.mv:nullptr;return *r?1:0;
    }
    static void set(void*p,const char*key,ID3D12Resource*r){
        assert(!strcmp(key,hbm::kName));static_cast<Params*>(p)->mask=r;
    }
};
int main(){
    testScratch();testGrid();testPhase();
    ComPtr<ID3D12Debug> debug;
    if(SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug))))debug->EnableDebugLayer();
    ComPtr<ID3D12Device> d;check(D3D12CreateDevice(nullptr,D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&d)));
    auto*dev=d.Get();ComPtr<ID3D12InfoQueue> info;d.As(&info);
    D3D12_COMMAND_QUEUE_DESC desc{};ComPtr<ID3D12CommandQueue> engine,present;
    check(d->CreateCommandQueue(&desc,IID_PPV_ARGS(&engine)));
    check(d->CreateCommandQueue(&desc,IID_PPV_ARGS(&present)));
    auto*q=present.Get();
    swapchain_queue::ProducerOrder producerOrder;assert(producerOrder.configure(engine.Get(),dev));
    struct List {
        ComPtr<ID3D12CommandAllocator>alloc;ComPtr<ID3D12GraphicsCommandList> work;
        void make(ID3D12Device*d){
            check(d->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&alloc)));
            check(d->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,alloc.Get(),nullptr,IID_PPV_ARGS(&work)));
        }
        void reset(){check(alloc->Reset());check(work->Reset(alloc.Get(),nullptr));}
        void execute(ID3D12CommandQueue*queue){
            ID3D12CommandList* lists[]={work.Get()};queue->ExecuteCommandLists(1,lists);
        }
    } game,host,batch;
    game.make(dev);host.make(dev);batch.make(dev);
    ComPtr<ID3D12Fence> hostDone,done;
    check(d->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&hostDone)));
    check(d->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&done)));
    HANDLE wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);assert(wake);
    u64 serial=0;
    auto drain=[&]{
        check(engine->Signal(done.Get(),++serial));
        check(done->SetEventOnCompletion(serial,wake));
        assert(WaitForSingleObject(wake,8000)==WAIT_OBJECT_0);
        check(d->GetDeviceRemovedReason());
    };
    D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC td{};td.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;td.Width=dep::sw;td.Height=dep::sh;
    td.DepthOrArraySize=1;td.MipLevels=1;td.SampleDesc.Count=1;
    td.Format=DXGI_FORMAT_R32G8X24_TYPELESS;td.Flags=D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
    ComPtr<ID3D12Resource> scene,depth,layer[GV_LAYCOUNT],readback;
    check(d->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&td,D3D12_RESOURCE_STATE_DEPTH_WRITE,nullptr,IID_PPV_ARGS(&scene)));
    nh::twDesc={};assert(nh::makeTwins(dev,scene->GetDesc()));assert(nh::clearPending);
    auto alias=scene->GetDesc();alias.Format=DXGI_FORMAT_D32_FLOAT_S8X24_UINT;
    assert(nh::matchesTwin(alias));
    alias.Format=DXGI_FORMAT_R32_TYPELESS;assert(!nh::matchesTwin(alias));
    D3D12_DESCRIPTOR_HEAP_DESC hd{};hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_DSV;hd.NumDescriptors=1;
    ComPtr<ID3D12DescriptorHeap>dsv;check(d->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&dsv)));
    D3D12_DEPTH_STENCIL_VIEW_DESC vd{};vd.Format=DXGI_FORMAT_D32_FLOAT_S8X24_UINT;vd.ViewDimension=D3D12_DSV_DIMENSION_TEXTURE2D;
    const auto sceneDsv=dsv->GetCPUDescriptorHandleForHeapStart();
    d->CreateDepthStencilView(scene.Get(),&vd,sceneDsv);
    td.Format=DXGI_FORMAT_R32_TYPELESS;
    td.Flags=D3D12_RESOURCE_FLAGS(D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS|D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS);
    check(d->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&td,D3D12_RESOURCE_STATE_COMMON,nullptr,IID_PPV_ARGS(&depth)));
    dep::scratch=depth.Get();
    u64 bytes=0;D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp[2]{};
    d->GetCopyableFootprints(&td,0,1,0,fp,nullptr,nullptr,&bytes);
    td.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
    for(int i=0;i<GV_LAYCOUNT;++i){
        check(d->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_SHARED,&td,D3D12_RESOURCE_STATE_COMMON,nullptr,IID_PPV_ARGS(&layer[i])));
        ob::lay[i]=layer[i].Get();
    }
    d->GetCopyableFootprints(&td,0,1,(bytes+511u)&~511ull,fp+1,nullptr,nullptr,&bytes);
    hp.Type=D3D12_HEAP_TYPE_READBACK;td={};td.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
    td.Width=fp[1].Offset+u64(fp[1].Footprint.RowPitch)*dep::sh;
    td.Height=1;td.DepthOrArraySize=1;td.MipLevels=1;td.SampleDesc.Count=1;td.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    check(d->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&td,D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&readback)));
    S->texGen=3;
    nh::clearSkipped(dev,engine.Get(),1);assert(!nh::clearPending);
    auto*gl=game.work.Get();auto*cl=host.work.Get();
    int samples=0,shown=0,rejected=0,skips=0,biasPixels=0;
    void* vt[16]{};vt[1]=reinterpret_cast<void*>(Params::set);vt[9]=reinterpret_cast<void*>(Params::get);
    Params params{vt,scene.Get(),nullptr};
    ComPtr<ID3D12CommandAllocator> computeAlloc;ComPtr<ID3D12GraphicsCommandList> compute;
    check(d->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_COMPUTE,IID_PPV_ARGS(&computeAlloc)));
    check(d->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_COMPUTE,computeAlloc.Get(),nullptr,IID_PPV_ARGS(&compute)));
    hbm::mode=1;assert(!hbm::before(compute.Get(),&params,0,false).set&&!params.mask);
    check(compute->Close());
    ComPtr<ID3D12Resource> biasRead;
    check(d->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&td,D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&biasRead)));
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT biasFp{};
    ComPtr<ID3D12Resource> vectors,wrongSize;
    D3D12_HEAP_PROPERTIES defaultHeap{};defaultHeap.Type=D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC motion{};motion.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    motion.Width=dep::sw;motion.Height=dep::sh;motion.SampleDesc.Count=1;motion.MipLevels=motion.DepthOrArraySize=1;
    motion.Format=DXGI_FORMAT_R16G16_FLOAT;motion.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    constexpr auto sample=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    check(d->CreateCommittedResource(&defaultHeap,D3D12_HEAP_FLAG_NONE,&motion,sample,nullptr,IID_PPV_ARGS(&vectors)));
    motion.Width/=2;
    check(d->CreateCommittedResource(&defaultHeap,D3D12_HEAP_FLAG_NONE,&motion,sample,nullptr,IID_PPV_ARGS(&wrongSize)));
    D3D12_DESCRIPTOR_HEAP_DESC colors{};colors.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;colors.NumDescriptors=1;
    ComPtr<ID3D12DescriptorHeap> views;check(d->CreateDescriptorHeap(&colors,IID_PPV_ARGS(&views)));
    auto target=views->GetCPUDescriptorHandleForHeapStart();d->CreateRenderTargetView(vectors.Get(),nullptr,target);
    struct Old{u32 frame,epoch,cut;int x,phase;float dx,dy;bool valid;};
    Old old[2]{};
    int trailFrames=0,resetFrames=0,trailPixels=0,uncorrected=0;
    auto run=[&](u32 frame,bool native,bool held,bool valid,bool discard,bool dump,bool stats,bool toggle,int trial=-1){
        const int x=3+int(frame%6)*11;
        const int e=frame&1;auto&last=old[e];const bool trail=trial>=0;
        const bool control=trial==40,calibrated=trial!=12&&trial!=28,correctSize=trial!=16,fixed=trial==20;
        const bool own=trail&&trial!=23;
        const float dx=(frame&2)?.4f:-.4f,dy=(frame&2)?-.4f:.4f;
        const int vx=trial>=8?2:0,vy=trial>=8?-1:0;
        const int phase=e^(trial==31);
        const u32 cut=trial>=6?11:9;
        g_cur.epoch=trial>=10?21:20;g_cur.phase=phase;S->afwDebug=fixed?16:0;
        g_afwCuts.note(frame,g_cur.epoch,phase,cut);
        if(trial!=12)g_afwCuts.raster(frame,g_cur.epoch,phase,dx*2.f/dep::sw,-dy*2.f/dep::sh,1);
        if(trial==28)g_afwCuts.raster(frame,g_cur.epoch,phase,0,0,1);
        const bool ready=calibrated && !fixed && !control;
        const bool use=own && ready && correctSize && last.valid && frame-last.frame==2 &&
            last.epoch==g_cur.epoch && last.cut==cut && last.phase==phase;
        if(trail){if(use)++trailFrames;else ++resetFrames;}
        nh::on=native;nh::mask=1;nh::arm(frame);nh::eyeA=frame&1;nh::eyeB=1-nh::eyeA;
        if(toggle)nh::on=!native;
        const bool split=!trail && (frame&4);
        // Record and execute a second worker list. Both draw sets must
        // survive, independent of their CPU command-recording order.
        if(split)drawHero(batch.work.Get(),x+8);
        drawHero(gl,x);nh::repFrame=frame;
        if(split){check(batch.work->Close());batch.execute(engine.Get());}
        gl->ClearDepthStencilView(sceneDsv,D3D12_CLEAR_FLAG_DEPTH,.125f,0,0,nullptr);
        trans::barrier(gl,scene.Get(),D3D12_RESOURCE_STATE_DEPTH_WRITE,D3D12_RESOURCE_STATE_COPY_SOURCE);
        ID3D12Resource*dr=scene.Get();ID3D12Resource*scratch=dep::scratch;
        std::atomic<int>g_afw{1};
''' +next(line for line in game.splitlines() if line.startswith('    D3D12_TEXTURE_COPY_LOCATION dst{scratch,'))+'\n'+block(game,'    const bool explicitGuide=g_zPhase', '    nearM=currentNear;')+r'''
        trans::barrier(gl,scene.Get(),D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_DEPTH_WRITE);
        g_stFrame=frame;g_zSF=false;
        hbm::mode=trail?(control?5:2):(frame%3==0)?0:1;
        if(trail){
            float uv[4]={float(vx)/dep::sw,float(vy)/dep::sh,0,0};
            trans::barrier(gl,vectors.Get(),sample,D3D12_RESOURCE_STATE_RENDER_TARGET);
            gl->ClearRenderTargetView(target,uv,0,nullptr);
            trans::barrier(gl,vectors.Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,sample);
        }
        params.mv=correctSize?vectors.Get():wrongSize.Get();
        trans::barrier(gl,scene.Get(),D3D12_RESOURCE_STATE_DEPTH_WRITE,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        const auto bias=hbm::before(gl,&params,nh::eyeA,own);
        assert(bias.set==(hbm::mode!=0));
        if(bias.set){
            assert(params.mask!=nullptr);
            const auto desc=params.mask->GetDesc();
            d->GetCopyableFootprints(&desc,0,1,0,&biasFp,nullptr,nullptr,nullptr);
            const auto read=hbm::maskSt[nh::eyeA];
            trans::barrier(gl,params.mask,read,D3D12_RESOURCE_STATE_COPY_SOURCE);
            D3D12_TEXTURE_COPY_LOCATION m{},b{};m.pResource=params.mask;b.pResource=biasRead.Get();
            b.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;b.PlacedFootprint=biasFp;
            gl->CopyTextureRegion(&b,0,0,0,&m,nullptr);
            trans::barrier(gl,params.mask,D3D12_RESOURCE_STATE_COPY_SOURCE,read);
        }
        hbm::after(&params,bias);assert(!params.mask);
        trans::barrier(gl,scene.Get(),D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_DEPTH_WRITE);
        check(gl->Close());game.execute(engine.Get());
        nh::dumpReq=dump?7:0;nh::statsReq=stats?1:0;
        ob::layOk=native||dump||!held;
        u64 prior[GV_LAYCOUNT]{};
        for(int i=0;i<GV_LAYCOUNT;++i){
            S->imageLease[GV_TEXCOUNT+i]=held?image_lease::token(3,image_lease::Reader):0;
            prior[i]=S->layer[i].fence;
        }
        const int idx=frame%3;
        bool nhBit=false;const int nhLi=nh::record(dev,cl,idx,frame,nh::eyeA,true,valid,nhBit,0.f);
        const bool accepted=valid && (!(native||dump)||!held);
        assert(accepted==nhBit);
        assert((nhLi>=0)==(native && accepted));
        assert(nh::clearedFor.load()!=frame);
        if(held || (!native && !dump)){
            for(int i=0;i<GV_LAYCOUNT;++i){
                assert(prior[i]==S->layer[i].fence);
                assert(S->imageLease[GV_TEXCOUNT+i]==(held?image_lease::token(3,image_lease::Reader):0));
            }
        }
        auto copy=[&](ID3D12Resource* r,int which){
            D3D12_TEXTURE_COPY_LOCATION a{},b{};
            a.pResource=r;b.pResource=readback.Get();b.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            b.PlacedFootprint=fp[which];
            cl->CopyTextureRegion(&b,0,0,0,&a,nullptr);
        };
        if(accepted){copy(scratch,0);if(nhLi>=0)copy(ob::lay[nhLi],1);}
        check(cl->Close());
        if(accepted&&!discard){
            check(producerOrder.before(q));
            host.execute(q);nh::submitted(frame,nhLi);
            check(q->Signal(hostDone.Get(),frame));check(producerOrder.after(q,hostDone.Get(),frame));
            nh::commit(nhLi,frame,frame);
            if(nhLi>=0)assert(S->layer[nhLi].fence==frame);
            ++shown;
        }else{
            if(accepted)nh::discardRecord();
            assert(!nh::dumpRb);
            if(dump)assert(nh::dumpReq==7);
            if(!accepted)++rejected;else ++skips;
        }
        nh::clearSkipped(dev,producerOrder.producer,frame);
        assert(nh::clearedFor==frame&&!nh::clearPending);
        drain();
        if(bias.set){
            u8*p=nullptr;check(biasRead->Map(0,nullptr,(void**)&p));
            for(u32 y=0;y<dep::sh;++y)for(int col=0;col<int(dep::sw);++col){
                const bool in=((col>=x&&col<x+7)||(split&&col>=x+8&&col<x+15))&&y>=2&&y<26;
                const int px=int(std::floor(col+.5f-vx+last.dx-dx));
                const int py=int(std::floor(y+.5f-vy+last.dy-dy));
                const bool previous=use&&px>=last.x&&px<last.x+7&&py>=2&&py<26;
                const bool naive=use&&col-vx>=last.x&&col-vx<last.x+7&&int(y)-vy>=2&&int(y)-vy<26;
                if(previous&&!in)++trailPixels;
                uncorrected+=int((previous||in)!=(naive||in));
                assert(p[y*biasFp.Footprint.RowPitch+col]==(in||previous||control?255:0));++biasPixels;
            }
            biasRead->Unmap(0,nullptr);
        }
        if(accepted&&!discard){
            u8* p=nullptr;check(readback->Map(0,nullptr,(void**)&p));
            for(u32 y=0;y<dep::sh;++y){
                const auto *row=(const u32*)(p+fp[0].Offset+y*fp[0].Footprint.RowPitch);
                const auto *lay=(const uint16_t*)(p+fp[1].Offset+y*fp[1].Footprint.RowPitch);
                for(u32 col=0;col<dep::sw;++col){
                    const bool in=((int(col)>=x&&int(col)<x+7)||(split&&int(col)>=x+8&&int(col)<x+15))&&y>=2&&y<26;
                    assert(row[col]==(in?0x3e800020u:0x3e000000u));
                    if(nhLi>=0)assert(lay[col*4]==(in?0x3800u:0u));
                    ++samples;
                }
            }
            readback->Unmap(0,nullptr);
            if(stats||dump){
                assert(nh::dumpRb && nh::dumpFence==frame);
                assert(nh::dumpStats==!dump);
                if(dump&&!native){
                    u8*p=nullptr;check(nh::dumpRb->Map(0,nullptr,(void**)&p));
                    for(u32 y=0;y<dep::sh;++y){
                        const auto*row=(uint16_t*)(p+nh::dfL.Offset+y*nh::dfL.Footprint.RowPitch);
                        for(u32 col=0;col<dep::sw;++col)assert(row[4*col]==0);
                    }
                    nh::dumpRb->Unmap(0,nullptr);
                }
                nh::dumpRb->Release();nh::dumpRb=nullptr;nh::dumpFence=0;
            }
        }
        last={frame,g_cur.epoch,cut,x,phase,dx,dy,trail&&ready};
        if(split)batch.reset();game.reset();host.reset();
    };
    for(u32 i=0;i<64;++i) {
        const int mode=i%8;
        run(i+2,mode==1||mode==2||mode==3||mode==6,
            mode==0||mode==2||mode==7,mode!=3,mode==4,
            mode==4||mode==5,mode==7,(i/8)&1);
    }
    for(int trial=0;trial<52;++trial)
        run(70+trial+(trial>=36?2:0),false,true,true,false,false,false,false,trial);
    assert(trailFrames && resetFrames && trailPixels && uncorrected);
    printf("AFW mask trails: %d eligible, %d rejected, %d trail pixels, %d old phase errors\n",
        trailFrames,resetFrames,trailPixels,uncorrected);
    assert(skips && rejected && shown && biasPixels);
    printf("DLSS bias: %d pixels matched, non-DIRECT list rejected\n",biasPixels);
    producerOrder.clear();CloseHandle(wake);
    if(info)for(UINT64 i=0;i<info->GetNumStoredMessages();++i){
        SIZE_T n=0;info->GetMessage(i,nullptr,&n);
        auto*m=(D3D12_MESSAGE*)std::malloc(n);check(info->GetMessage(i,m,&n));
        if(m->Severity<=D3D12_MESSAGE_SEVERITY_ERROR){puts(m->pDescription);return 1;}
        std::free(m);
    }
    printf("AFW two queues, %d captures, %d refused, %d discarded lists, %d pixels matched. D3D12 debug %s\n",
        shown,rejected,skips,samples,info?"active":"unavailable");
}
'''
cpp=args.output/'afw_mask.cpp'
exe=cpp.with_suffix('.exe')
cpp.write_text(code,encoding='utf8')
cc=args.compiler/'clang++.exe' if args.compiler.is_dir() else args.compiler
subprocess.run([cc,'-std=c++17','-O2','-static',cpp,'-I'+str(src),'-I'+str(root/'deps/minhook/include'),
    '-ld3d12','-ldxgi','-luuid','-o',exe],check=True)
subprocess.run([exe],check=True)

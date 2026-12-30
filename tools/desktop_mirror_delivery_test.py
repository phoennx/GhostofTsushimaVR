"""Replay desktop fallbacks and private target allocation on a real offscreen D3D12 queue."""
import argparse
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
args = argparse.ArgumentParser(description=__doc__)
args.add_argument("--compiler", required=True, type=Path)
args.add_argument("--output", required=True, type=Path)
options = args.parse_args()
options.output.mkdir(parents=True, exist_ok=True)
sources = root / "mod/src"
game = (sources / "gotvr.cpp").read_text()
host = (sources / "host.cpp").read_text()
spectator = (sources / "spectator_host.h").read_text()
gpu = (root / "tools/spectator_mirror_gpu_test.cpp").read_text()
def section(text, begin, end):
    start = text.index(begin)
    return text[start:text.index(end, start)]
# Exercise the production fallback and allocation functions. Stand-ins supply
# packet flags, the native swapchain index and the optional desktop exchange.
replay = section(game, "static void replayDesktop(", "static void copyFrame(")
allocations = section(spectator, "static bool texture(", "// Resample only the eyes")
staging = section(spectator, "static void captureEyes(", "static bool readyExchange(")
assert "texture(" not in staging and "Create" not in staging and "->Wait(" not in staging
assert "capturedRequest" in staging and "if(!space)return" in staging and "dst.hmdFence>done" in staging
assert "if(!acquired[e]" in staging and "native_candidate::same(dst.source,s.source)" in staging
assert "captureAllocator.prepare" in section(spectator,"static void publish(","const DWORD host=")
assert "if(fresh&&ready)copyFrame(frame,&drawn)" in game and "if(!drawn)replayDesktop(frame)" in game
assert "g_cfg.mirrorWide" in replay and "swapchain_queue::sameObject(verified.Get(),q)" in replay
assert not any(token in replay for token in ("imageLease","nativePairWrite","borrowed_images","->Wait(","WaitForSingleObject","g_ring","producerOrder.before"))
assert "useGame&&gameFresh&&!presentationHold&&!fgRepeat&&!first_steps_host::room.active" in section(host,"spectator_host::captureEyes(","submitCl();")
# Only the optional timestamp marker may separate capture from submission.
# Keep the tail explicit so a mirror wait or new copy still fails this check.
queue_tail = section(host, "spectator_host::captureEyes(", "submitCl();")
assert "".join(queue_tail.split()) == (
    "spectator_host::captureEyes(c,pick,acq,afwA,mirrorFlat,"
    "useGame&&gameFresh&&!presentationHold&&!fgRepeat&&!first_steps_host::room.active,displayOrigin);"
    "constintheadsetSlot=ring;"
    "constboolafwListMarked=afwA>=0&&afw_trace::tailProbe.due(frameWaitDone)&&"
    "afw::trace[1-afwA].success&&!afw::trace[1-afwA].reused&&"
    "afw_trace::tailProbe.mark(c,headsetSlot);constboolheadsetListQueued="
)
assert "pick[0].ticket==pick[1].ticket" in spectator and "pick[0].imgFrame==pick[1].imgFrame" in spectator
assert "!S->afwOn&&" in spectator and "k.fa==fresh.fence" in spectator
prefix = gpu[:gpu.index("static bool nearShape")].replace('../mod/src/spectator_gpu.h','spectator_gpu.h')
cpp = prefix + r'''
#include "spectator_exchange.h"
#include "desktop_mirror.h"
#include "swapchain_queue.h"
#include <atomic>
using u32=uint32_t;using u64=uint64_t;
using Microsoft::WRL::ComPtr;
static ID3D12Device* dev=nullptr;static ID3D12CommandQueue* q=nullptr;static ID3D12Fence* fence=nullptr;static u64 fenceVal=0;
static DWORD foreground=0;static std::atomic<unsigned> allocationsOnFrame{0},allocationsOnWorker{0};
static constexpr unsigned GV_TEXCOUNT=6,GV_SLOT_FLAT=2,GV_SLOT_THEATER=4;
static const unsigned W=64,H=64;static constexpr DXGI_FORMAT F=DXGI_FORMAT_R8G8B8A8_UNORM;
static ID3D12Resource* tex[6]{};struct Shared{LONG texGen=3;unsigned afwDebug=0;} shared,*S=&shared;
static bool g_recordSingleEye=false;
struct Settings {int xr=4;bool mirrorWide=true,mirrorLeft=true;} g_cfg;
static bool ready=true,g_refValid=true,g_playFlat=false,g_afwFixedEye=false;
static bool g_zSF=true;static std::atomic<bool> g_zLive{true},g_flatRender{false},g_afw{false};
static std::atomic<u32> g_renderEpoch{7},g_consumedLocalOrigin{2};static std::atomic<u64> c_engineCuts{23};
namespace ui{static u32 flags=0;static u32 flagsOf(u32){return flags;}}
static swapchain_queue::ProducerOrder producerOrder;
struct MockSwap {ID3D12Resource* bb=nullptr;UINT index=0;UINT GetCurrentBackBufferIndex(){return index;}
    HRESULT GetBuffer(UINT,REFIID iid,void** res){return bb->QueryInterface(iid,res);}} swap,*sc=&swap;
static bool visible=true;static bool mirrorWindow(spectator::Request& r,float& aspect,u32 epoch,u32 origin){
    aspect=16.f/9;r={W,H,F,epoch,origin,(g_cfg.mirrorLeft?0:1)|(g_recordSingleEye?2:0)};return visible;}
namespace spectator_game {static ID3D12Resource* current=nullptr;
    struct Read {ID3D12Resource* texture=nullptr;void submitting(u64){}void complete(u64){}};
    static void choose(Read& r,ID3D12Device*,const spectator::Request&,u32,u32,u64,bool){r.texture=current;}}
''' + section(game,"struct MirrorEye {","static u64 fenceVal") + replay + r'''
namespace native_candidate {
''' + section((sources/"native_candidate_lease.h").read_text(), "struct Snapshot {", "inline bool read(") + section((sources/"native_candidate_lease.h").read_text(), "inline bool same(", "// Independent-eye") + r'''
}
struct Shown {bool valid=false;native_candidate::Snapshot source{};};
static ID3D12Fence* ownFence=nullptr;
''' + section(spectator,"struct Capture {","static bool texture(") + r'''
''' + allocations.replace("D3D12_HEAP_PROPERTIES hp{};",
       "if(GetCurrentThreadId()==foreground)++allocationsOnFrame;else ++allocationsOnWorker; D3D12_HEAP_PROPERTIES hp{};", 1) + r'''
int main(){
    Gpu g;foreground=GetCurrentThreadId();dev=g.dev.Get();q=g.queue.Get();producerOrder.producer=q;
    ComPtr<ID3D12Fence> published;HR(dev->CreateFence(1,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&published)));
    fence=published.Get();fenceVal=1;
    auto testAllocation=[&](unsigned w,unsigned h,u64 completed){
        wanted[0]={{w,h},F};wanted[1]={{w,h},F};
        for(int i=0;i<2000;++i){
            captureAllocator.prepare(F,completed);
            if(matches(captures[0].color.Get(),wanted[0])&&matches(captures[1].color.Get(),wanted[1]))return;
            Sleep(1);
        }
        check(false,"private allocation completes");
    };
    testAllocation(96,54,1);
    auto first=captures[0].color;captures[0].hmdFence=19;wanted[0]={{128,72},F};wanted[1]=wanted[0];
    captureAllocator.prepare(F,18);
    for(int i=0;i<2000&&captureAllocator.pending&&!captureAllocator.pending->finished.load();++i)Sleep(1);
    check(captureAllocator.pending&&captureAllocator.pending->finished.load(),"resize finishes on worker");
    captureAllocator.prepare(F,18);check(captures[0].color.Get()==first.Get(),"unfinished headset reference preserves original size");
    testAllocation(128,72,19);check(captures[0].color.Get()!=first.Get(),"safe resize replaces old resources");
    check(allocationsOnFrame==0&&allocationsOnWorker==8,"all eight color/depth allocations use a worker");
    auto back=g.texture(W,H,F,nullptr);swap.bb=back.Get();HR(back->SetPrivateDataInterface(swapchain_queue::queueKey,q));
    trans(g.cmd.Get(),back.Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_PRESENT);
    Byte4 ids[3]={{225,12,36,255},{9,32,211,255},{14,185,41,255}};
    ComPtr<ID3D12Resource> scenes[3];for(unsigned i=0;i<3;++i){
        std::vector<Byte4> pixels(W*H,ids[i]);scenes[i]=g.texture(W,H,F,pixels.data());
        trans(g.cmd.Get(),scenes[i].Get(),D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COMMON);
    }
    tex[0]=scenes[0].Get();tex[3]=scenes[1].Get();g.submit();u32 frame=40;unsigned cases=0;
    auto mark=[&](int e,int ageMs=0,int oldFrames=0){mirrorEye[e]={u32(3*e),3,1.f,{7,2,u32(frame-oldFrames),23,GetTickCount64()-ageMs},1};mirrorTextureWrites[3*e]=1;};
    auto show=[&](int rawEye,int expected,const char* test){
        trans(g.cmd.Get(),scenes[rawEye].Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_COPY_SOURCE);
        trans(g.cmd.Get(),back.Get(),D3D12_RESOURCE_STATE_PRESENT,D3D12_RESOURCE_STATE_COPY_DEST);
        g.cmd->CopyResource(back.Get(),scenes[rawEye].Get());
        trans(g.cmd.Get(),scenes[rawEye].Get(),D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_COMMON);
        trans(g.cmd.Get(),back.Get(),D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_PRESENT);g.submit();
        replayDesktop(frame);
        trans(g.cmd.Get(),back.Get(),D3D12_RESOURCE_STATE_PRESENT,D3D12_RESOURCE_STATE_RENDER_TARGET);
        auto pixels=g.read(back.Get());check(pixels[H/2*W+W/2]==ids[expected],test);
        trans(g.cmd.Get(),back.Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_PRESENT);g.submit();++cases;++frame;
    };
    for(int pref=0;pref<2;++pref){
        g_cfg.mirrorLeft=pref==0;mark(pref);mirrorEye[1-pref]={};
        for(int i=0;i<8;++i)show(i&1,pref,"AER/native alternation on a skipped presentation uses only preferred eye");
        g_afw=true;g_afwFixedEye=false;mark(pref);
        for(int i=0;i<6;++i)show(i&1,pref,"alternating-source AFW stays on configured recording eye");
        g_afw=false;spectator_game::current=scenes[2].Get();
        for(int i=0;i<5;++i)show(i&1,2,"completed center composition survives missed producer/held pair");
        spectator_game::current=nullptr;
        mark(pref,450,30);mark(1-pref,450,30);show(1-pref,pref,"continued same-view starvation holds preferred even past normal age");
        mark(1-pref);show(pref,1-pref,"only live remaining source takes over");
    }
    g_recordSingleEye=true;
    for(int pref=0;pref<=1;++pref){
        g_cfg.mirrorLeft=pref==0;mark(pref,500,31);mark(1-pref);
        show(1-pref,pref,"recording keeps selected eye across replay when other eye is fresher");
        mirrorEye[pref]={};show(pref,pref,"no wrong-eye replay when selected slot is retired");
    }
    g_recordSingleEye=false;
    g_afw=true;g_afwFixedEye=true;g_cfg.mirrorLeft=false;mark(0);show(1,0,"fixed-eye AFW source remains left");
    g_afw=g_afwFixedEye=false;g_cfg.mirrorLeft=true;mark(0);
    ui::flags=GV_SLOT_THEATER;show(1,1,"theatre draws its native screen");ui::flags=0;
    g_flatRender=true;show(1,1,"flat menu preserves game back buffer");g_flatRender=false;
    ++g_renderEpoch;show(1,1,"no spatial leftovers after an epoch change");--g_renderEpoch;
    ++g_consumedLocalOrigin;show(1,1,"no spatial leftovers after recenter");--g_consumedLocalOrigin;
    ++c_engineCuts;show(1,1,"no spatial leftovers after a camera cut");--c_engineCuts;
    ++S->texGen;show(1,1,"resized generation drops stale source");--S->texGen;
    visible=false;show(1,1,"no drawing for minimized desktop");visible=true;
    HR(back->SetPrivateDataInterface(swapchain_queue::queueKey,nullptr));show(1,1,"unknown queue has no desktop GPU writes");
    HR(back->SetPrivateDataInterface(swapchain_queue::queueKey,q));mirrorEye[0]=mirrorEye[1]={};mark(1);
    show(0,1,"right-only image before first left");mirrorEye[1]={};show(0,0,"no cached world at startup");
    spectator_game::current=scenes[2].Get();
    show(1,2,"final compositor image still owns desktop when both eye ring slots are missing");
    spectator_game::current=nullptr;
    mark(0);mark(1);mirrorTextureWrites[0]=2;
    show(0,1,"a reused preferred-eye slot cannot be replayed under its old identity");
    // Queue the maximum real DXGI render-ahead with *unfinished* optional
    // desktop commands. None may wait for that queue or leak its raw eye.
    mark(0);constexpr unsigned maxAhead=desktop_mirror::replaySlots;
    std::array<ComPtr<ID3D12Resource>,maxAhead> ahead;
    for(unsigned j=0;j<maxAhead;++j){
        ahead[j]=g.texture(W,H,F,nullptr);HR(ahead[j]->SetPrivateDataInterface(swapchain_queue::queueKey,q));
        trans(g.cmd.Get(),ahead[j].Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_DEST);
        trans(g.cmd.Get(),scenes[1].Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_COPY_SOURCE);
        g.cmd->CopyResource(ahead[j].Get(),scenes[1].Get());
        trans(g.cmd.Get(),scenes[1].Get(),D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_COMMON);
        trans(g.cmd.Get(),ahead[j].Get(),D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_PRESENT);
    }
    g.submit();ComPtr<ID3D12Fence> gate;HR(dev->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&gate)));
    HR(q->Wait(gate.Get(),1));const auto beforeQueue=fenceVal;
    const auto eyeSignal=++fenceVal;HR(q->Signal(fence,eyeSignal));
    mirrorEye[0].written=mirrorTextureWrites[0]=eyeSignal;
    for(unsigned j=0;j<maxAhead;++j){swap.bb=ahead[j].Get();replayDesktop(frame++);}
    const bool queued=fenceVal==eyeSignal+maxAhead&&fence->GetCompletedValue()==beforeQueue;
    HR(gate->Signal(1));g.submit();
    check(queued,"pending eye on the same ordered queue feeds all sixteen monitor presents");
    for(auto& queued:ahead){
        trans(g.cmd.Get(),queued.Get(),D3D12_RESOURCE_STATE_PRESENT,D3D12_RESOURCE_STATE_RENDER_TARGET);
        auto pixels=g.read(queued.Get());check(pixels[H/2*W+W/2]==ids[0],"whole pending queue retained selected eye");++cases;
    }
    check(spectator::newestEye(0,false,true,0,8)==1&&spectator::newestEye(0,true,true,2,8)==1,"a stale left never classifies live right as flat");
    for(int pref=0;pref<2;++pref){
        check(singleEye(1-pref,pref,false,true,true)<0,"brief missing stereo pair preserves centered view");
        check(singleEye(1-pref,pref,true,false,true)==pref,"native fallback has a valid preferred view");
        check(singleEye(1-pref,pref,false,false,true)<0,"no opposite-eye replacement during transient preferred starvation");
        check(singleEye(1-pref,pref,false,false,false)==1-pref,"genuinely exclusive opposite source remains visible");
    }
    spectator::ViewStamp wrap{1,8,UINT32_MAX-1,9,10};
    check(wrap.recent(1,8,1,9,43,3,50)&&!wrap.recent(1,8,2,9,43,3,50)&&!wrap.recent(1,9,1,9,43,3,50),"frame wrap, age and origin");
    // A new private pair can be queued every frame just before xrEndFrame.
    // Deliberately keep that GPU work pending until both desktop reads are queued.
    ComPtr<ID3D12Fence> copyTimeline,release;
    HR(dev->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&copyTimeline)));
    HR(dev->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&release)));
    ownFence=copyTimeline.Get();
    ComPtr<ID3D12Resource> recorded[2];
    for(unsigned eye=0;eye<2;++eye){
        captures[eye].color=g.texture(W,H,F,nullptr);recorded[eye]=g.texture(W,H,F,nullptr);
    }
    g.submit();
    unsigned usablePairs=0;
    for(unsigned tick=1;tick<=6;++tick){
        ComPtr<ID3D12CommandAllocator> allocator;
        HR(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator)));
        ComPtr<ID3D12GraphicsCommandList> stage,record;
        HR(dev->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),nullptr,IID_PPV_ARGS(&stage)));
        Shown live[2]{};
        for(unsigned eye=0;eye<2;++eye){
            const unsigned color=(tick+eye)%3;
            auto* src=scenes[color].Get();auto* dst=captures[eye].color.Get();
            trans(stage.Get(),src,D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_COPY_SOURCE);
            trans(stage.Get(),dst,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_DEST);
            stage->CopyResource(dst,src);
            trans(stage.Get(),dst,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_RENDER_TARGET);
            trans(stage.Get(),src,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_COMMON);
            live[eye].valid=true;live[eye].source.eye=eye;live[eye].source.frame=tick;
            captures[eye].source=live[eye].source;captures[eye].hmdFence=tick;captures[eye].submitted=false;
            check(!native(live[eye]).color.tex,"unsubmitted private image is unavailable");
        }
        HR(stage->Close());HR(q->Wait(release.Get(),tick));
        HR(dev->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),nullptr,IID_PPV_ARGS(&record)));
        ID3D12CommandList* staged[]={stage.Get()};q->ExecuteCommandLists(1,staged);
        HR(q->Signal(ownFence,tick));
        captureSubmitted(tick+1,true);captureSubmitted(tick,false);
        check(!native(live[0]).color.tex&&!native(live[1]).color.tex,"unrelated or failed submission cannot publish");
        captureSubmitted(tick,true);
        check(ownFence->GetCompletedValue()==tick-1,"private images genuinely in flight");
        const auto left=native(live[0]),right=native(live[1]);
        auto wrong=live[0];++wrong.source.frame;
        check(!native(wrong).color.tex,"wrong frame never borrows a pending private capture");
        if(left.color.tex&&right.color.tex){
            ++usablePairs;
            for(unsigned eye=0;eye<2;++eye){
                auto* src=eye?right.color.tex:left.color.tex;auto* dst=recorded[eye].Get();
                trans(record.Get(),src,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE);
                trans(record.Get(),dst,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_DEST);
                record->CopyResource(dst,src);
                trans(record.Get(),src,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_RENDER_TARGET);
                trans(record.Get(),dst,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_RENDER_TARGET);
            }
        }
        HR(record->Close());ID3D12CommandList* recordedLists[]={record.Get()};q->ExecuteCommandLists(1,recordedLists);
        HR(release->Signal(tick));g.submit();
        if(left.color.tex&&right.color.tex)for(unsigned eye=0;eye<2;++eye){
            const auto pixels=g.read(recorded[eye].Get());
            check(std::all_of(pixels.begin(),pixels.end(),[&](const Byte4& p){return p==ids[(tick+eye)%3];}),
                  "both eyes read this frame's pixels in queue order");
        }
    }
    std::printf("Private stereo pairs usable while GPU completion lagged by one frame: %u/6.\n",usablePairs);
    check(usablePairs==6,"each submitted private pair is usable on the same desktop queue");
    captureAllocator.finishOnExit();
    std::printf("PASS %u actual GPU skip/replay outputs, native/AER/AFW/center/held pair/right-only/camera/invalid queue; eight first-use/resize allocations off frame thread.\n",cases);
}
'''
source = options.output / "desktop_delivery.cpp"
source.write_text(cpp)
exe = options.output / "desktop_delivery.exe"
compiler = options.compiler / "clang++.exe" if options.compiler.is_dir() else options.compiler
subprocess.run([str(compiler), "-std=c++17", "-O2", "-static", "-I"+str(sources),
                "-I"+str(root / "deps/minhook/include"), str(source), "-ld3d12", "-ldxgi", "-ldxguid", "-luuid", "-o", str(exe)], check=True)
result = subprocess.run([str(exe)], capture_output=True, text=True)
(options.output / "result.txt").write_text(result.stdout + result.stderr)
print(result.stdout + result.stderr, end="")
raise SystemExit(result.returncode)

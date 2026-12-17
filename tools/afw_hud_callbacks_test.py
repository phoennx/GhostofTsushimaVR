"""Exercise the AFW HUD render callbacks, deferred publication and stale lease rejection."""
import argparse
from pathlib import Path
import subprocess

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler',type=Path,required=True)
parser.add_argument('--out',type=Path,required=True)
a=parser.parse_args()
root=Path(__file__).resolve().parents[1]
src=root/'mod/src'
a.out.mkdir(exist_ok=True,parents=True)
cc=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
game=(src/'gotvr.cpp').read_text(encoding='utf-8')

def between(start,end,after=''):
    i=game.index(start,game.index(after))
    return game[i:game.index(end,i)]

targets=between('struct Pend { u32 frame; int k;','static std::atomic<u64> lBinds')
assign=between('    if (layerOn() && S) {','    worldMode =','static void beginPost() {')
callbacks=between('static int targetAt(u32 frame)', '// ---- 0.15.0 cinematic detector')
fade=between('    if (armFind(ctx) >= 0) { armDel(ctx);','    if (layerOn())','static u64 hP65(u8 *ctx) {')
pre=between('typedef u64 (*FnP65Post)(u8 *);','// game thread (endPost): the game has subtitle lines up')
subtitles=between('static u64 hP65Post(u8 *ctx) {','static void installSubtitles()')
movie=between('static void hMovie(void *a, void *b, void *c, void *d)','// 0.14.3 start screen')
movieNow=between('static bool movieNow() {','// Pause (0.13.0')
flat=between('static bool flatRaw()','static bool flat()')
route=between('        const u32 f=frameCtr();const int k=targetAt(f); GL *gl = fastList(ctx);','    }\n    if (liveFind(ctx)','static u64 hP65(u8 *ctx) {')
retrieve=between('    u32 afwHudGen=0;','    if (afwHudComplete && uidump::req.load())')
stamp=between('    afw_hud::Publication hudWrite;','    {   // v8: where the picture is')

t=r'''
#include "afw_hud.h"
#include "activity_ui.h"
#include "subtitle_route.h"
#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstring>
using u32=uint32_t;using u64=uint64_t;using u8=uint8_t;
static GvShared data{},*S=&data;
struct FramePkt {u32 frame=0;int eye=0;bool afwRender=true,valid=true,flat=false;};
static FramePkt g_cur{};
static u32 frameCtr(){return g_cur.frame;}
static u32 flags=GV_UI_WORLD;
alignas(16) static u8 g_base[1024]{};
constexpr int RVA_DSV_INC=0,RVA_DSV_BASE=8;
namespace wui{void publish(int,u32){}}
namespace ui{
static std::atomic<u32> shNext{0};
static std::atomic<SIZE_T> shRtv[GV_UITEX+1];
static std::atomic<int> sh[GV_UITEX+1];
static int afwHudBusy=0,afwHudRejected=0,lCopies=0,rightSkip=0;
static int engClears=0,rdFrame=0,rdClears=0;
static std::atomic<int> rdNoK{0},rdOther{0},rdBinds{0};
static std::atomic<u64> afwNullBinds{0};
static std::atomic<u8*> probeRec{};
static std::atomic<SIZE_T> engRtv{};
static std::atomic<int> clearEng{1};
static std::atomic<u32> engClearFrame{};
static int g_uiClearEng=1;
static std::atomic<u32> rbFrame[8]{};
static bool extracting=true;
bool layerOn(){return extracting;}
struct D3D12_CPU_DESCRIPTOR_HANDLE{SIZE_T ptr;};
struct GL {
    int rt=-1,clears=0,binds=0;
    void ClearRenderTargetView(D3D12_CPU_DESCRIPTOR_HANDLE h,const float *z,int,void*) {
        assert(h.ptr>0 && h.ptr<=GV_UITEX && z[0]==0 && z[3]==0);
        rt=int(h.ptr)-1;++clears;
    }
    void OMSetRenderTargets(int n,D3D12_CPU_DESCRIPTOR_HANDLE* rt0,int single,void*){
        assert(n==1 && single && rt0->ptr>0 && rt0->ptr<=GV_UITEX+1);
        rt=int(rt0->ptr)-1;++binds;
    }
} cmd;
static GL*fastList(u8* ctx){return ctx?&cmd:nullptr;}
void cineCopy(GL*,int,u32 f){rbFrame[f&7]=f;}
void cineRead(u32){}
u32 activityFlags(u32,const FramePkt&,activity_ui::Canvas&){return flags;}
afw_hud::Layout imageLayout(u32){return {};}
''' + targets + callbacks + r'''
static u8 ctx[0x3000]{},rec[64]{},att[64]{};
int begin(u32 frame,int eye=0,bool privateRT=true){
    g_cur.frame=frame;g_cur.eye=eye;g_cur.afwRender=S->afwOn!=0;
    for(int k=0;k<GV_UITEX+1;++k)shRtv[k]=k+1;
    if(!privateRT)shRtv[afw_hud::scratch]=0;
    for(auto& a:arm)a.store(nullptr);
    armN=0;
''' + assign + r'''
    probeRec=rec;
    *(u8**)(att+0x18)=rec;*(u8**)(ctx+0x2c8)=att;
    *(int*)(ctx+0x2a50)=60;
    oFlushRT=[](u8* c){c[0x340]&=~1;};
    oUI60=[](u8*)->u64{return 1;};
    armAdd(ctx);
    return kOf[frame&31].k;
}
void pass60(){
    cmd={};ctx[0x340]=1;
    hFlushRT(ctx);
    assert(hUI60(ctx)==1);
}
void pass65(){
    struct{bool ok;int eye;}cur{true,g_cur.eye};
''' + route + r'''
}
}
// Use the game's actual fade unbind, subtitle post callback and video aspect override.
namespace rsz{static u8* scObj;static std::atomic<float> ana{0};}
namespace ui{
#define GV_RVA(x) 64
struct Flag{u32 frame=0,flags=0;};
static Flag uiRing[32];
static bool subtitleDraw=false;
static int g_subsHud=1,fadeFix=0,posted=0,routed=0,movies=0,movieDraws=0;
static std::atomic<u32> post{0},lastMovie{0x80000000u};
static std::atomic<int> theaterMode{0},worldOff{0},pausedTick{0},loadingTick{0},titleTick{0};
static struct{bool theater=true;}g_ui;
static u32 uiFlagsWanted(){return flags;}
static void logf(const char*,...){}
static void oMovie(void*,void*,void*,void*){
    assert(*(float*)(rsz::scObj+0x1a8)==(rsz::ana>.5f?rsz::ana.load():.97f));++movies;
}
''' + movieNow + flat + movie + pre + subtitles + r'''
static void overlayChecks(){
    alignas(16) static u8 sc[1024]{};rsz::scObj=sc;*(float*)(sc+0x1a8)=.97f;
    oP65Post=[](u8* ctx)->u64{
        const int binds=cmd.binds;hFlushRT(ctx);++posted;
        if(armFind(ctx)>=0){
            assert(subtitleDraw && cmd.binds==binds+1 && cmd.rt==targetAt(g_cur.frame));++routed;
        }else assert(cmd.binds==binds);
        return 66;
    };
    u32 f=50000;
    for(int hz:{60,72,75,80,90,100,120,144,165,180,240})
    for(int t=0;t<3;++t)for(int step=0;step<2*hz;++step,++f){
        theaterMode=t;post=f;pausedTick=step<5;
        if(step>hz && step<3*hz/2){
            rsz::ana=(step&1)?16.f/9.f:0.f;
            hMovie(nullptr,nullptr,nullptr,nullptr);assert(*(float*)(sc+0x1a8)==.97f);
        }
        extracting=!flatRaw();S->afwOn=extracting&&step%73!=0;begin(f,step&1);
        if(!extracting)armDel(ctx);
        flags=step%11==1?0:step%13<4?GV_UI_FULL:step%7==0?GV_UI_NOPANEL|GV_UI_WORLD:
              step%3==0?GV_UI_HEAD:GV_UI_WORLD;
        uiRing[f&31]={f-u32(step%5==2),flags}; // worker before or after endPost
        *(int*)(g_base+64)=step%9!=1;*(int*)(g_base+64+0x1c8)=step%4;g_subsHud=step%31!=0;
        pass60();assert(cmd.binds==int(extracting));
        const auto binds=cmd.binds;
        *(int*)(ctx+0x2a50)=59;ctx[0x340]=1;hFlushRT(ctx);assert(cmd.binds==binds);
        *(int*)(ctx+0x2a50)=65;
''' + fade + r'''
        assert(armFind(ctx)<0);hFlushRT(ctx);assert(cmd.binds==binds); // native fade
        const auto prior=routed;
        assert(hP65Post(ctx)==66 && !subtitleDraw && armFind(ctx)<0);
        const bool expect=extracting && g_subsHud && step%9!=1 && step%4 && (flags&3u) && !(flags&12u);
        assert(routed==prior+int(expect));
        if(expect)assert(ctx[0x340]&1);
    }
    assert(movieDraws==movies && movies && routed && posted==int(f-50000));
    printf("PASS %d native fades and subtitle callbacks, %d redirected, %d movie aspect restores at 11 rates\n",posted,routed,movies);
}
}
static int present(u32 frame,u64 v){
    auto pk=g_cur;int uiK=-1;
''' + retrieve + stamp + r'''
    return uiK;
}
int main(){
    S->uiGen=1;S->afwOn=1;
    const int k=ui::begin(100);
    ui::pass60();
    assert(ui::cmd.rt==k && ui::cmd.clears==1 && ui::cmd.binds==1);
    ui::pass65();assert(present(100,100)==k);
    auto& slot=S->ui[k];assert(slot.flags==flags);
    int unsafe=0,latePublish=0;
    for(auto role:{afw_hud::Editing,afw_hud::Ready,afw_hud::Reading,afw_hud::Sampled}){
        slot.uiAccess=afw_hud::token(1,role);
        ui::pass60();unsafe+=ui::cmd.binds+ui::cmd.clears;
        ui::pass65();latePublish+=ui::pend[100&31].k>=0;
        ui::pend[100&31].k=-1;
    }
    slot.uiAccess=afw_hud::token(1,afw_hud::Ready);
    const int bad=ui::begin(102);
    assert(bad>=0 && bad<GV_UITEX);
    ui::pass65();const int badPub=present(102,102);
    const bool stale=badPub>=0 && S->ui[badPub].flags!=0;
    printf("Delayed game callbacks issued %d writes and %d publication requests after ownership changed. A reused target with no clear was %s.\n",
        unsafe,latePublish,stale?"shown":"hidden");
    fflush(stdout);
    if(unsafe || latePublish || stale)return 1;
    assert(badPub==bad && !S->ui[bad].flags);
    assert(ui::rbFrame[102&7]!=102);
    // A pass 65 worker can record before the pass 60 worker. Present is the join.
    const int ordered=ui::begin(104);
    ui::pass65();ui::pass60();
    assert(ui::cmd.rt==ordered && ui::cmd.binds==1 && ui::cmd.clears==1);
    assert(present(104,104)==ordered && S->ui[ordered].flags==flags);
    // The unpublished right eye still binds every pass and clears the game's
    // own color once. Neither a clear nor a readback may address the null RTV.
    const int discard=ui::begin(105,1,true);assert(discard==GV_UITEX);
    ui::engRtv=1;const auto before=ui::afwNullBinds.load();
    ui::pass60();assert(ui::cmd.rt==discard && ui::cmd.binds==1 && ui::cmd.clears==1);
    for(int pass=61;pass<=65;++pass){
        *(int*)(ui::ctx+0x2a50)=pass;
        ui::ctx[0x340]=1;ui::hFlushRT(ui::ctx);
        assert(ui::cmd.rt==discard && ui::cmd.clears==1);
    }
    ui::pass65();assert(present(105,105)<0 && ui::rbFrame[105&7]!=105);
    assert(ui::afwNullBinds==before+6 && ui::engClears==1);ui::engRtv=0;
    int refused=0,valid=0;
    for(u32 f=106;f<106+12000;++f){
        const bool scratch=(f%5)==1;
        const bool privateRT=(f%3)!=1;
        const int r=ui::begin(f,scratch,privateRT);
        assert(r>=0 && r<=GV_UITEX);
        const int fault=(f/5)%6;
        if(fault==1)++S->uiGen;
        if(r<GV_UITEX){
            auto& dst=S->ui[r];
            if(fault==2)++dst.frame;
            if(fault==3)++dst.gen;
            if(fault==4)++dst.tex;
            if(fault==5)dst.fence=1;
        }
        ui::pass60();
        if(fault==0 || (r==GV_UITEX && fault>1)){
            assert(ui::cmd.rt==r && ui::cmd.binds==1 && ui::cmd.clears==int(r!=GV_UITEX));++valid;
        }else{
            assert(!ui::cmd.binds && !ui::cmd.clears);++refused;
        }
        if(fault==1)--S->uiGen;
    }
    // Bad callbacks during a mode switch must not erase a prior AFW read.
    S->afwOn=0;
    int legacy=ui::begin(30000);
    ui::pass60();assert(ui::cmd.rt==legacy && ui::cmd.clears==1);
    ui::pass65();assert(present(30000,30000)==legacy && S->ui[legacy].flags==flags);
    S->ui[legacy].uiAccess=afw_hud::token(1,afw_hud::Reading);
    ui::pass60();assert(!ui::cmd.clears && !ui::cmd.binds);
    // A flat menu may resize before its old callback or Present is visited.
    ui::begin(31000);ui::pass60();ui::pass65();
    ++S->uiGen;
    ui::pass60();assert(!ui::cmd.clears && !ui::cmd.binds);
    assert(present(31000,31000)<0);
    int replacement=ui::begin(31002);ui::pass60();ui::pass65();
    assert(present(31002,31002)==replacement && S->ui[replacement].gen==2);
    ui::overlayChecks();
    printf("PASS %d valid and %d refused callbacks, no stale publication, reordered workers, six null binds, engine clear and return to legacy\n",valid,refused);
}
'''
cpp=a.out/'afw_hud_callbacks.cpp'
cpp.write_text(t,encoding='utf-8')
exe=cpp.with_suffix('.exe')
subprocess.run([str(cc),'-std=c++17','-O2','-static','-I'+str(src),'-I'+str(root/'deps/openxr/include'),str(cpp),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)

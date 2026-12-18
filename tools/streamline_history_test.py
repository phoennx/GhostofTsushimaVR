"""Exercise the production Streamline hooks and shared per-eye history admission."""
from pathlib import Path
import argparse, subprocess

repo=Path(__file__).resolve().parents[1]
ap=argparse.ArgumentParser(description=__doc__)
ap.add_argument('--compiler',type=Path,required=True)
ap.add_argument('--source',type=Path,default=repo/'mod/src/gotvr.cpp')
ap.add_argument('--output',type=Path,default=repo/'build/streamline-history-check')
args=ap.parse_args();source=args.source.read_text()
out=args.output.resolve();out.mkdir(parents=True,exist_ok=True)
start=source.index('namespace dlss {\nstruct VP')
core=source[start+len('namespace dlss {\n'):source.index('// 0.19.50',start)]
hooks=source[source.index('typedef int (*FnSetConst)'):source.index('typedef int (*FnGetFn)')]
jit_start=source.index('namespace jit {',start)
jitter=source[jit_start:source.index('// 0.22.77 (docs/AFW_REVIEW',jit_start)]+'\n}\n'
cpp=r'''
#include <atomic>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <cmath>
#include "game_layout.h"
#include "aer_jitter.h"
#include "dlss_model.h"
static int dlssMajor=3,dlssMinor=7,g_dlssPreset=0;
static void logDlssVersion(){}
using u8=uint8_t;using u32=uint32_t;using u64=uint64_t;
struct {int xr=4;} g_cfg;
std::atomic<int> g_camEye{0},g_afw{0},g_zPhase{0};
static bool g_playFlat=false;static int g_afwFixedEye=0;
namespace ui { static bool raster=false; static bool menuRaster(){return raster;} }
static u32 fixtureFrame=11;static u32 frameCtr(){return fixtureFrame;}static std::atomic<u64> c_engineCuts{1};
static bool afwScene=true;
namespace sl_fovea { static bool afwPacket(int e){return afwScene&&(e==0||e==1);} }
static struct {
    u64 previous=1;
    bool read(u32 f,u32,int,u64& serial) {
        serial=f==frameCtr()?c_engineCuts.load():previous;
        return f==frameCtr()||f+1u==frameCtr();
    }
} g_afwCuts;
static void resolveOptionsAfterDevice(){} static void forceStockFgOff(const void*){}
static u64 now=10000;
static u64 GetTickCount64(){return now;}
static bool readable(const void *p,size_t){return p!=nullptr;}
static void logf(const char*,...){}
namespace sl_fovea { struct Evaluation { Evaluation(int,u32,const void *,void *,const void **,u32){} }; }
static u8 *g_base=nullptr;static int g_dlssJitPairs=1,g_dlssJitPhases=0,g_aerTold=1;
static std::atomic<unsigned>g_renderEpoch{1};static struct {bool imagesOk=true,gameRefuse=false;}shared,*S=&shared;
static bool hostFresh(){return true;}
''' +core+jitter+hooks+r'''
static void check(bool ok,const char *why){if(!ok){std::printf("FAIL: %s\n",why);std::exit(1);}}
static SlFrameV2 seenConst{};
static int optionLeft=0,optionRight=0,evalResult=0,evalCalls=0;
static u32 expectedBase=0,seenViewport=~0u,seenFeature=~0u;
static std::function<void()> duringEval;
static const void *caller=nullptr;
static int want=-1;static unsigned received=0;
static int setOptions(const void *v,const void* p){
    if(caller){
        ++received;
        check((p==caller)==(want<0),"preserve caller or use local override");
        if(want>=0){
            const auto &a=*static_cast<const dlss_model::OptionsV3*>(p);
            auto b=*static_cast<const dlss_model::OptionsV3*>(caller);
            for(auto &field:b.preset)field=unsigned(want);
            check(!memcmp(&a,&b,sizeof b),"only model hints changed");
        }
    }
    const auto id=((const VP*)v)->value;
    check(id==expectedBase||id==expectedBase+OFF,"options preserve viewport identity");
    return id==expectedBase?optionLeft:optionRight;
}
static int evaluate(u32 feature,const void*,const void **in,u32 n,void*){
    ++evalCalls;seenFeature=feature;seenViewport=~0u;
    for(u32 i=0;i<n;++i)if(in[i]&&!memcmp((const u8*)in[i]+8,kVpGuid,16)){
        seenViewport=((const VP*)in[i])->value;break;
    }
    if(duringEval){auto f=duringEval;duringEval={};f();}
    return evalResult;
}
static VP vp(u32 id){VP v{};v.ver=1;v.value=id;memcpy(v.type,kVpGuid,16);return v;}
static void options(u32 id=0){expectedBase=id;VP v=vp(id);hSetOpt(&v,nullptr);check(v.value==id,"game options viewport untouched");}
static void run(int eye,u32 feature=0,u32 id=0){
    g_camEye=eye;VP v=vp(id);const void *a[]={&v};
    const int before=evalCalls;const int ret=hEval(feature,nullptr,a,1,nullptr);
    check(ret==evalResult && evalCalls==before+1,"native evaluate called exactly once with original result");
    check(a[0]==&v&&v.value==id,"caller input and viewport untouched");
}
int main(){
    oSetOpt=setOptions;oEval=evaluate;gameUpMethod=1;
    // These are native renderer hooks. Host FG/reconstruction cannot gate them.
    const char *names[]={"normal stereo","OFXR guided","OFXR optical","AER","AFW"};
    for(int modeIndex=0;modeIndex<5;++modeIndex){
        g_zPhase=modeIndex<3?0:-1;g_afw=modeIndex==4;
        optionRight=-1;options();optionRight=0;options();
        check(!hist1(),"options without actual DLSS evaluations are not a history");
        run(0,1000);run(1,1000);
        check(!hist1(),"stock frame generation does not establish DLSS history");
        run(0);check(!hist1(),"left-only evaluation is insufficient");
        run(1);check(seenViewport==OFF,"right DLSS evaluates its own viewport");
        check(hist1()&&ownMotion()&&perEye(),"successful stereo evaluations enable common history/motion safeguards");
        options();check(hist1(),"repeated unchanged options retain working history");
        mode=2;check(hist1()&&!ownMotion(),"history-only setting does not enable private motion");mode=1;
        evalResult=9;run(1);check(!hist1(),"failed right evaluate immediately revokes readiness");evalResult=0;
        run(1);check(hist1(),"successful recovery restores readiness");
        now+=2000;check(!hist1(),"unused route expires");run(0);run(1);
        check(hist1(),"fresh pair after expiry");
        std::printf("%s: PASS\n",names[modeIndex]);
    }
    optionRight=-1;options();check(!hist1(),"failed right options revoke old success");
    optionRight=0;options();run(0);run(1);
    optionLeft=-1;options();check(!hist1(),"failed native options also revoke readiness");optionLeft=0;
    options(7);run(0,0,0);run(1,0,0);check(!hist1(),"unrelated viewport cannot certify current history");
    run(0,0,7);run(1,0,7);check(hist1()&&seenViewport==71,"nonzero viewport supported");
    duringEval=[] {optionRight=-1;options(7);optionRight=0;options(7);};
    run(1,0,7);check(!hist1(),"late old-generation success cannot resurrect failed options");
    run(0,0,7);run(1,0,7);check(hist1(),"new generation requires both successful eyes");
    now=(u64(1)<<32)-100;run(0,0,7);run(1,0,7);now+=150;
    check(hist1(),"32-bit clock wrap preserves fresh stamps");now+=2000;check(!hist1(),"wrapped stale stamps expire");
    ngxH1=(void*)1;check(hist1()&&ownMotion(),"existing direct NGX path unchanged");ngxH1=nullptr;
    fsrH1=(void*)2;check(hist1()&&ownMotion(),"existing FSR path unchanged");fsrH1=nullptr;
    struct Options {void *next=nullptr;u8 type[16]={0xe4,0x26,0xc8,0x6a,0x61,0x4c,0x01,0x41,0xa9,0x2d,0x63,0x8d,0x42,0x10,0x57,0xb8};size_t version=1;u32 mode=3,w=3840,h=3840;} opts;
    static_assert(offsetof(Options,mode)==32,"SL stable prefix");
    const auto set=[&]{VP v=vp(7);expectedBase=7;hSetOpt(&v,&opts);};
    const auto fresh=[&]{run(0,0,7);run(1,0,7);check(hist1(),"configured fresh DLSS pair");};
    set();fresh();set();check(hist1(),"identical mode/size does not reset history every frame");
    opts.mode=1;set();check(!hist1(),"changed quality must receive fresh successful eye evaluations");fresh();
    float table[32]{};int counter=20,size[2]={1920,1920};jit::tabOv=table;jit::cntOv=&counter;jit::rsOv=size;
    jit::reset();jit::autoPhases=0;
    float x=0,y=0;jit::project(0,0,0,x,y);
    check(jit::phases()==32,"Streamline Performance uses 32 phases from actual render/output sizes");
    size[0]=size[1]=2560;jit::project(0,0,0,x,y);check(jit::phases()==18,"Streamline Quality follows the actual render width");
    size[0]=size[1]=3840;jit::project(0,0,0,x,y);check(jit::phases()==8,"Streamline DLAA uses 8 phases");
    g_dlssJitPhases=27;jit::project(0,0,0,x,y);check(jit::phases()==27,"explicit user phase count wins");g_dlssJitPhases=0;
    opts.w=4096;set();check(!hist1(),"output-size change revokes previous evaluation stamps");fresh();
    opts.mode=0;set();check(!hist1()&&!optsSecond,"DLSS Off immediately revokes Streamline readiness");
    dlss_model::OptionsV3 v3{};
    memcpy(v3.id,opts.type,16);v3.version=3;v3.mode=3;v3.width=v3.height=2560;
    v3.next=&opts;v3.exposureScale=2;v3.hdr=1;v3.alpha=1;v3.preset[1]=5;
    auto model=[&](int requested,int expect,bool center){
        auto before=v3;g_dlssPreset=requested;VP v=vp(7);caller=&v3;want=expect;received=0;
        hSetOpt(&v,&v3);
        check(received==2&&!memcmp(&v3,&before,sizeof before),"same model for both eyes, original unchanged");
        check(slCenterK.load()==center,"center motion eligibility follows submitted preset");
        caller=nullptr;
    };
    model(11,-1,false);dlssMajor=310;dlssMinor=1;
    model(11,-1,false);model(10,10,false);dlssMinor=2;model(11,11,true);
    fresh();model(11,11,true);check(hist1(),"repeated K keeps histories");
    model(10,10,false);check(!hist1(),"model changed with same dimensions revokes history");
    model(13,-1,false);dlssMinor=5;model(12,12,false);model(13,13,false);
    model(0,-1,false);v3.preset[1]=0;model(0,-1,true);
    check(dlss_model::centerK(0,3,311,0) && dlss_model::centerK(0,3,400,0),"future DLSS major versions keep centerK");
    v3.mode=1;model(0,-1,false);
    v3.mode=3; model(11,11,true);fresh();
    g_zPhase=-1;g_afw=0;g_dlssJitPairs=0;jit::aerPairsApplied=true;
    VP eyeVp=vp(7);SlFrameV2 params{};
    const u8 type[16]={0xd7,0x5a,0xd3,0xdc,0x4a,0x4e,0xad,0x4b,0xa9,0x0c,0xe0,0xc4,0x9e,0xb2,0x3a,0xfe};
    memcpy(params.id,type,16);params.version=2;params.next=&opts;
    params.motionScale[0]=1.f/3840;params.minDepth=40;params.matrices[2][7]=3.5f;
    oSetConst=[](const void*in,const void*,const void* v){
        memcpy(&seenConst,in,sizeof seenConst);seenViewport=((const VP*)v)->value;return 0;};
    auto submit=[&](int e,int tick,bool expect){
        counter=tick;g_camEye=e;
        jit::lastJc[e]=counter;jit::lastJFrame[e]=frameCtr();jit::lastJCut[e]=c_engineCuts.load();
        jit::lastJx[e]=.25f/size[0];jit::lastJy[e]=.5f/size[1];
        params.jitter[0]=e?-.375f:.125f;params.jitter[1]=e?.375f:-.25f;
        auto before=params,expected=params;
        if(expect){expected.jitter[0]=.125f;expected.jitter[1]=-.25f;}
        hSetConst(&params,&expected,&eyeVp);
        check(!memcmp(&before,&params,sizeof before)&&!memcmp(&expected,&seenConst,sizeof expected),"precise AER constants and caller immutability");
        check(seenViewport==7u+(e?OFF:0),"AER constants viewport");
    };
    // The production hook forwards an accepted AFW engine cut on the
    // exact opposite eye. No camera/parameter write and no AER jitter edit.
    g_afw=1;
    auto afwTick=[&](int e,bool cut,bool ask,bool expected,bool evaluate=true) {
        g_afwCuts.previous=c_engineCuts.load();if(cut)++c_engineCuts;
        ++fixtureFrame;g_camEye=e;params.reset=ask;
        auto before=params,want=params;want.reset=expected;
        hSetConst(&params,&want,&eyeVp);
        check(!memcmp(&before,&params,sizeof before) && !memcmp(&want,&seenConst,sizeof want),
            "only matching AFW reset copied, caller retained");
        if(evaluate)run(e,0,7);
    };
    afwTick(0,true,true,true);afwTick(1,false,false,true);afwTick(0,false,false,false);
    // A pause/stall >250 ms on an eye without an engine cut resets its stale viewport.
    now+=300;
    afwTick(1,false,false,true);
    afwTick(0,false,false,true);
    afwTick(1,false,false,false);
    afwTick(0,false,false,false);
    afwTick(1,true,true,true);afwTick(0,false,false,true);afwTick(1,false,false,false);
    afwTick(0,false,true,true);afwTick(1,false,false,false); // not a camera cut
    afwTick(0,true,true,true);afwTick(1,false,true,true);afwTick(0,false,false,false);
    afwTick(1,true,true,true);afwTick(0,true,true,true);afwTick(1,false,false,true);
    afwTick(0,true,true,true,false);afwTick(1,false,false,false); // no successful eval
    afwTick(0,true,true,true);++fixtureFrame;afwTick(1,false,false,false); // skipped
    afwTick(0,true,true,true);++g_renderEpoch;afwTick(1,false,false,false);
    afwTick(0,true,true,true);g_afwFixedEye=1;afwTick(1,false,false,false);g_afwFixedEye=0;
    afwTick(0,true,true,true);afwScene=false;afwTick(1,false,false,false);afwScene=true;
    afwTick(0,true,true,true);params.version=3;afwTick(1,false,false,false);params.version=2;
    afwTick(0,true,true,true);params.ortho=1;afwTick(1,false,false,false);params.ortho=0;
    afwTick(0,true,true,true);afwTick(0,false,false,false);
    afwTick(1,true,true,true);afwTick(0,true,false,false);
    g_afw=0;
    std::puts("AFW Streamline cut replay and exclusions: PASS");
    submit(0,980,false);submit(1,981,true);submit(1,984,false);
    submit(0,985,false);params.reset=1;submit(1,986,false);params.reset=0;
    submit(0,987,false);++c_engineCuts;submit(1,988,false);
    submit(0,989,false);params.version=3;submit(1,990,false);params.version=2;
    submit(0,991,false);g_zPhase=0;submit(1,992,false);
    g_zPhase=-1;submit(0,993,false);slModern=false;submit(1,994,false);
    v3.mode=0;model(11,-1,false);

    v3.mode=3;v3.version=4;model(11,-1,false);v3.version=1;model(11,-1,false);
    v3.version=3;v3.id[0]=0;model(11,-1,false);
    // A title/pause raster is mono even while the selected gameplay mode is AFW.
    optionRight=-1;options(7);optionRight=0;
    ngxTemporalK=true;ngxH0=(void*)1;g_afw=1;g_dlssJitPairs=0;ui::raster=true;
    for(int i=0;i<8;i++){ table[i*4]=(i-4)*.1f;table[i*4+1]=.12f; }
    float before[32];memcpy(before,table,sizeof before);
    for(int i=0;i<20;i++){
        jit::menuTick(true);++counter;
        const auto r=jit::row(counter);
        jit::observeAerNative(2*r[0]/size[0],2*r[1]/size[1],jit::menuNative);
    }
    check(jit::menuNative.active() && memcmp(before,table,sizeof table),"AFW menu calibrates mono rows");
    jit::menuTick(false);
    check(!jit::menuNative.started() && !memcmp(before,table,sizeof table),"AFW restores rows before gameplay");
    ui::raster=false;jit::menuTick(true);check(!jit::menuNative.started(),"skip video/loading screen");
    ui::raster=true;g_dlssJitPairs=3;jit::menuTick(true);check(!jit::menuNative.started(),"preserve explicit row-only mode");
    ngxH1=(void*)2;g_dlssJitPairs=0;ui::raster=false;
    for(unsigned offset=0;offset<8;offset++){
        unsigned mask[2]{};
        for(unsigned f=0;f<80;f++){
            const int eye=f&1;
            jit::beginAerNative(eye);++counter;
            const float *r=jit::row((counter+offset)&7u);
            if(!eye)jit::observeAerNative(2*r[0]/size[0],2*r[1]/size[1]);
            if(f>=48){
                check(jit::aerPairsApplied.load(),"AFW K calibrated");
                const auto q=jit::row(counter);
                check(q[0]==r[0] && q[1]==r[1],"AFW camera vs native NGX raster rows");
                for(int j=0;j<8;j++)if(q[0]==before[4*j]*.85f && q[1]==before[4*j+1]*.85f)mask[eye]|=1u<<j;
            }
        }
        check(mask[0]==255 && mask[1]==255,"AFW full eight rows each eye");
        g_afwFixedEye=1;jit::beginAerNative(0);
        check(!jit::aerNative.started() && !memcmp(before,table,sizeof table),"fixed eye owns all rows");
        g_afwFixedEye=0;
    }
    ngxTemporalK=false;jit::beginAerNative(0);check(!jit::aerNative.started(),"legacy DLSS AFW untouched");
    // Streamline AFW Quality uses 18 Halton phases for K (0.85 radius) and pairs non-K 310+ presets (1.0 radius).
    ngxH1=nullptr;ngxH0=nullptr;g_dlssJitPairs=0;g_afw=1;g_zPhase=-1;g_dlssJitPhases=0;
    memcpy(v3.id,opts.type,16);v3.version=3;
    size[0]=size[1]=2560;v3.mode=3;v3.width=v3.height=3840;dlssMajor=310;dlssMinor=5;
    for(int preset : {11,10}) {
        model(preset,preset,preset==11);fresh();
        const float radius=preset==11?.85f:1.f;
        uint32_t seen[2]{};
        for(unsigned f=0;f<120;++f) {
            const int eye=f&1;
            jit::beginAerNative(eye);++counter;
            const float *r=jit::row(counter&7u);
            if(!eye)jit::observeAerNative(2*r[0]/size[0],2*r[1]/size[1]);
            if(f>=48) {
                check(jit::aerPairsApplied.load() && jit::aerNative.activePhases()==18u,"AFW SL Quality 18 Halton phases");
                const auto q=jit::row(counter);
                for(unsigned k=0;k<18u;++k) {
                    const float hx=radius*(aer_jitter::NativePairs::halton(k+1u,2u)-.5f);
                    const float hy=radius*(aer_jitter::NativePairs::halton(k+1u,3u)-.5f);
                    if(std::fabs(q[0]-hx)<1e-6f && std::fabs(q[1]-hy)<1e-6f)seen[eye]|=1u<<k;
                }
            }
        }
        check(seen[0]==((1u<<18u)-1u) && seen[1]==((1u<<18u)-1u),"both AFW SL eyes sample all 18 Quality Halton phases");
        jit::leaveAerNative();
    }
    ngxTemporalK=true;g_dlssJitPairs=3;jit::beginAerNative(0);check(!jit::aerNative.started(),"manual AFW row-only untouched");
    ngxH1=nullptr;ngxH0=nullptr;ngxTemporalK=false;
    g_cfg.xr=0;check(!perEye(),"flat mode never enables per-eye constants");
    std::puts("Production Streamline hooks/history admission: PASS");
}
'''
src=out/'test.cpp';exe=out/'test.exe';src.write_text(cpp)
compiler=args.compiler/'clang++.exe' if args.compiler.is_dir() else args.compiler
subprocess.run([str(compiler),'-std=c++17','-O2','-static','-I'+str(repo/'mod/src'),str(src),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)

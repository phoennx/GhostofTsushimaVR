"""Replay the real activity detours, camera, centre-head pose, and script stack.
Requires llvm-mingw, does not load the game or a VR runtime.
"""
from pathlib import Path
import argparse, subprocess

args=argparse.ArgumentParser(description=__doc__)
args.add_argument('--compiler',type=Path,required=True)
args.add_argument('--out',type=Path,required=True)
opt=args.parse_args()
src=Path(__file__).resolve().parents[1]/'mod/src'
gt=(src/'gotvr.cpp').read_text(encoding='utf8')
def block(begin,end='\n}',start=0):
    a=gt.index(begin,start)
    b=gt.index(end,a)
    return gt[a:b]+('}' if end=='\n}' else '')
mat=block('static void quatMat(')
local=block('static void poseLocal(')
compose=block('auto compose = [&](const GvPose *pose, float *o) {','if(vr && fp::firstPersonShot.pending()',gt.index('static void hSlot43(void *cam) {'))
anc=block('struct Anc { u32 frame = 0;', 'static bool inv3(', gt.index('namespace afwanc {'))
saveAnchor=block('if (vr && !right && g_cfg.headPos) {','if(vr) {',gt.index('if(haikuStage && !right && !g_cfg.headPos)'))
controls=block('static bool inWorldChoice(){','bool vrin::canSwitchCamera() {')
spring=block('static void rememberSpring(', 'static u32 uiFlagsWanted();')
scene=block('static inline bool cineJinNow(){')
body=block('static bool activityBody(){','\nstatic int g_audioHead')
assert 'if(!nativePad)filterChoiceSticks(g,v);' in gt
assert gt.index('activity_native::install();')<gt.index('bambooGlyphProbe::install();')
assert 'if(haikuStage && !right)activity_native::observe(haikuStage,pk,hatCentre);' in gt
assert 'if(haikuStage && !right && !g_cfg.headPos)' in gt
sample=r'''
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <atomic>
#include <cstring>
#include <cmath>
#include <cstdlib>
#include "activity_ui.h"
#include "scripted_activity.h"
#include "scene_transition.h"
#include "game_rvas.h"
using u64=uint64_t;using u32=uint32_t;using u8=uint8_t;
static u64 clockMs=2000;
static u32 frame=25;
static u32 frameCtr(){return frame;}
#define GetTickCount64() (::clockMs)
#include "haiku_timing.h"
#define GV_RVA(x) game_layout::currentRva(x)
#define logf(...) ((void)0)
#define MH_ERROR_NOT_EXECUTABLE 9
#define MH_OK 0
static int hooks=0;
static int MH_CreateHook(void*,void*,void**){++hooks;return 0;}
struct Sig {const char* label;u32 rva;const char* pattern;};
static bool sigOK=true;
static bool checkSig(const Sig&){return sigOK;}
constexpr u32 OffH=3;
static std::atomic<int>g_activityMode{OffH},g_jinMode{7},g_cineCur{0},g_sceneBarsPub{0};
static std::atomic<u64>g_simTicks{1};
static std::atomic<u64> g_activityAt{clockMs},g_springCameraUse{0},g_springQuestionTime{0},g_springQuestionUse{0};
static std::atomic<u64>g_jinActId{0},g_jinActStopAt{0};
static std::atomic<u8*>g_jinAct{nullptr};
static std::atomic<bool>g_flatRender{},m_yaw{};
static std::atomic<u32>g_renderEpoch{8},g_consumedLocalOrigin{4};
static u32 g_yawReferenceRevision=0;
static bool g_playFlat=false;
struct {bool headPos=true;float unitsPerM=100;bool level=true;int xr=4;}g_cfg;
struct Shared {int wuiOn=1; float dispAspect=1.77777778f;u32 uiW=2274,uiH=2432,theaterRecenter=0;} shared,*S=&shared;
using GvPose=afwm::Pose;
struct FramePkt{bool valid=true,flat=false;u32 epoch=8;
    struct {bool valid=true;u32 localOrigin=4;GvPose head{{0,0,0,1},{0,1.65f,0}};
        u32 ticket=0;LONG seq=0;int64_t time=0;}tracking;
};
GvPose g_ref={{0,0,0,1},{0,1.5f,0}};
constexpr float kC[3][3]={{0,-1,0},{0,0,1},{-1,0,0}};
u8* g_base=(u8*)0x140000000ull;
static bool safeCopy(void*dst,const void*src,size_t n){memcpy(dst,src,n);return true;}
namespace vrin {
    static std::atomic<u64> lookUse{1};
    bool third=false,scout=false;
    bool scoutUse(){return scout;}
    bool manualThird(){return third;}
    static bool springChoiceInput(),haikuChoiceInput(),haikuGazeInput();
}
namespace ui{
    enum {M_HUD,M_CINEMA,M_TITLE};
    static std::atomic<int> pausedTick{},titleTick{},loadingTick{},worldMode{2},mode{M_HUD};
    bool paused=false,layer=true;
    bool flat(){return paused;}
    bool layerOn(){return layer;}
}
static scripted_activity::ClashLead g_clashLead;
static bool ladderBody(){return false;}
''' + body + '\n' + mat + '\n' + local + '\n' + scene + '\nnamespace afwanc{\n'+anc+'\n}\nnamespace ui{\n'+spring+r'''
}
#include "activity_native.inc"
''' + controls + r'''
int pass=0,fail=0,nVM=0,nMarker=0;
#define VERIFY(a) do{if((a)){++pass;}else{++fail;if(fail<25)std::printf("FAIL %d %s\n",__LINE__,#a);}}while(0)
static void rotateZ(float* v,float c,float s){float x=v[0];v[0]=c*x-s*v[1];v[1]=s*x+c*v[1];}
static void project(const GvPose& head,float* gm,float hdSnap,float* result){
''' + compose + r'''
    compose(&head,result);
}

namespace wmap {
static float latest[4][3];
static void set(const float*o,const float*x,const float*y,const float*z) {
    memcpy(latest[0],o,12);memcpy(latest[1],x,12);memcpy(latest[2],y,12);memcpy(latest[3],z,12);
}
}
static void cameraAxes(){
    const auto oldRef=g_ref;const auto config=g_cfg;
    const bool vr=true,right=false;
    activity_ui::View activityView{};
    struct {bool afwRender,nativePair,flat;u32 frame;} pk{};
    int reduced=0;
    for(int i=0;i<128;++i){
        const float hdSnap=i*3.73f;
        float gm[16]={.8f,.6f,0,0,-.6f,.8f,0,0,0,0,1,0,-183216,-280731,-382,1};
        g_cfg.level=!!(i&1);g_cfg.unitsPerM=50.f*(1+((i>>1)%4));
        g_ref={{0,sinf(.027f*i),0,cosf(.027f*i)},{.32f,1.65f,-.14f}};
        ''' + compose + r'''
        for(int mode=0;mode<5;++mode){
            pk={mode!=0,mode==1,mode==2,u32(i*5+mode)};
            m_yaw=mode==3;
            ''' + saveAnchor + r'''
            afwanc::Anc recorded{},legacy{},reference{};
            VERIFY(afwanc::get(pk.frame,recorded));
            auto points=[&](afwanc::Anc& a,bool live){
                float set[4][16];
                for(int k=0;k<4;++k){
                    GvPose p{{0,0,0,1},{}};if(k)p.p[k-1]=1.f;
                    compose(&p,set[k]);
                    if(live)VERIFY(!memcmp(wmap::latest[k],set[k]+12,12));
                }
                VERIFY(afwanc::make(set[0]+12,set[1]+12,set[2]+12,set[3]+12,a));
            };
            points(legacy,true);
            VERIFY(!memcmp(recorded.o,legacy.o,12));
            if(mode<4){VERIFY(!memcmp(recorded.L,legacy.L,36));continue;}
            // Nearby four-point reference removes world-coordinate rounding.
            gm[12]=gm[13]=gm[14]=0;
            points(reference,false);
            float oldError=0,newError=0;
            for(int k=0;k<9;++k){
                oldError=fmaxf(oldError,fabsf(legacy.L[k]-reference.L[k]));
                newError=fmaxf(newError,fabsf(recorded.L[k]-reference.L[k]));
            }
            VERIFY(newError<.0001f);
            if(oldError>.001f && newError*10<oldError)++reduced;
        }
    }
    VERIFY(reduced>=120);g_ref=oldRef;g_cfg=config;m_yaw=false;
    std::printf("AFW camera axes: %d of 128 improved by >10x, ordinary maps unchanged\n",reduced);
}
using namespace activity_site;
// Fixtures are the immutable instructions on each side of the game call.
// Use both word alignments. Put the fake method in the relocated slot.
struct Call {
    u32 pre[8],op,mask,after[2];
};
constexpr Call focus={{0x18dc,0x48,0x824,0x100020a7,0x1023,0x824,0x1adc,8},0x4281b,1,{0x1823,0x40401}};
constexpr Call pan={{0x18dc,0x80,0x824,0x100020a7,0x1023,0x824,0x1adc,0},0x4281b,1,{0x1823,0x4201e}};
constexpr Call mark={{0x1024,0x824,0x124,0x724,0x824,0x1adc,0x18,0x20350086},0x581b,3,{0x5823,0x824}};
constexpr Call cut={{0x10,0x424,0x4000407,0x20,0xc24,0x824,0x11adc,0x48},0x381b,7,{0x3823,2}};
constexpr Call move={{0,0x8e,0x423,0x40401,8,0x824,0x11adc,0x48},0x381b,0x3f,{0x3823,0x3029}};
constexpr Call sx={{0x305,0x1c,0x424,0x40401,1,0x824,0x11adc,0x40},0x3101b,1,{0xc23,0x305}};
constexpr Call sy={{0x305,0x20,0x424,0x40401,1,0x824,0x11adc,0x40},0x3101b,1,{0xc23,0x305}};
constexpr Call springX={{0x118002c,0x124,0x40401,0x68,0x424,0xc24,0x1adc,8},0x1181b,1,{0x1723,0x1c002d}};
constexpr Call springY={{0xa8002b,0x124,0x40401,0x69,0x424,0xc24,0x1adc,8},0x1181b,1,{0x1723,0x1c002d}};
static float eyeOrigin[3]={7505,-6080,810}, points[3][3]={{8505,-5560,815},{8605,-6080,1200},{8505,-6450,680}};
static float unknown[3]={499,981,421};
static u8 object[0x950]{};
static void vm(u8* v,u8* op,u8*){
    ++nVM;u8* p;memcpy(&p,v+0x30,8);p-=op[1];
    u32 word;memcpy(&word,op,4);
    const float old[4]={-.8f,.8f,.9f,42};
    if(word==projection)memcpy(p,old,16);
    if(word==axis)memcpy(p,old,4);
    if(word==button)p[0]=1;
}
static void marker(u8* m){
    ++nMarker;
    const float behind[4]={-1.e6f,-1.e6f,7.f,99.f};
    memcpy(m+0x8b0,behind,16);m[0x8c3]=1;m[0x8c2]=41;
}
static float result[32]{};
static bool goodDescriptor=true;
static float run(const Call& c,const float* point=nullptr,u32 which=1){
    alignas(16) u8 v[0x200]{},code[112]{},stack[128]{};
    bool gap=c.op==button || c.op==setup;
    u8 *op=code+32+(gap?0:4),*record=op+(gap?8:4),*next=op+4;
    memcpy(op-32,c.pre,32);memcpy(op,&c.op,4);memcpy(record,&c.mask,4);
    if(!goodDescriptor)next+=8;
    uintptr_t fn=uintptr_t(g_base)+0x88;
    memcpy(record+8,&fn,8);memcpy(record+16,c.after,8);
    u8* end=stack+op[1];
    memcpy(v+0x10,&next,8);memcpy(v+0x30,&end,8);
    if(point)memcpy(stack+(c.op==activity_site::shot?0:16),point,12);
    if(c.op==axis || c.op==button)memcpy(stack+4,&which,4);
    int calls=nVM;
    activity_native::nativeCall(v,op,object);
    VERIFY(nVM==calls+1);memcpy(result,stack,sizeof result);
    if(c.op==projection){
        VERIFY(result[2]==.9f && result[3]==42.f);
        if(point)VERIFY(!memcmp(stack+16,point,12));
    }
    if(c.op==button)VERIFY(stack[0]==1);
    return result[0];
}
static void advance(int dt){clockMs+=dt;g_activityAt=clockMs;++frame;++g_simTicks;}
static bool approx(float a,float b){return std::fabs(a-b)<.00035f;}
static void checkMarker(const float* p,bool expected){
    static u8 m[0x900]{};
    uintptr_t vt=uintptr_t(g_base)+GV_RVA(0x1130FD8);memcpy(m,&vt,8);
    memcpy(m+0x850,p,12);m[0x849]=1;
    auto before=nMarker;
    activity_native::updateMarker(m);
    VERIFY(nMarker==before+1);
    float val[4];memcpy(val,m+0x8b0,16);
    VERIFY(m[0x8c3]==(expected?0:1) && m[0x8c2]==41 && val[2]==7 && val[3]==99);
    if(expected){
        float x,y;
        VERIFY(haiku_gaze::marker(activity_native::state.stage,p,x,y));
        VERIFY(approx(val[0],x)&&approx(val[1],y)&&std::fabs(x)<.74f&&std::fabs(y)<.80f);
        m[0x7f8]=1;activity_native::updateMarker(m);VERIFY(m[0x8c3]==1);m[0x7f8]=0;
        m[0x849]=0;activity_native::updateMarker(m);VERIFY(m[0x8c3]==1);
        m[0x849]=1;m[1]=1;activity_native::updateMarker(m);VERIFY(m[0x8c3]==1);
    }else VERIFY(val[0]==-1.e6f);
}
static void makeStage(bool haveSetup,bool useMove){
    run(useMove?move:cut,eyeOrigin);
    if(haveSetup){
        for(int i=0;i<3;++i){
            auto c=mark;c.pre[6]+=i*8;
            run(c,points[i]);
        }
    }
    for(auto &p:points)VERIFY(run(focus,p)>.61f);
    VERIFY(activity_native::hasStage.load());
    VERIFY(!memcmp(activity_native::state.stage.center,eyeOrigin,12));
    for(auto &p:points)checkMarker(p,true);
    checkMarker(unknown,false);
}
static void aim(afwm::Pose& h,const activity_ui::Canvas& plane,const float* world){
    float r[3][3],v[3],x,y;
    VERIFY(haiku_gaze::marker(activity_native::state.stage,world,x,y));
    afwm::qmat(plane.pose.q,r);
    for(int i=0;i<3;i++)v[i]=plane.pose.p[i]-h.p[i]+x*r[i][0]*plane.width*.5f+y*r[i][1]*plane.height*.5f;
    const float ya=.5f*std::atan2(-v[0],-v[2]),pa=.5f*std::atan2(v[1],std::hypot(v[0],v[2]));
    h.q[0]=cosf(ya)*sinf(pa);h.q[1]=sinf(ya)*cosf(pa);h.q[2]=-sinf(ya)*sinf(pa);h.q[3]=cosf(ya)*cosf(pa);
}

static void testHaiku(int hz, bool pos,bool setupPresent,float scale){
    activity_native::reset();g_cfg.headPos=pos;g_cfg.unitsPerM=scale;
    g_activityMode=OffH;g_jinMode=7;
    advance(33);makeStage(setupPresent,!pos);
    FramePkt pk{};
    auto &h=pk.tracking.head;
    h.p[0]=.078f;h.p[1]=1.67f;h.p[2]=.32f;
    h.q[1]=.36f;h.q[3]=sqrtf(1-h.q[1]*h.q[1]);
    g_ref.q[1]=-.31f;g_ref.q[3]=sqrtf(1-g_ref.q[1]*g_ref.q[1]);
    float base[16]{},snap=55.f;
    activity_ui::View v{};
    const u32 key=activity_native::begin(pk,base,snap,v);
    VERIFY(key && snap==0 && v.fixed.width>0);
    activity_ui::Canvas saved=v.fixed;
    {   // AER and native use the same shot even if the script retires while
        // the right eye waits. A late setup cannot change an inside frame.
        const auto sample=activity_native::state.pickAt;
        activity_native::FrameCamera latch;
        activity_ui::View second{};
        float test[16]{},turn=99;
        latch.store(31,0);
        VERIFY(!latch.apply(31,pk,test,turn,second) && turn==99);
        latch.store(32,key);
        activity_native::state.pickAt=clockMs-255;
        VERIFY(!activity_native::begin(pk,test,turn,second));
        VERIFY(latch.apply(32,pk,test,turn,second)==key && turn==0);
        VERIFY(!memcmp(&saved,&second.fixed,sizeof saved) && !memcmp(test,base,64));
        activity_native::hasStage=false;
        VERIFY(latch.apply(32,pk,test,turn,second)==key);
        VERIFY(!latch.apply(33,pk,test,turn,second));
        ++g_renderEpoch;VERIFY(!latch.apply(32,pk,test,turn,second));--g_renderEpoch;
        ++g_consumedLocalOrigin;VERIFY(!latch.apply(32,pk,test,turn,second));--g_consumedLocalOrigin;
        pk.tracking.valid=false;VERIFY(!latch.apply(32,pk,test,turn,second));pk.tracking.valid=true;
        pk.flat=true;VERIFY(!latch.apply(32,pk,test,turn,second));pk.flat=false;
        g_activityMode=scripted_activity::Bamboo;
        VERIFY(!latch.apply(32,pk,test,turn,second));g_activityMode=OffH;
        activity_native::state.pickAt=sample;
        activity_native::hasStage=true;
    }
    if(!pos){
        const float zero[3]{};
        afwanc::note(frame,zero,zero,zero,zero,&v);
        afwanc::Anc a{};
        activity_ui::View acquired{};
        VERIFY(!afwanc::get(frame,a,&acquired));
        VERIFY(acquired.fixed.width==v.fixed.width);
        VERIFY(!afwanc::get(frame+32,a,&acquired)&&acquired.fixed.width==0);
    }
    for(int i=0;i<3;i++){
        for(int j=0;j<5;j++){
            advance(1000/hz);
            float xyz[3]={.078f+.11f*sinf(float(j)),1.67f+.06f*cosf(float(j)),.32f-.09f*j/4};
            memcpy(h.p,xyz,12);
            aim(h,saved,points[i]);
            // A moving native camera, sticks, or the other eye cannot move it.
            for(float &a:base)a=345.f;
            run(move,unknown);snap=77.f;
            VERIFY(activity_native::begin(pk,base,snap,v)==key && snap==0);
            VERIFY(!memcmp(&saved,&v.fixed,sizeof saved));
            float centre[16];
            project(h,base,snap,centre);
            float early[16]{};
            activity_native::shotHead(pk,base,early);
            for(int axis=0;axis<3;axis++){
                VERIFY(fabsf(centre[axis]-early[axis])<.00001f);
                VERIFY(fabsf(centre[axis+12]-early[axis+12])<.001f);
            }
            activity_native::observe(key,pk,centre);
            for(int k=0;k<3;k++){
                const float score=run(focus,points[k]);
                if(i==k)VERIFY(score<.001f && result[1]==0.f);
                else VERIFY(score>.3f);
            }
            VERIFY(run(pan,points[i])==-.8f);
            VERIFY(run(sx)==0 && run(sy)==0 && run(sx,nullptr,0)==-.8f);
            auto other=focus;++other.pre[1];VERIFY(run(other,points[i])==-.8f);
            other=focus;other.mask=4;VERIFY(run(other,points[i])==-.8f);
            other=focus;other.after[1]^=1;VERIFY(run(other,points[i])==-.8f);
            goodDescriptor=false;VERIFY(run(focus,points[i])==-.8f);goodDescriptor=true;
        }
    }
    advance(185);VERIFY(run(focus,points[2])>.61f);
    pk.tracking.valid=false;VERIFY(!activity_native::begin(pk,base,snap,v));pk.tracking.valid=true;
    ++g_renderEpoch;VERIFY(!activity_native::begin(pk,base,snap,v));--g_renderEpoch;
    ++g_consumedLocalOrigin;VERIFY(!activity_native::begin(pk,base,snap,v));--g_consumedLocalOrigin;
    ++g_yawReferenceRevision;
    VERIFY(activity_native::begin(pk,base,snap,v)==key && memcmp(&saved,&v.fixed,sizeof saved));
    for(auto &p:points)p[0]+=15230.f;
    eyeOrigin[0]+=15230.f;
    advance(20);makeStage(!setupPresent,pos);
    VERIFY(activity_native::begin(pk,base,snap,v)!=key);
    for(auto &p:points)p[0]-=15230.f;
    eyeOrigin[0]-=15230.f;
    for(int k=0;k<10;k++){
        bool outside=k<8;
        g_playFlat=k==0;g_flatRender=k==1;vrin::third=k==2;ui::pausedTick=k==3;ui::titleTick=k==4;
        ui::loadingTick=k==5;ui::paused=k==6;ui::worldMode=k==7?1:2;shared.wuiOn=k!=8;ui::layer=k!=9;
        VERIFY(!vrin::haikuGazeInput() && vrin::haikuChoiceInput()==!outside);
        VERIFY(run(sx)==-.8f && run(focus,points[0])==-.8f);
        checkMarker(points[1],false);
    }
    ui::layer=true;
    g_activityMode=scripted_activity::None;
    VERIFY(run(focus,points[0])==-.8f && run(sx)==-.8f);
    activity_native::reset();
}
static void testHaikuStalls(bool pos,bool setupPresent){
    activity_native::reset();
    g_activityMode=OffH;g_jinMode=7;g_cfg.headPos=pos;g_cfg.unitsPerM=100;
    FramePkt pk{};
    auto& tracking=pk.tracking;
    activity_ui::View view{};
    activity_ui::Canvas chart{};
    float base[16]{},snap=0;
    u32 key=0;
    auto checkChart=[&](){
        snap=35;
        VERIFY(activity_native::begin(pk,base,snap,view)==key && snap==0);
        VERIFY(!memcmp(&chart,&view.fixed,sizeof chart));
        for(auto& p:points)checkMarker(p,true);
    };
    auto observe=[&](){
        float center[16]{};
        activity_native::shotHead(pk,base,center);
        activity_native::observe(key,pk,center);
    };
    auto fresh=[&](int line){
        ++tracking.ticket;tracking.seq+=2;tracking.time+=11000000;
        aim(tracking.head,chart,points[line]);
        observe();
    };
    auto sweep=[&](int line){
        for(int i=0;i<3;i++){
            const float x=run(focus,points[i]);
            if(line<0)VERIFY(x==2.f && result[1]==2.f);
            else if(i==line)VERIFY(x<.001f && result[1]==0.f);
            else VERIFY(x>.30f);
        }
    };
    advance(16);
    {
        haiku_timing::Tick tick(true);
        if(setupPresent)makeStage(true,!pos);
        else{
            // No marker setup on resume. The wait falls between the
            // first two projections of the authored camera's three lines.
            run(pos?cut:move,eyeOrigin);
            VERIFY(run(focus,points[0])==2.f && !activity_native::hasStage.load());
            clockMs+=503;
            VERIFY(run(focus,points[1])==2.f && !activity_native::hasStage.load());
            VERIFY(run(focus,points[2])==2.f && activity_native::hasStage.load());
            VERIFY(!memcmp(activity_native::state.stage.center,eyeOrigin,12));
        }
        key=activity_native::begin(pk,base,snap,view);
        VERIFY(key && view.fixed.width>0);
        chart=view.fixed;
        fresh(0);sweep(0);
    }
    advance(16);
    {
        haiku_timing::Tick tick(true);
        checkChart();fresh(1);
        // Script evaluation resumes after a wait within this simulation.
        // No newly verified activity, new pose or new eye during the wait.
        clockMs+=503;
        VERIFY(activityBody() && vrin::haikuGazeInput());
        checkChart();sweep(-1);
        // A late camera callback repeats the pre-tick packet. It cannot
        // change the capture time just because the game thread unblocked.
        observe();sweep(-1);
        VERIFY(run(sx)==0 && run(sy)==0);
    }
    VERIFY(!activityBody() && !vrin::haikuChoiceInput());
    advance(16);
    {
        haiku_timing::Tick tick(true);
        checkChart();fresh(2);sweep(2);
        // This time the VM has already evaluated the three lines when the
        // game stalls. No new focus call until the following simulation.
        activity_native::FrameCamera latch;
        latch.store(g_simTicks.load(),key);
        clockMs+=512;
        VERIFY(activityBody() && vrin::haikuGazeInput());
        checkChart();
        activity_ui::View second{};
        VERIFY(latch.apply(g_simTicks.load(),pk,base,snap,second)==key);
        VERIFY(!memcmp(&chart,&second.fixed,sizeof chart));
        observe();
        // Even a matching packet in a new epoch or LOCAL space cannot
        // extend the old chart beyond its usual time limit.
        ++pk.epoch;++g_renderEpoch;
        VERIFY(!activity_native::begin(pk,base,snap,view));
        checkMarker(points[0],false);
        --pk.epoch;--g_renderEpoch;
        ++tracking.localOrigin;++g_consumedLocalOrigin;
        VERIFY(!activity_native::begin(pk,base,snap,view));
        checkMarker(points[0],false);
        --tracking.localOrigin;--g_consumedLocalOrigin;
        ui::pausedTick=true;
        VERIFY(!vrin::haikuGazeInput() && !activity_native::begin(pk,base,snap,view));
        ui::pausedTick=false;
    }
    VERIFY(!activityBody() && !vrin::haikuChoiceInput());
    advance(16);
    {
        haiku_timing::Tick tick(true);
        checkChart();observe();sweep(-1);
        fresh(0);sweep(0);
        clockMs+=179;observe();sweep(0);
        ++clockMs;observe();sweep(-1);
        fresh(1);sweep(1);
    }
    // A gap outside the verified ticks must not keep a previous verse
    // alive, even if the simulation counter only moved forward by one.
    advance(251);
    {
        haiku_timing::Tick tick(true);
        VERIFY(!activity_native::begin(pk,base,snap,view));
        for(auto& p:points)checkMarker(p,false);
        // A resumed script can ask about these same lines again.
        sweep(-1);checkChart();fresh(2);sweep(2);
    }
    advance(16);
    {
        haiku_timing::Tick tick(true);
        clockMs+=251;checkChart();
    }
    advance(16);
    {
        // Two simulations without a picker call indicate that the game
        // has moved on, even with uninterrupted activity ownership.
        haiku_timing::Tick tick(true);
        VERIFY(!activity_native::begin(pk,base,snap,view));
        checkMarker(points[0],false);
    }
    activity_native::reset();
}
static void testQuestions(){
    g_activityMode=scripted_activity::None;g_jinMode=7;g_cineCur=1;
    advance(9);
    VERIFY(!vrin::springChoiceInput() && !cineJinNow());
    run(springX,nullptr,0x69);
    VERIFY(!vrin::springChoiceInput());
    run(springX,nullptr,0x68);
    VERIFY(vrin::springChoiceInput() && cineJinNow());
    VERIFY(activity_ui::question(ui::springMarks[frame&31],frame,u32(clockMs)));
    advance(60);run(springY,nullptr,0x69);
    VERIFY(vrin::springChoiceInput() && cineJinNow());
    ui::pausedTick=true;VERIFY(!vrin::springChoiceInput());ui::pausedTick=false;
    advance(121);g_cineCur=0;
    VERIFY(!vrin::springChoiceInput() && cineJinNow());
    advance(10250);VERIFY(cineJinNow());
    g_jinMode=1;++vrin::lookUse;advance(550);VERIFY(!cineJinNow());
    g_jinMode=7;vrin::scout=true;run(springX,nullptr,0x68);
    VERIFY(!vrin::springChoiceInput() && !cineJinNow());
    vrin::scout=false;++vrin::lookUse;
    g_jinAct=object;g_jinActId=scene_transition::beachGetUp;
    VERIFY(cineJinNow()&&!vrin::springChoiceInput());
    g_jinAct=nullptr;advance(500);VERIFY(!cineJinNow());
}
int main(){
    cameraAxes();
    using activity_native::install;
    sigOK=false;install();VERIFY(!activity_native::installed.load() && hooks==0);
    sigOK=true;install();VERIFY(activity_native::installed.load() && hooks==2);
    activity_native::originalVM=vm;activity_native::originalMarker=marker;
    for(int hz:{60,72,80,90,100,120,144,165})
        for(bool pos:{true,false})for(bool pre:{false,true})for(float units:{70.f,100.f,150.f})testHaiku(hz,pos,pre,units);
    for(bool pos:{true,false})for(bool pre:{false,true})testHaikuStalls(pos,pre);
    testQuestions();
    g_activityMode=OffH;g_jinMode=7;
    for(int j=0;j<80;j++){
        advance(15);run(sx);run(focus,points[0]);activity_native::cameraTick();
    }
    VERIFY(!vrin::haikuGazeInput()&&vrin::haikuChoiceInput()&&run(sx)==-.8f);
    activity_native::reset();VERIFY(vrin::haikuGazeInput());
    for(int j=0;j<80;j++){advance(15);run(sx);}
    VERIFY(!vrin::haikuGazeInput());
    activity_native::reset();VERIFY(vrin::haikuGazeInput());
    std::printf("Native choice replay: %d passed, %d failed, %d native dispatches, %d marker updates\n",pass,fail,nVM,nMarker);
    return fail?1:0;
}
'''
opt.out.mkdir(parents=True,exist_ok=True)
cpp=opt.out/'activity_native_test.cpp'
cpp.write_text(sample,encoding='utf8')
exe=opt.out/'activity_native_test.exe'
subprocess.run([opt.compiler/'clang++.exe','-std=c++17','-O2','-static','-I',src,cpp,'-o',exe],check=True)
subprocess.run([exe],check=True)

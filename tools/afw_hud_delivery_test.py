"""Compile the AFW HUD producer, selection, fence accounting and panel pose from the live DLL and host."""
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
host=(src/'host.cpp').read_text(encoding='utf-8')

def between(text,start,end,after=''):
    i=text.index(start,text.index(after))
    return text[i:text.index(end,i)]

lazyFollow=between(game,'static float yawOf(const float *q)', 'static void placeWorld(')
panelWrite=between(game,'            const bool afwFollow=S->afwOn','\n        }\n        ui::mode =')
layout=between(game,'struct ActivityFrame {','static void endPost() {')
layoutShot=between(host,'        const float d = S->hudDist > 0.3f ?', '        uq.layerFlags =','    static afw_hud::Panel afwPanelPose;')
wristShot=between(host,'        const float da = afwUi.layout.display(S->dispAspect), pw =','        wrq.layerFlags =')
targets=between(game,'struct Pend { u32 frame; int k;','static std::atomic<u64> lBinds')
assign=between(game,'    if (layerOn() && S) {','    worldMode =','static void beginPost() {')
validate=between(game,'static int targetAt(u32 frame) {','// contexts of UI passes')
route=between(game,'        const u32 f=frameCtr();const int k=targetAt(f); GL *gl = fastList(ctx);','    }\n    if (liveFind(ctx)','static u64 hP65(u8 *ctx) {')
retrieve=between(game,'    u32 afwHudGen=0;','    if (afwHudComplete && uidump::req.load())')
stamp=between(game,'    afw_hud::Publication hudWrite;','    {   // v8: where the picture is')
canvas=between(game,'struct CanvasMark {','static void publish(int k, u32 frame) {')
seen=between(game,'struct Seen { volatile LONG64 obj;','typedef float *(*FnMkPos)')
assert 'if(uf && !intact && !fl && !mv && !(uf&GV_UI_FULL))::wui::captureCanvas(f);' in game
assert 'if(!cropCanvas(c[i],r,S->uiW,S->uiH,afwCanvas,E))continue;' in game
budget=between(host,'static u32 wuiBudget(', 'static int g_uiFullShared')
capacity=between(game,'        const auto& hudMeta=ui::activityFrames[frame&31];','        for (int i = 0; i < nc; i++)')
dotCount=between(game,'                const int dots=afwCanvas ?', '                for (int j = 1; j <= dots; j++)')
assert 'if(!cropCanvas({},r,S->uiW,S->uiH,afwCanvas,E))return;' in game
assert 'gvWuiPick(wuiE,wuiN,eye,avail,pk,&cut,cursor)' in host
assert 'const bool cursor=afwHudMode && afwUi.fence && afw_hud::activePiece(wuiE,wuiN);' in host
space=between(game,'    GvShared::WuiSpace space{};space.frame=frame;u32 origin=UINT32_MAX;','    afwanc::Anc imageAnchor;')
world=next(line for line in game.splitlines() if 'S->wuiLocalOrigin[k]=origin;' in line).split(' nPub++;')[0]
choose=between(host,'Shown uiPick{}; u32 uiFlags = 0;', 'static u32 fgFrame = 0;')
accept=between(host,'const bool uiFresh =','    const auto latePair')
fence=between(host,'    if(afwUi.fence) {','    spectator_host::captureSubmitted','    const bool headsetListQueued=submitCl();')
room=between(host,'    static afw_hud::Panel afwPanelPose;', '    if (!theatre && (hudReleased || reuseHud)')
pose=between(host,'                float pp[3] = {0, 0, 0}, yaw = 0, pw = 0;', '                    wPlaced=false;')
assert game.index('    afw_hud::Publication hudWrite;')>game.index('q->Signal(fence,v)',game.index('    u32 afwHudGen=0;'))
assert 'if(ownFence && afwHudReaders.pending())afwHudReaders.retire' in host
resume=between(host,'    const u64 frameWaitDone = hostCpuUs();','        publishGamePose(fs,target,displayOrigin,v,hl,')
assert 'afwHudReaders.afterWait(*S,ownFence);' in resume
assert 'uq.eyeVisibility = XR_EYE_VISIBILITY_BOTH;' in host
assert 'else { uq.space = viewSp; uq.pose.orientation.w = 1;' in host
assert host.count('fullUiView(shown[e],uiDisplayViews[e],views,ep,')==2

t=r'''
#include "afw_hud.h"
#include "activity_ui.h"
#include "world_ui_pieces.h"
#include <atomic>
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cmath>
#include <cstring>
using u32=uint32_t;using u64=uint64_t;
static GvShared data{},*S=&data;
struct FramePkt{
    u32 frame=0,epoch=7;int eye=0;
    bool afwRender=true,valid=true,flat=false;
    volatile LONG seq=0;
    struct {u32 localOrigin=3;}tracking;
};
FramePkt g_cur{},g_ring[32]{};
static u32 frameCtr(){return g_cur.frame;}
static u64 pixels[GV_UITEX+1]{};
static u32 flags=GV_UI_WORLD;
namespace r3m{
afwm::Pose P(const GvPose& g){afwm::Pose p;memcpy(&p,&g,sizeof p);return p;}
}
namespace ui{
static std::atomic<u32> shNext{0};
static std::atomic<SIZE_T> shRtv[GV_UITEX+1];
static std::atomic<int> sh[GV_UITEX+1];
static int afwHudBusy=0,afwHudRejected=0,lCopies=0,rdNoK=0,rightSkip=0;
bool layerOn(){return true;}
using GL=int;
static GL*fastList(void*ctx){return (GL*)ctx;}
void cineCopy(GL*,int,u32){}
void cineRead(u32){}
u32 activityFlags(u32,const FramePkt&,activity_ui::Canvas&){return flags;}
''' + layout + targets + validate + r'''
static std::atomic<u32> rbFrame[8]{};
void pass65(int* ctx,bool corruptCur){
    struct{bool ok;int eye;}cur{true,corruptCur?1-g_cur.eye:g_cur.eye};
''' + route + r'''
}
int render(u32 frame,int eye,bool privateRT=true,bool corruptCur=true){
    g_cur.frame=frame;g_cur.eye=eye;g_cur.afwRender=S->afwOn!=0;g_ring[frame&31]=g_cur;
    shRtv[afw_hud::scratch]=privateRT;
''' + assign + r'''
    const int k=targetAt(frame);
    int ctx=1;
    // Both views bind this target, even if pass 65 suppresses publication.
    if(k>=0){
        pixels[k]=u64(frame)*2+eye;
        if(k<GV_UITEX && kOf[frame&31].afwGen)afwClear[k]=clearTag(frame,(u32)S->uiGen);
    }
    pass65(&ctx,corruptCur);
    return k;
}
}

''' + budget + r'''
namespace vrin{
static bool held=false;
static bool thrHudNow(){return held;}
struct GwArc {int n=0,kind=0;};
static std::atomic<bool> gwGameArcMode{false};
constexpr int GW_N=2;
struct Meta {bool aimed;};
static const Meta gwInfo[GW_N]={{false},{true}};
}
struct Captured {
    u32 frame=121;
    bool valid=true;
    struct {bool valid=true,inputsValid=true;struct {u32 poseValid=1;}hand[1];}tracking;
    struct { bool valid=true; }bowUi;
    vrin::GwArc uiArc{};
};
int capacity(bool afwCanvas,Captured captured,int& nc,u32 origin=3){
    const u32 frame=121;
''' + capacity + r'''
    return markerLimit;
}
int dots(bool afwCanvas,int n){
''' + dotCount + r'''
    return dots;
}
static void crowded(){
    S->uiW=2280;S->uiH=2432;Captured c{};int nc=16;
    auto& m=ui::activityFrames[121&31];m.frame=121;
    assert(capacity(true,c,nc)==12 && nc==16);
    assert(capacity(false,c,nc)==16);
    assert(capacity(true,c,nc,UINT32_MAX)==16);
    m.noMarkers=true;assert(capacity(true,c,nc)==12 && !nc);
    nc=16;assert(capacity(false,c,nc)==16 && nc==16);
    m.noMarkers=false;vrin::held=true;
    assert(capacity(true,c,nc)==12 && nc==16);
    assert(capacity(false,c,nc)==16 && !nc);
    vrin::held=false;
    for(bool *q:{&c.valid,&c.tracking.valid,&c.tracking.inputsValid,&c.bowUi.valid}){
        *q=false;assert(capacity(true,c,nc)==16);*q=true;
    }
    ++c.frame;assert(capacity(true,c,nc)==16);--c.frame;
    c.tracking.hand[0].poseValid=0;assert(capacity(true,c,nc)==16);
    c.uiArc.n=3;c.uiArc.kind=1;assert(capacity(true,c,nc)==14);
    vrin::gwGameArcMode=true;assert(capacity(true,c,nc)==16);
    vrin::gwGameArcMode=false;c.tracking.hand[0].poseValid=1;
    assert(capacity(true,c,nc)==10 && capacity(false,c,nc)==16);
    for(int n=0;n<=GV_WUI_N-2;n++){
        int d=dots(true,n);assert(d>=0 && d<=10 && n+d+2<=GV_WUI_N);
        assert(dots(false,n)==10);
    }
    const float eye[3]={};
    GvShared::Wui pieces[GV_WUI_N]{};
    int cases=0;
    for(int kind:{4,9,10}){
        for(int j=0;j<GV_WUI_N;j++){
            auto& e=pieces[j];e.size[0]=e.size[1]=.2f;e.kind=kind==4 ? 11 : 8;
        }
        assert(!afw_hud::activePiece(pieces,GV_WUI_N));
        const int preferred=kind==4 ? 12 : 14;
        pieces[preferred].kind=kind;
        if(kind==4)pieces[13].kind=5;
        for(int j=(kind==4 ? 14 : 15);j<GV_WUI_N;++j){
            pieces[j].kind=7;pieces[j].size[0]=pieces[j].size[1]=.0005f;
        }
        assert(afw_hud::activePiece(pieces,GV_WUI_N));
        for(u32 used=1;used<=4;++used)for(u32 limit=used;limit<=used+GV_WUI_N+4;++limit){
            u32 idx[GV_WUI_N],cut=0;
            const u32 avail=wuiBudget(limit,used,true);
            const auto kept=gvWuiPick(pieces,GV_WUI_N,eye,avail,idx,&cut,true);
            assert(kept<=avail && kept+cut==(kind==4?14:15));
            if(limit<=used+1)assert(!kept);
            else assert(kept && limit>used+kept);
            bool cursor=false,companion=false;
            for(u32 j=0;j<kept;++j){
                if(j)assert(idx[j]>idx[j-1]);
                cursor|=pieces[idx[j]].kind==kind;companion|=pieces[idx[j]].kind==5;
            }
            assert(cursor==bool(avail) && companion==(kind==4 && avail>=2));++cases;
        }
        u32 idx[GV_WUI_N],cut=0;
        assert(gvWuiPick(pieces,GV_WUI_N,eye,1,idx,&cut)==1 && idx[0]==0);
        pieces[1].kind=GV_WUI_INVESTIGATE;
        assert(gvWuiPick(pieces,GV_WUI_N,eye,1,idx,&cut,true)==1 && idx[0]==1);
        assert(gvWuiPick(pieces,GV_WUI_N,eye,2,idx,&cut,true)==2 && idx[0]==1 && idx[1]==preferred);
    }
    printf("PASS AFW crowded marker capacity, frame-owned suppression and %d layer budgets with fade and original priorities\n",cases);
}
namespace wui{
''' + seen + r'''
constexpr int NSEEN=1024;
Seen seen[NSEEN]{};
bool hooked=true,wOn=true,wHealth=true,wAware=true,wIcon=true;
u64 vtPrompt=11,vtHealth=22,vtAware=33,vtMapIcon=44,nHbCand=0;
int xRowOf(u64 vt){return vt==55 ? 0 : -1;}
''' + canvas + r'''
void canvasTest(){
    struct Object {u64 vt;char padding[0x180-8];float point[2];};
    static_assert(offsetof(Object,point)==0x180);
    Object objects[49]{};
    CanvasMark c[48];
    S->afwOn=1;
    auto setup=[&](int n){
        for(int i=0;i<n;i++){
            auto& obj=objects[i];obj.vt=11*(1+i%5);obj.point[0]=10+i;obj.point[1]=20+i;
            auto& sl=seen[i];sl.obj=LONG64(&obj);sl.vt=obj.vt;sl.at=GetTickCount64();
            sl.wx=24+i;sl.wy=8;sl.wz=3;sl.wok=1;sl.cueOnly=false;
        }
    };
    setup(1);
    ui::render(410,0);captureCanvas(410);
    // While the left UI is awaiting Present, the same live widget moves in
    // eye B. The stored screen location and game anchor must not follow it.
    ui::render(411,1);objects[0].point[0]=-40;seen[0].wx=75;captureCanvas(411);
    assert(!capturedMarks(c,411,1,7));
    assert(capturedMarks(c,410,1,7)==1 && c[0].x==10 && c[0].gw[0]==24);
    assert(canvasMarks(c,GetTickCount64(),false)==1 && c[0].x==-40 && c[0].gw[0]==75);
    assert(!capturedMarks(c,410,2,7) && !capturedMarks(c,410,1,8));
    objects[0].vt++;assert(!capturedMarks(c,410,1,7));--objects[0].vt;
    auto& f=canvasFrames[410&31];++f.seq;assert(!capturedMarks(c,410,1,7));++f.seq;
    ui::render(442,0);captureCanvas(442);assert(!capturedMarks(c,410,1,7));
    assert(capturedMarks(c,442,1,7)==1 && c[0].x==-40);
    setup(49);ui::render(444,0);captureCanvas(444);assert(capturedMarks(c,444,1,7)==48);
    seen[0].at=GetTickCount64()-151;seen[1].cueOnly=true;objects[2].point[1]=NAN;
    ui::render(446,0);captureCanvas(446);assert(capturedMarks(c,446,1,7)==46);
    const float r[4]={-60,-30,120,60};
    int clipped=0;
    for(const int w:{1920,2280,2904,4096})for(const int h:{1080,2432,3104}){
        for(int x:{-1010,-960,-930,0,930,960,1010})for(int y:{-550,-540,0,540,550}){
            CanvasMark m{};m.x=x;m.y=y;
            GvShared::Wui legacy{},afw{};legacy.size[0]=.24f;legacy.size[1]=.12f;afw=legacy;
            assert(cropCanvas(m,r,w,h,false,legacy));
            assert(cropCanvas(m,r,w,h,true,afw));
            assert(!memcmp(legacy.px,afw.px,sizeof legacy.px));
            assert(legacy.size[0]==.24f && legacy.size[1]==.12f && !legacy.off[0] && !legacy.off[1]);
            assert(afw.px[0]>=0 && afw.px[1]>=0 && afw.px[0]+afw.px[2]<=w && afw.px[1]+afw.px[3]<=h);
            const int x0=int((m.x-60+960)/1920.f*w),x1=int((m.x+60+960)/1920.f*w);
            const int y0=int((540-(m.y+30))/1080.f*h),y1=int((540-(m.y-30))/1080.f*h);
            assert(fabsf(afw.size[0]/afw.px[2]-.24f/(x1-x0))<1e-6f);
            assert(fabsf(afw.size[1]/afw.px[3]-.12f/(y1-y0))<1e-6f);
            assert(fabsf((afw.off[0]-.5f*afw.size[0])-(-.12f+(afw.px[0]-x0)*.24f/(x1-x0)))<1e-6f);
            assert(fabsf((afw.off[1]+.5f*afw.size[1])-(.06f-(afw.px[1]-y0)*.12f/(y1-y0)))<1e-6f);
            clipped+=(x0<0 || x1>w || y0<0 || y1>h);
        }
    }
    printf("PASS HUD frame-owned marks, identity/revision checks and %d screen-edge crops at constant pixel scale\n",clipped);
}
void publish(int k,u32 frame){
    auto& ws=S->wui[k];GvShared::Wui el[GV_WUI_N]{};int n=0;
''' + space + world + r'''
}
}
static int present(u32 frame,u64 v){
    auto pk=g_ring[frame&31];int uiK=-1;
''' + retrieve + stamp + r'''
    return uiK;
}
struct Shown{bool valid=false;u32 frame=0,epoch=7,localOrigin=3,flags=0,tex=0;u64 fence=0;};
static afw_hud::Readers afwHudReaders;
static bool uiTex[GV_UITEX]={true,true,true};
static LONG imageEpoch=7,uiGenOpen=1;
static u32 displayOrigin=3;
static bool originTimeValid=true,useGame=true;
afw_hud::Sample afwSelected{};
namespace wrist{float widthM=.1f;int px[4]={0,0,400,200};}
struct {bool sc=true,broken=false,everReleased=true;u32 w=2280,h=2432;}uiSc;
static int display(u32 frame,u64 done,u64 gpu,int eye=0,u32 sceneFlags=0,
                   bool acquire=true,bool fallback=false,u32 offset=0,bool skipKey=false,bool wrAcq=false,bool afwHold=false,bool mirrorDraw=false){
    Shown pick[2]{};
    int afwA=fallback?-1:eye;
    Shown& active=pick[eye];
    active.valid=true;active.flags=sceneFlags;active.frame=frame-!!(sceneFlags&GV_SLOT_AFW_SECOND);
    active.epoch=imageEpoch;active.localOrigin=displayOrigin;
    active.fence=u64(frame)+offset;
''' + choose + accept + r'''
    afwSelected=afwUi;
    const bool uiAcq=acquire && uiFresh;
    afw_hud::KeyRegion hudRegion{};hudRegion.draw=!skipKey;
    const u64 ownVal[1]={gpu};const int ring=0;
''' + fence + r'''
    if(uiFresh){
        if(afwHudMode)assert(pixels[uiPick.tex]==u64(uiPick.frame)*2);
        assert(!afwHudMode || (uiPick.fence<=active.fence && u32(frame-uiPick.frame)<=3u));
        return uiPick.frame;
    }
    return -1;
}
struct Vec{float x=0,y=0,z=0;};
struct Pose{Vec position;};
struct View{Pose pose; float tangents[4];};
Vec panelPosition{};float panelWidth=0,panelHeight=0,wristHeight=0;
// Independent predictions can be refined by a runtime even at identical
// timestamps. Keep the original fallback tests below without a late query.
constexpr int XR_TYPE_SPACE_LOCATION=1,viewSp=5,local=2;
struct XrSpaceLocation{int type;Pose pose;};
static int centreMode=0,queries=0;
static int64_t target,expectedTime;
static Vec direct{};
static int xrLocateSpace_(int source,int dest,int64_t when,XrSpaceLocation* out){
    assert(source==viewSp && dest==local && when==expectedTime && out->type==XR_TYPE_SPACE_LOCATION);
    ++queries;
    out->pose.position=direct;
    if(centreMode==3)out->pose.position.x=NAN;
    return centreMode==1?0:centreMode==3?0:-1;
}
namespace xr_pose_validity { static bool space(int result,const XrSpaceLocation&){return !result;} }
bool placement(float x,float prediction,u32 uiFlags=GV_UI_WORLD,int failure=0,int64_t displayNs=0){
    struct {int64_t predictedDisplayTime;}fs{displayNs};
    const bool afwHudMode=failure!=1;
    target=displayNs+(prediction!=0.f ? 34000000 : 0);
    expectedTime=displayNs;
    direct={x,1.45f,-.04f};
    auto afwUi=afwSelected;if(!afwUi.fence)afwUi.fence=3;
    bool views=failure!=2,viewsD=views && failure!=3,headOk=failure!=4,theatre=failure==5,
        presentationHold=failure==6,hideRoomPanel=failure==7,hudReleased=failure!=8,reuseHud=false,layerOk=failure!=9;
    struct {Pose pose;}hl{{{x+prediction,1.45f,-.04f}}};
    View v[2]{},uiDisplayViews[2]{};
    for(int e=0;e<2;++e){
        float eye=e?.036f:-.030f;
        v[e].pose.position={x+prediction+eye,1.45f,.01f};
        uiDisplayViews[e].pose.position={x+eye,1.45f,.01f};
        if(centreMode==1) v[e].pose.position.x+=(queries&1)?-.004f:.004f;
        if(!views)v[e].pose.position={NAN,NAN,NAN};
        if(!viewsD)uiDisplayViews[e].pose.position={NAN,NAN,NAN};
        v[e].tangents[0]=e?-.91f:-1.25f;
        uiDisplayViews[e].tangents[0]=e?-.78f:-1.16f;
    }
''' + layoutShot + r'''
    {
''' + wristShot + r'''
        wristHeight=hM;
    }
''' + room + pose + r'''
        panelWidth=pw;panelHeight=panelWidth*uiInvA;
        panelPosition={pp[0],pp[1],pp[2]};
        return true;
    }
    return false;
}
void sizes(){
    S->hudDist=1.6f;S->hudDown=3;S->uiWidth=2.f;S->uiYaw=0;
    S->uiPoseOk=1;S->uiPanelLocalOrigin=3;S->uiPoseSeq=0;
    S->uiW=uiSc.w;S->uiH=uiSc.h;
    // Simulate a 16:9 layout and 55-degree HUD. Change F9 and aspect before
    // Present. Both the panel and the wrist must use the original geometry.
    u32 f=512;S->afwOn=1;flags=GV_UI_WORLD;
    for(float ar:{16.f/9,4.f/3,2.39f,0.f})for(float width:{20.f,55.f,90.f,120.f}){
        ui::render(f,0);ui::activityFrames[f&31]={f,false,true,ar,width};
        S->hudDeg=75.f;S->dispAspect=1.25f;
        assert(present(f,f)>=0 && display(f,f,f)==int(f));
        assert(placement(0,0));
        const float actual=ar>0 ? ar : float(uiSc.w)/uiSc.h;
        const float expected=2*1.6f*tanf(.5f*width/57.29578f);
        assert(fabsf(panelWidth-expected)<1e-6f && fabsf(panelHeight-expected/actual)<1e-6f);
        assert(fabsf(wristHeight-(.1f*200/uiSc.h)/(400.f/uiSc.w)/actual)<1e-6f);
        afwHudReaders.retire(*S,f);f+=2;
    }
    afwSelected={};
    const float invalid[]={0,-1,INFINITY,NAN,200};
    for(float value:invalid){
        afwSelected.layout={value,value};
        assert(afwSelected.layout.angle(75)==75 && afwSelected.layout.display(1.25f)==1.25f);
        assert(placement(0,0) && panelWidth==S->uiWidth && panelHeight==S->uiWidth/1.25f);
    }
    afwSelected={};
    puts("PASS frame-owned AFW layout, 16 width/aspect changes, wrist consistency and invalid-metadata fallback");
}
void panels(){
    S->hudDist=1.6f;S->hudDown=3;S->uiWidth=1.67f;S->uiYaw=0;
    S->uiPoseOk=1;S->uiPanelLocalOrigin=3;S->uiPos[0]=100;
    // The missed seqlock must retain the room heading instead of resetting
    // it to a 30 degree head turn, a possible 82.8 cm jump at this distance.
    float maximum=0;
    for(int hz:{60,72,75,80,90,100,120,144,165,180,240})for(int i=0;i<3*hz;++i){
        const float x=.18f*sinf(float(i)*4.f/hz);
        const float lead=i&1?.0428f:.0132f;
        S->uiPoseSeq=(i%9==8);
        assert(placement(x,lead));
        float error=fabsf(panelPosition.x-x);maximum=fmaxf(maximum,error);
        assert(error<1e-6f);
        assert(fabsf(panelPosition.y-(1.45f-1.6f*tanf(3/57.2957795f)))<1e-6f);
        assert(fabsf(panelPosition.z+1.64f)<1e-6f);
    }
    S->uiPoseSeq=0;centreMode=1;queries=0;
    for(int hz:{60,72,75,80,90,100,120,144,165,180,240})for(int i=0;i<3*hz;++i){
        float x=.15f*sinf(2.827f*i/hz);
        assert(placement(x,.03f,GV_UI_WORLD,0,1000000000ll+i*1000000000ll/hz));
        assert(fabsf(panelPosition.x-x)<1.e-6f);
        assert(fabsf(panelPosition.y-(1.45f-1.6f*tanf(3/57.2957795f)))<1.e-6f);
        assert(fabsf(panelPosition.z+1.64f)<1.e-6f);
    }
    printf("PASS %d single-locate AFW room poses with alternating 4 mm prediction refinements at 60 to 240 Hz\n",queries);
    const int calls=queries;
    assert(placement(.15f,0.f) && queries==calls);    // Already located VIEW on display clock.
    for(int i:{1,4,5,6,7,8,9})assert(placement(0,.035f,GV_UI_WORLD,i) && queries==calls);
    for(u32 bit:{u32(GV_UI_FULL),u32(GV_UI_NOPANEL),u32(GV_UI_HAIKU),u32(GV_UI_SPRING)})
        assert(placement(.15f,.01f,GV_UI_WORLD|bit) && queries==calls);
    centreMode=3;
    assert(placement(.14f,.03f) && fabsf(panelPosition.x-.14f)<1.e-6f);
    centreMode=0;
    for(int i=1;i<=9;i++){
        S->uiPoseSeq=0;assert(placement(0,.035f));assert(placement(0,.035f,GV_UI_WORLD,i));
        // If only the early or late eyes are unavailable, the room panel
        // is still visible. Use its valid head pose on the same timeline.
        if(i==2 || i==3){
            assert(fabsf(panelPosition.x-.035f)<1.e-6f);
            S->uiPoseSeq=1;assert(placement(0,.035f,GV_UI_WORLD,i));
            ++imageEpoch;
            assert(!placement(0,.035f,GV_UI_WORLD,i));
        }else assert(panelPosition.x==100);
        S->uiPoseSeq=1;assert(!placement(0,.035f));
    }
    for(u32 bit:{u32(GV_UI_FULL),u32(GV_UI_NOPANEL),u32(GV_UI_HAIKU),u32(GV_UI_SPRING)}){
        S->uiPoseSeq=0;assert(placement(0,0));assert(placement(0,0,GV_UI_WORLD|bit));
        S->uiPoseSeq=1;assert(!placement(0,0));
    }
    for(int i=0;i<4;i++){
        S->uiPoseSeq=0;S->uiPanelLocalOrigin=displayOrigin;assert(placement(0,0));
        S->uiPoseSeq=1;
        if(i==0)++S->theaterRecenter;
        if(i==1)++uiGenOpen;
        if(i==2)++imageEpoch;
        if(i==3)++displayOrigin;
        assert(!placement(0,0));
    }
    S->uiPoseSeq=0;assert(!placement(0,0));S->uiPanelLocalOrigin=displayOrigin;
    S->uiYaw=.43f;
    assert(placement(.1f,.03f));assert(fabsf(panelPosition.x-(.1f-1.6f*sinf(.43f)))<1e-6f);
    S->uiPoseSeq=1;for(int i=0;i<3;i++)assert(placement(0,0));
    assert(!placement(0,0));
    S->uiPoseSeq=0;assert(placement(0,0));S->uiPoseOk=0;assert(!placement(0,0));
    S->uiPoseSeq=1;assert(!placement(0,0));
    printf("PASS AFW display-time positional error %.3f micrometres max, authored room heading, transient write and 17 reset cases\n",maximum*1e6f);
}


// The game can leave ROOM before the display has the next complete FULL
// image. Keep the old ROOM pose only while that exact image is still held.
void roomToFull(){
    constexpr float yaw=.52f;

    int cases=0;
    for(u32 flags:{u32(GV_UI_WORLD),u32(GV_UI_WORLD|GV_UI_INTACT),
                   u32(GV_UI_WORLD|GV_UI_INTACT|GV_UI_AFW_PAUSE)})
    for(int hz:{60,72,75,80,90,100,120,144,165,180,240}){
        int64_t tick=2000000000ll;
        auto now=[&](){return tick+=1000000000ll/hz;};
        auto room=[&](){
            S->uiPoseOk=1;S->uiPanelSerial=6;S->uiFollowRate32=0;S->uiFollowLimit=0;
            S->uiPanelLocalOrigin=displayOrigin;S->uiPoseSeq=0;
            S->uiYaw=yaw;S->uiWidth=1.67f;S->hudDist=1.6f;S->hudDown=3;
            afwSelected={};afwSelected.frame=36275;afwSelected.fence=11816;afwSelected.tex=1;
            afwSelected.flags=flags;
            assert(placement(0,0,flags,0,now()));
            S->uiPoseOk=0;S->uiPanelSerial=0;S->uiYaw=0;S->uiWidth=0;
        };
        room();
        for(int i=1;i<=3;++i) {
            const float x=.01f*i;
            assert(placement(x,.035f,flags,0,now()));
            assert(fabsf(panelPosition.x-(x-1.6f*sinf(yaw)))<1.e-6f);
            assert(fabsf(panelPosition.z-(-.04f-1.6f*cosf(yaw)))<1.e-6f);
            ++cases;
        }
        assert(!placement(.04f,.035f,flags,0,now()));
        assert(!placement(.05f,.035f,flags,0,now()));
        for(int i=0;i<18;++i){
            room();
            if(i==0)++afwSelected.frame;
            if(i==1)++afwSelected.fence;
            if(i==2)++afwSelected.tex;
            if(i==3)++uiGenOpen;
            if(i==4)++imageEpoch;
            if(i==5)++displayOrigin;
            if(i==6)++S->uiPanelLocalOrigin;
            if(i==7)++S->theaterRecenter;
            if(i==8)++S->uiPanelSerial;
            if(i==9)++S->uiFollowLimit;
            if(i==10)++S->uiFollowRate32;
            if(i==11)afwSelected.flags^=GV_UI_INTACT;
            if(i==12)assert(!placement(.1f,0,GV_UI_FULL,0,now()));
            if(i==13)assert(!placement(.1f,0,GV_UI_WORLD|GV_UI_HAIKU,0,now()));
            if(i==14)assert(!placement(.1f,0,GV_UI_WORLD,4,now()));
            if(i==15)assert(!placement(.1f,0,GV_UI_WORLD,1,now()));
            if(i==16)afwSelected.revision+=2;
            if(i==17)tick+=100000000;
            assert(!placement(.08f,0,flags,0,now()));
            ++cases;
        }
        room();
        assert(placement(.01f,0,flags,0,now()));
        S->uiPoseOk=1;S->uiPanelSerial=7;S->uiYaw=-yaw;S->uiWidth=1.7f;
        assert(placement(.09f,0,flags,0,now()));
        assert(fabsf(panelPosition.x-(.09f+1.6f*sinf(yaw)))<1.e-6f);
        ++cases;
    }
    afwSelected={};
    S->uiPoseOk=0;S->uiPanelSerial=0;
    printf("PASS %d AFW room image handoffs, same image only, live translation and immediate recovery\n",cases);
}

namespace turnTest {
static u64 tick=0;
static struct {float followDeg=35,followSpeed=90,hudDist=1.6f,hudDown=3;}g_ui;
namespace ui{
static std::atomic<int> placeReq{},hudDeg{55};
static struct {bool on;float P[3],w;}wp;
static void logf(const char*,...){}
#define GetTickCount64() tick
''' + lazyFollow + r'''
#undef GetTickCount64
}
void publish(){
''' + panelWrite + r'''
}
constexpr float rad=.01745329252f;
void head(float yaw,float pitch,float roll){
    float a=yaw*.5f,b=pitch*.5f,c=roll*.5f;
    auto* q=S->head.q;
    q[0]=cosf(a)*sinf(b)*cosf(c)+sinf(a)*cosf(b)*sinf(c);
    q[1]=sinf(a)*cosf(b)*cosf(c)-cosf(a)*sinf(b)*sinf(c);
    q[2]=cosf(a)*cosf(b)*sinf(c)-sinf(a)*sinf(b)*cosf(c);
    q[3]=cosf(a)*cosf(b)*cosf(c)+sinf(a)*sinf(b)*sinf(c);
}
float shown(int64_t time,bool collision=false,int failure=0){
    if(collision)++S->uiPoseSeq;
    assert(placement(0,.035f,GV_UI_WORLD,failure,time));
    if(collision)++S->uiPoseSeq;
    const float center=(failure==2 || failure==3) ? .035f : 0.f;
    return atan2f(center-panelPosition.x,-panelPosition.z-.04f);
}
float delta(float a,float b){return atan2f(sinf(a-b),cosf(a-b));}
// The game can deliver its final snap a few displays after its active
// command. Slow, irregular producers must not let the panel overshoot the
// target and then animate backwards. Include an abrupt direction change.
void endpoints(){
    u32 seed=0x241;int turns=0,changes=0;
    auto jitter=[&](){seed=1664525*seed+1013904223;return .85+.30*double(seed)/4294967296.;};
    for(int hz:{72,90,120})for(int game:{30,45,60,hz})for(int speed:{90,720})
    for(int sign:{1,-1})for(int trial=0;trial<12;++trial){
        const u64 start=tick+4000;
        g_ui.followSpeed=float(speed);
        float prev=0,goal=0;int rate=0;
        double render=0,last=0;
        for(double t=0;t<4;t+=jitter()/hz){
            while(render<=t){
                tick=start+u64(floor(render*64)*15.625);
                goal=render<=0 ? 0 : (trial&1)&&render>.85 ? -sign*26.f*rad : sign*(96+trial)*rad;
                head(goal,0,0);ui::follow(render==0);publish();render+=jitter()/game;
            }
            const float angle=shown(int64_t(start)*1000000+int64_t(t*1.e9));
            const float step=delta(angle,prev);
            assert(fabsf(step)<=float(speed*rad*(t-last))+2.e-6f);
            if(!(trial&1))assert(sign*step>=-2.e-6f && sign*(goal-angle)>=-2.e-6f);
            if(rate*S->uiFollowRate32<0)++changes;
            if(S->uiFollowRate32)assert(step*(S->uiFollowRate32>0?1:-1)>=-2.e-6f);
            rate=S->uiFollowRate32;
            prev=angle;last=t;
        }
        assert(!rate && fabsf(delta(goal,prev))<2.e-6f);++turns;
    }
    assert(changes>0);
    printf("PASS %d interrupted or completed turns, %d live reversals, 30+ game Hz and up to 720 deg/s, bounded motion and exact stops\n",turns,changes);
}
// Crossing straight up or down reverses projected forward without
// changing the wearer's heading. A real turn after looking up still works.
void nearVertical(){
    const auto speed=g_ui.followSpeed;
    g_ui.followSpeed=90;
    int count=0;
    for(int hz:{60,72,75,80,90,100,120,144,165,180,240})
    for(int sgn:{1,-1})for(float yaw:{0.f,1.32f,-1.22f,3.f}){
        const u64 start=tick+5000;
        for(int i=0;i<6*hz;++i){
            const float t=float(i)/hz;
            const float tilt=fminf(1.f,fmaxf(0.f,fminf(t-.5f,4.5f-t)));
            tick=start+u64(floor(t*64)*15.625);
            head(yaw,sgn*(52+40*tilt)*rad,.2f*sinf(7.2f*t));
            ui::follow(i==0);publish();
            const float angle=shown(int64_t(start)*1000000+i*1000000000ll/hz);
            assert(fabsf(delta(angle,yaw))<2.e-6f);
        }
        for(int i=6*hz;i<8*hz;++i){
            tick=start+u64(i*1000/hz);
            head(yaw+.8f,sgn*74.f*rad,0);
            ui::follow(false);publish();
            const float angle=shown(int64_t(start)*1000000+i*1000000000ll/hz);
            if(i<6*hz+hz/2)assert(fabsf(delta(angle,yaw))<2.e-6f);
            if(i==8*hz-1)assert(fabsf(delta(angle,yaw+.8f))<2.e-6f);
        }
        // Deliberate placement still wins while looking down.
        tick+=17;
        head(yaw,sgn*86.f*rad,0);ui::placeReq=1;ui::follow(false);publish();
        assert(fabsf(delta(shown(int64_t(tick)*1000000),yaw))<1.e-5f);
        ++count;
    }
    g_ui.followSpeed=speed;
    printf("PASS %d AFW near-vertical holds, subsequent turns and manual placements\n",count);
}
void turns(){
    data={};S->afwOn=S->poseValid=1;S->hostRecenterSeq=displayOrigin;
    S->hudDist=g_ui.hudDist;S->hudDown=g_ui.hudDown;
    assert(!S->uiPanelSerial && !S->uiFollowRate32 && !S->uiFollowLimit);
    nearVertical();ui::wPanelSerial=UINT8_MAX;
    int backward=0,samples=0,lostEarly=0,lostLate=0;
    // The recorded Windows timer advanced in 0, 15 and 16 ms steps. During
    // a steady head sweep the old quad reversed every time a tick repeated.
    for(int degrade:{0,1})for(int hz:{72,80,90,120,144})for(int game:{45,60,hz})for(int sign:{1,-1}){
        const u64 start=tick+4000;
        float last=0,old=0;
        int k=0;
        for(int i=0;i<2*hz;i++){
            const double t=double(i)/hz;
            const int failure=degrade && t>1.25 && t<1.75 ? (i%19==3 ? 2 : i%19==11 ? 3 : 0) : 0;
            // Initial locate failure invalidates the game ticket. The
            // later display locate can fail after a valid game ticket.
            S->poseValid=failure!=2;
            while(double(k)/game<=t+1.e-7){
                const double sample=double(k)/game;
                tick=start+u64(floor(sample*64)*15.625);
                head(sign*float(145+60*sample)*rad,1.37f*sinf(4*sample),.48f*cosf(5*sample));
                ui::follow(k++==0);publish();
            }
            assert(S->uiPanelSerial && (!S->uiFollowRate32==!S->uiFollowLimit));
            const float angle=shown(int64_t(start)*1000000+i*1000000000ll/hz,t>1.3 && i%17==0,failure);
            if(t>1.2 && t<1.8){
                assert(S->uiFollowRate32==sign*90*32 && S->uiFollowLimit==241);
                if(!degrade && sign*delta(S->uiYaw,old)<60*rad/hz)++backward;
                assert(fabsf(sign*delta(angle,last)-90*rad/hz)<2.e-6f);
                if(!degrade)++samples;
                lostEarly+=failure==2;lostLate+=failure==3;
            }
            last=angle;old=S->uiYaw;
        }
        assert(S->uiFollowRate32);
        // No unbounded rotation while producer frames are stalled.
        int64_t time=int64_t(start+2000)*1000000;
        for(int i=0;i<20;i++)last=shown(time+=11000000);
        assert(fabsf(delta(last,S->uiYaw))<=90*rad*.061f && last==shown(time+=11000000));
        // A gesture midway through a turn places the panel immediately.
        auto serial=S->uiPanelSerial;
        head(-1.3f,.21f,.4f);ui::placeReq=1;ui::follow(false);publish();
        assert(S->uiPanelSerial!=serial && !S->uiFollowRate32 && !S->uiFollowLimit);
        assert(fabsf(shown(time+=11000000)+1.3f)<1.e-6f);
    }
    assert(backward>0 && lostEarly>0 && lostLate>0);endpoints();
    printf("PASS same AFW room turn across %d missing game and %d missing display eye locates, valid predicted head only\n",lostEarly,lostLate);
    // Disabled, pre-command, invalid or restarted timelines must use the
    // exact absolute heading, including a simultaneous shared-memory write.
    S->afwOn=0;publish();assert(!S->uiPanelSerial && !S->uiFollowRate32 && !S->uiFollowLimit);
    S->uiYaw=.53f;S->uiFollowRate32=2880;
    assert(fabsf(shown(100000000)-.53f)<1.e-6f && fabsf(shown(110000000,true)-.53f)<1.e-6f);
    S->uiPanelSerial=7;S->uiFollowLimit=241;S->uiFollowRate32=INT16_MIN;S->uiYaw=-.75f;
    assert(fabsf(shown(120000000)+.75f)<1.e-6f);
    S->uiFollowRate32=2880;
    for(int64_t time:{130000000,120000000,0,200000000,305000000}){
        S->uiYaw+=.13f;assert(fabsf(shown(time)-S->uiYaw)<1.e-6f);
    }
    // Partial metadata never drives an active turn, even if the clock and
    // serial are otherwise continuous. Old DLLs zero all four bytes.
    for(int bad=0;bad<4;++bad){
        S->uiFollowRate32=bad==2?0:2880;
        S->uiPanelSerial=bad==3?0:7;
        S->uiFollowLimit=bad==0?0:bad==1?242:241;
        S->uiYaw-=.35f;assert(fabsf(shown(310000000+bad*11000000)-S->uiYaw)<1.e-6f);
    }
    printf("PASS %d AFW display-rate room-panel samples, %d reversals prevented, both directions, wrap, pitch, roll, gesture, timer and stall\n",samples,backward);
}
}

// Simulate long host stalls, skipped game Presents, projection changes,
// temporary view loss, eye-order changes and disappearing private storage.
// Each borrowed texture retains its exact pixels until the host fence.
static void pressure(){
    afwHudReaders={};afwSelected={};data={};g_cur={};
    for(auto& k:ui::pend)k={};
    for(auto& k:ui::kOf)k={};
    S->uiGen=uiGenOpen=1;displayOrigin=3;imageEpoch=7;
    u32 seed=317,skip=0,success=0,busy=0,hidden=0,menus=0,saturated=0,transition=0;
    auto next=[&](){seed=1664525*seed+1013904223;return seed;};
    u32 gpu=100,done=90;
    u64 content[GV_UITEX]{};
    auto verify=[&](){
        for(int k=0;k<GV_UITEX;k++){
            const auto h=afwHudReaders.held[k];
            if(!h.generation)continue;
            assert(h.generation==u32(uiGenOpen) && h.until>done);
            assert(S->ui[k].uiAccess==afw_hud::token(h.generation,afw_hud::Reading));
            assert(content[k]==pixels[k] && pixels[k]==u64(S->ui[k].frame)*2);
        }
    };
    int mode=-1;u32 first=0;
    for(u32 i=0;i<65536;++i){
        const u32 f=900+i;
        // 0 AFW, 1 menu, 2 fixed, 3 native, 4 swapped, 5 AER.
        const int nextMode=(i/37)%6;
        if(mode!=nextMode){
            if(afwHudReaders.pending())++transition;
            mode=nextMode;++imageEpoch;first=f;
        }
        const bool afw=(mode&1)==0,fixed=mode==2,menu=mode==1;
        S->afwOn=afw;S->afwDebug=fixed ? 16 : 0;
        if((next()>>22)==0){++displayOrigin;++imageEpoch;first=f;}
        if(!(i%1039)){
            done=gpu;afwHudReaders.retire(*S,done);assert(!afwHudReaders.pending());
            S->uiGen=++uiGenOpen;first=f;
        }
        g_cur.epoch=imageEpoch;g_cur.tracking.localOrigin=displayOrigin;
        g_cur.flat=menu;g_cur.valid=!menu && (next()>>27)!=0;
        const int eye=fixed || mode==3 || menu ? 0 : int(f&1)^(mode==4);
        const bool privateRT=(next()>>29)>1;
        const u32 pattern=next()>>28;
        flags=menu ? GV_UI_FULL : !pattern ? 0 : pattern==1 ? GV_UI_HEAD :
            pattern==2 ? GV_UI_FULL : GV_UI_WORLD | (pattern==3 ? GV_UI_SUBS :
                pattern==4 ? GV_UI_NOPANEL : pattern==5 ? GV_UI_INTACT : 0);
        verify();
        const int target=ui::render(f,eye,privateRT,afw);
        verify();
        if(target<0)++saturated;
        if(afw && target>=0 && target<GV_UITEX)
            assert(afwHudReaders.legacy[target].generation!=(u32)S->uiGen);
        if(afw && target==afw_hud::discardIndex(privateRT))++busy;
        if((next()>>28)<2)++skip;
        else {
            const int published=present(f,f);
            if(afw && published>=0)assert(!eye && g_cur.valid && target==published);
        }
        verify();
        ++gpu;
        if((next()>>29)==0)done=gpu-1; // occasional bursts of GPU completions
        else if(gpu-done>20)++done;
        afwHudReaders.retire(*S,done);verify();
        bool missed=(next()>>27)==0;
        if(missed)continue;
        originTimeValid=(next()>>27)!=0;useGame=(next()>>28)!=0;
        const u32 scene=f-(next()>>29);
        const u32 sceneFlags=menu ? GV_SLOT_FLAT|GV_SLOT_THEATER :
            afw && (scene&1) ? GV_SLOT_AFW_SECOND : 0;
        const bool acquire=(next()>>29)>0;
        const bool fallback=(next()>>29)==0;
        const auto seen=display(scene,scene,gpu,afw?eye:0,sceneFlags,acquire,fallback);
        if(!afw){assert(!afwSelected.fence);menus+=menu;verify();continue;}
        if(!originTimeValid || !useGame)assert(!afwSelected.fence);
        if(afwSelected.fence){
            const auto& s=afwSelected;
            assert(s.frame>=first && s.fence==s.frame && u32(scene-s.frame)<=3);
            assert(fixed || (s.frame&1)==u32(mode==4));
            assert(S->wuiSpace[s.tex].epoch==u32(imageEpoch) && S->wuiLocalOrigin[s.tex]==displayOrigin);
            assert(pixels[s.tex]==u64(s.frame)*2);
            assert(seen==(s.flags?int(s.frame):-1));
            if(!s.flags)++hidden;
            if(acquire && s.flags){
                ++success;content[s.tex]=pixels[s.tex];
                assert(afwHudReaders.held[s.tex].until==gpu);
            }
        }
        verify();
    }
    assert(transition>100 && skip>500 && success>100 && busy>100 && menus>100 && hidden>10 && saturated>10);
    afwHudReaders.retire(*S,gpu);assert(!afwHudReaders.pending());
    printf("PASS 65,536 mixed draws, %u mode changes with reads in flight, %u skipped presents, %u menu submits, %u no-target stalls, %u verified AFW reads and %u explicit hides\n",
        transition,skip,menus,saturated,success,hidden);
}
static int fromLegacy(){
  int conflicts=0,none=0,reads=0,targets=0;
  for(int priv=0;priv<2;priv++)for(int old=0;old<3;old++)for(int delayed=0;delayed<3;delayed++){
      data={};g_cur={};afwHudReaders={};ui::shNext=0;flags=old==0?GV_UI_FULL:GV_UI_WORLD;
      S->uiGen=uiGenOpen=1;S->afwOn=0;
      u32 frame=100+40*(old+priv*3+delayed*6);
      u64 until[GV_UITEX]{};
      for(int i=0;i<8;++i,++frame){
          const int e=old==2?(i&1):0;
          const int k=ui::render(frame,e,true,false);
          int at=present(frame,frame);
          const int selected=display(frame,frame,frame);
          if(!e){
              assert(k==at && selected==int(frame));
              until[k]=frame;++reads;
          }else{
              assert(at<0 && selected==int(frame-1));
              for(int j=0;j<GV_UITEX;++j)if(S->ui[j].frame==u32(selected))until[j]=frame;
          }
          afwHudReaders.retire(*S,frame-delayed-1);
      }
      S->afwOn=1;flags=GV_UI_WORLD;
      const int k=ui::render(frame,0,priv);
      ++targets;
      if(k<0||k==afw_hud::scratch)++none;
      else if(until[k]>frame-delayed-2)++conflicts;
      afwHudReaders.retire(*S,UINT64_MAX);assert(afwHudReaders.pending());
      afwHudReaders.retire(*S,frame);assert(!afwHudReaders.pending());
      const int next=ui::render(++frame,0,priv);
      assert(next>=0 && next<GV_UITEX && present(frame,frame)==next);
  }
  printf("Returning to AFW: %d menu/native/AER publications with queued reads, %d transitions, %d scratch or withheld updates, %d overwritten pending slots.\n",reads,targets,none,conflicts);
  return conflicts;
}
int main(){
    for(int hz:{60,72,75,80,90,100,120,144,165,180,240}){
        afw_hud::SceneGap g;
        View v[2]{},p[2]{};
        const int64_t dt=1000000000LL/hz;
        int64_t t=0;
        auto add=[&](int i,float mm,uint32_t epoch=1,uint32_t origin=1,uint64_t cut=1){
            for(int e=0;e<2;++e){
                const float x=.16f*sinf(.03f*i)+(e?.032f:-.032f);
                v[e].pose.position={x,1.6f,0};
                p[e].pose.position={x+.001f*mm,1.6f,0};
            }
            t+=dt;g.note(p,v,i&1,t,dt,epoch,origin,cut);
        };
        for(int i=0;i<2*hz;++i)add(i,(i&1)?4.f:-4.f);
        assert(g.samples==2*hz && g.repeats==hz && g.over2==2*hz-1 && g.reversals==2*hz-2);
        assert(fabs(g.peak-4)<.001 && fabs(g.peakStep-8)<.001);
        t+=dt;add(0,-12);add(1,12,2);add(2,-12,2,2);add(3,12,2,2,2);
        assert(g.over2==2*hz-1 && g.reversals==2*hz-2 && g.steps==2*hz-1);
    }
    puts("PASS AFW room scene diagnostics, controlled sway and resets over 11 rates");
    S->uiGen=1;S->afwOn=1;
    int held=ui::render(100,0);assert(held==present(100,100));
    assert(display(100,100,10,0,0,true,false,0,false,false,true)==-1); // no HUD over an AFW handoff
    assert(display(100,100,10)==100);
    for(int f=101;f<=105;f++){
        auto k=ui::render(f,f&1);
        if(f&1)assert(k==afw_hud::scratch);
        assert(present(f,f)==((f&1)?-1:k));
    }
    assert(display(100,101,11)==100 && pixels[held]==200);
    assert(display(99,105,12)==-1);
    assert(display(101,105,13,1,GV_SLOT_AFW_SECOND)==100);
    assert(display(103,105,14,1,GV_SLOT_AFW_SECOND)==102);
    assert(display(105,105,15,1,GV_SLOT_AFW_SECOND)==104);
    assert(ui::render(106,0)==afw_hud::scratch && present(106,106)==-1 && ui::afwHudBusy==1);
    assert(display(105,105,16,1,GV_SLOT_AFW_SECOND,false)==104);
    afwHudReaders.retire(*S,12);assert(S->ui[held].uiAccess==afw_hud::token(1,afw_hud::Reading));
    afwHudReaders.retire(*S,15);assert(!afwHudReaders.pending());
    for(u32 f:{u32(GV_SLOT_FLAT),u32(GV_SLOT_THEATER),u32(GV_SLOT_FLAT|GV_SLOT_THEATER)})
        assert(display(105,105,16,1,f)==-1 && display(105,105,16,1,f,true,true)==-1);
    assert(display(105,105,16,1,GV_SLOT_AFW_SECOND,true,true)==104); // unwarped startup
    afwHudReaders.retire(*S,16);
    originTimeValid=false;assert(display(105,105,17)==-1);originTimeValid=true;
    ++imageEpoch;assert(display(105,105,17)==-1);--imageEpoch;
    ++displayOrigin;assert(display(105,105,17)==-1);--displayOrigin;
    useGame=false;assert(display(105,105,17)==-1);useGame=true;
    // No private texture, actual target 2 is discarded and never published.
    for(int i=107;i<117;i++){
        const int eye=!(i&1);
        const int k=ui::render(i,eye,false);
        assert(eye?(k==2 && present(i,i)==-1):(k<2 && present(i,i)==k));
        assert(display(i,i,i,eye,eye?0:GV_SLOT_AFW_SECOND)==(eye?i-1:i));
        afwHudReaders.retire(*S,i);
    }
    // A skipped Present and a second write to the same slot.
    int first=ui::render(118,0);ui::shNext=first;
    assert(ui::render(120,0)==first);
    assert(present(118,118)==-1 && present(120,120)==first && ui::afwHudRejected==1);
    ui::render(122,0);g_ring[122&31].eye=1;assert(present(122,122)==-1);
    flags=0;ui::render(124,0);assert(present(124,124)>=0 && display(124,124,124)==-1);
    u32 id=130;
    for(u32 f:{u32(GV_UI_WORLD|GV_UI_SUBS),u32(GV_UI_WORLD|GV_UI_INTACT),u32(GV_UI_FULL),u32(GV_UI_HEAD)}){
        id+=2;flags=f;ui::render(id,0);assert(present(id,id)>=0 && display(id,id,id)==int(id));
        afwHudReaders.retire(*S,id);
    }
    // A hidden panel with only procedural art and no wrist has no GPU
    // source read. A raw wrist protects that same texture through completion.
    flags=GV_UI_WORLD|GV_UI_NOPANEL;
    const int onlyArt=ui::render(188,0);
    assert(present(188,188)==onlyArt);
    assert(display(188,188,190,0,0,true,false,0,true,false)==188);
    assert(!afwHudReaders.pending());
    assert(display(188,188,191,0,0,true,false,0,true,true)==188);
    assert(afwHudReaders.held[onlyArt].until==191);
    assert(display(188,188,192,0,0,true,false,0,true,false)==188);
    assert(afwHudReaders.held[onlyArt].until==191);
    afwHudReaders.retire(*S,191);
    // A private desktop key still reads the source even without XR acquisitions.
    flags=GV_UI_WORLD;
    const int mirror=ui::render(200,0);assert(present(200,200)==mirror);
    assert(display(200,200,201)==200);
    assert(display(200,200,204,0,0,false,false,0,false,false,false,true)==200);
    assert(afwHudReaders.held[mirror].until==204);
    afwHudReaders.retire(*S,201);assert(afwHudReaders.pending());
    afwHudReaders.retire(*S,204);assert(!afwHudReaders.pending());
    puts("PASS AFW private HUD draw without XR acquisition retained its own GPU lease");
    // Switching out of AFW keeps the ordinary three-slot rotation.
    S->afwOn=0;flags=GV_UI_HEAD;ui::shNext=0;
    for(int i=0;i<6;i++){
        const int f=300+i;assert(ui::render(f,i&1,true,false)==i%3);
        assert(present(f,f)==((i&1)?-1:i%3));
        assert(display(f,f,f)==f-(i&1));
    }
    puts("PASS actual producer/host AFW HUD selection, skip routing, exact paired ages, hidden, cinematic and transition handling");
    afwHudReaders.retire(*S,305);assert(!afwHudReaders.pending());
    crowded();
    wui::canvasTest();
    sizes();
    panels();
    roomToFull();
    turnTest::turns();
    pressure();
    assert(!fromLegacy());
}
'''
cpp=a.out/'afw_hud_delivery.cpp'
cpp.write_text(t,encoding='utf-8')
exe=cpp.with_suffix('.exe')
subprocess.run([cc,'-std=c++17','-O2','-static',cpp,'-I'+str(src),'-o',exe],check=True)
subprocess.run([exe],check=True)

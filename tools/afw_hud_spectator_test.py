"""AFW mirror and overlay geometry using the production camera and host mappings."""
import argparse
from pathlib import Path
import subprocess

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler',type=Path,required=True)
parser.add_argument('--out',type=Path,required=True)
a=parser.parse_args()
src=Path(__file__).resolve().parents[1]/'mod/src'
a.out.mkdir(exist_ok=True,parents=True)
cc=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
host=(src/'host.cpp').read_text(encoding='utf-8')
mirror=(src/'spectator_host.h').read_text(encoding='utf-8')
warp=(src/'xrafw.h').read_text(encoding='utf-8')
exchange=(src/'spectator_exchange.h').read_text(encoding='utf-8')

def between(text,begin,end,after=''):
    i=text.index(begin,text.index(after))
    return text[i:text.index(end,i)]

shown=next(line for line in host.splitlines() if line.startswith('struct Shown {'))
coord=between(host,'static afwm::Pose P(const GvPose &g)','static bool choose(const Shown &a')
mapping=between(host,'        const Shown &scene=shown[afwA>=0?afwA:0];','        const float eye[3] =','    if (haveWorld && wuiSc.everReleased')
prefer=between(mirror,'static bool afwPreferred(', 'static void captureEyes(')
request=between(exchange,'inline int newestEye(', 'struct Image {')
reading=between(exchange,'inline bool readRequest(', 'template<class Resource> inline bool namedObject(')
idle=between(mirror,'static bool hudIdle(', 'static bool afwMirrorReady(')
assert 'partsStamp.matches(priorParts) && spectator_host::hudIdle(afwPanel,&mirrorRequest)' in host
staging=between(mirror,'        const auto &s=pick[e];','        auto &dst=captures[e];','static void captureEyes(')
assert 'const bool readyPreferred=afwA>=0 ? afwPreferred(pick[pref],fresh) && im[pref].color.tex' in mirror
assert 'borrowed_images::owns(s.tex)' in mirror
pair=between(mirror,'static bool afwViews(', 'static void publish(')
pose=between(mirror,'inline Q quat(', 'static EyeImage sourceEye(')
fullscreen=between(mirror,'    const bool fullscreenPanel=', '    auto paint=')
mirrorVisibility=between(host,'    if(afwProjection && mirrorUi.afw', '    // Private snapshots')
assert 'afwProjection && !req.single() && afwViews(im,afwA,fresh,transparent)' in mirror
assert 'displayOrigin,mirrorUi,afwProjection);' in host
assert 'mirrorUi.afw=afwHudMode && afwUi.fence;' in host
assert 'afw::lastKey[e].displayDst=afwDst3;' in host
assert 'lastKey[e].displayDst=dst; trace[e].success=true;' in warp
assert 'memcpy(t.dfov,dfov,16)' in warp
assert host.index('afw::trace[0]=afw::WarpTrace{};')<host.index('const bool afwBuilt=')
t=r'''
#include "native_candidate_lease.h"
#include "afw_frame.h"
#include "spectator_view.h"
#include "world_ui_frame.h"
#include <cassert>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
using namespace spectator;
using u32=uint32_t;using u64=uint64_t;
''' + shown + r'''
static Shown shown[2]{};
namespace r3m {
''' + coord + r'''
}
struct Input {int* tex=nullptr;int state=0;};
struct EyeImage {Eye camera{};Input color,depth;};
constexpr int D3D12_RESOURCE_STATE_COPY_SOURCE=12;
namespace afw {
static int id[6];
static int *outT[2]={id,id+1},*outD[2]={id+2,id+3},*compT[2]={id+4,id+5};
static unsigned outW=2274,outH=2432;
struct Trace {bool called=false,success=false;struct {u64 fence=0;int tex=-1;} a; GvPose dst{};float dfov[4]{};};
struct Key {bool ok=false;u64 fa=0;GvPose dst{},displayDst{};int guarded=0;};
static Key lastKey[2];
static Trace trace[2];
}
''' + pose + pair + r'''
static void overlays(int source){
    const int afwA=source;
    GvShared::WuiSpace wuiSpace{};
    wuiSpace.valid=1;wuiSpace.worldMask=1;wuiSpace.frame=904;wuiSpace.epoch=7;
    wuiSpace.basis[0]=wuiSpace.basis[4]=wuiSpace.basis[8]=100.f;
    wuiSpace.origin[0]=-30;
    Shown uiPick{};uiPick.frame=904;
    u32 wuiN=2,mappedHands=0,mappedWorld=0,unmappedFrames=0;
    GvShared::Wui wuiE[2]{};
    const V3 point[2]={{.32f,1.44f,-4.f},{-.11f,1.22f,-.5f}};
    for(int i=0;i<2;++i)memcpy(wuiE[i].pos,point+i,12);
''' + mapping + r'''
    assert(mappedHands==1 && mappedWorld==1 && !unmappedFrames);
    for(int i=0;i<2;++i){
        const V3 actual={wuiE[i].pos[0],wuiE[i].pos[1],wuiE[i].pos[2]};
        const auto onScreen=rot(inv(quat(scene.imgPose)),sub(actual,pos(scene.imgPose)));
        auto expected=point[i];
        if(!i)expected.x-=.5f; // world marker receives both anchors
        expected=sub(expected,pos(scene.raw));
        const auto err=sub(onScreen,expected);
        assert(dot(err,err)<2e-11f);
    }
}
// A UI image and a scene image crossed a camera change while both
// retained the same frame tag. Only the old shot's world elements expire.
static void markerCut(int afwA,float delta,bool drop) {
    auto& src=shown[afwA>=0?afwA:0];
    src=Shown{};src.valid=true;src.ancOk=1;src.frame=51109;src.epoch=7;
    src.ancO[0]=350233.78125f;src.ancO[1]=-5060.61328125f;src.ancO[2]=1880.986572265625f;
    src.ancL[0]=100;src.ancL[5]=-100;src.ancL[7]=100;
    src.raw.p[0]=afwA==1?.032f:-.032f;src.raw.p[1]=1.7f;src.raw.q[3]=1;
    src.imgPose=src.raw;
    GvShared::WuiSpace wuiSpace{};
    wuiSpace.valid=1;wuiSpace.worldMask=5;wuiSpace.frame=src.frame;wuiSpace.epoch=src.epoch;
    memcpy(wuiSpace.origin,src.ancO,12);memcpy(wuiSpace.basis,src.ancL,36);
    if(delta>1000) {
        const float old[]={45681.52734375f,-368686.65625f,7052.2841796875f};
        const float R[]={-48.609375f,0,-87.390625f,-87.375f,0,48.625f,0,100,0};
        memcpy(wuiSpace.origin,old,12);memcpy(wuiSpace.basis,R,36);
    }else wuiSpace.origin[1]+=delta;
    Shown uiPick{};uiPick.frame=wuiSpace.frame;
    u32 wuiN=4,mappedHands=0,mappedWorld=0,unmappedFrames=0;
    GvShared::Wui wuiE[4]{};
    constexpr float item[3]={.06746137f,-.01364258f,-2.74552035f};
    const u32 kinds[]={1,4,2,5};
    for(int i=0;i<4;i++) {
        wuiE[i].size[0]=1.25f;wuiE[i].size[1]=.5f;wuiE[i].kind=kinds[i];
        memcpy(wuiE[i].pos,item,12);
    }
''' + mapping + r'''
    assert(mappedHands==2 && mappedWorld==(drop?0:2) && !unmappedFrames);
    u32 idx[GV_WUI_N]{},cut=0;
    const u32 n=gvWuiPick(wuiE,wuiN,src.raw.p,GV_WUI_N,idx,&cut);
    assert(!cut && n==(drop?2:4));
    for(u32 i=0;i<n;++i) {
        assert(idx[i]==(drop?2*i+1:i));
        if(idx[i]&1)for(int k=0;k<3;++k)assert(fabsf(wuiE[idx[i]].pos[k]-item[k])<1e-5f);
    }
    if(delta>1000 && !drop)assert(fabsf(wuiE[0].pos[0]+3043.156f)<.01f);
}
static bool screen(bool afw,bool flat,u32 flags){
    struct {bool afw,flat;u32 flags;}u{afw,flat,flags};
''' + fullscreen + r'''
    return fullscreenPanel;
}
static void visibility(){
    for(bool afw:{false,true})for(bool flat:{false,true})for(u32 f:{u32(GV_UI_WORLD),u32(GV_UI_HEAD),u32(GV_UI_FULL)})
    for(bool hidden:{false,true}){
        const bool full=screen(afw,flat,f|(hidden?GV_UI_NOPANEL:0));
        const auto parts=std::array<HudPart,3>{HudPart::Hidden,hidden?HudPart::Hidden:HudPart::Panel,HudPart::Cutout};
        int screen=0,world=0,panel=0;
        hudDrawOrder(3,full,flat,true,hidden,[&](int i){return parts[i];},[&](HudPart p,unsigned){
            screen+=p==HudPart::Fullscreen;world+=p==HudPart::Cutout;panel+=p==HudPart::Panel;});
        if(flat || f!=GV_UI_WORLD){
            assert(!panel && screen==!hidden);
            assert(world==int(afw && !flat && hidden));
        }else assert(!screen && world==1 && panel==!hidden);
    }
    puts("PASS 24 menu, full-view, room, head-locked, hidden-panel and cutout combinations");
    for(bool afwProjection:{false,true})for(bool afw:{false,true})for(bool flat:{false,true})
    for(bool hideRoomPanel:{false,true})for(u32 uiFlags:{u32(GV_UI_HEAD),u32(GV_UI_WORLD),u32(GV_UI_FULL)}){
        struct {bool afw,flat;u32 flags;}mirrorUi{afw,flat,uiFlags};
''' + mirrorVisibility + r'''
        const bool wristOnly=afwProjection && afw && !flat && hideRoomPanel && uiFlags==GV_UI_HEAD;
        assert(mirrorUi.flags==(uiFlags|(wristOnly?GV_UI_NOPANEL:0)));
        if(wristOnly){
            const HudPart layers[]={HudPart::Wrist,HudPart::Gauge,HudPart::Cutout};
            unsigned n=0;
            hudDrawOrder(3,screen(afw,flat,mirrorUi.flags),flat,true,true,[&](int i){return layers[i];},
                [&](HudPart p,unsigned i){assert(i==n && p==layers[n]);++n;});
            assert(n==3);
        }
    }
    puts("PASS 48 host-side wrist visibility combinations for the recording mirror");
}
static void fill(Shown& v,GvPose p,const float (&fov)[4]){
    v.valid=true;v.frame=906;v.ticket=88;v.localOrigin=12;v.epoch=7;
    v.pose=p;memcpy(v.fov,fov,16);
}

static struct {bool afwOn=true;unsigned afwDebug=0;} state,*S=&state;
''' + prefer + request + r'''

static constexpr u32 maxWidth=3840,maxHeight=2160;
struct Exchange {volatile LONG requestSeq=0;Request request{};u64 requestedAt=0;};
static Exchange x{};
static struct {Exchange *view=&x;}connection;
static bool writtenFence=true;
static LONG lastConsumer=2;
static u64 nowMs=600;
static int race=0;
static void barrierProbe(){if(race && !--race)x.requestSeq+=2;}
#undef MemoryBarrier
#define MemoryBarrier() barrierProbe()
#define GetTickCount64() nowMs
''' + reading + idle + r'''
#undef MemoryBarrier
#undef GetTickCount64
void minimize(){
    x.requestSeq=4;x.request.w=1920;x.request.h=1080;
    int decisions=0;
    for(int age:{-1,0,1,179,180,181,250,500}){
        x.requestedAt=nowMs-age;
        for(bool accepted:{false,true}){
            lastConsumer=accepted?4:2;
            for(bool afw:{false,true}){
                const bool valid=age>=0 && age<=180;
                assert(hudIdle(afw)==(valid?accepted:(age>180 && afw)));++decisions;
                bool pending=true;
                assert(hudIdle(afw,&pending)==(valid?accepted:(age>180 && afw)));
                assert(pending==(afw && valid && !accepted));
                for(int n:{1,2}){
                    race=n;pending=true;assert(!hudIdle(afw,&pending) && !pending);x.requestSeq=4;++decisions;
                }
                ++x.requestSeq;pending=true;assert(!hudIdle(afw,&pending) && !pending);--x.requestSeq;++decisions;
                for(auto w:{0u,8u,4096u}){
                    x.request.w=w;pending=true;assert(!hudIdle(afw,&pending) && !pending);x.request.w=1920;++decisions;
                }
            }
        }
    }
    x.requestedAt=0;lastConsumer=4;assert(hudIdle(true));assert(!hudIdle(false));
    x.requestSeq=6;x.requestedAt=nowMs;assert(!hudIdle(true));assert(!hudIdle(false));
    lastConsumer=6;assert(hudIdle(true));assert(hudIdle(false));
    printf("PASS %d desktop latency, suspend, malformed or partial request decisions plus resume\n",decisions);
}
static int stage(const Shown pick[2],int afwA,bool flat,Request live,const bool acquired[2]){
    const auto origin=live.origin;int mask=0;
    for(int e=0;e<2;++e){
''' + staging + r'''
        mask|=1<<e;
    }
    return mask;
}
static void demand(){
    Shown pick[2]{};
    Request req{};req.epoch=7;req.origin=13;
    bool acq[2]={true,true};
    int samples=0,rejected=0,starved=0;
    for(int hz:{60,72,75,80,90,100,120,144,165,180,240})
    for(int pref:{0,1})for(int phase:{0,1}){
        int eligibleOld=0;
        for(int i=0;i<150;++i){
            const u32 frame=100u+(i*hz+29)/30;const int active=phase^(frame&1);
            for(int e=0;e<2;e++){
                auto& v=pick[e];v={};v.source.eye=e;v.valid=true;v.epoch=req.epoch;v.localOrigin=req.origin;
                const u32 issued=frame-(e!=active);v.imgFrame=issued&~1u;
                v.imgFlags=(issued&1)?GV_SLOT_AFW_SECOND:0;
                v.guideCutSerial=22;v.fence=issued;
            }
            req.preferred=pref|2;
            const int staged=stage(pick,active,false,req,acq);
            assert(staged==(1<<pref));++samples;
            if(active==pref)++eligibleOld;
            else {
                // The opposite source no longer consumes a pending request.
                acq[pref]=false;assert(!stage(pick,active,false,req,acq));acq[pref]=true;
                auto& v=pick[pref];
                v.valid=false;assert(!stage(pick,active,false,req,acq));v.valid=true;
                ++v.guideCutSerial;assert(!stage(pick,active,false,req,acq));--v.guideCutSerial;
                ++v.localOrigin;assert(!stage(pick,active,false,req,acq));--v.localOrigin;
                ++v.epoch;assert(!stage(pick,active,false,req,acq));--v.epoch;
                v.afwSyntheticOnly=true;assert(!stage(pick,active,false,req,acq));v.afwSyntheticOnly=false;
                v.imgFrame-=4;assert(!stage(pick,active,false,req,acq));v.imgFrame+=4;
                const auto saved=v.imgFlags;
                for(u32 bit:{u32(GV_SLOT_THEATER),u32(GV_SLOT_FLAT),u32(GV_SLOT_NATIVE)}){
                    v.imgFlags|=bit;assert(!stage(pick,active,false,req,acq));v.imgFlags=saved;
                }
                const auto fence=v.fence;v.fence+=4;assert(!stage(pick,active,false,req,acq));v.fence=fence;
                rejected+=11;
            }
            req.preferred=pref;
            assert(stage(pick,active,false,req,acq)==(1<<active)); // centered view
            assert(stage(pick,active,true,req,acq)==(1<<active)); // newest flat frame
        }
        starved+=!eligibleOld;
    }
    assert(starved==8);
    S->afwDebug=16;req.preferred=3;pick[0].fence=pick[1].fence+1;
    pick[0].imgFrame=pick[1].imgFrame;pick[0].imgFlags=pick[1].imgFlags;
    assert(stage(pick,0,false,req,acq)==1);
    S->afwDebug=0;S->afwOn=false;
    assert(stage(pick,-1,false,req,acq)==2);
    req.preferred=0;assert(stage(pick,-1,false,req,acq)==3);
    S->afwOn=true;
    printf("PASS %d single-eye requests at 30 Hz, 11 game rates, %d invalid peers refused. Old phase starvation in %d runs, now zero\n",samples,rejected,starved);
}
int main(){
    demand();
    minimize();
    visibility();
    for(int eye:{-1,0,1})for(float delta:{0.f,1.f,25.f,150.f,151.f,1186.f,0.f})
        markerCut(eye,delta,eye>=0 && delta>150);
    puts("PASS 21 same-tag camera changes, prompt recovery, non-AFW preservation and hand overlays");
    int pixels[4]={},cases=0,oldMismatch=0,mismatches=0;
    float largest=0,drift=0;
    for(int hz:{60,72,75,80,90,100,120,144,165,180,240})
    for(int i=0;i<2*hz;++i)
    for(int mode=0;mode<3;mode++)for(bool packed:{false,true}){
        const int source=i&1,other=1-source;
        const bool late=mode==2,rebase=mode!=0;
        Shown fresh{};fresh.valid=true;fresh.frame=906;fresh.ticket=88;fresh.tex=4;
        fresh.localOrigin=12;fresh.epoch=7;fresh.fence=1097;fresh.dNear=.05f;
        const float t=float(i)/hz,yaw=.36f*sinf(t*4.2f);
        const Q q{0,sinf(yaw/2),0,cosf(yaw/2)};
        const V3 center={.15f*sinf(t*2.2f),1.55f,.13f*cosf(t*2.2f)};
        const V3 lead=late ? V3{.034f,-.017f,.022f} : V3{};
        const bool transparent[2]={i%3==1,i%3==2};
        EyeImage images[2]{};
        for(int e=0;e<2;++e){
            shown[e]={};auto& v=shown[e];auto& k=afw::lastKey[e];k={};auto& tr=afw::trace[e];tr={};
            const float shift=e?.033f:-.033f;
            const auto p=add(center,rot(q,{shift,0,0}));
            const float fov[]={packed?-1.03f:e?-.82f:-.95f,packed?1.03f:e?.95f:.82f,.91f,-1.02f};
            GvPose display{};memcpy(display.q,&q,16);memcpy(display.p,&p,12);
            fill(v,display,fov);
            if(e==source){
                fresh.imgPose=display;
                V3 rendered=add(p,lead);
                memcpy(fresh.imgPose.p,&rendered,12);memcpy(fresh.imgFov,fov,16);
                v.raw.q[3]=1;v.raw.p[0]=shift;v.raw.p[1]=1.55f;
                v.imgPose=fresh.imgPose;v.ancOk=1;v.ancO[0]=20;
                v.ancL[0]=v.ancL[4]=v.ancL[8]=100;
                auto& image=images[e];image.camera.q=q;image.camera.p=rendered;memcpy(image.camera.side,fov,16);
                image.color.tex=pixels+e;image.depth.tex=pixels+2+e;
                if(!late)continue;
            }
            tr.called=tr.success=true;tr.a.fence=fresh.fence;tr.a.tex=fresh.tex;
            tr.dst=display;memcpy(tr.dfov,fov,16);
            if(rebase && !late){tr.dst.p[0]+=.17f;tr.dst.p[2]-=.11f;}
            k.ok=true;k.fa=fresh.fence;k.dst=tr.dst;k.displayDst=display;
        }
        overlays(source);
        const auto& k=afw::lastKey[other];
        oldMismatch+=memcmp(&k.dst,&shown[other].pose,sizeof(GvPose))!=0;
        if(late){
            const auto old=mul(add(images[source].camera.p,pos(shown[other].pose)),.5f);
            const auto difference=sub(old,center);drift=fmaxf(drift,sqrtf(dot(difference,difference)));
        }
        if(i<2){
            auto reject=[&](){
                EyeImage copy[2]={images[0],images[1]};
                assert(!afwViews(copy,source,fresh,transparent));
                assert(copy[0].color.tex==images[0].color.tex && copy[1].color.tex==images[1].color.tex);
                ++mismatches;
            };
            auto &s=shown[other];auto& tr=afw::trace[other];auto& key=afw::lastKey[other];
            for(u32* field:{&s.epoch,&s.localOrigin,&s.frame,&s.ticket,&fresh.tex}){++*field;reject();--*field;}
            for(u64* field:{&key.fa,&tr.a.fence}){++*field;reject();--*field;}
            for(bool* field:{&key.ok,&tr.success,&s.valid}){*field=false;reject();*field=true;}
            for(float* field:{&key.displayDst.p[0],&tr.dst.p[2],&tr.dfov[2],&s.fov[0],&shown[source].fov[3]}){
                const float saved=*field;*field+=.0001f;reject();*field=saved;
            }
            // A paired OBS request can arrive after either eye was scissored.
            // Publication must fail atomically until both eyes are complete.
            key.guarded=other ? -160 : 2114;
            reject();key.guarded=0;
            if(late){
                auto& first=afw::lastKey[source];
                first.guarded=source ? -160 : 2114;
                reject();first.guarded=0;
            }
            auto* depth=afw::outD[other];afw::outD[other]=nullptr;reject();afw::outD[other]=depth;
            s.flags=GV_SLOT_FLAT;reject();s.flags=0;
            if(late){afw::trace[source].success=false;reject();afw::trace[source].success=true;}
        }
        assert(afwViews(images,source,fresh,transparent));
        const auto view=camera(images[0].camera,&images[1].camera);
        const auto err=sub(view.p,center);largest=fmaxf(largest,sqrtf(dot(err,err)));
        for(int e=0;e<2;++e){
            const auto& image=images[e];
            assert(!memcmp(&image.camera.q,shown[e].pose.q,16));
            assert(!memcmp(image.camera.side,shown[e].fov,16));
            if(e==source&&!late)assert(image.color.tex==pixels+e);
            else{
                assert(image.depth.tex==afw::outD[e]);
                assert(image.color.tex==(transparent[e]?afw::compT[e]:afw::outT[e]));
                assert(image.color.state==D3D12_RESOURCE_STATE_COPY_SOURCE);
            }
        }
        const auto expected=packed?tanf(1.03f):tanf(.95f);
        assert(fabsf(view.tx-expected)<.000002f);
        QuadCB quad{};const V3 panel=add(center,rot(q,{0,0,-1.6f}));
        assert(place(quad,view,q,panel,1.67f,.94f));
        assert(fabsf(quad.clip[0][0]+quad.clip[1][0])<.000002f);
        ++cases;
    }
    assert(largest<1e-6f && oldMismatch==cases/3 && drift>.021f);
    printf("PASS %d AFW mirror pairs, 11 rates, alternating asymmetry and packed FOV, room/world/hand placement. %d deliberate stale or incomplete records rejected\n",cases,mismatches);
    printf("PASS old raw/display pairing rejected %d valid frames, mixed-clock center drift %.2f mm. Corrected maximum %.3f micrometres\n",oldMismatch,drift*1e3f,largest*1e6f);
}
'''
cpp=a.out/'afw_hud_spectator.cpp'
cpp.write_text(t,encoding='utf-8')
exe=cpp.with_suffix('.exe')
subprocess.run([cc,'-std=c++17','-O2','-static',cpp,'-I'+str(src),'-o',exe],check=True)
subprocess.run([exe],check=True)

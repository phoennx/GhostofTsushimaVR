"""Actual host/DLL origin event, publication, cache, image, theatre and UI regression. No runtime/GPU/game required."""
from pathlib import Path
import argparse,hashlib,json,subprocess
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',type=Path,required=True,help='clang++ executable or its bin directory')
p.add_argument('--root',type=Path,default=Path(__file__).resolve().parents[1])
p.add_argument('--source-root',type=Path,help='optional alternate mod/src directory for review')
p.add_argument('--out',type=Path)
a=p.parse_args();root=a.root.resolve();candidate=(a.source_root or root/'mod/src').resolve()
compiler=a.compiler/'clang++.exe' if a.compiler.is_dir() else a.compiler
w=a.out or root/'build/xr-local-origin-check';w.mkdir(parents=True,exist_ok=True)
host=(candidate/'host.cpp').read_text();game=(candidate/'gotvr.cpp').read_text()
def between(text,start,end):
    i=text.index(start);return text[i:text.index(end,i)]
publication=between(host,'    if(views && headOk && (u32)S->hostRecenterSeq!=displayOrigin)xin::stillness={};','\n}\nstatic void sampleTurboFrame(')
event=between(host,'            const auto *r = (const XrEventDataReferenceSpaceChangePending *)&ev;','\n        }\n        ev =')
consume=between(game,'    if(g_consumedLocalOrigin!=p.tracking.localOrigin)','\n    float fov[2][4]')
f11=next(x for x in game.splitlines() if x.startswith('void vrin::recenterView() {'))
assert 'static LONG seen = -1; static u64 at = 0; const LONG rs' not in game
def until(text,start,end):
    value=between(text,start,end);return value+end
right=until(game,'GvSlot &sl = S->slot[1][b];','gvWriteEnd(&sl.seq);')
left=until(game,'GvSlot &sl = S->slot[0][c.b];','gvWriteEnd(&sl.seq);')
other=next(x for x in game.splitlines() if 'gvWriteBegin(&sl.seq); S->slotEpoch[s2][b]' in x)
filterline=next(x for x in host.splitlines() if 'o.valid=xr_local_origin::image' in x)
shown=next(x for x in host.splitlines() if x.startswith('struct Shown {'))
projection=next(x for x in host.splitlines() if 'if (!xr_local_origin::image(true,' in x)
uiOrigin=between(game,'    GvShared::WuiSpace space{};space.frame=frame;u32 origin=UINT32_MAX;','\n    afwanc::Anc imageAnchor;')
uiWrite=next(x for x in game.splitlines() if 'S->wuiLocalOrigin[k]=origin;' in x).split(' nPub++;')[0]
uiRead=next(x for x in host.splitlines() if 'wuiOrigin=S->wuiLocalOrigin[uiPick.tex];' in x).removesuffix(' }')
boundary=between(host,'    static u32 presentedOrigin=0;static bool originWasValid=true;','\n    openShared(); openUi();')
screen=between(host,'static void screenPose(','\n// v7 UI layer placement:')
follow=between(game,'static u32 wOrigin=0;','\nstatic void placeWorld(')
panelWrite=between(game,'            const bool afwFollow=S->afwOn','\n        }\n        ui::mode =')
panelRead=next(x for x in host.splitlines() if 'pOrigin=S->uiPanelLocalOrigin;' in x)
panelGate=next(x for x in host.splitlines() if 'if (panelRead && pok && pw > 0.05f && originTimeValid' in x).split(' {')[0].strip().removeprefix('if (').removesuffix(')')
cpp=r'''
#include <cwchar>
#include <cstdio>
#include <cassert>
#include <atomic>
#include <cstring>
#include <cmath>
#include "xr_local_origin.h"
#include "render_tracking.h"
#include "native_candidate_lease.h"
#include "afw_ticket_pair.h"
static afw_ticket_pair::History afwTicketPairs;
using u32=uint32_t;using u64=uint64_t;
namespace first_steps_host { static XrPosef rawHead{};static u32 origin=0;static unsigned focusLoss=0;static void noFocus(){++focusLoss;} }
static GvShared storage{},*S=&storage;static xr_local_origin::Timeline localOrigin;
static int logCount=0;static void logf(const char*,...){++logCount;}
static u32 fakeOrigin=0;static unsigned inputCommits=0;
struct LeadRec {XrTime t=0;GvPose e0{};};static LeadRec leadRing[128];static u32 leadPos=0;
namespace xin {
static struct{unsigned previous=0;}stillness;
template<class F>void frame(XrTime target,bool active,F publish){
    publish([&]{assert(S->poseSeq&1);gvWriteBegin(&S->inSeq);S->inTime=target;++S->inSamples;
        S->inActive=active;S->hand[0]={};S->hand[1]={};
        if(active)for(auto &h:S->hand){h.poseValid=21;h.squeeze=.8f;h.grip.q[3]=1;h.grip.p[0]=(float)fakeOrigin;}
        ++inputCommits;gvWriteEnd(&S->inSeq);});
}}
static void eventArrival(XrSession owner,XrReferenceSpaceType kind,XrTime when,bool transformValid=false){
    XrEventDataReferenceSpaceChangePending ev{XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING};
    ev.session=owner;ev.referenceSpaceType=kind;ev.changeTime=when;ev.poseValid=transformValid;
''' + event + r'''
}
static bool publishFrame(XrTime display,XrTime requested,bool validHead=true,bool validEyes=true,bool newTicket=true){
    struct{XrTime predictedDisplayTime;}fs{display};
    XrTime target=display;u32 displayOrigin=0;
    const bool originTimeValid=localOrigin.select(display,requested,target,displayOrigin);
    bool views=validEyes&&originTimeValid,headOk=validHead&&originTimeValid,focused=true;
    XrView v[2]={{XR_TYPE_VIEW},{XR_TYPE_VIEW}};XrSpaceLocation hl{XR_TYPE_SPACE_LOCATION};
    hl.locationFlags=0xf;hl.pose.orientation.w=1;hl.pose.position.x=(float)displayOrigin;
    for(auto &e:v){e.pose=hl.pose;e.fov={-.8f,.8f,.8f,-.8f};}
    fakeOrigin=displayOrigin;
''' + publication + r'''
    assert(!(S->poseSeq&1)&&!(S->inSeq&1));return S->poseValid;
}
static std::atomic<bool> g_manualCenterRequested{false};static std::atomic<int> m_recenter{0};static std::atomic<u64> nMetaRecenters{0};
static int g_flatCut=0,moves=0,reseeds=0;static std::atomic<u32> g_consumedLocalOrigin{0};
namespace occ{static void reseed(){++reseeds;}}
namespace vrin{static void moveCapture(int ms){assert(ms==150);++moves;}void recenterView();}
''' + f11 + r'''
static void consumeFrame(const render_tracking::Sample& sample){
    struct {render_tracking::Sample tracking;}p{sample};
''' + consume + r'''
}
static void slotDepTo(GvSlot&,u32){}
namespace wmap{static void publishNativeAnchor(GvSlotX&,u32,bool){}}
struct Packet{volatile LONG seq=0;bool valid=true,flat=false,nativePair=false;u32 frame=100,epoch=7,ticket=1;GvPose pose{},pose2{};float fov[4]{},fov2[4]{};render_tracking::Sample tracking;};
using FramePkt=Packet;static Packet g_ring[32];
static void publishUi(u32 frame){int k=0,n=1;GvShared::Wui el[GV_WUI_N]{};auto &ws=S->wui[k];
''' + uiOrigin + uiWrite + r'''
}
static unsigned readUi(u32 displayOrigin,bool originTimeValid=true){
    struct{u32 tex=0,frame=100;}uiPick;auto &ws=S->wui[0];u32 fr=0,n=0,wuiN=0,wuiOrigin=UINT32_MAX;
    GvShared::Wui wuiE[GV_WUI_N];GvShared::WuiSpace wuiSpace;
''' + uiRead + r'''
    return wuiN;
}
static bool qPlaced=true,wPlaced=true;static u32 lastLeadFrame=7;
struct DepShown{bool valid=false;};static DepShown depShown[2];
namespace afw{struct{bool ok=false;}lastKey[2];}
namespace render_bridge{static unsigned resets=0;static void reset(){++resets;}}
static void presentationBoundary(u32 displayOrigin,bool originTimeValid=true){
''' + boundary + r'''
}
static XrPosef qPose{};static LONG qRecentre=0;static unsigned placements=0;
static XrSpace local=(XrSpace)(uintptr_t)1,viewSp=(XrSpace)(uintptr_t)2;
static void placeScreen(const XrPosef&head){qPlaced=true;qPose=head;++placements;}
''' + screen + r'''
struct{float followDeg=30,followSpeed=45,hudDist=1.6f,hudDown=0;}g_ui;
static float yawOf(const float*q){return std::atan2(2*(q[3]*q[1]+q[0]*q[2]),1-2*(q[1]*q[1]+q[0]*q[0]));}
namespace ui{
struct{bool on=false;float P[3]{};float w=1;}wp;
static std::atomic<int> placeReq{0};static std::atomic<float> hudDeg{55};
''' + follow + r'''
}
static void publishPanel(){
''' + panelWrite + r'''
}
static bool panelAllowed(u32 displayOrigin,bool originTimeValid=true){float pp[3]{},yaw=0,pw=0;u32 pok=0,pOrigin=UINT32_MAX;
    uint8_t serial=0,reach=0;int16_t rate=0;
''' + panelRead + '\nreturn '+panelGate+r''';}
static void publishRight(Packet pk,u32 frame=100){u32 b=0,ti=3;u64 v=10;
''' + right + r'''
}
static void publishLeft(Packet pk,u32 frame=100){struct{u32 b=0,ti=0;}c;u64 v=10;
''' + left + r'''
}
static void publishOther(Packet pk,u32 fl,int s2){u32 b=1,ti=s2*3+1,tag=101;u64 v=11;auto &sl=S->slot[s2][b];
''' + other + r'''
gvWriteEnd(&sl.seq);
}
''' + shown + r'''
static bool imageAllowed(Shown o,u32 displayOrigin,bool originTimeValid=true){
''' + filterline + r'''
return o.valid;
}
struct Chain{int id;};static Chain blank[2]={{0},{1}};
static bool usesBlank(Shown value,u32 displayOrigin,bool originTimeValid=true){
    Shown shown[2]={value,value};int e=0;Chain existing{2};Chain*use=&existing;bool imageIsGame=value.valid;
''' + projection + r'''
return use==&blank[0]&&!imageIsGame;
}
int main(){
    const XrSession owner=(XrSession)(uintptr_t)1,otherSession=(XrSession)(uintptr_t)2;
    localOrigin.reset(owner);assert(publishFrame(100,110));render_tracking::Cache cache;render_tracking::Sample sample;
    assert(cache.read(*S,7,sample)==render_tracking::Result::matched && sample.localOrigin==0);
    assert(S->bladeHistory.sequence==1 && S->bladeHistory.count==1);
    auto initialTicket=S->poseFrame;assert(publishFrame(100,110,true,true,false) && S->poseFrame==initialTicket);
    assert(S->bladeHistory.sequence==1 && S->bladeHistory.count==1);
    eventArrival(otherSession,XR_REFERENCE_SPACE_TYPE_LOCAL,200);eventArrival(owner,XR_REFERENCE_SPACE_TYPE_STAGE,200);
    assert(localOrigin.count==0 && S->hostRecenterSeq==0);
    eventArrival(owner,XR_REFERENCE_SPACE_TYPE_LOCAL,1000);eventArrival(owner,XR_REFERENCE_SPACE_TYPE_LOCAL,1000);
    assert(localOrigin.count==1 && S->hostRecenterSeq==0);
    assert(publishFrame(400,410) && S->hostRecenterSeq==0); // >300 elapsed, still before boundary
    assert(publishFrame(990,1020) && S->displayTime==990 && S->hostRecenterSeq==0); // lead crosses; narrow time bound
    assert(S->bladeHistory.count>=3 && S->bladeHistory.poses[S->bladeHistory.sequence-1].time==990);
    xin::stillness.previous=99;
    assert(!publishFrame(1000,1030,false,true) && S->hostRecenterSeq==0 && S->inActive==0 && localOrigin.count==1 && xin::stillness.previous==99);
    assert(!S->bladeHistory.count);
    assert(!publishFrame(1001,1031,true,false) && S->hostRecenterSeq==0 && S->inActive==0);
    assert(publishFrame(1002,1032) && S->hostRecenterSeq==1 && S->displayTime==1032 && xin::stillness.previous==0); // event poseValid=false is irrelevant
    assert(S->bladeHistory.count==1 && S->bladeHistory.poses[S->bladeHistory.sequence-1].origin==1);
    assert(cache.read(*S,7,sample)==render_tracking::Result::matched && sample.localOrigin==1);
    assert(sample.head.p[0]==1 && sample.eye[0].p[0]==1 && sample.eye[1].p[0]==1 && sample.hand[0].grip.p[0]==1 && sample.inputTime==sample.time);
    consumeFrame(sample);consumeFrame(sample);assert(nMetaRecenters==1 && moves==1 && m_recenter==1 && g_manualCenterRequested);
    eventArrival(owner,XR_REFERENCE_SPACE_TYPE_LOCAL,1200);eventArrival(owner,XR_REFERENCE_SPACE_TYPE_LOCAL,1100);
    assert(publishFrame(1150,1190) && S->hostRecenterSeq==3); // out-of-order arrival, chronological consumption
    assert(publishFrame(1250,1260) && S->hostRecenterSeq==2);
    assert(cache.read(*S,7,sample)==render_tracking::Result::matched && sample.localOrigin==2);
    consumeFrame(sample);assert(nMetaRecenters==2); // latest valid sample coalesces skipped origins
    eventArrival(owner,XR_REFERENCE_SPACE_TYPE_LOCAL,1300);assert(publishFrame(1400,1410)&&S->hostRecenterSeq==4); // already due
    assert(!publishFrame(1000,1010) && S->hostRecenterSeq==4); // no old-origin rollback
    assert(publishFrame(1500,1510));
    assert(cache.read(*S,7,sample)==render_tracking::Result::matched && sample.localOrigin==4);
    S->hostRecenterSeq=5;S->displayTime+=10000000; // deliberate input mismatch in a new origin
    assert(cache.read(*S,7,sample)==render_tracking::Result::headOnly && sample.localOrigin==5 && !sample.inputsValid);
    auto before=nMetaRecenters.load();vrin::recenterView();assert(nMetaRecenters==before); // explicit F11 does not impersonate runtime event

    localOrigin.reset(owner);for(unsigned i=0;i<localOrigin.capacity;++i)eventArrival(owner,XR_REFERENCE_SPACE_TYPE_LOCAL,100+i);
    eventArrival(owner,XR_REFERENCE_SPACE_TYPE_LOCAL,200);assert(localOrigin.failed && !publishFrame(300,310));
    localOrigin.reset(otherSession,9);eventArrival(owner,XR_REFERENCE_SPACE_TYPE_LOCAL,1);assert(localOrigin.count==0 && publishFrame(400,410)&&S->hostRecenterSeq==9);
    localOrigin.reset(owner);eventArrival(owner,XR_REFERENCE_SPACE_TYPE_LOCAL,100);assert(publishFrame(200,210));
    eventArrival(owner,XR_REFERENCE_SPACE_TYPE_LOCAL,500); // preserve this known future boundary
    eventArrival(owner,XR_REFERENCE_SPACE_TYPE_LOCAL,50);assert(localOrigin.recovery&&!localOrigin.failed); // unseen older event after a different consumed one
    auto oldOrigin=S->hostRecenterSeq;
    assert(!publishFrame(300,310,false,true)&&localOrigin.recovery&&S->hostRecenterSeq==oldOrigin);
    assert(publishFrame(301,311)&&!localOrigin.recovery&&S->hostRecenterSeq!=oldOrigin&&S->displayTime==301&&localOrigin.count==1);
    oldOrigin=S->hostRecenterSeq;assert(publishFrame(400,410)&&S->hostRecenterSeq==oldOrigin&&S->displayTime==410);
    assert(publishFrame(501,511)&&S->hostRecenterSeq!=oldOrigin&&localOrigin.count==0);
    localOrigin.reset(owner);eventArrival(owner,XR_REFERENCE_SPACE_TYPE_LOCAL,100);assert(publishFrame(200,210));
    eventArrival(owner,XR_REFERENCE_SPACE_TYPE_LOCAL,100);assert(localOrigin.recovery&&publishFrame(300,310)); // no identity proves a post-consumption equal-time duplicate
    localOrigin.reset(owner);assert(publishFrame(1000,1010));oldOrigin=S->hostRecenterSeq;
    eventArrival(owner,XR_REFERENCE_SPACE_TYPE_LOCAL,500); // no prior boundary; latest valid display is still an observed basis
    assert(localOrigin.recovery&&publishFrame(1100,1110)&&S->displayTime==1100&&S->hostRecenterSeq!=oldOrigin);
    localOrigin.reset(XR_NULL_HANDLE);assert(!publishFrame(500,510));

    S->texGen=1;Packet pk;pk.tracking.localOrigin=7;S->hostRecenterSeq=99;publishRight(pk);publishLeft(pk);
    assert(S->slotLocalOrigin[0][0]==7 && S->slotLocalOrigin[1][0]==7); // captured origin, never Present-time shared value
    for(unsigned flags:{0u,(u32)GV_SLOT_FLAT})for(int eye=0;eye<2;++eye){publishOther(pk,flags,eye);assert(S->slotLocalOrigin[eye][1]==7);}
    pk.valid=false;publishOther(pk,GV_SLOT_FLAT,0);assert(S->slotLocalOrigin[0][1]==UINT32_MAX);
    g_ring[100&31]=pk;g_ring[100&31].valid=true;g_ring[100&31].frame=100;g_ring[100&31].tracking.localOrigin=7;
    S->hostRecenterSeq=99;publishUi(100);assert(S->wuiLocalOrigin[0]==7 && S->wuiSpace[0].epoch==7);
    assert(readUi(7)==1 && readUi(8)==0 && readUi(7,false)==0);
    g_ring[100&31].frame=99;publishUi(100);assert(S->wuiLocalOrigin[0]==UINT32_MAX && readUi(7)==0);
    qPlaced=wPlaced=true;afw::lastKey[0].ok=afw::lastKey[1].ok=true;depShown[0].valid=depShown[1].valid=true;
    leadRing[0].t=99;S->nativeFgAccepted=99;presentationBoundary(1);
    assert(!qPlaced&&!wPlaced&&!afw::lastKey[0].ok&&!depShown[0].valid&&leadRing[0].t==0&&S->nativeFgAccepted==0&&render_bridge::resets==1);
    XrPosef current{};current.orientation.w=1;current.position.x=4;XrCompositionLayerQuad quad{XR_TYPE_COMPOSITION_LAYER_QUAD};
    screenPose(quad,true,current,0);assert(qPlaced&&quad.space==local&&quad.pose.position.x==4&&placements==1);
    presentationBoundary(1);current.position.x=9;screenPose(quad,true,current,0);assert(placements==1&&quad.pose.position.x==4);
    presentationBoundary(2);screenPose(quad,false,current,0);assert(quad.space==viewSp&&!qPlaced&&render_bridge::resets==2);
    screenPose(quad,true,current,0);assert(quad.space==local&&placements==2&&quad.pose.position.x==9);
    ui::wp.on=true;ui::wOrigin=6;ui::wYaw=2;S->hostRecenterSeq=7;S->poseValid=1;S->head={};S->head.q[3]=1;
    ui::follow(false);publishPanel();assert(ui::wOrigin==7&&ui::wYaw==0&&panelAllowed(7)&&!panelAllowed(8));
    S->poseValid=0;S->hostRecenterSeq=8;ui::follow(false);publishPanel();assert(S->uiPanelLocalOrigin==7&&!panelAllowed(8));
    S->uiPoseSeq|=1;assert(!panelAllowed(7));++S->uiPoseSeq; // no torn origin/panel acceptance
    for(int mode=0;mode<6;++mode){S->mode=mode==4?2:4;S->afwOn=mode==5; // native off,optical,DLSS-G,fullFI,AER,AFW
        Shown old;old.valid=true;old.localOrigin=6;assert(!imageAllowed(old,7)&&usesBlank(old,7));
        old.localOrigin=7;assert(imageAllowed(old,7)&&!usesBlank(old,7));
        assert(!imageAllowed(old,7,false)&&usesBlank(old,7,false));
        old.flags=GV_SLOT_FLAT;old.localOrigin=UINT32_MAX;assert(imageAllowed(old,7)); // flat screen positioning remains separate
    }
    native_candidate::Snapshot snapshots[2];assert(native_candidate::read(S,0,0,snapshots[0])&&native_candidate::read(S,1,0,snapshots[1]));
    auto mutated=snapshots[1];++mutated.localOrigin;assert(!native_candidate::same(mutated,snapshots[1]));
    S->hostRecenterSeq=7;S->poseFrame=99;S->uiPanelLocalOrigin=7;S->wuiLocalOrigin[0]=7;
    S->imageLease[0]=5; // unfinished/retained lease identity is not part of origin invalidation
    localOrigin.reset(owner,(u32)S->hostRecenterSeq,S->poseFrame!=0);
    assert(localOrigin.recovery&&S->hostRecenterSeq==7);
    assert(!publishFrame(1000,1010,false,true)&&S->hostRecenterSeq==7&&localOrigin.recovery);
    assert(publishFrame(1001,1011)&&S->hostRecenterSeq==8&&S->displayTime==1001);
    presentationBoundary(8);Shown previous;previous.valid=true;previous.localOrigin=7;
    assert(!imageAllowed(previous,8)&&usesBlank(previous,8)&&!panelAllowed(8)&&readUi(8)==0&&S->imageLease[0]==5);
    localOrigin.reset(owner,0,false);assert(!localOrigin.recovery&&publishFrame(2000,2010)&&S->hostRecenterSeq==0&&S->displayTime==2010); // fresh mapping behavior retained
    std::printf("recenter proposal PASS: actual publication/consumer/three image producers/admission/fallback; timeline, cache, F11; commits=%u; sizeof=%zu slotOrigin=%zu uiOrigin=%zu\n",inputCommits,sizeof(GvShared),offsetof(GvShared,slotLocalOrigin),offsetof(GvShared,wuiLocalOrigin));
}
'''
path=w/'recenter_proposal_test.cpp';path.write_text(cpp);exe=w/'recenter_proposal_test.exe'
command=[str(compiler),'-std=c++17','-O2','-static','-I'+str(candidate),'-I'+str(root/'mod/src'),'-I'+str(root/'deps/openxr/include'),str(path),'-o',str(exe)]
subprocess.run(command,check=True);r=subprocess.run([str(exe)],capture_output=True,text=True)
(w/'proposal-test.log').write_text(r.stdout+r.stderr);print(r.stdout+r.stderr,end='');r.check_returncode()
(w/'extracted-source-sha256.json').write_text(json.dumps({name:hashlib.sha256(value.encode()).hexdigest() for name,value in {'publication':publication,'event':event,'consumer':consume,'F11':f11,'native-right':right,'native-left':left,'other-mode':other,'admission':filterline,'fallback':projection}.items()},indent=2))

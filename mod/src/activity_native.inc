// The native Haiku script measures three POS_SCREEN_FROM_WORLD results
// against (0,0). The marker renderer projects the same points independently,
// using a different (already VR-adjusted) camera and lens. A fixed quad alone
// consequently magnifies movement and leaves native targeting on a stick.
// Replace only those three XY results, and only after each original call.
// No native pointer escapes the call, no native button is written.
#include "activity_site.h"
namespace ui { static void springPoll(); }
namespace activity_native {
using namespace activity_site;
using VM=void (*)(u8*,u8*,u8*);
using Marker=void (*)(u8*);
static VM originalVM=nullptr;
static Marker originalMarker=nullptr;
static std::atomic<bool> installed{false};
static SRWLOCK guard=SRWLOCK_INIT;
struct Points {
    float p[3][3]{};
    unsigned count=0;
    int index(const float* a)const{
        for(unsigned i=0;i<count;i++)if(haiku_gaze::samePoint(a,p[i]))return int(i);
        return -1;
    }
    bool add(const float* a){
        if(!haiku_gaze::finitePoint(a)||index(a)>=0)return false;
        if(count>=3)count=0;
        memcpy(p[count++],a,12);
        return count==3;
    }
    bool matches(const Points& b)const{
        return count==3 && b.count==3 && index(b.p[0])>=0 && index(b.p[1])>=0 && index(b.p[2])>=0;
    }
};
// The VM compares three calls to the same centre. If the camera updates
// part-way through a scan, use the new pose on the next scan.
struct Scan {
    unsigned seen=0;
    u64 at=0;
    float head[3]{},forward[3]{};
    float score[3]{2,2,2};
    int nearest=-1;
    haiku_gaze::Offset error{};
};
struct State {
    Points pending{},markers{},lines{};
    haiku_timing::Stamp picks{},shotStamp{};
    u64 received=0;
    int64_t displayTime=0;
    u32 ticket=0;
    LONG sequence=0;
    bool pickerCurrent(u64 now)const{
        return ready && (now-pickAt<=250 || picks.alive(g_simTicks.load(),g_renderEpoch.load(),g_consumedLocalOrigin.load(),1));
    }
    float shot[3]{},head[3]{},forward[3]{};
    u64 shotAt=0,pickAt=0,headAt=0,report=0;
    u32 epoch=0,origin=~0u,number=0;
    haiku_gaze::Stage stage{};
    unsigned marked=0,observed=0;
    Scan scan{};
    int reported=-1;
    bool full=false;
    bool ready=false;
};
static State state;
static u32 serial=0;
static std::atomic<bool> hasStage{false};
static std::atomic<bool> fallback{false};
static std::atomic<u64> firstCall{0},lastFocus{0},lastAxis{0};
static void compatibility(const char* why){
    if(!fallback.exchange(true))
        logf("HAIKU GAZE: %s, using native headset steering for this activity",why);
}
// Do not strand a revised script. In ordinary gameplay no timer, scan or
// geometry check runs. Once a usable trio has locked, a long line reading
// or a pause is not a failure.
static void cameraTick(){
    if(fallback.load() || hasStage.load() || !vrin::haikuGazeInput())return;
    const u64 now=GetTickCount64();
    const u64 started=firstCall.load(),tick=lastFocus.load();
    if(started && now-started>850 && tick && now-tick<125)
        compatibility("incomplete marker set");
}
static void reset(){
    AcquireSRWLockExclusive(&guard);
    state=State{};
    hasStage.store(false);
    fallback.store(false);firstCall=0;lastFocus=0;lastAxis=0;
    ReleaseSRWLockExclusive(&guard);
}
static void shotOrigin(const float* point){
    if(!haiku_gaze::finitePoint(point))return;
    AcquireSRWLockExclusive(&guard);
    memcpy(state.shot,point,12);state.shotAt=GetTickCount64();
    state.shotStamp.mark(g_simTicks.load(),g_renderEpoch.load(),g_consumedLocalOrigin.load());
    ReleaseSRWLockExclusive(&guard);
}
static void setupPoint(const float* point){
    AcquireSRWLockExclusive(&guard);
    if(state.markers.add(point) && !state.lines.matches(state.markers)){
        state.pending={}; state.ready=false; state.headAt=0; hasStage.store(false);
        firstCall=0;lastFocus=0;
    }
    ReleaseSRWLockExclusive(&guard);
}
static float uiAspect(){
    if(!S)return 16.f/9.f;
    const float a=S->dispAspect;
    if(a>.5f && a<5.f)return a;
    const float h=float(S->uiH);
    const float ar=h>0?float(S->uiW)/h:0;
    return ar>.5f && ar<5.f ? ar : 16.f/9.f;
}
static void focus(const float* point,const float* camera,float* result){
    const u64 now=GetTickCount64();
    float xy[2]={2,2};
    bool announce=false,report=false,authored=false;
    Scan trace{};
    const auto previous=lastFocus.exchange(now);
    if((!firstCall.load() || !previous || now-previous>250) && !hasStage.load())firstCall=now;
    if(!haiku_gaze::finitePoint(point)){memcpy(result,xy,sizeof xy);return;}
    unsigned marked=0,observed=0;
    int line=-1;
    u32 number=0;
    float tx=0,ty=0;
    AcquireSRWLockExclusive(&guard);
    State& s=state;
    const auto tick=g_simTicks.load();
    const auto scene=g_renderEpoch.load(),origin=g_consumedLocalOrigin.load();
    if(s.pending.count && now-s.pickAt>250 && !s.picks.alive(tick,scene,origin,0))s.pending={};
    s.picks.mark(tick,scene,origin);
    s.pickAt=now;
    line=s.lines.index(point);
    if(!s.ready || line<0){
        // Markers are created before the question and may be created under a
        // transition. The picker itself is authoritative, including on resume.
        if(s.markers.count==3 && s.markers.index(point)>=0 && !s.lines.matches(s.markers))
            s.pending=s.markers;
        else if(s.ready){
            s.pending={};s.ready=false;s.headAt=0;hasStage.store(false);
            firstCall=now;
        }
        if(s.pending.count!=3)s.pending.add(point);
        if(s.pending.count==3){
            auto& a=s.stage;
            authored=s.shotAt && (now-s.shotAt<=500 || s.shotStamp.alive(tick,scene,origin,0)) && haiku_gaze::frame(s.shot,s.pending.p,uiAspect(),a);
            if(authored ||
               (camera && haiku_gaze::frame(camera,s.pending.p,uiAspect(),a))){
                s.lines=s.pending;s.ready=true;s.number=++serial;s.headAt=0;s.report=0;
                s.marked=s.observed=0;s.scan={};s.reported=-1;s.full=false; firstCall=0;
                a.units=g_cfg.unitsPerM;
                line=s.lines.index(point);announce=true;tx=a.tanX;ty=a.tanY;
                hasStage.store(true);
            }
            s.pending={};
        }
    }
    if(s.ready && line>=0){
        number=s.number;
        auto& scan=s.scan;
        const unsigned bit=1u<<line;
        if(s.headAt && now-s.headAt<180 && s.epoch==g_renderEpoch.load() &&
           s.origin==g_consumedLocalOrigin.load()){
            if(!scan.seen || (scan.seen&bit) || now-scan.at>=180){
                scan=Scan{};scan.at=s.headAt;
                memcpy(scan.head,s.head,12);memcpy(scan.forward,s.forward,12);
            }
            scan.seen|=bit;
            haiku_gaze::Offset error{};
            if(haiku_gaze::pick(s.stage,s.lines.p[line],scan.head,scan.forward,xy[0],xy[1],&error)){
                scan.score[line]=xy[0];
                if(scan.nearest<0 || xy[0]<scan.score[scan.nearest]){scan.nearest=line;scan.error=error;}
            }
        }else scan={};
        s.observed|=bit;
        const bool full=scan.nearest>=0 && scan.score[scan.nearest]<=.30f;
        const bool changed=scan.nearest!=s.reported || s.full!=full;
        if(!announce && s.observed==7 && (scan.seen==7 || !scan.seen) &&
           now-s.report>=(changed ? 250u:2000u)){
            marked=s.marked;observed=s.observed;report=true;trace=scan;
            s.marked=s.observed=0;s.report=now;s.reported=scan.nearest;s.full=full;
        }
    }
    ReleaseSRWLockExclusive(&guard);
    // A stale/lost head or the first incomplete trio must not auto-pick an
    // answer. ZW and the rest of the VM stack are the original native result.
    memcpy(result,xy,sizeof xy);
    if(announce)logf("HAIKU GAZE: stage %u from %s, half tangents %.3f %.3f",number,authored?"shot":"view",tx,ty);
    if(report){
        const int k=trace.nearest;
        const float best=k>=0 ? trace.score[k]:2.f;
        logf("HAIKU GAZE: stage %u calls=%x markers=%x nearest=%d scores=%.3f,%.3f,%.3f focus=%d glyphRightUpDeg=%.2f,%.2f ageMs=%d",
            number,observed,marked,k,trace.score[0],trace.score[1],trace.score[2],best<=.3f?1:0,
            atanf(trace.error.right)*57.29578f,atanf(trace.error.up)*57.29578f,trace.at?int(now-trace.at):-1);
    }
}
// Game thread only. Make a fresh level anchor once for each of the three
// authored viewpoints. They can be tens of metres apart. From then on the
// scene, line geometry and controller-facing use one stable orientation.
struct Camera {
    u32 stage=0,epoch=0,origin=0,revision=0,recenter=0;
    float basis[3][3]{},position[3]{},entry[3]{};
    activity_ui::Canvas panel{};
};
static Camera active;
static u32 begin(const FramePkt& pk,float* gm,float& hdSnap,activity_ui::View& view){
    if(g_activityMode.load(std::memory_order_relaxed)!=scripted_activity::Haiku)return 0;
    cameraTick();
    if(!hasStage.load() || !vrin::haikuGazeInput() || !pk.valid || !pk.tracking.valid ||
       pk.flat || pk.epoch!=g_renderEpoch.load() || pk.tracking.localOrigin!=g_consumedLocalOrigin.load())return 0;
    const u64 now=GetTickCount64();
    AcquireSRWLockShared(&guard);
    const u32 key=state.pickerCurrent(now) ? state.number : 0;
    const auto s=state.stage;
    ReleaseSRWLockShared(&guard);
    if(!key)return 0;
    auto &v=active;
    const u32 recenter=S?u32(S->theaterRecenter):0;
    if(v.stage!=key || v.origin!=pk.tracking.localOrigin || v.epoch!=pk.epoch ||
       v.revision!=g_yawReferenceRevision || v.recenter!=recenter){
        afwm::Pose head{};
        memcpy(head.q,pk.tracking.head.q,16);memcpy(head.p,pk.tracking.head.p,12);
        Camera c{};
        if(!activity_ui::chart(s,head,c.panel))return 0;
        float headLocal[3][3],d[3];
        poseLocal(pk.tracking.head,headLocal,d);memcpy(c.entry,d,12);
        float fx=headLocal[0][0], fy=headLocal[1][0];
        if(fx*fx+fy*fy<.005f){fx=headLocal[1][1];fy=-headLocal[0][1];}
        const float yaw=atan2f(s.forward[1],s.forward[0])-atan2f(fy,fx);
        c.basis[0][0]=c.basis[1][1]=cosf(yaw);
        c.basis[0][1]=sinf(yaw);c.basis[1][0]=-c.basis[0][1];c.basis[2][2]=1;
        for(int i=0;i<3;++i){
            c.position[i]=s.center[i];
            if(g_cfg.headPos)for(int j=0;j<3;j++)c.position[i]-=d[j]*c.basis[j][i]*s.units;
        }
        if(!haiku_gaze::finitePoint(c.position))return 0;
        c.stage=key;c.origin=pk.tracking.localOrigin;c.epoch=pk.epoch;
        c.revision=g_yawReferenceRevision;c.recenter=recenter;
        // Recenter moves the panel even if the script is still comparing the
        // same three points. No distance may refer to the previous chart.
        AcquireSRWLockExclusive(&guard);
        const bool current=state.ready && state.number==key;
        if(current){state.scan={};state.headAt=0;state.observed=0;}
        ReleaseSRWLockExclusive(&guard);
        if(!current)return 0;
        v=c;
    }
    for(int i=0;i<3;i++)memcpy(gm+4*i,v.basis[i],12);
    memcpy(gm+12,v.position,12);hdSnap=0;view.fixed=v.panel;
    return key;
}
// The animation worker needs a decision before skinning. Keep the same
// projection through both renders even if a script advances, retires or
// times out between them. A new chart starts on the next simulation.
// Never re-use a packet after an epoch or LOCAL space change.
struct FrameCamera {
    u64 tick=0;
    Camera camera{};
    void store(u64 simulation,u32 key){
        tick=simulation;
        camera=key && active.stage==key?active:Camera{};
    }
    u32 apply(u64 simulation,const FramePkt& pk,float* gm,float& snap,activity_ui::View& view)const{
        if(!camera.stage || simulation!=tick || !pk.valid || !pk.tracking.valid || pk.flat ||
           g_activityMode.load(std::memory_order_relaxed)!=scripted_activity::Haiku ||
           camera.epoch!=pk.epoch || pk.epoch!=g_renderEpoch.load() ||
           camera.origin!=pk.tracking.localOrigin || camera.origin!=g_consumedLocalOrigin.load())return 0;
        for(int i=0;i<3;++i)memcpy(gm+4*i,camera.basis[i],12);
        memcpy(gm+12,camera.position,12);
        snap=0;view.fixed=camera.panel;
        return camera.stage;
    }
};
static FrameCamera prepared;
// begin() supplies a level, unshifted basis and zero snap for the fixed
// chart. Only the forward axis and the centre position are needed here.
static void shotHead(const FramePkt& pk,const float* base,float* center){
    float rotation[3][3],d[3];
    poseLocal(pk.tracking.head,rotation,d);
    for(int i=0;i<3;++i){
        float direction=0,offset=0;
        for(int j=0;j<3;++j){
            direction+=rotation[j][0]*base[j*4+i];
            offset+=d[j]*base[j*4+i];
        }
        center[i]=direction;
        center[12+i]=base[12+i]+(g_cfg.headPos?offset*g_cfg.unitsPerM:0.f);
    }
}
static void observe(u32 key,const FramePkt& pk,const float* head){
    if(!key || !haiku_gaze::finitePoint(head) || !haiku_gaze::finitePoint(head+12))return;
    AcquireSRWLockExclusive(&guard);
    if(state.ready && state.number==key){
        memcpy(state.head,head+12,12);memcpy(state.forward,head,12);
        state.epoch=pk.epoch;state.origin=pk.tracking.localOrigin;
        // On a rotation-only setup the scene intentionally ignores
        // translation, but the physical gaze ray still starts at the head.
        if(!g_cfg.headPos && active.stage==key){
            float r[3][3],d[3];poseLocal(pk.tracking.head,r,d);
            for(int i=0;i<3;i++)for(int j=0;j<3;j++)
                state.head[i]+=(d[j]-active.entry[j])*active.basis[j][i]*state.stage.units;
        }
        // Both pre-animation and camera callbacks can see one XR packet.
        // Never make the same pose young again after a long native wait.
        const auto& sample=pk.tracking;
        if(!state.received || !(sample.ticket || sample.seq || sample.time) ||
           state.ticket!=sample.ticket || state.sequence!=sample.seq || state.displayTime!=sample.time){
            state.ticket=sample.ticket;state.sequence=sample.seq;state.displayTime=sample.time;
            state.received=GetTickCount64();
        }
        state.headAt=state.received;
    }
    ReleaseSRWLockExclusive(&guard);
}
// CUiMarker::UpdateProjection runs immediately before UI layout reads
// +8B0. Retain the normal update (including depth tests) for every marker.
// Only standalone UI markers at one of this stanza's exact positions qualify.
static void updateMarker(u8* m){
    originalMarker(m);
    if(!hasStage.load(std::memory_order_relaxed) || !m || !vrin::haikuGazeInput())return;
    u64 vt=0,link=0;memcpy(&vt,m,8);
    if(vt!=u64(g_base+GV_RVA(0x1130FD8)) || !m[0x849])return;
    memcpy(&link,m+0x7f8,8);
    if(link)return;
    float world[3],xy[2];
    memcpy(world,m+0x850,12);
    const u64 now=GetTickCount64();
    AcquireSRWLockExclusive(&guard);
    auto& s=state;
    const int i=s.pickerCurrent(now) ? s.lines.index(world) : -1;
    const bool project=i>=0 && haiku_gaze::marker(s.stage,s.lines.p[i],xy[0],xy[1]);
    if(project)s.marked|=1u<<i;
    ReleaseSRWLockExclusive(&guard);
    if(!project)return;
    // The chart is a real quad; XR clips the part behind the user. Do not
    // let one eye's native offscreen flag or arrow move/clamp the text.
    memcpy(m+0x8b0,xy,8);m[0x8c3]=0;
}
static Site siteFor(u8* vm,u8* op,u32 word,u8*& args){
    // Same alignment and stack offsets as ScriptVM_CallNative. Aligned
    // inline descriptor = argument mask, padding, resolved method address.
    u8 *next,*top;
    memcpy(&next,vm+0x10,8);
    if(next!=op+4)return Other;
    const auto record=(const u8*)((uintptr_t(next)+7)&~uintptr_t(7));
    u32 before[8],mask,after[2];
    uintptr_t fn=0;
    memcpy(&mask,record,4);memcpy(&fn,record+8,8);
    if(fn<=uintptr_t(g_base) || fn-uintptr_t(g_base)>=0x10fc000)return Other;
    if(!safeCopy(before,op-32,32)||!safeCopy(after,record+16,8))return Other;
    const auto id=identify(word,before,mask,after);
    if(id==Other)return Other;
    memcpy(&top,vm+0x30,8);
    if(!top || !op[1])return Other;
    args=top-op[1];
    return id;
}
static void nativeCall(u8* vm,u8* op,u8* object){
    // Called by unrelated scripts, too. In ordinary gameplay this is one
    // cheap activity check and the native call, without a clock or lock.
    const bool haiku=g_activityMode.load(std::memory_order_relaxed)==scripted_activity::Haiku;
    const bool spring=g_jinMode.load(std::memory_order_relaxed)==7;
    if((!haiku&&!spring) || !object || !vm || !op)return originalVM(vm,op,object);
    u32 word;memcpy(&word,op,4);
    if(!candidate(word,haiku,spring))return originalVM(vm,op,object);
    u8* a=nullptr;
    const auto call=siteFor(vm,op,word,a);
    if(call==Other)return originalVM(vm,op,object);
    if(call==SpringX || call==SpringY){
        u32 which;memcpy(&which,a+4,4);
        if(which==(call==SpringX?0x68u:0x69u))ui::springPoll();
        return originalVM(vm,op,object);
    }
    if(!installed.load())return originalVM(vm,op,object);
    if(call==StickX || call==StickY){
        u32 axisIndex;memcpy(&axisIndex,a+4,4);
        originalVM(vm,op,object);
        if(axisIndex==1 && vrin::haikuGazeInput()){
            if(!hasStage.load()){
                const u64 now=GetTickCount64();
                const auto previous=lastAxis.exchange(now);
                if(!firstCall.load() || now-previous>250)firstCall=now;
                if(now-firstCall.load()>850 && !lastFocus.load())compatibility("no matching focus call");
            }
            if(!fallback.load())memset(a,0,4);
        }
        return;
    }
    float point[3];
    if(call==Cut || call==Move){
        memcpy(point,a,12);
        shotOrigin(point);
        return originalVM(vm,op,object);
    }
    memcpy(point,a+16,12);
    if(call>=Marker0 && call<=Marker2){
        uintptr_t target;memcpy(&target,a,8);
        if(!target)setupPoint(point);
        return originalVM(vm,op,object);
    }
    originalVM(vm,op,object);
    if(call==Focus && vrin::haikuGazeInput()){
        float eye[3];
        memcpy(eye,object+0x130,12);
        focus(point,eye,reinterpret_cast<float*>(a));
    }
}
static void install(){
    const Sig vm{"Activity native dispatch",GV_RVA(0x711FE0),
        "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 30 0F B6 42 01 33 FF 4D 8B C8"};
    const Sig marker{"Activity marker projection",GV_RVA(0x6F26F0),
        "48 8B C4 48 89 78 20 55 48 8D 68 98 48 81 EC 60 01 00 00 0F 29 70 E8 0F 29 78 D8"};
    const auto v=checkSig(vm)?MH_CreateHook(g_base+vm.rva,(void*)nativeCall,(void**)&originalVM):MH_ERROR_NOT_EXECUTABLE;
    const auto m=v==MH_OK&&checkSig(marker)?MH_CreateHook(g_base+marker.rva,(void*)updateMarker,(void**)&originalMarker):MH_ERROR_NOT_EXECUTABLE;
    installed.store(v==MH_OK && m==MH_OK);
    logf("HAIKU GAZE: VM %s, markers %s, %s",MH_StatusToString(v),MH_StatusToString(m),
        installed.load()?"direct focus":"headset fallback");
}
} // namespace activity_native

// Exercise production diagnostic recording without opening a device/runtime.
#define wWinMain unusedHostEntry
#include "../mod/src/host.cpp"
#undef wWinMain
// Both sides of the v53 demand handshake, without touching a hotkey or file.
template<class Check>
static void motionChecks(Check check) {
    static GvShared storage{};
    S=&storage;
    texGen=S->texGen=4;
    S->afwOn=S->mvOn=g_afwTemporalH=1;
    S->renderEpoch=7;
    S->motionRequest=GV_MOTION_DEMAND;
    const LONG muted=gvMotionForR3(texGen);
    bool protocol=true;
    for(unsigned mode=0;mode<8;++mode) {
        const bool temporal=mode&1,afwMode=mode&2,guides=mode&4;
        auto need=[&](LONG r){return gvHostNeedsMotion(temporal,afwMode,guides,r,texGen);};
        protocol &= need(muted)==guides;
        protocol &= need(GV_MOTION_DEMAND)==(guides||(temporal&&afwMode));
        for(LONG r:{0L,-1L,GV_MOTION_CAPTURE,gvMotionForR3(5)})
            protocol &= need(r)==(guides||temporal);
    }
    check("generation, guides, legacy, capture, disabled and ordinary motion",protocol);
    check("unknown generation cannot opt out",gvMotionForR3(0)==GV_MOTION_DEMAND &&
          gvMotionForR3(-1)==GV_MOTION_DEMAND && gvMotionForR3(65536)==GV_MOTION_DEMAND);
    check("first AFW capture retains ordinary immediate trigger",afwcap::wanted(true));
    afwcap::motionDemand(true,7);
    check("resolved AFW saves both host-only copies",S->motionRequest==muted &&
          !gvHostNeedsMotion(true,true,false,S->motionRequest,S->texGen));
    S->texGen=5;
    check("resize restores publication before host observes resize",
          gvHostNeedsMotion(true,true,false,S->motionRequest,S->texGen));
    afwcap::motionDemand(true,7);
    check("old resource proof cannot opt out on new textures",S->motionRequest==GV_MOTION_DEMAND);
    S->texGen=4;
    bool gates=true;
    for(unsigned condition=0;condition<13;++condition) {
        S->afwOn=condition!=0; S->mvOn=condition!=1; g_afwTemporalH=condition!=2;
        g_hostLive=condition==3; g_afwTAb=condition==4; g_afwTBench=condition==5;
        g_afwR3Bench=condition==6; g_afwResolve=condition==7?1:condition==8?2:3;
        render_bridge::cfg.frameGen=condition==9 ? 2 : condition==10 ? 3 : 0;
        afwcap::motionDemand(condition!=11,condition==12?6:7);
        gates &= S->motionRequest==GV_MOTION_DEMAND;
    }
    check("disabled, live controls, guides, benchmark and R3 refusals keep vectors",gates);
    afwcap::motionDemand(true,7);
    check("Ctrl+Alt+F9 waits for vectors without blocking",!afwcap::wanted(true) &&
          S->motionRequest==GV_MOTION_CAPTURE);
    bool waited=true;
    for(int i=0;i<6;++i) {
        afwcap::motionDemand(true,7);
        waited &= !afwcap::wanted(false) && S->motionRequest==GV_MOTION_CAPTURE;
        const int e=i/3,b=i%3;
        auto& sl=S->slot[e][b]; auto& sx=S->slotX[e][b];
        sl.fence=i+1; sl.gen=4; S->slotEpoch[e][b]=7;
        sl.frame=sl.dFrame=sx.mvFrame=i+1; sx.mvW=1520; sx.mvH=1624;
    }
    S->slot[1][2].seq=1;
    waited &= !afwcap::wanted(false);
    S->slot[1][2].seq=2;
    check("six images required, seqlock respected, request holds through R3",waited);
    check("capture resumes once",afwcap::wanted(false) && S->motionRequest==GV_MOTION_DEMAND &&
          !afwcap::wanted(false));
    afwcap::motionDemand(true,7);
    check("already populated capture needs no delay",afwcap::wanted(true));
    S->slotX[1][2].mvFrame=0;
    check("partial capture primes",!afwcap::wanted(true));
    afwcap::captureStart=GetTickCount64()-751;
    check("capture timeout restores normal demand",afwcap::wanted(false) &&
          S->motionRequest==GV_MOTION_DEMAND);
    afwcap::motionDemand(false,7);
    check("fallback retains capture history requirement",!afwcap::wanted(true));
    S->mvOn=0;
    check("loss of shared motion ring cannot hang capture",afwcap::wanted(false));
    S->mvOn=1; S->renderEpoch=8;
    check("new AFW epoch can capture immediately",afwcap::wanted(true));
    S->afwOn=0;
    check("other modes still prime for diagnostics",!afwcap::wanted(true) &&
          S->motionRequest==GV_MOTION_CAPTURE);
}
template<class Check>
static void stallChecks(Check check) {
    using namespace afw_trace;
    const StallWindow valid{1000000,1003000,1076000,23,23,true,false,false};
    const ClockSample base{8000000,9000000,10000000,9100000,1099998,1100002};
    ClockSample c=base;
    u64 ticks[afw::kTs]={7912000,7912500,7913000,7913500,7914000,7914500,7915000,7915500};
    int reads=0;
    auto read=[&](ClockSample& out){++reads;out=c;return true;};
    WarpTiming t{};
    check("warp stamps mapped from a different epoch and clock frequency",
          !warpTiming(valid,ticks,1000000,read,t) &&
          t.firstMs==-1. && t.lastMs==2.5 && t.gapMs==70.5 && t.tailMs<0 && reads==1);
    u64 tail=7915875;
    check("final stamp separates headset work from remaining submission time",
          !warpTiming(valid,ticks,1000000,read,t,&tail) && t.tailMs==.375 && t.gapMs-t.tailMs==70.125);
    tail=ticks[afw::kTs-1]-1;
    check("reject a stale final stamp",!warpTiming(valid,ticks,1000000,read,t,&tail) && t.tailMs<0);
    tail=7990000;
    check("reject final stamp after return",!warpTiming(valid,ticks,1000000,read,t,&tail) && t.tailMs<0);
    TailProbe probe;
    check("no sampling before an AFW stall",!probe.due(12000000));
    probe.arm(2000000);
    check("stall sampling observes throttle and expires",probe.remaining==120 && !probe.due(2999999) &&
          probe.due(3000000) && probe.due(6999999) && !probe.due(7000000));
    probe.remaining=0;probe.arm(8000000);
    check("sampling cannot rearm after completion or exhaustion",!probe.due(9000000));
    reads=0;
    const auto bad=reinterpret_cast<const u64*>(1);
    auto refused=[&](StallWindow w){return warpTiming(w,bad,1000000,read,t,bad)!=nullptr;};
    auto w=valid; w.returned=w.entered+44999;
    check("ordinary submits never read timestamps or calibrate",refused(w) && !reads);
    w=valid; w.completed--;
    check("unretired command lists cannot read mapped memory",refused(w) && !reads);
    w.completed=UINT64_MAX;
    check("device removal cannot fake a completed fence",refused(w) && !reads);
    w=valid; w.required=0;
    check("missing signal cannot reuse a retired range",refused(w) && !reads);
    w=valid; w.reused=true;
    check("cached eyes cannot use older stamps",refused(w) && !reads);
    w=valid; w.captured=true;
    check("diagnostic warps never stand in for the headset eye",refused(w) && !reads);
    w=valid; w.rebuilt=false;
    check("no warp cannot use another slot",refused(w) && !reads);
    check("unavailable timing remains optional",warpTiming(valid,nullptr,1000000,read,t) &&
          warpTiming(valid,ticks,0,read,t) && !reads);
    ticks[1]=ticks[0]-1;
    check("reject unordered GPU stamps",warpTiming(valid,ticks,1000000,read,t) && !reads);
    ticks[1]=ticks[0];
    check("zero-cost subphases are legal",!warpTiming(valid,ticks,1000000,read,t));
    c.before-=300;
    check("discard interrupted CPU clock samples",warpTiming(valid,ticks,1000000,read,t));
    c=base; c.qpcNow=c.cpu-1;
    check("discard a backwards QPC",warpTiming(valid,ticks,1000000,read,t));
    c=base; c.gpu+=20000;
    check("discard a range from a prior frame",warpTiming(valid,ticks,1000000,read,t));
    c=base; c.gpu-=80000;
    check("discard stamps past the observed completed fence",warpTiming(valid,ticks,1000000,read,t));
    check("calibration failure cannot manufacture an interval",
          warpTiming(valid,ticks,1000000,[](ClockSample&){return false;},t));
}
int main(){int errors=0;auto check=[&](const char* n,bool p){printf("%s: %s\n",n,p?"PASS":"FAIL");errors+=!p;};
 Shown pick[2]{};pick[0].valid=true;pick[0].tex=1;pick[0].fence=9;pick[0].imgFrame=23;pick[0].epoch=7;
 afw::trace[0]=afw::WarpTrace{};auto& w=afw::trace[0];w.called=w.success=true;w.actual=w.requested=3;w.dst.q[3]=1;w.a.tex=1;w.a.fence=9;w.a.cam.pose.q[3]=1;w.a.cam.fov[0]=-.7f;
 afw_trace::note(pick,0,7,10);
 check("records actual input camera and native identity",afw_trace::head==1 && afw_trace::records[0].source[0].imgFrame==23 && afw_trace::records[0].warp.a.cam.fov[0]==-.7f);
 for(int i=0;i<300;i++){pres::presFrame++;afw_trace::note(pick,0,7,10);}
 check("stable frames do not trigger transition",!afw_trace::pending&&!afw_trace::frozenCount);
 w.actual=1;afw_trace::note(pick,0,7,11);
 check("fallback transition arms delayed window",afw_trace::pending==16);
 for(int i=0;i<16;i++)afw_trace::note(pick,0,7,11);
 check("retained window fills bounded ring",afw_trace::frozenCount==256&&!afw_trace::pending);
 check("window preserves both sides of transition",afw_trace::frozen[238].warp.actual==3&&afw_trace::frozen[239].warp.actual==1&&afw_trace::frozen[255].warp.actual==1);
 const auto saved=afw_trace::frozen[255].submitted;w.actual=3;for(int i=0;i<300;i++)afw_trace::note(pick,0,8,22);
 check("later activity does not overwrite retained incident",afw_trace::frozen[255].submitted==saved);
 afw_trace::frozenCount=0;w.dst.p[0]=.5f;afw_trace::note(pick,0,8,23);check("large camera step captured",afw_trace::pending==16);
 const auto count=afw_trace::head;
 afw_trace::pending=afw_trace::frozenCount=0;
 afw_trace::note(pick,0,7,24,false);
 check("ordinary session skips the ring on a stable image",afw_trace::head==count&&!afw_trace::announced);
 w.actual=1;afw_trace::note(pick,0,7,25,false);
 check("ordinary session still reports a transition",afw_trace::announced&&!afw_trace::pending);
 for(int i=0;i<300;i++)afw_trace::note(pick,0,7,26,false);
 check("ordinary session never freezes or writes the ring",afw_trace::head==count&&!afw_trace::frozenCount);
 motionChecks(check);
 stallChecks(check);
 return errors?1:0;
}

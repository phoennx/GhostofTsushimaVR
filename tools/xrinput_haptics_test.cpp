// Actual xrinput.h, selected by include directory; no runtime/game/desktop.
#include <windows.h>
#include <openxr/openxr.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "gotvr_shared.h"
using u32=uint32_t; using u64=uint64_t;
static wchar_t g_dir[MAX_PATH]=L".";
static GvShared shared{}; static GvShared *S=&shared;
static XrInstance inst{}; static XrSession sess{}; static XrSpace local{};
static PFN_xrGetInstanceProcAddr gipa{}; static PFN_xrLocateSpace xrLocateSpace_{};
static void logf(const char *, ...) {}
static bool ok(XrResult r,const char *) {return XR_SUCCEEDED(r);}
static u64 clockMs=1000;
static ULONGLONG fakeTick() {return clockMs;}
#define GetTickCount64 fakeTick
#include "xrinput.h"
#undef GetTickCount64
#define CHECK(x) do {if(!(x)){std::fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
struct Event {int hand;bool stop;float amplitude;XrDuration duration;u64 at;};
static std::vector<Event> events;
static XrResult syncResult=XR_SUCCESS, applyResult=XR_SUCCESS, stopResult=XR_SUCCESS;
static unsigned frames=0;
static int side(const XrHapticActionInfo *i) {CHECK(i->action==xin::act[xin::A_HAPTIC]);CHECK(i->subactionPath==1||i->subactionPath==2);return int(i->subactionPath-1);}
static XrResult XRAPI_CALL sync(XrSession,const XrActionsSyncInfo *) {return syncResult;}
static XrResult XRAPI_CALL booleanState(XrSession,const XrActionStateGetInfo *,XrActionStateBoolean *s) {s->isActive=XR_FALSE;return XR_SUCCESS;}
static XrResult XRAPI_CALL scalar(XrSession,const XrActionStateGetInfo *,XrActionStateFloat *s) {s->isActive=XR_FALSE;return XR_SUCCESS;}
static XrResult XRAPI_CALL vec(XrSession,const XrActionStateGetInfo *,XrActionStateVector2f *s) {s->isActive=XR_FALSE;return XR_SUCCESS;}
static XrResult XRAPI_CALL pose(XrSession,const XrActionStateGetInfo *,XrActionStatePose *s) {s->isActive=XR_FALSE;return XR_SUCCESS;}
static XrResult XRAPI_CALL apply(XrSession,const XrHapticActionInfo *i,const XrHapticBaseHeader *b) {
    CHECK(b->type==XR_TYPE_HAPTIC_VIBRATION);auto v=(const XrHapticVibration*)b;
    CHECK(v->frequency==XR_FREQUENCY_UNSPECIFIED);CHECK(v->duration>0);CHECK(v->amplitude>=0&&v->amplitude<=1);
    events.push_back({side(i),false,v->amplitude,v->duration,clockMs});return applyResult;
}
static XrResult XRAPI_CALL stop(XrSession,const XrHapticActionInfo *i) {events.push_back({side(i),true,0,0,clockMs});return stopResult;}
static void run(u64 now,bool focused=true) {events.clear();clockMs=now;++frames;xin::frame((XrTime)now*1000000,focused,[](auto publish){publish();});}
static void pulse(int h,float amp,u32 ms,u64 issued=0,bool freshContact=false,bool confirmed=false) {
    auto &stamp=S->pulseClock[h];gvWriteBegin(&stamp.sequence);stamp.issuedMs=(u32)(issued?issued:clockMs);
    S->hapPulseAmp[h]=amp;S->hapPulseMs[h]=ms;++S->hapPulseSeq[h];gvPulseWriteEnd(&stamp.sequence,freshContact,confirmed);
}
static void reset() {
    std::memset(S,0,sizeof *S);xin::hapOn[0]=xin::hapOn[1]=false;xin::hapSeen[0]=xin::hapSeen[1]=0;
    syncResult=applyResult=stopResult=XR_SUCCESS;xin::neutral();run(clockMs+1000);S->padPollMs=clockMs;
}
static void applied(int h,float amplitude,unsigned ms) {
    unsigned n=0;for(const auto&e:events)if(e.hand==h){++n;CHECK(!e.stop);CHECK(e.amplitude==amplitude);CHECK(e.duration==(XrDuration)ms*1000000);}
    CHECK(n==1);
}
static void stopped(int h) {unsigned n=0;for(const auto&e:events)if(e.hand==h){++n;CHECK(e.stop);}CHECK(n==1);}
int main() {
    xin::ready=true;xin::profDirty=false;xin::set=(XrActionSet)(uintptr_t)4;
    xin::handPath[0]=1;xin::handPath[1]=2;for(int a=0;a<xin::A_N;a++)xin::act[a]=(XrAction)(uintptr_t)(100+a);
    xin::sSync=sync;xin::sBool=booleanState;xin::sFloat=scalar;xin::sVec2=vec;xin::sPose=pose;xin::sHapOn=apply;xin::sHapOff=stop;
    reset();u64 start=clockMs;
    // Right-hand write appears after the host takes its frame timestamp.
    pulse(1,1.f,90,start+16);run(start);CHECK(events.empty());
    run(start+16);applied(1,1.f,90);run(start+17);CHECK(events.empty());
    for(unsigned age:{0u,16u,32u,47u,55u,63u,64u,65u,78u,120u}){
        reset();start=clockMs;pulse(1,.9f,54,start,false,true);
        CHECK((S->pulseClock[1].sequence&0x40000001)==0x40000000);
        run(start+age);
        if(age<=64){
            applied(1,.9f,age<=30?54-age:24);
            run(start+age+1);CHECK(events.empty());
        }else CHECK(events.empty());
    }
    reset();start=clockMs;pulse(1,.9f,54,start,false,true);
    run(start+10,false);run(start+16);CHECK(events.empty());
    reset();start=clockMs;pulse(1,.9f,54,start,false,true);
    pulse(1,.6f,45,start+1);CHECK(!(S->pulseClock[1].sequence&0x40000000));
    run(start+44);applied(1,.6f,2);
    for(int tag:{0,1})for(u32 age:{0,19,21,25,34,35,80}){
        reset();start=clockMs;pulse(1,.08f,21,start,tag!=0);
        run(start+age);if(age<21)applied(1,.08f,21-age);
        else if(tag && age<=34){applied(1,.08f,8);run(start+age+1);CHECK(events.empty());}
        else CHECK(events.empty());
    }
    // A legacy consumer still sees ordinary durations and sequence parity.
    // A subsequent ordinary game haptic clears the tag even on the same hand.
    reset();start=clockMs;pulse(1,.08f,21,start,true);
    CHECK(!(S->pulseClock[1].sequence&1) && S->pulseClock[1].sequence<0 && S->hapPulseMs[1]==21);
    pulse(1,.08f,21,start+1);CHECK(S->pulseClock[1].sequence>=0);
    run(start+23);CHECK(events.empty());
    reset();start=clockMs;
    // A grab still reaches the host if the game abandoned XInput in the menu.
    S->hapLevel[1]=1.f;pulse(1,1.f,120);run(start);applied(1,1.f,120);
    run(start+120);stopped(1);run(start+1500);CHECK(events.empty());
    S->padPollMs=start+1510;S->hapLevel[1]=.4f;run(start+1510);applied(1,.4f,40);
    run(start+1520,false);run(start+1530);stopped(1);run(start+1540);CHECK(events.empty());
    S->padPollMs=start+1550;run(start+1550);applied(1,.4f,40);
    reset();start=clockMs;
    S->hapLevel[0]=.4f;run(start+10);applied(0,.4f,40);run(start+20);applied(0,.4f,40);
    S->hapLevel[0]=0;pulse(0,.8f,120,start+30);run(start+30);applied(0,.8f,120);
    run(start+40);CHECK(events.empty());run(start+149);CHECK(events.empty());
    run(start+150);stopped(0);run(start+160);CHECK(events.empty());

    reset();start=clockMs;pulse(0,.7f,100);run(start);applied(0,.7f,100);
    S->hapLevel[0]=.2f;run(start+10);CHECK(events.empty());
    S->hapLevel[0]=.9f;run(start+20);applied(0,.9f,40);
    S->hapLevel[0]=0;run(start+30);applied(0,.7f,70);
    // Existing held/grab mixer floor remains in control when its level outlives the host pulse.
    S->hapLevel[0]=.7f;run(start+100);applied(0,.7f,40);S->hapLevel[0]=0;run(start+110);stopped(0);
    pulse(0,.01f,10,start+120);run(start+120);applied(0,.01f,10);run(start+130);stopped(0);

    // New pulse replaces prior pulse, and both hands retain independent deadlines.
    reset();start=clockMs;pulse(0,.8f,300);pulse(1,.3f,60);run(start);applied(0,.8f,300);applied(1,.3f,60);
    pulse(0,.4f,50,start+10);run(start+10);applied(0,.4f,50);CHECK(events.size()==1);
    run(start+60);stopped(0);stopped(1);run(start+500);CHECK(events.empty());

    // Focus loss and even a pulse queued AFTER the last unfocused frame cannot replay.
    reset();start=clockMs;pulse(0,.8f,200);run(start);applied(0,.8f,200);
    run(start+10,false);CHECK(events.empty()&&!S->inActive);pulse(0,.9f,300);run(start+20,false);CHECK(events.empty());
    pulse(1,.5f,200,start+30);run(start+30);stopped(0);CHECK(events.size()==1);
    pulse(1,.6f,40,start+40);run(start+40);applied(1,.6f,40);run(start+80);stopped(1);
    // A host event can neutralize without an intervening unfocused input frame.
    pulse(0,.8f,200,start+90);run(start+90);xin::neutral();pulse(1,.7f,100,start+100);run(start+100);stopped(0);CHECK(events.size()==1);

    reset();start=clockMs;pulse(0,.8f,120);run(start);syncResult=XR_ERROR_RUNTIME_FAILURE;run(start+10);CHECK(events.empty());
    pulse(1,.7f,200);syncResult=XR_SUCCESS;run(start+20);stopped(0);CHECK(events.size()==1);
    syncResult=XR_SESSION_NOT_FOCUSED;run(start+30);pulse(1,.7f,200);syncResult=XR_SUCCESS;run(start+40);CHECK(events.empty());

    // Failed apply retries only within the original deadline, never fabricates successful output.
    reset();start=clockMs;applyResult=XR_ERROR_RUNTIME_FAILURE;pulse(0,.8f,100);run(start);applied(0,.8f,100);CHECK(!xin::hapOn[0]);
    applyResult=XR_SUCCESS;run(start+10);applied(0,.8f,90);CHECK(xin::hapOn[0]);
    stopResult=XR_ERROR_RUNTIME_FAILURE;run(start+100);stopped(0);CHECK(xin::hapOn[0]);
    stopResult=XR_SUCCESS;run(start+110);stopped(0);CHECK(!xin::hapOn[0]);
    // A runtime focus rejection between sync and apply must discard the pending pulse.
    applyResult=XR_SESSION_NOT_FOCUSED;pulse(0,.8f,100,start+120);run(start+120);applied(0,.8f,100);CHECK(!xin::hapOn[0]);
    applyResult=XR_SUCCESS;run(start+130);CHECK(events.empty());

    reset();start=clockMs;pulse(0,.8f,100);run(start);run(start-1);stopped(0);run(start+10);CHECK(events.empty());
    reset();start=clockMs;
    pulse(1,1.f,140,start);run(start+60);applied(1,1.f,80);
    run(start+75);CHECK(events.empty());run(start+140);stopped(1);
    pulse(1,1.f,140,start+200);run(start+420);CHECK(events.empty()); // expired in transit
    reset();start=clockMs;
    for(unsigned k=0;k<4;++k){
        const u64 at=start+300*k;pulse(1,1.f,280,at);run(at);applied(1,1.f,280);
        run(at+14);CHECK(events.empty());run(at+280);stopped(1);
    }
    std::printf("xrinput haptics actual header: %u frames PASS (durations, mixer amplitude, per-hand replacement, focus/queue, errors, clock rollback)\n",frames);
}

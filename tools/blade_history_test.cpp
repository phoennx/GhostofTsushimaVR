#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include "gotvr_shared.h"

static_assert(GV_VERSION==56 && offsetof(GvShared,bladeHistory)==10096);
static_assert(sizeof(GvBladeSample)==120 && sizeof(GvBladePath)==7688 && sizeof(GvShared)==17784);
static_assert(offsetof(GvBladeSample,origin)==92 && offsetof(GvBladeSample,squeeze)==108);
static_assert(GV_BLADE_HISTORY==64);
static GvShared s{};
static auto& ring=s.bladeHistory;
static const auto& newest(){return ring.poses[(ring.sequence-1u)%GV_BLADE_HISTORY];}
static void publish(bool tracked=true,int epoch=0,int center=0){
    gvWriteBegin(&s.poseSeq);
    gvPublishBladeSample(s,tracked,uint32_t(s.renderEpoch)+epoch,uint32_t(s.theaterRecenter)+center);
    gvWriteEnd(&s.poseSeq);
}
static void advance(int64_t dt=10000000){s.displayTime+=dt;s.inTime=s.displayTime;}
static void start(){
    s={};s.hostRecenterSeq=8;s.renderEpoch=4;s.theaterRecenter=2;
    s.inActive=s.poseValid=1;
    s.head.q[3]=1;s.head.p[1]=1.6f;
    for(int i=0;i<2;i++){
        auto& h=s.hand[i];h.poseValid=21;h.squeeze=i?.7f:.8f;
        h.trigger=i?.2f:.6f;h.grip.q[3]=1;h.grip.p[0]=i?.35f:-.35f;
        h.grip.p[1]=1.25f;h.grip.p[2]=-.4f;
    }
    advance();publish();assert(ring.sequence==1 && ring.count==1);
}
static void resetCases(){
    start();const auto a=newest();
    assert(a.flags==(GV_BLADE_VALID|GV_BLADE_LEFT|GV_BLADE_RIGHT));
    assert(a.trigger==.2f && a.squeeze[1]==.7f && a.squeeze[0]==.8f);
    assert(a.origin==8 && a.epoch==4 && a.center==2 && a.time==s.inTime);
    assert(a.head.p[1]==1.6f && a.grip[0].p[0]==-.35f && a.grip[1].p[0]==.35f);
    // A second publication for the same prediction must not replay buttons.
    s.hand[1].buttons=GV_BTN_PRIMARY;publish();assert(ring.sequence==1 && ring.count==1);
    s.hand[1].grip.p[0]+=.02f;publish();assert(!ring.count && ring.sequence==1);
    advance();publish();assert(ring.sequence==2 && ring.count==1);
    advance(-1);publish();assert(!ring.count && ring.sequence==2);
    advance();publish();advance(60000000);publish();assert(ring.count==2);
    advance(60000001);publish();assert(ring.count==1);
    advance();publish();s.hostRecenterSeq++;advance();publish();assert(ring.count==1 && newest().origin==9);
    advance();publish();s.renderEpoch++;advance();publish();assert(ring.count==1 && newest().epoch==5);
    advance();publish();s.theaterRecenter++;advance();publish();assert(ring.count==1 && newest().center==3);
    advance();publish();s.hand[0].poseValid=0;advance();publish();
    assert(ring.count==1 && newest().flags==(GV_BLADE_VALID|GV_BLADE_RIGHT));
    assert(newest().squeeze[0]==0 && newest().grip[0].q[3]==0);
    advance();publish();s.hand[0].poseValid=21;advance();publish();
    assert(ring.count==1 && (newest().flags&GV_BLADE_LEFT));
    start();advance();publish(false);assert(!ring.count);
    start();advance();publish(true,-1,0);assert(!ring.count);
    start();advance();publish(true,0,-1);assert(!ring.count);
    const auto reject=[](auto setup){start();advance();setup();publish();assert(!ring.count && ring.sequence==1);};
    reject([]{s.poseValid=0;});
    reject([]{s.inActive=0;});
    reject([]{s.inTime=0;});
    reject([]{s.displayTime+=1;});
    reject([]{s.hand[1].poseValid=27;}); // tracked aim, inferred grip
    reject([]{s.hand[1].poseValid=5;});  // inactive squeeze
    reject([]{s.hand[1].poseValid=22;}); // aim only
    reject([]{s.hand[1].grip.p[0]=NAN;});
    reject([]{s.hand[1].grip.p[2]=3.f;});
    reject([]{s.hand[1].grip.q[3]=0;});
    reject([]{s.head.p[0]=INFINITY;});
    reject([]{s.head.q[2]=NAN;});
    reject([]{s.hand[1].squeeze=NAN;});
    reject([]{s.hand[1].trigger=1.5f;});
    start();gvWriteBegin(&s.poseSeq);assert(!gvRead(&s.poseSeq,[]{assert(false);}));
    gvWriteEnd(&s.poseSeq);
}
static void historyAt(int hz){
    start();const int64_t dt=1000000000LL/hz;
    ring.count=0;ring.sequence=0xfffffffeu;
    const auto base=s.inTime;
    for(unsigned idx=1;idx<=129;idx++){
        advance(dt);s.hand[1].grip.p[0]=float(idx)*.003f;publish();publish();
        GvBladePath cached{};
        assert(gvRead(&s.poseSeq,[&]{cached=ring;}));
        assert(cached.sequence==0xfffffffeu+idx && cached.count==(idx<64?idx:64u));
        for(unsigned n=0;n<cached.count;n++){
            auto& x=cached.poses[(cached.sequence-1u-n)%GV_BLADE_HISTORY];
            assert(x.time==base+(idx-n)*dt && x.grip[1].p[0]==float(idx-n)*.003f);
        }
    }
    assert(newest().time-ring.poses[(ring.sequence-ring.count)%GV_BLADE_HISTORY].time>=175600000);
}
int main(){
    resetCases();
    constexpr int hz[]={20,24,30,36,40,45,48,50,60,72,75,80,90,100,110,120,144,165,180,240};
    for(int x:hz)historyAt(x);
    puts("blade history PASS, v56 ABI, 20 rates, duplicate predictions, wrap, origin, discontinuity, tracking loss");
}

#include "../mod/src/afw_pacing.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>

using namespace afw_pacing;

static constexpr Context run{3,7,2,false};
static constexpr double limit=45000000.;

static void steady(int hz,int delay,bool still) {
    afw_ticket_pair::History history;
    Lead clock;
    Delivery delivery;
    GvPose eye[2]{};
    float fov[2][4]{};
    double lead=0,error=0,peak=0,oldLead=0;
    int oldMatches=0;
    const int64_t p=1000000000ll/hz;
    const double want=std::fmin(limit,double(delay*p));
    for(unsigned i=1;i<=600;++i){
        int64_t now=1000000000ll+i*p;
        for(int e=0;e<2;++e)eye[e].p[0]=(still?0.f:i*.001f)+(e?.031f:-.031f);
        history.publish(i,run.origin,eye,fov,{now,now+int64_t(lead),run.generation,run.epoch});
        if(i<=unsigned(delay))continue;
        const unsigned ticket=i-delay,phase=(ticket-1u)&1u;
        const int a=1-int(phase); // Swapped eyes. The second render shares a tag.
        auto raw=history.pairs[ticket&127].current.eye[a];
        auto rebased=raw;
        if(!still)rebased.p[1]+=.015f;
        // Negative control. A stationary left pose matches the newest entry
        // irrespective of age, and a rebased moving one matches no issued pose.
        if(!a)for(unsigned k=0;k<=unsigned(delay);++k) {
            const auto& candidate=history.pairs[(i-k)&127].current;
            if(std::memcmp(&candidate.eye[0],&rebased,sizeof raw))continue;
            ++oldMatches;oldLead+=.1*(double(k)*p-oldLead);break;
        }
        const auto* stamp=history.timing(ticket,run.origin,a,raw);
        assert(stamp && stamp->display==now-delay*p);
        const double prev=lead;
        assert(clock.update(run,ticket,i,stamp,now,p,limit,lead,error));
        peak=std::fmax(peak,std::abs(lead-prev));
        assert(lead>=0 && lead<=limit && peak<=.125*p+.01);
        delivery.note(run,ticket,ticket-phase,afw_frame::metadata(true,int(phase),true),9,false);
        if(i>300)assert(std::abs(lead-want)<20);
    }
    assert(oldLead==0 && (still ? oldMatches>0 : oldMatches==0));
    assert(!delivery.renderGaps && !delivery.repeats && delivery.fresh==clock.measured);
    assert(!clock.same && !clock.discontinuous && !clock.unmatched);
    if(delay==3 && !still)std::printf("%d Hz, 3 ticks: %.3f ms from %llu images, old left-pose matches %d, peak step %.3f ms\n",
        hz,lead/1e6,(unsigned long long)clock.measured,oldMatches,peak/1e6);
}

static void timing() {
    afw_ticket_pair::History history;
    GvPose eye[2]{};
    float fov[2][4]{};
    constexpr int64_t t=2000000000ll,p=11111111;
    const afw_ticket_pair::Time first{t,t+p,run.generation,run.epoch};
    auto newer=first;newer.target+=200000;
    history.publish(77,run.origin,eye,fov,first);
    const auto early=eye[1];
    eye[1].p[2]+=.05f;
    history.publish(77,run.origin,eye,fov,newer);
    assert(history.timing(77,run.origin,1,early)->target==first.target);
    assert(history.timing(77,run.origin,1,eye[1])->target==newer.target);
    assert(!history.timing(77,run.origin,0,eye[0])); // identical raw pose, ambiguous time
    assert(!history.timing(77,run.origin+1,1,eye[1]));
    assert(!history.timing(77,run.origin,2,eye[1]));
    history.publish(205,run.origin,eye,fov,newer);
    assert(!history.timing(77,run.origin,1,early));
    assert(!history.timing(0,run.origin,1,early));
    Lead c;
    double lead=2*p,error=0;
    assert(c.update(run,77,79,&first,t+2*p,p,limit,lead,error) && lead==2*p && error==p);
    assert(!c.update(run,77,80,&first,t+3*p,p,limit,lead,error));
    assert(!c.update(run,78,80,&first,t+8*p,p,limit,lead,error)); // stalled EndFrame
    assert(!c.update(run,79,81,&first,t-p,p,limit,lead,error));
    assert(!c.update(run,80,82,&first,t+2*p,0,limit,lead,error));
    assert(!c.update(run,81,80,&first,t+2*p,p,limit,lead,error)); // future
    assert(!c.update(run,82,84,nullptr,t+2*p,p,limit,lead,error));
    auto changed=first;++changed.generation;
    assert(!c.update(run,83,85,&changed,t+2*p,p,limit,lead,error));
    changed=first;++changed.epoch;
    assert(!c.update(run,84,86,&changed,t+2*p,p,limit,lead,error));
    assert(lead==2*p && c.measured==1 && c.same==1 && c.unmatched==3 && c.discontinuous==4);
    assert(!c.update(run,76,78,&first,t+2*p,p,limit,lead,error));
    c={};
    assert(c.update(run,UINT32_MAX,1,&first,t+2*p,p,limit,lead,error));
    c.resetWindow();
    assert(!c.measured && !c.absErrorNs && !c.update(run,UINT32_MAX,1,&first,t+2*p,p,limit,lead,error));
}
static void changes(int hz){
    const int64_t p=1000000000ll/hz;
    Lead c;
    double lead=2*p,error=0,peakNoise=0;
    uint32_t last=0;
    for(unsigned i=5;i<480;++i){
        const unsigned age=i<120 ? 3u : i<360 ? 2u+(i/4u)%2u : 2u;
        const auto ticket=i-age;
        if(ticket==last)continue;
        last=ticket;
        const auto now=i*p;
        const afw_ticket_pair::Time t{now-age*p,now-age*p+int64_t(lead),run.generation,run.epoch};
        const double before=lead;
        assert(c.update(run,ticket,i,&t,now,p,limit,lead,error));
        if(i==25)assert(std::abs(lead-3*p)<.025*p);
        if(i>=220 && i<360)peakNoise=std::fmax(peakNoise,std::abs(lead-before));
        if(i==440)assert(std::abs(lead-2*p)<.01*p);
    }
    assert(peakNoise<p*.025);
}
static void refreshAndStall() {
    // Include doubled reported periods and real refresh changes. The first
    // frames after an interruption may still carry pre-interruption tickets.
    afw_ticket_pair::History history;
    Lead clock;
    Context c=run;
    GvPose eye[2]{};
    float fov[2][4]{};
    double lead=0,err=0;
    int64_t display=20000000000000ll;
    unsigned frame=0,holds=0;
    for(int hz:{90,45,120,72,144,36,80,90}) {
        const auto period=1000000000ll/hz;
        for(int i=0;i<160;++i){
            ++frame;
            display+=period+(i==60?7*period:0);
            if(i==96){++c.origin;++c.epoch;}
            if(i==116)++c.generation;
            if(i==136)c.fixedEye=!c.fixedEye;
            history.publish(frame,c.origin,eye,fov,{display,display+int64_t(lead),c.generation,c.epoch});
            if(frame<=3)continue;
            const auto* stamp=history.timing(frame-3,c.origin,0,eye[0]);
            const double old=lead;
            const bool updated=clock.update(c,frame-3,frame,stamp,display,period,limit,lead,err);
            if((i>=60&&i<63)||(i>=96&&i<99)||(i>=116&&i<119)){
                assert(!updated && old==lead);
                ++holds;
            }
            assert(std::abs(lead-old)<=.125*period+.01 && lead>=0 && lead<=limit);
        }
        assert(std::abs(lead-std::fmin(limit,3.*period))<100);
    }
    assert(holds==72);
}
static void hands(){
    // ceil(2274/16) * ceil(2432/16) samples per warp. A fractional
    // edge block counts once too. Use the actual observed denominator.
    const uint64_t sampled=((2274+15)/16)*((2432+15)/16)*902ull;
    assert(sampled==19605872);
    const afw_pacing::HandSamples h(32,2156646,1952408,sampled);
    assert(h.supported()==1952440 && h.unseen==204238);
    assert(h.supported()+h.unseen==32+2156646);
    assert(std::abs(h.percent(h.supported())-9.96)<.01 && std::abs(h.percent(h.unseen)-1.04)<.01);
    const afw_pacing::HandSamples none(0,0,0,0),hidden(2,3,0,6),shared(0,3,3,5),invalid(1,2,20,6);
    assert(none.percent(0)==0 && !none.unseen && !none.supported());
    assert(hidden.percent(hidden.unseen)==50. && hidden.supported()==2);
    assert(shared.percent(shared.supported())==60. && shared.unseen==0);
    assert(!invalid.unseen && invalid.matchedOwn==2 && invalid.supported()==3);
}
static void delivery() {
    Delivery d;
    const uint32_t first=afw_frame::metadata(true,0,true),second=afw_frame::metadata(true,1,true);
    d.note(run,5,10,first,2,false);
    d.note(run,5,10,first,2,true);
    d.note(run,5,10,first,2,false);
    d.note(run,6,10,second,2,false);
    d.note(run,8,12,second,2,false);
    assert(d.fresh==3 && d.repeats==2 && d.rebuilt==1 && d.renderGaps==1);
    d.resetWindow();
    d.note(run,8,12,second,2,true);
    d.note(run,9,28,first,3,false); // cut
    d.note(run,10,33,0,3,false); // unverified
    d.note(run,11,48,second,3,false);
    d.interrupt();
    d.note(run,12,55,first,3,false);
    auto other=run;++other.epoch;
    d.note(other,12,57,first,3,false);
    ++other.origin;d.note(other,12,60,first,3,false);
    ++other.generation;d.note(other,12,63,first,3,false);
    assert(d.fresh==7 && d.repeats==1 && !d.rebuilt && !d.renderGaps);
}
static void futurePick() {
    for(int hz:{36,45,60,72,75,80,90,100,120,144,165,180,240}){
        const int64_t period=1000000000LL/hz,now=1000000000LL;
        for(uint32_t age:{1u,2u,3u,4u}){
            afw_ticket_pair::History h{};
            GvPose eye[2]{};float fov[2][4]{};
            const uint32_t due=321,current=due+age;
            const auto check=[&](Context c,int64_t time){
                return futureWait(h,c,due,current,time,period);
            };
            assert(!check(run,now));
            const afw_ticket_pair::Time t{now-age*period,now+3*period/4,run.generation,run.epoch};
            h.publish(due,run.origin,eye,fov,t);
            assert(check(run,now));
            assert(!check(run,now+period/4)); // only half a refresh ahead
            assert(!check(run,now+period));
            assert(!check(run,now-period));
            assert(!futureWait(h,run,due,due,now,period));
            assert(!futureWait(h,run,due,due+5,now,period));
            assert(!futureWait(h,run,0,current,now,period));
            assert(!futureWait(h,run,due,current,now,0));
            auto c=run;++c.generation;assert(!check(c,now));
            c=run;++c.origin;assert(!check(c,now));
            c=run;++c.epoch;assert(!check(c,now));
            c=run;c.fixedEye=true;assert(!check(c,now));
            h.publish(due,run.origin,eye,fov,t); // ambiguous Turbo refresh
            assert(!check(run,now));
            h.publish(due+128,run.origin,eye,fov,t);
            assert(!check(run,now));
        }
    }
    std::puts("PASS AFW optional wait deadlines, future-ticket drift, wrap and resets at 13 rates");
}
static void submits(){
    for(int hz:{36,45,60,72,75,80,90,100,120,144,165,180,240}){
        SubmitWindow w{};
        const int64_t t=1000000000ll/hz;
        const uint64_t half=(t+1999)/2000,whole=(t+999)/1000;
        assert(!w.late(half-1,t) && w.late(half,t));
        assert(!w.late(50000,0) && !w.late(50000,100000001));
        w.note(0,0,0,100000,true,false,11,1,true);
        w.note(t,10000,100,half-1,false,false,0,0,false);
        w.note(t,0,200,half,true,false,11,11,true);
        w.note(t,0,50,whole,false,true,10,11,true);
        w.note(t,10000,30,45000,false,false,UINT64_MAX,11,false);
        assert(w.samples==4 && w.turbo==1 && w.peakBeginUs==200 && w.beginUs==380);
        assert(w.slow==3 && w.over==2 && w.slowCached==1 && w.advanced==2);
        assert(w.observed==2 && w.ready==1 && w.tinyWait==1);
        assert(w.shortHitches==2 && w.shortUs==half+whole && w.slowUs==w.shortUs+45000);
        w={};assert(!w.samples && !w.ready && !w.over);
    }
}
int main(){
    submits();futurePick();
    for(int hz:{36,45,60,72,80,90,100,120,144,165})for(int delay:{1,2,3,4})for(bool still:{false,true})
        steady(hz,delay,still);
    for(int hz:{72,80,90,120,144})changes(hz);
    timing();refreshAndStall();delivery();hands();
    std::puts("PASS AFW ticket timestamps, alternating eyes, repeat accounting, duplicated locates, stalls and resets");
}

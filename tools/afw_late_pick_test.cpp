#include "../mod/src/afw_late_pick.h"
#include <cassert>
#include <initializer_list>
#include <cstdio>
using namespace afw_late_pick;
int main() {
    Context c{1,2,3,false};
    Context changes[]={{4,2,3,false},{1,5,3,false},{1,2,6,false},{1,2,3,true}};
    History h;
    assert(!h.due(c,12,1000));
    for(unsigned a=0;a<7;++a) {
        h.note(c,10,10+a,1000);
        assert(!h.due(c,10+a,1100));
        assert(h.due(c,11+a,14000)==(a && a<=4?11:0));
        assert(!h.due(c,11+a,51000));
        for(auto bad:changes) assert(!h.due(bad,11+a,12000));
    }
    h.note(c,10,12,1000,30);
    assert(h.leftWorld(c,31,31,true,false) && h.leftWorld(c,31,31,false,true));
    assert(!h.leftWorld(c,31,31,false,false)); // another spatial image
    assert(!h.leftWorld(c,30,31,true,false) && !h.leftWorld(c,29,31,true,false));
    assert(!h.leftWorld(c,31,30,true,false) && !h.leftWorld(c,31,UINT64_MAX,true,false));
    for(auto bad:changes)assert(!h.leftWorld(bad,31,31,false,true));
    auto flat=c;flat.origin=UINT32_MAX;
    assert(h.leftWorld(flat,31,31,true,true)); // invalid tracking, no ticket or LOCAL pose
    ++flat.epoch;assert(!h.leftWorld(flat,31,31,true,true));
    h.note(c,UINT32_MAX-1,0,1000);
    assert(h.due(c,1,19000)==UINT32_MAX);
    h.note(c,UINT32_MAX,1,1000);
    assert(!h.due(c,2,19000)); // 0 is reserved
    assert(!budget(0,11111111,8000) && !budget(3000,0,8000));
    assert(!budget(3000,11111111,200) && budget(3000,11111111,1600)==800);
    assert(budget(3000,13888889,10000)==3000 && budget(3000,11111111,10000)==3000);
    assert(budget(3000,8333333,10000)==2250 && budget(3000,6944444,10000)==1875);
    for(unsigned hz : {40u,48u,60u,72u,80u,90u,96u,100u,120u,144u,165u,180u,240u}) {
        TimerWake wake;
        const int64_t period=1000000000LL/hz;
        const uint32_t cap=budget(3000,period,10000);
        assert(!wake.reserve(c,period,cap));
        for(int i=0;i<64;++i)wake.note(1000,1020);
        assert(!wake.reserve(c,period,cap));
        for(int i=0;i<64;++i)wake.note(1000,1350);
        for(unsigned i=0;i<=cap;++i) {
            const uint32_t advance=wake.reserve(c,period,i);
            assert(advance<=450 && advance<=i/4);
            assert(i<1200 ? !advance : advance>0);
            assert(alarmDelay(i,advance,true)==i-advance);
            const auto poll=alarmDelay(i,advance,false);
            assert(poll<=250 && (poll==250 || poll+advance==i));
            assert(!alarmDelay(advance,advance,true) && !alarmDelay(advance,advance,false));
            if(advance)assert(!alarmDelay(advance-1,advance,true));
        }
        const auto measured=wake.meanUs;
        wake.note(1000,999);wake.note(1000,3001);
        assert(measured==wake.meanUs);
        for(auto bad:changes){
            auto copy=wake;
            assert(!copy.reserve(bad,period,cap) && !copy.meanUs);
        }
        assert(!wake.reserve(c,period+1,cap) && !wake.meanUs);
    }
    // The reserve is stable for the whole wait. A final scan sees a valid
    // arrival even when the timer fired early or no fence was published.
    for(bool pending : {false,true})for(unsigned reserve : {0u,85u,450u}) {
        unsigned remaining=2810;
        while(auto step=alarmDelay(remaining,reserve,pending)) {
            assert(step<=remaining && (pending || step<=250));
            remaining-=step;
        }
        assert(remaining==reserve);
    }
    Scan s;
    for(auto bad:changes) s.consider(c,bad,5,5,3,4,true);
    s.consider(c,c,5,4,4,4,true); s.consider(c,c,5,5,4,4,false);
    s.consider(c,c,5,5,4,UINT64_MAX,true);
    assert(!s.ready && !s.pending);
    for(unsigned f: {9u,7u,8u}) s.consider(c,c,5,f,f,4,true);
    assert(!s.ready && s.pending==7);
    s.consider(c,c,5,5,4,4,true);
    assert(s.ready);
    puts("AFW due age, reset, rollover, invalid frames, earliest fence and 72/90/120/144 Hz limits passed");
}

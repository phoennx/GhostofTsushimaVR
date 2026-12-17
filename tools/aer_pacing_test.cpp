#include "../mod/src/aer_pacing.h"
#include <cassert>
#include <cstdio>

int main() {
    using namespace aer_pacing;
    Work work;
    assert(work.meanMs() == 0);
    for (int i=0; i<36; ++i) work.add(i%2 ? 19000 : 18000);
    assert(work.pairs == 36 && work.meanMs() == 18.5);

    // Reported host counts and source work, with the old controller's
    // proposed two-pair backoff under repeated host misses.
    State s;
    int cap=36;
    for(int i=0; i<12; ++i) {
        const int next=recover(s,cap,std::max(36,cap-2),90,90,44.5,cap,1.93*cap,15.1);
        assert(next>=cap && next<=cap+2);
        if(i==0) assert(next==36);
        cap=next;
    }
    assert(cap==45);
    s={}; cap=36;
    for(double host : {80.,76.,86.,86.,83.,87.,82.,79.})
        cap=recover(s,cap,std::max(36,cap-2),90,90,host,cap,1.88*cap,19.71);
    assert(cap==45);
    for(double rate : {72.,80.,89.9,90.,100.,120.,144.}) {
        s={};cap=34;
        for(int i=0;i<30;++i)
            cap=recover(s,cap,cap-2,150,rate,rate*0.5,cap,1.9*cap,1700/rate);
        assert(cap==int(rate*0.5+0.5));
    }

    // Downshift through the target on real pressure, stale/corrupt data,
    // poor image delivery or production below the active limit.
    for(int n=0;n<8;++n) {
        s={};
        const int next=recover(s,45,43,90,n==1?0:90,n==2?30:45,n==3?35:45,
                                  n==4?65:88,n==5?0:n==6?28:n==7?-1:21.5);
        assert(next==43);
    }
    s={};
    assert(recover(s,36,36,90,90,45,36,70,15)==36);
    assert(recover(s,36,36,90,90,35,36,70,15)==36);
    assert(recover(s,36,36,90,90,45,36,70,15)==36);
    assert(recover(s,36,36,90,90,45,36,70,15)==38);
    assert(recover(s,42,40,90,90,45,42,80,20.6)==42);
    assert(recover(s,46,43,90,90,45,46,82,18)==45);
    assert(recover(s,55,53,90,90,80,55,106,15)==53);
    assert(recover(s,55,57,90,90,90,55,106,15)==57);
    assert(recover(s,45,47,90,90,90,45,87,15)==47);
    assert(recover(s,36,35,40,90,45,36,70,15)==35);
    assert(recover(s,0,0,0,90,45,36,70,15)==0);
    std::puts("PASS AER cap recovery, host pressure, measured pair work, manual limits and refresh rates");
}

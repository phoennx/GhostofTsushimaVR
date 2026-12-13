#include "../mod/src/xr_cadence.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace xr_cadence;
int main(){
 for(unsigned hz:{60,72,80,90,120,144,165}){
    History h;
    const unsigned period=1000000/hz;
    Frame f{};f.period=period;
    auto add=[&](unsigned multiplier,bool changePeriod=true){
        f.period=period*(changePeriod?multiplier:1);
        f.when+=multiplier*period;f.publications++;
        return h.add(f);
    };
    for(int i=0;i<200;++i)assert(!add(1));
    for(int i=0;i<64;++i)assert(!add(2));
    assert(add(2));Record result;h.capture(result);
    assert(result.count==150 && result.reduced && result.base==period);
    assert(result.event==result.frames[119].when);
    for(unsigned i=1;i<150;++i)assert(result.frames[i].publications==result.frames[i-1].publications+1);
    for(unsigned i=0;i<hz*6;++i)assert(!add(2));
    for(int i=0;i<64;++i)assert(!add(1));
    assert(add(1));h.capture(result);
    assert(!result.reduced&&result.serial==2);
    for(int i=0;i<120;++i)assert(!add(i%2?1:2,false));
    assert(!h.add(f,false)&&!h.reduced&&!h.count&&!h.base);
    // A changed refresh rate after a pause establishes its own period.
    assert(!add(2) && h.base==2*period);
    f.when+=1100000;
    assert(!add(1) && h.base==period);
    for(unsigned i=0;i<20;++i){
        for(unsigned j=0;j<hz*11;++j)add(i%2?1:2,false);
    }
    assert(h.dumps==12);
 }
 puts("PASS: XR cadence 60-165 Hz, both reported periods, 35/45, 30-frame tail, wrap, pause, rate cap");
}

#include "../mod/src/afw_latency.h"
#include <cassert>
#include <cstdio>

int main() {
    afw_latency::Trace trace;
    afw_latency::Window report;
    assert(!trace.take(report));
    trace.observe(1,3,0,900,901);
    trace.tick(71,1,1000,5000);
    trace.submitted(71,5500,6000,1,0,100000);
    trace.observe(1,3,1,11000,11001);
    assert(trace.current.images==1 && trace.current.completed==1);
    assert(trace.current.tickUs==4000 && trace.current.queueUs==500 && trace.current.submitUs==500);
    assert(!trace.current.late && !trace.current.uncertain);
    trace.tick(72,1,11000,15000);
    trace.submitted(72,16000,17000,2,1,100000);
    trace.observe(1,3,1,35000,35001);
    trace.tick(73,1,20000,22000);
    trace.submitted(73,36000,37000,3,1,100000);
    trace.observe(1,3,3,44000,44001);
    assert(trace.current.completed==3 && trace.current.busy==1);
    assert(trace.current.late==1 && trace.current.uncertain==1);
    trace.tick(73+32,1,44000,46000);
    trace.submitted(73,47000,48000,4,3,100000);
    assert(trace.current.missed==1);
    trace.observe(1,3,4,10002000,10002001);
    assert(trace.take(report) && report.images==3 && report.missed==1);
    assert(!trace.take(report));
    for(unsigned n=1;n<=10;++n) {
        trace.tick(n,1,10003000,10004000);
        trace.submitted(n,10005000,10006000,4+n,4,72000);
    }
    assert(trace.current.images==8 && trace.current.missed==2 && trace.current.full==2);
    trace.observe(1,4,10,10007000,10007001);
    assert(!trace.current.completed && !trace.current.images);
    trace.observe(2,4,10,11007000,11007001);
    trace.submitted(2,11008000,11009000,11,10,120000);
    assert(trace.current.missed==1);
    assert(trace.current.keyMiss==1);
    trace.tick(19,2,11010000,11012000);
    trace.submitted(19,11011999,11013000,12,11,0);
    assert(trace.current.clockMiss==1 && trace.current.missed==2);
    // No optional display-rate extension. Eligible timings survive and
    // crossing a nominal deadline does not invent a lateness classification.
    trace.submitted(19,11012500,11013000,13,11,0);
    trace.observe(2,4,11,11113000,11113001);
    trace.observe(2,4,13,11213000,11213001);
    assert(trace.current.images==1 && trace.current.completed==1 && trace.current.noRate==1);
    assert(!trace.current.late && !trace.current.uncertain && trace.current.upperUs==203001);
    assert(trace.current.tickUs==2000 && trace.current.queueUs==500 && trace.current.submitUs==500);
    trace.tick(20,2,11214000,11216000);
    trace.submitted(20,11216500,11217000,14,13,72000);
    trace.observe(2,4,13,11317000,11317001);
    trace.observe(2,4,14,11318000,11318001);
    assert(trace.current.completed==2 && trace.current.late==1 && trace.current.noRate==1);
    assert(trace.current.missed==trace.current.keyMiss+trace.current.clockMiss+trace.current.full);
    std::puts("AFW timing bounds, unmatched ticks, queue limits, epoch and resource reset PASS");
}

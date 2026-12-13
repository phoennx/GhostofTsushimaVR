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
    h.note(c,UINT32_MAX-1,0,1000);
    assert(h.due(c,1,19000)==UINT32_MAX);
    h.note(c,UINT32_MAX,1,1000);
    assert(!h.due(c,2,19000)); // 0 is reserved
    assert(!budget(0,11111111,8000) && !budget(3000,0,8000));
    assert(!budget(3000,11111111,200) && budget(3000,11111111,1600)==800);
    assert(budget(3000,13888889,10000)==3000 && budget(3000,11111111,10000)==3000);
    assert(budget(3000,8333333,10000)==2250 && budget(3000,6944444,10000)==1875);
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

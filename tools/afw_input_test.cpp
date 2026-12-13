#include "../mod/src/afw_input.h"
#include <cassert>
#include <cstdio>

struct Record {
    bool valid=true;
    unsigned epoch=4,imgFlags=GV_SLOT_CUT_VALID,imgFrame=100,localOrigin=3;
    unsigned tex=1,dW=1300,dH=1200,dFrame=100;
    uint64_t fence=40,guideCutSerial=0;
};

int main() {
    using namespace afw_input;
    Record p[2]{};
    auto& a=p[1]; auto& b=p[0];
    a.imgFlags|=GV_SLOT_AFW_SECOND; a.tex=2; a.fence=41;
    assert(source(p,4,false)==1 && age(a,b)==1 && history(a,b,false));
    assert(source(p,4,true)==0 && !history(a,b,true));
    auto reject=[&](Record bad){assert(!history(a,bad,false));};
    auto x=b; x.guideCutSerial++; reject(x);
    x=b; x.imgFlags=0; reject(x);
    x=b; x.epoch--; reject(x);
    x=b; x.localOrigin++; reject(x);
    x=b; x.dFrame--; reject(x);
    x=b; x.tex=a.tex; reject(x);
    x=b; x.imgFrame=x.dFrame=96; reject(x);
    x=b; x.imgFlags=a.imgFlags; reject(x);
    x=b; x.imgFlags|=GV_SLOT_THEATER; reject(x);
    x=b; x.dH=0; reject(x);
    x=b; x.fence=a.fence; reject(x);
    b.valid=false; assert(source(p,4,false)==1 && !history(a,b,false));
    b.valid=true; a.valid=false; assert(source(p,4,false)==0);
    a.valid=true; a.imgFlags=GV_SLOT_FLAT; assert(source(p,4,false)==-1);
    a.imgFlags=GV_SLOT_CUT_VALID; a.imgFrame=a.dFrame=102;
    b.imgFlags|=GV_SLOT_AFW_SECOND; assert(age(a,b)==1 && history(a,b,false));
    a.imgFrame=a.dFrame=0; b.imgFrame=b.dFrame=0xfffffffe;
    assert(age(a,b)==1 && history(a,b,false));
    puts("AFW cut, epoch, origin, phase, wrap, fixed-eye and startup checks passed");
}

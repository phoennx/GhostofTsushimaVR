#include "../mod/src/afw_input.h"
#include <cassert>
#include <cstdio>

struct Record {
    bool valid=true,ancOk=true;
    float ancO[3]={250000,-100000,5000},ancL[9]={100,0,0, 0,0,-100, 0,100,0};
    struct {float p[3]={2.03f,1.6f,-.75f};} raw;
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
    a.imgFlags|=GV_SLOT_AFW_VIEW_GRID;
    assert(!history(a,b,false));
    b.imgFlags|=GV_SLOT_AFW_VIEW_GRID;
    assert(history(a,b,false));
    a.imgFlags^=GV_SLOT_AFW_VIEW_GRID;
    assert(!history(a,b,false));
    b.imgFlags^=GV_SLOT_AFW_VIEW_GRID;
    assert(source(p,4,true)==0 && !history(a,b,true));
    bool jump=true;
    auto turn=a;
    // 180 degrees about a head two metres off the LOCAL origin. A >4 m
    // origin change moves the held eye by only one IPD.
    turn.ancL[0]=-100; turn.ancL[5]=100;
    turn.ancO[0]+=400; turn.ancO[1]+=150;
    assert(history(turn,b,false,&jump) && !jump);
    auto cut=a;
    cut.ancO[0]+=150;
    assert(history(cut,b,false,&jump) && !jump);
    cut.ancO[0]+=.125f;
    assert(!history(cut,b,false,&jump) && jump);
    assert(!history(cut,b,false)); // Late-warp filler uses this path too.
    assert(!history(cut,b,true,&jump) && !jump);
    cut.ancOk=false;
    assert(history(cut,b,false,&jump) && !jump); // preserve untracked fallback
    cut.ancOk=true;
    cut.guideCutSerial++;
    assert(!history(cut,b,false,&jump) && !jump); // serial rejection wins
    cut=a; cut.ancO[2]-=8900;
    assert(!history(cut,b,false,&jump) && jump);
    assert(history(a,b,false,&jump) && !jump); // no post-cut cooldown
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

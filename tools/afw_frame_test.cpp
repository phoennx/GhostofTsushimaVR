#include "../mod/src/afw_frame.h"
#include <cassert>
#include <cstdio>

int main() {
    using namespace afw_frame;
    constexpr uint32_t existing=GV_SLOT_THEATER|GV_SLOT_CROP169|GV_SLOT_FLAT|GV_SLOT_MOVEBIT|
        GV_SLOT_HEROBIT|GV_SLOT_NATIVE|GV_SLOT_PRACTICE_TITLE;
    static_assert(!(existing&(GV_SLOT_CUT_VALID|GV_SLOT_AFW_SECOND)));
    static_assert(!(GV_SLOT_CUT_VALID&GV_SLOT_AFW_SECOND));
    static_assert(GV_VERSION==53u,"review AFW compatibility with any new shared layout");
    Cuts ring;
    uint64_t cut=99;
    assert(!ring.read(0,0,0,cut) && cut==99);
    // A late Present reads the camera's cut, not the counter from the next tick.
    ring.note(30,4,0,0);
    ring.note(31,4,1,1);
    ring.note(32,4,0,1);
    assert(ring.read(30,4,0,cut) && cut==0);
    assert(ring.read(31,4,1,cut) && cut==1);
    assert(!ring.read(31,4,0,cut) && !ring.read(31,5,1,cut));
    ring.note(62,4,0,UINT64_C(0x10100000001));
    assert(!ring.read(30,4,0,cut));
    assert(ring.read(62,4,0,cut) && cut==UINT64_C(0x10100000001));
    gvWriteBegin(&ring.ring[30].seq);
    assert(!ring.read(62,4,0,cut));
    gvWriteEnd(&ring.ring[30].seq);
    for(int phase=0;phase<2;++phase) {
        assert(metadata(false,phase,true)==0);
        assert(actual(40,existing)==40);
        assert((metadata(true,phase,false)&GV_SLOT_CUT_VALID)==0);
        assert((metadata(true,phase,true)&GV_SLOT_CUT_VALID)!=0);
    }
    assert(metadata(true,-1,true)==0 && metadata(true,2,true)==0);
    for(int swap=0;swap<2;swap++) {
        uint32_t last=0;
        for(uint32_t frame=30;frame<=36;frame++) {
            const int phase=frame&1, eye=phase^swap;
            GvSlot slots[2]{};
            auto &s=slots[eye];
            s.flags=metadata(true,phase,true)|GV_SLOT_HEROBIT;
            s.frame=s.dFrame=frame-phase;
            // Native depth/MV/auxiliary layers use the common unmodified pair ID.
            GvSlotX x{};x.mvFrame=s.frame;
            GvLayer layer{};layer.frameA=s.frame;
            assert(s.frame==layer.frameA && s.frame==s.dFrame && s.frame==x.mvFrame);
            uint32_t render=actual(s.frame,s.flags);
            assert(render==frame && (!last || render-last==1));
            last=render;
        }
    }
    assert(actual(UINT32_MAX,metadata(true,1,true))==0);
    puts("AFW cut history, swapped eyes, frame age, rollover and shared tags passed");
}

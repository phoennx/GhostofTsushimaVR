#include "../mod/src/afw_frame.h"
#include <cassert>
#include "../mod/src/afw_source_view.h"
#include "../mod/src/render_policy.h"
#include <cstdio>

int main() {
    using namespace afw_frame;
    constexpr uint32_t existing=GV_SLOT_THEATER|GV_SLOT_CROP169|GV_SLOT_FLAT|GV_SLOT_MOVEBIT|
        GV_SLOT_HEROBIT|GV_SLOT_NATIVE|GV_SLOT_PRACTICE_TITLE;
    static_assert(!(existing&(GV_SLOT_CUT_VALID|GV_SLOT_AFW_SECOND)));
    static_assert(!(GV_SLOT_CUT_VALID&GV_SLOT_AFW_SECOND));
    static_assert(GV_VERSION==56u,"review AFW compatibility with any new shared layout");
    static_assert(offsetof(GvShared,surface)==8672 && sizeof(GvSurface)==208);
    static_assert(offsetof(GvSurface,renderUs)==204 && offsetof(GvShared,combatBloodSeq)==9920 && offsetof(GvShared,bladeHistory)==10096 && sizeof(GvShared)==17784);
    constexpr uint32_t low=existing|GV_SLOT_CUT_VALID|GV_SLOT_AFW_SECOND|GV_SLOT_COVERBIT|
        GV_SLOT_QUIET_LEFT|GV_SLOT_QUIET_RIGHT;
    static_assert(!(low&rowMask));
    for(uint32_t serial:{0u,1u,2u,0xffffffffu}) {
        const auto v=barTag(serial,1624,432);
        const auto bits=barFlags(v,serial,1624);
        assert(barRows(bits|low,1624)==431 && !(bits&low));
        assert(!barFlags(v,serial+1u,1624) && !barFlags(v,serial,1623));
        assert(!barRows(bits,862) && !barRows(low,1624));
        assert(!barTag(serial,1624,0) && !barTag(serial,1624,1));
        assert(!barTag(serial,1624,812) && !barTag(serial,16385,33));
    }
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
    // Camera cuts can occur without an epoch change. Host image leases do
    // not prevent earlier slots from being rebased before GPU completion.
    for(unsigned phase=0;phase<=1;++phase){
        const auto flags=metadata(true,phase,true);
        assert(sameShot(flags,0,true,0));
        assert(sameShot(flags,7,true,7));
        assert(!sameShot(flags,7,true,8));
        assert(!sameShot(flags,12,true,13));
        assert(!sameShot(flags,UINT64_C(0x100000007),true,7));
        assert(!sameShot(flags,7,false,7));
        assert(!sameShot(metadata(true,phase,false),0,true,0));
    }
    // The last slot-43 read is not necessarily the image being published.
    float ndc[2]{};
    for (uint32_t i=128;i<160;++i) {
        float sw=(i&2)?-1.0f:1.0f;
        ring.note(i,7,i&1,i/5);
        ring.raster(i,7,i&1,sw*(i&1?0.0005f:-0.0005f),sw*0.0003f,sw);
    }
    for (uint32_t i=128;i<160;++i) {
        assert(ring.read(i,7,i&1,cut,ndc) && cut==i/5);
        struct Sample { bool guideJitterValid; uint32_t imgFrame, dFrame, dW, dH; float guideJitter[2]; };
        const uint32_t tag=i-(i&1);
        Sample r{false,tag,tag,1520,1624,{}};
        r.guideJitterValid=render_policy::depthJitter(i,i,ndc[0],ndc[1],r.dW,r.dH,r.guideJitter);
        float uv[2]{};
        assert(afw_source_view::phase(r,uv));
        assert(std::fabs(uv[0]-(i&1?0.00025f:-0.00025f))<1e-8f && std::fabs(uv[1]+0.00015f)<1e-8f);
        ++r.dFrame;
        assert(!afw_source_view::phase(r,uv) && !uv[0] && !uv[1]);
        --r.dFrame; r.guideJitter[1]=NAN; assert(!afw_source_view::phase(r,uv));
        r.guideJitter[1]=1.25f; assert(!afw_source_view::phase(r,uv));
    }
    ring.raster(129,7,1,0.001f,0,1);
    assert(ring.read(129,7,1,cut,ndc) && cut==25 && !ndc[0] && !ndc[1]);
    ring.note(161,7,1,29); // dropped raster stamp after wrap
    ring.raster(129,7,1,0.0003f,0,1);
    assert(!ring.read(129,7,1,cut,ndc));
    assert(ring.read(161,7,1,cut,ndc) && cut==29 && !ndc[0] && !ndc[1]);
    assert(actual(UINT32_MAX,metadata(true,1,true))==0);
    // Actual camera intervals survive phase changes, missing raster
    // calibration and the low-word wrap. Old or missing stamps cannot leak.
    assert(!renderStamp(10,0));
    assert(renderStamp(123456789,10000000)==12345678u);
    assert(renderStamp(42949672960ull,10000000)==1u);
    constexpr uint64_t longRun=14000000000000ull;
    assert(renderStamp(longRun,10000000)==uint32_t(longRun/10));
    assert(renderClockUs()!=0);
    assert(elapsedMs(0,7)==0 && elapsedMs(5,0)==0);
    assert(elapsedMs(4000u,UINT32_MAX-5999u)==10);
    assert(elapsedMs(500001u,1u)==500 && elapsedMs(500002u,1u)==1000);
    assert(elapsedMs(4u,9u)==1000 && elapsedMs(4u,4u)==1000);
    uint32_t at=0;
    ring.note(201,9,1,13,18000);
    assert(ring.read(201,9,1,cut,nullptr,nullptr,&at) && at==18000 && cut==13);
    ring.raster(201,9,1,.002f,0.0f,1);
    assert(ring.read(201,9,1,cut,ndc,nullptr,&at) && at==18000 && ndc[0]==.002f);
    assert(!ring.read(201,9,0,cut,nullptr,nullptr,&at) && !at);
    at=33;assert(!ring.read(201,8,1,cut,nullptr,nullptr,&at) && !at);
    ring.note(233,9,1,14);
    at=33;assert(!ring.read(201,9,1,cut,nullptr,nullptr,&at) && !at);
    at=33;assert(ring.read(233,9,1,cut,nullptr,nullptr,&at) && !at);
    puts("AFW cut history, swapped eyes, frame age, rollover and shared tags passed");
}

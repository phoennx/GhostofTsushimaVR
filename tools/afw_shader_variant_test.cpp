#include "afw_shader_variant.h"
#include <cassert>
#include <cstdio>
#include <cmath>
#include <initializer_list>

int main() {
    constexpr uint64_t h=0x8f0760c088a2bb26ull;
    assert(afw_shader::eligible(true,true,h,h));
    assert(!afw_shader::eligible(true,true,h,h^1));
    assert(!afw_shader::eligible(true,false,h,h));
    assert(!afw_shader::eligible(false,true,h,h));
    for(int requested=0;requested<2;++requested)
    for(int sm6OK=0;sm6OK<16;++sm6OK)
    for(int sm5OK=0;sm5OK<16;++sm5OK) {
        bool canUse=requested!=0;
        for(int i=0;i<4;i++) {
            bool attempted=canUse;
            int calls=0;
            const bool ok=afw_shader::create(canUse,[&](bool sm6){
                assert(sm6==(attempted && calls==0)); ++calls;
                return ((sm6?sm6OK:sm5OK)&(1<<i))!=0;
            });
            assert(ok==((sm5OK&(1<<i))!=0 || (attempted&&(sm6OK&(1<<i)))));
            assert(canUse==(attempted && (sm6OK&(1<<i))));
            assert(calls==1+(attempted&&!canUse));
        }
    }
    using afw_shader::Mode;
    for(unsigned mask=0;mask<4;++mask)for(int s=-2;s<=1;++s)
    for(unsigned own=0;own<16;++own)for(int z=-50;z<55;++z){
        float down=z*.01f;
        assert(afw_shader::variant(false,float(mask),float(own),float(s),down)==Mode::General);
        Mode expected=Mode::General;
        if(mask==0 && s==0)expected=Mode::Free;
        if(mask==3 && own==12 && down<.42f && s==0)expected=Mode::Upright;
        if(mask==3 && own==12 && down<.42f && s==-1)expected=Mode::UprightStill;
        assert(afw_shader::variant(true,float(mask),float(own),float(s),down)==expected);
    }
    // The HLSL tests both > and >= at .42. Never fold the boundary.
    const float above=std::nextafter(.42f,1.f),below=std::nextafter(.42f,0.f);
    assert(afw_shader::variant(true,3,12,-1,below)==Mode::UprightStill);
    assert(afw_shader::variant(true,3,12,0,below)==Mode::Upright);
    assert(afw_shader::variant(true,3,12,-1,.42f)==Mode::General);
    assert(afw_shader::variant(true,3,12,0,.42f)==Mode::General);
    assert(afw_shader::variant(true,3,12,-1,above)==Mode::General);
    assert(afw_shader::variant(true,3,12,0,above)==Mode::General);
    assert(afw_shader::variant(true,3,12,-1,NAN)==Mode::General);
    assert(afw_shader::variant(true,3,12,NAN,below)==Mode::General);
    assert(afw_shader::variant(true,3,12,std::nextafter(-1.f,0.f),below)==Mode::General);
    assert(afw_shader::variant(true,3,std::nextafter(12.f,0.f),-1,below)==Mode::General);
    assert(afw_shader::variant(true,std::nextafter(3.f,0.f),12,-1,below)==Mode::General);
    for(int mask=0;mask<4;++mask)for(int state=-2;state<=1;++state)
    for(int owners=0;owners<16;++owners)for(int nativePose=0;nativePose<=1;++nativePose)
    for(int blade=0;blade<=1;++blade)for(int common=0;common<=1;++common){
        const bool expected=common!=0 && mask==3 && owners==12 &&
            (state==0 || state==-1) && nativePose==0 && blade==0;
        assert(afw_shader::noBlade(common!=0,float(mask),float(owners),float(state),
                                  float(nativePose),float(blade))==expected);
    }
    // Verify both admissions and the independent fallback for a
    // missing motion or still shader. Include a change across .42.
    for (int active : {0,1}) for (int common : {0,1})
    for (int mask : {0,1,2,3}) for (int flags=0;flags<16;++flags)
    for (int state : {-2,-1,0,1}) for (int pose : {0,1})
    for (int blade : {0,1}) for (float down : {below,.42f,above,NAN})
    for (int moving : {0,9}) for (int still : {0,10}) {
        Mode mode=afw_shader::variant(active,mask,flags,state,down);
        bool empty=afw_shader::noBlade(active,mask,flags,state,pose,blade);
        int use=afw_shader::uprightNoBlade(common,mode,empty,moving,still);
        int want=0;
        if (active && common && mask==3 && flags==12 && pose==0 && blade==0 && down<.42f)
            want=state==0 ? moving : state==-1 ? still : 0;
        assert(use==want);
    }
    const float tiny=std::nextafter(0.f,1.f);
    for(float value : {tiny, NAN, -1.f, 1.f}){
        assert(!afw_shader::noBlade(true,3,12,0,0,value));
        assert(!afw_shader::noBlade(true,3,12,-1,value,0));
    }
    assert(!afw_shader::noBlade(true,3,12,NAN,0,0));
    assert(!afw_shader::noBlade(true,3,12,tiny,0,0));
    assert(!afw_shader::noBlade(true,3,std::nextafter(12.f,0.f),0,0,0));
    assert(!afw_shader::noBlade(true,std::nextafter(3.f,2.f),12,-1,0,0));
    // A downward specialization must never steal the general or fallback state.
    // Check both optional driver refusals, marker absence, and the exact boundary.
    for (int a : {0,1}) for (int mask : {0,1,2,3}) for (int own=0;own<16;++own)
    for (float state : {-2.f,-1.f,0.f,1.f,NAN}) for (float down : {below,.42f,above,1.f,NAN})
    for (int pose : {0,1}) for (int blade : {0,1}) for (int mf : {0,1,2}) for (int mh : {0,1})
    for (int move : {0,12}) for (int general : {0,11}){
        int result=afw_shader::downBlade(a!=0,float(mask),float(own),state,down,
                                       float(pose),float(blade),float(mf),float(mh),move,general);
        int expect=0;
        if(a && mask==3 && own==12 && (state==-1 || state==0) &&
           blade && !pose && down>.42f && mf && mh)
           expect=(state==0 && move)?move:general;
        assert(result==expect);
    }
    for(float value : {INFINITY,-INFINITY,NAN}){
        assert(!afw_shader::downBlade(true,3,12,0,value,0,1,1,1,12,11));
        assert(!afw_shader::downBlade(true,3,12,0,.6f,0,value,1,1,12,11));
    }
    for(float value : {0.f, .5f, NAN}){
        assert(!afw_shader::downBlade(true,3,12,0,.6f,0,1,value,1,12,11));
        assert(!afw_shader::downBlade(true,3,12,0,.6f,0,1,1,value,12,11));
    }
    // Keep both optional no-blade programs separate, including refusal.
    // Motion may never fall through to still, nor the reverse.
    for (int common : {0,1}) for (int mask : {0,1,2,3}) for (int own : {4,8,12,15})
    for (float state : {-2.f,-1.f,0.f,1.f,NAN})
    for (float pitch : {below,.42f,above,.70f,.71f,1.001f,std::nextafter(1.001f,2.f),INFINITY,NAN})
    for (float pose : {0.f,1.f,NAN}) for (float blade : {0.f,1.f,NAN})
    for (float fresh : {0.f,.5f,1.f,2.f,NAN}) for (float held : {0.f,.5f,1.f,NAN})
    for (int move : {0,13}) for (int rest : {0,14}){
        const int ps=afw_shader::downNoBlade(common!=0,float(mask),float(own),state,pitch,
                                            pose,blade,fresh,held,move,rest);
        const bool gate=common && mask==3 && own==12 && pose==0 && blade==0 &&
                        pitch>.42f && pitch<=1.001f && fresh>.5f && held>.5f;
        const int expected=gate ? (state==0 ? move : state==-1 ? rest : 0) : 0;
        assert(ps==expected);
    }
    std::puts("AFW R3 shader pairs, stale cache, disabled and driver refusal cases passed");
}

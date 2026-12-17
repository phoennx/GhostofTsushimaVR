#include "../mod/src/afw_live_policy.h"
#include "../mod/src/afw_cache_inputs.h"
#include <cassert>
#include <cstdio>
int main(){
    // The game often prepares the pair pipelines during a flat menu.
    for(int flags=0;flags<4;++flags) {
        assert(afw_live::prepareDefaultShader(true,flags));
        assert(afw_live::prepareDefaultShader(false,flags)==(flags>=2));
    }
    afw_live::Policy p;uint32_t seen=0;
    assert(p.ownershipBits(3,false,1)==5 && p.ownershipBits(3,false,2)==6);
    assert(p.ownershipBits(3,true,1)==4 && p.ownershipBits(3,false,3)==4);
    assert(!p.ownershipBits(1,false,1));
    for(const auto& e:afw_live::ownershipEntries){
        const auto old=p;
        assert(!p.set(e.key,2) && p.ownership==old.ownership);
        assert(p.set(e.key,0) && p.ownership==(old.ownership^e.bit) && p.disabled==old.disabled);
        afw_cache::Inputs a,b;a.add(old.ownership);b.add(p.ownership);
        assert(!a.same(b) && p.set(e.key,1) && p.ownership==old.ownership);
    }
    for(unsigned flags=0;flags<32;++flags) {
        auto q=p;
        const bool trans=flags&1, fresh=flags&2, held=flags&4;
        assert(q.set("afw_r3_surface",(flags>>3)&1));
        assert(q.set("afw_r3_moving_world",(flags>>4)&1));
        const bool reject=trans && ((fresh && !held) || (!fresh && held));
        assert(q.surfaceEnabled(trans,fresh,held)==((flags&24)==24 && !reject));
        assert(q.ownershipBits(3,false,1)==((flags&16) ? 5u:0u));
    }
    assert(p.set("afw_r3_moving_world",0)&&!p.ownershipBits(3,false,1));
    assert(p.set("afw_r3_moving_world",1));
    assert(afw_live::useDefaultShader(p.disabled,true,true,false));
    assert(!afw_live::useDefaultShader(p.disabled,true,false,false));
    assert(!afw_live::useDefaultShader(p.disabled,false,true,false));
    assert(!afw_live::useDefaultShader(p.disabled,true,true,true));
    for(const auto&e:afw_live::entries){
        assert(!(seen&e.bit));seen|=e.bit;
        assert(p.enabled(e.bit)==e.defaultOn);
        const auto before=p.disabled;
        assert(!p.set(e.key,2)&&p.disabled==before);
        assert(!p.set(e.key,-1)&&p.disabled==before);
        assert(p.set(e.key,!e.defaultOn));
        assert((p.disabled^before)==e.bit);
        assert(!afw_live::useDefaultShader(p.disabled,true,true,false));
        afw_cache::Inputs a,b;a.add(before);b.add(p.disabled);
        assert(!a.same(b));
        assert(p.set(e.key,e.defaultOn)&&p.disabled==before);
    }
    const auto before=p.disabled;
    assert(!p.set("afw_r3_unknown",1)&&p.disabled==before);
    assert(!p.set(nullptr,0)&&p.disabled==before);
    for(const auto&e:afw_live::entries)assert(p.set(e.key,1));
    assert(p.disabled==0);
    assert((seen&((1u<<17)-1))==0);
    puts("AFW policy: guide defaults, independent live switches, invalid input and cache discrimination PASS; host/shader integration still required.");
}

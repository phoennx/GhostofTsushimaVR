#include "impact_feedback.h"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace impact_feedback;
int main(){
    int a,b;
    const GuardKey k{&a,123,12,1000,1}, other{&b,123,12,1000,1};
    for(bool two:{false,true})for(unsigned ms:{0u,16u,47u,63u,94u,95u,110u,150u,151u}){
        ContactHistory h{};
        h.defer(k,two);h.defer(other,two);
        const auto x=h.lookup(k);
        assert(!x.posted && x.waiting==(two?3u:2u));
        assert(!h.landed(x,999,1.f,70).rightMs);
        auto wrong=k;++wrong.generation;
        assert(!h.landed(h.lookup(wrong),1001,1.f,70).rightMs);
        const auto result=h.landed(x,1000+ms,1.f,70);
        const auto direct=contact(false,1.f,70);
        assert(result.rightMs==(ms<=150?direct.rightMs:0u));
        assert(result.leftMs==(ms<=150&&two?direct.leftMs:0u));
        assert(result.amp==(ms<=150?direct.amp:0.f));
        assert(!h.landed(x,1000+ms,1.f,70).rightMs);
        assert(!h.landed(h.lookup(other),1000+ms,1.f,70).rightMs);
        h.defer(k,two);h.note(k,2);
        assert(!h.landed(x,1050,1.f,70).rightMs);
    }
    // Actual first-contact shape: no onset, confirmed 16 ms later.
    for(float gain:{0.f,.16f,.9f,1.f})for(unsigned span:{0u,24u,70u,100u}){
        ContactHistory pending{};pending.defer(k,true);
        auto x=pending.lookup(k);
        auto a=pending.landed(x,1016,gain,span),b=contact(false,gain,span);
        assert(a.rightMs==b.rightMs && a.leftMs==b.leftMs && a.amp==b.amp);
        assert(!pending.landed(x,1017,gain,span).rightMs);
    }
    ContactHistory sent{};
    assert(!sent.lookup(k).key.actor);sent.note(k,2);assert(sent.lookup(k).posted==2&&!sent.lookup(other).posted);
    sent.note(other,0);
    auto later=k;later.at=0;
    assert(sent.lookup(later).key.at==k.at&&sent.lookup(other).key.actor&&!sent.lookup(other).posted);
    ++later.stroke;assert(!sent.lookup(later).key.actor);sent.note(later,1);assert(sent.lookup(k).posted==2);
    ++later.scene;assert(!sent.lookup(later).key.actor);later=k;++later.generation;assert(!sent.lookup(later).key.actor);
    for(int i=0;i<32;i++)sent.note(other,3);
    assert(!sent.lookup(k).posted&&sent.lookup(other).posted==3);
    for(unsigned hands:{2u,3u})for(unsigned posted:{0u,1u,2u,3u})for(unsigned delay:{0u,15u,32u,47u,69u,70u,110u}){
        LiveContact c{}; c.add(k);c.add(other);c.hands=posted&hands;c.participants=hands;
        assert(!c.confirm(later,1001,.9f,70).rightMs);
        auto p=c.confirm(k,1000+delay,.9f,70);
        assert(p.rightMs==(delay<70?70-delay:0));
        assert(p.leftMs==(hands==3&&delay<60?60-delay:0));
        assert(!c.confirm(other,1000+delay,.9f,70).rightMs);
    }
    for(bool heavy : {false,true}){
        const Pulse orig=contact(heavy,.9f,70), c=contact(heavy,.2f,20);
        assert(orig.amp==1.f&&orig.rightMs==(heavy?200u:140u)&&orig.leftMs==140);
        assert(c.amp==(heavy?.4f:.34f)&&c.rightMs==(heavy?100u:40u)&&c.leftMs==40);
        assert(contact(heavy,0.f,70).amp==0);
        assert(contact(heavy,.25f,50).amp==(heavy?.5f:.425f));
        for(unsigned hz : {30u,45u,60u,72u,80u,90u,120u,144u,165u}){
            LiveContact f{}; f.add(k);f.add(other);f.hands=3;
            f.seq[0]=11;f.seq[1]=7;
            Time end=f.until[1]=1000+c.rightMs, left=f.until[0]=1000+c.leftMs;
            float amp=c.amp,offhand=amp*.8f;
            const auto now=1000+(1000+hz-1)/hz;
            auto full=f;
            float fullAmp=orig.amp;
            Time fullEnd=full.until[1]=1000+orig.rightMs;
            assert(!full.accent(k,now,1,7,fullEnd,fullAmp,1.f));
            assert(fullEnd==1000+orig.rightMs && fullAmp==1.f);
            auto bad=k;
            ++bad.generation;assert(!f.accent(bad,now,1,7,end,amp,.8f));
            bad=k;++bad.stroke;assert(!f.accent(bad,now,1,7,end,amp,.8f));
            bad=k;++bad.at;assert(!f.accent(bad,now,1,7,end,amp,.8f));
            bad=k;++bad.scene;assert(!f.accent(bad,now,1,7,end,amp,.8f));
            assert(!f.accent(k,now,1,8,end,amp,.8f));
            assert(!f.accent(k,end,1,7,end,amp,.8f));
            assert(f.accent(other,now,1,7,end,amp,.8f));
            assert(end==(heavy?1100:1070)&&amp==.8f);
            assert(!f.accent(k,now,1,7,end,amp,1.f));
            assert(f.accent(other,now,0,11,left,offhand,.8f));
            assert(left==1055&&std::abs(offhand-.6f)<.0001f);
            f={};assert(!f.accent(k,now,1,7,end,amp,1.f));
        }
    }
    std::puts("Impact pulse rollback, guard levels, age and identity checks passed.");
}

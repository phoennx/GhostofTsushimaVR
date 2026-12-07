#pragma once
#include <atomic>
#include <cstdio>
#include <cstdint>

// Diagnostic-only mirror of weak actor slots. No gameplay code reads these labels.
// Native type IDs refer to the actor's own definition, never to its current attack.
namespace enemy_log {
struct Entry {
    std::atomic<std::uintptr_t> actor{0};
    std::atomic<std::uint64_t> type{0}, observed{0},reaction{0};
    std::atomic<unsigned> generation{0},kind{0};
    void reset(std::uintptr_t id,unsigned gen,unsigned cls,std::uint64_t def) {
        actor.store(0,std::memory_order_release);
        type=def;reaction=0;kind=cls;generation=gen;observed=std::uint64_t(gen)<<32;
        actor.store(id,std::memory_order_release);
    }
    void note(std::uintptr_t id,unsigned joints,float alignedGap){
        if(!id||actor.load()!=id)return;
        auto prior=observed.load();
        if(actor.load()!=id || (prior>>32)!=generation.load())return;
        unsigned gap=alignedGap>=25 && alignedGap<=120?unsigned(alignedGap+.5f):0;
        auto next=(prior&0xffffffff00000000ull)|(joints&0xffffu)|
                  (gap?gap<<16:(prior&0xffff0000u));
        if(prior!=next)observed.compare_exchange_strong(prior,next);
    }
    void noteReaction(std::uintptr_t id,std::uint64_t h) {
        if(id && h && actor.load()==id)reaction.store(h);
    }
    bool format(std::uintptr_t id,unsigned slot,char *out,size_t bytes) const {
        if(!id||actor.load()!=id)return false;
        const auto gen=generation.load();const auto def=type.load(),obs=observed.load(),h=reaction.load();
        unsigned cls=kind.load(),gap=unsigned(obs>>16)&0xffff;
        if(actor.load()!=id||generation.load()!=gen||gen!=(obs>>32))return false;
        char evidence[68]="grip unclassified";
        if(gap)std::snprintf(evidence,sizeof evidence,"long-weapon grip observed %u cm (spear possible)",gap);
        // These are observed guard reaction families, not unique boss names.
        const char *family=h==0xbda9c8b24df952cfull?"spear":
            h==0x3085c082e91fc119ull?"sword":h==0xd9645abf38e7ef61ull?"shield":"unknown";
        std::snprintf(out,bytes,"E%03u.%u %s type=%016llx rig=%u guard=%s/%016llx %s",slot+1,gen,
            cls==14?"human":cls==16?"animal":"other",(unsigned long long)def,unsigned(obs)&0xffff,family,(unsigned long long)h,evidence);
        return true;
    }
};
}

#pragma once
#include <atomic>
#include <cstdint>

// A verified Haiku can spend longer than the watchdog interval in a
// single game tick. Keep that tick's camera, UI and animation together.
// Only the simulation thread writes these. Workers read the active token.
namespace haiku_timing {
inline std::atomic<uint64_t> token{0};
inline uint64_t generation=0,finished=0;
struct Tick {
    bool owns;
    explicit Tick(bool verified):owns(verified){
        if(!owns){finished=0;return;}
        const uint64_t now=GetTickCount64();
        if(!finished || now-finished>250)++generation;
        token.store(generation,std::memory_order_release);
    }
    ~Tick(){
        if(owns){token.store(0,std::memory_order_release);finished=GetTickCount64();}
    }
    Tick(const Tick&)=delete;
    Tick& operator=(const Tick&)=delete;
};
inline bool current(uint64_t now,uint64_t confirmed){
    return now-confirmed<500 || token.load(std::memory_order_acquire)!=0;
}
struct Stamp {
    uint64_t owner=0,simulation=0;
    uint32_t epoch=0,origin=0;
    void mark(uint64_t sim,uint32_t scene,uint32_t local){
        owner=token.load();simulation=sim;epoch=scene;origin=local;
    }
    bool alive(uint64_t sim,uint32_t scene,uint32_t local,unsigned allowance)const{
        return owner && owner==token.load() && sim-simulation<=allowance && epoch==scene && origin==local;
    }
};
}

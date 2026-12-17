#pragma once
#include <cstdint>

// The mapped executable names class 304 CAnimLadder. Its concrete vtable's
// +0x20 getter returns 304, and its constructor uses the same CAnimAction base
// as the existing launch/stop hooks. Track actual occurrences, never clip hashes
// or a broad Parkour/controller mode (which also describes beams and ledges).
namespace ladder_policy {
constexpr int animationClass=304;
// The wall approach launches in mode 2, also used for ordinary jumps. Track
// this hero action through its own Stop, independently of both CAnimLadder
// and any unrelated child action that replaces the last-launched ID.
constexpr uint64_t ledgeAction=0x7bd93fed7c238f31ULL;
class Actions {
    struct Entry{uintptr_t actor=0,object=0;};
    Entry entries[8]{};
    Entry approach{};
    uint64_t approachAt=0;
public:
    void reset(){for(auto &e:entries)e={};approach={};approachAt=0;}
    void stop(uintptr_t object){
        for(auto &e:entries)if(e.object==object)e={};
        if(approach.object==object){approach={};approachAt=0;}
    }
    void launch(uintptr_t actor,uintptr_t object,int type,uint64_t id=0,uint64_t now=0){
        stop(object); // a reused pointer with another class is a different action
        if(!actor||!object)return;
        if(type!=animationClass){
            if(id==ledgeAction && now){approach={actor,object};approachAt=now;}
            return;
        }
        for(auto &e:entries)if(!e.object){e={actor,object};return;}
        reset(); // incomplete lifetime coverage cannot authorize body ownership
    }
    uint64_t ledge(uintptr_t actor,uint64_t now)const{
        return actor && approach.actor==actor && approach.object && now>=approachAt ? approachAt : 0;
    }
    bool active(uintptr_t actor)const{
        if(!actor)return false;
        for(const auto &e:entries)if(e.actor==actor&&e.object)return true;
        return false;
    }
};
// A scripted activity suppresses walking; a ladder must keep its native movement
// input. Reusing the body-ownership path must not accidentally freeze the ladder.
inline bool blockMovement(bool nativeBody,bool ladder){return nativeBody&&!ladder;}
}

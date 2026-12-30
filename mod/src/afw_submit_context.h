#pragma once
#include <cstdint>
#include <cstdio>

namespace afw_submit {
struct Parts {
    unsigned layers{},depthMask{},retainedMask{},worldQuads{};
    bool wrist{},room{},cached{},redrawn{};
};
struct Bucket {
    unsigned count{},n[4]{},twoDepth{},oneDepth{},heldDepth{},world{},wrist{},room{},cached{},redrawn{};
    void add(const Parts &p){
        ++count;++n[p.layers<=1?0:p.layers==2?1:p.layers<=4?2:3];
        twoDepth+=p.depthMask==3;
        oneDepth+=p.depthMask==1 || p.depthMask==2;
        heldDepth+=p.retainedMask==3 && p.depthMask==3;
        world+=p.worldQuads>0;wrist+=p.wrist;room+=p.room;
        cached+=p.cached;redrawn+=p.redrawn;
    }
    void format(char (&out)[176]) const {
        std::snprintf(out,sizeof out,"%u %u/%u/%u/%u %u/%u/%u %u/%u/%u %u/%u",
            count,n[0],n[1],n[2],n[3],twoDepth,oneDepth,heldDepth,world,wrist,room,cached,redrawn);
    }
};
struct Window {
    Bucket all{},slow{},stall{};
    void note(const Parts &p,int64_t periodNs,uint64_t endUs){
        if(!p.layers || periodNs<2000000 || periodNs>100000000)return;
        all.add(p);
        if(endUs>=(uint64_t(periodNs)+1999)/2000)slow.add(p);
        if(endUs>=45000)stall.add(p);
    }
};
}

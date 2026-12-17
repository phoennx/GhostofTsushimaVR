#pragma once
#include "gotvr_shared.h"

namespace afw_layer_lease {
struct Source {
    uint32_t generation,epoch,frame,eye;
    uint64_t fence,completed;
};
struct Pick {
    GvLayer layer{};
    int index=-1;
    bool any=false,matched=false;
};
// The layer belongs to the native A image's exact publication. A hero mask
// in A's depth buffer alone does not imply a separate layer exists. Both
// layer producers invalidate layer[i] before overwriting texture i.
template<class Ready,class Take,class Owns,class DropUnread,class Use>
Pick select(GvShared* s,const Source& a,uint32_t mask,Ready ready,Take take,Owns owns,
            DropUnread dropUnread,Use use) {
    Pick result;
    auto current=[&] {return uint32_t(s->texGen)==a.generation && uint32_t(s->renderEpoch)==a.epoch;};
    if(!s || !a.generation || a.eye>1 || !a.fence || a.fence>a.completed ||
       a.completed==UINT64_MAX || !current())return result;
    for(uint32_t i=0;i<GV_LAYCOUNT;++i) {
        auto& slot=s->layer[i];
        auto matches=[&] {
            return slot.tex==i && slot.gen==a.generation && slot.fence==a.fence &&
                   slot.frameA==a.frame && slot.eyeA==a.eye && slot.eyeB==1-a.eye && (slot.flags&mask);
        };
        LONG seq=0;bool published=false,match=false;
        if(!gvRead(&slot.seq,[&]{seq=slot.seq;published=slot.fence!=0;match=published && matches();}))continue;
        result.any|=published;
        if(!match)continue;
        result.matched=true;
        const unsigned image=GV_TEXCOUNT+i;
        const bool had=owns(image);
        if(!take(image))continue;
        GvLayer confirmed{};
        const bool valid=gvRead(&slot.seq,[&]{
            match=slot.seq==seq && matches();
            if(match)confirmed=slot;
        }) && match && ready(confirmed) && owns(image) && current();
        if(!valid) {
            if(!had)dropUnread(image);
            continue;
        }
        use(image);
        result.index=int(i);
        result.layer=confirmed;
        break;
    }
    return result;
}
}

#pragma once
#include "gotvr_shared.h"
namespace native_candidate {
struct Snapshot {
    uint32_t eye=0,buffer=0,seq=0,gen=0,epoch=0,frame=0,tex=0;
    uint64_t fence=0;
    uint32_t localOrigin=0;
};
inline bool read(GvShared *s,uint32_t eye,uint32_t buffer,Snapshot &o) {
    if(!s || eye>1 || buffer>2)return false;
    auto &slot=s->slot[eye][buffer];
    return gvRead(&slot.seq,[&]{o={eye,buffer,uint32_t(slot.seq),slot.gen,
        s->slotEpoch[eye][buffer],slot.frame,slot.tex,slot.fence,s->slotLocalOrigin[eye][buffer]};});
}
inline bool same(const Snapshot &a,const Snapshot &b) {
    return a.eye==b.eye && a.buffer==b.buffer && a.seq==b.seq && a.gen==b.gen &&
        a.epoch==b.epoch && a.frame==b.frame && a.tex==b.tex && a.fence==b.fence && a.localOrigin==b.localOrigin;
}
// Independent-eye rendering uses the same claim/revalidate contract, without
// inventing a simultaneous pair or retaining every inspected destination.
template<class Take,class Owns,class DropUnread>
bool borrowImage(GvShared *s,uint32_t generation,const Snapshot &p,
                 Take take,Owns owns,DropUnread dropUnread) {
    if(!s || !generation || p.gen!=generation || p.tex>=GV_TEXCOUNT)return false;
    const bool had=owns(p.tex);
    Snapshot now;
    const bool ok=take(p.tex) && read(s,p.eye,p.buffer,now) && same(p,now) && owns(p.tex) &&
        uint32_t(s->texGen)==generation && uint32_t(s->renderEpoch)==p.epoch;
    if(!ok && !had)dropUnread(p.tex);
    return ok;
}
template<class Image,class Better,class Take,class Owns,class DropUnread,class Refresh>
void selectIndependent(GvShared *s,uint32_t generation,uint32_t epoch,
                       Image (&candidates)[3],Image &selected,Better better,
                       Take take,Owns owns,DropUnread dropUnread,Refresh refresh) {
    // Retain an already owned display image for the existing native fallback;
    // only a newly admitted source must belong to the current scene epoch.
    if(selected.valid && !owns(selected.tex))selected.valid=false;
    for(int attempt=0;attempt<3;++attempt) {
        int best=-1;
        for(int b=0;b<3;++b)if(candidates[b].valid && candidates[b].epoch==epoch &&
            (best<0 || better(candidates[b],candidates[best])))best=b;
        if(best<0 || (selected.valid && !better(candidates[best],selected)))return;
        if(borrowImage(s,generation,candidates[best].source,take,owns,dropUnread)) {
            selected=candidates[best];return;
        }
        if(!attempt) {
            Image next{};
            if(refresh(best,candidates[best],next) &&
               borrowImage(s,generation,next.source,take,owns,dropUnread)) {
                selected=next;return;
            }
        }
        candidates[best].valid=false;
    }
}
// Metadata discovery does not borrow every image. Only the selected pair is
// claimed, then BOTH snapshots are revalidated under their seqlocks/leases.
// A racing writer causes bounded refusal; no stale pixels are ever consumed.
template<class Take,class Owns,class DropUnread>
bool borrowPair(GvShared *s,uint32_t generation,const Snapshot (&p)[2],
                Take take,Owns owns,DropUnread dropUnread) {
    if(!s || !generation || p[0].gen!=generation || p[1].gen!=generation ||
       p[0].frame!=p[1].frame || p[0].epoch!=p[1].epoch || p[0].localOrigin!=p[1].localOrigin ||
       p[0].tex>=GV_TEXCOUNT || p[1].tex>=GV_TEXCOUNT)return false;
    const bool had[2]={owns(p[0].tex),owns(p[1].tex)};
    bool ok=take(p[0].tex) && take(p[1].tex);
    for(int e=0;e<2 && ok;++e){Snapshot now;
        ok=read(s,p[e].eye,p[e].buffer,now) && same(p[e],now) && owns(p[e].tex);
    }
    // A scene/recenter boundary may advance the global epoch before any slot
    // is republished. Matching old slot epochs alone cannot admit that pair.
    ok=ok && uint32_t(s->texGen)==generation && uint32_t(s->renderEpoch)==p[0].epoch;
    if(!ok)for(int e=0;e<2;++e)if(!had[e])dropUnread(p[e].tex);
    return ok;
}
}

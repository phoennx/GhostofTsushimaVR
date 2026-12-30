#pragma once
#include "world_spark_event.h"
namespace world_spark_event {
struct Eye {bool valid=false,anchor=false;uint32_t epoch=0,origin=0;bool flat=false;};
inline bool pair(const Event &event,uint64_t now,uint32_t epoch,uint32_t origin,
                 bool gameplay,const Eye (&eyes)[2],uint32_t duration=260){
    if(!gameplay||!live(event,now,epoch,origin,duration))return false;
    for(const auto &e:eyes)if(!e.valid||!e.anchor||e.flat||e.epoch!=epoch||e.origin!=origin)return false;
    return true;
}
// An AER pair shares a simulation transform and a tracking ticket, but
// the frozen eye publishes its own camera metadata. Recover only the missing
// common anchor; each eye keeps its own pose, FOV, texture and depth.
template<class EyeImage>
inline bool restoreFrozenAnchor(EyeImage (&image)[2],bool isAer,uint32_t epoch,uint32_t origin){
    if(!isAer || bool(image[0].ancOk)==bool(image[1].ancOk))return false;
    const auto &a=image[0],&b=image[1];
    if(!a.valid||!b.valid||a.epoch!=epoch||b.epoch!=epoch||a.localOrigin!=origin||b.localOrigin!=origin||
       !a.frame||a.frame!=b.frame||a.imgFrame!=a.frame||b.imgFrame!=b.frame||
       !a.ticket||a.ticket!=b.ticket)return false;
    const int from=a.ancOk?0:1,to=1-from;
    for(int k=0;k<3;++k)image[to].ancO[k]=image[from].ancO[k];
    for(int k=0;k<9;++k)image[to].ancL[k]=image[from].ancL[k];
    image[to].ancOk=1;return true;
}
inline bool occluded(float nearM,float sceneReversed,float particleDepth){
    return nearM>0&&particleDepth>0&&std::isfinite(sceneReversed)&&
           sceneReversed>nearM/std::fmax(.01f,particleDepth-.015f);
}
} // namespace world_spark_event

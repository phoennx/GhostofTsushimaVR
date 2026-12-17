#pragma once
#include "gotvr_shared.h"
#include "render_policy.h"
#include <cstring>

// OpenXR consumes the last released image, independent of this frame's
// layer position. Keep only pixel ownership here. No pointers to the
// game's images, CPU->GPU waits or retained player/enemy positions.
namespace native_hud {
struct Pieces {
    GvShared::Wui e[GV_WUI_N]{};
    GvShared::WuiSpace space{};
    uint32_t n=0,origin=UINT32_MAX;
    LONG revision=0;
    bool read(GvShared &shared,uint32_t tex,uint32_t frame,uint32_t localOrigin) {
        if(tex>=GV_UITEX)return false;
        auto &p=shared.wui[tex];
        uint32_t number=0,at=0;
        if(!gvRead(&p.seq,[&]{
            revision=p.seq;number=p.n;at=p.frame;
            if(number<=GV_WUI_N)std::memcpy(e,p.e,number*sizeof *e);
            space=shared.wuiSpace[tex];origin=shared.wuiLocalOrigin[tex];
        }) || at!=frame || number>GV_WUI_N || origin!=localOrigin)return false;
        n=number;
        return true;
    }
};
template<class Handle>
struct Stamp {
    render_policy::HudStamp image{};
    Handle room{},world{},wrist{};
    uint32_t origin=UINT32_MAX,count=0;
    LONG revision=0;
    bool split=false,afw=false;
    struct Crop {uint32_t kind;int32_t xywh[4];} crop[GV_WUI_N]{};
    bool prepare(const render_policy::HudStamp& source,const Pieces& p,bool splitWorld,
                 uint32_t localOrigin,Handle roomChain,Handle worldChain,Handle wristChain,
                 uint32_t width,uint32_t height,bool protectedAfw=false) {
        if(!source.fence || !roomChain || (!protectedAfw&&!p.n&&!wristChain) || p.n>GV_WUI_N)return false;
        const auto valid=[&](const int32_t *r){
            return r[0]>=0 && r[1]>=0 && r[2]>0 && r[3]>0 &&
                   uint32_t(r[0])+uint32_t(r[2])<=width && uint32_t(r[1])+uint32_t(r[3])<=height;
        };
        if((source.cut||wristChain) && !valid(source.wrist))return false;
        if(p.n){
            if(!splitWorld || !worldChain || !p.space.valid || p.space.epoch!=source.epoch ||
               p.space.frame!=source.frame || p.origin!=localOrigin)return false;
            for(uint32_t i=0;i<p.n;++i){
                // Native repeats retain the original enemy-bars-only policy.
                // A leased AFW image also owns its complete immutable crop list.
                // Reuse pixels only. Hand/marker coordinates are remapped per submit.
                const auto &q=p.e[i];
                if(!valid(q.px) || (!protectedAfw && ((q.kind!=2 && q.kind!=3) ||
                   !(p.space.worldMask&(1u<<i)))))return false;
                crop[i].kind=q.kind;
                std::memcpy(crop[i].xywh,q.px,sizeof q.px);
            }
        }
        image=source;room=roomChain;world=p.n?worldChain:Handle{};wrist=wristChain;
        origin=localOrigin;count=p.n;revision=p.revision;split=splitWorld;afw=protectedAfw;
        return true;
    }
    bool matches(const Stamp &old)const{
        if(!image.matches(old.image)||room!=old.room||world!=old.world||wrist!=old.wrist||
           count!=old.count||revision!=old.revision||origin!=old.origin||split!=old.split||afw!=old.afw)return false;
        if(wrist&&std::memcmp(image.wrist,old.image.wrist,sizeof image.wrist))return false;
        for(uint32_t i=0;i<count;++i)
            if(crop[i].kind!=old.crop[i].kind||std::memcmp(crop[i].xywh,old.crop[i].xywh,sizeof crop[i].xywh))return false;
        return true;
    }
    bool released(bool hudOK,bool worldOK,bool wristOK,bool cut)const{
        return image.fence && hudOK && bool(world)==worldOK && bool(wrist)==wristOK && cut==image.cut;
    }
};
}

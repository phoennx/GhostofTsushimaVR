#pragma once
#include "gotvr_shared.h"

// A completed AFW projection has no native texture for a synthesized eye,
// or an older one. During the brief switch to theatre, resubmit the last
// released pair instead of exposing that backing as the displayed camera.
namespace afw_handoff {
template<class Space,class Swapchain> struct Pair {
    int64_t display=0,period=0;
    uint32_t gen=0,epoch=0,origin=0,frame=0,tex[2]{};
    uint64_t fence[2]{};
    Space room{};
    Swapchain color[2]{},depth[2]{};

    void reset(){display=0;}
    template<class Chain,class Image,class Owns>
    bool select(bool enabled,bool afw,int64_t now,uint32_t currentGen,uint32_t currentEpoch,
                uint32_t currentOrigin,Space space,const Chain (&eyes)[2],const Image (&shown)[2],
                Image (&pick)[2],Owns owns) const {
        if(!display || !enabled || !room || now<=display || now-display>4*period ||
           currentGen!=gen || currentOrigin!=origin || room!=space || currentEpoch-epoch>1u)return false;
        // AFW generally stops before a flat pair arrives. In stereo theatre
        // it stays active and the right screen image can arrive first.
        const bool rightMenu=pick[1].valid && pick[1].epoch==currentEpoch &&
            (pick[1].flags&GV_SLOT_THEATER) && !(pick[1].flags&GV_SLOT_PRACTICE_TITLE) &&
            (!pick[0].valid || (!(pick[0].flags&GV_SLOT_THEATER) && pick[0].fence<pick[1].fence));
        if(afw && !rightMenu)return false;
        for(int e=0;e<2;++e) {
            const auto &s=shown[e],&p=pick[e];const auto& eye=eyes[e];
            if(!s.valid || s.epoch!=epoch || s.localOrigin!=origin || !s.presentationRectValid ||
               s.frame!=frame || s.tex!=tex[e] || s.fence!=fence[e] || s.source.gen!=gen ||
               (s.flags&(GV_SLOT_NATIVE|GV_SLOT_FLAT|GV_SLOT_THEATER|GV_SLOT_PRACTICE_TITLE)) ||
               !owns(s.tex) || !s.fence || !eye.everReleased || eye.broken || !color[e] ||
               eye.sc!=color[e])return false;
            // Any genuinely new source wins, including a fresh left menu.
            if(!p.valid && !s.afwSyntheticOnly)return false;
            if(p.valid && !(e && rightMenu) && (p.tex!=s.tex || p.fence!=s.fence ||
               p.epoch!=s.epoch || p.localOrigin!=s.localOrigin || p.flags!=s.imgFlags ||
               p.frame!=s.imgFrame))return false;
        }
        pick[0]=shown[0];pick[1]=shown[1];return true;
    }
    template<class Chain>
    bool depthOk(const Chain (&eyes)[2]) const {
        for(int e=0;e<2;++e)if(!depth[e] || eyes[e].sc!=depth[e] ||
            !eyes[e].everReleased || eyes[e].broken)return false;
        return true;
    }
    // Reuse *only* the depth subimages from the immediately preceding
    // successful AFW projection. No extension across holds or transitions.
    // The caller must also prove both current depth pixel keys still match.
    template<class Chain,class Image>
    bool sameDepthPair(int a,int64_t now,int64_t interval,uint32_t g,uint32_t ep,uint32_t o,
                       Space space,const Chain (&eyes)[2],const Chain (&dep)[2],
                       const Image (&current)[2]) const {
        if(a<0 || a>1 || !display || !space || interval!=period || period<=0 ||
           now<=display || now-display>period+period/4 || g!=gen || ep!=epoch ||
           o!=origin || room!=space || !depthOk(dep))return false;
        for(int e=0;e<2;++e){
            const auto& i=current[e];
            if(!i.valid || !i.fence || i.epoch!=epoch || i.localOrigin!=origin ||
               i.source.gen!=gen || i.tex!=tex[e] || i.fence!=fence[e] ||
               (i.imgFlags&(GV_SLOT_NATIVE|GV_SLOT_FLAT|GV_SLOT_THEATER|GV_SLOT_PRACTICE_TITLE)) ||
               !color[e] || color[e]!=eyes[e].sc || !eyes[e].everReleased || eyes[e].broken)return false;
        }
        return current[a].imgFrame==frame && current[a].fence>current[1-a].fence;
    }
    // Only an uninterrupted run of successful re-submissions preserves
    // permission. Nothing extends the original display-time limit.
    template<class Chain,class Image>
    void finish(bool success,bool active,bool held,int64_t time,int64_t interval,
                uint32_t g,uint32_t ep,uint32_t o,Space space,const Chain (&eyes)[2],
                const Chain (&dep)[2],bool bothDepth,const Image (&shown)[2]) {
        if(success && held)return;
        if(!success || !active || time<=0 || interval<5000000 || interval>25000000){
            reset();return;
        }
        display=time;period=interval;gen=g;epoch=ep;origin=o;room=space;
        frame=shown[0].frame;
        for(int e=0;e<2;++e){
            color[e]=eyes[e].sc;depth[e]=bothDepth ? dep[e].sc : Swapchain{};
            tex[e]=shown[e].tex;fence[e]=shown[e].fence;
        }
    }
};
}

#pragma once
#include "afw_cache_inputs.h"
#include "afw_visibility.h"

namespace afw::repeat {
using visibility::Bands;
using visibility::rows;

// All bytes still participate. Boundaries only label the first difference.
enum Reason { hit, noKey, srcA, srcB, mode, agree, dst, cameraA, cameraB, output,
              hero, grips, material, policy, invalid, nasalOnly, meshOnly, both, count };
inline bool coverageOnly(Reason reason){
    return reason==nasalOnly || reason==meshOnly || reason==both;
}
struct Sections {
    size_t a,b,view,layer,hands,surface;
    Reason difference(const afw_cache::Inputs &p,const afw_cache::Inputs &q) const {
        if(!p.valid || !q.valid)return invalid;
        size_t i=0;
        while(i<p.used && i<q.used && p.bytes[i]==q.bytes[i])++i;
        return i<a ? cameraA : i<b ? cameraB : i<view ? output : i<layer ? hero :
               i<hands ? grips : i<surface ? material : policy;
    }
};
template<class Key>
static Reason classify(const Key& prev,const Key& next,const Sections& fields,int edge,const Bands& bands){
    if(!prev.ok)return noKey;
    if(prev.fa!=next.fa)return srcA;
    if(prev.fb!=next.fb)return srcB;
    if(prev.mode!=next.mode)return mode;
    if(prev.agree!=next.agree)return agree;
    if(memcmp(&prev.dst,&next.dst,sizeof prev.dst))return dst;
    if(!prev.inputs.same(next.inputs))return fields.difference(prev.inputs,next.inputs);
    const bool n=nasalCovers(prev.guarded,edge),m=prev.bands.covers(bands);
    return n ? (m ? hit : meshOnly) : (m ? nasalOnly : both);
}

// A guarded pair is already filled everywhere. For identical inputs we may
// upgrade border pixels to full-quality color and depth. Never downgrade.
struct Patch {
    Bands prior{},merged{};
    int edge=0;
    bool gained=false;
    static bool span(int g,const Bands& bands,int w,Bands& area) {
        if(g<=-w || g>=w || (!g && bands.active))return false;
        int left=g<0?-g:0,right=g>0?g:w;
        for(int i=0;i<rows;i++) {
            int l=bands.active?bands.left[i]:left,r=bands.active?bands.right[i]:right;
            if(l<left || r>right || l>=r)return false;
            area.left[i]=l; area.right[i]=r;
        }
        return true;
    }
    bool prepare(int g,const Bands& prev,int request,const Bands& want,int w,int h) {
        if(w<1 || w>32768 || h<16*rows || h>32768 || !g ||
           (request && (request<0)!=(g<0)) || !span(g,prev,w,prior) || !span(request,want,w,merged))return false;
        edge=nasalUnion(g,request); merged.active=false; gained=false;
        for(int i=0;i<rows;i++) {
            int &l=merged.left[i],&r=merged.right[i];
            if(l>prior.right[i] || r<prior.left[i])return false;
            l=std::min(l,prior.left[i]); r=std::max(r,prior.right[i]);
            gained|=l<prior.left[i] || r>prior.right[i];
            merged.active|=l!=(edge<0?-edge:0) || r!=(edge>0?edge:w);
        }
        return true;
    }
    template<class F> void draw(int h,F rect) const {
        for(int side=0;side<2;side++) {
            auto lo=[&](int i){return side?prior.right[i]:merged.left[i];};
            auto hi=[&](int i){return side?merged.right[i]:prior.left[i];};
            for(int j=0,end;j<rows;j=end) {
                const int l=lo(j),r=hi(j);
                for(end=j+1;end<rows && lo(end)==l && hi(end)==r;++end){}
                if(l<r)rect(l,merged.y(j,h),r,merged.y(end,h));
            }
        }
    }
};
struct Timings {
    uint64_t ticks=0,seeds=0,resolve=0;
    unsigned n=0;
    template<class T> void add(const T* t,int count) {
        ++n;ticks+=t[count-1]-t[0];seeds+=t[5]-t[4];resolve+=t[6]-t[5];
    }
    double ms(uint64_t x,uint64_t hz) const {return n && hz?1000.*x/n/hz:0.;}
};
struct Stats {
    unsigned fresh=0,repeated=0,why[count]{},patched=0,seedHits=0,rects=0;
    uint64_t pixels=0,frame=0;
    Timings time[3]{}; // Fresh, full redraw of a repeat, incremental redraw.
};
} // namespace afw::repeat

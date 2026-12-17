#include "afw_surface.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <initializer_list>

namespace {
struct Image {
    uint32_t imgFrame, imgFlags=GV_SLOT_CUT_VALID;
    uint64_t guideCutSerial=3;
    bool ancOk=true;
    uint32_t localOrigin=2,epoch=7;
    GvSurface surface{};
};
struct Anchor {
    uint32_t frame;
    bool ok;
    float o[3],L[9];
};
bool closeFloat(float a,float b) {return fabsf(a-b)<.00002f;}
}
int main() {
    using namespace afw_surface;
    GvSurface v{};v.rig=3;v.frame=215;v.epoch=7;
    float mat[32]{};
    mat[16+1]=1;mat[16+4]=-2;mat[16+10]=1;
    mat[16+12]=10;mat[16+13]=20;mat[16+14]=30;
    sample(v,-1,mat,1,0);sample(v,1,mat,1,1);sample(v,0,mat,1,-1);
    assert(!v.mask);
    float origin[3]={10,21,30};
    sample(v,0,mat,1,0);sample(v,3,mat,1,0,origin);
    v.tip[0]=10;v.tip[1]=21;v.tip[2]=28.5f;
    assert(v.mask==9 && v.pose[3].p[1]==21);
    Anchor a{215,true,{10,20,30},{0,-2,0,2,0,0,0,0,2}};
    auto s=local(v,a);
    assert(s.mask==9 && s.frame==215 && s.rig==3 && s.epoch==7);
    assert(closeFloat(fabsf(s.pose[3].q[3]),1.f) && closeFloat(s.pose[3].p[0],.5f) &&
           closeFloat(s.tip[0],.5f) && closeFloat(s.tip[2],-.75f));
    GvSurface animation=v;animation.mask|=NativePose;
    assert(local(animation,a).mask==(9u|NativePose));
    animation.mask=NativePose;
    assert(!local(animation,a).mask);
    Pair observed{};
    assert(source(observed,3) && !source(observed,0) && !source(observed,1));
    observed.j[1].h[3]=1;
    assert(!source(observed,3) && source(observed,0) && !source(observed,2));
    observed.j[1].h[3]=std::numeric_limits<float>::quiet_NaN();
    assert(!source(observed,3) && !source(observed,0));
    auto invalid=a;invalid.ok=false;assert(!local(v,invalid).mask);
    invalid=a;invalid.frame--;assert(!local(v,invalid).mask);
    invalid=a;invalid.L[8]=0;assert(!local(v,invalid).mask);
    v.tip[2]=30;assert(local(v,a).mask==1);
    v.tip[2]=std::numeric_limits<float>::quiet_NaN();assert(local(v,a).mask==1);
    v.pose[0].p[0]=std::numeric_limits<float>::infinity();assert(!local(v,a).mask);
    int parents[]={-1,0,1,1,3,2,6};
    assert(trunk(parents,7,5,4)==1 && trunk(parents,7,6,1)==-1 && trunk(parents,7,5,5)==-1);
    float u[]={0,1,0},q[4]{};assert(!basis(u,u,q));assert(!rotation(q));
    Joint j{};j.q[3]=1;assert(valid(j));
    j.h[2]=.25f;assert(!valid(j));j.h[2]=0;j.q[3]=.9f;assert(!valid(j));
    for(unsigned k=1;k<=4;k++)for(unsigned f:{0u,1u})for(unsigned h:{0u,1u}) {
        Image i{1u-f},b{1u-k-h};
        if(f)i.imgFlags|=GV_SLOT_AFW_SECOND;
        if(h)b.imgFlags|=GV_SLOT_AFW_SECOND;
        i.surface=b.surface=s;
        i.surface.frame=1;b.surface.frame=1u-k; // wrap
        assert(common(i,b)==(k<=3?9:0));
        if(k>3)continue;
        auto nativeF=i,nativeH=b;
        nativeF.surface.mask|=NativePose;nativeH.surface.mask|=NativePose;
        assert(common(nativeF,nativeH)==9 && !common(nativeF,b) && !common(i,nativeH));
        nativeH.surface.root++;assert(common(nativeF,nativeH)==1);
        auto bad=b;bad.guideCutSerial++;assert(!common(i,bad));
        bad=b;bad.imgFlags&=~GV_SLOT_CUT_VALID;assert(!common(i,bad));
        bad=b;bad.localOrigin++;assert(!common(i,bad));
        bad=b;bad.epoch++;assert(!common(i,bad));
        bad=b;bad.surface.epoch++;assert(!common(i,bad));
        bad=b;bad.surface.frame++;assert(!common(i,bad));
        bad=b;bad.imgFrame++;assert(!common(i,bad));
        bad=b;bad.ancOk=false;assert(!common(i,bad));
        bad=b;bad.surface.rig++;assert(!common(i,bad));
        bad=b;bad.surface.root++;assert(common(i,bad)==1);
        assert(!common(i,i) && !common(b,i));
    }
    puts("AFW surface matrices, palette bounds, invalid inputs, stale and wrapped image identity OK");
}

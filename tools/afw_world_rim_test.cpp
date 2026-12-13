// World-depth texels with already mixed source color, a case that cannot be
// resolved by dropping hand taps from the bilinear sampling footprint.
#include "../mod/src/afwseed.h"
#include <cassert>
#include <cstdio>
using namespace afwseed;
static bool equal(f3 a,f3 b){return fabsf(a.x-b.x)+fabsf(a.y-b.y)+fabsf(a.z-b.z)<1e-5f;}
int main() {
  int n=0;
  for(int side: {-1,1}) for(int vertical: {0,1}) for(int cs: {12,18,24}) for(int held: {0,1}) {
    constexpr int ds=12;
    const f3 bg{.12f,.16f,.08f},hand{.84f,.5f,.24f},edge=bg*.55f+hand*.45f;
    uint32_t dep[ds*ds];float rgb[24*24*3];
    auto offset=[&](int x,int y){return side*((vertical?y:x)-6);};
    auto where=[&](int i){return 6*ds+6+i*side*(vertical?ds:1);};
    for(int y=0;y<ds;y++)for(int x=0;x<ds;x++)
      dep[y*ds+x]=offset(x,y)<0?(asU(.4f)|32u):(asU(.02f)&~63u);
    for(int y=0;y<cs;y++)for(int x=0;x<cs;x++){
      int k=offset(int((x+.5f)*ds/cs),int((y+.5f)*ds/cs));
      const auto v=k<0?hand:k==0?edge:bg;
      rgb[3*(y*cs+x)]=v.x;rgb[3*(y*cs+x)+1]=v.y;rgb[3*(y*cs+x)+2]=v.z;
    }
    Src source{};source.d={ds,ds,dep};source.c={cs,cs,rgb};
    SrcCam s{&source,held,ds,ds,.1f,true,.6f};
    const float uv=(floorf(6.5f*cs/ds)+.5f)/cs;f2 p{uv,uv};
    assert(!fgOf(s,6,6) && equal(source.c.sample(p),edge));
    assert(equal(worldColorFootprint(s,p,false),bg));
    assert(equal(worldColorFootprint(s,p,true),edge));
    s.hero=false;assert(equal(worldColorFootprint(s,p,false),edge));s.hero=true;
    // An unrelated color, a thin occluder, an inconsistent wall or a missing
    // foreground depth must not be smoothed into the background.
    const f3 blue{.03f,.02f,.99f};assert(equal(worldRim(s,p,blue),blue));
    dep[where(2)]|=32u;assert(equal(worldRim(s,p,edge),edge));
    dep[where(2)]=asU(.1f)&~63u;assert(equal(worldRim(s,p,edge),edge));
    dep[where(2)]=asU(.02f)&~63u;dep[where(-1)]=32;
    assert(equal(worldRim(s,p,edge),edge));
    n++;
  }
  printf("AFW unmarked silhouette fringe and controls passed %d cases\n",n);
}

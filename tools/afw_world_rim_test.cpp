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
    // Use independent packed texels to test the branch, including
    // a lower-contrast edge that falls below the packed-PQ cutoff.
    for(float white:{-320.f,-80.f,80.f,200.f,320.f}) {
      float coeff[240]{};coeff[7]=white;K k{coeff};
      for(float contrast:{.25f,1.f}) {
        float packed[24*24*3]{};
        auto code=[&](f3 p){
          auto quant=[](float v){return roundf(1023.f*v)/1023.f;};
          f3 q=decisionPack(k,p);
          return f3{quant(q.x),quant(q.y),quant(q.z)};
        };
        const f3 outer=code(bg),near=code(bg+(hand-bg)*contrast);
        const f3 spill=code(bg+(edge-bg)*contrast);
        for(int y=0;y<cs;y++)for(int x=0;x<cs;x++){
          int l=offset(int((x+.5f)*ds/cs),int((y+.5f)*ds/cs));
          const auto v=l<0?near:l==0?spill:outer;
          packed[3*(y*cs+x)]=v.x;packed[3*(y*cs+x)+1]=v.y;packed[3*(y*cs+x)+2]=v.z;
        }
        Src hdr=source;hdr.c={cs,cs,packed};
        SrcCam cam{&hdr,held,ds,ds,.1f,true,.6f};
        assert(equal(worldColorFootprint(cam,p,false,&k),outer));
        assert(equal(worldColorFootprint(cam,p,true,&k),spill));
        assert(equal(worldRim(cam,p,code(blue),&k),code(blue)));
      }
    }
    dep[where(2)]|=32u;assert(equal(worldRim(s,p,edge),edge));
    dep[where(2)]=asU(.1f)&~63u;assert(equal(worldRim(s,p,edge),edge));
    dep[where(2)]=asU(.02f)&~63u;dep[where(-1)]=32;
    assert(equal(worldRim(s,p,edge),edge));
    n++;
  }
  // Bright translucent detail across a moving depth step. The foreground
  // advances in one direction and recedes in the other. Keep the ordinary
  // world correction when tagged support or contrast is absent.
  int checked=0;
  constexpr int w=512;
  std::vector<uint32_t> depth(w*w);
  std::vector<float> color(w*w*3);
  for(int side:{-1,1})for(int vertical:{0,1})
  for(float white:{0.f,80.f,200.f,-80.f,-320.f})for(int mode=0;mode<29;++mode) {
    const int axis=vertical?w:1;
    const int center=256*w+256;
    const int cam=(mode==2 || mode==26)?CB_:CA_;
    float values[88]{};
    for(int i=0;i<3;++i) {
      float* p=values+20*i;
      p[3]=.1f;p[4]=p[9]=p[14]=1.f;
      p[16]=-1;p[17]=1;p[18]=1;p[19]=-1;
    }
    values[20*cam+vertical]=side*((mode==1 || mode==27)?-.064f:.064f)*(vertical?-1.f:1.f);
    values[7]=white;values[60]=values[61]=w;
    K k{values};
    auto code=[&](float x){return decisionPack(k,{x,x,x});};
    // For a lit foreground test the two contrast limits,
    // movement direction, eye and material tag independently.
    const bool lit=mode>=17;
    const f3 near=code(mode==20?.3125f:mode==21?.25f:mode==24?.5f:mode==25?.5625f:
                       lit?.375f:mode==15?.59f:mode==16?.50f:.15f);
    const f3 far=code(mode==22?.8125f:mode==23?.75f:lit?.875f:mode==9?.46f:mode==11?.5625f:.86f);
    const f3 level=code(mode==18?.6875f:mode==19?.75f:lit?.625f:mode==15?.59f:mode==16?.50f:mode==8?.70f:mode==10?.5625f:.38f);
    auto put=[&](int i,float z,uint32_t tag,f3 c) {
      depth[i]=(asU(.1f/z)&~63u)|tag;
      color[i*3]=c.x;color[i*3+1]=c.y;color[i*3+2]=c.z;
    };
    for(int off:{1,-1,w,-w})put(center+off,20.f,5u,level);
    put(center,20.f,mode==3?3u:mode==5?16u:mode==12?4u:15u,level);
    put(center-side*axis,6.f,4u,near);
    put(center+side*axis,20.f,(mode==4 || mode==28)?11u:mode==6?16u:mode==13?12u:15u,far);
    put(center+2*side*axis,20.f,15u,far);
    Src src{{w,w,color.data()},{w,w,depth.data()}};
    SrcCam sensor{&src,cam,w,w,.1f,mode!=7,.6f};
    const f2 point{256.5f/w,256.5f/w};
    const f3 got=worldColorFootprint(sensor,point,false,&k);
    const bool full=mode==0 || (mode>=12 && mode<15) || mode==17;
    const bool half=mode==10 || mode==11 || mode==16 || mode==18 || mode==20 || mode==22 || mode==24;
    const f3 want=full?level:half?lerp3(level,far,.5f):far;
    if(std::max({fabsf(got.x-want.x),fabsf(got.y-want.y),fabsf(got.z-want.z)})>.0001f) {
      std::printf("moving luminous rim failed, side %d vertical %d white %.0f mode %d got %.6f wanted %.6f\n",
                  side,vertical,white,mode,got.y,want.y);
      return 1;
    }
    ++checked;
  }
  std::printf("AFW moving luminous world controls passed %d cases\n",checked);
  // A single mixed depth texel can be reached from either surface.
  // Check both directions, alignment and the two texture classes.
  int aligned=0;
  for(int side:{-1,1})for(int vertical:{0,1})
  for(float white:{0.f,80.f,200.f,-80.f,-320.f})for(int mode=0;mode<18;++mode) {
    const int axis=vertical?w:1;
    const int center=256*w+256;
    const int cam=mode==8?CB_:CA_;
    const bool advance=mode>=15;
    const float separation=side*(advance?.064f:-.064f);
    float values[88]{};
    for(int i=0;i<3;++i) {
      float* p=values+20*i;
      p[3]=.1f;p[4]=p[9]=p[14]=1.f;
      p[16]=-1;p[17]=1;p[18]=1;p[19]=-1;
    }
    values[20*cam+vertical]=separation*(vertical?-1.f:1.f);
    values[7]=white;values[60]=values[61]=w;
    K k{values};
    const float z=(mode==4 || mode==15)?3.f:6.f;
    const bool sky=mode==3 || mode==16;
    const bool dark=mode==11 || mode==12;
    auto code=[&](float x){return decisionPack(k,{x,x,x});};
    const f3 near=code(dark?.875f:advance?.375f:.15f);
    const f3 far=code(dark?.25f:.875f);
    const f3 level=code(dark || advance?.625f:mode==9?.75f:mode==10?.6875f:.375f);
    auto put=[&](int i,float depthM,uint32_t tag,f3 c) {
      depth[i]=((depthM>0.f?asU(.1f/depthM):0u)&~63u)|tag;
      color[i*3]=c.x;color[i*3+1]=c.y;color[i*3+2]=c.z;
    };
    const uint32_t tag=mode==11?1u:15u;
    const float layer=sky?0.f:20.f;
    for(int off:{1,-1,w,-w})put(center+off,layer,tag,level);
    put(center,layer,mode==5?16u:tag,level);
    put(center-side*axis,z,mode==6?16u:tag,near);
    put(center+side*axis,layer,mode==13?16u:tag,far);
    put(center+2*side*axis,layer,mode==14?16u:tag,far);
    Src src{{w,w,color.data()},{w,w,depth.data()}};
    SrcCam sensor{&src,cam,w,w,.1f,mode!=7,.6f};
    const f2 point{256.5f/w,256.5f/w};
    const float offset=separation/(2*z)+(mode==1?.125f/w:mode==2?.25f/w:0.f);
    const f2 aim{point.x+(vertical?0.f:offset),point.y+(vertical?offset:0.f)};
    const f3 got=worldColorFootprint(sensor,point,false,&k,false,aim);
    // At 1/8 pixel the soft alignment factor is 3/4.
    const float strength=(mode==0 || mode==11)?.75f:mode==1?.5625f:mode==10?.375f:mode==17?1.f:0.f;
    const f3 want=lerp3(far,level,strength);
    if(std::max({fabsf(got.x-want.x),fabsf(got.y-want.y),fabsf(got.z-want.z)})>.0002f) {
      std::printf("aligned world edge failed side %d vertical %d white %.0f mode %d got %.6f wanted %.6f\n",
                  side,vertical,white,mode,got.y,want.y);
      return 1;
    }
    ++aligned;
  }
  std::printf("Aligned world edges %d cases passed\n",aligned);
  printf("AFW unmarked silhouette fringe and controls passed %d cases\n",n);
}

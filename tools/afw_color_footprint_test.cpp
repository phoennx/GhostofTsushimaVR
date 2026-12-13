#include "../mod/src/afwseed.h"
#include <cstdio>
#include <cstdlib>
using namespace afwseed;
static void check(bool ok,const char* name){if(!ok){std::fprintf(stderr,"FAIL %s\n",name);std::exit(1);}}
static bool same(f3 a,f3 b){return std::fabs(a.x-b.x)<1e-6f && std::fabs(a.y-b.y)<1e-6f && std::fabs(a.z-b.z)<1e-6f;}
int main(){
    float pixels[4*2*3];uint32_t masks[2*2]{};
    const f3 world{.2f,.3f,.1f},hand{.8f,.4f,.3f};
    for(int y=0;y<2;y++)for(int x=0;x<4;x++){
        f3 v=x<2?world:hand;int i=(y*4+x)*3;pixels[i]=v.x;pixels[i+1]=v.y;pixels[i+2]=v.z;
    }
    Src src;src.c={4,2,pixels};src.d={2,2,masks};
    SrcCam s{&src,0,2,2,.1f,true,.6f};f2 uv{.49f,.5f};
    check(same(worldColorFootprint(s,uv,false),src.c.sample(uv)),"uniform world must keep bilinear exactly");
    masks[1]=masks[3]=32;
    check(!same(src.c.sample(uv),world),"negative control must contain mixed hand color");
    check(same(worldColorFootprint(s,uv,false),world),"upscaled color footprint imported neighboring hand into world");
    check(same(worldColorFootprint(s,uv,true),src.c.sample(uv)),"foreground shading changed");
    s.hero=false;
    check(same(worldColorFootprint(s,uv,false),src.c.sample(uv)),"unknown mask treated nearby wall as hand");
    s.hero=true;
    for(f2 edge : {f2{0,0},f2{0,1},f2{.1f,.5f}})
        check(same(worldColorFootprint(s,edge,false),src.c.sample(edge)),"clamp or exact texel center changed");
    for(auto& m:masks)m=32;
    check(same(worldColorFootprint(s,uv,false),src.c.sample(uv)),"empty world footprint produced black/NaN");
    // A world seed in the middle depth cell can round to the adjacent hand
    // texel on any side. The prior snap left the gather with 100% hand color.
    uint32_t border[9]={32,32,32,32,0,32,32,32,32};
    float grid[5*5*3]{};
    for(int i=0;i<25;i++) {
        const f3 v=i==12?world:hand;
        grid[3*i]=v.x;grid[3*i+1]=v.y;grid[3*i+2]=v.z;
    }
    src.c={5,5,grid};src.d={3,3,border};s.dw=s.dh=3;
    int rescued=0;
    for(float u:{.34f,.50f,.66f})for(float v:{.34f,.50f,.66f}){
        f2 seed{u,v};
        check(!fgOf(s,int(u*3),int(v*3)),"fixture must have a valid world seed");
        f2 snapped=worldFillUV(s,seed,false);
        if(!same(worldColorFootprint(s,snapped,false),world))rescued++;
        check(same(worldColorFootprint(s,worldFillUV(s,seed,true),false),world),"world fill snapped into a hand");
        s.hero=false;
        check(same(src.c.sample(worldFillUV(s,seed,true)),src.c.sample(snapped)),"unknown mask changed fill");
        s.hero=true;
    }
    check(rescued==8,"negative control must expose four edge and four corner leaks");
    std::puts("PASS: world/hand color footprints, eight leaked fill cases, unequal resolutions, foreground, unknown mask, clamp and empty footprint");
}

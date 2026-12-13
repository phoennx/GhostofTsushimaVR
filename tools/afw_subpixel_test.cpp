#include "../mod/src/afwseed.h"
#include <cassert>
#include <cstdio>
using namespace afwseed;
int main(){
    constexpr int W=64,H=64;
    float k[88]{};
    for(int c=0;c<3;++c){float *p=k+20*c;p[3]=.1f;p[4]=p[9]=p[14]=1;p[16]=-1;p[17]=1;p[18]=1;p[19]=-1;}
    for(int i=60;i<68;++i) k[i]=W;
    std::vector<u32> depth(W*H,asU(.025f)&~63u);
    Src src{};src.d={W,H,depth.data()};
    SrcCam cam{&src,0,W,H,.1f,true,.6f};
    const f2 t{32.5f/W,32.5f/H};
    auto run=[&](float x,float y,bool edge=true){
        return refine(K{k},cam,t,{t.x+x/W,t.y+y/H},W,H,3,1.5f,.5f,nullptr,edge);
    };
    float before=0,after=0;
    for(int x=-4;x<=4;++x)for(int y=-4;y<=4;++y) {
        if(x*x+y*y>25)continue;
        auto c=run(.1f*x,.1f*y);
        assert(c.ok && !c.fg);
        before+=hypotf(c.su.x-t.x,c.su.y-t.y)*W;
        after+=hypotf(c.colorUV.x-t.x,c.colorUV.y-t.y)*W;
    }
    assert(before>10 && after<.001f);
    auto same=[](Cand c){return c.su.x==c.colorUV.x && c.su.y==c.colorUV.y;};
    assert(same(run(.3f,.1f,false)));
    depth[32*W+31]|=32u;
    assert(same(run(.3f,.1f)));
    depth[32*W+32]|=32u;
    assert(same(run(.3f,.1f)));
    printf("Flat world patch summed sampling error %.6f -> %.6f px, hand and edge controls passed\n",before,after);
}

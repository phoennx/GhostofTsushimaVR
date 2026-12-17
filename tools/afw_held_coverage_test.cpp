// AFW3. Stable same-eye AA must survive the world rim filter. The
// source's raw hand mask is one bit, so the resolved color just outside
// that mask can still contain legitimate arm coverage.
#include "../mod/src/afwseed.h"
#include <cassert>
#include <cstdio>
using namespace afwseed;

int main() {
    constexpr int W=128,H=32;
    int tests=0;
    for (int dw : {W, W*2/3}) for (int side : {-1,1}) {
        constexpr int cy=H/2;
        const int j=W/2+(side<0?-1:0), p=cy*W+j;
        float k[88]{};
        for(int c=0;c<3;++c){
            float *a=k+20*c;
            a[3]=.1f; a[4]=a[9]=a[14]=1;
            a[16]=-1; a[17]=1; a[18]=.25f; a[19]=-.25f;
        }
        k[0]=side*.064f;
        k[60]=W;k[61]=H;
        for(int i=62;i<68;i++)k[i]=(i&1)?H:dw;
        k[70]=1;k[78]=1;
        std::vector<float> color(W*H*3,.1f);
        std::vector<u32> za(dw*H,asU(.1f/10.f)&~63u),zb=za;
        for(int y=0;y<H;y++) {
            for(int x=0;x<W;x++)
                color[3*(y*W+x)]=x==j?.45f:side*(2*x+1-W)<0?.9f:.1f;
            for(int x=0;x<dw;x++)if(side*(2*x+1-dw)<0)
                zb[y*dw+x]=(asU(.1f/.5f)&~63u)|32u;
        }
        Src a{{W,H,color.data()},{dw,H,za.data()}}, b{{W,H,color.data()},{dw,H,zb.data()}};
        GripT g{};g.mask=3;g.q[0][3]=g.q[1][3]=1;g.reach=1.2f;
        SCfg cfg; cfg.worldColorFootprint=cfg.heldMoveBit=cfg.handsStill=true;cfg.early=.5f;
        auto check=[&](bool keep){
            Out o;SStats st;warpS(k,a,b,true,true,cfg,o,st,nullptr,0,&g);
            ++tests;
            if(o.src[p]!=1 || fabsf(o.c[3*p]-(keep?.45f:.1f))>.0001f){
                std::fprintf(stderr,"case %d dw %d side %d keep %d cls %d r=%f z=%f\n",
                    tests,dw,side,int(keep),int(o.src[p]),o.c[3*p],o.d[p]);
                std::exit(1);
            }
        };
        check(true);
        cfg.handsStill=false;check(false);cfg.handsStill=true;
        cfg.heldMoveBit=false;check(false);cfg.heldMoveBit=true;
        g.mask=1;check(false);g.mask=3;
        g.b[0][0]=.003f;check(false);g.b[0][0]=0;
        g.q[1][0]=.0015f;check(false);g.q[1][0]=0;
        for(auto& z:zb)if(z&32u)z|=16u;
        check(false);
    }
    printf("AFW held coverage: %d cases passed\n",tests);
}

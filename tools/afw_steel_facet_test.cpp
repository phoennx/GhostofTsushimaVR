// A steel facet crossing the 1.5% near-depth threshold should retain
// this eye's light and the chosen foreground Z. Exercise both eyes,
// fractional guide phases, invalid history and mixed ownership tiles.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;
using namespace afwseed;

int main() {
    constexpr int W=120,H=72,x=W/2,y=H/2;
    constexpr float z=.30f,nearM=.08f;
    int passed=0,total=0;
    for(int scale:{6,4,3})for(int eye:{-1,1})for(float jitter:{-.375f,.25f})
    for(int mode=0;mode<25;++mode) {
        const int dw=W*scale/6,dh=H*scale/6;
        const float hz=z*(mode==1?1.0215f:mode==2?1.028f:1.0165f);
        float k[88]{};
        for(int i=0;i<3;++i) {
            float* p=k+20*i;
            p[0]=i==0?.064f*eye:0.f;
            p[3]=nearM;p[4]=p[9]=p[14]=1;
            p[16]=-1;p[17]=1;p[18]=float(H)/W;p[19]=-p[18];
        }
        k[11]=jitter/dw;k[15]=.17f/dh;k[31]=-jitter/dw;k[35]=-.28f/dh;
        if(mode==14 || mode==22)k[20]=(mode==14?.003f:.002f)*eye;
        k[60]=W;k[61]=H;k[62]=1.f/W;k[63]=1.f/H;
        k[64]=k[66]=dw;k[65]=k[67]=dh;
        k[68]=.03f;k[70]=1;k[71]=128;k[75]=1;k[78]=1;k[83]=1;k[84]=.53f;
        auto bits=[](float d,u32 tag){return (asU(nearM/d)&~63u)|tag;};
        std::vector<u32> da(dw*dh,bits(z,mode==9?3:1)),db(dw*dh,bits(hz,mode==10?5:1));
        const int ay=int(((y+.5f)/H+k[15])*dh),hy=int(((y+.5f)/H+k[35])*dh);
        const int ax=int(((x+.5f)/W-.5f*k[0]/z+k[11])*dw),hx=int(((x+.5f)/W+k[31])*dw);
        if(mode==7)da[(ay+1)*dw+ax+1]=bits(z,33);
        if(mode==8)db[(hy+1)*dw+hx+1]=bits(hz,17);
        if(mode==11)db[(hy+1)*dw+hx+1]=bits(.28f,1);
        if(mode==12)da[(ay+1)*dw+ax+1]=bits(.28f,1);
        if(mode==13)db[(hy+1)*dw+hx+1]=0;
        if(mode==24)db[(hy+1)*dw+hx+1]=bits(hz,49);
        const float fresh=mode==23?.1f:.8f,held=mode==23?.8f:.1f;
        std::vector<float> a(W*H*3,fresh),b(W*H*3,held);
        Src A{{W,H,a.data()},{dw,dh,da.data()}},B{{W,H,b.data()},{dw,dh,db.data()}};
        GripT grips{};grips.mask=3;grips.q[0][3]=grips.q[1][3]=1;grips.reach=1.2f;
        afw_surface::Pair p{};p.tip[3]=3;p.j[0].h[3]=41.5f;
        auto& blade=p.j[3];
        blade.f[3]=mode==15?0.f:1.f;blade.q[3]=1;
        blade.f[2]=blade.h[2]=p.tip[2]=-z;
        blade.f[0]=blade.h[0]=-.25f;p.tip[0]=.25f;
        if(mode==3 || mode==4)blade.h[0]+=mode==3?.003f:.005f;
        if(mode==5)blade.q[0]=.003f;
        if(mode==6)blade.f[1]=blade.h[1]=p.tip[1]=.08f;
        SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;cfg.heldMoveBit=true;
        cfg.ownership=mode==21?0:8;cfg.handsStill=mode!=16;
        if(mode==17)cfg.disabled|=afw_live::TransparentFresh;
        if(mode==18)cfg.disabled|=afw_live::WorldColorFootprint;
        if(mode==19)cfg.disabled|=afw_live::MovingWorld;
        if(mode==20)cfg.disabled|=afw_live::ThinWorld;
        cfg.material=&p;cfg.surfaceAgeMs=41.5f;cfg.early=.5f;g_trComp=1;
        Out out;SStats stats;PixelProbe probe{x,y,1,1,1};
        warpS(k,A,B,true,true,cfg,out,stats,nullptr,0,&grips,&probe);
        const auto& r=probe.samples[0];
        const int i=y*W+x;
        const float expected=mode==0 || mode==22 || mode==23 ? held :
                             mode==1 || mode==3 ? .5f*(held+fresh) : fresh;
        bool ok=r.rule==2 && r.freshNearer && !r.heldStale && fabsf(out.d[i]-nearM/z)<.00001f;
        for(int j=0;j<3;++j)ok=ok && fabsf(out.c[3*i+j]-expected)<.003f;
        if(!ok && total-passed<16)printf("scale%d eye%d mode%d y%.3f expect%.3f f%.5f h%.5f rule%d stale%d\n",
             scale,eye,mode,out.c[3*i],expected,r.fresh.tz,r.held.tz,r.rule,r.heldStale);
        ++total;passed+=ok;
    }
    printf("AFW stationary blade faces %d/%d scenes passed\n",passed,total);
    return passed!=total;
}

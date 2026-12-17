// Current rendered ray through an animated elbow on a climbing pose.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwseed;
int main() {
    constexpr int W=160,H=48;
    int count=0;
    for(int sign:{-1,1})for(int dw:{108,W})for(int phase:{-1,0,1})
    for(int hz:{60,72,80,90,100,120,144,165})for(int ticks:{1,3}) {
        float kk[88]{};
        for(int c=0;c<3;c++) {
            float *a=kk+c*20;
            a[3]=.1f;a[4]=1;a[9]=a[14]=.8f;a[10]=.6f;a[13]=-.6f;
            a[16]=-1;a[17]=1;a[18]=.3f;a[19]=-.3f;
        }
        kk[0]=.064f*sign;
        kk[60]=W;kk[61]=H;
        for(int j=62;j<68;++j)kk[j]=(j&1)?H:dw;
        kk[75]=1.f;kk[78]=1.f;
        K k{kk};
        auto raw=[](float z,u32 bits){return (asU(.1f/z)&~63u)|bits;};
        std::vector<u32> b(dw*H,raw(.15f,48));
        Src hb{{W,H,nullptr},{dw,H,b.data()}};
        SrcCam B{&hb,CB_,dw,H,.1f,true,.6f};
        B.jitter={-.38f*phase/dw,.38f*phase/H};
        afw_surface::Pair pair{};
        SCfg cfg;cfg.ownership=8;cfg.material=&pair;
        auto& arm=pair.j[sign>0?5:4];
        pair.j[sign>0?4:5].f[0]=-.5f*sign;
        arm.q[3]=1;
        arm.f[0]=.10f*sign;arm.f[1]=-.09f;arm.f[2]=-.12f;arm.f[3]=1;
        float shift=.10f*ticks/hz;
        arm.h[0]=arm.f[0]+shift;arm.h[1]=arm.f[1];arm.h[2]=arm.f[2];
        pair.tip[3]=float(ticks);
        pair.j[0].h[3]=float(1000*ticks)/hz;pair.j[1].h[3]=1.f;
        Cand h;h.ok=h.fg=h.have=true;h.err=0;h.su={.5f,.5f};h.tz=h.sz=.15f;
        auto test=[&](bool want) {
            ++count;f2 uv{};float z;
            bool ok=recoverElbow(k,B,cfg,{.5f,.5f},h,uv,z);
            if(ok!=want || (ok && (fabsf(z-.15f)>.0001f || fabsf(uv.x-(.5f+shift/.3f))>.0001f))){
                std::fprintf(stderr,"elbow case %d ok=%d z=%.5f\n",count,int(ok),z);
                std::exit(1);
            }
        };
        test(true);pair.j[0].h[3]=50.01f;test(false);
        pair.j[0].h[3]=20.f;test(true);
        arm.f[3]=0;test(false);arm.f[3]=1;
        arm.q[0]=.03f;test(false);arm.q[0]=0;
        arm.h[1]+=.013f;test(false);arm.h[1]=arm.f[1];
        pair.j[1].h[3]=0;test(false);pair.j[1].h[3]=1;
        for(auto tag:{0u,16u,32u,49u}) {
            std::fill(b.begin(),b.end(),raw(.15f,tag));test(false);
        }
        std::fill(b.begin(),b.end(),raw(.24f,48));test(false);
        std::fill(b.begin(),b.end(),raw(.15f,48));
        kk[20]=.005f;test(false);kk[20]=0;
        cfg.ownership=0;test(false);
    }
    std::printf("%d AFW animated elbow checks passed\n",count);
}

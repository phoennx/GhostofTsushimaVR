// A stationary, tracked blade may move less than one millimetre
// between measurements. Verify the temporal response at several
// guide sizes, cadences, directions and ownership boundaries.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;
using namespace afwseed;
int main() {
    int tests=0,failed=0;
    auto check=[&](bool ok,const char* label){
        if(!ok && failed++<8)std::printf("FAIL %s %d\n",label,tests);
        ++tests;
    };
    for(int width:{1520,2274,2696,3456}) for(int div:{1,2}) for(float sign:{1.f,-1.f}) {
        int dw=width/div,dh=48;
        constexpr float nearM=.08f,z=.50f;
        float values[88]{};K k{values};
        for(int i=0;i<3;++i) {
            auto c=values+20*i;c[3]=nearM;c[4]=c[9]=c[14]=1;
            c[16]=-1;c[17]=1;c[18]=1;c[19]=-1;
        }
        values[60]=values[61]=float(width);values[62]=values[63]=1.f/width;
        values[64]=values[66]=float(dw);values[65]=values[67]=float(dh);
        values[68]=.03f;values[70]=1;values[71]=128;values[75]=1;values[78]=1;values[83]=1;
        auto bits=[](float m,u32 tag){return (asU(nearM/m)&~63u)|tag;};
        std::vector<u32> a(dw*dh,bits(z,1)),b(dw*dh,bits(z,1));
        Src A{{},{dw,dh,a.data()}},B{{},{dw,dh,b.data()}};
        GripT g{};g.mask=3;
        SrcCam F{&A,CA_,dw,dh,nearM,true,.6f},H{&B,CB_,dw,dh,nearM,true,.6f};H.g=&g;
        F.jitter={-.2f/dw,.2f/dh};H.jitter={.2f/dw,-.2f/dh};
        afw_surface::Pair p{};p.tip[3]=1;p.j[0].h[3]=14;
        auto& blade=p.j[3];blade.q[3]=blade.f[3]=1;
        blade.f[2]=blade.h[2]=p.tip[2]=-z;
        blade.f[0]=blade.h[0]=-.25f;p.tip[0]=.25f;
        Cand f{};f.ok=true;f.su={.5f,.5f};f.err=0;
        f.tz=f.sz=z;
        // A nearby wall would give a spurious tracked shift. Keep the
        // depth support local to this strip when testing the motion gate.
        std::fill(b.begin(),b.end(),bits(8.f,0));
        for(int y=0;y<dh;++y)for(int x=dw/2-8;x<=dw/2+8;++x)b[x+y*dw]=bits(z,1);
        auto strength=[&](float mm,bool still){
            blade.h[0]=blade.f[0]+sign*mm*.001f;
            float w=-1;f2 uv{};
            return lighting(k,F,H,f,p,still,true,uv,w)?w:-1.f;
        };
        p.j[0].h[3]=42.f;p.tip[3]=3;
        check(strength(.6f,true)==0.f,"fractional drift");
        check(strength(.6f,false)>0.f,"moving hand control");
        check(strength(1.6f,true)>.99f,"real motion");
        values[40]=.001f;check(strength(.6f,true)>0.f,"head movement");values[40]=0;
        values[52]=.001f;check(strength(.6f,true)>0.f,"head turn");values[52]=0;
        blade.q[2]=.0003f;check(strength(.6f,true)>0.f,"wrist turn");blade.q[2]=0;
        for(float ms:{0.f,10.f,13.889f,16.667f,20.f,24.f,33.333f,41.667f,50.f,51.f}) {
            p.j[0].h[3]=ms;
            for(float mm:{.4f,.6f,.75f,.9f,1.f,1.2f,1.45f,1.6f}) {
                const float baseline=strength(mm,false)/.875f;
                float u=(mm*mm-.000324f*ms*ms)/(.000352f*std::max(ms*ms,1.f));
                u=std::max(0.f,std::min(1.f,u));
                const float expect=baseline*(ms>0 && ms<=50?u*u*(3.f-2.f*u):1.f);
                check(baseline>0 && fabsf(strength(mm,true)-expect)<.0002f,"cadence");
            }
        }
        p.j[0].h[3]=42.f;
        const int fi=F.dx(.5f)+dw*F.dy(.5f);
        for(u32 tag:{4u,7u,32u,33u,48u,49u,63u}) {
            a[fi]=bits(z,tag);
            check(strength(.6f,true)<0.f,"foreign ownership");
            a[fi]=bits(z,1);
        }
        blade.f[3]=0;check(strength(.6f,true)<0.f,"untracked");blade.f[3]=1;
        std::fill(b.begin(),b.end(),bits(8.f,0));
        check(strength(.6f,true)<0.f,"unmatched depth");
        std::fill(b.begin(),b.end(),bits(z,1));
        check(strength(.6f,true)<0.f,"flat wall");
    }
    std::printf("AFW settled steel %d/%d cases passed\n",tests-failed,tests);
    return failed!=0;
}

// One shoulder projects beyond the other eye's horizontal edge.
// A crossing arm, moving chest or uncertain age must keep fresh shading.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;
using namespace afwseed;
int main() {
    int count=0,failed=0;
    for(int width:{120,1920,2696,3456}) for(int side:{-1,1}) for(int divisor:{1,2}) {
        constexpr float nearM=.08f,z=.12f;
        const int dw=width/divisor,dh=24;
        float raw[88]{};
        K k{raw};
        for(int i=0;i<3;i++) {
            float* r=raw+20*i;
            r[3]=nearM;r[4]=r[9]=r[14]=1;
            r[16]=-1;r[17]=1;r[18]=1;r[19]=-1;
        }
        raw[0]=-.064f*side;raw[60]=raw[61]=width;raw[75]=1;
        auto bits=[](float d,u32 tag){return (asU(nearM/d)&~63u)|tag;};
        std::vector<u32> a(dw*dh,bits(.20f,33)),b(dw*dh,bits(z,48));
        Src A{{},{dw,dh,a.data()}},B{{},{dw,dh,b.data()}};
        GripT grip{};grip.mask=3;
        SrcCam F{&A,CA_,dw,dh,nearM,true,.6f},H{&B,CB_,dw,dh,nearM,true,.6f};H.g=&grip;
        F.jitter={-.31f/dw,.22f/dh};H.jitter={.24f/dw,-.19f/dh};
        afw_surface::Pair p{};p.tip[3]=1;p.j[0].h[3]=11;
        auto place=[&](int i,f3 pt) {
            auto& j=p.j[i];
            j.f[0]=j.h[0]=pt.x;j.f[1]=j.h[1]=pt.y;j.f[2]=j.h[2]=pt.z;
            j.f[3]=j.q[3]=1;
        };
        const f2 uv{.5f+.29f*side,.5f};
        const f3 pt=ray(k,CB_,uv)*z;
        place(2,pt-f3{.10f,.26f,.12f});
        for(int i:{0,1}) {
            place(i,{i?.40f:-.40f,-.15f,-.40f});
            place(i+4,{i?.37f:-.37f,-.26f,-.25f});
        }
        SCfg cfg;cfg.material=&p;cfg.handsStill=true;
        Cand f{},h{};f.fg=h.fg=f.ok=h.ok=true;f.err=h.err=0;
        f.su={uv.x+.16f*side,uv.y};h.su=uv;f.sz=f.tz=.20f;h.sz=h.tz=z;
        const int ai=F.dx(f.su.x)+dw*F.dy(f.su.y),bi=H.dx(h.su.x)+dw*H.dy(h.su.y);
        auto valid=[&]{return stillPlate(k,F,H,cfg,f,h,uv);};
        auto check=[&](bool good,const char* what) {
            ++count;
            if(!good && failed++<6)std::printf("FAIL %s width%d side%d divisor%d\n",what,width,side,divisor);
        };
        for(u32 tag:{0u,1u,16u,17u,32u,33u,34u,48u,49u}) {
            a[ai]=bits(.20f,tag);
            check(valid()==(tag==32u || tag==33u),"stationary hero coverage");
        }
        a[ai]=bits(.20f,33);
        for(u32 tag:{0u,1u,16u,17u,48u,49u}) {
            b[bi]=bits(z,tag);check(valid()==(tag==48u),"held ownership");
        }
        b[bi]=bits(z,48);
        for(int i:{0,1,4,5}) {
            const auto save=p.j[i];
            place(i,pt);check(!valid(),"arm crossing");
            p.j[i]=save;p.j[i].f[3]=0;check(!valid(),"missing joint");p.j[i]=save;
        }
        p.j[2].h[0]+=.00035f;check(!valid(),"chest translation");p.j[2].h[0]=p.j[2].f[0];
        p.j[2].q[1]=.002f;check(!valid(),"torso turn");p.j[2].q[1]=0;
        p.tip[3]=2;check(!valid(),"frame gap");p.tip[3]=1;
        cfg.handsStill=false;check(!valid(),"grip motion");cfg.handsStill=true;
        raw[0]=-.032f*side;
        check(!valid(),"moving donor in view");
        f2 u;float depth;
        check(mapToCam(k,pt,CA_,u,depth),"fresh projection");
        const int pi=F.dx(u.x)+dw*F.dy(u.y);
        std::fill(b.begin(),b.end(),bits(z,32));
        for(u32 tag:{0u,16u,17u,32u,33u,48u,49u}) {
            a[pi]=bits(z,tag);
            check(valid()==(tag==32u || tag==33u),"visible ownership");
        }
        a[pi]=bits(z-.012f,32);
        check(!valid(),"visible foreground");
        a[pi]=bits(z+.012f,33);
        check(!valid(),"visible background");
        a[pi]=bits(.20f,33);
        std::fill(b.begin(),b.end(),bits(z,48));
        raw[0]=-.064f*side;
        for(int mask=0;mask<16;mask++) {
            int support=0,off[4]={-dw,dw,-1,1};
            for(int i=0;i<4;i++){
                bool match=(mask&(1<<i))!=0;
                b[bi+off[i]]=bits(z,match?48u:16u);support+=int(match);
            }
            check(valid()==(support>=3),"depth ring");
        }
    }
    std::printf("AFW clipped shoulder checks %d/%d passed\n",count-failed,count);
    return failed!=0;
}

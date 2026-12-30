// Recover a stationary raised rim only when both weakly marked armor
// surfaces are resolved and the historical ray remains registered.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;
using namespace afwseed;
int main() {
    int count=0,failed=0;
    auto check=[&](bool good,const char* what){
        ++count;
        if(!good && failed++<5)std::printf("FAIL %s %d\n",what,count);
    };
    for(int width:{120,2274,2696,3456}) for(float sign:{-1.f,1.f})for(int divisor:{1,2}) {
        constexpr float n=.08f,z=.26f;
        const int dw=width/divisor,dh=24;
        float constants[88]{};K k{constants};
        constants[60]=width;constants[61]=width;constants[75]=1;
        auto bits=[](float distance,u32 tag){return (asU(n/distance)&~63u)|tag;};
        std::vector<u32> a(dw*dh,bits(.285f,33)),b(dw*dh,bits(z,33));
        Src A{{},{dw,dh,a.data()}},B{{},{dw,dh,b.data()}};
        GripT grip{};grip.mask=3;
        SrcCam F{&A,CA_,dw,dh,n,true,.6f},H{&B,CB_,dw,dh,n,true,.6f};H.g=&grip;
        F.jitter={-.31f/dw,.22f/dh};H.jitter={.24f/dw,-.19f/dh};
        afw_surface::Pair p{};p.tip[3]=1;p.j[0].h[3]=11;
        SCfg cfg;cfg.material=&p;cfg.handsStill=true;
        Cand f{},h{};
        f.fg=h.fg=f.ok=h.ok=true;f.su=h.su={.5f,.5f};h.err=f.err=0;
        f.sz=f.tz=.285f;h.sz=h.tz=z;
        auto valid=[&](float offset=0){return stillPlate(k,F,H,cfg,f,h,{.5f+offset*sign/width,.5f});};
        check(valid(),"center");check(valid(.19f),"subpixel");check(!valid(.21f),"view motion");
        const int ai=F.dx(.5f)+dw*F.dy(.5f),bi=H.dx(.5f)+dw*H.dy(.5f);
        for(u32 tag:{0u,1u,16u,17u,32u,34u,48u,49u,63u}){
            a[ai]=bits(.285f,tag);check(!valid(),"fresh mask");a[ai]=bits(.285f,33);
            b[bi]=bits(z,tag);check(!valid(),"held mask");b[bi]=bits(z,33);
        }
        for(int mask=0;mask<16;mask++){
            int support=0;
            const int off[4]={-dw,dw,-1,1};
            for(int j=0;j<4;++j) {
                const bool good=(mask&(1<<j))!=0;
                b[bi+off[j]]=bits(good?z:z-.03f,33u);
                support+=int(good);
            }
            check(valid()==(support>=2),"ring support");
        }
        constants[20]=.00055f;check(!valid(),"translation");constants[20]=0;
        p.tip[3]=2;check(!valid(),"gap");p.tip[3]=1;
        p.j[0].h[3]=36;check(!valid(),"age");p.j[0].h[3]=11;
        p.j[1].h[3]=1;check(!valid(),"native pose");p.j[1].h[3]=0;
        cfg.handsStill=false;check(!valid(),"moving hands");cfg.handsStill=true;
        grip.mask=1;check(!valid(),"one grip");grip.mask=3;
        f.tz=.25f;check(!valid(),"nearer fresh");f.tz=.38f;check(!valid(),"different sheet");
    }
    std::printf("AFW stationary plate checks %d/%d passed\n",count-failed,count);
    return failed!=0;
}

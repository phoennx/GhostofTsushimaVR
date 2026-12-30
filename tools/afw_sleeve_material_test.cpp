// A moving ridge can follow the twist of the sleeve while the elbow
// transform still agrees in depth. Check both directions and both arms.
// Reversing the physical error or matching only one color must veto it.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;
using namespace afwseed;
int main() {
    int count=0,failed=0;
    constexpr int H=24;
    constexpr float z=.25f,n=.08f;
    auto bits=[](float d,u32 tag=48u){return (asU(n/d)&~63u)|tag;};
    for(int W:{960,1536,2880}) for(int scale:{6,4,3}) for(int side:{0,1})
    for(int sign:{1,-1}) for(int flip:{1,-1}) for(int polarity:{1,-1}) {
        float data[88]{};
        const int dw=W*scale/6,dh=H*scale/6;
        for(int i=0;i<3;i++) {
            float* r=data+i*20;
            r[3]=n;r[4]=r[9]=r[14]=1;
            r[16]=-1;r[17]=1;r[18]=float(H)/W;r[19]=-r[18];
        }
        data[60]=W;data[61]=H;data[62]=1.f/W;data[63]=1.f/H;
        data[64]=data[66]=dw;data[65]=data[67]=dh;
        data[70]=data[75]=data[78]=1;
        K k{data};
        afw_surface::Pair pair{};pair.tip[3]=1;pair.j[0].h[3]=10;
        auto& w=pair.j[side];auto& e=pair.j[side+4];
        w.f[3]=e.f[3]=1;
        w.q[1]=.022f*sign;w.q[3]=sqrtf(1.f-w.q[1]*w.q[1]);
        e.q[1]=.01f*sign*flip;e.q[3]=sqrtf(1.f-e.q[1]*e.q[1])*flip;
        w.f[1]=w.h[1]=-.125f;e.f[1]=e.h[1]=.125f;
        w.f[0]=e.f[0]=-.01f;w.f[2]=e.f[2]=-z-.08f;
        const f3 local=qrotS(e.q,{.01f,-.125f,.08f});
        w.h[0]=e.h[0]=-local.x;w.h[2]=e.h[2]=-z-local.z;
        const float dz=.02f*sign*local.x;
        std::vector<u32> da(dw*dh,bits(z)),db(dw*dh,bits(z+dz));
        const float bright=polarity>0?.85f:.15f,dark=1.f-bright;
        std::vector<float> a(3*W*H,dark),b(3*W*H,bright);
        for(int y=0;y<H;y++)for(int x=W/2-1;x<=W/2;x++)for(int ch=0;ch<3;ch++) {
            const int i=3*(y*W+x)+ch;
            a[i]=bright;b[i]=dark;
        }
        Src A{{W,H,a.data()},{dw,dh,da.data()}},B{{W,H,b.data()},{dw,dh,db.data()}};
        GripT g{};g.mask=3;
        SrcCam F{&A,CA_,dw,dh,n,true,.6f},L{&B,CB_,dw,dh,n,true,.6f};L.g=&g;
        F.jitter={-.23f/dw,.17f/dh};L.jitter={.29f/dw,-.13f/dh};
        Cand c{};c.ok=c.fg=true;c.su={.5f,.5f};c.sz=z;c.err=0;
        int hand=-1;float strength=0,turn=0;f2 uv{};
        auto check=[&](bool good,const char* name){
            count++;
            if(!good && failed++<8)std::printf("FAIL %s W%d scale%d arm%d sign%d q%d polarity%d\n",
                name,W,scale,side,sign,flip,polarity);
        };
        check(lighting(k,F,L,c,pair,false,false,uv,strength,false,&turn,&hand) &&
              hand==side && turn>.95f && strength>0,"registered turning sleeve");
        if(hand!=side)continue;
        auto slip=[&]{return sleeveSlip(k,F,L,pair,c,uv,A.c.sample(c.su),B.c.sample(uv),hand);};
        const float gain=slip();
        check(gain>.02f && gain*fabsf(bright-dark)<=12.f/255.f+.00001f,"bounded color correction");
        for(float gap:{0.f,2.f,3.f}){pair.tip[3]=gap;check(slip()==0,"history gap");}pair.tip[3]=1;
        for(float dt:{0.f,35.f,50.f,5.f}){pair.j[0].h[3]=dt;check(slip()==0,"age or rapid spin");}
        pair.j[0].h[3]=10;
        for(u32 tag:{0u,16u,32u,49u,63u}) {
            std::fill(db.begin(),db.end(),bits(z+dz,tag));check(slip()==0,"held ownership");
            std::fill(db.begin(),db.end(),bits(z+dz));
            std::fill(da.begin(),da.end(),bits(z,tag));check(slip()==0,"fresh ownership");
            std::fill(da.begin(),da.end(),bits(z));
        }
        std::fill(db.begin(),db.end(),bits(z-dz));check(slip()==0,"opposite plane residual");
        std::fill(db.begin(),db.end(),bits(z+.01f));check(slip()==0,"held crossing");
        std::fill(db.begin(),db.end(),bits(z+dz));
        std::fill(da.begin(),da.end(),bits(z-.01f));check(slip()==0,"fresh crossing");
        std::fill(da.begin(),da.end(),bits(z));
        const int ax=F.dx(c.su.x),ay=F.dy(c.su.y);
        for(int off:{-1,1,-dw,dw}) {
            auto& q=da[ay*dw+ax+off];const u32 orig=q;
            q=bits(z,16);check(slip()==0,"crossing blade at plane edge");
            q=bits(z*.85f);check(slip()==0,"foreground slope break");
            q=orig;
        }
        auto save=a;
        std::fill(a.begin(),a.end(),bright);check(slip()==0,"one-sided held match");
        std::copy(save.begin(),save.end(),a.begin());
        std::fill(b.begin(),b.end(),dark);check(slip()==0,"one-sided fresh match");
        std::fill(a.begin(),a.end(),bright);check(slip()==0,"persistent stereo highlight");
    }
    std::printf("AFW sleeve material checks %d/%d passed\n",count-failed,count);
    return failed!=0;
}

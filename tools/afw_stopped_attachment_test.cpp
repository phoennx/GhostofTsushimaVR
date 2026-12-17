// An AFW motion flag names the interval before that source. A visible,
// stationary object should not lose its correct same-eye image on settling.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;

static int check(int side,int test) {
    constexpr int W=64,H=32;
    float k[88]{};
    for(int c=0;c<3;c++) {
        float* p=k+20*c;
        p[3]=.1f;p[4]=p[9]=p[14]=1;
        p[16]=-1;p[17]=1;p[18]=1;p[19]=-1;
    }
    k[0]=side*.064f;
    for(int i=60;i<68;i++)k[i]=(i&1)?H:W;
    k[70]=1;k[75]=1;k[78]=1;
    std::vector<float> fresh(W*H*3,0),held(W*H*3,0);
    for(int i=0;i<W*H;i++){fresh[i*3]=1;held[i*3+1]=1;}
    const float depth=test>=34?(test==40?.135f:test==41?.1005f:.124f):test==10?.4f:test>=25?(test==29?.125f:.106f):.18f;
    const float ahead=test==5?depth-.01f:test==6?depth+.006f:depth;
    const unsigned z=asU(.1f/ahead)&~63u,old=asU(.1f/depth)&~63u;
    std::vector<u32> dz(W*H,z|(test==1?16u:test==2?4u:0u));
    std::vector<u32> hz(W*H,old|16u|(test==3?4u:0u));
    if(test>=18) {
        // The fresh eye sees a wall in the target ray and a second
        // surface at the held point's actual projection. The wall
        // cannot be pasted over an attachment behind a nearer hand.
        std::fill(dz.begin(),dz.end(),asU(.1f/1.25f)&~63u);
        const int center=int(W/2+.5f-side*.064f*W/(2*depth));
        float surface=test==19?.17f:test==20?.183f:
                      test==21?.27f:.106f;
        const unsigned flags=test==18?32u:test==19?32u:test==20?5u:
                             test==21?0u:test==22?32u|8u:test==23?16u:0u;
        for(int y=H/2-1;y<=H/2+1;y++)for(int x=center-1;x<=center+1;x++)
            dz[y*W+x]=(asU(.1f/surface)&~63u)|flags;
    }
    if(test>=25) {
        // A thin, marked near-plane cut. The inverse solve lands on the
        // wall, yet the projected point has independent depth support.
        std::fill(dz.begin(),dz.end(),asU(.1f/1.25f)&~63u);
        std::fill(hz.begin(),hz.end(),old|48u|(test==30?8u:0u));
        const int center=int(W/2+.5f-side*.064f*W/(2*depth));
        float surface=test==27?.15f:test==28?depth+.003f:depth+.009f;
        unsigned flags=test==28?0u:32u;
        dz[(H/2)*W+center+(test==26?2:0)]=(asU(.1f/surface)&~63u)|flags;
    }
    if(test>=34) {
        // Dense stereo disparity at the near plane. Reprojecting the
        // held ray into A gives body skin, while the fresh seed
        // independently selects a distant backdrop.
        const int center=int(W/2+.5f-side*.064f*W/(2*depth));
        const unsigned m=test==36?32u:test==37?16u:test==38?56u:48u;
        const float backdrop=test==42?.5f:1.25f;
        const float zA=depth+(test==39?.009f:.006f);
        std::fill(dz.begin(),dz.end(),asU(.1f/backdrop)&~63u);
        std::fill(hz.begin(),hz.end(),old|32u|(test==43?8u:0u));
        dz[(H/2)*W+center+(test==35?2:0)]=(asU(.1f/zA)&~63u)|m;
    }
    Src a{{W,H,fresh.data()},{W,H,dz.data()}},b{{W,H,held.data()},{W,H,hz.data()}};
    afwseed::GripT grips{};grips.mask=3;
    grips.q[0][3]=grips.q[1][3]=1;
    afw_surface::Pair pair{};
    pair.tip[3]=1;pair.j[0].h[3]=20;
    auto& chest=pair.j[2];
    chest.q[3]=chest.f[3]=1;
    chest.f[2]=chest.h[2]=-depth;
    if(test==4 || test==32 || test==44)pair.j[3].f[3]=1;
    if(test==7 || test==31 || test==45)chest.h[0]=.002f;
    if(test==8 || test==46)chest.q[1]=.003f;
    if(test==9 || test==47)chest.f[0]=chest.h[0]=.5f;
    if(test==11)pair.j[0].h[3]=60;
    if(test==12)pair.j[1].h[3]=1;
    if(test==13)chest.f[3]=0;
    if(test==17)k[78]=0;
    afwseed::SCfg cfg;Out out;afwseed::SStats st;
    cfg.material=test==14?nullptr:&pair;cfg.ownership=test==15?0:8;
    cfg.handsStill=test!=16 && test!=33 && test!=48;cfg.heldMoveBit=true;
    afwseed::warpS(k,a,b,true,true,cfg,out,st,nullptr,0,&grips);
    const auto i=3*((H/2)*W+W/2);
    const bool pass=out.c[i+(test==0 || test==18 || test==20 || test==25 || test==26 || test==34)]>.9f;
    if(!pass)std::printf("Failed eye=%d case=%d, red=%.3f green=%.3f\n",side,test,out.c[i],out.c[i+1]);
    return !pass;
}
int main() {
    int bad=0;
    for(int side:{-1,1})for(int test=0;test<=48;test++)bad+=check(side,test);
    std::printf("AFW stopped attachment tests: %d of 98 passed\n",98-bad);
    return bad!=0;
}

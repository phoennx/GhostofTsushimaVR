#include "../mod/src/afwseed.h"
#include <cstdio>
#include <cmath>
using namespace afwref;
int main() {
    constexpr int W=32,H=32; float k[88]{};
    for(int c=0;c<3;c++){float* p=k+20*c;p[3]=.1f;p[4]=p[9]=p[14]=1;p[16]=-1;p[17]=1;p[18]=1;p[19]=-1;}
    for(int i=60;i<68;i++)k[i]=32;k[70]=1;
    std::vector<float> fresh(W*H*3,0),held(W*H*3,0);
    for(int i=0;i<W*H;i++){fresh[i*3]=1;held[i*3+1]=1;}
    constexpr int center=(16*W+16);
    std::vector<u32> dz(W*H),hz(W*H);
    Src a{{W,H,fresh.data()},{W,H,dz.data()}},b{{W,H,held.data()},{W,H,hz.data()}};
    int fail=0,all=0;
    for(bool scene:{false,true})for(int eye:{0,1})for(int test=0;test<(scene?21:18);++test) {
        afwseed::SCfg cfg;Out out,ref;afwseed::SStats st;
        cfg.heldMoveBit=true;
        float z=test==5?.35f:test==6?2.7f:1.f;
        std::fill(dz.begin(),dz.end(),(asU(.1f/z)&~127u)|64u);
        std::fill(hz.begin(),hz.end(),asU(.1f/z)&~127u);
        bool heroA=test!=1,heroB=test!=2;
        k[75]=test==3?0.f:1.f;
        k[11]=k[31]=(eye?-.21f:.21f)/W;
        if(test==4)cfg.heldMoveBit=false;
        if(test==7)cfg.disabled|=afw_live::MovingWorld;
        if(test==8)cfg.disabled|=afw_live::ThinWorld;
        if(test==9)dz[center]|=16u;
        if(test==10)hz[center]|=16u;
        if(test==11)dz[center]|=32u;
        if(test==12)dz[center+W]|=3u;
        if(test==13)hz[center+2]|=1u;
        if(test==14)hz[center+2]|=32u;
        if(test==15)std::fill(hz.begin(),hz.end(),asU(.1f/.98f)&~127u);
        if(test==16)dz[center]&=~64u;
        if(test==17)hz[center+2]=0u;
        afwseed::GripT grips{};
        if(scene) {
            heroA=!heroA;heroB=!heroB;
            for(auto& d:dz)d=(d&~96u) | ((d&64u)>>1);
            if(test==11)dz[center]&=~32u;
            if(test==14)hz[center+2]=asU(.1f/.4f)&~63u;
            if(test==18)grips.mask=1;
            if(test==19)dz[center-1]=asU(.1f/.53f)&~63u;
            if(test==20)hz[center]|=16u;
        }
        k[78]=1;afwseed::warpS(k,a,b,heroA,heroB,cfg,ref,st,nullptr,0,&grips);
        k[78]=scene?3.f:2.f;afwseed::warpS(k,a,b,heroA,heroB,cfg,out,st,nullptr,0,&grips);
        const int j=3*center;
        const bool same=out.src==ref.src && out.d==ref.d;
        bool pass=same && (test==0 ?
             fabsf(ref.c[j])<.001f && fabsf(out.c[j]-.46f)<.001f && fabsf(out.c[j+1]-.54f)<.001f :
             out.c[j]==ref.c[j] && out.c[j+1]==ref.c[j+1]);
        ++all;
        if(!pass){++fail;printf("case %d eye %d same z %d color %g vs %g\n",test,eye,same,out.c[j],ref.c[j]);}
    }
    printf("AFW fine color %d controls, %d failures\n",all,fail);
    return fail?1:0;
}
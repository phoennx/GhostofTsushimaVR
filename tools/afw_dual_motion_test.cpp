#include "../mod/src/afwseed.h"
#include <cstdio>
#include <cmath>
using namespace afwref;
int main() {
    constexpr int W=32,H=32;
    float k[88]{};
    for(int i=0;i<3;i++) {
        float* p=k+i*20;
        p[3]=.1f; p[4]=p[9]=p[14]=1;
        p[16]=-1; p[17]=1; p[18]=1; p[19]=-1;
    }
    for(int i=60;i<68;i++)k[i]=32;
    k[70]=1;
    std::vector<float> fresh(W*H*3),held(W*H*3);
    std::vector<u32> dz(W*H),hz(W*H);
    Src a{{W,H,fresh.data()},{W,H,dz.data()}},b{{W,H,held.data()},{W,H,hz.data()}};
    int fail=0,all=0;
    for(float dir:{-.21f,.21f})for(int trial=0;trial<16;trial++) {
        k[75]=1; k[78]=2;
        k[11]=k[31]=dir/W;
        k[7]=trial==3?200.f:0.f;
        constexpr float strength=.20f;
        const float gap=trial==4?.01f:trial==5?.04f:trial==6?.024f:trial==7?.05525f:.5f;
        const float z=trial==8?.71f:trial==9?1.63f:trial==10?.59f:trial==11?1.9f:1.f;
        const float base=dir<0?.75f:.2f;
        const float next=dir<0?base-gap:base+gap;
        std::fill(fresh.begin(),fresh.end(),next);
        std::fill(held.begin(),held.end(),base);
        const u32 flags=asU(.1f/z)&~127u;
        std::fill(dz.begin(),dz.end(),flags|(trial==1?0u:64u));
        std::fill(hz.begin(),hz.end(),flags|(trial==2?0u:64u));
        if(trial==12)k[78]=1;
        if(trial==13)k[75]=0;
        if(trial==14)hz[(H/2)*W+W/2]|=1u;
        if(trial==15)dz[(H/2+1)*W+W/2]|=32u;
        afwseed::SCfg cfg;cfg.heldMoveBit=true;
        Out out,ref;
        afwseed::SStats st;
        const float m=k[78];
        k[78]=1;
        afwseed::warpS(k,a,b,true,true,cfg,ref,st);
        k[78]=m;
        afwseed::warpS(k,a,b,true,true,cfg,out,st);
        const unsigned j=3*((H/2)*W+W/2);
        const float weight=(trial==1 || trial>=10) ? 0.f :
            (trial==2) ? .46f :
            .46f+strength*std::clamp((gap-.024f)*32.f,0.f,1.f);
        // Both motion marks are present on the PQ case as well. At 200 nits
        // the display gap saturates the bonus. A double-precision neutral
        // ST 2084 reference, with the .8 shoulder, sRGB mix at .66, and
        // inverse conversion, gives these values independent of the helper.
        const float expected=trial==3 ? (dir<0 ? .40692807f : .49658656f) :
                             ref.c[j]+weight*(next-ref.c[j]);
        bool pass=out.d==ref.d && out.src==ref.src;
        for(unsigned c=0;c<3;++c)
            pass=pass && std::abs(out.c[j+c]-expected)<.0001f;
        if(!pass)std::printf("trial %d base %.6f got %.6f weight %.6f\n",trial,ref.c[j],out.c[j],weight);
        fail+=!pass;all++;
    }
    std::printf("%d dual motion color cases, %d failed\n",all,fail);
    return fail?1:0;
}

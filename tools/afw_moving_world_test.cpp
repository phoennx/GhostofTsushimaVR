#include "../mod/src/afwseed.h"
#include <cstdio>
#include <cstring>
using namespace afwref;
int main() {
    constexpr int W=32,H=32; float k[88]{};
    for(int c=0;c<3;c++){float* p=k+20*c;p[3]=.1f;p[4]=p[9]=p[14]=1;p[16]=-1;p[17]=1;p[18]=1;p[19]=-1;}
    for(int i=60;i<68;i++)k[i]=32;k[70]=1;
    std::vector<float> fresh(W*H*3,0),held(W*H*3,0);
    for(int i=0;i<W*H;i++){fresh[i*3]=1;held[i*3+1]=1;}
    float depth=.02f;u32 z;memcpy(&z,&depth,4);z &= ~48u;
    std::vector<u32> dz(W*H,z),hz(W*H,z|16u);
    Src a{{W,H,fresh.data()},{W,H,dz.data()}},b{{W,H,held.data()},{W,H,hz.data()}};
    afwseed::SCfg cfg;Out out;afwseed::SStats st;int fail=0;
    auto run=[&](const char* name,bool mask,bool hero,bool expectFresh){cfg.heldMoveBit=mask;
        afwseed::warpS(k,a,b,hero,hero,cfg,out,st);
        auto i=3*(16*W+16);bool pass=expectFresh?out.c[i]>.9f:out.c[i+1]>.9f;
        printf("%s: %s\n",name,pass?"PASS":"FAIL");fail+=!pass;};
    run("negative control: unmarked history keeps old animation",false,false,false);
    run("moving world uses valid fresh image",true,false,true);
    std::fill(hz.begin(),hz.end(),z);run("static world preserves own-eye shading",true,false,false);
    std::fill(dz.begin(),dz.end(),z|16u);
    run("ignore fresh bit without fresh mask metadata",true,false,false);
    k[78]=1;
    run("ignore fresh bit without held mask metadata",false,false,false);
    run("leading edge moves onto same-depth static history",true,false,true);
    cfg.disabled|=afw_live::MovingWorld;
    run("disabled moving policy preserves static history",true,false,false);
    cfg.disabled&=~afw_live::MovingWorld;
    std::fill(hz.begin(),hz.end(),asU(.025f)&~63u);
    // A real occluder still exists in the fresh 5x3 neighborhood. Without
    // that evidence the separate stale-history rule correctly rejects it.
    dz[16*W+18]=hz[0];
    run("fresh motion behind nearer held occluder stays hidden",true,false,false);
    std::fill(hz.begin(),hz.end(),0u);std::fill(dz.begin(),dz.end(),16u);
    run("sky cannot supply a moving leading edge",true,false,false);
    k[78]=0;std::fill(dz.begin(),dz.end(),z);
    std::fill(hz.begin(),hz.end(),z|16u);run("unknown mask is not interpreted",false,false,false);
    // Held foreground must not be mistaken for independently animated world.
    std::fill(hz.begin(),hz.end(),z|16u|32u);
    cfg.heldMoveBit=false;afwseed::warpS(k,a,b,true,true,cfg,out,st);auto baseline=out.c;
    cfg.heldMoveBit=true;afwseed::warpS(k,a,b,true,true,cfg,out,st);
    bool same=baseline==out.c;printf("held foreground retains existing ladder: %s\n",same?"PASS":"FAIL");fail+=!same;
    // A moving blade can leak a thin silhouette into a distant fresh
    // sample while this eye independently sees clear background.
    cfg.worldColorFootprint=true;cfg.grid=3;cfg.heldMoveBit=true;
    k[75]=k[78]=1;
    constexpr int p=16*W+16;
    auto mark=[](float z,u32 flags){return (asU(.1f/z)&~63u)|flags;};
    for(int off:{-2,2,-2*W,2*W})for(int mode=0;mode<12;++mode) {
        std::fill(dz.begin(),dz.end(),mark(mode==5?12.f:30.f,2));
        std::fill(hz.begin(),hz.end(),mark(42.f,2));
        dz[p+off]=mark(mode==2?.55f:.2f,mode==1?2u:mode==3?50u:mode==4?20u:18u);
        if(mode==6)hz[p+off]=mark(1.4f,2u);
        if(mode==7)hz[p+off]|=16u;
        if(mode==8)hz[p+off]|=32u;
        if(mode==9)hz[p+off]|=4u;
        cfg.heldMoveBit=mode!=10;k[75]=mode==11?0.f:1.f;
        afwseed::warpS(k,a,b,true,true,cfg,out,st);
        const bool ok=(mode==0?out.c[3*p+1]:out.c[3*p])>.9f && fabsf(out.d[p]-asF(dz[p]))<1.e-5f;
        if(!ok)printf("rim mode %d off %d RGB %.2f %.2f D %.5g expected %.5g\n",mode,off,out.c[3*p],out.c[3*p+1],out.d[p],asF(dz[p]));
        fail+=!ok;
    }
    return fail?1:0;
}

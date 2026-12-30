// AFW. A rejected sheath test must not erase a deferred body sample.
#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>
#include "../mod/src/afwseed.h"
using namespace afwseed;
static constexpr int N=32;
static void check(bool armed, bool sheath, bool world, float age) {
    float kk[88]{};
    for(int cam : {CA_,CB_,CD_}) {
        int p=20*cam;
        kk[p+3]=.1f;
        kk[p+4]=1;kk[p+9]=.8f;kk[p+10]=.6f;
        kk[p+13]=-.6f;kk[p+14]=.8f;
        kk[p+16]=-1;kk[p+17]=1;kk[p+18]=1;kk[p+19]=-1;
    }
    kk[60]=kk[61]=N;kk[62]=kk[63]=N/2;
    for(int i=64;i<=67;i++) kk[i]=N;
    kk[75]=1;kk[78]=2;kk[83]=1;
    K k{kk};
    const uint32_t texel=(asU(.1f/2.f)&~63u)|(world?0u:32u);
    GripT g{};g.mask=3;g.reach=1.2f;
    for(int side=0;side<2;side++){
        g.a[side][0]=g.b[side][0]=(side?1.f:-1.f)*.5f;
        g.q[side][3]=1.f;
    }
    afw_surface::Pair mat{};
    mat.j[0].h[3]=age;mat.j[3].f[3]=armed;mat.j[3].h[3]=sheath;
    SCfg cfg{};cfg.material=&mat;cfg.ownership=12;cfg.heldMoveBit=true;cfg.surfaceAgeMs=age;
    std::vector<float> fresh(N*N*3,.35f),held(N*N*3,.62f);
    std::vector<uint32_t> depth(N*N,texel);
    held[0]=1;held[1]=0;held[2]=1;
    Src a{{N,N,fresh.data()},{N,N,depth.data()}},b{{N,N,held.data()},{N,N,depth.data()}};
    SrcCam F{&a,CA_,N,N,.1f,true,.6f},H{&b,CB_,N,N,.1f,true,.6f,nullptr,0,&g};
    float gap=0,bodyZ=0;bool fg=false,fringe=false,recent=false;f2 uv{};
    Cand f;f.ok=f.have=true;f.fg=!world;f.sz=f.tz=2;f.err=0;f.su={.5f,.5f};
    const f2 t{.5f,.5f};
    assert(!body(k,F,H,cfg,t,f,gap,uv,bodyZ,fg,&fringe,&recent));
    assert(fringe==(!world&&age>0&&age<=34));
    if(fringe) {
        assert(fg && !recent && bodyZ>1.99f && bodyZ<2.01f && std::abs(uv.x-.5f)<.0001f && std::abs(uv.y-.5f)<.0001f);
        auto uv0=uv;auto z0=bodyZ;
        assert(!parked(k,F,H,cfg,t,f,uv,bodyZ));
        assert(uv.x==uv0.x && uv.y==uv0.y && bodyZ==z0);
    }
    if(!world && fringe) {
        SStats st{};
        Out o{};
        warpS(kk,a,b,true,true,cfg,o,st,nullptr,0,&g);
        size_t index=N*(N/2)+N/2;
        assert(o.src[index]==4);
        assert(o.d[index]>.0495f && o.d[index]<.0505f);
        for(int k=0;k<3;k++)assert(std::abs(o.c[index*3+k]-.62f)<.0001f);
    }
}
int main(){
    for(bool a:{false,true}) for(bool m:{false,true}) for(bool w:{false,true}) for(float age:{22.f,34.f,std::nextafter(34.f,35.f)})check(a,m,w,age);
    std::cout<<"AFW parked-grip ownership passed\n";
}

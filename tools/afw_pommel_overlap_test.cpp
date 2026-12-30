// A nearer section of a parked grip hides the projected pommel in
// the other eye. The target eye still sees the pommel over armor.
#if __has_include("../mod/src/afwseed.h")
#include "../mod/src/afwseed.h"
#else
#include "afwseed.h"
#endif
#include <cstdio>
using namespace afwref;
using namespace afwseed;

int main() {
    constexpr int w=240,h=144;
    constexpr float nearZ=.1f,z=.235f;
    auto bits=[](float d,u32 tag){return (asU(.1f/d)&~63u)|tag;};
    int tests=0,failures=0;
    for(int side:{-1,1})for(int phase:{-1,0,1}) {
        float v[88]{};
        for(int i:{0,20,40}) {
            float* q=v+i;
            q[3]=nearZ;q[4]=1;q[9]=q[14]=.6f;q[10]=.8f;q[13]=-.8f;
            q[16]=q[19]=-1;q[17]=q[18]=1;
        }
        for(int i=60;i<68;++i)v[i]=float(i%2?h:w);
        v[0]=.064f*side;v[75]=v[78]=1;
        K k{v};
        std::vector<u32> da(w*h,bits(.18f,16u)),db(w*h,bits(z,1u));
        Src a{{},{w,h,da.data()}},b{{},{w,h,db.data()}};
        SrcCam F{&a,CA_,w,h,nearZ,true,.6f},H{&b,CB_,w,h,nearZ,true,.6f};
        F.jitter={phase*.34f/w,-phase*.21f/h};
        H.jitter={-phase*.35f/w,phase*.41f/h};
        afw_surface::Pair pair{};
        SCfg cfg;cfg.grid=3;cfg.ownership=12;cfg.material=&pair;
        cfg.handsStill=cfg.heldMoveBit=true;
        pair.j[0].h[3]=14;pair.j[1].f[3]=1;
        auto& j=pair.j[3];j.f[3]=j.q[3]=pair.tip[3]=1;
        const f2 target{.5f,.5f};
        const f3 p=rotR(k,CD_,ray(k,CD_,target))*z;
        auto mount=[&](float u,float r){
            j.f[0]=j.h[0]=p.x-u*.765f;j.f[1]=j.h[1]=p.y-r;
            j.f[2]=j.h[2]=p.z;
            pair.tip[0]=j.f[0]+.765f;pair.tip[1]=j.f[1];pair.tip[2]=p.z;
        };
        mount(-.30f,.060f);
        Cand f{},g{};f.have=f.ok=f.fg=g.have=g.ok=true;
        f.err=g.err=0;g.sz=g.tz=z;g.su=target;f.sz=f.tz=.328f;
        f.su=proj(k,CA_,{-v[0],0,-f.sz});
        const int back=F.dx(f.su.x)+F.dy(f.su.y)*w;
        const f2 uv=proj(k,CA_,{-v[0],0,-z});
        const int front=F.dx(uv.x)+F.dy(uv.y)*w;
        da[back]=bits(f.sz,33u);
        bool stale=false;
        auto check=[&](bool want,const char* reason) {
            float d=0;f2 q{};
            bool got=attachment(k,F,H,cfg,target,f,g,q,d,stale);
            if(got!=want || (got&&(fabsf(d-z)>.0001f || fabsf(q.x-.5f)*w>.01f || fabsf(q.y-.5f)*h>.01f))) {
                if(failures++<4)std::printf("Unexpected pommel result for %s, side %d, phase %d\n",reason,side,phase);
            }
            ++tests;
        };
        check(true,"nearer wrap");
        da[front]=bits(.18f,1);check(true,"idle wrap");da[front]=bits(.18f,16);
        da[back]=bits(f.sz,32);check(true,"solid sleeve");da[back]=bits(f.sz,33);
        for(u32 tag:{18u,32u,48u}){da[front]=bits(.18f,tag);check(false,"different blocker");}
        for(float d:{.144f,.228f,.275f}){da[front]=bits(d,16);check(false,"unsupported blocker depth");}
        da[front]=bits(.18f,16);
        da[back]=bits(f.sz,49);check(false,"moving sleeve");da[back]=bits(f.sz,33);
        stale=true;check(false,"stale");stale=false;
        cfg.handsStill=false;check(false,"active grip");cfg.handsStill=true;
        pair.j[0].h[3]=25;check(false,"expired pose");pair.j[0].h[3]=14;
        pair.tip[3]=3;check(false,"multiple ticks");pair.tip[3]=1;
        pair.j[1].h[0]=.001f;check(false,"wrist motion");pair.j[1].h[0]=0;
        v[20]=.001f;check(false,"head motion");v[20]=0;
        g.tz=.198f;check(false,"lower depth boundary");g.tz=z;
        g.err=.04f;check(false,"weak history");g.err=0;
        f.tz=.17f;check(false,"arm nearer");f.tz=.328f;
        mount(-.20f,.045f);check(false,"off pommel");
        mount(-.30f,.09f);check(false,"outside grip");
        mount(-.30f,.06f);
        for(u32 tag:{0u,17u,33u}) {
            std::fill(db.begin(),db.end(),bits(z,tag));check(false,"unconfirmed wrap");
        }
    }
    std::printf("AFW pommel overlap %d/%d passed\n",tests-failures,tests);
    return failures!=0;
}

// A moving pommel lost on an ordinary held ray is visible at its
// tracked intersection in both native depth maps.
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
        std::vector<u32> da(w*h,bits(.18f,16u)),db(w*h,bits(z,17u));
        Src a{{},{w,h,da.data()}},b{{},{w,h,db.data()}};
        SrcCam F{&a,CA_,w,h,nearZ,true,.6f},H{&b,CB_,w,h,nearZ,true,.6f};
        F.jitter={phase*.34f/w,-phase*.21f/h};
        H.jitter={-phase*.35f/w,phase*.41f/h};
        afw_surface::Pair pair{};
        SCfg cfg;cfg.grid=3;cfg.ownership=12;cfg.material=&pair;
        cfg.handsStill=cfg.heldMoveBit=true;
        pair.j[0].h[3]=14;pair.j[1].f[3]=1;
        auto& j=pair.j[3];j.f[3]=j.q[3]=pair.tip[3]=1;
        const f2 target{120.5f/w,72.5f/h};
        const f3 p=rotR(k,CD_,ray(k,CD_,target))*z;
        auto mount=[&](float u,float r){
            j.f[0]=j.h[0]=p.x-u*.765f;j.f[1]=j.h[1]=p.y-r;
            j.f[2]=j.h[2]=p.z;
            pair.tip[0]=j.f[0]+.765f;pair.tip[1]=j.f[1];pair.tip[2]=p.z;
        };
        mount(-.30f,.060f);
        Cand f{},g{};f.have=f.ok=f.fg=g.have=g.ok=true;
        f.err=g.err=0;g.sz=g.tz=z;g.su=target;f.sz=f.tz=.328f;
        f.su=proj(k,CA_,ray(k,CD_,target)*f.sz-f3{v[0],0,0});
        const int back=F.dx(f.su.x)+F.dy(f.su.y)*w;
        const f2 uv=proj(k,CA_,ray(k,CD_,target)*z-f3{v[0],0,0});
        const int front=F.dx(uv.x)+F.dy(uv.y)*w;
        da[back]=bits(f.sz,33u);
        bool stale=false;
        auto check=[&](bool want,const char* reason) {
            float d=0;f2 q{};
            bool got=attachment(k,F,H,cfg,target,f,g,q,d,stale);
            if(got!=want || (got&&(fabsf(d-z)>.0001f || fabsf(q.x-target.x)*w>.01f || fabsf(q.y-target.y)*h>.01f))) {
                if(failures++<4)std::printf("Unexpected translating grip result for %s, side %d, phase %d\n",reason,side,phase);
            }
            ++tests;
        };
        cfg.handsStill=false;
        auto translate=[&](float m) {
            mount(-.30f,.060f);
            v[20]=-m;
            pair.j[1].f[0]=m;
            j.h[0]-=m;
        };
        const float step=.004f*side;
        translate(step);
        da[back]=bits(f.sz,49u);
        da[front]=bits(z,17u);
        check(true,"fresh sleeve with measured wrap");
        v[47]=2;check(false,"fresh bars");v[47]=0;
        v[51]=2;check(false,"held bars");v[51]=0;
        v[47]=v[51]=h/2;check(true,"disabled bars");v[47]=v[51]=0;
        v[75]=0;check(false,"coverage unavailable");v[75]=1;
        v[78]=0;check(false,"fresh motion unavailable");v[78]=1;
        cfg.heldMoveBit=false;check(false,"held motion unavailable");cfg.heldMoveBit=true;
        F.hero=false;check(false,"fresh ownership unavailable");F.hero=true;
        H.hero=false;check(false,"held ownership unavailable");H.hero=true;
        g.fg=true;check(false,"held foreground owns the pixel");g.fg=false;
        g.have=false;check(false,"no measured held point");g.have=true;
        pair.j[1].h[3]=1;check(false,"native pose");pair.j[1].h[3]=0;
        f.tz=.270f;g.tz=.300f;check(false,"nearer fresh point");g.tz=z;f.tz=.328f;
        da[front]=bits(z+.0015f,16);check(true,"measured neighboring depth");
        translate(.013f*side);
        pair.tip[3]=3;pair.j[0].h[3]=42;
        check(true,"older held but current witness");
        f.ok=f.fg=g.ok=false;check(true,"unresolved moving grip");
        g.ok=stale=true;check(true,"stale world fallback");
        stale=false;f.ok=f.fg=true;
        translate(step);pair.tip[3]=1;pair.j[0].h[3]=14;
        for(float d:{.175f,.230f,.238f,.287f,.341f}) {
            da[front]=bits(d,17);check(false,"different layer");
        }
        for(u32 tag:{0u,1u,18u,32u,33u,48u,49u}) {
            da[front]=bits(z,tag);check(false,"other projection is not the moving grip");
        }
        da[front]=bits(z,17);
        for(u32 tag:{0u,1u,18u,32u,33u,48u,49u}) {
            std::fill(db.begin(),db.end(),bits(z,tag));check(false,"held arm or untracked");
        }
        std::fill(db.begin(),db.end(),bits(z,17));
        translate(0);check(false,"no motion");
        translate(.021f*side);check(false,"excessive motion");
        translate(step);v[20]=0;check(false,"camera not following");
        translate(step);pair.j[1].f[0]=0;check(false,"wrist not following");
        translate(step);j.q[0]=.002f;check(false,"grip rotating");j.q[0]=0;
        pair.tip[3]=2;check(false,"wrong cadence");pair.tip[3]=1;
        pair.j[0].h[3]=49;check(false,"expired");pair.j[0].h[3]=14;
        pair.j[1].f[3]=0;check(false,"untracked wrist");pair.j[1].f[3]=1;
        cfg.ownership=8;check(false,"mixed ownership");cfg.ownership=12;
        f.tz=.20f;check(false,"nearer sleeve");f.tz=.328f;
        g.sz=.254f;check(false,"inconsistent held depth");g.sz=z;
        translate(step);j.f[1]-=.02f;j.h[1]-=.02f;pair.tip[1]-=.02f;
        check(false,"beyond grip radius");
    }
    std::printf("AFW translating grip %d/%d passed\n",tests-failures,tests);
    return failures!=0;
}

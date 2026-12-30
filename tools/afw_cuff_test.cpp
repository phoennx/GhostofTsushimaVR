// The moving cuff can color a failed fill only at a two-eye depth boundary.
#include "../mod/src/afwseed.h"
#include <cstdio>
#include <cstdlib>
using namespace afwref;
using namespace afwseed;

int main() {
    constexpr int W=64,m=32*W+32;
    auto mask=[](float z,u32 bits){return (asU(.1f/z)&~63u)|bits;};
    auto peak=[](f3 a){return std::max({fabsf(a.x),fabsf(a.y),fabsf(a.z)});};
    float raw[128]{};
    for(int i=0;i<3;i++) {
        float* p=raw+20*i;
        p[3]=.1f;p[4]=p[9]=p[14]=1;
        p[16]=p[19]=-1;p[17]=p[18]=1;
    }
    raw[20]=.002f;
    K k{raw};
    std::vector<u32> da(W*W,mask(2,1)),db=da;
    std::vector<float> rgb(W*W*3,.45f);
    Src a{{W,W,nullptr},{W,W,da.data()}},b{{W,W,rgb.data()},{W,W,db.data()}};
    SrcCam F{&a,CA_,W,W,.1f,true,.6f},H{&b,CB_,W,W,.1f,true,.6f};
    int n=0;
    for(int w:{0,1})for(float z:{.31f,.38f,.47f})for(int offset:{1,-1,W,-W}) {
        afw_surface::Pair p{};
        p.tip[3]=1;p.j[0].h[3]=14;p.j[3].h[3]=1;
        for(int i:{0,1,4,5}) {
            auto& j=p.j[i];j.q[3]=j.f[3]=1;
            j.f[0]=(i%2==w?0.f:.45f);j.h[0]=j.f[0]+.002f;
            j.f[2]=j.h[2]=-z;
        }
        const f2 t{32.25f/W,32.25f/W};
        const int edge=m+offset;
        da[edge]=db[edge]=mask(z,49);
        Cand f{};f.have=f.fg=true;f.tz=z;
        f.su={(edge%W+.5f)/W,(edge/W+.5f)/W};
        Cand h=f;
        auto check=[&](int expected,const char* reason,float farZ=2.f,float v=.38f) {
            f2 uv{};const f3 base{v,v,v};f3 col=base;
            bool hit=movingCuff(k,F,H,p,f,h,t,farZ,uv,col);
            float shift=peak(col-base)*255,screen=peak(decision(k,col)-decision(k,base))*255;
            const float limit=decisionPQ(k)?8.251f:4.001f;
            if((expected>=0 && hit!=(expected!=0)) || !(shift<=limit && screen<=limit) ||
               (!decisionPQ(k) && v<.1f && fabsf(shift-4.f)>.001f) ||
               (hit?(!(shift>.01f) || fabsf(uv.x-t.x)>1.e-5f || fabsf(uv.y-t.y)>1.e-5f):shift!=0)) {
                std::fprintf(stderr,"cuff %s hit=%d raw=%g display=%g\n",reason,hit,shift,screen);
                std::exit(1);
            }
            n++;
        };
        for(float profile:{0.f,80.f,-200.f,1000.f}) {
            raw[7]=profile;check(true,"small difference",2,.445f);
            check(profile==0?1:-1,"large difference",2,.03f);
        }
        raw[7]=0;
        f.fg=false;check(true,"held seed");f.fg=true;
        f.ok=true;check(false,"fresh valid");f.ok=false;
        h.ok=true;check(false,"held valid");h.ok=false;
        p.j[0].h[3]=25;check(false,"old");p.j[0].h[3]=14;
        p.j[3].f[3]=1;check(false,"blade");p.j[3].f[3]=0;
        p.j[w+4].h[0]+=.002f;check(false,"elbow");p.j[w+4].h[0]-=.002f;
        check(false,"different background",3);
        db[m]=mask(z,49);check(false,"covered");db[m]=mask(2,1);
        db[edge]=mask(z,33);check(false,"static");db[edge]=mask(z+.06f,49);check(false,"depth");
        db[edge]=mask(z,49);da[edge]=mask(z,50);check(false,"coverage");
        da[edge]=db[edge]=mask(2,1);
    }
    std::printf("moving cuff checks passed %d\n",n);
}

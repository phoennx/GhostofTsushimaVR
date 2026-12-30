// Check the held sleeve ray when the elbow moves and the wrist stays still.
#include "../mod/src/afwseed.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace afwref;
using namespace afwseed;

int main() {
    constexpr int W=512;
    constexpr float z=.20f, baseline=.003125f, flex=.0009f;
    auto bits=[](float depth,unsigned tag){return (asU(.1f/depth)&~63u)|tag;};
    float values[128]{};
    for(int i=0;i<3;++i) {
        float* p=values+20*i;
        p[3]=.1f;p[4]=p[9]=p[14]=1;
        p[16]=p[19]=-1;p[17]=p[18]=1;
    }
    for(int i=60;i<68;++i)values[i]=W;
    values[75]=1;
    K k{values};
    std::vector<u32> da(W*W,bits(z,32)),db=da;
    Src a{{W,W,nullptr},{W,W,da.data()}},b{{W,W,nullptr},{W,W,db.data()}};
    SrcCam F{&a,CA_,W,W,.1f,true,.6f},H{&b,CB_,W,W,.1f,true,.6f};
    GripT grip{};grip.mask=3;H.g=&grip;
    int n=0;
    for(int side:{0,1})for(int sign:{-1,1})for(float hz:{30.f,60.f,72.f,90.f,120.f,144.f}) {
        values[20]=sign*baseline;
        afw_surface::Pair p{};
        for(int i:{0,1,4,5}) {
            auto& j=p.j[i];
            j.q[3]=j.f[3]=1;
            j.f[0]=j.h[0]=(i%2==side?0.f:.4f);
            j.f[1]=j.h[1]=i>=4?.08f:-.16f;
            j.f[2]=j.h[2]=-z;
        }
        auto& wrist=p.j[side];
        auto& elbow=p.j[side+4];
        p.j[0].h[3]=1000.f/hz;
        elbow.h[0]=sign*flex;
        Cand f{};
        f.su={.5f,.5f};f.ok=f.fg=true;f.err=0;f.tz=f.sz=z;
        Cand h=f;h.su.x-=sign*baseline/(2*z);
        const float expected=h.su.x+sign*(2.f/3.f)*flex/(2*z);
        auto check=[&](bool ok,const char* why,bool full=false){
            f2 uv{};float w=0;
            const bool got=quietSleeve(k,F,H,p,f.su,f,h,uv,w);
            if(got!=ok || (got && !(w>0 && w<=1)) ||
               (full && (fabsf(uv.x-expected)>2.e-7f || fabsf(uv.y-.5f)>1.e-7f || w!=1.f))) {
                std::fprintf(stderr,"quiet sleeve %d %s got %d want %d weight %.8f x %.8f\n",
                             n,why,int(got),int(ok),w,uv.x);
                std::exit(1);
            }
            ++n;
        };
        check(true,"stationary wrist",true);
        for(int held:{0,1}) {
            auto& d=held?db:da;
            const auto& c=held?H:F;
            const int center=c.dy(.5f)*W+c.dx(held?expected:.5f);
            for(int off:{0,1,-1,W,-W}) {
                auto& guide=d[center+off];
                for(unsigned tag=0;tag<64;++tag) {
                    guide=bits(z,tag);
                    check((tag&62u)==32u,"guide ownership");
                }
                guide=bits(z+.003f,32);check(off!=0,"center depth limit");
                guide=bits(z-.005f,32);check(false,"nearer occluder");
                guide=bits(z+.005f,32);check(false,"behind sleeve");
                guide=bits(z,32);
            }
        }
        for(float age:{-1.f,0.f,34.1f,std::numeric_limits<float>::quiet_NaN()}) {
            p.j[0].h[3]=age;check(false,"age");
        }
        p.j[0].h[3]=1000.f/hz;
        for(int i:{0,1,4,5}) {
            p.j[i].f[3]=0;check(false,"missing joint");p.j[i].f[3]=1;
        }
        for(unsigned mask:{0u,1u,2u}){grip.mask=mask;check(false,"inactive grip");}
        grip.mask=3;
        p.j[1].h[3]=1;check(false,"animation only");p.j[1].h[3]=0;
        values[20]=0;check(false,"no eye translation");values[20]=sign*baseline;
        values[75]=0;check(false,"missing source marks");values[75]=1;
        wrist.q[0]=.0021f;check(false,"wrist turning");wrist.q[0]=0;
        elbow.q[1]=.0051f;check(false,"elbow turning");elbow.q[1]=0;
        wrist.h[0]=sign*.0008f;check(false,"wrist moving");wrist.h[0]=0;
        elbow.h[0]=sign*.0016f;check(false,"elbow moving too far");
        elbow.h[0]=0;check(false,"no flex");elbow.h[0]=sign*flex;
        f.err=.101f;check(false,"fresh ray error");f.err=0;
        h.err=.101f;check(false,"held ray error");h.err=0;
        h.fg=false;check(false,"held background");h.fg=true;
        h.ok=false;check(false,"held invalid");h.ok=true;
        f.tz=z+.002f;check(false,"different depths");f.tz=z;
        check(true,"restored",true);
    }
    std::printf("quiet sleeve %d cases passed\n",n);
}
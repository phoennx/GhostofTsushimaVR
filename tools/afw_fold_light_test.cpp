// A thin native fold can occupy only the central and two adjacent depth
// samples. Recover color only where the two foreground solves confirm it.
#include "../mod/src/afwseed.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
using namespace afwref;
int main() {
    constexpr int W=96,center=W*(W/2)+W/2;
    float kk[88]{};
    for(int eye=0;eye<3;++eye) {
        float* p=kk+20*eye;
        p[3]=.1f;p[4]=p[9]=p[14]=1;
        p[16]=p[19]=-1;p[17]=p[18]=1;
    }
    for(int i=60;i<68;++i)kk[i]=W;
    kk[70]=kk[75]=kk[78]=1;
    K k{kk};
    const auto bit=[](float z,u32 tag=32u){return (asU(.1f/z)&~63u)|tag;};
    std::vector<u32> da(W*W),db(W*W);
    Src a{{W,W,nullptr},{W,W,da.data()}},b{{W,W,nullptr},{W,W,db.data()}};
    afwseed::SrcCam f{&a,CA_,W,W,.1f,true,.6f},h{&b,CB_,W,W,.1f,true,.6f};
    afwseed::GripT grip{};
    afwseed::Cand c{};c.ok=c.fg=true;c.su={.5f,.5f};c.err=0;
    afw_surface::Pair pose{};
    auto& dt=pose.j[0].h[3];
    auto& native=pose.j[1].h[3];
    auto& torso=pose.j[2];
    const int ring[]={-1,1,-W,W};
    int tests=0;
    auto check=[&](bool yes,float lo=0,float hi=1,bool verified=true){
        ++tests;
        f2 uv{};float weight=0;
        const bool ok=afwseed::lighting(k,f,h,c,pose,false,false,uv,weight,verified);
        if(ok!=yes || (ok && (!(weight>=lo && weight<=hi) ||
           fabsf(uv.x-.5f)>1e-5f || fabsf(uv.y-.5f)>1e-5f))) {
            std::fprintf(stderr,"fold case %d expected %d [%.4f,%.4f], got %d %.6f\n",
                         tests,int(yes),lo,hi,int(ok),weight);
            std::exit(1);
        }
        return weight;
    };
    for(float z:{.10f,.15f,.20f,.37f,.54f,.64f}) {
        c.sz=c.tz=z;
        std::fill(da.begin(),da.end(),bit(z));
        std::fill(db.begin(),db.end(),bit(z));
        const float peak=z<=.10f?.65f:z<.20f?.825f:1.f;
        pose={};native=torso.f[3]=1;
        for(float fps:{60,72,80,90,100,120,144,165,180,240})for(float age:{1,2,3}){
            dt=1000.f*age/fps;
            for(unsigned mask=0;mask<16;++mask){
                int good=0;
                for(int i=0;i<4;++i){
                    bool same=(mask&(1u<<i))!=0;
                    db[center+ring[i]]=bit(same?z:(i&1?z+.025f:z-.025f));
                    good+=same;
                }
                const bool full=good==4;
                if(full)check(true,1);
                else if(good>=2)check(true,peak-.001f,peak+.001f);
                else check(false);
                check(full,1,1,false);
                if(good!=2)continue;
                torso.h[0]=.00003f*dt;check(true,peak-.001f,peak+.001f);
                torso.h[0]=.00005f*dt;check(true,.10f,peak-.06f);
                torso.h[0]=.000061f*dt;check(false);
                torso.h[0]=0;
                for(int m:{1,2,3}) {grip.mask=m;h.g=&grip;check(false);}
                h.g=nullptr;
                native=0;check(false);native=1;
                f.hero=false;check(false);f.hero=true;
                h.hero=false;check(false);h.hero=true;
                kk[75]=0;check(false);kk[75]=1;
                torso.f[3]=0;check(false);torso.f[3]=1;
                c.err=.36f;check(false);c.err=0;
                const float saved=dt;
                for(float bad:{0.f,51.f,NAN}) {dt=bad;check(false);}
                dt=saved;
                db[center]=bit(z+.004f*(z+.1f));check(false);
                db[center]=bit(z+.0028f*(z+.1f));check(true,.05f,.95f);
                db[center]=bit(z);
                for(unsigned other:{0u,16u,33u,48u,49u,63u}) {
                    db[center]=bit(z,other);check(false);db[center]=bit(z);
                    for(int off:ring) {
                        const u32 savedDepth=db[center+off];
                        db[center+off]=(savedDepth&~63u)|other;
                        check(false);db[center+off]=savedDepth;
                    }
                }
            }
        }
    }
    std::printf("AFW native fold lighting %d checks passed\n",tests);
    return 0;
}

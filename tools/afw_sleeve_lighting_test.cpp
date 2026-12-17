// Verify provenance and geometry when haze toggles between zero and
// one coverage step on either moving forearm. Do not borrow light
// from another character, the other hand or a nearer surface.
#include "../mod/src/afwseed.h"
#include <cassert>
#include <cstdio>
using namespace afwref;
int main() {
    constexpr int W=128;
    constexpr float z=.35f;
    float kk[88]{};
    for(int i=0;i<3;++i) {
        float *p=kk+20*i;
        p[3]=.1f;p[4]=p[9]=p[14]=1.f;
        p[16]=p[19]=-1.f;p[17]=p[18]=1.f;
    }
    for(int j=60;j<68;++j)kk[j]=W;
    kk[70]=kk[75]=kk[78]=1.f;
    K k{kk};
    auto depth=[](float d,u32 tag=48u){return (asU(.1f/d)&~63u)|tag;};
    std::vector<u32> da(W*W,depth(z)),db=da;
    Src a{{W,W,nullptr},{W,W,da.data()}},b{{W,W,nullptr},{W,W,db.data()}};
    afwseed::SrcCam f{&a,CA_,W,W,.1f,true,.6f},h{&b,CB_,W,W,.1f,true,.6f};
    afwseed::Cand c{};c.ok=c.fg=true;c.su={.5f,.5f};c.sz=z;c.err=0;
    afw_surface::Pair p{};
    const int center=(W/2)*W+W/2;
    const float shift=z*2.f/W;
    int count=0;
    auto check=[&](bool yes,float expected=.8f) {
        ++count;
        f2 uv{};
        float weight=0;
        const bool good=afwseed::lighting(k,f,h,c,p,false,false,uv,weight);
        if(good!=yes || (yes && (std::abs(uv.x-(.5f+1.f/W))>1e-5f || std::abs(weight-expected)>1e-5f))) {
            std::fprintf(stderr,"sleeve %d bad acceptance %d or weight %f\n",count,int(good),weight);
            std::exit(1);
        }
    };
    for(int side:{0,1}) {
        p={};
        for(int i : {side,side+4}) {
            auto& j=p.j[i];
            j.q[3]=j.f[3]=1;
            j.f[2]=j.h[2]=-z;
            j.f[1]=j.h[1]=(i<4?-.1f:.1f);
            j.h[0]=shift;
        }
        auto& j=p.j[side+4];
        auto& dt=p.j[0].h[3];
        for(float hz:{60,72,80,90,100,120,144,165,180,240})for(float ticks:{1,2,3}) {
            dt=1000.f*ticks/hz;
            da[center]=depth(z,49);check(true);
            db[center+1]=depth(z,49);check(true);
            da[center]=depth(z,48);check(true);
            db[center+1]=depth(z,48);check(true,1);
            da[center]=depth(z,49);
            c.err=1.2f;check(true);
            c.err=1.5f;check(false);c.err=0;
            db[center+1]=depth(z+.004f);check(true);
            db[center+1]=depth(z+.012f);check(false);
            for(u32 mask : {0,16,32,33,50,63}) {
                db[center+1]=depth(z,mask);check(false);
                db[center+1]=depth(z);da[center]=depth(z,mask);c.err=1.f;
                check(false);c.err=0;da[center]=depth(z,49);
                db[center]=depth(z,mask);check(false);db[center]=depth(z);
            }
            db[center+2]=depth(z-.03f);check(true);
            db[center+1+W]=depth(z+.03f);check(false);
            db[center+1+W]=db[center+2]=depth(z);
            j.f[3]=0;check(false);j.f[3]=1;
            j.q[1]=.009f;check(false);j.q[1]=0;
            j.h[0]=.0065f;check(false);j.h[0]=shift;
            kk[75]=0;c.err=1;check(false);c.err=0;kk[75]=1;
            dt=0;check(false);dt=51;check(false);dt=NAN;check(false);
            dt=11;
            p.j[1-side]=p.j[side];p.j[5-side]=p.j[side+4];check(false);
            p.j[1-side]={};p.j[5-side]={};
        }
        da[center]=depth(z);
    }
    printf("AFW sleeve surface lighting %d tests passed\n",count);
}

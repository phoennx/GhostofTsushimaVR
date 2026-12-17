// A moving chest surface, held eye and fresh eye see almost the same
// shallow slope. At a previous, unmoved coordinate depth alone matches
// even better. Only the pose model distinguishes the moving texture.
#include "../mod/src/afwseed.h"
#include <cassert>
#include <cstdio>
using namespace afwref;
int main() {
    constexpr int W=128;
    constexpr float z=.25f;
    float kk[88]{};
    for(int i=0;i<3;++i) {
        float *p=kk+20*i;
        p[3]=.1f;p[4]=p[9]=p[14]=1.f;
        p[16]=p[19]=-1.f;p[17]=p[18]=1.f;
    }
    for(int j=60;j<68;++j)kk[j]=W;
    kk[70]=kk[75]=kk[78]=1.f;
    kk[50]=.8f;kk[49]=kk[54]=.6f;kk[53]=-.8f;
    K k{kk};
    auto depth=[](float d,u32 tag=48u){return (asU(.1f/d)&~63u)|tag;};
    std::vector<u32> da(W*W,depth(z)),db=da;
    Src a{{W,W,nullptr},{W,W,da.data()}},b{{W,W,nullptr},{W,W,db.data()}};
    afwseed::SrcCam f{&a,CA_,W,W,.1f,true,.6f},h{&b,CB_,W,W,.1f,true,.6f};
    afwseed::Cand c{};c.ok=c.fg=true;c.su={.5f,.5f};c.sz=z;c.err=0;
    afw_surface::Pair p{};
    for(int j : {0,1,2,4,5}) {
        auto &joint=p.j[j];
        joint.q[3]=joint.f[3]=1.f;
        joint.h[2]=joint.f[2]=-z;
        joint.f[0]=joint.h[0]=j==2?0.f:j==0||j==4?-.33f:.33f;
        joint.f[1]=joint.h[1]=j>=4?.05f:0.f;
    }
    p.j[2].h[0]=2.f*(z*2/W);
    p.j[0].h[3]=1000.f/90.f;
    p.tip[3]=1;
    int count=0;
    auto test=[&](bool yes){
        ++count;
        f2 uv{};float weight=0;
        bool good=afwseed::lighting(k,f,h,c,p,false,false,uv,weight);
        if(good!=yes || (yes && (std::abs(uv.x-(.5f+2.f/W))>1e-5f || std::abs(weight-.8f)>1e-5f))){
            std::fprintf(stderr,"case %d wrong acceptance %d or strength %f\n",count,int(good),weight);
            std::exit(1);
        }
    };
    const int px=(W/2)*W+W/2+2;
    db[px]=depth(z+.0004f);
    for(float hz:{60,72,80,90,100,120,144}) {
        p.j[0].h[3]=1000.f/hz;
        test(true);
    }
    p.j[0].h[3]=0;test(false);
    p.j[0].h[3]=51;test(false);
    p.j[0].h[3]=16.f;
    p.j[1].h[3]=1.f;test(true);
    kk[50]=0;test(false);kk[50]=.8f;
    p.j[0].f[0]=-.18f;test(false);p.j[0].f[0]=-.33f;
    p.j[1].f[3]=0.f;test(false);p.j[1].f[3]=1.f;
    p.j[2].f[1]=p.j[2].h[1]=.002f;test(false);
    p.j[2].f[1]=p.j[2].h[1]=-.10f;test(true);
    p.j[2].f[0]=.25f;p.j[2].h[0]=.25f+2.f*(z*2/W);test(false);
    p.j[2].f[0]=0.f;p.j[2].h[0]=2.f*(z*2/W);
    db[px]=depth(z+.0004f,32);test(false);
    db[px]=depth(z+.0004f,49);test(false);
    db[px]=depth(z+.005f);test(false);
    db[px]=depth(z+.0004f);
    db[px-1]=depth(.2f,0);test(false);
    db[px-1]=depth(.2f);test(true);
    db[px+1]=depth(.2f);test(false);
    // Two interleaved collar layers can mark different cardinal
    // neighbors. Only a consistent near torso may bridge this gap.
    constexpr float nearZ=.16f;
    std::fill(da.begin(),da.end(),depth(nearZ));std::fill(db.begin(),db.end(),depth(nearZ));
    c.sz=nearZ;c.err=1.f;
    p.j[2].f[1]=p.j[2].h[1]=-.22f;
    p.j[2].f[2]=p.j[2].h[2]=-nearZ;
    p.j[2].h[0]=2.f*(nearZ*2/W);
    auto nearTest=[&](bool yes){
        ++count;
        f2 uv{};
        float weight=0;
        bool good=afwseed::lighting(k,f,h,c,p,false,false,uv,weight);
        if(good!=yes || (yes && (std::abs(uv.x-(.5f+2.f/W))>1e-5f || weight<.79f || weight>1.0f))) {
            std::fprintf(stderr,"test %d bad acceptance %d or strength %f\n",count,int(good),weight);
            std::exit(1);
        }
    };
    for(float hz : {60,72,80,90,100,120,144}) {
        p.j[0].h[3]=1000.f/hz;
        db[px-1]=db[px+1]=depth(nearZ+.023f);
        nearTest(true);
        db[px-W]=depth(nearZ+.023f);nearTest(false);db[px-W]=depth(nearZ);
        db[px-1]=depth(nearZ,32);nearTest(false);
        db[px-1]=depth(nearZ,49);nearTest(false);
        db[px-1]=db[px+1]=depth(nearZ);
        db[px]=depth(nearZ+.023f);nearTest(true);
        db[px-W]=depth(nearZ+.023f);nearTest(false);db[px-W]=depth(nearZ);
        db[px]=depth(nearZ+.031f);nearTest(false);
        db[px]=depth(nearZ,32);nearTest(false);
        db[px]=depth(nearZ);nearTest(true);
        p.j[2].f[1]=p.j[2].h[1]=-.10f;nearTest(false);
        p.j[2].f[1]=p.j[2].h[1]=-.22f;
        c.err=1.46f;nearTest(false);c.err=1.f;
        kk[50]=0;nearTest(false);kk[50]=.8f;
        p.j[1].f[3]=0;nearTest(false);p.j[1].f[3]=1;
        c.fg=false;nearTest(false);c.fg=true;
        p.j[2].h[0]=.03f/hz;nearTest(false);
        p.j[2].h[0]=2.f*(nearZ*2/W);
    }
    printf("AFW cloth lighting %d tests passed\n",count);
}

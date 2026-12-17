#include "../mod/src/afwseed.h"
#include <cstdio>
#include <cmath>
#include <vector>
#include <algorithm>
using namespace afwref;
namespace {
constexpr int W=320,H=64;
struct Scene {
    float k[128]{};
    std::vector<unsigned> depth[3];
    std::vector<float> rgb[3];
    Src a[3]{};
    void fill(float sign,float drift,int mode,int phase) {
      const float dx[]={sign*.064f,drift,0};
      // Narrow central frustum of a 3K display. Actor 3 m away, wall 11 m,
      // translucent sheet 1.8 m away. Their projected disparities differ.
      const float f=870;
      for(int e=0;e<3;e++) {
        float *p=k+20*e;
        p[0]=dx[e];p[3]=.1f;p[4]=p[9]=p[14]=1;
        p[16]=-W/(2*f);p[17]=-p[16];p[18]=H/(2*f);p[19]=-p[18];
        depth[e].resize(W*H);rgb[e].resize(W*H*3);
        for(int y=0;y<H;y++)for(int x=0;x<W;x++) {
          int i=y*W+x;float u=x+.5f-W/2,v=y+.5f-H/2;
          float ax=u+dx[e]*f/3+((mode==1 && e==1)?4.f:0.f);
          float z=std::fabs(ax)<35.f?3.f:11.f;
          bool hero=mode==2 && std::fabs(u+dx[e]*f/.5f)<30;
          if(hero)z=.5f;
          float fu=u+dx[e]*f/1.8f+phase*3;
          if(mode==3)fu=u+dx[e]*f/1.8f+(e==1?20:0);
          float w=std::fabs(fu)<90.f && std::fabs(v)<22.f?1.f:0.f;
          if(mode==3)w=std::fabs(fu)<1.1f && std::fabs(v)<1.1f?1.f:0.f;
          if(mode==4 && e==1)w=0;
          if(mode==5 && e!=1)w=0;
          if(mode==6 && std::fabs(ax)<35.f)w=0;
          if(mode==7)w=0;
          if(hero)w=0;
          unsigned mark=hero?32u:(mode==1&&z==3.f)?16u:0u;
          depth[e][i]=(asU(.1f/z)&~63u)|mark|(w>0.f?15u:0u);
          float c=hero?.7f:z==3.f?.12f:.28f;
          float pulse=.78f+.15f*std::sin(fu*.29f+std::cos(v*.21f));
          if(mode==3)pulse=1;
          rgb[e][i*3]=c*(1-w)+pulse*w;
          rgb[e][i*3+1]=c*(1-w)+pulse*.48f*w;
          rgb[e][i*3+2]=hero?.88f:c*(1-w)+pulse*.09f*w;
        }
        a[e].d={W,H,depth[e].data()};a[e].c={W,H,rgb[e].data()};
      }
      for(int j=60;j<68;j++)k[j]=(j&1)?H:W;
      k[75]=1;k[78]=1;k[83]=2;k[84]=8.f/15.f;
    }
};
}

// Project a picket edge onto mismatched source grids. The opaque ray is
// invalid in both views, but a bright sheet still covers the two offsets.
static int testFillColor() {
    constexpr int width=136,height=20;
    struct Case { unsigned a,b; int threshold; bool recover; };
    const Case cases[]={
        {15,15,8,true}, {8,4,8,true}, {4,8,8,true}, {7,7,8,false},
        {8,8,9,false}, {15,3,8,false}, {0,15,8,false}, {15,0,8,false},
        {15,31,8,false}, {31,15,8,false}, {0,0,8,false}
    };
    int errors=0;
    for (auto test:cases) for (float sign:{-1.f,1.f}) {
        float k[128]{};
        std::vector<u32> depth[2];
        std::vector<float> color[2];
        Src src[2]{};
        for (int eye=0; eye<3; ++eye) {
            float* c=k+20*eye;
            c[0]=sign*(eye==0 ? .078f : eye==1 ? .04f : 0.f);
            c[3]=.1f;c[4]=c[9]=c[14]=1.f;
            c[16]=-width/1600.f;c[17]=-c[16];c[18]=height/1600.f;c[19]=-c[18];
            if (eye==2) continue;
            depth[eye].resize(width*height);
            color[eye].resize(width*height*3);
            for (int y=0;y<height;++y) for (int x=0;x<width;++x) {
                const int i=y*width+x,p=int(floorf(x+800.f*c[0]/10.f));
                const float z=(p%13+13)%13<7 ? 10.f : 14.f;
                depth[eye][i]=(asU(.1f/z)&~63u)|(eye ? test.b : test.a);
                for (int channel=0; channel<3; ++channel)
                    color[eye][i*3+channel]=x/float(width);
            }
            src[eye].d={width,height,depth[eye].data()};
            src[eye].c={width,height,color[eye].data()};
        }
        for (int idx=60;idx<68;++idx) k[idx]=(idx&1)?height:width;
        k[75]=1;k[78]=1;k[83]=2;k[84]=test.threshold/15.f;
        afwseed::SCfg cfg;
        cfg.grid=3;cfg.worldColorFootprint=true;cfg.disabled=0x083c0000u;cfg.heldMoveBit=true;
        afwseed::PixelProbe trace{15,10,width-30,1};
        afwseed::SStats stats;
        Out out;
        afwseed::warpS(k,src[0],src[1],true,true,cfg,out,stats,nullptr,0,nullptr,&trace);
        int samples=0;
        for (const auto& p:trace.samples) {
            const auto& a=p.fresh;
            const auto& b=p.held;
            if (p.rule!=5 || a.have || b.have || std::max(a.err,b.err)>=3.f ||
                std::fabs(a.tz-b.tz)>.5f) continue;
            ++samples;
            const bool rescued=p.sourceMask==2 && std::fabs(p.chosen[1].x-b.su.x)<.0001f;
            errors+=rescued!=test.recover;
        }
        errors+=samples==0;
    }
    std::printf("fill color failures %d\n",errors);
    return errors;
}

// Ambient smoke can mark the whole backing surface. A compact, bright
// glow in the held eye with a thin haze in the fresh image must not leave a
// stale ring after the same particle moves in the other eye.
static int testSpark() {
    int failed=0;
    for(float sign:{-1.f,1.f})for(int backdrop:{6,16,50,10000000})for(int coverage:{1,3,5})for(int r:{6,24}){
        Scene sc;sc.fill(sign,0,0,0);
        const bool compact=r==6;
        for(int j=0;j<3;j++)for(int y=0;y<H;y++)for(int x=0;x<W;x++) {
            int ix=y*W+x;
            const bool bright=(j==1 && std::abs(x-W/2)<=r && std::abs(y-H/2)<=r);
            unsigned mask=bright?15u:unsigned(coverage);
            sc.depth[j][ix]=(asU(.1f/backdrop)&~63u)|mask;
            for(int k=0;k<3;k++)sc.rgb[j][3*ix+k]=bright?.8f:.1f;
        }
        afwseed::SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;cfg.disabled=0x083c0000u;cfg.heldMoveBit=true;
        afwseed::SStats stats;Out o;afwseed::warpS(sc.k,sc.a[0],sc.a[1],true,true,cfg,o,stats);
        bool fresh=backdrop>10000 || (compact && backdrop>8 && coverage<4);
        float expected=fresh?.1f:.8f;
        if(std::fabs(o.c[3*(H/2*W+W/2)]-expected)>.05f){
            printf("spark width %d z%d mark%d expected %.2f got %.2f\n",r,backdrop,coverage,expected,o.c[3*(H/2*W+W/2)]);
            ++failed;
        }
    }
    return failed;
}
// A trail over sky should remain continuous as it passes through
// widespread smoke. Thin haze fades gently into current color around
// the coverage threshold. A distant bright core may write its own Z.
static int testSky() {
    int failed=0;
    for(float sign:{-1.f,1.f})for(int mark=0;mark<=15;mark++)for(int threshold:{5,8,15})for(int core:{0,50}) {
        Scene s;s.fill(sign,0,0,0);s.k[84]=threshold/15.f;
        for(int j=0;j<2;j++)for(int i=0;i<W*H;i++) {
            bool fresh=j==0;
            unsigned z=(fresh && core)?(asU(.1f/core)&~63u)|16u:0u;
            s.depth[j][i]=z|unsigned(fresh?mark:std::min(3,mark));
            for(int k=0;k<3;k++)s.rgb[j][3*i+k]=fresh?.8f:.1f;
        }
        afwseed::SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;cfg.disabled=0x083c0000u;cfg.heldMoveBit=true;
        afwseed::SStats stats;Out o;afwseed::warpS(s.k,s.a[0],s.a[1],true,true,cfg,o,stats);
        float w=mark==15?1.f:mark<=threshold?0.f:(mark-threshold)/float(15-threshold);
        float expected=core?.8f:.1f+.7f*w*w*(3.f-2.f*w);
        const int p=H/2*W+W/2;
        if(std::fabs(o.c[3*p]-expected)>.01f || std::fabs(o.d[p]-(core?.1f/core:0.f))>.0001f){
            printf("sky z%d mark%d threshold%d expected %.3f got %.3f z=%.4f\n",core,mark,threshold,expected,o.c[3*p],o.d[p]);
            ++failed;
        }
    }
    return failed;
}
// A bright, close ember has an opaque core and untranslated sky glow.
// Never override the fresh image on a hero, a moving object, a distant
// particle, an uncorroborated bright spot or a signal in both eyes.
static int testGlow() {
    int failed=0;
    for(float sign:{-1.f,1.f})for(unsigned mark:{0u,16u,32u})
    for(int z:{0,1,4,9})for(int held:{1,15})for(int cy:{12,H/2,H-13}) {
        Scene s;s.fill(sign,0,0,0);s.k[47]=s.k[51]=9.f;
        for(int j=0;j<2;j++)for(int y=0;y<H;++y)for(int x=0;x<W;++x) {
            const int i=y*W+x;
            int dx=x-W/2-4,dy=y-cy;
            bool core=j==0 && dx*dx+dy*dy<=2 && z;
            if(y<9 || y>=H-9) {
                s.depth[j][i]=asU(1.f);
                for(int k=0;k<3;k++)s.rgb[j][3*i+k]=0.f;
                continue;
            }
            s.depth[j][i]=core?((asU(z==9?1.f:z==1?.25f:.025f)&~63u)|mark):unsigned(j==0?15:held);
            for(int k=0;k<3;k++)s.rgb[j][3*i+k]=j==0?1.f-.001f*std::min(880,dx*dx*15+dy*dy):.1f;
        }
        afwseed::SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;cfg.disabled=0x083c0000u;cfg.heldMoveBit=true;
        afwseed::SStats stats;Out o;afwseed::warpS(s.k,s.a[0],s.a[1],true,true,cfg,o,stats);
        const int p=cy*W+W/2;
        const bool remove=cy==H/2 && z==1 && mark==0 && held==1;
        const float expected=remove?.1f:.76f;
        if(std::fabs(o.c[3*p]-expected)>.01f || o.d[p]>.0001f) {
            printf("glow z%d mark%u held%d expected %.3f got %.3f z=%.4f\n",z,mark,held,expected,o.c[3*p],o.d[p]);
            ++failed;
        }
    }
    return failed;
}
int main() {
  g_trComp=1;
  int failures=testFillColor()+testSpark()+testSky()+testGlow();
  for(float drift:{0.f,.0015f,.006f})for(int mode=0;mode<8;mode++) {
    int count=0,large=0,native=0,wrongZ=0;float mae=0;
    for(float sign:{-1.f,1.f})for(int phase:{-2,1}) {
       Scene s;s.fill(sign,drift,mode,phase);
       afwseed::SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;cfg.disabled=0x083c0000u;cfg.heldMoveBit=true;
       afwseed::SStats stats;Out o;afwseed::warpS(s.k,s.a[0],s.a[1],true,true,cfg,o,stats);
       for(int y=14;y<H-14;y++)for(int x=54;x<W-54;x++) {
         int i=y*W+x;float err=std::fabs(o.c[3*i]-s.rgb[2][3*i]);count++;mae+=err;
         large+=err>.1f;native+=o.src[i]==1;
         wrongZ+=std::fabs(o.d[i]-asF(s.depth[2][i]))>.002f;
       }
    }
    if(mode==0 || mode==6)failures+=mae/count>.068;
    if(mode==1)failures+=mae/count>.125;
    if(mode==2)failures+=mae/count>.067;
    if(mode==3 || mode==7)failures+=mae/count>.005;
    if(mode==4)failures+=mae/count>.26;
    if(mode==5)failures+=mae/count>.08;
    printf("m%d drift%.4f  avg=%.4f severe=%d n=%d own=%d z=%d\n",mode,drift,mae/count,large,count,native,wrongZ);
  }
  return failures?1:0;
}

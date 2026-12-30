// The wrist and elbow supply different material anchors. A rotating wrist
// changes their confidence, never ownership of an occluded or unmarked pixel.
#include "../mod/src/afwseed.h"
#include <cmath>
#include <cstdlib>
#include <cstdio>
using namespace afwref;
int main() {
    constexpr int W=128;
    constexpr int center=(W/2)*W+W/2;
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
    afwseed::GripT grips{};grips.mask=3;
    afwseed::SrcCam f{&a,CA_,W,W,.1f,true,.6f},h{&b,CB_,W,W,.1f,true,.6f};h.g=&grips;
    afwseed::Cand c{};c.ok=c.fg=true;c.su={.5f,.5f};c.sz=z;c.err=0;
    afw_surface::Pair p{};
    const float shift=z*2.f/W;
    int count=0;
    auto check=[&](bool yes,float lo=0,float hi=1,bool still=false,bool stationary=false) {
        ++count;
        f2 uv{};float w=0;
        const bool good=afwseed::lighting(k,f,h,c,p,still,false,uv,w);
        if(good!=yes || (yes && (fabsf(uv.x-(.5f+(stationary?0.f:1.f/W)))>1e-5f ||
            !(w>=lo && w<=hi)))) {
            std::fprintf(stderr,"wrist roll %d got %d weight %.6f expected %d [%.6f,%.6f] uv %.6f %.6f\n",
                count,int(good),w,int(yes),lo,hi,uv.x,uv.y);
            std::exit(1);
        }
        return w;
    };
    for(int side:{0,1}) {
        p={};
        auto pose=[&](float t,float angle) {
            for(int i:{side,side+4}) {
                auto& j=p.j[i];
                const float a=i<4 ? angle*.00872664626f : 0.f;
                j.q[1]=sinf(a);j.q[3]=cosf(a);j.f[3]=1;
                j.f[2]=j.h[2]=-z;
                j.f[1]=j.h[1]=(i<4?-t:1.f-t)*.25f;
                j.h[0]=shift;
            }
        };
        auto& dt=p.j[0].h[3];
        dt=11;
        pose(0,0);check(true,.9999f);
        pose(.60f,0);check(true,.9999f);
        for(float hz:{60,72,80,90,100,120,144,165,180,240})for(float ticks:{1,2,3}) {
            dt=1000.f*ticks/hz;
            pose(0,6);check(true,.30f,.51f);
            check(false,0,1,true);
            for(unsigned mask:{0,1,2}){grips.mask=mask;check(false);}grips.mask=3;
            f.hero=false;check(false);f.hero=true;
            h.hero=false;check(false);h.hero=true;
            kk[75]=0;check(false);kk[75]=1;
            p.j[1].h[3]=1;check(false);p.j[1].h[3]=0;
            for(float bad:{0.f,51.f,NAN}){dt=bad;check(false);}dt=1000.f*ticks/hz;
            p.j[1-side]=p.j[side];p.j[5-side]=p.j[side+4];check(false);
            p.j[1-side]={};p.j[5-side]={};
            dt=1000.f*ticks/hz;
            for(u32 tag:{0u,16u,32u,33u,49u,50u,63u}) {
                db[center+1]=depth(z,tag);check(false);db[center+1]=depth(z);
                da[center]=depth(z,tag);
                if(tag==32u)check(true,.999f,1.f,false,true);
                else check(false);
                da[center]=depth(z);
                for(int offset:{-1,1,-W,W}) {
                    db[center+1+offset]=depth(z,tag);check(false);
                    db[center+1+offset]=depth(z);
                }
            }
            db[center+1]=depth(z+.012f);check(false);db[center+1]=depth(z);
            db[center+1-W]=depth(z-.012f);check(false);db[center+1-W]=depth(z);
            pose(0,11.6f);check(false);
            pose(0,4.56f);float before=check(true);
            pose(0,4.62f);float after=check(true);
            if(fabsf(before-after)>.025f)return 2;
            pose(.60f,4.f);check(true,.99f);
            pose(.60f,.2f);check(true,.999f);
            pose(.60f,4.f);
            db[center+1-W]=depth(z+.0015f);
            float slope=check(true,.03f,.48f);
            db[center+1-W]=depth(z+.0025f);
            check(true,.01f,slope);
            db[center+1-W]=depth(z);
            pose(.60f,4.f);db[center+1]=depth(z+.0007f);
            db[center]=depth(z-.0008f);check(true,.05f,.52f);
            db[center]=db[center+1]=depth(z);
            // At the hand to elbow boundary, both transforms must describe
            // a continuous source trajectory on a moving opaque sleeve.
            auto cuffUV=[&](float along,float delta) {
                pose(along,4.f);
                p.j[side+4].h[0]+=delta;
                f2 point{};float strength=0;
                ++count;
                if(!afwseed::lighting(k,f,h,c,p,false,false,point,strength) ||
                   !(strength>0 && strength<=1 && std::abs(point.y-.5f)<1.e-5f)) {
                    std::fprintf(stderr,"invalid cuff sample %.3f\n",along);
                    std::exit(3);
                }
                return point.x;
            };
            const float oldUV=.5f+1.f/W;
            const float u=cuffUV(.159f,.003f),v=cuffUV(.161f,.003f);
            if(!(u>oldUV && u<v && v<oldUV+.003f/(2.f*z) && (v-u)*W<.05f))return 4;
            // A distant or untrusted elbow must not pull the wrist across the guide.
            if(fabsf(cuffUV(.1f,.03f)-oldUV)>1e-5f)return 5;
            // A negligible correction must retain the original wrist projection.
            if(fabsf(cuffUV(.1f,.00001f)-oldUV)>1e-6f)return 6;
            // A mild turn with a subpixel cuff correction may keep the
            // original sleeve's single haze bit. Moving across it may not.
            db[center+1]=depth(z,49u);
            pose(.26f,1.38f);p.j[side].h[0]+=.001f;
            check(true,.799f,.801f);
            pose(.26f,4.f);p.j[side].h[0]+=.010f;
            check(false);
            db[center+1]=depth(z);
            pose(0,6.f);
            p.j[side+4].f[3]=0;check(false);p.j[side+4].f[3]=1;
            p.j[side].f[3]=0;check(false);p.j[side].f[3]=1;
        }
    }
    std::printf("AFW wrist rotation %d tests passed\n",count);
}

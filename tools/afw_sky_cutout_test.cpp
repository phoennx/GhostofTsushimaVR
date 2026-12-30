#include "../mod/src/afwseed.h"
#include <cstdio>
#include <vector>
#include <cmath>
using namespace afwseed;

static int checks=0;
static int run(int eye,int phase,int hz) {
    constexpr int w=72,h=36,ic=w*(h/2)+w/2;
    constexpr float focal=840.f,nearM=.1f;
    const float z=64.e-3f*focal/3.f;
    float k[128]{};
    for(int j=0;j<3;++j) {
        auto p=k+20*j;p[3]=nearM;p[4]=p[9]=p[14]=1.f;
        p[16]=-w/(2*focal);p[17]=-p[16];p[18]=h/(2*focal);p[19]=-p[18];
    }
    k[0]=eye*.064f;
    k[11]=phase*.35f/w;k[15]=phase*.30f/h;
    k[31]=-k[11];k[35]=-k[15];
    for(int i=60;i<68;++i)k[i]=i&1?h:w;
    k[75]=1;k[78]=1;k[83]=2;k[84]=8.f/15.f;
    std::vector<unsigned> da(w*h),db(w*h);
    std::vector<float> ca(w*h*3,.18f),cb(w*h*3,.55f);
    Src a{{w,h,ca.data()},{w,h,da.data()}},b{{w,h,cb.data()},{w,h,db.data()}};
    SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;cfg.heldMoveBit=true;
    cfg.surfaceAgeMs=1000.f/hz;cfg.disabled=0x083c0000u;
    const int fc=ic-3*eye;
    auto depth=[](float value,unsigned mark=1u){return (asU(nearM/value)&~63u)|mark;};
    auto reset=[&](){
        for(int j=0;j<w*h;++j) {
            int u=eye*(j%w-w/2);
            da[j]=u<=-3 ? depth(z):1u;
            db[j]=u<0 ? depth(z):1u;
        }
    };
    int bad=0;
    auto check=[&](bool visible,const char* title){
        SStats stats;Out out;warpS(k,a,b,true,true,cfg,out,stats);
        float gain=out.c[3*ic]-.18f;
        ++checks;
        if((visible?(gain<.03f || gain>.036f):fabsf(gain)>.0001f) ||
           std::abs(out.d[ic]-nearM/z)>.00001f || out.src[ic]!=2) {
            if(!bad)std::printf("side %d phase %d %d Hz %s color %.4f depth %.5f cls %d\n",
                eye,phase,hz,title,out.c[3*ic],out.d[ic],int(out.src[ic]));
            ++bad;
        }
    };
    reset();check(true,"distant silhouette");
    for(unsigned m:{0u,2u,4u,7u,8u,15u,16u,17u,32u,48u}) {
        da[fc-w]=depth(z,m);check(m<8u,"fresh neighborhood");reset();
        db[ic-eye-w]=depth(z,m);check(m<8u,"held neighborhood");reset();
    }
    da[fc+w]=depth(10.f);check(false,"near occlusion");reset();
    db[ic-eye+w]=depth(.35f,16);check(false,"held prop");reset();
    for(auto& v:db)v=1;check(false,"clear sky in held eye");reset();
    for(auto& v:da)v=depth(z);check(false,"solid wall in fresh eye");reset();
    k[20]=.0031f;check(false,"moving head");k[20]=0;
    cfg.surfaceAgeMs=50.1f;check(false,"expired");cfg.surfaceAgeMs=1000.f/hz;
    cfg.heldMoveBit=false;check(false,"motion tag missing");cfg.heldMoveBit=true;
    std::fill(cb.begin(),cb.end(),.14f);check(false,"dark old surface");
    return bad;
}
// Two similar background returns in small openings behind the same
// near surface. The weight is measured after the existing donor checks.
static int checkOpenings() {
    constexpr int w=20,center=10*w+10;
    int tested=0,failures=0;
    for(int side:{-1,1})for(int axis:{1,w})for(int tap:{1,2})
    for(float nearH:{.07f,.10f,.125f})for(int mode=0;mode<25;++mode) {
        float params[128]{};
        K k{params};
        if(mode==10)params[50]=.43f;
        const float nearF=.10f;
        auto bits=[](float p,float z,unsigned mark=1u){return (asU(p/z)&~63u)|mark;};
        std::vector<unsigned> a(w*w,bits(nearF,20.f)),b(w*w,bits(nearH,21.f));
        const int e=center+side*axis*tap;
        a[e]=bits(nearF,mode==1?19.f:12.f,mode==2?2u:1u);
        b[e]=bits(nearH,mode==3?19.f:mode==4?13.5f:12.f);
        Src first{},last{};
        first.d={w,w,a.data()};last.d={w,w,b.data()};
        SrcCam F{&first,CA_,w,w,nearF,true,.6f},H{&last,CB_,w,w,nearH,true,.6f};
        GripT grip{};grip.mask=mode==9?1u:3u;
        if(mode!=8)H.g=&grip;
        Cand f{},h{};
        f.su=h.su={10.5f/w,10.5f/w};
        f.tz=f.sz=20.f;h.tz=h.sz=mode==5?23.f:21.f;
        f.weakTile=mode!=6;h.weakTile=mode!=7;
        f.err=mode==11?.21f:mode==22?.2f:0.f;
        SCfg cfg;cfg.ownership=mode==12?8u:12u;
        cfg.handsStill=mode!=13;
        cfg.surfaceAgeMs=mode==14?0.f:mode==15?24.1f:mode==23?24.f:14.f;
        const float held=mode==16?.49f:.5f;
        const float span=(mode==17?16.f:mode==18?24.f:mode==19?32.f:mode==20?96.f:48.f)/255.f;
        const float base=mode==21?.55f:mode==24?.16f:0.f;
        const float expected=mode>=1 && mode<=17?0.f:mode==18||mode==20?.25f:mode==21?.55f:.5f;
        const float weight=quietCutout(k,F,H,f,h,cfg,held,span,base);
        if(fabsf(expected-weight)>1.e-5f) {
            if(!failures)std::printf("Small opening case %d got %.7f want %.7f\n",mode,weight,expected);
            ++failures;
        }
        ++tested;
    }
    std::printf("Small openings %d checks, %d failures\n",tested,failures);
    return failures;
}
int main() {
    g_trComp=1;
    int bad=checkOpenings();
    for(int eye:{-1,1})for(int phase:{-1,0,1})for(int hz:{60,90,144})bad+=run(eye,phase,hz);
    std::printf("Sky silhouettes %d checks, %d failures\n",checks,bad);
    return bad?1:0;
}

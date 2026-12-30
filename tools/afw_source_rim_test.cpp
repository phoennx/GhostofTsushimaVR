// Check the angular boundary which terminates the fresh eye within the resolved view.
#include "../mod/src/afwseed.h"
#include <cmath>
#include <cstdio>
using namespace afwseed;
int main() {
    int failed=0,tests=0;
    auto expect=[&](bool result){ ++tests; if(!result)++failed; };
    for(int width:{256,1024,2274,2696,3152,4096})for(bool right:{false,true}) {
        float packed[204]{};
        K k{packed};packed[60]=float(width);packed[61]=2880.f;
        auto* a=packed+16;
        auto* d=packed+56;
        a[0]=right?-1.54f:-1.22f;a[1]=right?1.22f:1.54f;
        d[0]=right?-1.22f:-1.54f;d[1]=right?1.54f:1.22f;
        u32 ma[9]{},mb[9]{};
        Src sa{{},{3,3,ma}},sb{{},{3,3,mb}};
        SrcCam F{&sa,CA_,3,3,.1f,true,.6f},H{&sb,CB_,3,3,.1f,true,.6f};
        Cand f,h;f.tz=11.f;h.tz=INFINITY;h.err=0;f.ok=h.ok=true;
        f.su=h.su={.5f,.5f};
        auto read=[&](float pixelDistance,float age=11.f) {
            f.colorUV={right?1.f-pixelDistance/width:pixelDistance/width,.5f};
            return sourceRim(k,F,H,f,h,age);
        };
        ma[4]=4;mb[4]=5;
        float last=1.f;
        for(int sub=0;sub<=512;++sub){
            const float p=sub/64.f,u=std::clamp((4.f-p)/3.f,0.f,1.f);
            float w=read(p);
            expect(w>=0.f&&w<=last&&fabsf(w-u*u*(3.f-2.f*u))<.0002f);
            last=w;
        }
        expect(read(0)==1.f&&read(.5f)==1.f&&read(4.f)<1e-6f&&read(4.5f)==0);
        expect(read(2.5f)>.4997f&&read(2.5f)<.5003f);
        expect(read(width-.25f)==0.f);
        // Eligibility is geometric. The resolver normalizes the 96-code
        // bound before blending either converted or direct HDR samples.
        for(float white:{40.f,200.f,1000.f,-40.f,-200.f,-1000.f}) {
            packed[7]=white;
            expect(read(.5f)==1.f && fabsf(read(2.5f)-.5f)<.0003f);
            expect(read(4.5f)==0.f);
        }
        packed[7]=0.f;
        expect(read(.5f)==1.f);
        expect(read(0,0)==0&&read(0,50.1f)==0&&read(0,50)==1);
        h.err=.30f;expect(read(0)==0);h.err=0;
        h.ok=false;expect(read(0)==0);h.ok=true;
        h.fg=true;expect(read(0)==0);h.fg=false;
        h.tz=3;expect(read(0)==0);h.tz=14;
        for(float z:{.10f,1.5f,3.f,80.f,1000.f,INFINITY}) {f.tz=z;expect(read(0)==0);}
        f.tz=11;
        for(u32 mask=0;mask<64;mask++){
            ma[4]=mask;mb[4]=0;expect(read(.5f)==((mask&48)==0?1.f:0.f));
            ma[4]=0;mb[4]=mask;expect(read(.5f)==((mask&48)==0?1.f:0.f));
        }
        mb[4]=0;F.jitter={.34f,0};H.jitter={0,-.34f};
        ma[5]=32;expect(read(.5f)==0);
        ma[5]=0;mb[1]=16;expect(read(.5f)==0);
        mb[1]=0;expect(read(.5f)==1);
        d[0]=a[0];d[1]=a[1];expect(read(.5f)==0);
        d[0]=a[0]-4.f*(a[1]-a[0])/width;d[1]=a[1]+4.f*(a[1]-a[0])/width;
        expect(read(.5f)==0);
    }
    // A far tied weak layer can lift the donor only at rest. Check the
    // depth fade, age, existing weights and movement even on coarse tiles.
    for(int dim:{17,25,49}) for(float depth:{17.f,25.f,41.f})
    for(int side:{-1,1})for(int mode=0;mode<31;++mode) {
        constexpr int W=49;
        float data[3*W*W]={};
        u32 da[W*W],db[W*W];
        auto guide=[](float z,u32 mask){return (asU(.1f/z)&~63u)|mask;};
        const float z=mode==1?16.f:depth;
        std::fill_n(da,dim*dim,guide(z,1));
        std::fill_n(db,dim*dim,guide(z,1));
        int p=dim*dim/2+side;
        if(mode>=10&&mode<=13)da[p]=guide(z,2u<<(mode-10));
        if(mode==14)da[p]=guide(z,32u);
        if(mode==15)da[p]=guide(.94f*z,1);
        if(mode==16)db[p]=guide(.94f*z,1);
        if(mode==25)db[p]=guide(.97f*z,1);
        Src A{{W,W,data},{dim,dim,da}},B{{W,W,data},{dim,dim,db}};
        SrcCam F{&A,CA_,dim,dim,.1f,true,.6f},H{&B,CB_,dim,dim,.1f,true,.6f};
        Cand f{},h{};
        f.tz=f.sz=z;h.sz=h.tz=z*(mode==2?1.036f:mode==3?1.029f:1.018f);
        f.su=h.su={.5f,.5f};f.err=mode==4?.21f:mode==27?.2f:0.f;
        f.weakTile=mode!=5;h.weakTile=mode!=6;
        const float hold=mode==7?.49998f:mode==23?.18f:mode==24?.499999f:
            mode==28?.4999995f:mode==29?.49999997f:mode==30?.49999905f:.5f;
        const float age=mode==8?0.f:mode==9?50.1f:mode==22?50.f:mode==26?-1.f:12.f;
        const float span=(mode==17?8.f:mode==18?14.f:mode==19?255.f:mode==21?20.f:32.f)/255.f;
        const float prior=mode==20?.4f:mode==17?.21f:0.f;
        float want=prior;
        if(mode==0||mode==18||mode==22||mode==25||mode==27)want=.375f;
        if(mode==3)want=.1875f;
        if(mode==19)want=12.f/255.f;
        if(mode==21)want=.6f;
        if(mode>=28)want=float(.375*(1.-(.5-double(hold))*1.e6));
        // Exercise the original weak-coverage tie in isolation. A
        // separately verified backed donor is tested in its own fixture.
        K k{};
        f3 sample{};
        const float got=stillDistantPair(k,false,F,H,f,h,h.su,hold,age,span,sample,prior);
        const bool ok=fabsf(got-want)<.0002f;
        if(!ok&&failed<8)printf("finite tie %d %.1f side%d mode%d %.5f expected %.5f\n",dim,depth,side,mode,got,want);
        expect(ok);
    }

    printf("AFW opposite-eye edge %d checks, %d failures\n",tests,failed);
    return failed?1:0;
}

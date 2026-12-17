// A close moving non-hand surface is independently present in both eyes
// in front of a farther hand. Blindly taking the farther hand's seed
// leaks a duplicate hand through it. Never borrow a hidden, stale or
// unsupported depth from one eye alone.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwseed;
int main(){
    constexpr int W=160,H=48;
    int count=0;
    for(int sign: {-1,1}) for(int dw:{W,108}) for(int phase:{-1,0,1}) {
        float kk[88]{};
        for(int c=0;c<3;c++) {
            float *a=kk+c*20;
            a[3]=.1f; a[4]=a[9]=a[14]=1;
            a[16]=-1; a[17]=1; a[18]=.3f; a[19]=-.3f;
        }
        kk[0]=.064f*sign;
        kk[60]=W;kk[61]=H;
        for(int j=62;j<68;++j)kk[j]=(j&1)?H:dw;
        kk[75]=1.f;kk[78]=1.f;
        K k{kk};
        auto raw=[](float z,u32 bits){return (asU(.1f/z)&~63u)|bits;};
        std::vector<u32> a(dw*H,raw(.36f,48)),b(dw*H,raw(.19f,18));
        Src fa{{W,H,nullptr},{dw,H,a.data()}},hb{{W,H,nullptr},{dw,H,b.data()}};
        SrcCam F{&fa,CA_,dw,H,.1f,true,.6f},B{&hb,CB_,dw,H,.1f,true,.6f};
        F.jitter={.38f*phase/dw,-.38f*phase/H};
        B.jitter={-.38f*phase/dw,.38f*phase/H};
        f2 center{.5f,.5f};
        float target=.5f-kk[0]/(.19f*2.f);
        int ai=F.dx(target)+F.dy(.5f)*dw;
        int bi=B.dx(.5f)+B.dy(.5f)*dw;
        auto test=[&](bool expected,float other=.36f,bool settled=false) {
            ++count;
            f2 uv{};float z=0;
            bool ok=nearCover(k,F,B,center,other,uv,z,settled);
            if(ok!=expected || (ok && (fabsf(uv.x-target)>1e-5f || fabsf(z-.19f)>.0001f))) {
                std::fprintf(stderr,"AFW near cover case %d: ok=%d uv=%.6f z=%.5f\n",count,int(ok),uv.x,z);
                std::exit(1);
            }
        };
        test(false);
        a[ai]=raw(.19f,17);test(true);
        test(false,.20f);test(false,.229f);test(true,.231f);
        a[ai]=raw(.21f,17);test(false);
        a[ai]=raw(.19f,1);test(false);
        a[ai]=raw(.19f,48);test(false);
        a[ai]=raw(.19f,31);test(false);
        a[ai]=raw(.19f,17);
        b[bi]=raw(.19f,48);test(false);
        b[bi]=raw(.19f,1);test(false);
        b[bi]=raw(.19f,31);test(false);
        b[bi]=0;test(false);
        // Stationary unmarked material, including light ambient coverage.
        b[bi]=raw(.19f,1);a[ai]=raw(.19f,2);
        test(false);test(true,.36f,true);test(false,.214f,true);
        b[bi]=raw(.19f,6);test(true,.36f,true);
        b[bi]=raw(.19f,7);test(false,.36f,true);
        b[bi]=raw(.19f,0);a[ai]=raw(.19f,7);test(false,.36f,true);
        a[ai]=raw(.19f,0);test(true,.36f,true);
        a[ai]=raw(.19f,16);test(false,.36f,true);
        b[bi]=raw(.19f,16);test(true,.36f,true);
        a[ai]=raw(.19f,0);test(false,.36f,true);
        b[bi]=raw(.19f,0);a[ai]=raw(.19f,32);test(false,.36f,true);
        a[ai]=raw(.19f,0);b[bi]=raw(.19f,32);test(false,.36f,true);
        a[ai]=raw(.22f,0);b[bi]=raw(.19f,0);test(false,.36f,true);
        a[ai]=raw(.19f,0);
        kk[20]=.0011f;test(false,.36f,true);
        kk[20]=-.000001f;test(true,.36f,true);
        kk[20]=0;
    }
    printf("AFW near cover %d checks passed\n",count);
}

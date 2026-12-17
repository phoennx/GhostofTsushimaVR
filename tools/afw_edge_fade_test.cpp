// Boundary decontamination should fade as the projected separation
// of the nearest sample crosses a single color texel. Without a fade
// a subpixel translation toggles a full-strength contrasting pixel.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwseed;
int main() {
    constexpr int W=128, H=64;
    int count=0;
    for(int dw: {W,84})for(int side:{-1,1})for(int held:{0,1}){
        float kk[88]{};
        for(int c=0;c<3;++c) {
            float *a=kk+20*c;
            a[3]=.1f;a[4]=a[9]=a[14]=1;
            a[16]=-1;a[17]=1;a[18]=.5f;a[19]=-.5f;
        }
        kk[60]=W;kk[61]=H;
        K k{kk};
        constexpr float back=.1f, front=.9f, edge=.5f;
        std::vector<float> rgb(W*H*3,back);
        std::vector<u32> dep(dw*H,asU(.02f)&~63u);
        const int cx=dw/2;
        auto off=[&](int x){return (x-cx)*side;};
        for(int i=0;i<W*H;i++) {
            const int dx=off(int(((i%W)+.5f)*dw/W));
            rgb[i*3]=dx<0?front:dx==0?edge:back;
        }
        for(int i=0;i<dw*H;i++)if(off(i%dw)<0)dep[i]=asU(.1f)&~63u;
        const auto s=held?CB_:CA_;
        Src a{{W,H,rgb.data()},{dw,H,dep.data()}};
        SrcCam src{&a,s,dw,H,.1f,true,.6f};
        const f2 uv{(cx+.5f)/dw,.5f};
        float last=edge;
        for(int i=0;i<=80;++i){
            float pixels=i*.025f;
            kk[held?20:0]=side*pixels/(W*.5f*(1.f-.2f));
            float v=worldRim(src,uv,{edge,back,back},&k).x;
            if(v>last+.0001f || last-v>.0201f || (i==40 && fabsf(v-.30f)>.001f) ||
               (i<=24 && fabsf(v-edge)>.0001f) || (i>=56 && fabsf(v-back)>.0001f)) {
                std::fprintf(stderr,"edge transition failed at %.3f pixels, got %.5f after %.5f\n",pixels,v,last);
                return 1;
            }
            last=v;
            ++count;
        }
    }
    printf("AFW world edge transition %d checks passed\n",count);
}

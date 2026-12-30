#include "../mod/src/afwseed.h"
#include <cassert>
#include <cstdio>

using namespace afwref;
using afwseed::surfaceDetail;
int main() {
    // Flat field and an affine ramp must survive identical-eye and shifted sampling.
    constexpr int w=32, h=32;
    std::vector<float> pixels(w*h*3);
    Col image{w,h,pixels.data()};
    for(int y=0;y<h;y++)for(int x=0;x<w;x++) {
        int p=3*(y*w+x);
        pixels[p]=.45f;
        pixels[p+1]=.2f+x*.00625f;
        pixels[p+2]=.4f-y*.0125f;
    }
    for(int y=0;y<32;y++)for(int x=0;x<32;x++) {
        f2 uv{.4f+x*.001f,.55f+y*.001f};
        f3 a=image.sample(uv), b=surfaceDetail(image,uv,a);
        assert(fabsf(a.x-b.x)+fabsf(a.y-b.y)+fabsf(a.z-b.z)<1.e-6f);
    }

    // A smoothly moving fine pattern should lose less contrast, in either direction.
    for(int axis=0;axis<2;axis++) {
        const float f=2.f*3.14159265f/4.f;
        for(int y=0;y<h;y++)for(int x=0;x<w;x++)
            pixels[3*(y*w+x)]=.45f+.08f*sinf(f*(axis?y:x));
        float err=0,refined=0;
        for(int k=0;k<512;k++) {
            const float t=4.f+k/32.f;
            const f2 uv{axis?.5f:(t+.5f)/w,axis?(t+.5f)/h:.5f};
            const f3 base=image.sample(uv),filtered=surfaceDetail(image,uv,base);
            const float target=.45f+.08f*sinf(f*t);
            err+=fabsf(target-base.x);refined+=fabsf(target-filtered.x);
            if(k%32==0)assert(filtered.x==base.x);
        }
        assert(refined<err*.7f);
    }

    // The four-texel profile is constant along the orthogonal axis.
    // At half phase a strong ridge needs the same gain in X and Y.
    // A colored flank beside a neutral sub-code ramp must stay neutral.
    for(int axis=0;axis<2;axis++)for(bool quiet:{false,true}) {
        for(int y=0;y<h;y++)for(int x=0;x<w;x++) {
            const int j=axis?y:x,p=3*(y*w+x);
            const float v=quiet ? (j>13?.403f:.4f) : (j==14?.48f:.4f);
            pixels[p]=quiet && j==12?.38f:v;
            pixels[p+1]=pixels[p+2]=v;
        }
        const f2 uv{(axis?12.5f:14.f)/w,(axis?14.f:12.5f)/h};
        const f3 base=image.sample(uv),filtered=surfaceDetail(image,uv,base);
        const float gain=quiet?.00125f*54.f/256.f:.0075f;
        for(const auto channel:{&f3::x,&f3::y,&f3::z}) {
            assert(fabsf(filtered.*channel-base.*channel-gain)<1.e-6f);
            assert(surfaceDetail(image,uv,base,0.f).*channel==base.*channel);
        }
    }

    // Arbitrary RGB impulses, fractional phases and clamped image boundaries.
    uint32_t random=17;
    auto draw=[&](){random=random*1664525u+1013904223u;return (random>>16)/65535.f;};
    for(float& p:pixels)p=draw();
    for(int k=0;k<10000;k++) {
        const f2 uv{draw(),draw()};
        const f3 base=image.sample(uv),filtered=surfaceDetail(image,uv,base);
        const int x=int(floorf(uv.x*w-.5f)), y=int(floorf(uv.y*h-.5f));
        for(const auto channel:{&f3::x,&f3::y,&f3::z}) {
            float lo=1,hi=0;
            for(int j=y;j<=y+1;j++)for(int i=x;i<=x+1;i++){
                const float v=image.load(i,j).*channel;
                lo=std::min(lo,v);hi=std::max(hi,v);
            }
            assert(filtered.*channel>=lo-.00001f && filtered.*channel<=hi+.00001f);
            assert(fabsf(filtered.*channel-base.*channel)<=.030001f);
        }
    }
    std::puts("AFW same-eye surface detail, phase, RGB bounds and clamped borders: PASS");
}

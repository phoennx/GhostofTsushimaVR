// A stronger subpixel reconstruction must recover near-Nyquist structure
// without changing the four-contributor interval, smooth support or motion gate.
#include "../mod/src/afwseed.h"
#include <cmath>
#include <cstdio>
using namespace afwref;
static constexpr int w=32;
struct Check { int tests=0,failed=0; void expect(bool a) { ++tests; failed+=!a; } };
int main() {
    Check c;
    std::vector<float> pixels(w*w*3);
    Col color{w,w,pixels.data()};
    constexpr double pi=3.14159265358979323846;
    for(int axis=0;axis<2;axis++) {
        for(int stride:{4,5}) {
            double old=0.,reconstructed=0.,rounded=0.;
            for(int a=0;a<128;a++) {
                auto sample=[&](double p){ return 128.+16.*sin(2.*pi*(a/128.+p*stride/16.)); };
                for(int j=11;j<=18;j++)for(int i=11;i<=18;i++) {
                    float v=float(std::round(sample((axis?j:i)-14)))/255.f;
                    int k=3*(j*w+i);
                    pixels[k]=pixels[k+1]=pixels[k+2]=v;
                }
                for(int k=0;k<=64;k++) {
                    const float t=k/64.f;
                    f2 uv{(14.5f+(axis?0.f:t))/w,(14.5f+(axis?t:0.f))/w};
                    f3 base=color.sample(uv);
                    f3 q=afwseed::surfaceDetail(color,uv,base);
                    c.expect(q.x==q.y && q.y==q.z);
                    c.expect(std::abs(q.x-base.x)<.030001f);
                    if(k==0 || k==64)c.expect(q.x==base.x);
                    double trueY=sample(t);
                    old+=std::abs(255.*base.x-trueY);
                    reconstructed+=std::abs(255.*q.x-trueY);
                    rounded+=std::abs(std::round(255.*q.x)-trueY);
                }
            }
            std::printf("axis %d cycles/16 %d relative MAE %.5f displayed %.5f\n",axis,stride,reconstructed/old,rounded/old);
            c.expect(reconstructed/old<(stride==4?.439:.619));
            c.expect(rounded/old<(stride==4?.463:.626));
        }
        // A sample two pixels farther from the near side can change
        // the residual. Integer poses, quiet spans and wide spans cannot.
        int active=0;
        for(int spread:{0,1,4,8,12,17,24,32,64})for(int sign:{1,-1})for(int phase=0;phase<=16;phase++) {
            f2 uv{(14.5f+(axis?0.f:phase/16.f))/w,(14.5f+(axis?phase/16.f:0.f))/w};
            auto setup=[&](int witness) {
                for(int j=11;j<=18;j++)for(int i=11;i<=18;i++) {
                    int dx=(axis?j:i)-14;
                    int v=96+(dx>=1?spread:0)+(dx==-2?witness:0);
                    int k=3*(j*w+i);
                    pixels[k]=pixels[k+1]=pixels[k+2]=float(v)/255.f;
                }
            };
            auto predict=[&](int witness,float travel) {
                setup(witness);
                return afwseed::surfaceDetail(color,uv,color.sample(uv),1.f,false,travel).x;
            };
            float a=predict(0,1.f),b=predict(sign*12,1.f);
            if(spread<2 || spread>=32 || phase==0 || phase==16)c.expect(std::abs(a-b)<.000001f);
            if(std::abs(a-b)>.10f/255.f)++active;
            c.expect(predict(0,1.f/64.f)==predict(sign*12,1.f/64.f));
        }
        c.expect(active>0);
    }
    std::printf("AFW delayed-wave checks %d failures %d\n",c.tests,c.failed);
    return c.failed!=0;
}

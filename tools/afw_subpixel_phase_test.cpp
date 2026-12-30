// Measure subpixel phase against analytic waves on both axes. Native data
// are rounded first, as on an 8-bit game surface. Preserve exact samples.
#include "../mod/src/afwseed.h"
#include <cmath>
#include <cstdio>
using namespace afwref;
int main() {
    constexpr int w=32;
    std::vector<float> pixels(w*w*3);
    const Col image{w,w,pixels.data()};
    int failed=0,active=0;
    for(int axis=0;axis<2;++axis)for(int direction:{-1,1})for(int period:{4,5}) {
        double before=0.,after=0.,displayed=0.;
        const double f=period/16.;
        for(int angle=0;angle<128;++angle) {
            auto sample=[&](double p){
                return 128.+16.*sin(6.283185307179586*(angle/128.+f*p*direction));
            };
            for(int y=0;y<w;++y)for(int x=0;x<w;++x) {
                const float code=float(round(sample((axis?y:x)-14)))/255.f;
                for(int ch=0;ch<3;++ch)pixels[3*(y*w+x)+ch]=code;
            }
            for(int k=0;k<=64;++k) {
                const float t=k/64.f;
                const f2 uv{(14.5f+(axis?0.f:t))/w,(14.5f+(axis?t:0.f))/w};
                const f3 core=image.sample(uv),out=afwseed::surfaceDetail(image,uv,core);
                if((k==0 || k==64) && out.x!=core.x)++failed;
                if(out.x!=out.y || out.y!=out.z)++failed;
                // From rest to 1/8 pixel, leave the previous reconstruction
                // unchanged. Recover the full correction by 1/4 pixel.
                if(k==16 || k==48) {
                    auto value=[&](float travel2){
                        return afwseed::surfaceDetail(image,uv,core,1.f,false,travel2).x;
                    };
                    const float hold=value(0.f),on=value(1.f/16.f);
                    if(hold!=value(1.f/64.f) || on!=out.x)++failed;
                    if(fabsf(on-hold)>.751f/255.f)++failed;
                    if(fabsf(on-hold)>.1f/255.f)++active;
                    const float half=value(5.f/128.f);
                    if(half<std::min(hold,on)-1e-6f || half>std::max(hold,on)+1e-6f)++failed;
                }
                if(k==0 || k==64)continue;
                const double target=sample(t);
                before+=fabs(255.*core.x-target);
                after+=fabs(255.*out.x-target);
                displayed+=fabs(round(255.*out.x)-target);
            }
        }
        const double limit=period==4?.48:.64;
        std::printf("axis%d sign%d cycles%d/16 relative MAE %.5f quantized %.5f\n",
            axis,direction,period,after/before,displayed/before);
        if(after>=before*limit || displayed>=before*(limit+.025))++failed;
    }
    if(!active)++failed;
    std::printf("AFW subpixel phase failures %d\n",failed);
    return failed!=0;
}

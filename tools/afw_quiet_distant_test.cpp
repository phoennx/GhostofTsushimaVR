// Keep the distant color adjustment within the same two validated donors.
// Only the weight changes. The caller supplies tile, age, ownership and motion evidence.
#include "../mod/src/afwseed.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
using namespace afwref;
using namespace afwseed;

int main() {
    float constants[128]{};
    K k{constants};
    int n=0;
    auto require=[&](bool good,const char* why){
        if(!good) {
            std::fprintf(stderr,"distant weight %d %s\n",n,why);
            std::exit(1);
        }
        ++n;
    };
    for (float white : {0.f, 80.f, 200.f, 320.f, -200.f}) {
        constants[7] = white;
        for(bool horizon:{false,true}) {
            Cand f{},h{};
            h.tz=horizon?INFINITY:35.f;
            const float still=horizon?.18f:.5f;
            const float onset=horizon?24.f:16.f;
            for(float prior:{0.f,.12f,.24f,.5f,.75f,1.f}) {
                for(float z:{8.f,15.99f,16.f,17.f,18.f,19.f,20.f,23.f,33.f}) {
                    f.tz=z;
                    for(int i=0;i<=255;i++) {
                        const float span=i/255.f;
                        const float w=quietDistantWeight(k,f,h,still,span,prior);
                        require(w>=prior && w<=1.f,"convex combination");
                        require((w-prior)*i<=7.0001f,"seven-code bound");
                        require(w-prior<=.75f*(1.f-prior)+1.e-6f,"retained fresh color");
                        if(z<=16.f || i<=onset || prior==1.f)require(w==prior,"no lift");
                        else require(w>prior,"distant contrast");
                        for(float hold:{0.f,.12f,still-.001f}) {
                            require(quietDistantWeight(k,f,h,hold,span,prior)==prior,"unsettled");
                        }
                    }
                }
                f.tz=22.f;
                const float span=(onset+8.f)/255.f;
                const float full=quietDistantWeight(k,f,h,still,span,prior);
                const float target=std::min(.75f*(1.f-prior),7.f/(onset+8.f));
                require(fabsf(full-prior-target)<2.e-7f,"settled upper bound");
                f.tz=18.f;
                const float middle=quietDistantWeight(k,f,h,still,span,prior);
                require(fabsf(middle-prior-.5f*target)<2.e-7f,"distance transition");
                f.tz=22.f;
                const float half=quietDistantWeight(k,f,h,still,(onset+4.f)/255.f,prior);
                require(fabsf(half-prior-.5f*std::min(.75f*(1.f-prior),7.f/(onset+4.f)))<2.e-7f,
                        "contrast transition");
            }
        }
    }
    std::printf("distant weight %d cases passed\n",n);
}

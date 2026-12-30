// In a slowly varying surface, a second eye can confirm the phase term.
// It may adjust the gain of an existing scalar only on an agreed ray.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;

int main() {
    constexpr int w=16, c=7;
    std::vector<float> f(w*w*3), h(w*w*3);
    Col A{w,w,f.data()}, H{w,w,h.data()};
    int count=0, bad=0;
    for(int axis:{0,1}) for(int polarity:{-1,1}) for(int offset:{32,100,210}) {
        // At t=1/2, the delayed center is 1 code above the offset.
        // D2=1.5, D4=3 and the odd term vanishes. The held increment
        // is .1875 + .17578125 * amount, with original amount 1/8.
        const float stripe[6]={-1,-2,0,2,1,0};
        for(int y=0;y<w;y++) for(int x=0;x<w;x++) for(int channel=0;channel<3;channel++) {
            int i=std::clamp((axis?y:x)-c+2,0,5);
            h[3*(y*w+x)+channel]=(offset+polarity*stripe[i])/255.f;
        }
        const f2 uv={(c+(axis?.5f:1.f))/w,(c+(axis?1.f:.5f))/w};
        const f2 eye={(c+.5f)/w,(c+.5f)/w};
        const f3 core=H.sample(uv);
        for(int k=0;k<10;k++) {
            int v=k==1 ? 0 : k==2 ? 6 : k==3 ? -5 : 3;
            for(int y=0;y<w;y++) for(int x=0;x<w;x++) for(int channel=0;channel<3;channel++) {
                // Pure chroma disagreement must never tint the correction.
                int q=(k==4 && channel!=1) ? (channel ? 12 : -14) : v;
                f[3*(y*w+x)+channel]=(offset+polarity*q)/255.f;
            }
            const float travel=k==6 ? 0.f : k==7 ? .015625f : k==8 ? .0390625f : 1.f;
            const float weight=k==9 ? 0.f : 1.f;
            const Col* vote=k==5 ? nullptr : &A;
            f3 out=afwseed::surfaceDetail(H,uv,core,weight,true,travel,0.f,nullptr,eye,vote);
            const float amount=k==1 ? .068359375f : (k==2 || k==3 || k==5) ? .125f : 1.f;
            const float trust=k==6 || k==7 ? 0.f : k==8 ? .5f : 1.f;
            const float expected=1.f+weight*(.1875f+trust*.17578125f*amount);
            for(float actual:{out.x,out.y,out.z}) {
                count++;
                if(fabsf(polarity*(actual*255.f-offset)-expected)>.00015f) {
                    if(bad++<12) std::printf("axis %d sign %d offset %d case %d expected %.6f got %.6f\n",
                        axis,polarity,offset,k,expected,polarity*(actual*255.f-offset));
                }
            }
        }
    }
    std::printf("AFW direction-confirmed phase %d checks, %d failed\n",count,bad);
    return bad ? 1 : 0;
}

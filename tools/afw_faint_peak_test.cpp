// A fractional sample of a one-pixel stripe can lie above every
// filtered neighbor even though it is below the actual stripe.
// A confirming second eye may preserve the same eye's signed residual.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;

int main(){
    constexpr int w=16,c=7;
    std::vector<float> held(w*w*3),fresh(w*w*3);
    Col a{w,w,fresh.data()},b{w,w,held.data()};
    int cases=0,failed=0;
    for(int axis:{0,1}) for(int sign:{-1,1}) for(int level:{32,100,210})
    for(int clear:{0,1}) for(int k=0;k<22;k++){
        const float stripe=k==8?12.f:k==9?10.f:k==10?1.f:k==14?16.f:k==15?24.f:4.f;
        const float vote=k==1?2.f:k==2?8.f:k==7?6.f:k==8?8.f:k==9?7.f:k==14?10.5f:k==15?15.f:k==16?2.375f:k==17?6.25f:4.f;
        for(int y=0;y<w;y++) for(int x=0;x<w;x++) for(int ch=0;ch<3;ch++){
            const int pos=3*(y*w+x)+ch;
            held[pos]=(level+sign*((axis?y:x)==c+1?stripe:0.f))/255.f;
            // Opposite-eye red and blue play no role in the vote.
            const float target=(k==11 && ch!=1)?(ch==0?-14.f:14.f):vote;
            fresh[pos]=(level+sign*target)/255.f;
        }
        const f2 uv={(c+(axis?.5f:1.f))/w,(c+(axis?1.f:.5f))/w};
        const f2 eye={(c+.5f)/w,(c+.5f)/w};
        const f3 core=b.sample(uv);
        const float travel=k==3?0.f:k==4?.015625f:k==5?.0390625f:1.f;
        const float weight=k==12?.5f:k==13?0.f:1.f;
        const Col* witness=k==6?nullptr:&a;
        const float rangeM=k==18 ? 1.9f : k==19 ? 2.f : k==20 ? 2.25f : k==21 ? 2.5f : 4.f;
        const f3 out=afwseed::surfaceDetail(b,uv,core,weight,clear!=0,travel,0.f,nullptr,eye,witness, false,rangeM);
        // At a half-pixel offset D2 is half the stripe and D4 the
        // whole stripe. The ordinary phase increment was zero because
        // the local, interpolated maximum was already reached.
        const float nearGain=!clear || k==21 ? 1.f : k==20 ? .5f : 0.f;
        const float adjustment=k>=18 ? .234375f*nearGain : k==0 || k==11 || k==12?.234375f:
                               k==5?.1171875f:k==7?.029296875f:k==8?.328125f:
                               k==9?.3515625f:k==14?7.f/24.f:k==16?.125f:0.f;
        const float cubic=stripe>=12.f?stripe*.09375f:stripe==10.f?.859375f:stripe/16.f;
        // The neighboring samples limit an isolated stripe to two
        // display levels even when its cubic prediction goes farther.
        const float expected=.5f*stripe+weight*std::min(2.f,cubic+adjustment);
        for(float value:{out.x,out.y,out.z}){
            const float result=sign*(value*255.f-level);
            cases++;
            if(fabsf(result-expected)>.00018f || result<0.f || result>stripe){
                if(failed++<8)std::printf("axis %d sign %d level %d case %d got %.7f expected %.7f\n",
                                         axis,sign,level,k,result,expected);
            }
        }
    }
    std::printf("AFW signed faint peaks, %d checks, %d failed\n",cases,failed);
    return failed?1:0;
}

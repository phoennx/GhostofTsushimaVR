#include "stereo_ao.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <initializer_list>
int main(){
    int tested=0;
    for(float sign:{-1.f,1.f})for(float x:{-.34f,-.184f,0.f,.181f,.41f})
    for(float y:{-.031f,0.f,.030f})for(float f:{.43f,1.266f,1.765f}) {
        const std::uint64_t size=std::uint64_t(2048)<<32|2688;
        float frame[40]={}, before[40];
        std::memcpy(frame,&size,8);
        float* p=frame+24;
        p[0]=f; p[5]=1.765f; p[8]=x; p[9]=y; p[11]=sign; p[14]=.015f;
        frame[6]=1/p[0];frame[7]=1/p[5];frame[8]=2*frame[6];frame[9]=-2*frame[7];
        frame[10]=-frame[6];frame[11]=frame[7];frame[23]=42;
        std::memcpy(before,frame,sizeof before);
        assert(!stereo_ao::correct(frame,size+1));
        assert(stereo_ao::correct(frame,size)==(x!=0 || y!=0));
        for(int i=0;i<40;++i)if(i!=10&&i!=11)assert(frame[i]==before[i]);
        for(float depth:{.03f,.5f,3.f,150.f})for(float u:{.02f,.5f,.98f})for(float v:{0.f,.25f,.97f}){
            float vx=(u*frame[8]+frame[10])*depth,vy=(v*frame[9]+frame[11])*depth;
            assert(std::abs(vx*p[0]/depth+sign*x-(2*u-1))<1e-5f);
            assert(std::abs(vy*p[5]/depth+sign*y-(1-2*v))<1e-5f);
            ++tested;
        }
        p[8]=std::numeric_limits<float>::quiet_NaN();assert(!stereo_ao::correct(frame,size));
        p[8]=.35f;frame[10]=5.f;assert(!stereo_ao::correct(frame,size));
    }
    printf("PASS %d XeGTAO eye-space round trips, both signs, centered, invalid and other bytes unchanged\n",tested);
}

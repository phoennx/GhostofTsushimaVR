#include "sun_range.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <limits>
#include <initializer_list>
// Enter the actual Windows x64 fit gate with the same register and stack layout.
extern "C" __attribute__((naked,noinline)) void fit(void*,void*,float*,float){
    __asm__ volatile(
        "pushq %r13\n\tpushq %rsi\n\tsubq $104,%rsp\n\t"
        "movaps %xmm6,0x50(%rsp)\n\tmovaps %xmm7,0x30(%rsp)\n\t"
        "movss %xmm3,0x44(%rsp)\n\tmovups (%r8),%xmm6\n\t"
        "movq %rcx,%r13\n\tmovq %rdx,%rsi\n\tjmp gvSunFitGate");
}
extern "C" __attribute__((naked,noinline)) void doneFit(){
    __asm__ volatile(
        "movups %xmm6,(%r8)\n\tmovaps 0x50(%rsp),%xmm6\n\tmovaps 0x30(%rsp),%xmm7\n\t"
        "addq $104,%rsp\n\tpopq %rsi\n\tpopq %r13\n\tretq");
}
int main(){
    float cam[512]={}; std::uint32_t record[64]={};
    gvFitContinue=(void*)doneFit;
    gvSunView=(uintptr_t)cam;gvSunManager=0x120001234ull;
    std::memcpy(record+0xa0/4,&gvSunManager,8);
    record[0xc0/4]=1024;
    auto go=[&](float x,float y,float d,float old,float expected){
        cam[0x680/4]=x;cam[0x684/4]=y;
        float v[]={old,old,123.5f,97.f};
        fit(cam,record,v,d);
        assert(fabsf(v[0]-expected)<.02f && v[1]==v[0] && v[2]==123.5f && v[3]==97.f);
    };
    const float x=1.881f,y=1.963f;
    go(x,y,1888,7558,7558);
    assert(gvFitSeen.load()==15u);
    gvFitMin=2.7f;
    for(int i=0;i<4;++i){
        record[0xa8/4]=i;
        for(float d:{910.f,1888.f,3000.f,20000.f}){
            go(x,y,d,d*4.f,d*std::sqrt(x*x+y*y));
            assert(gvFitRecords[i].farPlane==d && gvFitRecords[i].before==d*4 && gvFitRecords[i].size==1024);
        }
    }
    go(x,y,1888,4000,4000);
    go(0,y,1888,7558,7558);
    go(std::numeric_limits<float>::quiet_NaN(),y,1888,7558,7558);
    go(x,y,-1,7558,7558);
    gvFitMin=3.f;
    go(x,y,1888,7558,5664);
    gvSunView=0;go(x,y,1888,7558,7558);
    gvSunView=(uintptr_t)cam;gvSunManager=0x1234ull;go(x,y,1888,7558,7558);
    assert(gvFitUses==17 && gvFitSeen.load()==127u);
    gvFitSeen=0;go(x,y,1888,7558,7558);assert(gvFitSeen==3u);
    gvSunView=0;gvFitSeen=0;go(x,y,1888,7558,7558);assert(gvFitSeen==1u);
    puts("PASS shadow fit: recorded VR lens, 4 cascades, depth, minimum coverage, view and owner exclusions");
}

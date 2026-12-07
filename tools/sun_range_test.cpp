// Execute the same Windows x64 assembly gate used in the VR DLL.
#include "sun_range.h"
#include <cassert>
#include <cstdio>
#include <limits>

extern "C" __attribute__((naked,noinline)) float runGate(std::uintptr_t,const void*,float) {
    __asm__ volatile(
        "pushq %r13\n\tpushq %rsi\n\tsubq $24,%rsp\n\tmovaps %xmm8,(%rsp)\n\t"
        "movq %rcx,%r13\n\tmovq %rdx,%rsi\n\tmovaps %xmm2,%xmm8\n\tjmp gvSunRangeGate");
}
extern "C" __attribute__((naked,noinline)) void finishGate() {
    __asm__ volatile(
        "movaps %xmm8,%xmm0\n\tmovaps (%rsp),%xmm8\n\taddq $24,%rsp\n\t"
        "popq %rsi\n\tpopq %r13\n\tretq");
}
int main() {
    using sun_range::eligible;
    constexpr std::uintptr_t view=0x123456780000ULL;
    alignas(16) std::uint32_t manager[128]{};
    gvSunContinue=(void*)finishGate;
    constexpr float lens=2.199f;
    assert(eligible(true,false,1.f,lens));
    assert(!eligible(false,false,1.f,lens));
    assert(!eligible(true,true,1.f,lens));
    assert(!eligible(true,false,1.6f,lens));
    assert(!eligible(true,false,1.f,1.5f));
    assert(!eligible(true,false,1.f,3.1f));
    assert(!eligible(true,false,1.f,std::numeric_limits<float>::quiet_NaN()));
    assert(runGate(view,manager,lens)==lens);
    gvSunView=view;
    assert(runGate(view+1,manager,lens)==lens);
    for (unsigned kind=1;kind<5;++kind) {
        manager[0x1c0/4]=kind;
        assert(runGate(view,manager,lens)==lens);
    }
    manager[0x1c0/4]=0;
    assert(runGate(view,manager,.35f)==.35f);
    assert(runGate(view,manager,.9f)==.9f);
    assert(runGate(view,manager,1.1f)==1.1f);
    assert(gvSunUses==0);
    for (unsigned i=0;i<1024;++i) {
        assert(runGate(view,manager,lens)==1.1f);
        assert(runGate(view+8,manager,lens)==lens);
    }
    gvSunView=0;
    assert(runGate(view,manager,lens)==lens);
    assert(gvSunUses==1024);
    puts("PASS sun gate: wide directional view, camera identity, other lights, narrow lens, disable");
}

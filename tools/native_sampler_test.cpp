// Execute the production x64 allocation sites with both real continuations
// replaced by test returns. No game, runtime, GPU or driver hooks required.
#include <windows.h>
#include <cassert>
#include <cstdio>
#include <atomic>
#include <thread>
#include <vector>
#include <cstdint>
#include <cstddef>
#define GOTVR_SAMPLER_UNIT
#include "../mod/src/native_sampler.inc"
struct Bank {
    char unused[12]{};
    unsigned limit=2048;
    char pad[144]{};
    unsigned head=64;
};
static_assert(offsetof(Bank,head)==0xa0);
extern "C" unsigned enter(Bank*,unsigned,void (*)(),uintptr_t);
extern "C" void copied(), exhausted();
__asm__(".text\n"
    ".globl enter\nenter:\n"
    "pushq %rdi\npushq %rbx\nmovq %rcx,%rdi\nmovl %edx,%ebx\njmpq *%r8\n"
    ".globl copied\ncopied:\n"
    "movl %ebx,%eax\njmp 3f\n"
    ".globl exhausted\nexhausted:\n"
    "testl %ebx,%ebx\njnz 4f\nmovl $-1,%eax\n"
    "3:\ncmpl $0x12345678,%r9d\njne 4f\npopq %rbx\npopq %rdi\nretq\n"
    "4:\nud2\n");
int main(){
    void (*fn[])()={gvSamplerBind0,gvSamplerBind1,gvSamplerBind2};
    for(unsigned i=0;i<3;i++){
        gvSamplerNext[i]=(void*)copied;
        gvSamplerFull[i]=(void*)exhausted;
        auto claim=[&](Bank& b,unsigned n){return enter(&b,n,fn[i],0x12345678);};
        Bank b;
        for(unsigned at: {0u,63u,64u,2016u,2039u,2040u,2047u,2048u,2056u,~0u})
            for(unsigned n: {0u,1u,2u,8u,9u,16u,32u,~0u}){
                b.head=at;
                bool ok=at>=64 && at<b.limit && n && n<=b.limit-at;
                unsigned x=claim(b,n);
                assert(x==(ok?at:~0u));
                assert(b.head==(ok?at+n:at));
            }
        b.head=64;
        std::atomic<unsigned> used[2048]{};
        std::vector<std::thread> threads;
        for(int j=0;j<8;++j)threads.emplace_back([&]{
            for(int k=0;k<3000;k++){
                auto idx=claim(b,1);
                if(idx!=~0u){assert(idx>=64 && idx<2048);assert(used[idx].fetch_add(1)==0);}
            }
        });
        for(auto& t:threads)t.join();
        assert(b.head==2048);
        for(int k=64;k<2048;k++)assert(used[k]==1);
    }
    assert(gvSamplerExhausted>=3*(24000-1984));
    puts("PASS actual 3 x64 reservation sites, exact fit, overrun, invalid range, 2056, source preserved, 72000 parallel requests");
}
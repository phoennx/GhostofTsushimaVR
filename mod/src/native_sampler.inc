// D3D12 reserves samplers [0,64) for stable entries and initializes the
// entire heap at creation. The three native binders used an unchecked
// fetch-add then CopyDescriptorsSimple. A bad CPU copy and a bad *GPU*
// root table are both possible. Preserve the original CALL in the image.
// Reserve the whole range or bind the initialized table at zero without
// copying anything. Never wrap into an in-flight range or rewind the heap.
extern "C" {
    void *gvSamplerNext[3]={};
    void *gvSamplerFull[3]={};
    volatile LONG gvSamplerExhausted=0;
    void gvSamplerBind0();
    void gvSamplerBind1();
    void gvSamplerBind2();
}
#define GV_SAMPLER_RESERVE(I, OFF) \
    ".globl gvSamplerBind" #I "\n" \
    "gvSamplerBind" #I ":\n" \
    "testl %edx, %edx\n" \
    "jz 2f\n" \
    "movl 0xa0(%rdi), %eax\n" \
    "1:\n" \
    "cmpl $64, %eax\n" \
    "jb 2f\n" \
    "movl %eax, %r10d\n" \
    "addl %edx, %r10d\n" \
    "jc 2f\n" \
    "cmpl 0xc(%rdi), %r10d\n" \
    "ja 2f\n" \
    "lock cmpxchgl %r10d, 0xa0(%rdi)\n" \
    "jne 1b\n" \
    "movl %eax, %ebx\n" \
    "jmpq *gvSamplerNext+" #OFF "(%rip)\n" \
    "2:\n" \
    "lock incl gvSamplerExhausted(%rip)\n" \
    "xorl %ebx, %ebx\n" \
    "jmpq *gvSamplerFull+" #OFF "(%rip)\n"
__asm__(".text\n" GV_SAMPLER_RESERVE(0,0) GV_SAMPLER_RESERVE(1,8) GV_SAMPLER_RESERVE(2,16));
#undef GV_SAMPLER_RESERVE

#ifndef GOTVR_SAMPLER_UNIT
namespace native_sampler {
static bool install() {
    // All three sites use RDI = bank, EDX = requested count, R9 = source,
    // EBX = output index. Both continuations overwrite EAX/RCX/R10.
    // Match the full ABI and heap contract before changing any site.
    const u32 delta=game_layout::updated?0u:0x200u;
    const u32 sites[]={0x4f76d3u+delta,0x4f7c1du+delta,0x4f8030u+delta};
    const Sig contract[]={
        {"sampler count",0x5090abu+delta,"C7 44 24 38 01 00 00 00 C7 44 24 3C 00 08 00 00"},
        {"sampler reserve",0x4fb5b5u+delta,"0F 57 C0 89 83 A8 00 00 00 C7 83 A4 00 00 00 40 00 00 00 C7 83 A0 00 00 00 40 00 00 00"},
        {"sampler initialization",0x4fb600u+delta,"4C 8B 0E 44 8B C7 44 0F AF 83 98 00 00 00 48 8B D5 48 8B CE 4C 03 43 18 41 FF 91 B0 00 00 00 FF C7 41 3B 7E 04"}
    };
    for (const auto &s:contract) if(!checkSig(s)) {logf("GPU sampler layout mismatch: %s",s.name);return false;}
    void *handlers[]={(void*)gvSamplerBind0,(void*)gvSamplerBind1,(void*)gvSamplerBind2};
    for(unsigned i=0;i<3;++i) {
        Sig copy{"sampler table",sites[i],
            "F0 0F C1 9F A0 00 00 00 48 8B 0D ?? ?? ?? ?? 44 8B C3 44 0F AF 87 98 00 00 00 8B 47 08 89 44 24 20 4C 8B 11 4C 03 47 18 41 FF 92 C0 00 00 00 48 8B 0F"};
        if(!checkSig(copy))return false;
        gvSamplerNext[i]=g_base+sites[i]+8;
        gvSamplerFull[i]=g_base+sites[i]+47;
    }
    for (unsigned i=0;i<3;++i) {
        auto *site=g_base+sites[i];
        const auto made=MH_CreateHook(site,handlers[i],nullptr);
        const auto enabled=made==MH_OK?MH_EnableHook(site):made;
        if(enabled!=MH_OK) {
            if(made==MH_OK)MH_RemoveHook(site);
            for(unsigned j=0;j<i;++j) MH_RemoveHook(g_base+sites[j]);
            logf("GPU sampler guard site %u: %s",i,MH_StatusToString(enabled));
            return false;
        }
    }
    return true;
}
static void report() {
    static DWORD last=0;
    const DWORD now=static_cast<DWORD>(InterlockedCompareExchange(&gvSamplerExhausted,0,0));
    if(now!=last) {
        logf("GPU SAMPLER GUARD: %lu exhausted tables used the initialized fallback (%lu total), no out-of-range copy or bind",now-last,now);
        last=now;
    }
}
} // namespace native_sampler
#endif

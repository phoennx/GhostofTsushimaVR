#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cmath>

// The native CSM builder rounds camera+678 up to a lens bucket and uses
// 0.9 / bucket to place each intermediate split. The VR visibility lens
// is deliberately wide. Do not let it also shorten the sun's ranges.
// Keep the wide lens in the actual fit, projection and culling calculations.
namespace sun_range {
inline bool eligible(bool vr,bool flat,float authored,float widened) {
    return vr && !flat && std::isfinite(authored) && std::isfinite(widened) &&
           authored>=.2f && authored<=1.5f && widened>1.5f && widened<=3.f &&
           widened>authored;
}
}
extern "C" {
alignas(8) std::atomic<std::uintptr_t> gvSunView{0};
alignas(8) std::atomic<std::uint64_t> gvSunUses{0};
alignas(4) extern const float gvSunReference=1.1f;
void* gvSunContinue=nullptr;
}
// R13 holds the camera, RSI the light manager. No calls or stack writes.
// XMM8 is the local divisor. The trampoline replays the displaced load of
// 0.9 into XMM14, then native xor r15d,r15d overwrites all arithmetic flags.
// Only the primary directional class uses the regular three-split policy.
extern "C" __attribute__((naked,noinline)) void gvSunRangeGate() {
    __asm__ volatile(
        "cmpq gvSunView(%rip), %r13\n\t"
        "jne 1f\n\t"
        "cmpl $0, 0x1c0(%rsi)\n\t"
        "jne 1f\n\t"
        "ucomiss gvSunReference(%rip), %xmm8\n\t"
        "jbe 1f\n\t"
        "minss gvSunReference(%rip), %xmm8\n\t"
        "lock incq gvSunUses(%rip)\n\t"
        "1: jmp *gvSunContinue(%rip)\n\t");
}

// The retail wide-lens fit uses the far plane half-diagonal as the
// orthographic radius. The game reconstructs X from the 16:9 desktop aspect,
// even though it intersects the receivers against the actual VR tangents.
// Only replace XY in that path. Z still covers the original caster depth.
// XMM0 and XMM7 are overwritten immediately, and the next cmp writes flags.
extern "C" {
std::uintptr_t gvSunManager=0;
void* gvFitContinue=nullptr;
std::atomic<std::uint64_t> gvFitUses{0};
// Sticky evidence of the furthest path reached. The following compares
// overwrite flags. No extra scratch registers or calls on the render thread.
std::atomic<unsigned> gvFitSeen{0};
std::atomic<float> gvFitMin{0};
struct SunFitRecord {
    std::atomic<float> farPlane{0},before{0},after{0};
    std::atomic<std::uint32_t> size{0};
};
SunFitRecord gvFitRecords[4]{};
}
static_assert(sizeof(SunFitRecord)==16 && offsetof(SunFitRecord,size)==12);
extern "C" __attribute__((naked,noinline)) void gvSunFitGate() {
    __asm__ volatile(
        "testl $1,gvFitSeen(%rip)\n\tjnz 6f\n\tlock orl $1,gvFitSeen(%rip)\n\t6:\n\t"
        "cmpq gvSunView(%rip),%r13\n\tjne 9f\n\t"
        "testq %r13,%r13\n\tjz 9f\n\t"
        "testl $2,gvFitSeen(%rip)\n\tjnz 6f\n\tlock orl $2,gvFitSeen(%rip)\n\t6:\n\t"
        "pushq %rax\n\t"
        "movq gvSunManager(%rip),%rax\n\t"
        "cmpq %rax,0xa0(%rsi)\n\tjne 8f\n\t"
        // Positive IEEE values: reject negative, NaN, stale and extreme fields.
        "testl $4,gvFitSeen(%rip)\n\tjnz 6f\n\tlock orl $4,gvFitSeen(%rip)\n\t6:\n\t"
        "cmpl $0x3f000000,0x680(%r13)\n\tjb 8f\n\t"
        "cmpl $0x41000000,0x680(%r13)\n\tja 8f\n\t"
        "cmpl $0x3f000000,0x684(%r13)\n\tjb 8f\n\t"
        "cmpl $0x41000000,0x684(%r13)\n\tja 8f\n\t"
        "testl $8,gvFitSeen(%rip)\n\tjnz 6f\n\tlock orl $8,gvFitSeen(%rip)\n\t6:\n\t"
        "cmpl $0x3f800000,gvFitMin(%rip)\n\tjbe 8f\n\t"
        "testl $16,gvFitSeen(%rip)\n\tjnz 6f\n\tlock orl $16,gvFitSeen(%rip)\n\t6:\n\t"
        "cmpl $0x42c80000,0x4c(%rsp)\n\tjb 8f\n\t"
        "cmpl $0x49742400,0x4c(%rsp)\n\tja 8f\n\t"
        "testl $32,gvFitSeen(%rip)\n\tjnz 6f\n\tlock orl $32,gvFitSeen(%rip)\n\t6:\n\t"
        "movss 0x680(%r13),%xmm7\n\tmulss %xmm7,%xmm7\n\t"
        "movss 0x684(%r13),%xmm0\n\tmulss %xmm0,%xmm0\n\t"
        "addss %xmm0,%xmm7\n\tsqrtss %xmm7,%xmm7\n\t"
        "maxss gvFitMin(%rip),%xmm7\n\t"
        "mulss 0x4c(%rsp),%xmm7\n\t"
        "ucomiss %xmm7,%xmm6\n\tjbe 8f\n\t"
        "testl $64,gvFitSeen(%rip)\n\tjnz 6f\n\tlock orl $64,gvFitSeen(%rip)\n\t6:\n\t"
        "movl 0xa8(%rsi),%eax\n\tcmpl $3,%eax\n\tja 7f\n\t"
        "shlq $4,%rax\n\tpushq %rdx\n\tleaq gvFitRecords(%rip),%rdx\n\t"
        "addq %rdx,%rax\n\tmovzwl 0xc0(%rsi),%edx\n\t"
        "movss 0x54(%rsp),%xmm0\n\tmovss %xmm0,(%rax)\n\t"
        "movss %xmm6,4(%rax)\n\tmovss %xmm7,8(%rax)\n\t"
        "movl %edx,12(%rax)\n\tpopq %rdx\n\t"
        "7: unpcklps %xmm7,%xmm7\n\tmovsd %xmm7,%xmm6\n\t"
        "lock incq gvFitUses(%rip)\n\t"
        "8: popq %rax\n\t9: jmp *gvFitContinue(%rip)\n\t");
}

// Only the scene light upload calls are subject to the record limit.
// Both the normal render and the same-frame replay use this engine function.
namespace light_upload_guard {
using Copy=void(*)(void*,void*,u64,void*,u64,u64);
static Copy original=nullptr;
static uintptr_t upload=0, owner=0;
using Commit=void(*)(u8*);
static Commit commitOriginal=nullptr;
static SRWLOCK commitLock=SRWLOCK_INIT;
static void commit(u8* batch) {
    using namespace render_lifetime;
    auto* scene=reinterpret_cast<u8*>(owner);
    auto value=[](u8* p,int off)->int& { return *reinterpret_cast<int*>(p+off); };
    // All four atomic appends originate in this short leaf routine. Reserve
    // against the same base the native code will use, even on parallel jobs.
    AcquireSRWLockExclusive(&commitLock);
    const LightCounts used{value(scene,0x28c),value(scene,0x498),value(scene,0x4b8),value(scene,0x4c8)};
    const LightCounts ask{value(batch,0xc0),value(batch,0xd0),value(batch,0xe0),value(batch,0x1b0)};
    const int capacity=clip(value(scene,0x290),1024), local=clip(value(batch,0xc4),512);
    const auto fit=fitBatch(used,ask,capacity,local,*reinterpret_cast<u8**>(batch+0xc8),
                           *reinterpret_cast<u8**>(batch+0xd8),batch+0xf0);
    value(batch,0xc0)=fit.lights;
    value(batch,0xd0)=fit.small;
    value(batch,0xe0)=fit.large;
    value(batch,0x1b0)=fit.inlineCount;
    if (fit.lights) commitOriginal(batch);
    ReleaseSRWLockExclusive(&commitLock);
    if (fit.lights!=ask.lights || fit.small!=ask.small || fit.large!=ask.large || fit.inlineCount!=ask.inlineCount) {
        static std::atomic<u64> next{0};
        u64 last=next.load(std::memory_order_relaxed), now=GetTickCount64();
        if (now>=last && next.compare_exchange_strong(last,now+1000))
            logf("LIGHT BATCH: base %d, kept %d/%d, references %d/%d %d/%d %d/%d",used.lights,
                fit.lights,ask.lights,fit.small,ask.small,fit.large,ask.large,fit.inlineCount,ask.inlineCount);
    }
}
static bool installBatch() {
    const u32 start=GV_RVA(0x9B4720);
    if (!checkSig({"scene light batch",start,"48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 4C 8B 89 B8 00 00 00 48 8B D9 4C 8B 81 B0 00 00 00 8B 91 C0 00 00 00 48 8D 0D"})) return false;
    auto target=[](u8* after) {
        int32_t rel; memcpy(&rel,after-4,4);
        return (uintptr_t)after+rel;
    };
    if (target(g_base+start+0x2d)!=owner) return false;
    const u32 offsets[]={0x2d,0x7c,0xcb,0x110};
    const char* signatures[]={
        "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83 EC 20 4D 8B F1 4D 8B D0 48 8B F1 8B EA F0 0F C1 A9 8C 02 00 00",
        "4D 8B D8 4C 8B D1 44 8B CA F0 44 0F C1 89 98 04 00 00 B8 00 04 00 00",
        "4D 8B D8 4C 8B D1 44 8B CA F0 44 0F C1 89 B8 04 00 00 B8 00 04 00 00",
        "4D 8B D0 44 8B CA F0 44 0F C1 89 C8 04 00 00 B8 03 00 00 00"};
    for(unsigned i=0;i<4;++i) {
        auto* call=g_base+start+offsets[i];
        if (*call!=0xe8) return false;
        auto dest=target(call+5)-(uintptr_t)g_base;
        if (dest>=start || !checkSig({"light batch append",(u32)dest,signatures[i]})) return false;
    }
    return MH_CreateHook(g_base+start,(void*)commit,(void**)&commitOriginal)==MH_OK && commitOriginal;
}
static u64 width(void* wrapper) {
    // Same two loads as the native helper before CopyBufferRegion.
    void* record=nullptr;
    ID3D12Resource* resource=nullptr;
    if (wrapper) memcpy(&record,wrapper,sizeof record);
    if (record) memcpy(&resource,record,sizeof resource);
    if (!resource) return 0;
    const auto desc=resource->GetDesc();
    return desc.Dimension==D3D12_RESOURCE_DIMENSION_BUFFER ? desc.Width : 0;
}
static void copy(void* ctx, void* dst, u64 dstOffset, void* src, u64 srcOffset, u64 bytes) {
    const auto site=(uintptr_t)__builtin_return_address(0)-upload;
    const unsigned stride=render_lifetime::strideFor(site,(uintptr_t)dst-owner);
    if (stride) {
        const u64 dw=width(dst), sw=width(src);
        const u64 safe=render_lifetime::bounded(bytes,stride,dw,dstOffset,sw,srcOffset);
        if (safe!=bytes) {
            static std::atomic<unsigned> warnings{0};
            if (warnings.fetch_add(1,std::memory_order_relaxed)<8)
                logf("LIGHT UPLOAD: return +0x%llx, stride %u, bytes %llu -> %llu, destination %llu source %llu",
                     (u64)site,stride,bytes,safe,dw,sw);
            bytes=safe;
        }
        if (!bytes) return;
    }
    original(ctx,dst,dstOffset,src,srcOffset,bytes);
}
static bool install() {
    const u32 start=GV_RVA(0x580B50);
    if (!checkSig({"light list upload",start,"48 8B C4 55 57 41 55 41 57 48 83 EC 58"})) return false;
    u32 helper=0;
    for (auto s:render_lifetime::sites) {
        const u32 after=start+s.after;
        const u8* call=g_base+after-5;
        if (*call!=0xe8) return false;
        int32_t delta=0; memcpy(&delta,call+1,4);
        const u32 target=after+delta;
        if (helper && target!=helper) return false;
        helper=target;
    }
    if (!checkSig({"CopyBufferRegion wrapper",helper,"48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 30 48 8B 32"})) return false;
    upload=(uintptr_t)(g_base+start);
    owner=(uintptr_t)(g_base+GV_RVA(0x1EBC740));
    return MH_CreateHook(g_base+helper,(void*)copy,(void**)&original)==MH_OK && original;
}
}

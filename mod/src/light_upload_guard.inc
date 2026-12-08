// Only the scene light upload calls are subject to the record limit.
// Both the normal render and the same-frame replay use this engine function.
namespace light_upload_guard {
using Copy=void(*)(void*,void*,u64,void*,u64,u64);
static Copy original=nullptr;
static uintptr_t upload=0, owner=0;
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

#include "game_layout.h"
// trans.h - 0.22.72 AFW: the transparency layer, measured (docs/AFW_TRANSPARENCY_PLAN.md sections 2 and 3).
//
// Owner: "Drop the colour-based fire mask. Pass 56 is the complete list of transparent pixels: hook its pre/main in the pass table (as capPre), copy the
// HDR colour target before and after it, cover = |post - pre| -> publish beside the depth (section 2). In the resolve, where cover (A's or B's, union) > 0
// take this eye's OWN last render re-aimed by rotation only instead of A warped through the background depth (section 3)."
//
// What the simulator showed (0.22.72b..g, research switches kept in near.txt - see atBody):
//  - the colour DLSS is given is R8G8B8A8 after the tone map; the HDR scene is the R16G16B16A16_FLOAT target on the AA object at + 0x680;
//  - the pass bodies of the main view run in pass order on the game thread's context; copies made at the end of a body come out identical to the ones
//    at its start (its draws land later in the list), so the "after" copy is made at the start of a LATER body;
//  - pass 56 alone adds only a sky glow to the HDR scene; the smoke and the ground mist are pass 52, embers / sparks 50 .. 52, lantern glows 47 .. 49,
//    and nothing opaque changes from pass 45 on. So the layer is "what passes 45 .. 56 add": the before copy at the first main-view body with a pass
//    >= 45, the after copy at the first with a pass >= 57 - on pass 56's own thread (both through the engine's own transitions,
//    Res_Transition + Ctx_FlushBarriers);
//  - at the DLSS evaluate (after the depth copy dep::onVel made this tick) a compute pass writes cover = max channel |after - before| /
//    (eps + max channel before), 3 x 3 dilated, into the 4 LOW BITS of that depth copy (afwmath coverPack); the host reads it there (xrafw.h cover()).
// Fail closed: nothing is copied or folded until the target, its record, the pipeline and the two images are all there and the sizes match; a missing
// piece leaves the depth as it was (cover 0 = the host's warp as before). afw_trans_cover (gotvr.ini, 1) - the host's switch is the same key.
namespace trans {
// Only a measured pair can label a slot as having coverage. All 32-bit
// depth sequence numbers are usable, including zero after wrap.
static std::atomic<u64> coverSeq{UINT64_MAX};
static void invalidateCover() {coverSeq.store(UINT64_MAX,std::memory_order_relaxed);}
static u32 preFrame=0,preEpoch=0;
static u64 preCut=0;
static int preEye=-1;
static bool thisPair() {
    return preFrame==frameCtr() && preEpoch==g_renderEpoch.load() &&
           preCut==c_engineCuts.load() && preEye==g_camEye.load();
}
static constexpr u32 tableCount=16;
static u32 nextTable=0;
static u8 *aaSeen = nullptr; static std::atomic<int> scanLeft{0}; static std::atomic<ID3D12Resource *> colour{nullptr}; static std::atomic<u64> colourAt{0}, nColourStale{0};
// 0.22.116 (owner: "switching DLSS off mid game crashed it"; his log: c0000005 executing 0x64b in hRT -> trans::onBind - GetDesc on the DLSS colour
// remembered from DLSS's last evaluate, released with DLSS): the colour counts only while DLSS keeps evaluating (the last one within 1 s) and only while
// it is still a resource of the same kind as the one it is compared with (its vtable)
static inline bool colourFresh(u64 now, u64 at) { return at && now >= at && now - at <= 1000; }
// A matching vtable can outlive the COM object. The DLSS colour from
// the preceding evaluation is an identity only. Read dimensions and type
// while the evaluation owns the resource, never by calling the saved pointer.
struct SceneColour {
    ID3D12Resource *id;
    const void *vt;
    u64 width;
    u32 height;
};
static SceneColour scene{};
static SRWLOCK sceneLock=SRWLOCK_INIT;
static ID3D12Resource *liveColour(const void *likeVt=nullptr, SceneColour *info=nullptr) {
    auto *c=colour.load();
    if(!c)return nullptr;
    if(!colourFresh(GetTickCount64(),colourAt.load())) {nColourStale++;return nullptr;}
    AcquireSRWLockShared(&sceneLock);
    const SceneColour current=scene;
    ReleaseSRWLockShared(&sceneLock);
    if(info) {
        // Rendering needs a complete snapshot. Never mix a new resource
        // with the dimensions of the one it replaced.
        if(current.id!=c || !current.vt || (likeVt && current.vt!=likeVt)) {
            nColourStale++;return nullptr;
        }
        *info=current;
    } else {
        // Pointer-only diagnostics do not require a texture descriptor.
        if(((u64)c&7) || !readable(c,8) || !readable(*(void**)c,0x60) ||
           (likeVt && *(void**)c!=likeVt)) {nColourStale++;return nullptr;}
    }
    return c;
}
static u8 *colourRT = nullptr; static ID3D12Resource *colourRTNat = nullptr; static u8 *hdrRT = nullptr; static ID3D12Resource *hdr = nullptr;   /* 0.22.72b pass 56's HDR target (the DLSS colour is 8-bit, after the tone map) */ static std::atomic<u64> nScan{0};
// Cached native pointers do not own an engine render target. A loading/DLSS
// transition can replace HDR independently of the DLSS colour texture. Resolve
// the engine record FIRST; never call GetDesc through the remembered pointer.
static bool currentResource(u8 *rec, ID3D12Resource *expected, const void *vt) {
    if(!rec || !expected || !vt || taa::nativeRec(rec)!=expected) return false;
    return !((u64)expected&7) && readable(expected,8) && *(void**)expected==vt;
}
static bool currentHdr() {
    SceneColour info{};
    return liveColour(nullptr,&info) && currentResource(taa::resOf(hdrRT),hdr,info.vt);
}
static ID3D12Device *dev = nullptr; static ID3D12RootSignature *rs = nullptr; static ID3D12PipelineState *pso = nullptr; static ID3D12DescriptorHeap *heap = nullptr; static u32 step = 0;
static ID3D12Resource *pre = nullptr, *post = nullptr, *stB = nullptr, *rbB = nullptr; static u32 *rbP = nullptr; static u32 cw = 0, ch = 0; static DXGI_FORMAT cf = DXGI_FORMAT_UNKNOWN;
static D3D12_RESOURCE_STATES preSt = D3D12_RESOURCE_STATE_COPY_DEST, postSt = D3D12_RESOURCE_STATE_COPY_DEST; static bool tried = false, ready = false;
static std::atomic<int> havePre{0}, havePost{0}; static std::atomic<u64> nPre{0}, nPost{0}, nFold{0}, nSkipSize{0}, nSkipList{0}, nNoRT{0}, sSampled{0}, sCovered{0};
static std::atomic<int> &enabled = g_afwTrans;
static std::atomic<u32> pairFrame{0xFFFFFFFFu};   // 0.22.108 afwob.h: the tick (frameCtr) whose before AND after copies of the HDR target were both recorded (Plan B reads them in the second run)
static constexpr u32 kStatsCount = 9;
// An 8 by 8 output group shares a 10 by 10 coverage tile, including its clamped halo.
static const char kCs[] =
    "cbuffer K : register(b0) { uint4 sz; float4 prm; };\n"
    "Texture2D<float4> PRE : register(t0); Texture2D<float4> POST : register(t1); RWTexture2D<uint> Z : register(u0); RWBuffer<uint> ST : register(u1);\n"
    "groupshared float coverTile[100];\n"
    "float coverageAt(int2 p) {\n"
    "  float4 a = PRE.Load(int3(p, 0)), b = POST.Load(int3(p, 0)); float4 d = abs(b - a);\n"
    "  float ad = max(max(d.r, d.g), d.b); float m = ad / (prm.x + max(max(a.r, a.g), max(a.b, 0.0)));\n"
    "  if (prm.w > 0.0) m = min(m, ad / prm.w); return m == m ? m : 0.0;\n"
    "}\n"
    "[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID, uint3 group : SV_GroupID, uint3 local : SV_GroupThreadID, uint lane : SV_GroupIndex) {\n"
    "  bool inBounds = id.x < sz.x && id.y < sz.y;\n"
    "  if (prm.z > 0.5) { if (inBounds) Z[id.xy] = Z[id.xy] & ~15u; return; }\n"
    "  int2 origin = int2(group.xy * 8) - 1, mx = int2(sz.xy) - 1;\n"
    "  int2 p = origin + int2(lane % 10, lane / 10);\n"
    "  coverTile[lane] = coverageAt(clamp(p, int2(0, 0), mx));\n"
    "  if (lane < 36) {\n"
    "    uint halo = lane + 64; p = origin + int2(halo % 10, halo / 10);\n"
    "    coverTile[halo] = coverageAt(clamp(p, int2(0, 0), mx));\n"
    "  }\n"
    "  GroupMemoryBarrierWithGroupSync();\n"
    "  if (!inBounds) return;\n"
    "  float cv = 0.0; uint top = local.y * 10 + local.x;\n"
    "  [unroll] for (uint y = 0; y < 3; ++y) [unroll] for (uint x = 0; x < 3; ++x) cv = max(cv, coverTile[top + y * 10 + x]);\n"
    "  cv = saturate(cv); uint q = (uint)(cv * 15.0 + 0.5); uint z = Z[id.xy]; Z[id.xy] = (z & ~15u) | q;\n"   // afwmath coverPack
    "  if (prm.y > 0.5 && ((id.x | id.y) & 15u) == 0u) { uint o; InterlockedAdd(ST[0], 1u, o); if (q > 0u) InterlockedAdd(ST[1], 1u, o);\n"
    "    float4 a0 = PRE.Load(int3(id.xy, 0)), b0 = POST.Load(int3(id.xy, 0)); float4 d0 = abs(b0 - a0); float m0 = max(max(d0.r, d0.g), d0.b);\n"   // 0.22.72c research: any change at all,
    "    if (m0 > 0.0) InterlockedAdd(ST[2], 1u, o); if (max(max(a0.r, a0.g), a0.b) > 0.0) InterlockedAdd(ST[3], 1u, o); if (m0 == m0) InterlockedMax(ST[4], asuint(m0), o);\n"
    "    if (q >= 5u) InterlockedAdd(ST[5], 1u, o); if (m0 > 0.05) InterlockedAdd(ST[6], 1u, o); if (m0 > 0.25) InterlockedAdd(ST[7], 1u, o); if (m0 > 1.0) InterlockedAdd(ST[8], 1u, o); } }\n";   // 0.22.104 how many are attach-strong (5/15), and the absolute change's spread   // the before image not black, the largest change
typedef HRESULT (WINAPI *FnCompile)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO *, ID3DInclude *, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob **, ID3DBlob **);
typedef HRESULT (WINAPI *FnSerialize)(const D3D12_ROOT_SIGNATURE_DESC *, D3D_ROOT_SIGNATURE_VERSION, ID3DBlob **, ID3DBlob **);
static void barrier(ID3D12GraphicsCommandList *gl, ID3D12Resource *r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b) {
    if (a == b) return; D3D12_RESOURCE_BARRIER br{}; br.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; br.Transition.pResource = r; br.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES; br.Transition.StateBefore = a; br.Transition.StateAfter = b; gl->ResourceBarrier(1, &br); }
static DXGI_FORMAT srvOf(DXGI_FORMAT f) {
    switch (f) { case DXGI_FORMAT_R16G16B16A16_TYPELESS: case DXGI_FORMAT_R16G16B16A16_FLOAT: return DXGI_FORMAT_R16G16B16A16_FLOAT;
    case DXGI_FORMAT_R32G32B32A32_TYPELESS: case DXGI_FORMAT_R32G32B32A32_FLOAT: return DXGI_FORMAT_R32G32B32A32_FLOAT;
    case DXGI_FORMAT_R11G11B10_FLOAT: return DXGI_FORMAT_R11G11B10_FLOAT; case DXGI_FORMAT_R10G10B10A2_TYPELESS: case DXGI_FORMAT_R10G10B10A2_UNORM: return DXGI_FORMAT_R10G10B10A2_UNORM;
    case DXGI_FORMAT_R8G8B8A8_TYPELESS: case DXGI_FORMAT_R8G8B8A8_UNORM: return DXGI_FORMAT_R8G8B8A8_UNORM; case DXGI_FORMAT_R9G9B9E5_SHAREDEXP: return f;
    default: return DXGI_FORMAT_UNKNOWN; } }
static bool init(ID3D12Device *d) {
    if (ready) return true; if (tried) return false; tried = true; dev = d;
    HMODULE dc = LoadLibraryW(L"d3dcompiler_47.dll"); FnCompile comp = dc ? (FnCompile)(void *)GetProcAddress(dc, "D3DCompile") : nullptr;
    HMODULE d12 = GetModuleHandleW(L"d3d12.dll"); FnSerialize ser = d12 ? (FnSerialize)(void *)GetProcAddress(d12, "D3D12SerializeRootSignature") : nullptr;
    if (!comp || !ser) { logf("TRANS: d3dcompiler_47 / D3D12SerializeRootSignature not found -> off"); return false; }
    ID3DBlob *bl = nullptr, *err = nullptr;
    if (FAILED(comp(kCs, sizeof kCs - 1, "trans", nullptr, nullptr, "main", "cs_5_0", 0, 0, &bl, &err))) { logf("TRANS: shader compile failed (%s) -> off", err ? (const char *)err->GetBufferPointer() : "?"); if (err) err->Release(); return false; }
    if (err) err->Release();
    D3D12_DESCRIPTOR_RANGE rg[2]{}; rg[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; rg[0].NumDescriptors = 2; rg[0].BaseShaderRegister = 0; rg[0].OffsetInDescriptorsFromTableStart = 0;
    rg[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV; rg[1].NumDescriptors = 2; rg[1].BaseShaderRegister = 0; rg[1].OffsetInDescriptorsFromTableStart = 2;
    D3D12_ROOT_PARAMETER rp[2]{}; rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; rp[0].Constants.ShaderRegister = 0; rp[0].Constants.Num32BitValues = 8; rp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; rp[1].DescriptorTable.NumDescriptorRanges = 2; rp[1].DescriptorTable.pDescriptorRanges = rg; rp[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_ROOT_SIGNATURE_DESC rd{}; rd.NumParameters = 2; rd.pParameters = rp; ID3DBlob *sig = nullptr, *e2 = nullptr;
    if (FAILED(ser(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &e2)) || FAILED(dev->CreateRootSignature(0, sig->GetBufferPointer(), sig->GetBufferSize(), IID_PPV_ARGS(&rs)))) {
        logf("TRANS: root signature failed (%s) -> off", e2 ? (const char *)e2->GetBufferPointer() : "?"); if (sig) sig->Release(); if (e2) e2->Release(); bl->Release(); rs = nullptr; return false; }
    sig->Release();
    D3D12_COMPUTE_PIPELINE_STATE_DESC cd{}; cd.pRootSignature = rs; cd.CS = {bl->GetBufferPointer(), bl->GetBufferSize()}; const HRESULT hr = dev->CreateComputePipelineState(&cd, IID_PPV_ARGS(&pso)); bl->Release();
    if (FAILED(hr)) { logf("TRANS: pipeline failed 0x%08lx -> off", (unsigned long)hr); pso = nullptr; return false; }
    D3D12_DESCRIPTOR_HEAP_DESC hd{}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV; hd.NumDescriptors = 4*tableCount; hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap)))) { logf("TRANS: descriptor heap failed -> off"); heap = nullptr; return false; }
    step = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    auto buf = [&](D3D12_HEAP_TYPE ht, UINT64 n, D3D12_RESOURCE_STATES st, D3D12_RESOURCE_FLAGS fl) { D3D12_HEAP_PROPERTIES hp{}; hp.Type = ht; D3D12_RESOURCE_DESC dd{}; dd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; dd.Width = n; dd.Height = 1; dd.DepthOrArraySize = 1; dd.MipLevels = 1; dd.SampleDesc.Count = 1; dd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR; dd.Flags = fl;
        ID3D12Resource *r = nullptr; return SUCCEEDED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &dd, st, nullptr, IID_PPV_ARGS(&r))) ? r : nullptr; };
    stB = buf(D3D12_HEAP_TYPE_DEFAULT, 256, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS); rbB = buf(D3D12_HEAP_TYPE_READBACK, 256, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_FLAG_NONE);
    void *q = nullptr; if (rbB && SUCCEEDED(rbB->Map(0, nullptr, &q)) && q) { rbP = (u32 *)q; memset(rbP, 0, 256); }
    if (!stB || !rbP) { logf("TRANS: buffers failed -> off"); return false; }
    ready = true; logf("TRANS: ready - pass 56's cover goes into the depth's low bits for the host (afw_trans_cover %d)", enabled.load()); return true; }
// the evaluate's parameters: the colour DLSS is given (the scene colour the transparents are drawn into). NVSDK_NGX_Parameter: Get(void **) is vtable slot 8
static void onEvalParams(void *params) {
    if (!params || !readable(params, 8)) return; void **vt = *(void ***)params; if (!vt || !readable(vt, 16 * 8) || !vt[8]) return;
    typedef int (*FnGetP)(void *, const char *, void **); void *r = nullptr; const int g = ((FnGetP)vt[8])(params, "Color", &r);
    if(g!=1 || !r || ((u64)r&7) || !readable(r,8))return;
    const u64 now=GetTickCount64(),last=colourAt.load();
    auto *c=(ID3D12Resource*)r;
    if(colour.load()!=c || (last && !colourFresh(now,last))) {
        const auto dd=c->GetDesc();
        AcquireSRWLockExclusive(&sceneLock);
        scene={c,*(void**)c,dd.Width,dd.Height};
        colour=c;
        ReleaseSRWLockExclusive(&sceneLock);
        static int told=0;
        if(told++<6)logf("TRANS: the scene colour DLSS is given: %p %llux%u format %d",
                         r,(unsigned long long)dd.Width,dd.Height,(int)dd.Format);
    }
    colourAt=now;
}
// the colour's engine record on the AA object (as aa + 0xEA90 is the velocity's): scanned once per colour resource
static bool compatibleTarget(const D3D12_RESOURCE_DESC& d) {
    // CopyResource requires identical subresource layouts. Our pair
    // consists of single-sample, single-mip 2D textures.
    return d.Dimension==D3D12_RESOURCE_DIMENSION_TEXTURE2D && d.DepthOrArraySize==1 &&
           d.SampleDesc.Count==1 && d.MipLevels==1;
}
static void findRT(u8 *aa) {
    // Flat loading/menu frames publish no AFW depth. Avoid target scans and
    // discard incomplete coverage before entering another rendering context.
    if(g_flatRender.load()) {havePre=havePost=0;pairFrame=0xFFFFFFFFu;return;}
    static u64 scanAt=0;
    const bool sameAA=aaSeen==aa;aaSeen = aa;
    SceneColour cd{}; ID3D12Resource *c = liveColour(nullptr,&cd); if (!c || !aa) {hdr=nullptr;hdrRT=nullptr;havePre=havePost=0;pairFrame=0xFFFFFFFFu;return;}
    const void *currentVt=cd.vt;
    if(sameAA && colourRTNat==c && currentResource(taa::resOf(colourRT),c,currentVt)
       && currentResource(taa::resOf(hdrRT),hdr,currentVt)) return;
    // A failed lookup during loading must not scan 128 KiB every game frame.
    // A new AA object/colour bypasses the retry delay; a valid cached pair above
    // remains free of retry waits. Never sleep on the render thread.
    const u64 now=GetTickCount64();
    if(sameAA && colourRTNat==c && !hdr && scanAt && now-scanAt<250)return;
    scanAt=now;
    // Invalidate the pair before relearning, even if the colour itself did not change.
    hdr=nullptr;hdrRT=nullptr;havePre=havePost=0;pairFrame=0xFFFFFFFFu;
    colourRTNat = c; colourRT = nullptr; nScan++;
    for (u32 off = 0; off + 0x18 <= 0x20000; off += 8) { u8 *rt = aa + off; if (!readable(rt + 0x10, 8)) continue; u8 *rec = *(u8 **)(rt + 0x10); if (!rec || ((u64)rec & 7) || !readable(rec, 0x40)) continue;
        if (taa::nativeRec(rec) == c) { colourRT = rt; logf("TRANS: the scene colour's engine record found at AA + 0x%X", off); break; } }
    if (!colourRT) { nNoRT++; logf("TRANS: the scene colour %p is not on the AA object - no cover (the depth as before)", (void *)c); return; }
    // 0.22.72b (simulator scan: the DLSS colour is R8G8B8A8 - after the tone map; the AA object's only render-size float colour is R16G16B16A16_FLOAT at
    // + 0x680): pass 56's HDR target - a record pointer on the AA object (its rt = that slot - 0x10), the DLSS colour's size, a float RGB(A) format
    hdrRT = nullptr; hdr = nullptr; const void *vt = cd.vt;
    for (u32 off = 0x10; off + 8 <= 0x20000; off += 8) { u8 *rec = *(u8 **)(aa + off); if (!rec || ((u64)rec & 7) || (u64)rec < 0x10000 || !readable(rec, 0x80)) continue;
        ID3D12Resource *r = taa::nativeRec(rec); if (!r || ((u64)r & 7) || !readable(r, 8) || *(void **)r != vt) continue; const D3D12_RESOURCE_DESC d = r->GetDesc();
        if (compatibleTarget(d) && d.Width == cd.width && d.Height == cd.height && (d.Format == DXGI_FORMAT_R16G16B16A16_FLOAT || d.Format == DXGI_FORMAT_R11G11B10_FLOAT || d.Format == DXGI_FORMAT_R32G32B32A32_FLOAT)) {
            hdrRT = aa + off - 0x10; hdr = r; logf("TRANS: pass 56's HDR target taken: AA + 0x%X, %p format %d", off, (void *)r, (int)d.Format); return; } }
    logf("TRANS: no render-size float colour on the AA object - no cover"); }
static bool images(const D3D12_RESOURCE_DESC& dd) {
    if(!compatibleTarget(dd))return false;
    const DXGI_FORMAT sf = srvOf(dd.Format); if (sf == DXGI_FORMAT_UNKNOWN) { static int t = 0; if (!t++) logf("TRANS: the scene colour's format %d is not handled -> no cover", (int)dd.Format); return false; }
    if (pre && post && cw == dd.Width && ch == dd.Height && cf == dd.Format) return true;
    if (pre) { taa::bury(pre); pre = nullptr; } if (post) { taa::bury(post); post = nullptr; }
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = dd.Width; d.Height = dd.Height; d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = dd.Format; d.SampleDesc.Count = 1;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&pre))) || FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&post)))) {
        if (pre) { pre->Release(); pre = nullptr; } if (post) { post->Release(); post = nullptr; } logf("TRANS: images failed -> off"); return false; }
    preSt = postSt = D3D12_RESOURCE_STATE_COPY_DEST; cw = (u32)dd.Width; ch = dd.Height; cf = dd.Format; logf("TRANS: before / after images %ux%u (format %d)", cw, ch, (int)cf); return true; }
// research (0.22.72b: the colour DLSS is given is 8-bit, after the tone map - pass 56 does not draw into it): once, at pass 56's body, every engine resource the
// pass context and the AA object point to (as an rt: +0x10 -> record, or as a record) that is a render-size 2D texture, logged with its format - pass 56's
// HDR target is among them. A resource is trusted only when its vtable is the scene colour's (an ID3D12Resource), as dep::onVel checks the depth
static void candidates(u8 *base, u32 len, const char *nm) {
    SceneColour cd{}; ID3D12Resource *c = liveColour(nullptr,&cd); if (!base || !c || !readable(base, len)) return; const void *vt = cd.vt; int n = 0;
    for (u32 off = 0; off + 8 <= len && n < 24; off += 8) { u8 *p = *(u8 **)(base + off); if (!p || ((u64)p & 7) || (u64)p < 0x10000 || !readable(p, 0x48)) continue;
        for (int kind = 0; kind < 2; kind++) { u8 *rec = kind == 0 ? (readable(p + 0x10, 8) ? *(u8 **)(p + 0x10) : nullptr) : p; if (!rec || ((u64)rec & 7) || !readable(rec, 0x80)) continue;
            ID3D12Resource *r = taa::nativeRec(rec); if (!r || ((u64)r & 7) || !readable(r, 8) || *(void **)r != vt) continue; const D3D12_RESOURCE_DESC d = r->GetDesc();
            if (d.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D || d.Width != cd.width || d.Height != cd.height) continue;
            logf("TRANS SCAN %s + 0x%X (%s): %p format %d flags 0x%x%s", nm, off, kind == 0 ? "rt" : "record", (void *)r, (int)d.Format, (unsigned)d.Flags, r == c ? " = the DLSS colour" : ""); n++; break; } } }
// pass 56's body on the main view: the colour copied before (`before` true) and after it - on the pass's own command list, through the engine's transitions
// 0.22.72d (simulator: the before / after copies around pass 56's BODY were identical - the before image lit, not one pixel changed): the body
// only splits the pass's items into chunks and runs them on child contexts (their own command lists, Pass_Body 0x9B55D0 -> 0x9B5A70 per chunk),
// and AA + 0x680 may not be pass 56's target at all. So: pass 56's colour target is LEARNED from the engine's own bind (RT_Bind 0x7E34E0: colour
// attachment 0, ctx + 0x2C8 -> + 0x18 record, the way the UI layer finds its target), on any context of pass 56 of the main view (a child's
// + 0x2A60 is its chunk descriptor, whose + 0x10 is the view); the "after" copy is made at the start of the NEXT body of the main view (after
// every chunk of pass 56 in the engine's own order), not at the end of pass 56's body. near.txt (research): "ttgt 0" the learned target (default),
// "ttgt 1" AA + 0x680, "ttgt 2" the DLSS colour; "tpost 0" after = the end of pass 56's body, "tpost 1" = the next body (default)
// 0.22.72e (simulator 0.22.72d: pass 56 binds ~18 colour targets a frame on the game thread's context - three render-size R16G16B16A16 ones
// (AA + 0x680 among them, bound again and again) and 94 x 94 / 470 x 470 ones; following the LAST bind thrashed the copies' size and reset the
// device): the render-size targets pass 56 binds are learned once each (up to 6, in first-bind order, the DLSS colour's size only - the copies
// never change size), and the target the before / after copies take is chosen from them. Research: "ttgt -1" (default) cycles through them,
// 10 s each, logged per window; "ttgt N" holds the N-th; "ttgt 100" AA + 0x680, "ttgt 101" the DLSS colour itself
enum { NL = 6 };
static std::atomic<int> bindLog{12}, tgtMode{100}, nL{0}, curIdx{-1}; static std::atomic<u64> nBind56{0}, nPostLate{0};
static u8 *lRec[NL]; static ID3D12Resource *lNat[NL]; static ID3D12Resource *lFor = nullptr; static SRWLOCK lLock = SRWLOCK_INIT; static ID3D12Resource *curNat = nullptr; static u8 *curRec = nullptr;
static u8 *mainV() { return g_base + GV_RVA(0x1EBD2C0) + 0x1ED70; }   // r1::mainView()
static bool mainCtx(u8 *ctx) { u8 *v = *(u8 **)(ctx + 0x2A60); if (v == mainV()) return true; return v && !((u64)v & 7) && readable(v + 0x10, 8) && *(u8 **)(v + 0x10) == mainV(); }
static void onBind(u8 *ctx) {   // after RT_Bind, any context
    // The production HDR target and the DLSS color use engine records
    // directly. Only the alternate diagnostic targets need bind tracking.
    if(g_flatRender.load() || (g_afw.load() && tgtMode.load()>=100))return;
    if (!ctx || *(int *)(ctx + 0x2A50) != 56 || !mainCtx(ctx)) return; nBind56++;   /* hRT reads the pass there itself */
    if (!colour.load()) return;
    u8 *att = readable(ctx + 0x2C8, 8) ? *(u8 **)(ctx + 0x2C8) : nullptr; u8 *rr = (att && readable(att + 0x18, 8)) ? *(u8 **)(att + 0x18) : nullptr; ID3D12Resource *n = rr ? taa::nativeRec(rr) : nullptr; if (!n || ((u64)n & 7) || !readable(n, 8)) return;
    SceneColour cd{}; ID3D12Resource *col = liveColour(*(void **)n,&cd); if (!col) return;
    AcquireSRWLockExclusive(&lLock);
    if (lFor != col) { lFor = col; nL = 0; curIdx = -1; }   // the render targets were recreated (a new DLSS colour): learn again
    int k = nL.load(); bool known = false; for (int i = 0; i < k; i++) if (lNat[i] == n) { known = true; break; }
    if (!known && k < NL) { const D3D12_RESOURCE_DESC d = n->GetDesc();
        if (compatibleTarget(d) && d.Width == cd.width && d.Height == cd.height && srvOf(d.Format) != DXGI_FORMAT_UNKNOWN) {
            lRec[k] = rr; lNat[k] = n; nL = k + 1;
            if (bindLog.load() > 0) { bindLog--; logf("TRANS BIND: pass 56 (main view) target #%d = %p %llux%u format %d mips %u (ctx %p thread %lu)%s%s", k, (void *)n, (unsigned long long)d.Width, d.Height, (int)d.Format, d.MipLevels, (void *)ctx, (unsigned long)GetCurrentThreadId(), n == hdr ? " = AA + 0x680" : "", n == col ? " = the DLSS colour" : ""); } } }
    ReleaseSRWLockExclusive(&lLock); }
static void recTrans(u8 *ctx, u8 *rec, int st) { ((void (*)(u8 *, u8 *, int))(g_base + RVA_RES_TRANSITION))(ctx, rec, st); ((void (*)(u8 *))(g_base + RVA_CTX_FLUSHBARRIERS))(ctx); }
static void copyAt(u8 *ctx, bool before) {
    if(g_flatRender.load()) {havePre=havePost=0;pairFrame=0xFFFFFFFFu;return;}
    if (!enabled.load() || !g_afw.load() || g_zPhase.load() >= 0) return;
    SceneColour cd{}; ID3D12Resource *col = liveColour(nullptr,&cd); if (!col) return; u8 *rec = nullptr; ID3D12Resource *c = nullptr;
    if (before) {   // the target is chosen at the before copy and kept for its after copy
        const int tm = tgtMode.load(); int idx = -1;
        AcquireSRWLockShared(&lLock); const int k = lFor == col ? nL.load() : 0;
        if (tm == 100) { c = hdr; rec = hdrRT ? taa::resOf(hdrRT) : nullptr; } else if (tm == 101) { c = col; rec = colourRT ? taa::resOf(colourRT) : nullptr; }
        else if (k > 0) { idx = tm >= 0 ? (tm < k ? tm : -1) : (int)((GetTickCount64() / 10000) % (u64)k); if (idx >= 0) { c = lNat[idx]; rec = lRec[idx]; } }
        ReleaseSRWLockShared(&lLock);
        curNat = c; curRec = rec; curIdx = tm >= 100 ? tm : idx; havePre = havePost = 0;
    } else {
        if(!havePre.load() || !thisPair()) {havePre=havePost=0;return;}
        c=curNat; rec=curRec;
    }
    if (!currentResource(rec,c,cd.vt)) {
        havePre=havePost=0;pairFrame=0xFFFFFFFFu;nColourStale++;return;
    }
    const D3D12_RESOURCE_DESC d = c->GetDesc(); if (d.Width != cd.width || d.Height != cd.height) return;   // never a different size
    ID3D12GraphicsCommandList *gl = taa::listOf(ctx); if (!gl || ((u64)gl & 7) || !readable(gl, 8)) { nSkipList++; return; }
    if (!dev) { ID3D12Device *dv = nullptr; if (FAILED(c->GetDevice(IID_PPV_ARGS(&dv))) || !dv) return; init(dv); dv->Release(); } if (!ready || !images(d)) return;
    ID3D12Resource *dst = before ? pre : post; D3D12_RESOURCE_STATES &st = before ? preSt : postSt;
    recTrans(ctx, rec, D3D12_RESOURCE_STATE_COPY_SOURCE); barrier(gl, dst, st, D3D12_RESOURCE_STATE_COPY_DEST); st = D3D12_RESOURCE_STATE_COPY_DEST;
    gl->CopyResource(dst, c); recTrans(ctx, rec, D3D12_RESOURCE_STATE_RENDER_TARGET);
    barrier(gl, dst, st, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE); st = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    if (before) {
        preFrame=frameCtr();preEpoch=g_renderEpoch.load();
        preCut=c_engineCuts.load();preEye=g_camEye.load();
        havePre = 1; nPre++; pairFrame = 0xFFFFFFFFu; } else { havePost = 1; nPost++; if (curNat == hdr) pairFrame = frameCtr(); } }   // 0.22.108 the pair of this tick (Plan B: only for the HDR target, ttgt 100)
// 0.22.72g (simulator dumps of AA + 0x680 - the HDR scene the DLSS input is made from - between the start of pass A and pass 57, A swept 30 .. 56):
// pass 56 adds only a sky glow; the smoke plume and the ground mist are drawn in pass 52, embers and sparks in 50 .. 52, lantern glows in
// 47 .. 49; from pass 45 on nothing opaque changes (the image is black but for those). So the transparency layer is everything passes 45 .. 56 add:
// the before copy at the first body of the main view with a pass >= tFrom (45), the after copy at the first with a pass >= tTo (57).
// near.txt (research): "tfrom A" / "tto B" move them; "ttgt N" another target (100 = AA + 0x680, the default; -1 / N the learned binds of
// pass 56, 101 the DLSS colour)
static std::atomic<int> tFrom{45}, tTo{57}; static std::atomic<unsigned long> t56{0};
// Only the bodies on pass 56's own thread count (pass bodies also run as jobs on other threads with their own command lists - a before copy on
// one list and an after copy on another compare two different moments: 0.22.72g's first try covered 13 .. 60 % of the view); on that thread the
// passes come in order, so a body with a pass below tFrom starts a new frame and drops an unfinished pair
static std::atomic<int> copyOn{1};   // near.txt "tcopy 0" (research: the copies' cost, A/B) - the fold then only clears the low bits
// the pairing decision on pass 56's thread, pure (selftest "transpair"): 1 = make the before copy, 2 = the after copy, 3 = drop an unfinished pair
static int pairStep(int &arm, int pass, int A, int B) {
    if (pass < A) { if (arm) { arm = 0; return 3; } return 0; }
    if (pass < B) { if (!arm) { arm = 1; return 1; } return 0; }
    if (arm) { arm = 0; return 2; } return 0; }
static int armedS = 0;   // pass 56's thread only
static void atBody(u8 *ctx, int pass, bool start) {
    if(g_flatRender.load()) {armedS=0;return;}
    if (!start || !copyOn.load()) return;
    const unsigned long th = GetCurrentThreadId(); if (pass == 56) t56 = th;
    if (th != t56.load()) return;
    switch (pairStep(armedS, pass, tFrom.load(), tTo.load())) { case 1: copyAt(ctx, true); break; case 2: copyAt(ctx, false); break; case 3: nPostLate++; break; default: break; } }
// 0.22.72e research: near.txt "tdump 1" - the before / after images of the chosen target and |after - before| saved once next to gotvr.ini
// (trans_pre_<target>.bmp, trans_post_<target>.bmp, trans_diff_<target>.bmp; half size, x / (1 + x) tone map, the difference x 8)
static std::atomic<int> dumpReq{0}; static ID3D12Resource *rbI[2] = {nullptr, nullptr}; static int dumpWait = -1, dumpTgt = 0; static D3D12_PLACED_SUBRESOURCE_FOOTPRINT dfp{};
static float h2f(uint16_t h) { const u32 s = (u32)(h >> 15) << 31, e = (h >> 10) & 31, m = h & 1023; u32 f; if (e == 0) { if (!m) f = s; else { float v = ldexpf((float)m, -24); return s ? -v : v; } } else if (e == 31) f = s | 0x7F800000u | (m << 13); else f = s | ((e + 112) << 23) | (m << 13); float r; memcpy(&r, &f, 4); return r; }
static void dumpWrite() {
    void *q[2] = {nullptr, nullptr}; for (int i = 0; i < 2; i++) if (FAILED(rbI[i]->Map(0, nullptr, &q[i]))) { logf("TRANS DUMP: map failed"); return; }
    const u32 w = cw / 2, h = ch / 2, row = w * 3, pad = (4 - row % 4) % 4, img = (row + pad) * h; std::vector<u8> ln(row + pad, 0);
    for (int k = 0; k < 3; k++) {
        static const wchar_t *nm[3] = {L"pre", L"post", L"diff"}; wchar_t path[MAX_PATH]; swprintf(path, MAX_PATH, L"%ls\\trans_%ls_%d.bmp", g_dir, nm[k], dumpTgt); FILE *f = _wfopen(path, L"wb"); if (!f) continue;
        u8 hd[54] = {'B', 'M'}; const u32 fsz = 54 + img; memcpy(hd + 2, &fsz, 4); u32 v = 54; memcpy(hd + 10, &v, 4); v = 40; memcpy(hd + 14, &v, 4); int32_t ww = (int32_t)w, hh = -(int32_t)h; memcpy(hd + 18, &ww, 4); memcpy(hd + 22, &hh, 4);
        uint16_t pl = 1, bpp = 24; memcpy(hd + 26, &pl, 2); memcpy(hd + 28, &bpp, 2); memcpy(hd + 34, &img, 4); fwrite(hd, 1, 54, f); u64 nz = 0;
        for (u32 y = 0; y < h; y++) { const uint16_t *A = (const uint16_t *)((u8 *)q[0] + dfp.Offset + (u64)(y * 2) * dfp.Footprint.RowPitch), *B = (const uint16_t *)((u8 *)q[1] + dfp.Offset + (u64)(y * 2) * dfp.Footprint.RowPitch);
            for (u32 x = 0; x < w; x++) { float c[3]; for (int j = 0; j < 3; j++) { const float a = h2f(A[x * 8 + j]), b = h2f(B[x * 8 + j]); float t = k == 0 ? a : k == 1 ? b : fabsf(b - a) * 8.0f; if (!(t == t) || t < 0) t = 0; if (k == 2 && t > 0) nz++; c[j] = t / (1.0f + t); }
                ln[x * 3] = (u8)(c[2] * 255.0f + 0.5f); ln[x * 3 + 1] = (u8)(c[1] * 255.0f + 0.5f); ln[x * 3 + 2] = (u8)(c[0] * 255.0f + 0.5f); }
            fwrite(ln.data(), 1, ln.size(), f); }
        fclose(f); if (k == 2) logf("TRANS DUMP: target %d saved (trans_pre / trans_post / trans_diff_%d.bmp, %ux%u), channels changed %llu", dumpTgt, dumpTgt, w, h, (unsigned long long)nz); }
    for (int i = 0; i < 2; i++) rbI[i]->Unmap(0, nullptr); }
static void dumpRecord(ID3D12GraphicsCommandList *gl) {   // in fold, pre / post in NON_PIXEL_SHADER_RESOURCE
    if (cf != DXGI_FORMAT_R16G16B16A16_FLOAT) { logf("TRANS DUMP: format %d not dumped (R16G16B16A16_FLOAT only)", (int)cf); return; }
    D3D12_RESOURCE_DESC rd = pre->GetDesc(); UINT64 tot = 0; dev->GetCopyableFootprints(&rd, 0, 1, 0, &dfp, nullptr, nullptr, &tot);
    for (int i = 0; i < 2; i++) if (!rbI[i]) { D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_READBACK; D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; d.Width = tot; d.Height = 1; d.DepthOrArraySize = 1; d.MipLevels = 1; d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&rbI[i])))) { logf("TRANS DUMP: readback failed"); return; } }
    ID3D12Resource *src[2] = {pre, post};
    for (int i = 0; i < 2; i++) { barrier(gl, src[i], D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_SOURCE);
        D3D12_TEXTURE_COPY_LOCATION dl{}, sl{}; dl.pResource = rbI[i]; dl.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; dl.PlacedFootprint = dfp; sl.pResource = src[i]; sl.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; sl.SubresourceIndex = 0;
        gl->CopyTextureRegion(&dl, 0, 0, 0, &sl, nullptr); barrier(gl, src[i], D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE); }
    dumpTgt = curIdx.load() * 1000 + tFrom.load(); dumpWait = 8; }
// at the DLSS evaluate: cover into the low bits of this tick's depth copy (dep::scratch, R32, COMMON / simultaneous access, made with UAV access)
// Fail closed (0.22.72g, simulator: frames without a pair left the depth copy's own low bits in place and the host read them as cover - 76 % of
// the view went to the rotation-only path): with afw_trans_cover on, EVERY depth copy goes through this pass - with a pair it writes the cover,
// without one (no pair this tick, sizes differ) it clears the 4 low bits (cover 0 = the warp as before)
static std::atomic<u64> nClear{0};
static void fold(ID3D12GraphicsCommandList *gl, ID3D12Resource *z, u32 zw, u32 zh) {
    // The next stereo tick receives a newly copied depth image and clears or
    // writes its flags normally. Never dispatch over an old scratch image on
    // a loading/menu frame, or carry its HDR pair into resumed gameplay.
    if(g_flatRender.load()) {havePre=havePost=0;pairFrame=0xFFFFFFFFu;return;}
    if (!enabled.load() || !gl || !z || !zw || !zh) return;
    if (!dev) { ID3D12Device *dv = nullptr; if (FAILED(gl->GetDevice(IID_PPV_ARGS(&dv))) || !dv) return; init(dv); dv->Release(); }
    if (!ready) return;
    const u32 seq=dep::seq.load();
    const bool afw=g_afw.load() && g_zPhase.load()<0;
    if(afw && (dep::captureRenderFrame.load(std::memory_order_relaxed)!=frameCtr() || coverSeq.load()==seq))return;
    bool pair = havePre.load() && havePost.load() && pre && post && (!afw || thisPair()); havePre = havePost = 0;
    if (pair && (zw != cw || zh != ch)) { pair = false; nSkipSize++; static int t = 0; if (t++ < 3) logf("TRANS: the colour %ux%u and the depth %ux%u differ - no cover", cw, ch, zw, zh); }
    // A clear, a measured pair and a resize can all be in flight. Do
    // not rewrite a descriptor table just recorded on the preceding list.
    const u32 table=4*(nextTable++%tableCount);
    auto base=heap->GetCPUDescriptorHandleForHeapStart();base.ptr+=(SIZE_T)table*step; auto at = [&](u32 i) { D3D12_CPU_DESCRIPTOR_HANDLE h = base; h.ptr += (SIZE_T)i * step; return h; };
    D3D12_SHADER_RESOURCE_VIEW_DESC sv{}; sv.Format = pair ? srvOf(cf) : DXGI_FORMAT_R16G16B16A16_FLOAT; sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; sv.Texture2D.MipLevels = 1;
    dev->CreateShaderResourceView(pair ? pre : nullptr, &sv, at(0)); dev->CreateShaderResourceView(pair ? post : nullptr, &sv, at(1));   // null views when clearing
    D3D12_UNORDERED_ACCESS_VIEW_DESC uv{}; uv.Format = DXGI_FORMAT_R32_UINT; uv.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D; dev->CreateUnorderedAccessView(z, nullptr, &uv, at(2));
    D3D12_UNORDERED_ACCESS_VIEW_DESC ub{}; ub.Format = DXGI_FORMAT_R32_UINT; ub.ViewDimension = D3D12_UAV_DIMENSION_BUFFER; ub.Buffer.NumElements = kStatsCount; dev->CreateUnorderedAccessView(stB, nullptr, &ub, at(3));
    barrier(gl, z, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    ID3D12DescriptorHeap *hs[1] = {heap}; gl->SetDescriptorHeaps(1, hs); gl->SetComputeRootSignature(rs); gl->SetPipelineState(pso);
    const u32 k[4] = {zw, zh, 0, 0};
    // Only the render census reads ST. Coverage, clears and capture dumps
    // use separate inputs and remain active without diagnostic readback.
    const bool stats=pair && (!afw || g_cfg.census);
    const float kf[4] = {0.05f, stats ? 1.0f : 0.0f, pair ? 0.0f : 1.0f, g_transAbs.load()};
    gl->SetComputeRoot32BitConstants(0, 4, k, 0);
    gl->SetComputeRoot32BitConstants(0, 4, kf, 4);
    auto gpu=heap->GetGPUDescriptorHandleForHeapStart();gpu.ptr+=(UINT64)table*step;
    gl->SetComputeRootDescriptorTable(1,gpu);
    gl->Dispatch((zw + 7) / 8, (zh + 7) / 8, 1);
    if(!afw || stats) {
        D3D12_RESOURCE_BARRIER u{};
        u.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;
        u.UAV.pResource=nullptr;
        gl->ResourceBarrier(1,&u);
    }
    barrier(gl, z, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COMMON);
    if (!pair) { nClear++; return; }
    if(afw) {
        coverSeq=seq;
        static bool noted=false;
        if(!noted){noted=true;logf("AFW guides: measured transparency at %ux%u",zw,zh);}
    }
    if(stats) {
        barrier(gl,stB,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COPY_SOURCE);
        gl->CopyBufferRegion(rbB,0,stB,0,kStatsCount*sizeof(u32));
        barrier(gl,stB,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    }
    if (dumpWait > 0 && --dumpWait == 0) { dumpWrite(); dumpWait = -1; }
    if (dumpReq.exchange(0) && dumpWait < 0) dumpRecord(gl);
    nFold++; }
} // namespace trans

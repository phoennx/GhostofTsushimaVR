#include "game_layout.h"
// nhero.h - GoTVR 0.22.166 AFW: Jin's arms, the katana, the bow, ghost weapons and anything held drawn NATIVELY for the warped eye
// (gotvr.ini afw_native_hands; the owner's handoff step 4: "render arms + katana natively in both eyes by replaying their few batch draws with eye B's
// camera block (hooks exist) - not the dead second graph run").
//
// Under AFW the game renders ONE eye per tick (A); the host builds the other (B) from A's image. Every near-thing artifact of the warp (the second hand,
// the outline beside the fingers, the smear in the disocclusion) comes from moving A's texels of the hands to where B would see them. Here, in the SAME
// tick, every batch the engine draws for Jin and what he holds into the scene depth (Batch_Draw 0x5681A0, passes < 45) is drawn a second time with
// eye B's camera into a private depth image ("twin B"), and a third time with eye A's raster camera into "twin A". Nothing else of the frame is
// touched: no second graph run, no producer pass, the frame allocator / upload ring of run 1 untouched (the second run verdict, docs/AFW_SECOND_RUN_VERDICT.md).
//   - the camera: Batch_Draw builds each batch's camera block from *view (RV_CamCB 0x9A2610, dirty-checked against the context's copy) - the replay hands
//     it a copy of the view whose camera is a copy of CAM-A carrying eye B's rows / projection (the engine's own Slot43 + Cam_SetViewProjFrustum on the
//     copy, the afwob camToB maths), A's position (the engine renders camera-relative), B unjittered and A on the scene depth grid;
//   - the draws: the view copy's key list holds only the batch's hero keys; the targets are bound on the context's own list (null colour views of the
//     engine's formats + the twin's depth view), then Ctx_FlushRT puts the engine's targets back (its dirty bit) and the camera block is re-bound;
//   - Jin's own draws follow his two validated live skin bindings. Only attached gear meshes can participate
//     in the optional visibility difference, outside combat. The native entity hide flag is global and must
//     never be changed on a character to discover renderers.
// At Present (pub::copyFrame, before the depth goes to the host): bit 5 of the published depth = "a hero texel A sees" (twin A at least as near as the
// scene there), GvSlot flag GV_SLOT_HEROBIT; the layer image (GvLayer, flag GV_LAYER_HERO) .r = twin B's depth (eye B's game camera, reversed-Z nearM / z).
// The host (xrafw.h) then never warps A's hero texels nor this eye's older ones (no ghost copy from any source), splats twin B as eye B's own geometry and
// colours it from A where A sees that surface (stereo shading reuse): exact silhouettes, the right parallax, the same moment.
// Fails closed: any missing piece - no recognized draws, a twin, a requested layer image, a camera that does not check - draws nothing extra, publishes no hero bit /
// flag, and the host warps as before. A fault inside a replay turns it off and writes afw_native_hands_faulted 1.
#include "afw_source_view.h"
namespace nh {
static std::atomic<int> on{0}, disabled{0}, debugLog{0}, mask{0};   // 0.22.190 mask: afw_hero_mask (audit 0214 FIX 7) - twin A alone, the hero bit without the layer
static int iniFaulted = 0;
// ---- the per-tick arm (game thread, hFvList) ----
static std::atomic<u32> armFrame{0xFFFFFFFFu}; static int eyeA = -1, eyeB = -1; static GvPose poseB{}; static float fovB[4]; static GvPose dumpPoseA{}; static float dumpFovA[4]; static GvPose poseA{}; static float fovA[4];
static float rasterA[2]{}; // same frame, epoch and phase as the scene depth
struct RasterTag {u32 frame,epoch;int phase;bool fixed,known;u64 cut;};
static RasterTag rasterTag{};
static bool layerAtArm=false; // one replay mode for every worker drawing this frame
alignas(64) static u8 camB[0x8D0]; alignas(64) static u8 camA2[0x8D0]; static std::atomic<u32> camFrame{0xFFFFFFFFu};
static std::atomic<u64> nMaskPub{0}; static std::atomic<u64> nUnhideSkip{0}, nStaleClear{0}, nArm{0}, nNoCam{0}, nNoSet{0}, nReplay{0}, nReplayKeys{0}, nNoTwin{0}, nNotScene{0}, nFault{0}, nPub{0}, nPubSkip{0}, nHold{0}, nTooMany{0}, nViewUnread{0};
static std::atomic<u32> repFrame{0xFFFFFFFFu};   // the tick whose twins got at least one draw
// ---- the hero set (renderer objects), two buffers; the game thread fills the one not in use and flips ----
enum { HS = 4096 };   // power of two
static std::atomic<u64> hset[2][HS]; static std::atomic<int> hcur{0}; static std::atomic<int> hN[2]; static std::atomic<int> haveSet{0};
static inline u32 hh(u64 o) { return (u32)((o >> 4) * 2654435761u) & (HS - 1); }
static std::atomic<int> ownerBinding{1};
static std::atomic<u64> nativeHeroOwner{0}, nOwnedKeys{0};
// The hide-difference set contains only renderers visible during discovery.
// Movement can replace skin renderers without changing the held-item signature.
// Both observed player bindings identify the same entity at +0x68; +0x20
// points to one of its two render bindings. Never classify by proximity/depth.
static bool ownedHeroRecord(const u8 *rec) {
    const u64 owner = nativeHeroOwner.load(std::memory_order_acquire);
    if (!ownerBinding.load() || !owner || !rec || !readable(rec + 0x10, 8)) return false;
    const u8 *binding = *(const u8 *const *)(rec + 0x10);
    if (!binding || ((u64)binding & 7u) || !readable(binding, 0x70)) return false;
    const u64 link = *(const u64 *)(binding + 0x20);
    if (*(const u64 *)(binding + 0x68) != owner || (link != owner + 0x500 && link != owner + 0x518)) return false;
    nOwnedKeys++; return true;
}
static bool isHero(u64 o) { if (!o || !haveSet.load()) return false; const int c = hcur.load(std::memory_order_acquire); u32 h = hh(o);
    for (int t = 0; t < 64; t++, h = (h + 1) & (HS - 1)) { const u64 v = hset[c][h].load(std::memory_order_relaxed); if (v == o) return true; if (!v) return false; } return false; }
static void setPut(int b, u64 o) { u32 h = hh(o); for (int t = 0; t < HS; t++, h = (h + 1) & (HS - 1)) { u64 v = hset[b][h].load(); if (v == o) return; if (!v) { hset[b][h] = o; hN[b]++; return; } } }
// ---- the probe's collector: every renderer object the main view draws into passes < 45 in one tick (any thread), two buffers (shown / hidden) ----
enum { CS = 1 << 15 };
static std::atomic<u64> col[4][CS], colPass[4][CS], colRec[4][CS]; static std::atomic<u32> colFrame[4]; static std::atomic<int> colN[4], colDrop[4];   // 0.22.166c: 0 shown before, 1 / 2 hidden, 3 shown after
static void colAdd(int b, u64 o, int pass, u64 rec) { u32 h = (u32)((o >> 4) * 2654435761u) & (CS - 1);
    for (int t = 0; t < 256; t++, h = (h + 1) & (CS - 1)) { u64 v = col[b][h].load(std::memory_order_relaxed);
        if (v == o) { colPass[b][h].fetch_or(pass >= 0 && pass < 64 ? 1ull << pass : 0ull, std::memory_order_relaxed); return; }
        if (!v) { if (col[b][h].compare_exchange_strong(v, o) || v == o) { colPass[b][h].fetch_or(pass >= 0 && pass < 64 ? 1ull << pass : 0ull, std::memory_order_relaxed); if (v != o) { colRec[b][h] = rec; colN[b]++; } return; } } }
    colDrop[b]++; }
static bool colHas(int b, u64 o) { u32 h = (u32)((o >> 4) * 2654435761u) & (CS - 1); for (int t = 0; t < 256; t++, h = (h + 1) & (CS - 1)) { const u64 v = col[b][h].load(); if (v == o) return true; if (!v) return false; } return false; }
static void colClear(int b) { for (int i = 0; i < CS; i++) { col[b][i] = 0; colPass[b][i] = 0; colRec[b][i] = 0; } colN[b] = 0; colDrop[b] = 0; }
// ---- the probe state machine (game thread) ----
enum { NE = 64 };
struct Gear {
    u8 *e = nullptr;
    u64 vt = 0, asset = 0;
    u8 *parent = nullptr;
    bool same(const Gear &b) const { return e==b.e && vt==b.vt && asset==b.asset && parent==b.parent; }
};
static int phase = 0, nHid = 0;
static Gear hidden[NE];
static u8 *gearHero = nullptr;
static u64 gearRig = 0, sig = 0, probedSig = 0, sigChangedAt = 0;
static std::atomic<u32> holdFrom{0xFFFFFFFFu}, holdTo{0}; static std::atomic<int> probeReq{0}; static u64 nProbes = 0, nProbeFail = 0; static u64 lastProbeAt = 0;
static const void *nsetE[NE]; static int nsN = 0;
static bool entOk(const u8 *e) { if (!e || ((u64)e & 7) || !readable(e, 0x100)) return false; const u64 vt = *(const u64 *)e; return vt >= (u64)g_base && vt < (u64)g_base + 0x4000000; }
// The visual mesh (class 11) can be a direct attachment or a child of a gadget.
// Do not infer authority to hide a model from proximity, a hand slot, or a surviving vtable alone.
static bool gearIdentity(u8 *e, Gear &out) {
    if (!gearHero || e==gearHero || !entOk(e) || fp::classId(e)!=11 || (e[0xE2]&0x18)) return false;
    u8 *parent=*(u8 **)(e+0x38);
    if (parent!=gearHero) {
        if (!entOk(parent) || parent==e || *(u8 **)(parent+0x38)!=gearHero) return false;
        const int cls=fp::classId(parent);
        if (cls<0 || (cls>=14 && cls<=16)) return false;
    }
    out={e,*(u64 *)e,*(u64 *)(e+0x28),parent};
    return true;
}
static Gear gear[NE];
static void nsAdd(u8 *p) {
    if(nsN>=NE || !gearIdentity(p,gear[nsN]))return;
    for(int i=0;i<nsN;++i)if(nsetE[i]==p)return;
    nsetE[nsN++]=p;
}
static void gather() {
    nsN = 0; u8 *hero = gearHero;
    if (hero && readable(hero + 0x2C8, 8)) { int n = 0; for (u8 *c = *(u8 **)(hero + 0x2C8); c && n < 24; c = readable(c + 0x40, 8) ? *(u8 **)(c + 0x40) : nullptr, n++) { if (((u64)c & 7) || !readable(c, 0x2D0)) break; nsAdd(c);
            int m = 0; if (readable(c + 0x2C8, 8)) for (u8 *d = *(u8 **)(c + 0x2C8); d && m < 8; d = readable(d + 0x40, 8) ? *(u8 **)(d + 0x40) : nullptr, m++) { if (((u64)d & 7) || !readable(d, 0x48)) break; nsAdd(d); } } }
    for (int h = 0; h < 2; h++) { fp::hlock::Slot s; if (fp::hlock::readSlot(h, s) && s.e) { nsAdd(s.e); nsAdd(s.extra); } } }
static bool hideSigs() { static int ok = -1; if (ok < 0) ok = !memcmp(g_base + GV_RVA(0x846160), "\x0F\xB6\x81\xE2\x00\x00\x00\xA8\x01\x74\x32", 11) && !memcmp(g_base + GV_RVA(0x847DD0), "\x0F\xB6\x81\xE2\x00\x00\x00\xA8\x01\x75\x17", 11) ? 1 : 0; return ok == 1; }
// Transient particles, combat effects, sibling order and held-time heartbeat
// changes are not gear changes. Include template and parent to detect reuse.
static u64 sigNow() {
    std::sort(gear, gear+nsN, [](const Gear &a,const Gear &b){return (u64)a.e<(u64)b.e;});
    u64 s=1469598103934665603ull;
    auto add=[&](u64 v){s^=v; s*=1099511628211ull;};
    for(int i=0;i<nsN;++i) {
        const Gear &g=gear[i]; nsetE[i]=g.e;
        add((u64)g.e); add(g.vt); add(g.asset); add((u64)g.parent);
        // Gear can be equipped in place. Ignore only this probe's own visibility writes.
        bool shown=!(g.e[0xE2]&1);
        for(int k=0;k<nHid && !shown;++k)shown=hidden[k].same(g);
        add(shown);
    }
    return s;
}
// ---- the twins (render thread jobs create them once; the depth of the scene's size and format) ----
static SRWLOCK lk = SRWLOCK_INIT; static ID3D12Device *dev = nullptr; static ID3D12Resource *twin[2] = {}; static ID3D12DescriptorHeap *dsvH = nullptr, *rtvH = nullptr; static u32 dsvStep = 0, rtvStep = 0;
static D3D12_RESOURCE_DESC twDesc{}; static DXGI_FORMAT dsvFmt = DXGI_FORMAT_UNKNOWN, srvFmt = DXGI_FORMAT_UNKNOWN; static std::atomic<int> twOk{0}; static int twTried = 0;
static std::atomic<bool> clearPending{false};
static constexpr auto twinState=D3D12_RESOURCE_STATE_DEPTH_WRITE;
static DXGI_FORMAT rtvFmtOf(DXGI_FORMAT f) { switch (f) {
    case DXGI_FORMAT_R8G8B8A8_TYPELESS: return DXGI_FORMAT_R8G8B8A8_UNORM; case DXGI_FORMAT_B8G8R8A8_TYPELESS: return DXGI_FORMAT_B8G8R8A8_UNORM; case DXGI_FORMAT_R10G10B10A2_TYPELESS: return DXGI_FORMAT_R10G10B10A2_UNORM;
    case DXGI_FORMAT_R16G16B16A16_TYPELESS: return DXGI_FORMAT_R16G16B16A16_FLOAT; case DXGI_FORMAT_R16G16_TYPELESS: return DXGI_FORMAT_R16G16_FLOAT; case DXGI_FORMAT_R32_TYPELESS: return DXGI_FORMAT_R32_FLOAT;
    case DXGI_FORMAT_R32G32_TYPELESS: return DXGI_FORMAT_R32G32_FLOAT; case DXGI_FORMAT_R32G32B32A32_TYPELESS: return DXGI_FORMAT_R32G32B32A32_FLOAT; case DXGI_FORMAT_R8G8_TYPELESS: return DXGI_FORMAT_R8G8_UNORM;
    case DXGI_FORMAT_R8_TYPELESS: return DXGI_FORMAT_R8_UNORM; case DXGI_FORMAT_R16_TYPELESS: return DXGI_FORMAT_R16_FLOAT; default: return f; } }
// null colour views, one per format seen (RTV heap slots 0 .. 31)
static DXGI_FORMAT nullFmt[32]; static int nNull = 0;
static D3D12_CPU_DESCRIPTOR_HANDLE nullRtv(DXGI_FORMAT f) {   // under lk (exclusive)
    for (int i = 0; i < nNull; i++) if (nullFmt[i] == f) { D3D12_CPU_DESCRIPTOR_HANDLE h = rtvH->GetCPUDescriptorHandleForHeapStart(); h.ptr += (SIZE_T)i * rtvStep; return h; }
    if (nNull >= 32) return D3D12_CPU_DESCRIPTOR_HANDLE{0};
    D3D12_RENDER_TARGET_VIEW_DESC rv{}; rv.Format = f; rv.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D; D3D12_CPU_DESCRIPTOR_HANDLE h = rtvH->GetCPUDescriptorHandleForHeapStart(); h.ptr += (SIZE_T)nNull * rtvStep;
    dev->CreateRenderTargetView(nullptr, &rv, h); nullFmt[nNull++] = f; return h; }
static bool matchesTwin(const D3D12_RESOURCE_DESC& sd) {
    if(!twOk.load() || twDesc.Width!=sd.Width || twDesc.Height!=sd.Height)return false;
    // Typeless and typed aliases can share the same depth-stencil view.
    if(sd.Format==DXGI_FORMAT_R32G8X24_TYPELESS || sd.Format==DXGI_FORMAT_D32_FLOAT_S8X24_UINT)
        return dsvFmt==DXGI_FORMAT_D32_FLOAT_S8X24_UINT;
    return (sd.Format==DXGI_FORMAT_R32_TYPELESS || sd.Format==DXGI_FORMAT_D32_FLOAT) &&
        dsvFmt==DXGI_FORMAT_D32_FLOAT;
}
static bool makeTwins(ID3D12Device *d, const D3D12_RESOURCE_DESC& sd) {   // under lk (exclusive)
    if (matchesTwin(sd)) return true;
    if (twTried >= 3) return false; twTried++;
    DXGI_FORMAT df, sf, tf;
    switch (sd.Format) { case DXGI_FORMAT_R32G8X24_TYPELESS: case DXGI_FORMAT_D32_FLOAT_S8X24_UINT: tf = DXGI_FORMAT_R32G8X24_TYPELESS; df = DXGI_FORMAT_D32_FLOAT_S8X24_UINT; sf = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS; break;
        case DXGI_FORMAT_R32_TYPELESS: case DXGI_FORMAT_D32_FLOAT: tf = DXGI_FORMAT_R32_TYPELESS; df = DXGI_FORMAT_D32_FLOAT; sf = DXGI_FORMAT_R32_FLOAT; break;
        default: logf("NHERO: the scene depth's format %d is not a 32-bit depth - off", (int)sd.Format); return false; }
    dev = d;
    if (!dsvH) { D3D12_DESCRIPTOR_HEAP_DESC hd{}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV; hd.NumDescriptors = 2; if (FAILED(d->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&dsvH)))) { dsvH = nullptr; return false; } dsvStep = d->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV); }
    if (!rtvH) { D3D12_DESCRIPTOR_HEAP_DESC hd{}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; hd.NumDescriptors = 32; if (FAILED(d->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&rtvH)))) { rtvH = nullptr; return false; } rtvStep = d->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV); }
    for (auto &t : twin) if (t) { taa::bury(t); t = nullptr; } twOk = 0;
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC td{}; td.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; td.Width = sd.Width; td.Height = sd.Height; td.DepthOrArraySize = 1; td.MipLevels = 1; td.Format = tf; td.SampleDesc.Count = 1; td.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
    D3D12_CLEAR_VALUE cv{}; cv.Format = df; cv.DepthStencil.Depth = 0.0f; cv.DepthStencil.Stencil = 0;   // reversed-Z: far = 0
    // These private depth-stencil images have no simultaneous access. Their
    // explicit DEPTH_WRITE state persists across DIRECT queue submissions.
    // The optional DLSS bias pass and ordered publish list both restore it.
    for (int i = 0; i < 2; i++) { if (FAILED(d->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &td, twinState, &cv, IID_PPV_ARGS(&twin[i])))) { twin[i] = nullptr; logf("NHERO: the twin depth %llux%u failed - off", (unsigned long long)sd.Width, sd.Height); return false; }
        D3D12_DEPTH_STENCIL_VIEW_DESC dv{}; dv.Format = df; dv.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D; D3D12_CPU_DESCRIPTOR_HANDLE h = dsvH->GetCPUDescriptorHandleForHeapStart(); h.ptr += (SIZE_T)i * dsvStep; d->CreateDepthStencilView(twin[i], &dv, h); }
    twDesc = sd; dsvFmt = df; srvFmt = sf; clearPending=true; twOk = 1; logf("NHERO: twin depths %llux%u (format %d) ready; awaiting ordered initial clear", (unsigned long long)sd.Width, sd.Height, (int)tf); return true; }
static std::atomic<u32> clearedFor{0xFFFFFFFFu};   // the tick whose draws in the twins were cleared (the publish list clears them after reading)
static std::atomic<u32> staleClearFrame{0xFFFFFFFFu};
// Initial and skipped frames always clear both. A normal mask-only arm
// draws and samples twin A exclusively, so B remains at its previous far clear.
static void clearOn(ID3D12GraphicsCommandList *gl, D3D12_RESOURCE_STATES from, bool both=true) {
    const int first=both?0:1;
    if(from!=twinState) {
        D3D12_RESOURCE_BARRIER br[2]{};
        for(int i=first;i<2;++i) {
            br[i].Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            br[i].Transition={twin[i],D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,from,twinState};
        }
        gl->ResourceBarrier(2-first,br+first);
    }
    const auto flags=(D3D12_CLEAR_FLAGS)(D3D12_CLEAR_FLAG_DEPTH |
        (dsvFmt==DXGI_FORMAT_D32_FLOAT_S8X24_UINT ? D3D12_CLEAR_FLAG_STENCIL : 0));
    for(int i=first;i<2;++i) {
        D3D12_CPU_DESCRIPTOR_HANDLE h=dsvH->GetCPUDescriptorHandleForHeapStart(); h.ptr+=(SIZE_T)i*dsvStep;
        gl->ClearDepthStencilView(h,flags,0.0f,0,0,nullptr);
    }
}
// Present's submit thread, after this frame's game lists, even if output is busy.
// CPU batch recording order is not GPU execution order; clearing on a batch
// erased the other batches' hands after skipped publishes.
static void clearSkipped(ID3D12Device *dv, ID3D12CommandQueue *queue, u32 frame) {
    if(!dv || !queue || !twOk.load() || !twin[0] || !twin[1])return;
    const u32 drawn=repFrame.load();
    if(!clearPending.load() && (drawn!=frame || clearedFor.load()==drawn))return;
    struct Slot { ID3D12CommandAllocator *allocator=nullptr; ID3D12GraphicsCommandList *list=nullptr; u64 fence=0; };
    static Slot slots[3];static ID3D12Fence *done=nullptr;static u64 next=1;
    clearPending=true;
    if(!done && FAILED(dv->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&done))))return;
    Slot *slot=nullptr;const u64 completed=done->GetCompletedValue();
    for(auto &s:slots)if(s.fence<=completed){slot=&s;break;}
    if(!slot)return; // No CPU wait; later Present retries, with replay suspended.
    if(!slot->allocator && FAILED(dv->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&slot->allocator))))return;
    if(!slot->list) {
        if(FAILED(dv->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,slot->allocator,nullptr,IID_PPV_ARGS(&slot->list))))return;
        if(FAILED(slot->list->Close()))return;
    }
    if(FAILED(slot->allocator->Reset()) || FAILED(slot->list->Reset(slot->allocator,nullptr)))return;
    clearOn(slot->list,twinState);
    if(FAILED(slot->list->Close()))return;
    ID3D12CommandList *lists[]={slot->list};queue->ExecuteCommandLists(1,lists);
    slot->fence=next++;
    if(FAILED(queue->Signal(done,slot->fence)))return;
    clearedFor=drawn;staleClearFrame=frame;nStaleClear++;clearPending=false;
}
// ---- the camera copies (game thread, at the arm) ----
static float lastDlt[3]; static std::atomic<int> camLog{0}, camLogR{0};   // research (near.txt nhcam N): N ticks of CAM-A's position / rows and the eye offset used
static bool buildCam(u8 *dst, u8 *src, const GvPose &pA, const float *fA, const GvPose &pD, const float *fD) {
    memcpy(dst, src, 0x8D0); const float *w = (const float *)(src + 0x140), *P = (const float *)(src + 0x200), *T = (const float *)(src + 0x680);
    float RgA[3][3], dgA[3], RgB[3][3], dgB[3]; poseLocal(pA, RgA, dgA); poseLocal(pD, RgB, dgB);
    float oB[16], dlt[3]; afw::obEyeRows(RgA, dgA, RgB, dgB, w, g_cfg.unitsPerM, g_cfg.headPos != 0, oB, dlt);
    float g[16]; memcpy(g, P, 64); const float sw = g[11]; if (!(fabsf(fabsf(sw) - 1.0f) < 1e-3f)) return false;
    const float l = tanf(fD[0]), r = tanf(fD[1]), u = tanf(fD[2]), d = tanf(fD[3]); (void)fA;
    if (!(r - l > 1e-4f) || !(u - d > 1e-4f)) return false;
    g[0] = 2 / (r - l); g[8] = -sw * (r + l) / (r - l); g[5] = 2 / (u - d); g[9] = -sw * (u + d) / (u - d);
    if (dst==camA2) afw_source_view::maskProjection(g,rasterA,(u32)twDesc.Width,twDesc.Height);
    float t2[2] = {T[0], T[1]}; if (g_cfg.widen) { t2[0] = fmaxf(-l, r); t2[1] = fmaxf(u, -d); }
    for (float v : oB) if (!std::isfinite(v)) return false; for (float v : g) if (!std::isfinite(v)) return false; for (float v : dlt) if (!std::isfinite(v)) return false;
    if (dst == camB) memcpy(lastDlt, dlt, 12);
    memcpy(dst + 0x140, oB, 64); memcpy(dst + 0x200, g, 64); memcpy(dst + 0x680, t2, 8); oSlot43(dst);
    float V[16]; memcpy(V, dst + 0x430, 64); for (int j = 0; j < 4; j++) V[12 + j] -= dlt[0] * V[j] + dlt[1] * V[4 + j] + dlt[2] * V[8 + j];
    const float p4[4] = {w[12], w[13], w[14], 1.0f}; typedef void (*FnSVPF)(void *, const float *, const float *); ((FnSVPF)(g_base + RVA_CAM_SETVPF))(dst, p4, V);
    for (int i = 0; i < 16; i++) if (!std::isfinite(((const float *)(dst + 0x430))[i]) || !std::isfinite(((const float *)(dst + 0x240))[i])) return false;
    return true; }
static void loadCfg() {
    wchar_t ini[MAX_PATH]; swprintf(ini, MAX_PATH, L"%ls\\gotvr.ini", g_dir); wchar_t q[16];
    // history: 0.22.168 default 0, 0.22.176 default 1 (migrated once with afw_native_hands_v 2); now:
    // 0.22.188 OWNER'S ORDER (docs/AFW_DIRECTIVE_20261105.md, 2026-11-05 20:10): native hands default 0 for AFW - resolve 3's rules 1 / 2 are the hands;
    // migrated once (afw_native_hands_v 3 writes 0), a key the owner may turn on, never a default again
    if (GetPrivateProfileIntW(L"gotvr", L"afw_native_hands_v", 0, ini) < 3) { WritePrivateProfileStringW(L"gotvr", L"afw_native_hands", L"0", ini); WritePrivateProfileStringW(L"gotvr", L"afw_native_hands_v", L"3", ini); }
    if (!GetPrivateProfileStringW(L"gotvr", L"afw_native_hands", L"", q, 16, ini)) WritePrivateProfileStringW(L"gotvr", L"afw_native_hands", L"0", ini);
    on = GetPrivateProfileIntW(L"gotvr", L"afw_native_hands", 0, ini) != 0 ? 1 : 0;   // 0.22.188 default 0 (owner's order); 0.22.176: 1; 0.22.168: 0
    iniFaulted = GetPrivateProfileIntW(L"gotvr", L"afw_native_hands_faulted", 0, ini);   // 0.22.178 audit 0413 FIX 1: this read sat behind the comment above since 726415d
    debugLog = GetPrivateProfileIntW(L"gotvr", L"afw_native_hands_log", 0, ini);
    ownerBinding = GetPrivateProfileIntW(L"gotvr", L"afw_hero_owner_binding", 1, ini) != 0;
    mask = GetPrivateProfileIntW(L"gotvr", L"afw_hero_mask", 1, ini) != 0 ? 1 : 0;   /* 0.22.195 owner B: default 1 */   // 0.22.190 (research until its capture pair decides the default): with native hands 0, twin A only - the drawn mask (bit 5) for resolve 3, no layer
    if (iniFaulted && (on.load() || mask.load())) { disabled = 1; logf("NHERO: OFF - the last session faulted in a replay (afw_native_hands_faulted 1 in gotvr.ini; set it to 0 to try again)"); }
    logf("NHERO: native arms / katana / held things for the warped eye %s (afw_native_hands %d) | the drawn hand mask alone %s (afw_hero_mask %d)", on.load() && !disabled.load() ? "ON" : "off", on.load(), !on.load() && mask.load() && !disabled.load() ? "ON" : "off", mask.load()); }
static bool want() { return (on.load() || mask.load()) && !disabled.load(); }
static bool maskOnly() { return !on.load() && mask.load(); }   // 0.22.190: twin A drawn, the hero bit published, twin B and the layer not
static bool frameOn() { return armFrame.load(std::memory_order_acquire) == frameCtr(); }
// pub: the frames of the hidden probe ticks are not published (the host keeps the eye's previous image)
static bool holdFrame(u32 f) { const u32 a = holdFrom.load(), b = holdTo.load(); if (a == 0xFFFFFFFFu) return false; if (f >= a && f <= b) { nHold++; return true; } return false; }
static bool sameOwner() { return gearHero && gearHero==fp::heroPtr() && gearRig==fp::rigEpoch.load(); }
static bool unhideAll() {
    if (!nHid) return true;
    const bool valid=hideSigs() && sameOwner();
    if(valid)gather();
    bool restored=true;
    for(int i=0;i<nHid;++i) {
        u8 *e=hidden[i].e; bool present=false;
        if(valid)for(int j=0;j<nsN;++j)if(hidden[i].same(gear[j])){present=true; break;}
        Gear current;
        if(!present || !sameOwner() || !gearIdentity(e,current) || !hidden[i].same(current)) {
            nUnhideSkip++; restored=false; continue;
        }
        if(e[0xE2]&1) ((void (*)(u8 *))(void *)(g_base + GV_RVA(0x846160)))(e);
    }
    nHid=0; return restored;
}
static void cancelProbe(u64 now) {
    unhideAll();
    for(auto &f:colFrame)f=0xFFFFFFFFu;
    phase=0; holdFrom=0xFFFFFFFFu; lastProbeAt=now; nProbeFail++;
}
static bool clearForGear() {
    float p[3];
    return sameOwner() && g_cfg.unitsPerM>0.0f && cbt::rdF3(gearHero,p) &&
           cbt::nearestTo(p,1500.0f)<0;
}
static void logProbe(int nd, int n1, int n2) {
    logf("NHERO PROBE #%llu: %d renderer objects drawn shown, %d / %d with attached meshes hidden (Jin untouched), %d shown again (drops %d %d %d %d), %d drawn in both shown ticks and in neither hidden one = the gear set (%d eligible meshes)",
         (unsigned long long)nProbes, n1, n2, colN[2].load(), colN[3].load(), colDrop[0].load(), colDrop[1].load(), colDrop[2].load(), colDrop[3].load(), nd, nsN);
    if (!debugLog.load()) return;
    // research: for each hero object, pointers into the near set's entities (depth 0 in the object, depth 1 through its pointers, and through its first record's +0x10)
    struct Hit { u32 path; int k; } ; int logged = 0; static u32 histOff[256]; static int histD[256], histN[256]; int nh = 0;
    auto entOf = [&](u64 p, int &k, u32 &off) { for (int i = 0; i < nsN; i++) { const u64 e = (u64)nsetE[i]; if (p >= e && p < e + 0x4000) { k = i; off = (u32)(p - e); return true; } } return false; };
    auto note = [&](u32 path, bool inD) { for (int i = 0; i < nh; i++) if (histOff[i] == path) { (inD ? histD[i] : histN[i])++; return; } if (nh < 256) { histOff[nh] = path; histD[nh] = inD ? 1 : 0; histN[nh] = inD ? 0 : 1; nh++; } };
    for (int i = 0; i < CS; i++) { const u64 o = col[0][i].load(); if (!o) continue; const bool inD = !colHas(1, o) && !colHas(2, o) && colHas(3, o); u8 *ob = (u8 *)o; if (((u64)ob & 7) || !readable(ob, 0x400)) continue;
        char b[900]; int bo = 0; b[0] = 0; int hits = 0;
        for (int q = 0; q < 0x400; q += 8) { const u64 p = *(u64 *)(ob + q); int k; u32 off; if (entOf(p, k, off)) { note(0x10000u | (u32)q, inD); if (inD && hits < 8) bo += snprintf(b + bo, sizeof b - (size_t)bo, " obj+%x=E%d+%x", q, k, off); hits++; }
            else if (q < 0x200 && p > 0x10000 && !(p & 7) && p < 0x7FFFFFFFFFFFull && readable((void *)p, 0x200)) { for (int q2 = 0; q2 < 0x200; q2 += 8) { const u64 p2 = *(u64 *)(p + q2); if (entOf(p2, k, off)) { note(0x20000000u | ((u32)q << 12) | (u32)q2, inD); if (inD && hits < 8) bo += snprintf(b + bo, sizeof b - (size_t)bo, " obj+%x>+%x=E%d+%x", q, q2, k, off); hits++; } } } }
        u8 *rec = (u8 *)colRec[0][i].load(); if (rec && readable(rec, 0x18)) { u8 *bnd = *(u8 **)(rec + 0x10); if (bnd && !((u64)bnd & 7) && readable(bnd, 0x300)) for (int q = 0; q < 0x300; q += 8) { const u64 p = *(u64 *)(bnd + q); int k; u32 off; if (entOf(p, k, off)) { note(0x40000000u | (u32)q, inD); if (inD && hits < 8) bo += snprintf(b + bo, sizeof b - (size_t)bo, " rec+10>+%x=E%d+%x", q, k, off); hits++; } } }
        if (inD && logged < 48) { logged++; const u64 vp = *(u64 *)ob; const u32 vt = vp >= (u64)g_base && vp < (u64)g_base + 0x4000000 ? (u32)(vp - (u64)g_base) : 0xFFFFFFFFu;
            logf("NHERO HERO OBJ %p vt %x passes %llx rec %p:%s", (void *)ob, vt, (unsigned long long)colPass[0][i].load(), (void *)rec, hits ? b : " (no pointer into the near set within 2 levels)"); } }
    char b[1800]; int bo = 0; b[0] = 0; for (int i = 0; i < nh && bo < 1700; i++) if (histD[i] >= 2) bo += snprintf(b + bo, sizeof b - (size_t)bo, " %s+%x%s:%d/%d", (histOff[i] >> 30) == 1 ? "rec10" : (histOff[i] >> 29) == 1 ? "obj>" : "obj", (histOff[i] >> 29) == 1 ? (histOff[i] >> 12) & 0x1FFFF : histOff[i] & 0xFFFF,
        (histOff[i] >> 29) == 1 ? "" : "", histD[i], histN[i]);
    logf("NHERO PROBE paths (path: in the hero set / NOT in it - a path that names only hero objects identifies them without hiding):%s", nh ? b : " none"); }
// game thread, once per tick (hFvList): arm this tick's replay, drive the probe
static void tick(u8 *f) {
    armFrame = 0xFFFFFFFFu;
    const u32 fr = frameCtr(); const bool gameplay = f == r1::frameObj() && f && f[0x80F09] >= 2 && g_cfg.xr == 4 && g_afw.load() && g_zPhase.load() < 0 && !g_flatRender.load() && ui::mode.load() != ui::M_CINEMA && !ui::camCut.load()
        && g_cur.valid && !g_cur.flat && !g_cur.stereo && g_cur.frame == fr;
    static u64 gpSince=0, nextCheck=0;
    const u64 now=GetTickCount64();
    // Camera cuts and temporary routing changes disarm replay, but do not
    // discard a verified attachment set on the same character and rig.
    if (!gameplay || !want()) {
        if (phase) cancelProbe(now);
        nativeHeroOwner.store(0,std::memory_order_release);
        gpSince=now;
        return;
    }
    u8 *hero=fp::heroPtr();
    const u64 epoch=fp::rigEpoch.load();
    if (hero!=gearHero || epoch!=gearRig) {
        if(phase)cancelProbe(now);
        gearHero=hero; gearRig=epoch;
        haveSet=0; sig=probedSig=0; sigChangedAt=gpSince=nextCheck=now;
    }
    nativeHeroOwner.store((u64)hero,std::memory_order_release);
    if(!hero)return;

    // Check the live registry on every active phase, including the tick before hiding.
    // A new threat cancels collection immediately and restores only our own meshes.
    // An impact or accepted defense may precede registration of its attacker.
    static u64 lastHits=0, lastDefense=0;
    const u64 hits=cbt::nHitsHero.load(), defense=fp::heightDefenseAt.load();
    if (hits!=lastHits || defense!=lastDefense) {
        lastHits=hits; lastDefense=defense;
        if(phase)cancelProbe(now);
        nextCheck=now+1500;
    }
    if (phase && !clearForGear()) { cancelProbe(now); nextCheck=now+1500; }
    if (phase) {
        gather();
        if (sigNow()!=sig) cancelProbe(now);
    }
    if (phase) {
        switch (phase) {
            case 1: {
                colFrame[0]=0xFFFFFFFFu;
                if(hideSigs())for(int i=0;i<nsN;++i) {
                    u8 *e=gear[i].e;
                    Gear current;
                    if(!sameOwner() || !gearIdentity(e,current) || !gear[i].same(current) || (e[0xE2]&1))continue;
                    ((void (*)(u8 *))(void *)(g_base + GV_RVA(0x847DD0)))(e);
                    hidden[nHid++]=current;
                }
                if(!nHid) { probedSig=sig; cancelProbe(now); break; }
                holdFrom=fr; holdTo=fr+3; phase=2; break;
            }
            case 2: colFrame[1] = fr; phase = 3; break;
            case 3: colFrame[1] = 0xFFFFFFFFu; colFrame[2] = fr; phase = 4; break;
            case 4: colFrame[2] = 0xFFFFFFFFu; if(unhideAll())phase=5; else cancelProbe(now); break;
            case 5: phase = 6; break;
            case 6: colFrame[3] = fr; phase = 7; break;
            case 7: { colFrame[3] = 0xFFFFFFFFu; int nd = 0; const int b = 1 - hcur.load(); for (auto &x : hset[b]) x = 0; hN[b] = 0;
                for (int i = 0; i < CS; i++) { const u64 o = col[0][i].load(); if (o && !colHas(1, o) && !colHas(2, o) && colHas(3, o)) { setPut(b, o); nd++; } }
                const int n1 = colN[0].load(), n2 = colN[1].load();
                probedSig=sig;
                if (n1 > 0 && n2 > 0 && colN[2].load() > 0 && colN[3].load() > 0 &&
                    !colDrop[0] && !colDrop[1] && !colDrop[2] && !colDrop[3] && nd > 0 && nd < 1500) { hcur = b; haveSet = 1; } else { nProbeFail++; logf("NHERO PROBE: no usable difference (%d shown, %d hidden, %d vanished) - the set is kept", n1, n2, nd); }
                logProbe(nd, n1, n2); holdFrom = 0xFFFFFFFFu; phase = 0; lastProbeAt = GetTickCount64(); break; } }
    }
    // Outside a probe, sample only the steady gear signature. No duplicate
    // confirmation pass or retry loop on an empty difference. A deferred request
    // survives combat and cannot override the proximity check.
    if (!phase && now>=nextCheck) {
        nextCheck=now+200;
        gather();
        const u64 s=sigNow();
        if(s!=sig){sig=s;sigChangedAt=now;}
        if(nsN && (probeReq.load() || s!=probedSig) && now-gpSince>3000 &&
           now-sigChangedAt>600 && now-lastProbeAt>1500) {
            if(!clearForGear()) nextCheck=now+1500;
            else {
                probeReq.exchange(0);
                for(int k=0;k<4;++k)colClear(k);
                colFrame[0]=fr; phase=1; nProbes++;
            }
        }
    }
    // this tick's replay: eye B's / eye A's cameras from CAM-A (final for this tick here: the view list is built after the camera update)
    if (phase >= 2 && phase <= 5) return;   // hidden ticks (and the one unhiding): nothing to draw
    if (!haveSet.load() && !ownerBinding.load()) { nNoSet++; return; }
    const int b = afw::obOtherEye(g_cur.eye, g_afwFixedEye != 0); if (b < 0 || !g_pairSample.ok) return;
    if (camLog.load() > 0) { camLog--; const u64 ca = camA(); if (isCam(ca)) { const float *w = (const float *)(ca + 0x140); logf("NHCAM tick %u eye %d (B %d): CAM-A pos %.2f %.2f %.2f rows %.3f %.3f %.3f | %.3f %.3f %.3f | %.3f %.3f %.3f | the last eye-B offset used %.2f %.2f %.2f | pose A p %.3f %.3f %.3f B p %.3f %.3f %.3f",
        fr, g_cur.eye, b, w[12], w[13], w[14], w[0], w[1], w[2], w[4], w[5], w[6], w[8], w[9], w[10], lastDlt[0], lastDlt[1], lastDlt[2], g_cur.pose.p[0], g_cur.pose.p[1], g_cur.pose.p[2], g_pairSample.e[b].p[0], g_pairSample.e[b].p[1], g_pairSample.e[b].p[2]); } }
    if (rsz::applying.load()) { nNoCam++; return; }
    eyeA = g_cur.eye; eyeB = b; poseB = g_pairSample.e[b]; memcpy(fovB, g_pairSample.f[b], 16); dumpPoseA = g_cur.pose; memcpy(dumpFovA, g_cur.fov, 16); memcpy(fovA, g_cur.fov, 16); poseA = g_cur.pose;
    // hFvList follows Cam_TemporalUpdate. Freeze the same measured raster
    // phase the host will use, before any batch worker consumes this arm.
    rasterA[0]=rasterA[1]=0;
    rasterTag={fr,g_cur.epoch,g_cur.phase,S && (S->afwDebug&16),false,0};
    if(g_cur.afwRender)g_afwCuts.read(fr,g_cur.epoch,g_cur.phase,rasterTag.cut,rasterA,&rasterTag.known);
    layerAtArm=!maskOnly();
    camFrame = 0xFFFFFFFFu; armFrame = fr; nArm++; }   // 0.22.166e: the cameras are built at the first replay of the tick from the camera the batch itself draws with (*view)
// ---- the replay (any pass job thread, inside ui::hBatch) ----
static thread_local int tl_in = 0, tl_pass = -1, tl_n = 0;
static bool faultWindow() { return tl_in != 0; }   // this thread is inside a replay
static void noteFault() { nFault++; if (disabled.exchange(1)) return; logf("NHERO: FAULT inside a replay (pass %d, %d hero keys) - native hands OFF (afw_native_hands_faulted 1 written to gotvr.ini)", tl_pass, tl_n); logflush();
    wchar_t ini[MAX_PATH]; swprintf(ini, MAX_PATH, L"%ls\\gotvr.ini", g_dir); WritePrivateProfileStringW(L"gotvr", L"afw_native_hands_faulted", L"1", ini); }
// The replay worker needs both buffers or neither. One allocation keeps
// the engine's aligned view loads valid even after a failed attempt.
struct ReplayScratch {
    alignas(64) u64 keys[512];
    alignas(64) u8 view[0x1600];
};
static ReplayScratch* replayScratch() {
    static thread_local ReplayScratch *p=nullptr;
    if(!p)p=static_cast<ReplayScratch*>(_aligned_malloc(sizeof(ReplayScratch),alignof(ReplayScratch)));
    return p;
}
// Parallel batch workers must never combine widths, heights and frame IDs
// from different observations. A missing velocity image leaves no new tag.
static std::atomic<u64> velocityGrid{0};
static bool singleTexture(const D3D12_RESOURCE_DESC& d) {
    return d.Dimension==D3D12_RESOURCE_DIMENSION_TEXTURE2D && d.DepthOrArraySize==1 &&
        d.SampleDesc.Count==1 && d.Width && d.Width<=UINT16_MAX && d.Height && d.Height<=UINT16_MAX;
}
template<typename Read> static bool matchesMotionGrid(u32 frame,const D3D12_RESOURCE_DESC& depth,Read read) {
    if(!singleTexture(depth))return false;
    auto key=[&](const D3D12_RESOURCE_DESC& d){return (u64(frame)<<32)|(d.Width<<16)|d.Height;};
    u64 seen=velocityGrid.load(std::memory_order_relaxed);
    if(seen && u32(seen>>32)==frame)return seen==key(depth);
    D3D12_RESOURCE_DESC mv{};
    if(!read(mv) || !singleTexture(mv))return false;
    const u64 observed=key(mv);
    if(!velocityGrid.compare_exchange_strong(seen,observed,std::memory_order_relaxed) && seen!=observed)return false;
    return observed==key(depth);
}
static bool sceneDepth(u8 *ctx, ID3D12Resource *&nat, D3D12_RESOURCE_DESC& d, int &cnt, DXGI_FORMAT *fmts) {
    u8 *att = *(u8 **)(ctx + 0x308); if (!att || !readable(att, 0x20)) return false; u8 *rt = *(u8 **)(att + 0x18); if (!rt || !readable(rt, 0x40)) return false;
    nat=taa::nativeRec(rt); if(!nat)return false; d=nat->GetDesc();
    if (!(d.Format == DXGI_FORMAT_R32G8X24_TYPELESS || d.Format == DXGI_FORMAT_D32_FLOAT_S8X24_UINT || d.Format == DXGI_FORMAT_R32_TYPELESS || d.Format == DXGI_FORMAT_D32_FLOAT)) return false;
    const u32 frame=frameCtr();
    if(!matchesMotionGrid(frame,d,[&](D3D12_RESOURCE_DESC& mv){
        auto*v=taa::nativeOf(g_base+RVA_AA_OBJ+0xEA90);
        if(!v)return false;
        mv=v->GetDesc();return frame==frameCtr();
    }))return false;
    cnt = 0; for (int i = 7; i >= 0; i--) { u8 *a = *(u8 **)(ctx + 0x2C8 + i * 8); if (a) { cnt = i + 1; break; } }
    for (int i = 0; i < cnt; i++) { u8 *a = *(u8 **)(ctx + 0x2C8 + i * 8); fmts[i] = DXGI_FORMAT_R8G8B8A8_UNORM; if (!a || !readable(a, 0x20)) continue; u8 *r2 = *(u8 **)(a + 0x18); ID3D12Resource *n2 = r2 && readable(r2, 0x40) ? taa::nativeRec(r2) : nullptr; if (n2) fmts[i] = rtvFmtOf(n2->GetDesc().Format); }
    return true; }
typedef void (*FnBatchO)(void **, u8 **);
static int replay(FnBatchO draw, void **obj, u8 **rng) {   // returns the keys drawn twice (0 = nothing)
    if (tl_in || !rng || !want() || !frameOn() || clearPending.load()) return 0;
    const u32 previous=repFrame.load();
    if(previous!=0xFFFFFFFFu && previous!=frameCtr() && clearedFor.load()!=previous) {
        clearPending=true;return 0; // Missing Present: unknown mask until ordered cleanup, never stale foreground.
    }
    u8 *ctx = rng[0], *view = rng[1]; if (!ctx || !view || view != r1::mainView()) return 0;
    const int pass = *(int *)(ctx + 0x2A50); if (pass < 0 || pass >= 45) return 0;
    const int b = *(int *)((u8 *)rng + 0x18), e = *(int *)((u8 *)rng + 0x1C); if (e <= b || e - b > 100000) return 0;
    u64 *keys = *(u64 **)(view + 0x13B8); u8 *recs = *(u8 **)(view + 0x13B0); if (!keys || !recs) { nViewUnread++; return 0; }
    auto* scratch=replayScratch();
    if(!scratch)return 0;
    u64* const tl_keys=scratch->keys;
    u8* const tl_view=scratch->view;
    int n = 0; for (int i = b; i < e; i++) { const u64 k = keys[i]; u8 *rec = recs + (size_t)(k & 0xFFFFu) * 0x80; const u64 o = *(u64 *)(rec + 8); if (isHero(o) || ownedHeroRecord(rec)) { if (n >= int(sizeof(scratch->keys)/sizeof(u64))) { nTooMany++; break; } tl_keys[n++] = k; } }
    if (!n) return 0;
    ID3D12Resource *scene=nullptr;D3D12_RESOURCE_DESC desc{}; int nrt=0; DXGI_FORMAT fm[8];
    if(!sceneDepth(ctx,scene,desc,nrt,fm)){nNotScene++;return 0;}
    ID3D12GraphicsCommandList *gl = taa::listOf(ctx); if (!gl) return 0;
    D3D12_CPU_DESCRIPTOR_HANDLE rt[8]; D3D12_CPU_DESCRIPTOR_HANDLE ds[2];
    {   AcquireSRWLockExclusive(&lk);
        bool ok=matchesTwin(desc);
        // Once a batch has selected this frame's targets, another format
        // must not replace their descriptors while that batch records.
        if (!ok && camFrame.load()!=frameCtr()) {
            ID3D12Device *dv=nullptr;
            if (SUCCEEDED(scene->GetDevice(IID_PPV_ARGS(&dv))) && dv) {ok=makeTwins(dv,desc);dv->Release();}
        }
        for (int i = 0; i < nrt && ok; i++) { rt[i] = nullRtv(fm[i]); ok = rt[i].ptr != 0; }
        if (ok && camFrame.load() != frameCtr()) { u8 *vc = *(u8 **)view; ok = isCam((u64)vc) && buildCam(camB, vc, poseA, fovA, poseB, fovB) && buildCam(camA2, vc, poseA, fovA, poseA, fovA); if (ok) camFrame = frameCtr(); else nNoCam++;
            if (camLogR.load() > 0 && isCam((u64)vc)) { camLogR--; const float *q = (const float *)(vc + 0x170), *w4 = (const float *)(vc + 0x140); logf("NHCAMR frame %u eyeA %d eyeB %d: the batch's camera (*view) pos %.2f %.2f %.2f (+0x170 %.2f %.2f %.2f) | offset %.2f %.2f %.2f | ok %d", frameCtr(), eyeA, eyeB, w4[12], w4[13], w4[14], q[0], q[1], q[2], lastDlt[0], lastDlt[1], lastDlt[2], ok ? 1 : 0); } }   // 0.22.166e this tick's render camera (A's draws use it)
        if (ok) for (int i = 0; i < 2; i++) { ds[i] = dsvH->GetCPUDescriptorHandleForHeapStart(); ds[i].ptr += (SIZE_T)i * dsvStep; }
        ReleaseSRWLockExclusive(&lk); if (!ok || clearPending.load()) { nNoTwin++; return 0; } }
    void **obj2 = *(void ***)(recs + (size_t)(tl_keys[0] & 0xFFFFu) * 0x80 + 8); if (!obj2 || !readable(obj2, 8)) return 0;
    alignas(16) u8 r2[0x28]; memcpy(r2, rng, 0x28); memcpy(tl_view, view, sizeof(scratch->view)); *(u64 **)(tl_view + 0x13B8) = tl_keys; *(u8 **)(r2 + 8) = tl_view; *(int *)(r2 + 0x18) = 0; *(int *)(r2 + 0x1C) = n;
    alignas(16) u8 cbSave[0x150]; memcpy(cbSave, ctx + 0x10B0, 0x150);   // the context's camera block copy, its upload pointer / GPU address and dirty flags (+0x10B0 .. +0x11FA)
    tl_in = 1; tl_pass = pass; tl_n = n;   // the fault window (r1::onFault -> faultWindow / noteFault: the session is ended by the crash, the next one starts with it off)
    {   for (int t = layerAtArm ? 0 : 1; t < 2; t++) {   // twin B (unjittered layer), twin A (scene raster mask)
            *(u8 **)tl_view = t == 0 ? camB : camA2;
            gl->OMSetRenderTargets((UINT)nrt, nrt ? rt : nullptr, FALSE, &ds[t]);
            draw(obj2, (u8 **)r2);
    } }
    tl_in = 0;
    memcpy(ctx + 0x10B0, cbSave, 0x150);   // the engine's own camera block for the next batch: its copy, its GPU address, re-bound (CB_Bind 0x9A1BA0, root slot 2)
    typedef void (*FnCBB)(u8 *, u64, u64, u8 *); ((FnCBB)(g_base + GV_RVA(0x9A1BA0)))(ctx + 0x11E0, 2, *(u32 *)(g_base + GV_RVA(0x1803828)), ctx);
    ctx[0x340] |= 1; if (ui::oFlushRT) ui::oFlushRT(ctx); else ((void (*)(u8 *))(void *)(g_base + RVA_CTX_FLUSHRT))(ctx);   // the engine's targets back on this list
    repFrame = frameCtr(); nReplay++; nReplayKeys += (u64)n; return n; }
// the probe's collector, from ui::hBatch (every batch of the main view, passes < 45, while a probe tick is collected)
static void collect(void **obj, u8 **rng) {
    if (!rng) return; const u32 fr = frameCtr(); int bi = -1; for (int k = 0; k < 4 && bi < 0; k++) if (colFrame[k].load(std::memory_order_relaxed) == fr) bi = k; if (bi < 0) return;
    u8 *ctx = rng[0], *view = rng[1]; if (!ctx || view != r1::mainView()) return; const int pass = *(int *)(ctx + 0x2A50); if (pass < 0 || pass >= 45) return;
    const int b = *(int *)((u8 *)rng + 0x18), e = *(int *)((u8 *)rng + 0x1C); if (e <= b || e - b > 100000) return;
    u64 *keys = *(u64 **)(view + 0x13B8); u8 *recs = *(u8 **)(view + 0x13B0); if (!keys || !recs) return;
    for (int i = b; i < e; i++) { u8 *rec = recs + (size_t)(keys[i] & 0xFFFFu) * 0x80; const u64 o = *(u64 *)(rec + 8); if (o) colAdd(bi, o, pass, (u64)rec); } (void)obj; }
// ---- publish (pub::copyFrame, the mod's own list, before this frame's depth goes to the host) ----
static ID3D12RootSignature *rs = nullptr; static ID3D12PipelineState *pso = nullptr; static ID3D12DescriptorHeap *heap = nullptr; static u32 step = 0; static bool csTried = false, csReady = false;
#include "afw_hero_depth.inc"
static bool csInit(ID3D12Device *dv) {
    if (csReady) return true; if (csTried) return false; csTried = true;
    HMODULE dc = LoadLibraryW(L"d3dcompiler_47.dll"); trans::FnCompile comp = dc ? (trans::FnCompile)(void *)GetProcAddress(dc, "D3DCompile") : nullptr;
    HMODULE d12 = GetModuleHandleW(L"d3d12.dll"); trans::FnSerialize ser = d12 ? (trans::FnSerialize)(void *)GetProcAddress(d12, "D3D12SerializeRootSignature") : nullptr;
    if (!comp || !ser) { logf("NHERO: d3dcompiler_47 / D3D12SerializeRootSignature not found - off"); return false; }
    ID3DBlob *bl = nullptr, *err = nullptr;
    if (FAILED(comp(kCs, sizeof kCs - 1, "nhero", nullptr, nullptr, "main", "cs_5_0", 0, 0, &bl, &err))) { logf("NHERO: shader compile failed (%s) - off", err ? (const char *)err->GetBufferPointer() : "?"); if (err) err->Release(); return false; }
    if (err) err->Release();
    D3D12_DESCRIPTOR_RANGE rg[2]{}; rg[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; rg[0].NumDescriptors = 2; rg[0].OffsetInDescriptorsFromTableStart = 0; rg[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV; rg[1].NumDescriptors = 2; rg[1].OffsetInDescriptorsFromTableStart = 2;
    D3D12_ROOT_PARAMETER rp[2]{}; rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; rp[0].Constants.Num32BitValues = 8; rp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; rp[1].DescriptorTable.NumDescriptorRanges = 2; rp[1].DescriptorTable.pDescriptorRanges = rg; rp[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_ROOT_SIGNATURE_DESC rd{}; rd.NumParameters = 2; rd.pParameters = rp; ID3DBlob *sg = nullptr, *e2 = nullptr;
    if (FAILED(ser(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sg, &e2)) || FAILED(dv->CreateRootSignature(0, sg->GetBufferPointer(), sg->GetBufferSize(), IID_PPV_ARGS(&rs)))) {
        logf("NHERO: root signature failed (%s) - off", e2 ? (const char *)e2->GetBufferPointer() : "?"); if (sg) sg->Release(); if (e2) e2->Release(); bl->Release(); rs = nullptr; return false; }
    sg->Release(); D3D12_COMPUTE_PIPELINE_STATE_DESC cd{}; cd.pRootSignature = rs; cd.CS = {bl->GetBufferPointer(), bl->GetBufferSize()}; const HRESULT hr = dv->CreateComputePipelineState(&cd, IID_PPV_ARGS(&pso)); bl->Release();
    if (FAILED(hr)) { logf("NHERO: pipeline failed 0x%08lx - off", (unsigned long)hr); pso = nullptr; return false; }
    D3D12_DESCRIPTOR_HEAP_DESC hd{}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV; hd.NumDescriptors = 3 * 4; hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(dv->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap)))) { logf("NHERO: descriptor heap failed - off"); heap = nullptr; return false; }
    step = dv->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV); csReady = true; logf("NHERO: the publish pass is ready"); return true; }
// research (near.txt nhdump N): the next published layer image and the depth with its hero bit read back and written to GoTVR\nhdump_N.bin
// (header: magic 'NHD1', w, h, eyeA, eyeB, nearM, poseA (7 floats), fovA (4), poseB (7), fovB (4), camB +0x430 (16), camA2 +0x430 (16); then the layer RGBA16F rows, then the depth R32 rows)
static std::atomic<int> dumpReq{0}; static int dumpN = 0; static ID3D12Resource *dumpRb = nullptr; static u64 dumpFence = 0; static D3D12_PLACED_SUBRESOURCE_FOOTPRINT dfL{}, dfZ{}; static u32 dumpW = 0, dumpH = 0; static u8 dumpHdr[512]; static u32 dumpHdrN = 0;
// Bounded, opt-in mask readbacks: counts only, no capture files. These are
// diagnostics, never a synchronous GPU wait or a production validity heuristic.
static std::atomic<int> statsReq{0}; static bool dumpStats=false; static u32 statsFrame=0; static int statsEye=-1;
struct Pend { u32 frame = 0xFFFFFFFFu; int eyeA = -1, eyeB = -1; GvPose poseB{}; float fovB[4]{}; u32 w = 0, h = 0; float nearM = 0.1f; };
static Pend recPend;
// returns the layer image index used (or -1); heroBit = this frame's depth now carries bit 5
static int record(ID3D12Device *dv, ID3D12GraphicsCommandList *gl, int k, u32 frame, int eyeNow, bool valid, bool depthThisFrame, bool &heroBit, float fineNear) {
    heroBit = false; if (!want() || k < 0 || k > 2) return -1;
    if (ob::on.load()) return -1;   // Plan B owns the layer images
    // A pending diagnostic waits for the layer without suppressing the private mask.
    const bool publishMaskOnly=!layerAtArm, captureLayer=dumpReq.load()>0 && !dumpRb && ob::layOk;
    const bool layer=!publishMaskOnly || captureLayer;
    if (clearPending.load() || repFrame.load()!=frame || !valid || eyeNow!=eyeA ||
        !twOk.load() || !twin[0] || !twin[1] || !dep::scratch || !depthThisFrame ||
        (layer && !ob::layOk)) { if (repFrame.load()==frame) nPubSkip++; return -1; }
    if (dep::sw!=(u32)twDesc.Width || dep::sh!=twDesc.Height ||
        (layer && (dep::sw>ob::layW || dep::sh>ob::layH))) { nPubSkip++; return -1; }
    if (!csInit(dv)) return -1;
    // A mask writes only the private depth image. A busy layer must neither
    // suppress that mask nor invalidate any previous native layer publication.
    GvWriteLease layerWrite(S); int li=-1;
    if(layer) {
        li=layerWrite.reserve(ob::nextLay,GV_TEXCOUNT,GV_LAYCOUNT);
        if(li<0 || li>=GV_LAYCOUNT || !ob::lay[li])return -1;
        gvWriteBegin(&S->layer[li].seq);S->layer[li].fence=0;gvWriteEnd(&S->layer[li].seq);
    }
    const auto base=heap->GetCPUDescriptorHandleForHeapStart();
    auto at=[&](u32 i){auto h=base;h.ptr+=(SIZE_T)(k*4+i)*step;return h;};
    D3D12_SHADER_RESOURCE_VIEW_DESC sv{}; sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; sv.Texture2D.MipLevels = 1; sv.Format = srvFmt;
    // Bind typed null descriptors for the unused resources. Never leave a
    // previous frame's real descriptors in a recycled allocator's table.
    dv->CreateShaderResourceView(twin[1],&sv,at(0));
    dv->CreateShaderResourceView(layer?twin[0]:nullptr,&sv,at(1));
    D3D12_UNORDERED_ACCESS_VIEW_DESC uv{};uv.ViewDimension=D3D12_UAV_DIMENSION_TEXTURE2D;
    uv.Format=DXGI_FORMAT_R32_UINT;dv->CreateUnorderedAccessView(dep::scratch,nullptr,&uv,at(2));
    uv.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
    dv->CreateUnorderedAccessView(layer?ob::lay[li]:nullptr,nullptr,&uv,at(3));
    const int first=layer?0:1;
    D3D12_RESOURCE_BARRIER br[2]{};
    for(int i=first;i<2;++i) {
        br[i].Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        br[i].Transition={twin[i],D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,twinState,
                          D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE};
    }
    gl->ResourceBarrier(2-first,br+first);
    if(layer)trans::barrier(gl,ob::lay[li],D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    // The shared scratch decays to COMMON between submissions, not between
    // this dispatch and pub's copy on the same command list. Make both states
    // explicit; a UAV ordering barrier alone does not permit CopyTextureRegion.
    trans::barrier(gl, dep::scratch, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    ID3D12DescriptorHeap *hs[1] = {heap}; gl->SetDescriptorHeaps(1, hs); gl->SetComputeRootSignature(rs); gl->SetPipelineState(pso);
    const u32 kk[4] = {dep::sw, dep::sh, layer ? 1u : 0u, 0u}; const float kf[4] = {0.02f, fineNear, 0.0f, 0.0f}; gl->SetComputeRoot32BitConstants(0, 4, kk, 0); gl->SetComputeRoot32BitConstants(0, 4, kf, 4);
    D3D12_GPU_DESCRIPTOR_HANDLE gb = heap->GetGPUDescriptorHandleForHeapStart(); gb.ptr += (UINT64)(k * 4) * step; gl->SetComputeRootDescriptorTable(1, gb);
    gl->Dispatch((dep::sw + 7) / 8, (dep::sh + 7) / 8, 1);
    // In the mask path the scratch transition orders the only UAV writer.
    if(layer) {
        D3D12_RESOURCE_BARRIER u{}; u.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;
        u.UAV.pResource=ob::lay[li];gl->ResourceBarrier(1,&u);
        trans::barrier(gl,ob::lay[li],D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COMMON);
    }
    trans::barrier(gl, dep::scratch, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COMMON);
    if ((captureLayer || statsReq.load() > 0) && !dumpRb) {   // research: depth only for counts, layer + depth for saved captures
        dumpStats=!captureLayer; statsFrame=frame;statsEye=eyeNow;
        if(dumpStats) logf("NHMASKPUB frame %u eye %d staleClear %u clearedFor %u replay %u",frame,eyeNow,staleClearFrame.load(),clearedFor.load(),repFrame.load());
        const auto zd=dep::scratch->GetDesc(); u32 nr=0; u64 rs=0,tl=0,tz=0;
        if(captureLayer) {
            const auto ld=ob::lay[li]->GetDesc();
            dv->GetCopyableFootprints(&ld,0,1,0,&dfL,&nr,&rs,&tl);
        }
        dv->GetCopyableFootprints(&zd,0,1,(tl+511)&~511ull,&dfZ,&nr,&rs,&tz);
        D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_READBACK; D3D12_RESOURCE_DESC bd{}; bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; bd.Width = dfZ.Offset + tz; bd.Height = 1; bd.DepthOrArraySize = 1; bd.MipLevels = 1; bd.SampleDesc.Count = 1; bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if (SUCCEEDED(dv->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&dumpRb)))) {
            if(!dumpStats) { D3D12_TEXTURE_COPY_LOCATION d1{dumpRb, D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, {}}, s1{ob::lay[li], D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}; d1.PlacedFootprint = dfL; gl->CopyTextureRegion(&d1, 0, 0, 0, &s1, nullptr); }
            D3D12_TEXTURE_COPY_LOCATION d2{dumpRb, D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, {}}, s2{dep::scratch, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}; d2.PlacedFootprint = dfZ; gl->CopyTextureRegion(&d2, 0, 0, 0, &s2, nullptr);
            dumpN = captureLayer ? dumpReq.exchange(0) : 0; dumpFence = ~0ull; logf("NHERO: nhdump_%d - copies recorded (frame %u)", dumpN, frame); dumpW = dep::sw; dumpH = dep::sh; u32 o = 0; auto put = [&](const void *p, u32 n) { if (o + n <= sizeof dumpHdr) { memcpy(dumpHdr + o, p, n); o += n; } };
            const u32 mg = 0x3144484Eu; put(&mg, 4); put(&dumpW, 4); put(&dumpH, 4); put(&eyeA, 4); put(&eyeB, 4); put(&dep::nearM, 4); put(&dumpPoseA, sizeof(GvPose)); put(dumpFovA, 16); put(&poseB, sizeof(GvPose)); put(fovB, 16); put(camB + 0x430, 64); put(camA2 + 0x430, 64); dumpHdrN = o; }
        else { dumpRb = nullptr; logf("NHERO: nhdump - the readback buffer failed (%llu bytes)", (unsigned long long)bd.Width); dumpReq = 0; statsReq=0; } }
    clearOn(gl,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,layer);
    Pend p; p.frame = frame; p.eyeA = eyeA; p.eyeB = eyeB; p.poseB = poseB; memcpy(p.fovB, fovB, 16); p.w = dep::sw; p.h = dep::sh; p.nearM = dep::nearM; recPend = p; heroBit = true; return publishMaskOnly ? -1 : li; }
// Recording a clear is not a submission. A stale back buffer can cause the
// caller to discard the entire closed list. Retry any unsubmitted readback
// and allow the producer queue to clear both twins on that path.
static void discardRecord() {
    if (dumpFence!=~0ull || !dumpRb)return;
    dumpRb->Release();dumpRb=nullptr;dumpFence=0;
    if(!dumpStats && dumpN>0){int empty=0;dumpReq.compare_exchange_strong(empty,dumpN);}
}
static void submitted(u32 frame,int li) {
    clearedFor=frame;
    if(li<0)++nMaskPub;
}
static void dumpPoll(ID3D12Fence *f) {   // pub, every frame
    if (dumpRb && dumpFence && dumpFence != ~0ull && f) { static u64 last = 0; if (last != dumpFence) { last = dumpFence; logf("NHERO: nhdump_%d - waiting for fence %llu (done %llu)", dumpN, (unsigned long long)dumpFence, (unsigned long long)f->GetCompletedValue()); } }
    if (!dumpRb || !dumpFence || dumpFence == ~0ull || !f || f->GetCompletedValue() < dumpFence) return; void *m = nullptr; D3D12_RANGE rr{0, (SIZE_T)dumpRb->GetDesc().Width};   /* 0.22.166f the whole buffer (RowPitch x H ran past the last row's end: Map refused) */
    const HRESULT mh = dumpRb->Map(0, &rr, &m); if (FAILED(mh)) logf("NHERO: nhdump - Map failed 0x%08lx", (unsigned long)mh);
    if(dumpStats) {
        if(SUCCEEDED(mh)) {
            u32 marked=0,nonzero=0;
            for(u32 y=0;y<dumpH;y++) {const u32 *row=(const u32*)((const u8*)m+dfZ.Offset+(u64)y*dfZ.Footprint.RowPitch);
                for(u32 x=0;x<dumpW;x++){marked+=(row[x]&32u)!=0;nonzero+=(row[x]&~63u)!=0;}}
            logf("NHMASKSTAT frame %u eye %d size %ux%u marked %u nonzero %u",statsFrame,statsEye,dumpW,dumpH,marked,nonzero);
            D3D12_RANGE wr{0,0};dumpRb->Unmap(0,&wr);
        }
        // Cancellation can race the render thread; never decrement zero to -1.
        int remaining=statsReq.load();while(remaining>0 && !statsReq.compare_exchange_weak(remaining,remaining-1)){}
        dumpRb->Release();dumpRb=nullptr;dumpFence=0;return;
    }
    if (SUCCEEDED(mh)) { wchar_t fn[MAX_PATH]; swprintf(fn, MAX_PATH, L"%ls\\nhdump_%d.bin", g_dir, dumpN); FILE *fp = _wfopen(fn, L"wb");
        if (!fp) logf("NHERO: nhdump - cannot open %ls", fn);
        if (fp) { fwrite(dumpHdr, 1, dumpHdrN, fp); for (u32 y = 0; y < dumpH; y++) fwrite((u8 *)m + dfL.Offset + (u64)dfL.Footprint.RowPitch * y, 1, (size_t)dumpW * 8, fp); for (u32 y = 0; y < dumpH; y++) fwrite((u8 *)m + dfZ.Offset + (u64)dfZ.Footprint.RowPitch * y, 1, (size_t)dumpW * 4, fp); fclose(fp); logf("NHERO: nhdump_%d.bin written (%ux%u)", dumpN, dumpW, dumpH); }
        D3D12_RANGE wr{0, 0}; dumpRb->Unmap(0, &wr); }
    dumpRb->Release(); dumpRb = nullptr; dumpFence = 0; }
static void commit(int li, u64 v, u32 tagA) {
    if (dumpFence == ~0ull) dumpFence = v;
    if (li < 0 || li >= GV_LAYCOUNT || !S) return; const Pend &p = recPend; GvLayer &L = S->layer[li];
    gvWriteBegin(&L.seq); L.tex = (u32)li; L.fence = v; L.gen = (u32)S->texGen; L.frameA = tagA; L.eyeA = (u32)p.eyeA; L.eyeB = (u32)p.eyeB; L.poseB = p.poseB; memcpy(L.fovB, p.fovB, 16); L.w = p.w; L.h = p.h; L.flags = GV_LAYER_HERO; L.nearM = p.nearM; gvWriteEnd(&L.seq); nPub++; }
static void log10s() {
    static u64 tl = 0; const u64 tn = GetTickCount64(); if (tn - tl < 10000) return; tl = tn; if (!on.load() && !mask.load()) return;
    if (const u64 found = nOwnedKeys.exchange(0)) logf("NHERO OWNERS: %llu replay keys identified by exact player binding", (unsigned long long)found);
    if (maskOnly()) logf("   NHERO/10s: drawn hero mask images %llu", (unsigned long long)nMaskPub.exchange(0));
    const int c = hcur.load();
    logf("   NHERO/10s: native hands %s - ticks armed %llu, batches drawn twice %llu (hero keys %llu), layers published %llu (skipped %llu) | gear set %d objects (probes %llu, failed %llu, hidden frames held %llu) | not drawn: no set %llu, camera %llu, no twin %llu, not the scene depth %llu, >512 keys %llu | stale twins cleared %llu | faults %llu",
         disabled.load() ? "OFF (fault)" : "on", (unsigned long long)nArm.exchange(0), (unsigned long long)nReplay.exchange(0), (unsigned long long)nReplayKeys.exchange(0), (unsigned long long)nPub.exchange(0), (unsigned long long)nPubSkip.exchange(0),
         haveSet.load() ? hN[c].load() : 0, (unsigned long long)nProbes, (unsigned long long)nProbeFail, (unsigned long long)nHold.exchange(0), (unsigned long long)nNoSet.exchange(0), (unsigned long long)nNoCam.exchange(0), (unsigned long long)nNoTwin.exchange(0), (unsigned long long)nNotScene.exchange(0),
         (unsigned long long)nTooMany.exchange(0), (unsigned long long)nStaleClear.exchange(0), (unsigned long long)nFault.load()); }
} // namespace nh

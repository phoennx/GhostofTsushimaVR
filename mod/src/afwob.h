// afwob.h - GoTVR 0.22.108 AFW: the other eye's layer (docs/AFW_TRANSPARENCY_PLAN.md 4 "Plan B", docs/AFW_VIDEOS_20261102_1318.md 3.2-3.3,
// docs/AFW_REVIEW_0_22_72.md 4). Everything here is OFF by default (gotvr.ini afw_other_trans 0, afw_near_pass 0) and fails closed: any missing piece
// skips the whole second run for that tick (counted per reason: AFWOB/10s), nothing is published, the host warps as before.
//
// Plan B (afw_other_trans 1): under AFW (xr 4, vr_afw, alternate- or fixed-eye, not same-frame) each tick appends the R1 second RenderView V2 again
// (hFvList) and runs its graph a second time (hRVPostInner) for eye B - the eye the host will warp - masked to the transparent passes 45 .. 56
// (obSkipMask: every pass >= 14 else is nopped; 0 .. 13 always run, they build the view constants; pass 59 - the DLSS evaluate - never runs twice).
//   - before it: run 1's pass contexts are drained (r1::drainFirst: none of them may record with eye B's camera), CAM-A gets eye B's rotation /
//     frustum with eye A's position (rfix - BUG-20: the engine renders camera-relative), V2's camera snapshot is refreshed (RV_Snapshot);
//   - V2's first transparent body (on V2's pass-56 thread, trans.h's pairing): run 1's HDR before its transparents (trans::pre = eye A's opaque) is
//     copied back into the HDR target, so B's transparents blend over A's opaques (and test against A's depth - B's particles are clipped by A's
//     occluders at silhouettes, the doc's accepted error);
//   - V2's first body >= 57 (masked - its body never runs, only this hook): the HDR target -> post2 (private), then run 1's post-transparency HDR
//     (trans::post) back into the target - every later reader (the next tick's temporal passes) sees run 1's frame;
//   - at Present (pub::copyFrame, the mod's own list, after the frame's lists): a compute pass writes deltaB = post2 - pre into the shared layer image
//     (GvLayer, shared block v30), published with eye A's fence; the host adds it over its warp (xrafw.h afwl::composite).
//   - the camera goes back to eye A at the end-of-frame wait (r1::hVcEnd, before the light binning) and is checked against its snapshot.
// The near pass (afw_near_pass): 2 = research - once per 10 s, per pass 14 .. 44, how many draw keys the view has and how many of their renderer
// records match the near set (Jin, his children / gadgets, the hand lock's held models) by pointer, or by the record's world box within afw_near_m of
// the camera (the box at record +0x10 -> +0x1E0 / +0x1F0 is what Pass_Draw reads for type 0x4DD - a guess for the other types, hence both tests
// counted apart). 1 = EXPERIMENTAL (off, not proven): the passes listed in afw_near_passes run in V2 too with their keys compacted to the near set,
// and B's near colour / depth (where V2 changed the depth) go into the layer; run 1's depth / G-buffer are NOT restored after it.
namespace ob {
enum Why { W_OFF, W_DISABLED, W_NOTAFW, W_SAMEFRAME, W_FLAT, W_MENU, W_CINE, W_PACKET, W_EYE, W_R1, W_TRANS, W_TABLE, W_LAYER, W_V2, W_DRAIN, W_PAIR, W_SIZE, W_CAM, W_NOPOST, W_PUB, W_N };
static const char *const kWhy[W_N] = {"off", "disabled after a fault", "not AFW", "same-frame", "flat context", "menu (not a gameplay frame)", "cutscene", "no eye packet",
    "no other eye (fixed eye with swap / F9 yaw test)", "R1 debug run / F1 active", "transparency copies off (afw_trans_cover, ttgt 100)", "pass table not verified", "no shared layer images",
    "second view not built", "run 1 not drained in 40 ms", "run 1 made no before/after HDR pair this tick", "size mismatch", "camera switch refused", "the second run made no layer", "publish refused"};
std::atomic<int> on{0}, disabled{0}, maskMode{0}; static std::atomic<int> nearMode{0};   /* 0.22.108b maskMode: near.txt obmask (simulator A/B) */ static float nearMeters = 1.0f; static uint64_t nearRun = 0; static int iniFaulted = 0;
static std::atomic<u64> nSkip[W_N], nArmed{0}, nRun{0}, nLate{0}, nInject{0}, nPost2{0}, nPub{0}, nFault{0}, nReapply{0}, nRestore{0}, nRestoreFix{0}, nRestoreDiff{0}, nVelV2{0}, nDrop{0}, nCompact{0}, nCompactKept{0};
static std::atomic<u64> usDrain{0}, usRun{0}, usMax{0}; static std::atomic<u32> lastDiffOff[4];
static std::atomic<u8 *> v2{nullptr};
static int consecDrain = 0;
// this tick (game thread)
static u32 armFrame = 0xFFFFFFFFu; static std::atomic<u32> runFrame{0xFFFFFFFFu}; static int eyeA = -1, eyeB = -1; static GvPose poseA{}, poseB{}; static float fovA[4], fovB[4]; static u64 m0 = 0, m1 = 0;
static std::atomic<u32> injFrame{0xFFFFFFFFu}, postFrame{0xFFFFFFFFu}, nearFrame{0xFFFFFFFFu}; static int armV2 = 0; static std::atomic<unsigned long> t56v2{0};
struct Pend { u32 frame = 0xFFFFFFFFu; int eyeA = -1, eyeB = -1; GvPose poseB{}; float fovB[4]{}; u32 w = 0, h = 0, flags = 0; float nearM = 0.1f; };
static Pend pend[8]; static volatile LONG pendSeq[8];
// the camera (game thread)
static bool held = false; static u8 *heldCam = nullptr; static u32 heldFrame = 0; alignas(16) static u8 snap[0x7D0];   // CAM-A + 0x100 .. + 0x8D0 before the switch
static float bW[16], bP[16], bT[2], bDlt[3], bPos[3];
// private images (the V2 pass thread creates them; trans::dev)
static ID3D12Resource *post2 = nullptr, *nearC = nullptr, *nearZ = nullptr; static D3D12_RESOURCE_STATES post2St = D3D12_RESOURCE_STATE_COPY_DEST, nearCSt = D3D12_RESOURCE_STATE_COPY_DEST, nearZSt = D3D12_RESOURCE_STATE_COPY_DEST; static u32 pw = 0, ph = 0; static DXGI_FORMAT pf = DXGI_FORMAT_UNKNOWN; static u32 zw = 0, zh = 0;
// the shared layer images (pub's device; created with the eye images, same generation)
static ID3D12Resource *lay[GV_LAYCOUNT], *lzd[GV_LAYCOUNT]; static HANDLE layHd[GV_LAYCOUNT], lzdHd[GV_LAYCOUNT]; static u32 layW = 0, layH = 0, nextLay = 0; static std::atomic<bool> layOk{false};
// the layer compute pass (pub's list)
static ID3D12RootSignature *rs = nullptr; static ID3D12PipelineState *pso = nullptr; static ID3D12DescriptorHeap *heap = nullptr; static u32 step = 0; static bool csTried = false, csReady = false;
// the near-set research (mode 2)
enum { NS = 48 }; static const void *nset[NS]; static int nsN = 0; static float camP[3]; static std::atomic<u32> censusFrame{0xFFFFFFFFu}; static std::atomic<int> censusView{0};
static std::atomic<u32> cKeys[afw::kObPasses], cPtr[afw::kObPasses], cBox[afw::kObPasses], cBodies[afw::kObPasses]; static u32 lKeys[afw::kObPasses], lPtr[afw::kObPasses], lBox[afw::kObPasses]; static int lView = -1, lSet = 0; static std::atomic<u32> boxVt[4];
static const char kCs[] =
    "cbuffer K : register(b0) { uint4 sz; float4 prm; };\n"   // sz = w, h, mode (bit 0 deltaB, bit 1 near); prm.x = the near depth's relative change
    "Texture2D<float4> PRE : register(t0); Texture2D<float4> POST : register(t1); Texture2D<float4> NC : register(t2); Texture2D<float> NZ : register(t3); Texture2D<float> AZ : register(t4);\n"
    "RWTexture2D<float4> LC : register(u0); RWTexture2D<float> LZ : register(u1);\n"
    "[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {\n"
    "  if (id.x >= sz.x || id.y >= sz.y) return; float4 o = float4(0.0, 0.0, 0.0, 0.0); float z = 0.0;\n"
    "  if ((sz.z & 1u) != 0u) { float4 d = POST.Load(int3(id.xy, 0)) - PRE.Load(int3(id.xy, 0)); if (all(d == d)) o = float4(d.rgb, 0.0); }\n"   // afwmath obTransComposite's deltaB (NaN-safe)
    "  if ((sz.z & 2u) != 0u) { float zb = NZ.Load(int3(id.xy, 0)); float za = asfloat(asuint(AZ.Load(int3(id.xy, 0))) & ~31u);\n"   // A's depth without trans.h's cover / mvfix's move bits
    "    if (zb > 1e-7 && abs(zb - za) > prm.x * max(zb, za)) { z = zb; o = float4(NC.Load(int3(id.xy, 0)).rgb, 1.0); } }\n"   // where V2's near passes changed the depth: B's near texel
    "  LC[id.xy] = o; LZ[id.xy] = z; }\n";
static void loadCfg() {
    wchar_t ini[MAX_PATH]; swprintf(ini, MAX_PATH, L"%ls\\gotvr.ini", g_dir); wchar_t q[160];
    if (!GetPrivateProfileStringW(L"gotvr", L"afw_other_trans", L"", q, 16, ini)) WritePrivateProfileStringW(L"gotvr", L"afw_other_trans", L"0", ini);
    if (!GetPrivateProfileStringW(L"gotvr", L"afw_near_pass", L"", q, 16, ini)) WritePrivateProfileStringW(L"gotvr", L"afw_near_pass", L"0", ini);
    on = GetPrivateProfileIntW(L"gotvr", L"afw_other_trans", 0, ini) != 0 ? 1 : 0; const int nm = GetPrivateProfileIntW(L"gotvr", L"afw_near_pass", 0, ini); nearMode = nm == 1 || nm == 2 ? nm : 0;
    GetPrivateProfileStringW(L"gotvr", L"afw_near_m", L"1.0", q, 16, ini); const float r = (float)_wtof(q); nearMeters = std::isfinite(r) && r > 0.05f && r < 5.0f ? r : 1.0f;
    GetPrivateProfileStringW(L"gotvr", L"afw_near_passes", L"", q, 160, ini); nearRun = 0; for (const wchar_t *p = q; *p; ) { wchar_t *e = nullptr; const long v = wcstol(p, &e, 10); if (e == p) { p++; continue; } if (v >= afw::kObAlways && v < afw::kObTransFrom) nearRun |= 1ull << v; p = e; }
    iniFaulted = GetPrivateProfileIntW(L"gotvr", L"afw_other_trans_faulted", 0, ini);
    if (iniFaulted && (on.load() || nearMode.load() == 1)) { disabled = 1; logf("AFWOB: OFF - the last session faulted during the second run (afw_other_trans_faulted 1 in gotvr.ini; set it to 0 to try again)"); }
    logf("AFWOB: the other eye's transparents (Plan B) %s (afw_other_trans %d) | near pass %s (afw_near_pass %d; afw_near_m %.2f; afw_near_passes 0x%llx)", on.load() ? "ON - passes 45 .. 56 re-run for the warped eye every tick" : "off", on.load(),
         nearMode.load() == 2 ? "RESEARCH - draw keys per pass vs the near set, logged every 10 s" : nearMode.load() == 1 ? "EXPERIMENTAL - the listed passes re-run for the warped eye with their draws cut to the near set" : "off", nearMode.load(), nearMeters, (unsigned long long)nearRun);
    if (nearMode.load() == 1 && !nearRun) logf("AFWOB: afw_near_pass 1 without afw_near_passes (e.g. 17,18) - no opaque pass is re-run; the near layer stays empty");
    if (nearMode.load() == 1 && !on.load()) logf("AFWOB: afw_near_pass 1 needs afw_other_trans 1 (the same second run) - near pass off"); }
static bool want() { return (on.load() != 0) && !disabled.load(); }
static void skip(Why w) { if (w >= 0 && w < W_N) nSkip[w]++; }
static bool isV2Ctx(u8 *ctx) { u8 *s = v2.load(std::memory_order_relaxed); if (!s || !ctx) return false; if (!readable(ctx + 0x2A60, 8)) return false; u8 *v = *(u8 **)(ctx + 0x2A60);
    return v == s || (v && !((u64)v & 7) && readable(v + 0x10, 8) && *(u8 **)(v + 0x10) == s); }
static void noteVelV2() { nVelV2++; }
// the near set (game thread, the frame's view list): Jin, his child entities two levels down (gadgets, the katana, the bow ...), the hand lock's held models and
// their extras; the camera's position (CAM-A + 0x550, absolute)
static void addSet(const void *p) { if (!p || nsN >= NS) return; for (int i = 0; i < nsN; i++) if (nset[i] == p) return; nset[nsN++] = p; }
static void gatherSet() {
    nsN = 0; u8 *hero = fp::heroPtr(); addSet(hero);
    if (hero && readable(hero + 0x2C8, 8)) { int n = 0; for (u8 *c = *(u8 **)(hero + 0x2C8); c && n < 24; c = readable(c + 0x40, 8) ? *(u8 **)(c + 0x40) : nullptr, n++) { if (((u64)c & 7) || !readable(c, 0x2D0)) break; addSet(c);
            int m = 0; if (readable(c + 0x2C8, 8)) for (u8 *d = *(u8 **)(c + 0x2C8); d && m < 8; d = readable(d + 0x40, 8) ? *(u8 **)(d + 0x40) : nullptr, m++) { if (((u64)d & 7) || !readable(d, 0x48)) break; addSet(d); } } }
    for (int h = 0; h < 2; h++) { fp::hlock::Slot s; if (fp::hlock::readSlot(h, s) && s.e) { addSet(s.e); addSet(s.extra); } }
    const u64 a = camA(); if (isCam(a) && readable((void *)(a + 0x550), 12)) memcpy(camP, (void *)(a + 0x550), 12); }
// hFvList (game thread, the frame's view list is built): arm the second run for this tick? Every refusal counted by reason
static bool decide(u8 *f) {
    { const u32 rf = runFrame.load(); if (rf != 0xFFFFFFFFu && postFrame.load() != rf) skip(W_NOPOST); }   // the last tick's second run left no layer (V2's copies never came)
    armFrame = 0xFFFFFFFFu; runFrame = 0xFFFFFFFFu;
    if (nearMode.load() == 2) { static u64 lastC = 0; const u64 nw = GetTickCount64(); if (nw - lastC >= 10000) { lastC = nw; gatherSet(); censusFrame = frameCtr(); } }
    if (!on.load()) { return false; }
    if (disabled.load()) { skip(W_DISABLED); return false; }
    if (g_cfg.xr != 4 || !g_afw.load() || !S || !S->afwOn) { skip(W_NOTAFW); return false; }
    if (g_zPhase.load() >= 0) { skip(W_SAMEFRAME); return false; }
    if (g_flatRender.load()) { skip(W_FLAT); return false; }
    if (!f || f[0x80F09] < 2) { skip(W_MENU); return false; }
    if (ui::mode.load() == ui::M_CINEMA || ui::camCut.load()) { skip(W_CINE); return false; }
    if (!g_cur.valid || g_cur.flat || g_cur.stereo || g_cur.frame != frameCtr()) { skip(W_PACKET); return false; }
    const int b = afw::obOtherEye(g_cur.eye, g_afwFixedEye != 0); if (b < 0 || m_yaw.load()) { skip(W_EYE); return false; }   /* 0.22.194 owner C: no longer refused under afw_anchor_rebase (resolve 3 needs it on; the layer is the same tick as A and the host composites it in screen space) */
    if (r1::on.load() || m_offTest.load() || rsz::applying.load()) { skip(W_R1); return false; }
    if (!trans::enabled.load() || !trans::copyOn.load() || trans::tgtMode.load() != 100 || !trans::currentHdr() || !trans::ready) { skip(W_TRANS); return false; }
    if (!r1::tabOk) { skip(W_TABLE); return false; }
    if (!layOk) { skip(W_LAYER); return false; }
    eyeA = g_cur.eye; eyeB = b; poseA = g_cur.pose; memcpy(fovA, g_cur.fov, 16); poseB = g_pairSample.e[b]; memcpy(fovB, g_pairSample.f[b], 16);
    afw::obSkipMask(m0, m1, nearMode.load() == 1 ? nearRun : 0);
    if (nearMode.load() == 1) gatherSet();
    return true; }
static void noV2() { skip(W_V2); armFrame = 0xFFFFFFFFu; }
static void armed(u8 *v2v) { v2 = v2v; armFrame = frameCtr(); nArmed++; }
static bool armedNow() { return armFrame == frameCtr(); }
static void mask(u64 &a, u64 &b) { a = m0; b = m1; if (maskMode.load() == 1) { a = 0; b = 0; for (int i = afw::kObAlways; i < afw::kObPasses; i++) { if (i < 64) a |= 1ull << i; else b |= 1ull << (i - 64); } } }
// eye B's camera onto CAM-A (game thread, run 1 drained): rows / frustum from afwmath obEyeRows, A's position, the eye offset folded into the relative VP
static void apply(u8 *cb) {
    memcpy(cb + 0x140, bW, 64); memcpy(cb + 0x200, bP, 64); memcpy(cb + 0x680, bT, 8); oSlot43(cb);
    float V[16]; memcpy(V, cb + 0x430, 64); for (int j = 0; j < 4; j++) V[12 + j] -= bDlt[0] * V[j] + bDlt[1] * V[4 + j] + bDlt[2] * V[8 + j];
    const float p4[4] = {bPos[0], bPos[1], bPos[2], 1.0f}; typedef void (*FnSVPF)(void *, const float *, const float *); ((FnSVPF)(g_base + RVA_CAM_SETVPF))(cb, p4, V); }
static bool camToB() {
    u8 *cb = (u8 *)camA(); if (!isCam((u64)cb) || !readable(cb + 0x100, sizeof snap) || rsz::applying.load()) return false;
    memcpy(snap, cb + 0x100, sizeof snap); const float *w = (const float *)(cb + 0x140), *P = (const float *)(cb + 0x200), *T = (const float *)(cb + 0x680);
    float RgA[3][3], dgA[3], RgB[3][3], dgB[3]; poseLocal(poseA, RgA, dgA); poseLocal(poseB, RgB, dgB);
    float oB[16], dlt[3]; afw::obEyeRows(RgA, dgA, RgB, dgB, w, g_cfg.unitsPerM, g_cfg.headPos != 0, oB, dlt);
    float g[16]; memcpy(g, P, 64); const float sw = g[11]; if (!(fabsf(fabsf(sw) - 1.0f) < 1e-3f)) return false;
    const float lA = tanf(fovA[0]), rA = tanf(fovA[1]), uA = tanf(fovA[2]), dA = tanf(fovA[3]), l = tanf(fovB[0]), r = tanf(fovB[1]), u = tanf(fovB[2]), d = tanf(fovB[3]);
    if (!(rA - lA > 1e-4f) || !(uA - dA > 1e-4f) || !(r - l > 1e-4f) || !(u - d > 1e-4f)) return false;
    const float jx = g[8] + sw * (rA + lA) / (rA - lA), jy = g[9] + sw * (uA + dA) / (uA - dA);   // A's own jitter / offsets kept (hSlot43: g[8] = -s (r + l) / (r - l) + jx)
    g[0] = 2 / (r - l); g[8] = -sw * (r + l) / (r - l) + jx; g[5] = 2 / (u - d); g[9] = -sw * (u + d) / (u - d) + jy;
    float t2[2] = {T[0], T[1]}; if (g_cfg.widen) { t2[0] = fmaxf(-l, r); t2[1] = fmaxf(u, -d); }
    for (float v : oB) if (!std::isfinite(v)) return false; for (float v : g) if (!std::isfinite(v)) return false; for (float v : dlt) if (!std::isfinite(v)) return false;
    memcpy(bW, oB, 64); memcpy(bP, g, 64); memcpy(bT, t2, 8); memcpy(bDlt, dlt, 12); memcpy(bPos, w + 12, 12);
    apply(cb); held = true; heldCam = cb; heldFrame = frameCtr(); return true; }
static bool holds(void *cam) { return held && (u8 *)cam == heldCam; }
static void restoreCam(const char *why);
static bool reapply(void *cam) { if (frameCtr() != heldFrame) { restoreCam("a new tick's camera update"); return false; } nReapply++; apply((u8 *)cam); return true; }   // an engine slot-43 update while eye B is on: eye B again (a new tick: eye A back, then hSlot43's own path)
// back to eye A (game thread, at the end-of-frame wait - all of V2's jobs are recorded - before the light binning): A's inputs back, the engine derives the rest
// again; whatever then still differs from the snapshot is put back where it is the camera's derived matrices / position, counted (and logged) elsewhere
static void restoreCam(const char *why) {
    if (!held) return; held = false; u8 *cb = heldCam; heldCam = nullptr;
    if (!isCam((u64)cb) || (u64)cb != camA() || !readable(cb + 0x100, sizeof snap)) { logf("AFWOB: the camera changed before it went back to eye A (%s) - left alone", why); return; }
    memcpy(cb + 0x140, snap + 0x40, 64); memcpy(cb + 0x200, snap + 0x100, 64); memcpy(cb + 0x680, snap + 0x580, 8); oSlot43(cb); nRestore++;
    int nd = 0, nf = 0; for (u32 o = 0; o < sizeof snap; o += 4) { if (!memcmp(cb + 0x100 + o, snap + o, 4)) continue; const u32 off = 0x100 + o;
        if ((off >= 0x240 && off < 0x2C0) || (off >= 0x430 && off < 0x4B0) || (off >= 0x550 && off < 0x560)) { memcpy(cb + off, snap + o, 4); nf++; } else { if (nd < 4) lastDiffOff[nd] = off; nd++; } }
    if (nf) nRestoreFix++; if (nd) nRestoreDiff++; }
// hRVPostInner (game thread) after run 1's RV_Post: drain run 1, check this tick's pieces, switch the camera; false = V2 runs only passes 0 .. 13 (the 0.7.6 F3
// state the owner saw harmless) with the camera untouched
static bool beforeRun2(u64 &a, u64 &b) {
    const u64 t0 = afwt::us(), to0 = r1::drainTimeouts.load(); r1::drainFirst(r1::poolMid.load()); usDrain += afwt::us() - t0;
    Why w = W_N;
    if (r1::drainTimeouts.load() != to0) { w = W_DRAIN; if (++consecDrain >= 3) { disabled = 1; logf("AFWOB: run 1 did not drain within 40 ms three ticks in a row - Plan B OFF for this session"); } } else consecDrain = 0;
    if (w == W_N && trans::pairFrame.load() != frameCtr()) w = W_PAIR;
    if (w == W_N && (!trans::pre || !trans::post || trans::curNat != trans::hdr || trans::cw > layW || trans::ch > layH || !trans::cw || !trans::ch)) w = W_SIZE;
    if (w == W_N && !trans::currentHdr()) w = W_TRANS;
    if (w == W_N) { const D3D12_RESOURCE_DESC hd = trans::hdr->GetDesc(); if (hd.Width != trans::cw || hd.Height != trans::ch || hd.Format != trans::cf) w = W_SIZE; }
    if (w == W_N && !camToB()) w = W_CAM;
    if (w != W_N) { skip(w); nLate++; armFrame = 0xFFFFFFFFu; u64 x0 = 0, x1 = 0; for (int i = afw::kObAlways; i < afw::kObPasses; i++) { if (i < 64) x0 |= 1ull << i; else x1 |= 1ull << (i - 64); } a = x0; b = x1; return false; }
    typedef void (*FnSnap)(void *); ((FnSnap)(g_base + RVA_RV_SNAPSHOT))(v2.load());
    runFrame = frameCtr(); armV2 = 0; return true; }
static void afterRun2(u64 t0) { const u64 d = afwt::us() - t0; usRun += d; if (d > usMax.load()) usMax = d; nRun++; }
static bool frameOn() { return runFrame.load(std::memory_order_relaxed) == frameCtr(); }
// --- V2's pass bodies (V2's pass-56 thread; hPassBody, before the mask return) ---
static bool privImg(ID3D12Resource *&r, D3D12_RESOURCE_STATES &st, u32 w, u32 h, DXGI_FORMAT f, D3D12_RESOURCE_FLAGS fl = D3D12_RESOURCE_FLAG_NONE) {
    if (r) { const D3D12_RESOURCE_DESC d = r->GetDesc(); if (d.Width == w && d.Height == h && d.Format == f) return true; taa::bury(r); r = nullptr; }
    if (!trans::dev) return false; D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = f; d.SampleDesc.Count = 1; d.Flags = fl;
    if (FAILED(trans::dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&r)))) { r = nullptr; logf("AFWOB: a private %ux%u image (format %d) failed", w, h, (int)f); return false; }
    st = D3D12_RESOURCE_STATE_COPY_DEST; return true; }
static void inject(u8 *ctx) {   // V2's first transparent body: eye A's opaque HDR back into the target (and, near mode 1, B's near result kept first)
    ID3D12GraphicsCommandList *gl = taa::listOf(ctx); u8 *rec = taa::resOf(trans::hdrRT); ID3D12Resource *h = trans::hdr; if (!gl || !rec || !h || !trans::pre || !trans::currentHdr()) return;
    const u32 fr = frameCtr();
    if (nearMode.load() == 1 && nearRun) {
        bool ok = privImg(nearC, nearCSt, trans::cw, trans::ch, trans::cf); u8 *zr = dep::zRec.load(); ID3D12Resource *zres = dep::zRes.load();
        if (ok && zr && zres) { const D3D12_RESOURCE_DESC zd = zres->GetDesc(); ok = (u32)zd.Width == trans::cw && zd.Height == trans::ch && privImg(nearZ, nearZSt, (u32)zd.Width, zd.Height, DXGI_FORMAT_R32_TYPELESS); zw = (u32)zd.Width; zh = zd.Height; } else ok = false;
        if (ok) { trans::recTrans(ctx, rec, D3D12_RESOURCE_STATE_COPY_SOURCE); trans::barrier(gl, nearC, nearCSt, D3D12_RESOURCE_STATE_COPY_DEST); gl->CopyResource(nearC, h); trans::barrier(gl, nearC, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE); nearCSt = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
            trans::recTrans(ctx, zr, D3D12_RESOURCE_STATE_COPY_SOURCE); trans::barrier(gl, nearZ, nearZSt, D3D12_RESOURCE_STATE_COPY_DEST);
            D3D12_TEXTURE_COPY_LOCATION dst{nearZ, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}, src{zres, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}; gl->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);   // subresource 0 = the depth plane (as dep::onVel)
            trans::barrier(gl, nearZ, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE); nearZSt = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE; nearFrame = fr; } }
    trans::recTrans(ctx, rec, D3D12_RESOURCE_STATE_COPY_DEST); trans::barrier(gl, trans::pre, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_SOURCE);
    gl->CopyResource(h, trans::pre); trans::barrier(gl, trans::pre, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE); trans::recTrans(ctx, rec, D3D12_RESOURCE_STATE_RENDER_TARGET);
    injFrame = fr; nInject++; }
static void post(u8 *ctx) {   // V2's first body >= 57: B's result kept, run 1's post-transparency HDR back into the target
    const u32 fr = frameCtr(); if (injFrame.load() != fr) return;
    ID3D12GraphicsCommandList *gl = taa::listOf(ctx); u8 *rec = taa::resOf(trans::hdrRT); ID3D12Resource *h = trans::hdr; if (!gl || !rec || !h || !trans::post || !trans::currentHdr()) return;
    if (!privImg(post2, post2St, trans::cw, trans::ch, trans::cf)) return; pw = trans::cw; ph = trans::ch; pf = trans::cf;
    trans::recTrans(ctx, rec, D3D12_RESOURCE_STATE_COPY_SOURCE); trans::barrier(gl, post2, post2St, D3D12_RESOURCE_STATE_COPY_DEST); gl->CopyResource(post2, h);
    trans::barrier(gl, post2, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE); post2St = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    trans::recTrans(ctx, rec, D3D12_RESOURCE_STATE_COPY_DEST); trans::barrier(gl, trans::post, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_SOURCE);
    gl->CopyResource(h, trans::post); trans::barrier(gl, trans::post, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE); trans::recTrans(ctx, rec, D3D12_RESOURCE_STATE_RENDER_TARGET);
    Pend p; p.frame = fr; p.eyeA = eyeA; p.eyeB = eyeB; p.poseB = poseB; memcpy(p.fovB, fovB, 16); p.w = pw; p.h = ph; p.flags = GV_LAYER_TRANS | (nearFrame.load() == fr ? GV_LAYER_NEAR : 0u); p.nearM = dep::nearM;
    gvWriteBegin(&pendSeq[fr & 7]); pend[fr & 7] = p; gvWriteEnd(&pendSeq[fr & 7]); postFrame = fr; nPost2++; }
// research (mode 2) and the experimental compaction (mode 1): renderer record = view + 0x13B0 [key & 0xFFFF] (stride 0x80), keys view + 0x13B8, range view + 0x13C4 + pass * 8
static int kindOf(u8 *recs, u64 key) {
    u8 *rec = recs + (size_t)(key & 0xFFFFu) * 0x80; if (!readable(rec, 0x18)) return 0; u8 *obj = *(u8 **)(rec + 8), *bnd = *(u8 **)(rec + 0x10); float box[6]; const float *bp = nullptr;
    if (bnd && !((u64)bnd & 3) && readable(bnd + 0x1E0, 0x1C)) { memcpy(box, bnd + 0x1E0, 12); memcpy(box + 3, bnd + 0x1F0, 12); bp = box; }
    const int k = afw::obNearKind(obj, bnd, bp, nset, nsN, camP, nearMeters * g_cfg.unitsPerM, 50.0f * g_cfg.unitsPerM);
    if ((k & 2) && obj && readable(obj, 8)) { const u64 vp = *(u64 *)obj; const u32 vt = vp >= (u64)g_base && vp < (u64)g_base + 0x4000000 ? (u32)(vp - (u64)g_base) : 0xFFFFFFFFu; for (auto &s : boxVt) { u32 e = s.load(); if (e == vt) break; if (!e) { if (s.compare_exchange_strong(e, vt) || e == vt) break; } } }
    return k; }
static void atBody(u8 *ctx, u8 *view, int idx, int pass) {
    if (pass < 0 || pass >= afw::kObPasses) return;
    if (nearMode.load() == 2 && pass >= afw::kObAlways && pass < afw::kObTransFrom && censusFrame.load(std::memory_order_relaxed) == frameCtr()) {   // once per 10 s: the census of the view that runs this tick's near candidates
        const int want = frameOn() ? 1 : 0; if (idx == want && cBodies[pass].fetch_add(1) == 0) { censusView = want;
            const int b = *(int *)(view + 0x13C4 + pass * 8), e = *(int *)(view + 0x13C8 + pass * 8); u64 *keys = readable(view + 0x13B8, 8) ? *(u64 **)(view + 0x13B8) : nullptr; u8 *recs = readable(view + 0x13B0, 8) ? *(u8 **)(view + 0x13B0) : nullptr;
            if (keys && recs && e > b && e - b < 200000 && readable(keys + b, (size_t)(e - b) * 8)) { u32 np = 0, nb = 0; for (int i = b; i < e && i - b < 20000; i++) { const int k = kindOf(recs, keys[i]); np += (k & 1) != 0; nb += (k & 2) != 0; } cKeys[pass] = (u32)(e - b); cPtr[pass] = np; cBox[pass] = nb; } } }
    if (idx != 1 || !frameOn()) return;
    if (nearMode.load() == 1 && pass < afw::kObTransFrom && ((nearRun >> pass) & 1ull)) {   // EXPERIMENTAL: this pass's keys in V2 cut to the near set before the body reads its range
        int &e = *(int *)(view + 0x13C8 + pass * 8); const int b = *(int *)(view + 0x13C4 + pass * 8); u64 *keys = readable(view + 0x13B8, 8) ? *(u64 **)(view + 0x13B8) : nullptr; u8 *recs = readable(view + 0x13B0, 8) ? *(u8 **)(view + 0x13B0) : nullptr;
        if (keys && recs && e > b && e - b < 200000 && readable(keys + b, (size_t)(e - b) * 8)) { const int k = afw::obCompact(keys + b, e - b, [&](u64 key) { return kindOf(recs, key) != 0; }); nCompact++; nCompactKept += (u64)k; e = b + k; }
        else e = b; }   // unreadable: nothing of it drawn for B
    const unsigned long th = GetCurrentThreadId(); if (pass == 56) t56v2 = th; if (th != t56v2.load()) return;
    if (maskMode.load() == 2) return;   // 0.22.108b A/B: no HDR copies
    switch (trans::pairStep(armV2, pass, afw::kObTransFrom, afw::kObTransTo + 1)) { case 1: inject(ctx); break; case 2: post(ctx); break; case 3: nDrop++; break; default: break; } }
// --- pub (the native Present's thread): the shared layer images and the compute pass on the mod's own copy list ---
static void releaseShared() { for (int i = 0; i < GV_LAYCOUNT; i++) { if (lay[i]) lay[i]->Release(); lay[i] = nullptr; if (layHd[i]) CloseHandle(layHd[i]); layHd[i] = nullptr; if (lzd[i]) lzd[i]->Release(); lzd[i] = nullptr; if (lzdHd[i]) CloseHandle(lzdHd[i]); lzdHd[i] = nullptr; } layOk = false; if (S) S->layerOn = 0; }
static void makeShared(ID3D12Device *dv, u32 w, u32 h, LONG gen) {
    releaseShared(); if (!S || !dv || !(on.load() || nearMode.load() == 1 || nh::want()) || !S->depthOn) return;   // 0.22.166 + the native hands' layer (nhero.h)
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = 1; d.SampleDesc.Count = 1;
    d.Flags = (D3D12_RESOURCE_FLAGS)(D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS | D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS); bool ok = true; wchar_t nm[96], sfx[24];
    for (int i = 0; i < GV_LAYCOUNT && ok; i++) for (int k = 0; k < 2 && ok; k++) { d.Format = k ? DXGI_FORMAT_R32_FLOAT : DXGI_FORMAT_R16G16B16A16_FLOAT; ID3D12Resource *&r = k ? lzd[i] : lay[i]; HANDLE &hd = k ? lzdHd[i] : layHd[i];
        HRESULT hr = dv->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_SHARED, &d, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&r));
        if (SUCCEEDED(hr)) { _snwprintf(sfx, 24, k ? L"_g%ld_lzd%d" : L"_g%ld_lay%d", (long)gen, i); sfx[23] = 0; gvName(nm, 96, GetCurrentProcessId(), sfx); hr = dv->CreateSharedHandle(r, nullptr, GENERIC_ALL, nm, &hd); }
        if (FAILED(hr)) { ok = false; logf("AFWOB: shared layer image failed 0x%08lx -> no layer", (unsigned long)hr); } }
    if (!ok) { releaseShared(); return; }
    layW = w; layH = h;
    for (auto &L : S->layer) { gvWriteBegin(&L.seq); L.fence = 0; L.gen = 0; gvWriteEnd(&L.seq); }
    InterlockedExchange(&S->layerOn,1);layOk=true;
    logf("AFWOB: shared layer images %ux%u x%d (RGBA16F + R32F), generation %ld", w, h, GV_LAYCOUNT, (long)gen); }
static bool csInit(ID3D12Device *dv) {
    if (csReady) return true; if (csTried) return false; csTried = true;
    HMODULE dc = LoadLibraryW(L"d3dcompiler_47.dll"); trans::FnCompile comp = dc ? (trans::FnCompile)(void *)GetProcAddress(dc, "D3DCompile") : nullptr;
    HMODULE d12 = GetModuleHandleW(L"d3d12.dll"); trans::FnSerialize ser = d12 ? (trans::FnSerialize)(void *)GetProcAddress(d12, "D3D12SerializeRootSignature") : nullptr;
    if (!comp || !ser) { logf("AFWOB: d3dcompiler_47 / D3D12SerializeRootSignature not found -> no layer"); return false; }
    ID3DBlob *bl = nullptr, *err = nullptr;
    if (FAILED(comp(kCs, sizeof kCs - 1, "afwob", nullptr, nullptr, "main", "cs_5_0", 0, 0, &bl, &err))) { logf("AFWOB: shader compile failed (%s) -> no layer", err ? (const char *)err->GetBufferPointer() : "?"); if (err) err->Release(); return false; }
    if (err) err->Release();
    D3D12_DESCRIPTOR_RANGE rg[2]{}; rg[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; rg[0].NumDescriptors = 5; rg[0].OffsetInDescriptorsFromTableStart = 0; rg[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV; rg[1].NumDescriptors = 2; rg[1].OffsetInDescriptorsFromTableStart = 5;
    D3D12_ROOT_PARAMETER rp[2]{}; rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; rp[0].Constants.Num32BitValues = 8; rp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; rp[1].DescriptorTable.NumDescriptorRanges = 2; rp[1].DescriptorTable.pDescriptorRanges = rg; rp[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_ROOT_SIGNATURE_DESC rd{}; rd.NumParameters = 2; rd.pParameters = rp; ID3DBlob *sig = nullptr, *e2 = nullptr;
    if (FAILED(ser(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &e2)) || FAILED(dv->CreateRootSignature(0, sig->GetBufferPointer(), sig->GetBufferSize(), IID_PPV_ARGS(&rs)))) {
        logf("AFWOB: root signature failed (%s) -> no layer", e2 ? (const char *)e2->GetBufferPointer() : "?"); if (sig) sig->Release(); if (e2) e2->Release(); bl->Release(); rs = nullptr; return false; }
    sig->Release(); D3D12_COMPUTE_PIPELINE_STATE_DESC cd{}; cd.pRootSignature = rs; cd.CS = {bl->GetBufferPointer(), bl->GetBufferSize()}; const HRESULT hr = dv->CreateComputePipelineState(&cd, IID_PPV_ARGS(&pso)); bl->Release();
    if (FAILED(hr)) { logf("AFWOB: pipeline failed 0x%08lx -> no layer", (unsigned long)hr); pso = nullptr; return false; }
    D3D12_DESCRIPTOR_HEAP_DESC hd{}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV; hd.NumDescriptors = 3 * 7; hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;   // one set per copy allocator (pub's k: free once its fence passed)
    if (FAILED(dv->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap)))) { logf("AFWOB: descriptor heap failed -> no layer"); heap = nullptr; return false; }
    step = dv->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV); csReady = true; logf("AFWOB: the layer pass is ready"); return true; }
// pub::copyFrame, after the eye A image's copies, before its list closes: the layer of this frame into the next shared layer image; -1 = none (counted)
static Pend recPend;
static int record(ID3D12Device *dv, ID3D12GraphicsCommandList *gl, int k, u32 frame, int eyeNow, bool valid) {
    if (!on.load() || k < 0 || k > 2) return -1; Pend p; const bool got = gvRead(&pendSeq[frame & 7], [&] { p = pend[frame & 7]; });
    if (!got || p.frame != frame) return -1;   // nothing rendered for this frame (the reasons were counted at the tick)
    if (!valid || p.eyeA != eyeNow || !layOk || p.w > layW || p.h > layH || !post2 || pw != p.w || ph != p.h || !trans::pre || trans::cw != p.w || trans::ch != p.h) { skip(W_PUB); return -1; }
    const bool nearOk = (p.flags & GV_LAYER_NEAR) && nearC && nearZ && dep::scratch && zw == p.w && zh == p.h && dep::sw == p.w && dep::sh == p.h; if (!nearOk) p.flags &= ~GV_LAYER_NEAR;
    if (!csInit(dv)) { skip(W_PUB); return -1; }
    GvWriteLease layerWrite(S);const int li=layerWrite.reserve(nextLay,GV_TEXCOUNT,GV_LAYCOUNT);
    if(li<0) return -1;
    gvWriteBegin(&S->layer[li].seq);S->layer[li].fence=0;gvWriteEnd(&S->layer[li].seq); const D3D12_CPU_DESCRIPTOR_HANDLE base = heap->GetCPUDescriptorHandleForHeapStart(); auto at = [&](u32 i) { D3D12_CPU_DESCRIPTOR_HANDLE h = base; h.ptr += (SIZE_T)(k * 7 + i) * step; return h; };
    D3D12_SHADER_RESOURCE_VIEW_DESC sv{}; sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; sv.Texture2D.MipLevels = 1; sv.Format = trans::srvOf(pf);
    dv->CreateShaderResourceView(trans::pre, &sv, at(0)); dv->CreateShaderResourceView(post2, &sv, at(1)); dv->CreateShaderResourceView(nearOk ? nearC : nullptr, &sv, at(2));
    sv.Format = DXGI_FORMAT_R32_FLOAT; dv->CreateShaderResourceView(nearOk ? nearZ : nullptr, &sv, at(3)); dv->CreateShaderResourceView(nearOk ? dep::scratch : nullptr, &sv, at(4));
    D3D12_UNORDERED_ACCESS_VIEW_DESC uv{}; uv.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D; uv.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; dv->CreateUnorderedAccessView(lay[li], nullptr, &uv, at(5)); uv.Format = DXGI_FORMAT_R32_FLOAT; dv->CreateUnorderedAccessView(lzd[li], nullptr, &uv, at(6));
    trans::barrier(gl, lay[li], D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_UNORDERED_ACCESS); trans::barrier(gl, lzd[li], D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    ID3D12DescriptorHeap *hs[1] = {heap}; gl->SetDescriptorHeaps(1, hs); gl->SetComputeRootSignature(rs); gl->SetPipelineState(pso);
    const u32 kk[4] = {p.w, p.h, 1u | (nearOk ? 2u : 0u), 0u}; const float kf[4] = {1e-4f, 0.0f, 0.0f, 0.0f}; gl->SetComputeRoot32BitConstants(0, 4, kk, 0); gl->SetComputeRoot32BitConstants(0, 4, kf, 4);
    D3D12_GPU_DESCRIPTOR_HANDLE gb = heap->GetGPUDescriptorHandleForHeapStart(); gb.ptr += (UINT64)(k * 7) * step; gl->SetComputeRootDescriptorTable(1, gb);
    gl->Dispatch((p.w + 7) / 8, (p.h + 7) / 8, 1);
    D3D12_RESOURCE_BARRIER u{}; u.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV; u.UAV.pResource = nullptr; gl->ResourceBarrier(1, &u);
    trans::barrier(gl, lay[li], D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COMMON); trans::barrier(gl, lzd[li], D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COMMON);
    recPend = p; return li; }
// ... after the list's fence signal v: the slot (the host matches it to eye A's GvSlot by the fence)
static void commit(int li, u64 v, u32 tagA) {
    if (li < 0 || li >= GV_LAYCOUNT || !S) return; const Pend &p = recPend; GvLayer &L = S->layer[li];
    gvWriteBegin(&L.seq); L.tex = (u32)li; L.fence = v; L.gen = (u32)S->texGen; L.frameA = tagA; L.eyeA = (u32)p.eyeA; L.eyeB = (u32)p.eyeB; L.poseB = p.poseB; memcpy(L.fovB, p.fovB, 16); L.w = p.w; L.h = p.h; L.flags = p.flags; L.nearM = p.nearM; gvWriteEnd(&L.seq); nPub++; }
// r1::onFault: a fault while eye B's camera is on (the game thread or any job of the second run)
static bool faultWindow() { return held || frameOn(); }
static void noteFault() {
    nFault++; if (disabled.exchange(1)) return; logf("AFWOB: FAULT during the second run - Plan B / the near pass OFF (afw_other_trans_faulted 1 written to gotvr.ini)"); logflush();
    wchar_t ini[MAX_PATH]; swprintf(ini, MAX_PATH, L"%ls\\gotvr.ini", g_dir); WritePrivateProfileStringW(L"gotvr", L"afw_other_trans_faulted", L"1", ini); }
// the AFWOB/10s line (the stats thread)
static void log10s() {
    static u64 tl = 0; const u64 tn = GetTickCount64(); if (tn - tl < 10000) return; tl = tn;
    if (on.load() || nearMode.load() == 1) { char b[900]; int n = 0; for (int i = 0; i < W_N; i++) { const u64 c = nSkip[i].exchange(0); if (c) n += snprintf(b + n, sizeof b - (size_t)n, "%s%s %llu", n ? ", " : "", kWhy[i], (unsigned long long)c); } b[n] = 0;
        const u64 r = nRun.exchange(0), ur = usRun.exchange(0), ud = usDrain.exchange(0), ar = nArmed.exchange(0);
        logf("   AFWOB/10s: the other eye's transparents %s - second runs %llu of %llu armed (%llu cut to passes 0 .. 13 late), eye A HDR put back %llu / B's kept %llu / dropped %llu, layers published %llu | game thread: drain %.2f ms, drain + second RV_Post %.2f ms per run (max %.2f) | camera: eye B again %llu, back to A %llu (derived fields put back %llu, other fields differing %llu%s) | DLSS in run 2 %llu (must be 0), velocity hook in V2 %llu | faults %llu%s | skipped: %s",
             disabled.load() ? "OFF (fault / drain)" : "on", (unsigned long long)r, (unsigned long long)ar, (unsigned long long)nLate.exchange(0), (unsigned long long)nInject.exchange(0), (unsigned long long)nPost2.exchange(0), (unsigned long long)nDrop.exchange(0), (unsigned long long)nPub.exchange(0),
             ar ? ud / 1000.0 / (double)ar : 0.0, r ? ur / 1000.0 / (double)r : 0.0, usMax.exchange(0) / 1000.0, (unsigned long long)nReapply.exchange(0), (unsigned long long)nRestore.exchange(0), (unsigned long long)nRestoreFix.exchange(0), (unsigned long long)nRestoreDiff.exchange(0), "", (unsigned long long)slCalls[1].exchange(0), (unsigned long long)nVelV2.exchange(0), (unsigned long long)nFault.load(), nearMode.load() == 1 ? " | near (EXPERIMENTAL)" : "", n ? b : "none");
        if (lastDiffOff[0].load()) { logf("   AFWOB/10s: camera fields still different after going back to eye A (first offsets): +0x%X +0x%X +0x%X +0x%X - not reverted (engine state?)", lastDiffOff[0].load(), lastDiffOff[1].load(), lastDiffOff[2].load(), lastDiffOff[3].load()); for (auto &o : lastDiffOff) o = 0; }
        if (nearMode.load() == 1) logf("   AFWOB/10s: near (EXPERIMENTAL): passes 0x%llx cut to the near set %llu times, keys kept %llu", (unsigned long long)nearRun, (unsigned long long)nCompact.exchange(0), (unsigned long long)nCompactKept.exchange(0)); }
    if (nearMode.load() == 2) { char b[1400]; int n = 0; for (int p = afw::kObAlways; p < afw::kObTransFrom; p++) { lKeys[p] = cKeys[p].exchange(0); lPtr[p] = cPtr[p].exchange(0); lBox[p] = cBox[p].exchange(0); cBodies[p] = 0;
            if (lKeys[p]) n += snprintf(b + n, sizeof b - (size_t)n, " %d:%u/%u/%u", p, lKeys[p], lPtr[p], lBox[p]); } b[n] = 0; lView = censusView.load(); lSet = nsN;
        logf("   AFWNEAR/10s (research, afw_near_pass 2): %s view, near set %d entities (Jin, his children, held models), camera box radius %.2f m | pass:keys/pointer matches/box within radius:%s | box-near draw objects' vtables %x %x %x %x",
             lView == 1 ? "the second (V2)" : "the main", lSet, nearMeters, n ? b : " none sampled", boxVt[0].load(), boxVt[1].load(), boxVt[2].load(), boxVt[3].load()); } }
} // namespace ob

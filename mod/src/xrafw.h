// GoTVRHost 0.18.1: AFW - alternate frame warping (gotvr.ini vr_afw; owner: "implement an AFW rendering mode too").
// The game renders ONE eye per frame, every tick simulated; the host shows that image in its own eye and builds the OTHER eye from it.
//
// 0.18.0 (u0255, research docs/research/afw-artifacts-u0255.md): per pixel as PureDark's AFW does - every depth pixel of the source is
// reprojected into the destination eye and written into a depth map with an atomic max (reversed-Z: the nearest surface wins), then a resolve
// reconstructs each output pixel from that depth and samples the source colour. No cells, no ratio test, no staircase.
// 0.18.1 (owner, u0256: "a good amount of stuttering and the vast majority of the frame rate boost from before is totally gone ... so much
// wobbling of objects in my view", plus dark holes in the hands): the game fell from 118 to about 95 ticks/s and the host missed frames (47 of
// 71 in one window) - the warp's GPU work, on the same GPU at high priority, every host frame: TWO full splats with a 2 x 2 footprint (about 23
// million atomics) and the resolve. And 0.18.0 showed this eye's OWN last image wherever the two images agreed (95 % of the picture), so
// everything that moves on its own (cloth, leaves, water, hands) was shown at the eye's own half rate - t, t, t+2, t+2 - next to the other eye's
// t+1: the wobble. Now:
//   - ONE splat (the other eye's newest image, A), 1 x 1 footprint as PureDark's (round to the pixel), cracks closed in the resolve;
//   - A is the picture: every frame both eyes carry the newest tick's content;
//   - this eye's own last image (B) only fills what A cannot see (disocclusions: beside the hands, the screen edge), sampled BACKWARD
//     (Meta's stereo shading reprojection): the hole's background depth reprojected into B, accepted only when B's own depth there agrees -
//     a hand that moved since B shows nothing stale; otherwise the background beside the hole is stretched;
//   - the result is kept per eye and only copied again while neither source changed (no second warp of the same images);
//   - its GPU time is measured (timestamps) and logged.
// 0.18.2 (docs/AFW_PERF_AND_WOBBLE_HANDOFF.md 3.2): the depth layer in AFW too - the warp writes the destination's depth beside its colour
// (the output size, reversed-Z as the game's) and the native eye's render-size depth is scaled up to the output size, so the runtime's
// reprojection of each eye is positional, not rotation-only. Before, the depth layer needed the depth at the picture's size, which DLSS never gives.
//   afw_debug: bit 0 = tint by source (red = the other eye's newest, green = this eye's own last image, blue = stretched background),
//   bit 1 = 0.18.0's choice (this eye's own image wherever the depths agree) for comparison. Ctrl+Alt+D cycles 0..3 (0.22.56; X moves the reins).
// Depth: the game's depth, reversed-Z with an infinite far plane (1 at the near plane, 0 at infinity), the render's own size in the
// top-left of the depth image (depthW x depthH). Poses / fov: OpenXR tracking space, metres, -Z forward; fov = tangent angles (left / down < 0).
#pragma once
#include "afwmath.h"
#include "afw_cache_inputs.h"
#include "afw_visibility.h"
#include "afw_repeat.h"
#include "afw_seed_row.h"
#include "afw_layer_view.h"
#include "afw_shader_variant.h"
#include "afw_grip_slide.h"
namespace afw {
static bool tried = false, ready = false; static DXGI_FORMAT psoFmt = DXGI_FORMAT_UNKNOWN;
static ID3D12PipelineState *psoTClr = nullptr, *psoTSplat = nullptr, *psoTIdx = nullptr, *psoHSplat = nullptr; static u64 nHeroWarps = 0, nHeroNoPso = 0, nGripWarps = 0;   /* 0.18.61 nGripWarps: resolve 3 warps with rule 2's rigid move */   /* 0.18.43 nh: the hero layer's splat */ static ID3D12Resource *mtT = nullptr, *miT = nullptr, *tfT = nullptr; static int &g_tOn = g_afwTemporalH; static float &g_tNearM = g_afwTNearH, &g_tIgnPx = g_afwTIgnH; static u64 nTemporal = 0, nNoMv = 0, nTClr = 0; static u32 tGen = 0;   // 0.18.32 W2 (afw_temporal, afw_mv_object_range_m, afw_mv_ignore_px)
static ID3D12PipelineState *psoR3Guard = nullptr;
static ID3D12PipelineState *psoUpright=nullptr,*psoFree=nullptr;
static ID3D12PipelineState *psoUprightStill=nullptr;
static ID3D12PipelineState *psoUprightDrawn=nullptr,*psoUprightStillDrawn=nullptr;
static ID3D12PipelineState *psoDownBlade=nullptr,*psoDownMove=nullptr;
static ID3D12PipelineState *psoDownEmpty=nullptr,*psoDownEmptyStill=nullptr;
static ID3D12PipelineState *psoNoBlade=nullptr;
static ID3D12PipelineState *psoUprightEmpty=nullptr,*psoUprightEmptyStill=nullptr;
static u64 guardDraws=0, guardColumns=0, fullColumns=0, maskDraws=0, maskPixels=0, framePixels=0;
static ID3D12RootSignature *rs = nullptr; static ID3D12PipelineState *psoR2 = nullptr; static ID3D12PipelineState *psoR3 = nullptr, *psoS3 = nullptr, *psoR3Default = nullptr, *psoR3Common = nullptr;   /* 0.18.53 resolve 3 */   /* 0.18.49 resolve 2 (afw_resolve 2) */ static ID3D12PipelineState *psoR = nullptr, *psoClr = nullptr, *psoSplat = nullptr, *psoDup = nullptr, *psoEm = nullptr, *psoId = nullptr;   /* 0.18.12 psoEm: the edge-mask prepass */ static u64 nDepthOut = 0; static u64 outNFence = 0; static int outNTex = -1; static float outNUV[2]{}; static u32 outNBarRows = 0;
static ID3D12DescriptorHeap *srv = nullptr, *rtvH = nullptr; static u32 srvStep = 0, rtvStep = 0; static LONG srvGen = -1;
static constexpr int kWarpKinds=3;
static ID3D12Resource *compT[2] = {};   /* 0.18.27 afwl: the warped eye with the other eye's layer over it */ static ID3D12Resource *emT = nullptr; static ID3D12Resource *mapT = nullptr, *cnt = nullptr, *rb[3] = {}, *cbuf = nullptr, *outT[2] = {}, *outD[2] = {}, *outN = nullptr; static u32 mapW = 0, mapH = 0, outW = 0, outH = 0; static u32 *rbPtr[3] = {}; static bool rbUsed[3][kWarpKinds] = {}; static uint8_t *cbPtr = nullptr;
static const u32 kTs = 8;   // 0.18.54 R3-1: + resolve 3's seed draws in their own bucket (zero width when they do not run); 0.18.14 per warp: start, after the clear, the edge mask, the splat, (0.18.34) the temporal source, the resolve, end (the late warp's identity check and the copies)
static u64 phT[3][7] = {}, phN[3] = {}; static int phBucket[3][kWarpKinds] = {};   // per phase, summed: [0] the other eye's warp, [1] the late warp (self), [2] 0.18.16 the late warp of an image that just arrived (the other eye's warp ran in the same frame)
static u64 lateFence[2] = {};
static ID3D12QueryHeap *tbq = nullptr; static ID3D12Resource *tbRb = nullptr; static u64 *tbP = nullptr; static bool tBenchReq = false, tbUsed = false;   // 0.18.35 research afw_temporal_bench
static ID3D12QueryHeap *r3bq = nullptr; static ID3D12Resource *r3bRb = nullptr; static u64 *r3bP = nullptr; static bool r3BenchReq = false, r3bUsed = false, r3bHalf = false;   // 0.18.65 research afw_r3_bench (audit 0121 note 9b): seed A, seed B, the compose 16 x each
static ID3D12Resource *buffer(D3D12_HEAP_TYPE, u64, D3D12_RESOURCE_STATES, D3D12_RESOURCE_FLAGS);
static bool tBenchReady();
static bool tBenchResult(double &clrMs, double &tMs);
static bool r3BenchReady(); static bool r3BenchResult(double &sa, double &sb, double &cm);
// One command list can include synthesis AND self reprojection, or both
// self eyes. They need distinct query and readback offsets. The command
// allocator fence retires a whole slot. Counts at bytes [64,128) belong
// to synthesis, so the second self eye starts at byte 128.
// The last three heap indices are reserved for a bounded AFW stall
// diagnostic. Each ring slot has room after all three warp ranges.
static constexpr u32 kListStamp=kWarpKinds*kTs;
static_assert((kListStamp+1)*sizeof(u64)<=256,"warp and list timestamp readback");
static constexpr UINT64 countOffset(int w){return w==2?128u:UINT64(w)*32u;}
static ID3D12QueryHeap *qh = nullptr; static ID3D12Resource *tsRb[3] = {}; static u64 *tsPtr[3] = {}; static bool tsUsed[3][kWarpKinds] = {}; static u64 tsFreq = 0;
static TicketStats tk; static inline void noteTicket(uint32_t ticket, uint32_t nowFrame) { ticketNote(tk, ticket, nowFrame); }   // 0.18.4
static u64 nResolve2 = 0, nOtherReused = 0, nR3Lean = 0, nEmSkip = 0;   /* 0.18.49 */ static u64 nLateNative = 0; static u64 nNative = 0, nRepeat = 0, nWarps = 0, nReused = 0, nSkips = 0, nOwnSrc = 0, pxCnt[5] = {}, gpuTicks = 0, gpuN = 0, gpuMaxT = 0, idN = 0, idOk = 0, nSpeck = 0, nEmReuse = 0; static u64 nOtherWarps = 0;   /* 0.18.56 the other eye's warps only (nWarps counts the late warps too) */   /* 0.18.12 the late warp's identity check: sampled / within 1/255 */
// 0.18.14 (sim 0.22.76: the edge mask 0.37-0.45 ms of a 1.4 ms warp): the late warp and the other eye's warp of one frame both start from the same newest
// image A, and the mask depends only on A and the attach / katana / moving switches - it is built once and the second warp reuses it. The fringe
// ratio goes in as |prm2.z| (the late warp passes it negated: its resolve keeps skipping the fringe and edge rules, as before)
// 0.18.20 (owner, headset 0.22.98-0.22.99: the picture jumping between views with the late warp on, gone with Ctrl+Alt+B): the other eye's warp and
// the late warp of one frame both wrote their constants to the SAME 512-byte block of this ring slot (slot * 1024). The CPU writes them while
// recording, the GPU reads them when the list runs - so the late warp's constants (the native eye's own pose, the union frustum, its "self" rules)
// were what the other eye's warp ran with too: that eye showed the native eye's viewpoint squeezed into its own frustum, every other frame per eye
// (0.18.8's "no depth, the FOV all weird, glitching" - misread as a space mismatch in 0.18.9). The simulator's two eyes share one frustum, so its
// proofs passed. Now each slot has three blocks: the other eye's warp, the native depth, the late warp
struct EmKey { int tex = -1; u64 fence = 0; float k[4] = {}; }; static EmKey emLast;
static repeat::Stats repeatStats;
static int repeatTiming[3]{}; // Same lifetime as tsUsed[slot][0].
static void repeatReport(){
    using namespace repeat;
    auto& s=repeatStats;
    if(s.repeated || s.fresh) {
        const unsigned *r=s.why;
        logf("AFW/10s: repeated A %u / fresh %u, hits %u, first cache miss key %u A %u B %u mode %u agree %u dst %u camera A/B %u/%u output %u layer %u grips %u material %u policy %u invalid %u nasal %u mesh %u both %u",
             s.repeated,s.fresh,r[hit],r[noKey],r[srcA],r[srcB],r[mode],r[agree],r[dst],r[cameraA],r[cameraB],
             r[output],r[hero],r[repeat::grips],r[material],r[policy],r[invalid],r[nasalOnly],r[meshOnly],r[both]);
        const auto &f=s.time[0],&a=s.time[1],&p=s.time[2];
        logf("AFW/10s: repeat upgrades %u, shared seed hits %u, %u rectangles, %.3f %% drawn. GPU ms fresh %u %.3f, repeat full %u %.3f, upgrade %u %.3f (seed %.3f resolve %.3f)",
             s.patched,s.seedHits,s.rects,s.frame?100.*s.pixels/s.frame:0.,
             f.n,f.ms(f.ticks,tsFreq),a.n,a.ms(a.ticks,tsFreq),p.n,p.ms(p.ticks,tsFreq),p.ms(p.seeds,tsFreq),p.ms(p.resolve,tsFreq));
    }
    s={};
}
struct Key { u64 seedSerial=0; int resolved=0; afw_cache::Inputs inputs; u64 fa = 0, fb = 0; GvPose dst{}, displayDst{}; int mode = -1; float agree = 0; bool ok = false; int guarded = 0; visibility::Bands bands{}; }; static Key lastKey[2];
static const char kSrc[] =
    "cbuffer K : register(b0) { float4 aP, aR0, aR1, aR2, aT, bP, bR0, bR1, bR2, bT, dP, dR0, dR1, dR2, dT, sz, sz2, prm, prm2, prm3, prm4, prm5, tprm, tprm2, tprm3, hP, hR0, hR1, hR2, hT, hprm, hprm2; float4 skin[19];\n#if defined(AFW_R3_NO_QUIET) && !defined(AFW_R3_UNGRIPPED) && !defined(AFW_R3_STILL) && !defined(AFW_R3_NO_BLADE)\nfloat4 gripMotion,gripAxis,gripBounds,gripHeld[3],gripFresh[3];\n#endif\n};\n"   // 0.18.43 nh (game nhero.h, afw_native_hands): hP..hT = eye B's game camera of the hero layer (putCam), hprm = (layer present, A's hero bit valid, B's hero bit valid, -), hprm2 = (its width, height, colour depth tolerance, search radius)
   // 0.18.32 tprm (W2 temporal source, after the 88 constants): x = forward factor (ticks / span), y = near m, z = ignore px, w = on

    "cbuffer W : register(b1) { uint which; };\n"
    "Texture2D<float4> CA : register(t0); Texture2D<float> DS : register(t1); Texture2D<float4> CB : register(t2);\n"
    "Texture2D<uint> MA : register(t3); Texture2D<float> DA : register(t4); SamplerState S0 : register(s0);\n"
    "Texture2D<uint> ET : register(t5); RWTexture2D<uint> E : register(u1);\n"   // 0.18.12 the edge mask (afwmath edgeMask): written by emask, read by the resolve
    "RWTexture2D<uint> M : register(u0); RWBuffer<uint> CNT : register(u2);\n"    "Texture2D<float2> VB : register(t6); Texture2D<uint> MT : register(t7); Texture2D<uint> MI : register(t8); RWTexture2D<uint> MTW : register(u3); RWTexture2D<uint> MIW : register(u4);\n"   // 0.18.32 W2

    "float3 rotR(float4 r0, float4 r1, float4 r2, float3 v) { return float3(dot(r0.xyz, v), dot(r1.xyz, v), dot(r2.xyz, v)); }\n"   // R v (eye -> world)
    "float3 rotT(float4 r0, float4 r1, float4 r2, float3 v) { return r0.xyz * v.x + r1.xyz * v.y + r2.xyz * v.z; }\n"             // R^T v (world -> eye)
    "float3 ray(float4 T, float2 uv) { return float3(T.x + uv.x * (T.y - T.x), T.z - uv.y * (T.z - T.w), -1.0); }\n"
    "float2 proj(float4 T, float3 q) { float z = -q.z; float2 t = q.xy / z; return float2((t.x - T.x) / (T.y - T.x), (T.z - t.y) / (T.z - T.w)); }\n"
    "[numthreads(8, 8, 1)] void clr(uint3 id : SV_DispatchThreadID) {\n"
    "  if (id.x < (uint)sz.z && id.y < (uint)sz.w) M[id.xy] = 0u;\n"
    "  if (id.x < 24u && id.y == 0u) CNT[id.x] = 0u; }\n"   // 0.18.53 8-15: resolve 3's classes; 0.18.56 16-18: why a held WORLD candidate missed rule 3 (audit 2119 note 8)
    "float cover(float d) { return (float)(asuint(d) & 15u) / 15.0; }\n"
    // 0.18.43 nh: bit 5 of a depth texel = Jin / what he holds, seen by that eye (GV_SLOT_HEROBIT); with eye B's native hero layer present none of those texels is warped - B's own render of them is
    "bool hbit(float d) { return (asuint(d) & 32u) != 0u; } bool heroA() { return hprm.x > 0.5 && hprm.y > 0.5; } bool heroB() { return hprm.x > 0.5 && hprm.z > 0.5; }\n"   // 0.18.11 afwmath coverOf: pass 56's cover in the depth's low bits
    // 0.18.12 (docs/AFW_REVIEW_0_22_72.md 5: the warp grew from 0.2 to 1.1 ms - ~45 loads per output pixel): A's per-texel tests once per warp at the
    // render size, a 16 x 16 tile of A's depth (+2 border) in group memory - bit 0 fringe (a 5 x 5 neighbour prm2.z times nearer; bits 4-9 its
    // offset + 2), bit 1 depth edge (the 3 x 3 range over prm2.z), bit 2 cover > 0.02, bits 10-13 the cover (afwmath edgeMask). The resolve loads it once
    "groupshared float tl[20][20];\n"
    "int2 adir(int j) { return j == 0 ? int2(1, 0) : j == 1 ? int2(1, 1) : j == 2 ? int2(0, 1) : j == 3 ? int2(-1, 1) : j == 4 ? int2(-1, 0) : j == 5 ? int2(-1, -1) : j == 6 ? int2(0, -1) : int2(1, -1); }\n"
    "[numthreads(16, 16, 1)] void emask(uint3 id : SV_DispatchThreadID, uint3 gt : SV_GroupThreadID, uint3 gid : SV_GroupID) {\n"
    "  int2 mx2 = int2(sz2.xy) - 1; int2 bs = int2(gid.xy) * 16 - 2;\n"
    "  for (uint i = gt.y * 16u + gt.x; i < 400u; i += 256u) { int2 t = int2(i % 20u, i / 20u); tl[t.y][t.x] = DA.Load(int3(clamp(bs + t, int2(0, 0), mx2), 0)); }\n"
    "  GroupMemoryBarrierWithGroupSync();\n"
    "  if (id.x >= (uint)sz2.x || id.y >= (uint)sz2.y) return;\n"
    "  int2 c = int2(gt.xy) + 2; float dc = tl[c.y][c.x]; uint e = 0u;\n"
    "  float rj = abs(prm2.z); if (rj > 1.0) { float dm = dc; int2 bo = int2(0, 0);\n"
    "    [unroll] for (int oy = -2; oy <= 2; oy++) [unroll] for (int ox = -2; ox <= 2; ox++) { float dn = tl[c.y + oy][c.x + ox]; if (dn > dm) { dm = dn; bo = int2(ox, oy); } }\n"
    "    if (dm > dc * rj) e |= 1u | ((uint)(bo.x + 2) << 4) | ((uint)(bo.y + 2) << 7);\n"
    "    float lo = 1e30, hi = 0.0; [unroll] for (int ey = -1; ey <= 1; ey++) [unroll] for (int ex = -1; ex <= 1; ex++) { float dn = tl[c.y + ey][c.x + ex]; lo = min(lo, dn); hi = max(hi, dn); }\n"
    "    if (hi > max(lo, 1e-7) * rj) e |= 2u; }\n"
    "  uint cv = asuint(dc) & 15u; if (cv != 0u) e |= 4u | (cv << 10);\n"
    // 0.18.13 (docs/AFW_MASTER_PLAN.md Phase 3.1): bit 15 = this texel moves on its own (the game's mvfix wrote bit 4 of the depth: GV_SLOT_MOVEBIT -> prm3.z)
    "  if (prm3.z > 0.5 && (asuint(dc) & 16u) != 0u) e |= 1u << 15;\n"
    // 0.18.12 B-lite (afwmath attachBits): a transparent texel riding a near thing (the burning blade) - the nearest depth on 6 rings x 8 directions,
    // twice as near, at 1.5 m or more or (the katana in your hand, prm3.y) within 2 m: bit 14 + ring * 8 + direction in bits 16-21
    "  if (prm3.x > 0.5 && cv >= 5u && dc > 0.0) { float bst = 0.0; uint bi = 0u;\n"
    "    [loop] for (int r = 0; r < 6; r++) [unroll] for (int j = 0; j < 8; j++) { int rad = 2 + 4 * r; float dn = DA.Load(int3(clamp(int2(id.xy) + adir(j) * rad, int2(0, 0), mx2), 0)); if (dn > bst) { bst = dn; bi = (uint)(r * 8 + j); } }\n"
    "    if (bst >= 2.0 * dc) { float zn = aP.w / bst; if (zn >= 1.5 || (prm3.y > 0.5 && zn <= 2.0)) e |= (1u << 14) | (bi << 16); } }\n"
    "  E[id.xy] = e; }\n"
    // 0.18.22 one texel of A onto the destination: its pixel position (destination pixels) and the map value; false = behind the destination's camera
    "bool spl(int2 t, float d, out float2 px, out uint v) { float3 w = rotR(aR0, aR1, aR2, ray(aT, (float2(t) + 0.5) / sz2.xy)); bool inf = !(d > 1e-7);\n"
    "  float3 q = inf ? rotT(dR0, dR1, dR2, w) : rotT(dR0, dR1, dR2, aP.xyz + w * (aP.w / d) - dP.xyz); px = float2(0, 0); v = 0u; if (!(-q.z > 1e-4)) return false;\n"
    "  px = proj(dT, q) * sz.zw; v = max(asuint(inf ? 0.0 : dP.w / -q.z), 1u); return true; }\n"
    "[numthreads(8, 8, 1)] void splat(uint3 id : SV_DispatchThreadID) {\n"   // A's depth -> the destination map, nearest wins
    "  if (id.x >= (uint)sz2.x || id.y >= (uint)sz2.y) return;\n"
    "  if (dR0.w>0 && dR0.w*2.0<sz2.y && min(id.y,(uint)sz2.y-1u-id.y)<dR0.w) return;\n"
    "  float d = DS.Load(int3(id.xy, 0)); float d0 = d; if (heroA() && hbit(d0)) return;\n"   // 0.18.43 nh: A's hero texels never warped (B's own render of them comes from the layer)

    // 0.18.7 the silhouette fringe moves with the near thing (afwmath edgeDepth; afw_edge_dilate): the nearest of the 3 x 3 when it is prm2.y times nearer
    "  if (prm2.y > 1.0) { float m = d; int2 mx2 = int2(sz2.xy) - 1; [unroll] for (int oy = -1; oy <= 1; oy++) [unroll] for (int ox = -1; ox <= 1; ox++) { float dn = DS.Load(int3(clamp(int2(id.xy) + int2(ox, oy), int2(0, 0), mx2), 0)); if (!(heroA() && hbit(dn))) m = max(m, dn); }\n"
    "    if (m > d * prm2.y) d = m; }\n"
    "  if (prm3.x > 0.5) { uint em = E[id.xy]; if ((em & (1u << 14)) != 0u) { uint bi = (em >> 16) & 63u; d = DS.Load(int3(clamp(int2(id.xy) + adir((int)(bi & 7u)) * (2 + 4 * (int)(bi >> 3)), int2(0, 0), int2(sz2.xy) - 1), 0)); } }\n"   // 0.18.12 an attached texel lands with the thing it rides
    "  if (hprm.w > 0.0 && d > 1e-7 && aP.w / d < hprm.w) return;\n"   // 0.18.45 afw_hands_own_m: the other eye's hands / held things never warped (afwref splat)
    "  float2 px; uint v; if (!spl(int2(id.xy), d, px, v)) return; int2 p = (int2)floor(px);\n"
    // 0.18.26 (docs/AFW_VIDEOS_20261102_1318.md 2: specks replaced 14 k per warp - the stipple): bit 0 of the map value marks a texel placed from a silhouette
    // (the edge mask's depth-edge / fringe bits, or moved by the edge dilation) - the speck rule leaves those alone; 1u stays "covered at infinity"
    "  if (v != 1u) { bool sil = d != d0 || (prm3.w < 8.5 && (E[id.xy] & 3u) != 0u); v = sil ? (v | 1u) : max(v & ~1u, 2u); if (hprm.x > 0.5) v = max(v & ~3u, 4u) | (v & 1u); }\n"   // 0.18.43 nh: bit 1 of the map value is the hero layer's mark

    "  if (p.x >= 0 && p.y >= 0 && p.x < (int)sz.z && p.y < (int)sz.w) InterlockedMax(M[p], v);\n"   // 1 = covered at infinity
    // 0.18.22 (afwmath fillBox; owner: the hands "weirdly transparent with all these black lines"): the pixels of this texel's quad - it and its right / lower /
    // diagonal neighbours of the same surface (depths within prm4.y) - as a mesh would cover them, at most prm4.x pixels a side; a silhouette never (not the same surface)
    "  if (prm4.x >= 1.0 && d == d0 && d > 1e-7) { float2 mn = px, mx = px; int nok = 0;\n"
    "    [unroll] for (int i = 1; i < 4; i++) { int2 t = int2(id.xy) + int2(i & 1, i >> 1); if (t.x < (int)sz2.x && t.y < (int)sz2.y) { float dn = DS.Load(int3(t, 0));\n"
    "      if (dn > 1e-7 && !(heroA() && hbit(dn)) && max(d, dn) <= min(d, dn) * prm4.y) { float2 pn; uint vn; if (spl(t, dn, pn, vn)) { mn = min(mn, pn); mx = max(mx, pn); nok++; } } } }\n"
    "    if (nok > 0) { int2 a0 = (int2)ceil(mn - 0.5), a1 = (int2)floor(mx - 0.5);\n"
    "      if (all(a1 >= a0) && all(float2(a1 - a0 + int2(1, 1)) <= prm4.xx)) { [loop] for (int yy = a0.y; yy <= a1.y; yy++) [loop] for (int xx = a0.x; xx <= a1.x; xx++)\n"
    "        if (xx >= 0 && yy >= 0 && xx < (int)sz.z && yy < (int)sz.w) InterlockedMax(M[int2(xx, yy)], v); } } } }\n"
    // 0.18.43 nh (game nhero.h, afw_native_hands): eye B's own depth of Jin / what he holds, drawn by the game this tick with B's camera (the layer's .r, CB in this
    // pass), splatted into the destination map as B's geometry - marked with bit 1 (the resolve colours it from A where A sees that surface); the quad of
    // same-surface neighbours filled as the A splat does
    "bool hspl(int2 t, float d, out float2 px, out uint v) { float3 w = rotR(hR0, hR1, hR2, ray(hT, (float2(t) + 0.5) / hprm2.xy)); float3 q = rotT(dR0, dR1, dR2, hP.xyz + w * (hP.w / d) - dP.xyz); px = float2(0, 0); v = 0u;\n"
    "  if (!(-q.z > 1e-4)) return false; px = proj(dT, q) * sz.zw; v = max(asuint(dP.w / -q.z) & ~3u, 4u) | 2u; return true; }\n"
    "[numthreads(8, 8, 1)] void hsplat(uint3 id : SV_DispatchThreadID) {\n"
    "  if (hprm.x < 0.5 || id.x >= (uint)hprm2.x || id.y >= (uint)hprm2.y) return; float d = CB.Load(int3(id.xy, 0)).r; if (!(d > 1e-7)) return;\n"
    "  float2 px; uint v; if (!hspl(int2(id.xy), d, px, v)) return; int2 p = (int2)floor(px); if (p.x >= 0 && p.y >= 0 && p.x < (int)sz.z && p.y < (int)sz.w) InterlockedMax(M[p], v);\n"
    "  float2 mn = px, mx = px; int nok = 0; [unroll] for (int i = 1; i < 4; i++) { int2 t = int2(id.xy) + int2(i & 1, i >> 1); if (t.x < (int)hprm2.x && t.y < (int)hprm2.y) { float dn = CB.Load(int3(t, 0)).r;\n"
    "    if (dn > 1e-7 && max(d, dn) <= min(d, dn) * max(prm4.y, 1.1)) { float2 pn; uint vn; if (hspl(t, dn, pn, vn)) { mn = min(mn, pn); mx = max(mx, pn); nok++; } } } }\n"
    "  if (nok > 0) { int2 a0 = (int2)ceil(mn - 0.5), a1 = (int2)floor(mx - 0.5); if (all(a1 >= a0) && all(float2(a1 - a0 + int2(1, 1)) <= max(prm4.x, 4.0).xx)) { [loop] for (int yy = a0.y; yy <= a1.y; yy++) [loop] for (int xx = a0.x; xx <= a1.x; xx++)\n"
    "    if (xx >= 0 && yy >= 0 && xx < (int)sz.z && yy < (int)sz.w) InterlockedMax(M[int2(xx, yy)], v); } } }\n"
    "float4 vs(uint id : SV_VertexID) : SV_Position { float2 p = float2((id << 1) & 2, id & 2); return float4(p * float2(2, -2) + float2(-1, 1), 0, 1); }\n"
    "float3 lin(float3 c) { return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4); }\n"
#include "hdr_eye_decode.h"
    GOTVR_HDR_EYE_HLSL
    // aR0.w is unused rotation padding. Decode the chosen PQ sample exactly
    // once, using the same curve and paper white as the directly shown eye.
    "float3 afwDisplay(float3 c) {\n"
"#ifndef AFW_R3_SDR\n"
"    if (aR0.w>=40.0) return eyeHDR(float4(c,1),aR0.w).rgb;\n"
"#endif\n"
"    return (which&1u)!=0u ? lin(c) : c; }\n"
    "struct PO { float4 c : SV_Target0; float d : SV_Target1; };\n"   // the colour and the destination's reversed-Z depth (for the runtime's depth layer)
    "PO po(float3 c, float d) { PO o; o.c = float4(c, 1.0); o.d = d; return o; }\n"
    "uint farther(uint l, uint r) { return l == 0u ? r : r == 0u ? l : min(l, r); }\n"
    // B (this eye's own last image) at the destination point (uv, reversed-Z dd): its uv, and whether B's own depth there is that surface
    "bool fringeB(int2 b) { int2 mz = int2(sz2.zw) - 1; float dc = max(DS.Load(int3(b, 0)), 1e-7); [unroll] for (int r = 1; r <= 2; r++) [unroll] for (int j = 0; j < 8; j++) { float dn = DS.Load(int3(clamp(b + adir(j) * r, int2(0, 0), mz), 0)); if (dn > dc * 1.15 && (tprm3.z <= 0.0 || dn > bP.w / tprm3.z)) return true; } return false; }\n"   // 0.18.42 (afwref fringeB, owner's handoff step 1): a texel of this eye's older image with a nearer texel within 2 is a silhouette fringe texel (the near thing's colour at the background's depth) - never a fill source
    "bool own(float2 uv, float dd, float tol, out float2 ub) {\n"
    "  float3 w = rotR(dR0, dR1, dR2, ray(dT, uv)); bool inf = !(dd > 1e-30);\n"
    "  float3 q = inf ? rotT(bR0, bR1, bR2, w) : rotT(bR0, bR1, bR2, dP.xyz + w * (dP.w / dd) - bP.xyz); ub = float2(-1, -1);\n"
    "  if (!(-q.z > 1e-4)) return false; ub = proj(bT, q); if (any(ub < 0.0) || any(ub >= 1.0)) return false;\n"
    "  float db = DS.Load(int3(min(int2(ub * sz2.zw), int2(sz2.zw) - 1), 0)); if (heroB() && hbit(db)) return false;\n"   // 0.18.43 nh: never this eye's older hero texel

    "  if (inf) return !(db > 1e-7); float eb = bP.w / -q.z; if (!(abs(db - eb) <= tol * max(db, eb))) return false; return !((which & 128u) != 0u && fringeB(min(int2(ub * sz2.zw), int2(sz2.zw) - 1))); }\n"
    // 0.18.3 a hole A cannot fill: find the pixel of B (this eye one tick earlier: nearly the same view) that lands on this one - fixed-point
    // iteration as Bowles et al. 2012: start at the same uv, move by the miss, until B's pixel (through its own depth) lands within 0.75 px
    "bool stillOn() { return (which & 1024u) != 0u && tprm.x > 0.0; } bool bStill(float2 ubt) { int2 vb = clamp(int2(ubt * sz2.zw), int2(0, 0), int2(sz2.zw) - 1); float2 v = VB.Load(int3(vb, 0)); return abs(v.x * sz.x) + abs(v.y * sz.y) < tprm.z; }\n"   // 0.18.45 afw_hole_own_still: B's texel still by its own motion vector (the own-static threshold)
    "bool ownIterW(float2 uv, out float2 ub, out float dd, out int why) {\n"
    "  float2 u = uv; ub = uv; dd = 0; why = 2;\n"
    "  [loop] for (int i = 0; i < 4; i++) {\n"
    "    float db = DS.Load(int3(min(int2(u * sz2.zw), int2(sz2.zw) - 1), 0)); bool inf = !(db > 1e-7); if (heroB() && hbit(db)) { why = 4; return false; }\n"
    "    float3 w = rotR(bR0, bR1, bR2, ray(bT, u)); float3 q = inf ? rotT(dR0, dR1, dR2, w) : rotT(dR0, dR1, dR2, bP.xyz + w * (bP.w / db) - dP.xyz);\n"
    "    if (!(-q.z > 1e-4)) { why = 1; return false; }\n"
    "    float2 e = uv - proj(dT, q); dd = inf ? 0.0 : dP.w / -q.z;\n"
    "    if (all(abs(e * sz.xy) < 0.75)) { ub = u; why = 0; if ((which & 128u) != 0u && fringeB(min(int2(u * sz2.zw), int2(sz2.zw) - 1))) { why = 3; return false; } return true; }\n"
    "    u += e; if (any(u < 0.0) || any(u >= 1.0)) { why = 1; return false; } }\n"
    "  return false; }\n"
    "bool ownIter(float2 uv, out float2 ub, out float dd) { int why; return ownIterW(uv, ub, dd, why); }\n"
    // 0.18.32 W2 (docs/STEREO_MASTER_PLAN.md, AFW_SECOND_RUN_VERDICT.md D1; afwref.h tsplat / warpT - the same rules): the temporal source - this eye's own
    // last native image B, each texel moved forward by its own motion vector (the game's sign: this - previous, UV) times tprm.x, reprojected through B's
    // depth into the destination; nearest wins (MTW), then the winning texel's index (MIW). DS = B's depth, VB = B's vectors in these passes
    "[numthreads(8, 8, 1)] void tclr(uint3 id : SV_DispatchThreadID) { if (id.x < (uint)sz.z && id.y < (uint)sz.w) { MTW[id.xy] = 0u; MIW[id.xy] = 0u; } }\n"   // 0.18.34 (the W2 GPU pass): the maps carry the warp's generation (tprm.w, 1-7) in bits 29-31 - an entry of another generation is empty, so they are cleared only when it wraps (1 warp in 7)
    "uint tgen() { return (uint)(tprm.w + 0.5); } uint tval(uint t) { return (t >> 29) == tgen() ? t : 0u; }\n"
    "bool tsplF(uint2 id, out int2 p, out uint dv, out float2 prO) { p = int2(-1, -1); dv = 0u; prO = float2(-1.0, -1.0); float d = DS.Load(int3(id, 0)); if (!(d > 1e-7)) return false; if (tprm2.w > 0.5 && (asuint(d) & 16u) != 0u && !(hprm.w > 0.0 && bP.w / d < hprm.w)) return false; if (heroB() && hbit(d)) return false;\n"   // 0.18.43 nh: no older hero texel moved forward (the layer has this moment's)
   // 0.18.41 (PureDark shader 42: moving pixels are kept out of the history splat) a texel the game marks moving (mvfix, depth bit 4) never comes from this eye's older image - no lagging copy of a hand / a swaying branch

    "  int2 sv = int2(id); { float bd = d; int2 mz = int2(sz2.zw) - 1; [unroll] for (int oy = -1; oy <= 1; oy++) [unroll] for (int ox = -1; ox <= 1; ox++) { int2 q = clamp(int2(id) + int2(ox, oy), int2(0, 0), mz); float dq = DS.Load(int3(q, 0)); if (dq > bd && !(heroB() && hbit(dq))) { bd = dq; sv = q; } } }\n"   // 0.18.36 (FSR 3 / XeSS-FG / Karis): the vector of the nearest depth in 3 x 3 - an edge texel moves with the hand
    "  float2 v = VB.Load(int3(sv, 0)); bool mvd = abs(v.x * sz.x) + abs(v.y * sz.y) >= tprm3.x; if (!mvd && !(d > bP.w / (1.5 * max(tprm.y, 0.01)))) return false;\n"   // 0.18.32 attempt 2 (afwref sparse): only what moves or is near
    "  float2 uv = (float2(id) + 0.5) / sz2.zw; if (mvd) uv += v * tprm.x;\n"
    "  float3 w = rotR(bR0, bR1, bR2, ray(bT, uv)); float3 q = rotT(dR0, dR1, dR2, bP.xyz + w * (bP.w / d) - dP.xyz); if (!(-q.z > 1e-4)) return false;\n"
    "  float2 pr = proj(dT, q); p = (int2)floor(pr * sz.zw); if (p.x < 0 || p.y < 0 || p.x >= (int)sz.z || p.y >= (int)sz.w) return false; dv = max(asuint(dP.w / -q.z), 1u); prO = pr; return true; }\n"
    "bool tspl(uint2 id, out int2 p, out uint dv) { float2 pr; return tsplF(id, p, dv, pr); }\n"
    "[numthreads(8, 8, 1)] void tsplat(uint3 id : SV_DispatchThreadID) { if (id.x >= (uint)sz2.z || id.y >= (uint)sz2.w) return; int2 p; uint dv; if (tspl(id.xy, p, dv)) { InterlockedMax(MTW[p], (tgen() << 29) | (dv >> 3)); E[id.xy >> 3] = tgen(); } }\n"
    "[numthreads(8, 8, 1)] void tidx(uint3 id : SV_DispatchThreadID) { if (id.x >= (uint)sz2.z || id.y >= (uint)sz2.w || E[id.xy >> 3] != tgen()) return; int2 p; uint dv; if (tspl(id.xy, p, dv) && MTW[p] == ((tgen() << 29) | (dv >> 3))) InterlockedMax(MIW[p], (tgen() << 29) | (0x1FFFFFFFu - (id.y * (uint)sz2.z + id.x))); }\n"
    "float dup(float4 pos : SV_Position) : SV_Target { int2 t=clamp(int2(floor((pos.xy / sz.xy + float2(aR1.w,aR2.w))*sz2.xy)),int2(0,0),int2(sz2.xy)-1);\n"
    "  float d = asfloat(asuint(DS.Load(int3(t,0))) & ~63u);\n"
    "  return dR0.w>0 && dR0.w*2.0<sz2.y && min(t.y,(int)sz2.y-1-t.y)<dR0.w && d==1.0 ? 0.0 : d; }\n"   // 0.18.12 the cover bits not handed to the runtime   // a render-size depth scaled up to the picture
    // 0.18.12 (docs/AFW_REVIEW_0_22_72.md 2.2, the late warp's proof): the late-warped native eye (CB = its result, read through its own view: linear for an
    // sRGB target) against the native image (CA, the bytes) - 1 pixel in 4 x 4: CNT[5] sampled, CNT[6] within 1/255 in every channel
    "float3 enc(float3 c) { return c <= 0.0031308 ? c * 12.92 : 1.055 * pow(max(c, 0.0), 1.0 / 2.4) - 0.055; }\n"
    "[numthreads(8, 8, 1)] void ident(uint3 id : SV_DispatchThreadID) {\n"
    "  if (id.x >= (uint)sz.x || id.y >= (uint)sz.y || ((id.x | id.y) & 3u) != 0u) return;\n"
    "  float3 o = CB.Load(int3(id.xy, 0)).rgb; if ((which & 1u) != 0u) o = enc(o); float3 d = abs(o - CA.Load(int3(id.xy, 0)).rgb);\n"
    "  uint k; InterlockedAdd(CNT[5], 1u, k); if (max(max(d.r, d.g), d.b) <= 1.0 / 255.0 + 1e-4) InterlockedAdd(CNT[6], 1u, k); }\n"
    // The AFW fresh-eye warp also sees letterbox pixels tagged at the near
    // plane. Preserve current screen rows and refuse projected source bars.
    "bool afwBar(float y,float rows,float height) { return rows>0.0 && rows*2.0<height && min(y,1.0-y)*height<rows+1.0; }\n"
    "bool afwHeldBar(float y) { return dR1.w>0 && dR1.w*2.0<sz2.w && min(y,1-y)*sz2.w<dR1.w+(dR1.w*sz2.y>dR0.w*sz2.w?3.0:1.0); }\n"
    "PO afwDirect(float2 uv,bool bar) {\n"
    "  float d = 0; [branch] if (!bar) { float z = DA.Load(int3(min(int2(uv*sz2.xy),int2(sz2.xy)-1),0)); d = z<.999 ? saturate(z*dP.w/aP.w) : 0; }\n"
    "  return po(afwDisplay(CA.SampleLevel(S0,uv,0).rgb),d); }\n"
    "PO ps(float4 pos : SV_Position) {\n"
    "  float2 uv = pos.xy / sz.xy; int2 mx = int2(sz.zw) - 1; int2 m = min(int2(uv * sz.zw), mx); int mode = (int)prm.y; bool hasB = prm.z > 0.5;\n"
    "  [branch] if (afwBar(uv.y,dR0.w,sz2.y)) return afwDirect(uv,true);\n"
    "  uint a = MA.Load(int3(m, 0));\n"
    // 0.18.5 (owner, u0257: "weird ghosting and black outlines and edges"; docs/AFW_U0257_DIAGNOSIS.md 3): a splat crack is told from a hole by its
    // neighbourhood - an empty texel with 5 or more of its 8 neighbours covered lies inside a surface (the nearest of them), as before when both
    // texels across it are covered (now also the diagonals); otherwise it is a hole
    // 0.18.6 (owner, u0260 video: "weird black edges on the hands" - dotted dark lines across the warped palm, like contour lines): where the hand
    // splats into the other eye a little stretched, some of its texels get no hand sample - and the BACKGROUND behind the hand (seen by the source
    // eye just beside it) lands there instead, so the texel is covered, only by the wrong surface, and the crack test above never saw it. A texel
    // whose depth is well behind (25 %) at least 5 of its 8 neighbours is such a speck inside a nearer surface: it takes the nearest of them
    "  bool spk = false; { uint nb[8]; int nc = 0, nn = 0; uint nmax = 0u, nm = 0u; int iso = prm3.w > 0.5 ? (int)prm3.w : 5;\n"
    "    [unroll] for (int j = 0; j < 8; j++) { int2 o = int2(j < 3 ? j - 1 : j < 5 ? (j == 3 ? -1 : 1) : j - 6, j < 3 ? -1 : j < 5 ? 0 : 1); int2 p = m + o;\n"
    "      nb[j] = all(p >= 0) && all(p <= mx) ? MA.Load(int3(p, 0)) : 0u; if (nb[j] != 0u) { nc++; nmax = max(nmax, nb[j]); if (a != 0u && asfloat(nb[j]) > asfloat(a) * 1.25) { nn++; nm |= 1u << j; } } }\n"   // order: tl t tr | l r | bl b br
        // 0.18.14 (docs/AFW_REVIEW_0_22_72.md 6 item 7, rubric C1): iso 5 = the 0.18.6 rule. iso >= 7: a covered texel is a speck only when isolated - nearer
    // neighbours on 7+ of its 8 sides or on all four of t / l / r / b (both axes) - so a one-texel notch of background in a silhouette (between the
    // fingers, under the arm) is no longer filled by the near thing (the edge fattened every warped frame: a half-rate pulse); the sky (1u = covered
    // at infinity: every neighbour is "nearer") only when all 8 are nearer
    "    if (a != 0u) { if (prm3.w < 8.5 && (a == 1u || (a & 1u) == 0u) && (iso <= 5 ? nn >= 5 : a == 1u ? nn >= 8 : (nn >= iso || (nm & 0x5Au) == 0x5Au))) { a = nmax; spk = true; } }\n"
    "    else if (nc >= 5) a = nmax; else if (nb[3] != 0u && nb[4] != 0u) a = max(nb[3], nb[4]); else if (nb[1] != 0u && nb[6] != 0u) a = max(nb[1], nb[6]);\n"
    "    else if (nb[0] != 0u && nb[7] != 0u) a = max(nb[0], nb[7]); else if (nb[2] != 0u && nb[5] != 0u) a = max(nb[2], nb[5]); }\n"
    "  int src = 0, hw = -1; float dd = 0; float2 ud = uv, ub = float2(0, 0); bool hpx = hprm.x > 0.5 && a > 1u && (a & 2u) != 0u;\n"   // 0.18.43 nh: this pixel is eye B's own hero geometry

    "  if (a != 0u) { dd = asfloat(a); float2 ubt; if (!hpx && hasB && ((mode & 2) != 0 || ((which & 4u) != 0u && tprm.x > 0.0)) && own(uv, dd, prm.x, ubt)) { bool st = (mode & 2) != 0;\n"   // 0.18.37 (afwref ps): own where static
    "    if (!st) { int2 vb = clamp(int2(ubt * sz2.zw), int2(0, 0), int2(sz2.zw) - 1); float2 v = VB.Load(int3(vb, 0)); st = abs(v.x * sz.x) + abs(v.y * sz.y) < tprm.z; }\n"
    "    if (st) { src = 1; ub = ubt; } } }\n"
    // 0.18.6 (owner, u0260: "awful ghosting ... it feels like some objects have a double image"): a hole is what the other eye could not see -
    // the background behind something near. This eye's own last image was taken for it wherever the backward iteration converged - also onto the
    // NEAR thing at its old place when it had moved since (a second, older hand / kunai beside the new one). Now the row search runs first and
    // this eye's own image is taken only when what it shows there is not nearer than the hole's far side (the background); otherwise the far
    // side as before
    "  else { uint l = 0u, r = 0u; int kl = 0, kr = 0; int R = (int)prm.w;\n"   // a hole: the farther of the nearest covered texels left / right is the background
    "    for (int k1 = 1; k1 <= R && l == 0u; k1++) if (m.x - k1 >= 0) { l = MA.Load(int3(m.x - k1, m.y, 0)); kl = k1; }\n"
    "    for (int k2 = 1; k2 <= R && r == 0u; k2++) if (m.x + k2 <= mx.x) { r = MA.Load(int3(m.x + k2, m.y, 0)); kr = k2; }\n"
    "    float2 ubi; float ddi; uint fb = farther(l, r);\n"
    "    hw = 5; bool oi = hasB && ownIterW(uv, ubi, ddi, hw); if (oi) hw = 6; if (oi && ((fb == 0u ? !(ddi > dP.w * 0.5) : !(ddi > asfloat(fb) * 1.15)) || (stillOn() && bStill(ubi)))) { src = 1; ub = ubi; dd = ddi; } else {\n"   // 0.18.45 (owner: the hole from this eye's own previous frame, not the blocky pyramid): B's nearer surface taken too where B's own vector says it is still (afwref ownSeek)
    // 0.18.5 a hole with only ONE side found is stretched only when that side is far (2 m or more: the screen edge, the background beyond a gap);
    // a near one (a hand, the hilt, a post) is the occluder itself, never smeared across its own disocclusion. Those holes, and holes with no side
    // found at all, take this eye's own last image at the same place (B unwarped, one tick old: it saw what is behind the hand), else the other
    // eye's image at infinity (rotation only) - never black
    "    bool one = (l == 0u) != (r == 0u); uint f = fb; bool nearOne = one && asfloat(f) > dP.w * 0.5;\n"
    // 0.18.6 the own image unwarped (src 3) only where it shows something far there (its depth at uv beyond 2 m) - else the other eye at infinity
    // 0.18.12 rubric 3.8: this eye's own last image turned by the head's rotation since it was made (as the cover path's ubr), no longer at the same uv
    "    if (f == 0u || nearOne) { float2 ur3 = uv; { float3 wr3 = rotR(dR0, dR1, dR2, ray(dT, uv)); float3 qb3 = rotT(bR0, bR1, bR2, wr3); if (-qb3.z > 1e-4) { float2 t3 = proj(bT, qb3); if (all(t3 >= 0.0) && all(t3 < 1.0)) ur3 = t3; } }\n"
    "      float bd = DS.Load(int3(min(int2(ur3 * sz2.zw), int2(sz2.zw) - 1), 0));\n"
    "      if (hasB && (!(bd > bP.w * 0.5) || (stillOn() && bd > 1e-7 && bStill(ur3)))) { src = 3; ub = ur3; dd = bd > bP.w * 0.5 ? bd : 0.0; } else {\n"   // 0.18.45 the screen edge beside a hand: this eye's own arm there where it is still, not the stretch / pyramid
    // 0.18.6 (simulator, 0.22.61c: a hard-edged second sleeve at the left edge of the warped eye while running): a near side only - the screen edge
    // on the other - looks on PAST the near thing for the background on its far side (twice as far or more, within 4 x the search) and stretches
    // that; the other eye at infinity (which shows the near thing itself there) only when there is none
    "        uint g = 0u; int kg = 0; if (f != 0u) { int dir = r != 0u ? 1 : -1; int k0 = r != 0u ? kr : kl;\n"
    "          [loop] for (int k3 = k0 + 1; k3 <= 4 * R && g == 0u; k3++) { int cx = m.x + dir * k3; if (cx < 0 || cx > mx.x) break; uint t = MA.Load(int3(cx, m.y, 0)); if (t != 0u && asfloat(t) < asfloat(f) * 0.5) { g = t; kg = cx; } } }\n"
    "        if (g != 0u) { src = 2; dd = asfloat(g); ud = (float2(kg, m.y) + 0.5) / sz.zw; } else { src = 2; dd = 0.0; ud = uv; } } }\n"
    "    else { dd = asfloat(f);\n"
    "      if (hasB && own(uv, dd, 4.0 * prm.x, ub)) src = 1; else { src = 2; ud = (float2(int2((f == l && l != 0u) ? m.x - kl : m.x + kr, m.y)) + 0.5) / sz.zw; } } } }\n"
    "  if (((uint)pos.x & 15u) == 0u && ((uint)pos.y & 15u) == 0u) { uint o; InterlockedAdd(CNT[min(src, 3)], 1u, o); }\n"
    "  if (spk) { uint o7; InterlockedAdd(CNT[7], 1u, o7); }\n"   // 0.18.14 every speck replaced (the AFW/10s line)
    "  float3 c;\n"
    "  if (src == 1 || src == 3) { [branch] if (afwHeldBar(ub.y)) return afwDirect(uv,false);\n"
    "    c = CB.SampleLevel(S0, ub, 0).rgb; }\n"
    "  else { float3 w = rotR(dR0, dR1, dR2, ray(dT, ud)); bool inf = !(dd > 1e-30);\n"
    "    float3 q = inf ? rotT(aR0, aR1, aR2, w) : rotT(aR0, aR1, aR2, dP.xyz + w * (dP.w / dd) - aP.xyz);\n"
    "    if (!(-q.z > 1e-4)) q = rotT(aR0, aR1, aR2, w);\n"   // 0.18.5 behind the other eye's camera: its image at infinity, never black
    "    float2 ua = saturate(proj(aT, q));\n"
    // 0.18.43 nh: the colour of a hero pixel from A where A sees that surface - A's hero texel (bit 5) at the depth this point has in A, the nearest within
    // hprm2.w texels (the fingers' side only B sees takes its neighbour); point-sampled at A's hero edge (no background blended in)
    "    bool hpt = false, hedge = false; float2 uh = ua; if (hpx) { int2 mx2 = int2(sz2.xy) - 1; int2 ta = min(int2(ua * sz2.xy), mx2); float zA = aP.w / max(-q.z, 1e-4); float be = 1e30; int2 bt = ta;\n"
    "      [loop] for (int r = 0; r <= (int)hprm2.w && be > hprm2.z; r++) [loop] for (int j = 0; j < (r == 0 ? 1 : 8); j++) { int2 t = clamp(ta + adir(j) * r, int2(0, 0), mx2); float dA = DA.Load(int3(t, 0));\n"
    "        if (hprm.y > 0.5 && !hbit(dA)) continue; float er = abs(dA - zA) / max(max(dA, zA), 1e-7); if (er < be) { be = er; bt = t; } }\n"
    "      if (be <= hprm2.z) { hpt = true; uh = (float2(bt) + 0.5) / sz2.xy; if (hprm.y > 0.5) { [unroll] for (int j = 0; j < 8; j++) if (!hbit(DA.Load(int3(clamp(bt + adir(j), int2(0, 0), mx2), 0)))) hedge = true; } } }\n"
    // 0.18.8 (owner, u1030b: "weird black double-object shadow/ghosting artifacts around the hands", smearing round the katana; research: Zinger et al. 2010's ghost
    // contours, elliotttate's DIBR "ring pixels", Meta's stereo shading reprojection): A's texels on the BACKGROUND side of a silhouette carry the near thing's colour
    // (anti-aliasing, DLSS, the depth's jitter). Such a texel - one of its 5 x 5 neighbours more than prm2.z times nearer - is not sampled: this eye's own last image
    // where it sees that surface, else A two texels further from the near neighbour (the background beyond the fringe). afwmath fringe(); afw_edge_reject
    "    bool frA = !hpx && (prm2.z > 1.0 || prm4.z > 1.0);\n"   // 0.18.25 prm4.z: the other eye's plain warp - the fringe rule from A alone (afwmath fringePickNear; afw_plain_fringe)
    "    if (frA) { int2 mx2 = int2(sz2.xy) - 1; int2 ta = min(int2(ua * sz2.xy), mx2); uint em = ET.Load(int3(ta, 0));\n"   // 0.18.12 the edge mask's bit 0 (its 5 x 5 test), not under cover (bit 2)
    "      if ((em & 1u) != 0u && !(prm2.w > 0.0 && (em & 4u) != 0u)) { int2 bo = int2((em >> 4) & 7u, (em >> 7) & 7u) - 2;\n"
    "        float2 ubf; if (prm2.z > 1.0 && hasB && (em & (1u << 15)) == 0u && own(uv, dd, 2.0 * prm.x, ubf)) { src = 1; ub = ubf; }\n"
    "        else { float dH = DA.Load(int3(ta, 0)); int2 tn = clamp(ta + bo, int2(0, 0), mx2); float dN = DA.Load(int3(tn, 0)); float zA = !(dd > 1e-30) || !(-q.z > 1e-4) ? 0.0 : aP.w / -q.z;\n"
    "          if (prm2.z <= 1.0 && dH > 0.0 && dN > dH && zA * zA > dH * dN) ua = (float2(tn) + 0.5) / sz2.xy;\n"   // the destination point is the near thing: its own texel, not the soft edge
    "          else { float2 st = -float2(bo) / max(1.0, length(float2(bo))); ua = saturate((float2(ta) + 0.5 + st * 2.0) / sz2.xy); } } } }\n"
    // 0.18.11 (docs/AFW_TRANSPARENCY_PLAN.md 5.2, Meta's stereo shading reprojection): where A's 3 x 3 depth spans a silhouette (more than prm2.z apart) its colour is
    // fetched from the nearest texel, not blended across the edge - no background bled onto a hand's or a trunk's edge (the thin dark halo)
    "    [branch] if (src == 1 ? afwHeldBar(ub.y) : afwBar(hpx && (hedge || hpt) ? uh.y : ua.y,dR0.w,sz2.y)) return afwDirect(uv,false);\n"
    "    bool edgeN = false; if (src != 1 && frA) { int2 tc = min(int2(ua * sz2.xy), int2(sz2.xy) - 1); edgeN = (ET.Load(int3(tc, 0)) & 2u) != 0u; }\n"   // 0.18.12 the mask's bit 1
    "    c = src == 1 ? CB.SampleLevel(S0, ub, 0).rgb : hpx ? CA.SampleLevel(S0, hedge ? (floor(uh * sz.xy) + 0.5) / sz.xy : (hpt ? uh : ua), 0).rgb : edgeN ? CA.SampleLevel(S0, (floor(ua * sz.xy) + 0.5) / sz.xy, 0).rgb : CA.SampleLevel(S0, ua, 0).rgb; }\n"
    // 0.18.5 (owner: "the brightness kept like flickering"; ET's UEVR DIBR AFW ApplyAfwHistoryBlend - "flickers at half rate"): every display frame an
    // eye shows its own render or the other eye's, alternately, so whatever differs between the two renders (exposure, fog, shading) blinks at half
    // the rate. The other eye's picture is pulled toward this eye's own last image where that image sees the same surface (its depth agrees)
    // and the two look alike (a luminance gate: a real change - something moved - keeps the new picture): afw_history_blend (0 = off)
    "  if (hpx) src = 6;\n"
    "  if (src == 0 && hasB && prm2.x > 0.0) { float2 ub2; if (own(uv, dd, 2.0 * prm.x, ub2)) { float3 cb = CB.SampleLevel(S0, ub2, 0).rgb;\n"
    "    float ld = abs(dot(c - cb, float3(0.2126, 0.7152, 0.0722))); c = lerp(c, cb, prm2.x * saturate(1.0 - ld * 8.0)); } }\n"
    // 0.18.11 (docs/AFW_TRANSPARENCY_PLAN.md 3): pass 56's transparents have no depth - warped through the background's they land on the wall behind.
    // Where A's cover (where this pixel came from in A) or B's (this pixel turned into B by rotation only) is set, this eye's OWN last render B, turned by
    // the head's rotation only, takes over (the union: a flame that moved is covered where it was and where it is); no B: as before (afwmath coverWeight)
    // 0.18.26 (docs/AFW_VIDEOS_20261102_1318.md 2-3; afw_trans_src, prm4.w): 1 / 2 = from A - the same moment, no rivalry between the eyes - and only fire
    // and sparks (afwmath transGate, prm5): the cover strong and the pixel far brighter than the darkest of two rings round it. The transparent and what
    // is round it are read through ONE depth: 2 = the nearest surface within 4 pixels in the destination map (it rides the torch / the ground it burns
    // on), 1 = none (rotation only, at infinity); the depth path's own sample (where this pixel's colour came from) counts its cover too, so a flame
    // shredded by the background's depth is replaced by the same region read coherently. Rain, mist, glow on the ground ride the warp like the rest.
    // 0 = 0.18.24 (this eye's own older image, rotated only)
    "  if (!hpx && prm2.w > 0.0 && prm4.w > 0.5 && (which & 16u) != 0u) { float3 wr = rotR(dR0, dR1, dR2, ray(dT, uv)); int2 m2 = int2(sz2.xy) - 1;\n"
    // 0.18.26b (simulator 0.22.107: the resolve 6 ms) - two cheap reads first: A's cover where this pixel's colour came from (through its depth) and where
    // it lies turned by rotation only; the nearest-surface read, the second cover and the rings only where one of them is strong (0.2 % of a night village)
    "    bool infA = !(dd > 1e-30); float3 qa = infA ? rotT(aR0, aR1, aR2, wr) : rotT(aR0, aR1, aR2, dP.xyz + wr * (dP.w / dd) - aP.xyz); float cvA = 0.0; bool attA = false;\n"
    "    if (-qa.z > 1e-4) { float2 uaC = proj(aT, qa); if (all(uaC >= 0.0) && all(uaC < 1.0)) { uint emC = ET.Load(int3(min(int2(uaC * sz2.xy), m2), 0)); cvA = (float)((emC >> 10) & 15u) / 15.0; attA = (emC & (1u << 14)) != 0u; } }\n"
    "    float3 L3 = float3(0.2126, 0.7152, 0.0722); float cvR = 0.0, lR = 0.0; { float3 qr = rotT(aR0, aR1, aR2, wr); if (-qr.z > 1e-4) { float2 ur = proj(aT, qr); if (all(ur >= 0.0) && all(ur < 1.0)) { cvR = (float)((ET.Load(int3(min(int2(ur * sz2.xy), m2), 0)) >> 10) & 15u) / 15.0; if (cvR >= prm5.x) lR = dot(CA.SampleLevel(S0, ur, 0).rgb, L3); } } }\n"
    "    if (max(cvA, cvR) >= prm5.x && !attA && max(dot(c, L3), lR) >= prm5.z) { float dt = 0.0;\n"
    "    if (prm4.w > 1.5) { [unroll] for (int ty = -1; ty <= 1; ty++) [unroll] for (int tx = -1; tx <= 1; tx++) { uint mv = MA.Load(int3(clamp(m + int2(tx, ty) * 4, int2(0, 0), mx), 0)); if (mv > 1u) dt = max(dt, asfloat(mv)); } }\n"
    "    float3 qt = !(dt > 1e-30) ? rotT(aR0, aR1, aR2, wr) : rotT(aR0, aR1, aR2, dP.xyz + wr * (dP.w / dt) - aP.xyz); if (!(-qt.z > 1e-4)) qt = rotT(aR0, aR1, aR2, wr);\n"
    "    float2 ut = proj(aT, qt); if (all(ut >= 0.0) && all(ut < 1.0)) {\n"
    "      uint emT = ET.Load(int3(min(int2(ut * sz2.xy), m2), 0)); float cvT = (float)((emT >> 10) & 15u) / 15.0; bool attT = (emT & (1u << 14)) != 0u, movT = (emT & (1u << 15)) != 0u;\n"
    "      float zT = !(dt > 1e-30) || !(-qt.z > 1e-4) ? 0.0 : aP.w / -qt.z; float dAt = DA.Load(int3(min(int2(ut * sz2.xy), m2), 0)); bool occT = (which & 32u) != 0u && (zT > 0.0 ? (dAt > zT * 1.15 || dt > dP.w / max(tprm2.y, 0.01)) : dAt > dP.w / max(tprm2.y, 0.01));\n"   // 0.18.41 the other eye sees something nearer at that spot (an occluder: the hand / sleeve in front of the ground), or the surface is within the hands' range - never composited (the white ghost edges)
    "      float wt = max(cvA, cvT); if (wt >= prm5.x && !attT && !movT && !occT) { float3 ct = CA.SampleLevel(S0, ut, 0).rgb; float lc = (which & 8u) != 0u ? dot(ct, L3) : max(dot(ct, L3), dot(c, L3));\n"
    "        float ln = 1e9; [loop] for (int j = 0; j < 8 && lc < ln * prm5.y + prm5.z; j++) ln = min(ln, dot(CA.SampleLevel(S0, saturate(ut + float2(adir(j)) * prm5.w / sz.xy), 0).rgb, L3));\n"   // stops as soon as the near ring can no longer pass
    "        bool gp = lc >= ln * prm5.y + prm5.z; if (!gp) { float lf = 1e9; [loop] for (int j = 0; j < 8 && lc < lf * prm5.y * 2.0 + prm5.z * 2.0; j++) lf = min(lf, dot(CA.SampleLevel(S0, saturate(ut + 3.0 * float2(adir(j)) * prm5.w / sz.xy), 0).rgb, L3)); gp = lc >= lf * prm5.y * 2.0 + prm5.z * 2.0; }\n"
    "        if (gp) { c = ct; src = 4; } } } } }\n"   // afwmath transGate
    "  if (!hpx && prm2.w > 0.0 && prm4.w < 0.5 && hasB && (which & 16u) != 0u) { float3 wr = rotR(dR0, dR1, dR2, ray(dT, uv)); float3 qb = rotT(bR0, bR1, bR2, wr);\n"
    "    if (-qb.z > 1e-4) { float2 ubr = proj(bT, qb); if (all(ubr >= 0.0) && all(ubr < 1.0)) {\n"
    "      bool infA = !(dd > 1e-30); float3 qa = infA ? rotT(aR0, aR1, aR2, wr) : rotT(aR0, aR1, aR2, dP.xyz + wr * (dP.w / dd) - aP.xyz); float cvA = 0.0; bool attA = false, movA = false;\n"
    "      if (-qa.z > 1e-4) { float2 uaC = proj(aT, qa); if (all(uaC >= 0.0) && all(uaC < 1.0)) { uint emC = ET.Load(int3(min(int2(uaC * sz2.xy), int2(sz2.xy) - 1), 0)); cvA = (float)((emC >> 10) & 15u) / 15.0; attA = (emC & (1u << 14)) != 0u; movA = (emC & (1u << 15)) != 0u; } }\n"
    "      float cvB = cover(DS.Load(int3(min(int2(ubr * sz2.zw), int2(sz2.zw) - 1), 0))); float wt = max(cvA, cvB);\n"
    "      if (wt > 0.02 && !attA && !movA) { c = lerp(c, CB.SampleLevel(S0, ubr, 0).rgb, wt); src = 4; } } } }\n"   // 0.18.12 an attached texel (the blade's fire) stays A's: it moves with the blade
    "  if (((uint)pos.x & 15u) == 0u && ((uint)pos.y & 15u) == 0u && src == 4) { uint o4; InterlockedAdd(CNT[4], 1u, o4); }\n"
    "  if (!hpx && tprm.w > 0.5 && hasB) { uint t = tval(MT.Load(int3(m, 0))), ti = MI.Load(int3(m, 0));\n"   // 0.18.32 W2 the merge (afwref warpT): the temporal texel where the spatial result is a hole / stretch / B unwarped, or nearer than tprm.y m and not behind it
    "    if (t == 0u) { [unroll] for (int j = 0; j < 8; j++) { int2 qn = m + adir(j); if (t == 0u && all(qn >= 0) && all(qn <= mx)) { uint tn = tval(MT.Load(int3(qn, 0))); if (tn != 0u) { t = tn; ti = MI.Load(int3(qn, 0)); } } } }\n"
    "    if (t != 0u && (ti >> 29) == tgen()) { ti = 0x1FFFFFFFu - (ti & 0x1FFFFFFFu); float dt = asfloat((t & 0x1FFFFFFFu) << 3); bool hole = src == 2 || src == 3; bool nearT = dt > dP.w / max(src == 1 ? min(tprm2.y, tprm2.x) : tprm2.x, 0.01) && !(dd > dt * (dd > dP.w / max(tprm2.y, 0.01) ? 1.05 : tprm2.z));\n"
    "      if (hole && (which & 256u) != 0u && fringeB(int2(ti % (uint)sz2.z, ti / (uint)sz2.z))) hole = false;\n"   // 0.18.42 (handoff step 2): a hole is never filled with a fringe texel of the older image
    "      if (nearT && !hole && (which & 64u) != 0u && (src == 0 || src == 4) && !(dt > dP.w / max(tprm2.y, 0.01))) { uint bx0 = ti % (uint)sz2.z, by0 = ti / (uint)sz2.z; float2 v0 = VB.Load(int3(bx0, by0, 0)); if (abs(v0.x * sz.x) + abs(v0.y * sz.y) >= tprm3.y) nearT = false; }\n"   // 0.18.41 (afwref g_tMode bit 3): beyond the hands only a STILL texel of this eye's older image replaces the other eye's newest - what moves (walking, swaying leaves) stays this moment's picture

    "      if (hole || nearT) { uint bx = ti % (uint)sz2.z, by = ti / (uint)sz2.z; float2 ubs = (float2(bx, by) + 0.5) / sz2.zw; if ((which & 512u) != 0u) { int2 pq; uint dq; float2 prw; if (tsplF(uint2(bx, by), pq, dq, prw)) { float2 us = uv - (prw - ubs); if (all(abs(us - ubs) * sz2.zw <= 1.5)) ubs = us; } } c = CB.SampleLevel(S0, ubs, 0).rgb; dd = dt; src = 5; } } }\n"   // 0.18.42 (afwref TCfg::subTex; clean captures: standing / turning all -32 %, hands -60..-68 %): the older image sampled at this pixel's own spot minus the winner's displacement, not the winner texel's centre
    "  if ((mode & 1) != 0 && (src == 2 || src == 3) && hw >= 0) c = hw == 1 ? float3(1, 1, 1) : hw == 2 ? float3(1, 1, 0) : hw == 3 ? float3(1, 0, 1) : hw == 4 ? float3(0, 1, 1) : hw == 5 ? float3(0, 0, 0) : float3(1, 0.5, 0);\n"   // 0.18.45 tint: why a hole was not taken from this eye's own image - white left B's image / behind, yellow no convergence, magenta B fringe, cyan B hero, black no B, orange B nearer and moving
    "  else if ((mode & 1) != 0) c = lerp(c, src == 0 ? float3(1, 0.1, 0.1) : src == 1 ? float3(0.1, 1, 0.1) : src == 2 ? float3(0.2, 0.3, 1) : src == 4 ? float3(1, 0.1, 1) : src == 6 ? float3(0.1, 1, 1) : float3(1, 0.9, 0.1), 0.35);\n"   // 0.18.43 nh: cyan = eye B's own hero geometry

    "  PO r = po(afwDisplay(c), dd); if ((which & 2u) != 0u && (src == 2 || src == 3)) r.c.a = 0.0; return r; }\n"
    // 0.18.49 N-AFW-2 resolve 2 (afw_resolve 2; the CPU mirror afwref.h warpG with mapR 8, maxSteps 12, keepPx 1): per destination pixel -
    // (2a) a march along the ray in A (12 even steps in 1 / depth from just before the nearest destination depth of the splat map within 8 px, then 4 halvings;
    // a hit only ON A's surface); (1) this eye's own last image B moved by its vectors, found backward from 3 starts, kept only where it agrees with A's hit
    // (this moment's geometry); (2) A's colour at the hit (depth-aware bilinear); (3) a hole: A's background beside the near thing, else B by its own depth,
    // else A at infinity. A pixel of the hero layer (native hands, map bit 1) is resolve 1's answer.
    "static const float R2_TOLB = 0.02, R2_TOLA = 0.02, R2_TOLAB = 0.03, R2_KEEPPX = 1.0, R2_NEARM = 0.1, R2_HANDM = 1.2; static const int R2_STEPS = 12, R2_MAPR = 8;\n"
    // 0.18.49 sim run (native hands on): a second pair of hands beside the layer's - the hands come ONLY from the hero layer (resolve 1's answer): a pixel
    // whose map holds anything nearer than R2_HANDM is resolve 1's, and neither A nor this eye's old image gives anything nearer than that while the layer is there
    "float r2dB(float2 u) { return DS.Load(int3(clamp(int2(u * sz2.zw), int2(0, 0), int2(sz2.zw) - 1), 0)); }\n"
    "float2 r2vB(float2 u) { return VB.Load(int3(clamp(int2(u * sz2.zw), int2(0, 0), int2(sz2.zw) - 1), 0)); }\n"
    "float r2dA(float2 u) { return DA.Load(int3(clamp(int2(u * sz2.xy), int2(0, 0), int2(sz2.xy) - 1), 0)); }\n"
    "bool r2in(float2 u) { return all(u >= 0.0) && all(u < 1.0); }\n"
    "bool r2nearA(float2 u) { float d = r2dA(u); return hprm.x > 0.5 && ((heroA() && hbit(d)) || (d > 1e-7 && aP.w / d < R2_HANDM)); }\n"   // audit 0619 2b: a hole never takes A's own hand (A's hand unwarped = the second pair in r2_sim_hands.jpg; afwscore selftest)
    "float2 r2prjA(float3 q) { q.z = min(q.z, -1e-6); return proj(aT, q); }\n"
    "float2 r2at(float3 o3, float3 wa, float2 inf, float rz) { if (!(rz > 0.0)) return inf; float z = 1.0 / rz; float t = max((-z - o3.z) / wa.z, 0.0); return r2prjA(o3 + wa * t); }\n"
    "bool r2behind(float3 o3, float3 wa, float2 inf, float rz, out float sRz) { float2 u = r2at(o3, wa, inf, rz); if (!r2in(u)) { sRz = -1.0; return false; } float d = r2dA(u);\n"
    "  if ((heroA() && hbit(d)) || (hprm.x > 0.5 && d > 1e-7 && aP.w / d < R2_HANDM)) { sRz = 0.0; return false; } sRz = d > 1e-7 ? d / aP.w : 0.0; return d > 1e-7 ? rz <= sRz : (rz <= 0.0); }\n"
    "float3 r2bil(Texture2D<float4> C, Texture2D<float> D, float2 dsz, float2 uv, float dRef, float tol) { float cw, ch; C.GetDimensions(cw, ch);\n"
    "  float2 f = uv * float2(cw, ch) - 0.5; int2 p0 = int2(floor(f)); float2 a = f - float2(p0); float3 acc = float3(0, 0, 0); float ws = 0.0;\n"
    "  [unroll] for (int j = 0; j < 4; j++) { int2 c = clamp(p0 + int2(j & 1, j >> 1), int2(0, 0), int2(cw, ch) - 1); float w = ((j & 1) != 0 ? a.x : 1.0 - a.x) * ((j >> 1) != 0 ? a.y : 1.0 - a.y);\n"
    "    float dd = D.Load(int3(min(int2(float2(c) * dsz / float2(cw, ch)), int2(dsz) - 1), 0));\n"
    "    bool same = dRef > 1e-7 ? (dd > 1e-7 && abs(dd - dRef) <= tol * max(dd, dRef)) : !(dd > 1e-7); if (same && w > 0.0) { acc += C.Load(int3(c, 0)).rgb * w; ws += w; } }\n"
    "  return ws > 1e-6 ? acc / ws : C.Load(int3(clamp(int2(uv * float2(cw, ch)), int2(0, 0), int2(cw, ch) - 1), 0)).rgb; }\n"
    "bool r2fwdB(float2 u, float f, out float2 p, out float dd, out float db) { db = r2dB(u); bool sky = !(db > 1e-7); float2 v = sky ? float2(0, 0) : r2vB(u); float2 um = u + v * f;\n"
    "  float3 w = rotR(bR0, bR1, bR2, ray(bT, um)); float3 q = sky ? rotT(dR0, dR1, dR2, w) : rotT(dR0, dR1, dR2, bP.xyz + w * (bP.w / db) - dP.xyz); p = float2(0, 0); dd = 0.0;\n"
    "  if (!(-q.z > 1e-5)) return false; p = proj(dT, q) * sz.xy; dd = sky ? 0.0 : dP.w / -q.z; return true; }\n"
    "bool r2gatherB(float2 ud, float2 u0, float f, out float2 ub, out float dd) { float2 u = u0; float dPrev = -1.0; float2 pd = ud * sz.xy; ub = u0; dd = 0.0;\n"
    "  [loop] for (int i = 0; i < 4; i++) { float2 p; float d1, db; if (!r2fwdB(u, f, p, d1, db)) return false; if (heroB() && db > 1e-7 && hbit(db)) return false; if (hprm.x > 0.5 && db > 1e-7 && bP.w / db < R2_HANDM) return false;\n"
    "    float2 e = pd - p; if (all(abs(e) < 0.75)) { if (dPrev >= 0.0 && !((dPrev <= 1e-7 && db <= 1e-7) || abs(dPrev - db) <= R2_TOLB * max(dPrev, db))) return false; ub = u; dd = d1; return true; }\n"
    "    dPrev = db; u += e / sz.xy; if (any(u < 0.0) || any(u >= 1.0)) return false; }\n"
    "  return false; }\n"
    "bool r2staticB(float2 ud, out float2 ub, out float dd) { float2 u = ud; float2 pd = ud * sz.xy; ub = ud; dd = 0.0;\n"
    "  [loop] for (int i = 0; i < 3; i++) { float db = r2dB(u); bool sky = !(db > 1e-7); float3 w = rotR(bR0, bR1, bR2, ray(bT, u)); float3 q = sky ? rotT(dR0, dR1, dR2, w) : rotT(dR0, dR1, dR2, bP.xyz + w * (bP.w / db) - dP.xyz);\n"
    "    if (!(-q.z > 1e-5)) return false; float2 e = pd - proj(dT, q) * sz.xy; if (all(abs(e) < 0.75)) { ub = u; dd = sky ? 0.0 : dP.w / -q.z; return true; }\n"
    "    u += e / sz.xy; if (any(u < 0.0) || any(u >= 1.0)) return false; }\n"
    "  return false; }\n"
    "PO ps2(float4 pos : SV_Position) {\n"
    "  float2 ud = pos.xy / sz.xy; int2 mx = int2(sz.zw) - 1; int2 m = min(int2(ud * sz.zw), mx); bool hasB = prm.z > 0.5;\n"
    "  if (hprm.x > 0.5) { bool nearH = false; [unroll] for (int oy = -2; oy <= 2; oy += 2) [unroll] for (int ox = -2; ox <= 2; ox += 2) { uint v = MA.Load(int3(clamp(m + int2(ox, oy), int2(0, 0), mx), 0)); if (v > 3u && ((v & 2u) != 0u || dP.w / asfloat(v & ~3u) < R2_HANDM)) nearH = true; } if (nearH) return ps(pos); }\n"
    "  float3 wdD = rotR(dR0, dR1, dR2, ray(dT, ud)); float3 wa = rotT(aR0, aR1, aR2, wdD); float3 o3 = rotT(aR0, aR1, aR2, dP.xyz - aP.xyz);\n"
    "  bool aHit = false; float2 ua = float2(0, 0); float rz = 0.0; bool bgOk = false; float2 uaBg = float2(0, 0);\n"
    "  if (wa.z < -1e-6) { float2 inf = r2prjA(wa);\n"
    "    float rzn = 1.0 / R2_NEARM; { float hm = 0.0; [unroll] for (int oy = -R2_MAPR; oy <= R2_MAPR; oy += 4) [unroll] for (int ox = -R2_MAPR; ox <= R2_MAPR; ox += 4) { uint v = MA.Load(int3(clamp(m + int2(ox, oy), int2(0, 0), mx), 0)); if (v > 1u) hm = max(hm, asfloat(v & ~3u)); }\n"
    "      if (hm > 1e-7) { float3 P = dP.xyz + wdD * (dP.w / hm); float3 qa = rotT(aR0, aR1, aR2, P - aP.xyz); if (-qa.z > 1e-4) rzn = min(rzn, 1.0 / -qa.z * 1.02 + 0.01); } }\n"
    "    float2 un = r2at(o3, wa, inf, rzn); float L = length((un - inf) * sz2.xy); int ns = min(R2_STEPS, max(1, (int)ceil(L / 2.0)));\n"
    "    float lo = rzn; bool behindSeen = false; float fbF = rzn, fbB = rzn;\n"
    "    [loop] for (int i = 0; i <= ns; i++) { float r = rzn * (1.0 - (float)i / ns); float sRz; bool bh = r2behind(o3, wa, inf, r, sRz);\n"
    "      if (!bh) { lo = r; continue; }\n"
    "      float hi = r; if (i > 0) { [unroll] for (int j = 0; j < 4; j++) { float mm = 0.5 * (lo + hi); float sm; if (r2behind(o3, wa, inf, mm, sm)) hi = mm; else lo = mm; } }\n"
    "      float sh; r2behind(o3, wa, inf, hi, sh); float zr = hi > 0.0 ? hi : 0.0;\n"
    "      if (sh == 0.0 && zr <= 0.0 && r2in(inf)) { ua = inf; rz = 0.0; aHit = true; break; }\n"
    "      if (sh > 0.0 && abs(sh - zr) <= R2_TOLA * sh + (rzn / ns) * 0.125) { ua = r2at(o3, wa, inf, hi); rz = sh; aHit = true; break; }\n"
    "      if (!behindSeen) { behindSeen = true; fbF = lo; fbB = hi; } lo = r; }\n"
    "    if (!aHit && behindSeen) { float2 u = r2at(o3, wa, inf, fbF); float2 ub2 = r2at(o3, wa, inf, fbB); float cw, ch; CA.GetDimensions(cw, ch); float2 e = u - ub2; float el = length(e * float2(cw, ch)); if (el > 1e-6) u += e / el; if (r2in(u)) { uaBg = u; bgOk = true; } } }\n"
    "  float ddA = 0.0; float3 PA = float3(0, 0, 0); if (aHit && rz > 0.0) { float z = 1.0 / rz; float t = max((-z - o3.z) / wa.z, 0.0); ddA = t > 0.0 ? dP.w / t : 0.0; PA = dP.xyz + wdD * t; }\n"
    "  float3 c = float3(0, 0, 0); float dd = 0.0; bool done = false; int cls = 0;\n"
    "  if (hasB) { float f = tprm.x; float2 st3[3]; int n3 = 0; st3[n3++] = ud;\n"
    "    { float best = -1.0; float2 vb = float2(0, 0); [unroll] for (int oy = -1; oy <= 1; oy++) [unroll] for (int ox = -1; ox <= 1; ox++) { float2 q = ud + float2(ox, oy) / sz2.zw; float dq = r2dB(q); if (dq > best) { best = dq; vb = r2vB(q); } } if (any(vb != 0.0)) st3[n3++] = ud - vb * f; }\n"
    "    if (aHit) { float3 qb = rz > 0.0 ? rotT(bR0, bR1, bR2, PA - bP.xyz) : rotT(bR0, bR1, bR2, wdD); if (-qb.z > 1e-4) { float2 u3 = proj(bT, qb); if (r2in(u3)) st3[n3++] = u3; } }\n"
    "    bool g = false; float2 ub = float2(0, 0); float dg = 0.0;\n"
    "    [loop] for (int c3 = 0; c3 < n3; c3++) { float2 u2; float d2; if (!r2gatherB(ud, st3[c3], f, u2, d2)) continue;\n"
    "      if (aHit) { bool keep = true;\n"
    "        if (ddA > d2 * (1.0 + R2_TOLAB)) keep = false;\n"
    "        else if (d2 > ddA * (1.0 + R2_TOLAB)) { keep = false; float2 vv = r2vB(u2); if (abs(vv.x * f * sz.x) + abs(vv.y * f * sz.y) < R2_KEEPPX) keep = true;\n"
    "          if (!keep && d2 > 1e-7) { float3 P2 = dP.xyz + wdD * (dP.w / d2); float3 qa = rotT(aR0, aR1, aR2, P2 - aP.xyz); if (-qa.z > 1e-4) { float2 uA = proj(aT, qa); if (r2in(uA)) { float dAs = r2dA(uA); if (dAs > 1e-7 && aP.w / dAs < -qa.z * (1.0 - R2_TOLAB)) keep = true; } else keep = true; } } }\n"
    "        if (!keep) continue; }\n"
    "      if (!g || d2 > dg) { g = true; ub = u2; dg = d2; } }\n"
    "    if (g) { c = r2bil(CB, DS, sz2.zw, ub, r2dB(ub), R2_TOLB); dd = dg; done = true; cls = 1; } }\n"
    "  if (!done && aHit) { c = r2bil(CA, DA, sz2.xy, ua, rz > 0.0 ? rz * aP.w : 0.0, R2_TOLA); dd = ddA; done = true; cls = 2; }\n"
    "  if (!done && hprm.x > 0.5 && (bgOk ? r2nearA(uaBg) : r2nearA(r2prjA(wa)))) return ps(pos);\n"
    "  if (!done && bgOk) { c = CA.SampleLevel(S0, uaBg, 0).rgb; float dbg = r2dA(uaBg); dd = 0.0; if (dbg > 1e-7) { float3 P = aP.xyz + rotR(aR0, aR1, aR2, ray(aT, uaBg)) * (aP.w / dbg); float3 q = rotT(dR0, dR1, dR2, P - dP.xyz); if (-q.z > 1e-5) dd = dP.w / -q.z; } done = true; cls = 3; }\n"
    "  if (!done && hasB) { float2 ub; float d3; if (r2staticB(ud, ub, d3) && !(hprm.x > 0.5 && d3 > 1e-7 && dP.w / d3 < R2_HANDM)) { c = CB.SampleLevel(S0, ub, 0).rgb; dd = d3; done = true; cls = 4; } }\n"
    "  if (!done) { c = CA.SampleLevel(S0, r2prjA(wa), 0).rgb; dd = 0.0; cls = 5; }\n"
    "  if ((((int)(prm.y + 0.5)) & 1) != 0) c = lerp(c, cls == 1 ? float3(0.1, 1, 0.1) : cls == 2 ? float3(1, 0.1, 0.1) : cls == 3 ? float3(1, 0.1, 1) : cls == 4 ? float3(0.1, 1, 1) : float3(1, 1, 0.1), 0.5);\n"   // 0.18.51 tint (afwdebug 1; audit 0619 note 5 / guide 14.2): green own image, red A, magenta A's background, cyan own static, yellow A at infinity; resolve 1's pixels keep resolve 1's tint
    "  return po(afwDisplay(c), dd); }\n"
#include "xrafw3.inc"   /* 0.18.53 N-AFW-2 resolve 3 (seedvs, seedps, ps3) */
    ;   // 0.18.36 a hole (stretch / B unwarped) marked for the background pyramid (afwpy)   // an sRGB target: hand it linear (the images hold gamma-encoded bytes); 0.18.12 rubric 3.3: any other format (10-bit UNORM) as it is
typedef HRESULT (WINAPI *FnCompileA)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO *, ID3DInclude *, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob **, ID3DBlob **);
// descriptor heap: [2 i] colour i, [2 i + 1] depth i (i < GV_TEXCOUNT), then the map's UAV, the map's SRV, the counters' UAV
enum : u32 { kMapUav = 2 * GV_TEXCOUNT, kMapSrv = 2 * GV_TEXCOUNT + 1, kCnt = 2 * GV_TEXCOUNT + 2, kEUav = 2 * GV_TEXCOUNT + 3, kESrv = 2 * GV_TEXCOUNT + 4, kOutSrv = 2 * GV_TEXCOUNT + 5, kOutDSrv = 2 * GV_TEXCOUNT + 7, kLaySrv = 2 * GV_TEXCOUNT + 9, kMvSrv = 2 * GV_TEXCOUNT + 15, kMTUav = 3 * GV_TEXCOUNT + 15, kMTSrv = 3 * GV_TEXCOUNT + 16, kMIUav = 3 * GV_TEXCOUNT + 17, kMISrv = 3 * GV_TEXCOUNT + 18, kPTUav = 3 * GV_TEXCOUNT + 19, kPTSrv = 3 * GV_TEXCOUNT + 20, kPDUav = 3 * GV_TEXCOUNT + 21, kPDSrv = 3 * GV_TEXCOUNT + 22, kTFUav = 3 * GV_TEXCOUNT + 23, kPyU0 = 3 * GV_TEXCOUNT + 24, kPyU1 = 3 * GV_TEXCOUNT + 25, kPyS0 = 3 * GV_TEXCOUNT + 26, kPyS1 = 3 * GV_TEXCOUNT + 27, kHSrv = 3 * GV_TEXCOUNT + 28, kS3A = 3 * GV_TEXCOUNT + 31, kS3B = 3 * GV_TEXCOUNT + 32, kHeap = 3 * GV_TEXCOUNT + 33 };   /* 0.18.53 resolve 3's two seed maps */   /* 0.18.43 nh: the hero layer's view per ring slot */   /* 0.18.34 + the temporal source's 8 x 8 tile flags */   /* 0.18.34 the pair warp's nearest-depth tiles (afwp) */   /* 0.18.32 W2: B's vectors per image, the temporal map and its index */   /* 0.18.27 + the two warp depths' views and, per ring slot, the other eye's layer colour / depth (afwl) */   /* + the two kept results (the identity check) */   /* 0.18.12 + the edge mask */
static D3D12_CPU_DESCRIPTOR_HANDLE cpuAt(u32 i) { D3D12_CPU_DESCRIPTOR_HANDLE h = srv->GetCPUDescriptorHandleForHeapStart(); h.ptr += (SIZE_T)i * srvStep; return h; }
// Never patch a descriptor used by an outstanding list. While the
// temporal maps are absent, bind two permanent typed null descriptors.
// Each temporal table is one descriptor wide. The tile UAV is bound
// only when all three resources exist.
enum : u32 { kNullTemporalUav=kHeap, kNullTemporalSrv=kHeap+1 };
static u32 temporalDescriptor(u32 i) {
    if(i>=kMTUav && i<=kMISrv && !mtT)
        return i==kMTUav || i==kMIUav ? kNullTemporalUav : kNullTemporalSrv;
    return i;
}
static void nullTemporalViews(){
    D3D12_UNORDERED_ACCESS_VIEW_DESC u{};u.Format=DXGI_FORMAT_R32_UINT;
    u.ViewDimension=D3D12_UAV_DIMENSION_TEXTURE2D;
    D3D12_SHADER_RESOURCE_VIEW_DESC s{};s.Format=DXGI_FORMAT_R32_UINT;
    s.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;s.Texture2D.MipLevels=1;
    s.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    dev->CreateUnorderedAccessView(nullptr,nullptr,&u,cpuAt(kNullTemporalUav));
    dev->CreateShaderResourceView(nullptr,&s,cpuAt(kNullTemporalSrv));
}
static D3D12_GPU_DESCRIPTOR_HANDLE gpuAt(u32 i) {
    D3D12_GPU_DESCRIPTOR_HANDLE h = srv->GetGPUDescriptorHandleForHeapStart();
    h.ptr += (UINT64)temporalDescriptor(i) * srvStep;
    return h;
}
static D3D12_CPU_DESCRIPTOR_HANDLE rtvAt(int e) { D3D12_CPU_DESCRIPTOR_HANDLE h = rtvH->GetCPUDescriptorHandleForHeapStart(); h.ptr += (SIZE_T)e * rtvStep; return h; }
static ID3D12Resource *buffer(D3D12_HEAP_TYPE ht, UINT64 n, D3D12_RESOURCE_STATES st, D3D12_RESOURCE_FLAGS fl) {
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = ht; D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; d.Width = n; d.Height = 1; d.DepthOrArraySize = 1; d.MipLevels = 1; d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR; d.Flags = fl;
    ID3D12Resource *r = nullptr; return SUCCEEDED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, st, nullptr, IID_PPV_ARGS(&r))) ? r : nullptr; }
static bool gpuIdle() { if (!queue || !ownFence) return false; const u64 v = ownNext++; if(FAILED(queue->Signal(ownFence,v))) return false; if(ownFence->GetCompletedValue()<v) { if(FAILED(ownFence->SetEventOnCompletion(v,ownEv))) return false; WaitForSingleObject(ownEv,1000); } return ownFence->GetCompletedValue()>=v && SUCCEEDED(dev->GetDeviceRemovedReason()); }
static bool srgbTarget(DXGI_FORMAT f) { return f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB || f == DXGI_FORMAT_B8G8R8X8_UNORM_SRGB; }   // 0.18.12 rubric 3.3
#include "afw_shader_cache.inc"
#include "afw_sm6_cache.inc"
// Paired SM6 programs 9..16 match the DXC jobs and the
// offline replay order. Each source family has its own verified table.
struct PresetPrograms {
    const char* name;
    D3D12_SHADER_BYTECODE slots[9]; // Paired 9..16, then optional common slot 3.
};
#include "afw_preset_cache.inc"
#include "afw_hdr_preset_cache.inc"
static_assert(sizeof(kPresetPrograms)/sizeof(*kPresetPrograms)==static_cast<unsigned>(afw_preset::Choice::Count));
static_assert(sizeof(kHdrPresetPrograms)/sizeof(*kHdrPresetPrograms)==static_cast<unsigned>(afw_preset::Choice::Count));
static const PresetPrograms* presetFor(bool wantR3, bool sm6, bool pqSource) {
    if (!wantR3 || !sm6) return nullptr;
    const auto i=static_cast<unsigned>(g_afwPreset);
    if (pqSource) return kHdrPresetBaseHash==kAfwSm6Hash ? &kHdrPresetPrograms[i] : nullptr;
    return kPresetBaseHash==kAfwSm6Hash ? &kPresetPrograms[i] : nullptr;
}
static uint64_t shaderSourceHash() {
    uint64_t h=14695981039346656037ull;
    for(size_t i=0;i<sizeof(kSrc)-1;i++){h^=(unsigned char)kSrc[i];h*=1099511628211ull;}
    return h;
}
// A verified menu prewarm can populate the root signature and PSOs before the
// first world image. No command list, queue, shared mapping or frame resources
// are touched here. The frame thread acquires worker completion before use.
static DXGI_FORMAT preparedFmt = DXGI_FORMAT_UNKNOWN;
// Converted HDR10 uses the same headset format as SDR. Key the pipeline set
// on the source and the target. Native-pair callers still use shared shaders.
static bool preparedPq=true, psoPq=true;
static bool prewarmTarget(DXGI_FORMAT target,bool pqSource) {
    // A direct HDR eye is the game's unconverted PQ image. A runtime
    // fallback to a different format must match a supported sRGB path.
    return srgbTarget(target) ||
           (pqSource && target==DXGI_FORMAT_R10G10B10A2_UNORM);
}
static bool preparePipelines(ID3D12Device* dev,DXGI_FORMAT rtFmt,bool active,long depthFlags,bool prewarm,bool pqSource=true) {
    const bool verified=shaderSourceHash()==kAfwSourceHash;
    if(prewarm && (!dev || !(depthFlags&2L) || !prewarmTarget(rtFmt,pqSource) || !verified))return false;
    if (psoR) { psoR->Release(); psoR = nullptr; }
    HMODULE dc = LoadLibraryW(L"d3dcompiler_47.dll"); FnCompileA comp = dc ? (FnCompileA)(void *)GetProcAddress(dc, "D3DCompile") : nullptr;
    if (!comp) { logf("AFW: d3dcompiler_47.dll not found -> off"); return false; }
    const char *ent[15] = {"vs", "ps", "clr", "splat", "dup", "emask", "ident", "tclr", "tsplat", "tidx", "hsplat", "ps2", "seedvs", "seedps", "ps3"}, *prof[15] = {"vs_5_0", "ps_5_0", "cs_5_0", "cs_5_0", "ps_5_0", "cs_5_0", "cs_5_0", "cs_5_0", "cs_5_0", "cs_5_0", "cs_5_0", "ps_5_0", "vs_5_0", "ps_5_0", "ps_5_0"}; ID3DBlob *bl[15] = {};   /* 0.18.53 + resolve 3 */   /* 0.18.49 + resolve 2 (ps2) */   /* 0.18.32 + the temporal passes; 0.18.43 + the hero layer's splat */
    using CreateBlob = HRESULT (WINAPI *)(SIZE_T,ID3DBlob**);
    auto createBlob=(CreateBlob)(void*)GetProcAddress(dc,"D3DCreateBlob");
    const bool cached=createBlob && verified;
    const u64 initStart=GetTickCount64();
    logf("AFW: preparing pipelines (%s, %s)",pqSource?"full color":"SDR source",cached?"verified build-time shaders":"source changed; runtime compilation fallback");
    for (int i = 0; i < 15; i++) { ID3DBlob *err = nullptr;
        if(cached && SUCCEEDED(createBlob(kAfwShaders[i].size,&bl[i]))) {
            memcpy(bl[i]->GetBufferPointer(),kAfwShaders[i].data,kAfwShaders[i].size);
            continue;
        }
        // A stale cache or failed blob allocation is not a reason to compile
        // on a menu. Normal initialization retains its source fallback.
        if(prewarm) { for(auto* b:bl) if(b)b->Release(); return false; }
        if (FAILED(comp(kSrc, sizeof kSrc - 1, "afw", nullptr, nullptr, ent[i], prof[i], (1u<<15), 0, &bl[i], &err))) {
            if (i >= 12) { logf("AFW: resolve 3 (%s) compile failed (%s) - afw_resolve 3 falls back to 1", ent[i], err ? (const char *)err->GetBufferPointer() : "?"); if (err) err->Release(); bl[i] = nullptr; continue; }   // 0.18.53: resolve 3 never takes the warp down
            if (i == 11) { logf("AFW: resolve 2 (ps2) compile failed (%s) - afw_resolve 2 falls back to 1", err ? (const char *)err->GetBufferPointer() : "?"); if (err) err->Release(); bl[i] = nullptr; continue; }   // 0.18.49: resolve 2 never takes the warp down
            logf("AFW: shader %s compile failed (%s) -> off", ent[i], err ? (const char *)err->GetBufferPointer() : "?"); if (err) err->Release(); for (auto *b : bl) if (b) b->Release(); return false; }
        if (err) err->Release(); }
    logf("AFW: shader bytecode ready in %llu ms",(unsigned long long)(GetTickCount64()-initStart));
    auto drop = [&] { for (auto *b : bl) if (b) b->Release(); };
    if (!rs) {
        D3D12_DESCRIPTOR_RANGE rg[16]{}; const D3D12_DESCRIPTOR_RANGE_TYPE ty[16] = {D3D12_DESCRIPTOR_RANGE_TYPE_SRV, D3D12_DESCRIPTOR_RANGE_TYPE_SRV, D3D12_DESCRIPTOR_RANGE_TYPE_SRV, D3D12_DESCRIPTOR_RANGE_TYPE_SRV, D3D12_DESCRIPTOR_RANGE_TYPE_UAV, D3D12_DESCRIPTOR_RANGE_TYPE_UAV, D3D12_DESCRIPTOR_RANGE_TYPE_SRV, D3D12_DESCRIPTOR_RANGE_TYPE_SRV, D3D12_DESCRIPTOR_RANGE_TYPE_UAV, D3D12_DESCRIPTOR_RANGE_TYPE_SRV, D3D12_DESCRIPTOR_RANGE_TYPE_SRV, D3D12_DESCRIPTOR_RANGE_TYPE_SRV, D3D12_DESCRIPTOR_RANGE_TYPE_UAV, D3D12_DESCRIPTOR_RANGE_TYPE_UAV, D3D12_DESCRIPTOR_RANGE_TYPE_SRV, D3D12_DESCRIPTOR_RANGE_TYPE_SRV};   /* 0.18.8 + t4: A's depth in the resolve; 0.18.12 + t5 / u1: the edge mask */
        const UINT reg[16] = {0, 1, 2, 3, 0, 2, 4, 5, 1, 6, 7, 8, 3, 4, 9, 10};   /* 0.18.53 tables 16 / 17: t9 / t10 resolve 3's seed maps */   /* 0.18.32 tables 11-15: t6 B's vectors, t7 / t8 the temporal map / index, u3 / u4 the same written */
        D3D12_ROOT_PARAMETER rp[18]{};
        rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; rp[0].Descriptor.ShaderRegister = 0; rp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
        rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; rp[1].Constants.ShaderRegister = 1; rp[1].Constants.Num32BitValues = 1; rp[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
        for (int i = 0; i < 16; i++) { rg[i].RangeType = ty[i]; rg[i].NumDescriptors = 1; rg[i].BaseShaderRegister = reg[i];
            rp[2 + i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; rp[2 + i].DescriptorTable.NumDescriptorRanges = 1; rp[2 + i].DescriptorTable.pDescriptorRanges = &rg[i]; rp[2 + i].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL; }
        D3D12_STATIC_SAMPLER_DESC ss{}; ss.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR; ss.AddressU = ss.AddressV = ss.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP; ss.MaxLOD = D3D12_FLOAT32_MAX; ss.ShaderRegister = 0; ss.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;   /* 0.18.10 ALL: the splat (compute) samples A's colour for the fire test - PIXEL only made its pipeline fail (0x80070057) */
        D3D12_ROOT_SIGNATURE_DESC rd{}; rd.NumParameters = 18; rd.pParameters = rp; rd.NumStaticSamplers = 1; rd.pStaticSamplers = &ss; ID3DBlob *sig = nullptr, *e2 = nullptr;
        if (FAILED(D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &e2)) || FAILED(dev->CreateRootSignature(0, sig->GetBufferPointer(), sig->GetBufferSize(), IID_PPV_ARGS(&rs)))) {
            logf("AFW: root signature failed (%s) -> off", e2 ? (const char *)e2->GetBufferPointer() : "?"); if (sig) sig->Release(); if (e2) e2->Release(); drop(); rs = nullptr; return false; }
        sig->Release(); }
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pd{}; pd.pRootSignature = rs; pd.VS = {bl[0]->GetBufferPointer(), bl[0]->GetBufferSize()}; pd.PS = {bl[1]->GetBufferPointer(), bl[1]->GetBufferSize()};
    pd.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL; pd.SampleMask = 0xFFFFFFFFu;
    pd.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; pd.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; pd.RasterizerState.DepthClipEnable = TRUE;
    pd.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; pd.NumRenderTargets = 2; pd.RTVFormats[0] = rtFmt; pd.RTVFormats[1] = DXGI_FORMAT_R32_FLOAT; pd.SampleDesc.Count = 1;
    pd.BlendState.RenderTarget[1].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    HRESULT hr = dev->CreateGraphicsPipelineState(&pd, IID_PPV_ARGS(&psoR));
    if (psoR2) { psoR2->Release(); psoR2 = nullptr; }
    if (SUCCEEDED(hr) && bl[11]) { D3D12_GRAPHICS_PIPELINE_STATE_DESC p3 = pd; p3.PS = {bl[11]->GetBufferPointer(), bl[11]->GetBufferSize()}; if (FAILED(dev->CreateGraphicsPipelineState(&p3, IID_PPV_ARGS(&psoR2)))) { psoR2 = nullptr; logf("AFW: resolve 2 pipeline failed - afw_resolve 2 falls back to 1"); } }   // 0.18.49
    // No extra source compilation on cache misses. Other modes never need this PSO.
    if (psoR3Guard) { psoR3Guard->Release(); psoR3Guard=nullptr; }
    if (psoR3Default) { psoR3Default->Release(); psoR3Default=nullptr; }
    if (psoR3Common) { psoR3Common->Release(); psoR3Common=nullptr; }
    if(psoUprightDrawn){psoUprightDrawn->Release();psoUprightDrawn=nullptr;}
    if(psoUprightStillDrawn){psoUprightStillDrawn->Release();psoUprightStillDrawn=nullptr;}
    if(psoUpright){psoUpright->Release();psoUpright=nullptr;}
    if(psoFree){psoFree->Release();psoFree=nullptr;}
    if(psoUprightStill){psoUprightStill->Release();psoUprightStill=nullptr;}
    if(psoDownBlade){psoDownBlade->Release();psoDownBlade=nullptr;}
    if(psoDownMove){psoDownMove->Release();psoDownMove=nullptr;}
    if(psoDownEmpty){psoDownEmpty->Release();psoDownEmpty=nullptr;}
    if(psoDownEmptyStill){psoDownEmptyStill->Release();psoDownEmptyStill=nullptr;}
    if(psoNoBlade){psoNoBlade->Release();psoNoBlade=nullptr;}
    if(psoUprightEmpty){psoUprightEmpty->Release();psoUprightEmpty=nullptr;}
    if(psoUprightEmptyStill){psoUprightEmptyStill->Release();psoUprightEmptyStill=nullptr;}
    if (psoR3) { psoR3->Release(); psoR3=nullptr; }
    if (psoS3) { psoS3->Release(); psoS3=nullptr; }
    if (SUCCEEDED(hr) && bl[12] && bl[13] && bl[14]) {   // 0.18.53 resolve 3: the compose (like psoR) and the seed pass (RGBA32F + D32, LESS, SV_Depth)
        // Only prepare DXIL for R3. All shader work is done offline,
        // so even a driver rejection needs no extra runtime compilation.
        const bool wantR3=afw_live::prepareDefaultShader(active,depthFlags);
        const bool canUse=afw_shader::eligible(cached,wantR3,kAfwSourceHash,kAfwSm6Hash);
        D3D12_FEATURE_DATA_SHADER_MODEL model{D3D_SHADER_MODEL_6_0};
        bool sm6=canUse && SUCCEEDED(dev->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL,
                     &model,sizeof(model))) && model.HighestShaderModel>=D3D_SHADER_MODEL_6_0;
        const bool hdrTarget=pqSource && prewarmTarget(rtFmt,true);
        const auto* preset=presetFor(wantR3 && (!pqSource || hdrTarget),sm6,pqSource);
        if(wantR3)logf("AFW: preset requested %s, paired programs %s (%s)",
            kPresetPrograms[static_cast<unsigned>(g_afwPreset)].name,
            preset?preset->name:"shared fallback",
            !sm6?"SM5":pqSource && !hdrTarget?"unsupported HDR target":!preset?"cache mismatch":
            !pqSource?"SDR SM6":srgbTarget(rtFmt)?"HDR10 to sRGB SM6":"HDR10 direct SM6");
        constexpr size_t sm6Count=sizeof(kAfwSm6)/sizeof(*kAfwSm6);
        static_assert(sm6Count==9 || sm6Count==11);
        const auto *sm6bin=kAfwSm6;
#ifdef GOTVR_AFW_SDR_SM6
        static_assert(sizeof(kAfwSdrSm6)/sizeof(*kAfwSdrSm6)==sm6Count);
        if(!pqSource)sm6bin=kAfwSdrSm6;
#endif
        auto makeR3=[&](unsigned index,D3D12_SHADER_BYTECODE original,ID3D12PipelineState **target) {
#ifdef GOTVR_AFW_SDR_SM5
            static_assert(sizeof(kAfwSdrShaders)/sizeof(*kAfwSdrShaders)==3);
            if(!pqSource && cached && index>=14 && index<=16) {
                const auto& s=kAfwSdrShaders[index-14];
                original={s.data,s.size};
            }
#endif
            return afw_shader::create(sm6,[&](bool fast) {
                D3D12_GRAPHICS_PIPELINE_STATE_DESC p4=pd;
                if(fast)p4.VS=kAfwSm6[0];
                p4.PS=fast?sm6bin[index-13]:original;
                if(fast && index==16 && preset && preset->slots[8].pShaderBytecode && preset->slots[8].BytecodeLength) {
                    const auto shared=p4.PS;
                    p4.PS=preset->slots[8];
                    const HRESULT trial=dev->CreateGraphicsPipelineState(&p4,IID_PPV_ARGS(target));
                    if(SUCCEEDED(trial) && *target) {
                        logf("AFW: common slot 3 uses %s (%s)",preset->name,pqSource?"HDR10":"SDR");
                        return true;
                    }
                    *target=nullptr;
                    p4.PS=shared;
                    logf("AFW: %s common slot 3 unavailable (0x%08lx), retrying shared SM6",preset->name,(unsigned long)trial);
                }
                const HRESULT result=dev->CreateGraphicsPipelineState(&p4,IID_PPV_ARGS(target));
                if(SUCCEEDED(result) && *target)return true;
                *target=nullptr;
                if(fast)logf("AFW: SM6 pipeline %u unavailable (0x%08lx), retrying SM5",index,(unsigned long)result);
                return false;
            });
        };
        makeR3(14,{bl[14]->GetBufferPointer(),bl[14]->GetBufferSize()},&psoR3);
        if (cached && psoR3 && wantR3 && sizeof(kAfwShaders)/sizeof(kAfwShaders[0])>=17) {
            if (!makeR3(15,{kAfwShaders[15].data,kAfwShaders[15].size},&psoR3Default)) {
                logf("AFW: optional masked pipeline unavailable, using general resolve 3");
            } else {
                // Skip quiet hand transfer only for the matching host policy.
                makeR3(16,{kAfwShaders[16].data,kAfwShaders[16].size},&psoR3Common);
                if constexpr(sizeof(kAfwShaders)/sizeof(kAfwShaders[0])>=18)
                    makeR3(17,{kAfwShaders[17].data,kAfwShaders[17].size},&psoR3Guard);
                if(sm6 && psoR3Common){
                    const auto optionalCode=[&](ID3D12PipelineState **target,D3D12_SHADER_BYTECODE code){
                        auto desc=pd;
                        desc.VS=kAfwSm6[0];desc.PS=code;
                        if(FAILED(dev->CreateGraphicsPipelineState(&desc,IID_PPV_ARGS(target))))*target=nullptr;
                    };
                    // The stock PQ cache has exact counterparts for slots 9 and 10
                    // only. A refused HDR-only PSO leaves its prior dispatch intact.
                    unsigned presetMask=0;
                    const auto paired=[&](ID3D12PipelineState **target,unsigned slot,D3D12_SHADER_BYTECODE stock){
                        if(preset){
                            optionalCode(target,preset->slots[slot-9]);
                            if(*target){presetMask|=1u<<(slot-9);return;}
                            logf("AFW: preset %s slot %u unavailable, using %s",preset->name,slot,
                                 stock.pShaderBytecode?"stock shader":"general fallback");
                        }
                        if(stock.pShaderBytecode)optionalCode(target,stock);
                    };
                    const auto optional=[&](ID3D12PipelineState **target,unsigned index){
                        if(index==9 || index==10)paired(target,index,sm6bin[index]);
                        else optionalCode(target,sm6bin[index]);
                    };
#ifdef GOTVR_AFW_SDR_DOWN
                    static_assert(sizeof(kAfwSdrDown)/sizeof(*kAfwSdrDown)==2);
                    if(!pqSource){
                        paired(&psoDownBlade,11,kAfwSdrDown[0]);
                        paired(&psoDownMove,12,kAfwSdrDown[1]);
                    }
#endif
                    // Preserve the general upright PSO whenever its empty
                    // counterpart is missing. Keep just one PSO per slot.
#ifdef GOTVR_AFW_SDR_UP_DRAWN
                    const bool drawnSet=!pqSource && sm6Count>=11;
                    if(drawnSet){
                        optional(&psoUprightEmpty,9);
                        optional(&psoUprightEmptyStill,10);
                        if(psoUprightEmpty)paired(&psoUprightDrawn,15,kAfwSdrUpDrawn[0]);
                        if(psoUprightEmptyStill)paired(&psoUprightStillDrawn,16,kAfwSdrUpDrawn[1]);
                    }
#else
                    constexpr bool drawnSet=false;
#endif
                    if(!psoUprightDrawn)optional(&psoUpright,5);
                    optional(&psoFree,6);
                    if(!psoUprightStillDrawn)optional(&psoUprightStill,7);
                    optional(&psoNoBlade,8);
                    if constexpr(sm6Count>=11){
                        if(!drawnSet){
                            optional(&psoUprightEmpty,9);
                            optional(&psoUprightEmptyStill,10);
                        }
                    }
#ifdef GOTVR_AFW_SDR_LOW_EMPTY
                    static_assert(sizeof(kAfwSdrLowEmpty)/sizeof(*kAfwSdrLowEmpty)==2);
                    if(!pqSource && psoNoBlade){
                        paired(&psoDownEmpty,13,kAfwSdrLowEmpty[0]);
                        paired(&psoDownEmptyStill,14,kAfwSdrLowEmpty[1]);
                    }
#endif
                    if(pqSource && preset){
                        paired(&psoDownBlade,11,{});
                        paired(&psoDownMove,12,{});
                        if(psoNoBlade){
                            paired(&psoDownEmpty,13,{});
                            paired(&psoDownEmptyStill,14,{});
                        }
                        // Keep stock PQ 5/7 for every nonmatching blade marker.
                        paired(&psoUprightDrawn,15,{});
                        paired(&psoUprightStillDrawn,16,{});
                        logf("AFW: HDR preset %s ready mask 0x%02x (slots 9..16, 0xff = all)",preset->name,presetMask);
                    }
                    logf("AFW: optional SM6 upright %d ungripped %d still %d noBlade %d uprightEmpty %d stillEmpty %d downBlade %d downMoving %d downEmpty %d downEmptyStill %d uprightDrawn %d stillDrawn %d",
                         int(psoUpright || psoUprightDrawn),int(psoFree!=nullptr),int(psoUprightStill || psoUprightStillDrawn),int(psoNoBlade!=nullptr),
                         int(psoUprightEmpty!=nullptr),int(psoUprightEmptyStill!=nullptr),
                         int(psoDownBlade!=nullptr),int(psoDownMove!=nullptr),
                         int(psoDownEmpty!=nullptr),int(psoDownEmptyStill!=nullptr),
                         int(psoUprightDrawn!=nullptr),int(psoUprightStillDrawn!=nullptr));
                }
                logf("AFW: masked pipeline ready (active %d, depth flags %ld, common %d, SM6 %d)",
                     (int)active,depthFlags,psoR3Common?1:0,(int)sm6);
            }
        }
        D3D12_GRAPHICS_PIPELINE_STATE_DESC p5 = pd; p5.VS = {bl[12]->GetBufferPointer(), bl[12]->GetBufferSize()}; p5.PS = {bl[13]->GetBufferPointer(), bl[13]->GetBufferSize()}; p5.NumRenderTargets = 1; p5.RTVFormats[0] = DXGI_FORMAT_R32G32B32A32_FLOAT; p5.RTVFormats[1] = DXGI_FORMAT_UNKNOWN; p5.BlendState.RenderTarget[1].RenderTargetWriteMask = 0;
        p5.DSVFormat = DXGI_FORMAT_D32_FLOAT; p5.DepthStencilState.DepthEnable = TRUE; p5.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL; p5.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        if (FAILED(dev->CreateGraphicsPipelineState(&p5, IID_PPV_ARGS(&psoS3)))) psoS3 = nullptr;
        if (!psoR3 || !psoS3) logf("AFW: resolve 3 pipelines failed (compose %s, seed %s) - afw_resolve 3 falls back to 1", psoR3 ? "ok" : "FAILED", psoS3 ? "ok" : "FAILED"); }
    if (SUCCEEDED(hr) && !psoDup) { D3D12_GRAPHICS_PIPELINE_STATE_DESC p2 = pd; p2.PS = {bl[4]->GetBufferPointer(), bl[4]->GetBufferSize()}; p2.NumRenderTargets = 1; p2.RTVFormats[0] = DXGI_FORMAT_R32_FLOAT; p2.RTVFormats[1] = DXGI_FORMAT_UNKNOWN; p2.BlendState.RenderTarget[1].RenderTargetWriteMask = 0; hr = dev->CreateGraphicsPipelineState(&p2, IID_PPV_ARGS(&psoDup)); }
    if (SUCCEEDED(hr) && !psoClr) { D3D12_COMPUTE_PIPELINE_STATE_DESC cd{}; cd.pRootSignature = rs; cd.CS = {bl[2]->GetBufferPointer(), bl[2]->GetBufferSize()}; hr = dev->CreateComputePipelineState(&cd, IID_PPV_ARGS(&psoClr)); }
    if (SUCCEEDED(hr) && !psoEm) { D3D12_COMPUTE_PIPELINE_STATE_DESC cd{}; cd.pRootSignature = rs; cd.CS = {bl[5]->GetBufferPointer(), bl[5]->GetBufferSize()}; hr = dev->CreateComputePipelineState(&cd, IID_PPV_ARGS(&psoEm)); }
    if (SUCCEEDED(hr) && !psoId) { D3D12_COMPUTE_PIPELINE_STATE_DESC cd{}; cd.pRootSignature = rs; cd.CS = {bl[6]->GetBufferPointer(), bl[6]->GetBufferSize()}; hr = dev->CreateComputePipelineState(&cd, IID_PPV_ARGS(&psoId)); }
    if (SUCCEEDED(hr) && !psoTClr) { D3D12_COMPUTE_PIPELINE_STATE_DESC cd{}; cd.pRootSignature = rs; cd.CS = {bl[7]->GetBufferPointer(), bl[7]->GetBufferSize()}; hr = dev->CreateComputePipelineState(&cd, IID_PPV_ARGS(&psoTClr)); }   // 0.18.32
    if (SUCCEEDED(hr) && !psoTSplat) { D3D12_COMPUTE_PIPELINE_STATE_DESC cd{}; cd.pRootSignature = rs; cd.CS = {bl[8]->GetBufferPointer(), bl[8]->GetBufferSize()}; hr = dev->CreateComputePipelineState(&cd, IID_PPV_ARGS(&psoTSplat)); }
    if (SUCCEEDED(hr) && !psoTIdx) { D3D12_COMPUTE_PIPELINE_STATE_DESC cd{}; cd.pRootSignature = rs; cd.CS = {bl[9]->GetBufferPointer(), bl[9]->GetBufferSize()}; hr = dev->CreateComputePipelineState(&cd, IID_PPV_ARGS(&psoTIdx)); }
    if (SUCCEEDED(hr) && !psoSplat) { D3D12_COMPUTE_PIPELINE_STATE_DESC cd{}; cd.pRootSignature = rs; cd.CS = {bl[3]->GetBufferPointer(), bl[3]->GetBufferSize()}; hr = dev->CreateComputePipelineState(&cd, IID_PPV_ARGS(&psoSplat)); }
    if (SUCCEEDED(hr) && !psoHSplat) { D3D12_COMPUTE_PIPELINE_STATE_DESC cd{}; cd.pRootSignature = rs; cd.CS = {bl[10]->GetBufferPointer(), bl[10]->GetBufferSize()}; if (FAILED(dev->CreateComputePipelineState(&cd, IID_PPV_ARGS(&psoHSplat)))) { psoHSplat = nullptr; logf("AFW: the hero layer's splat pipeline failed - native hands off"); } }   // 0.18.43 nh (its failure leaves the warp as it was)
    drop();
    if (FAILED(hr)) { logf("AFW: pipeline failed 0x%08lx -> off", (unsigned long)hr); if (psoR) psoR->Release(); psoR = nullptr; return false; }
    if(prewarm){preparedFmt=rtFmt;preparedPq=pqSource;}
    return true;
}
static bool init(DXGI_FORMAT rtFmt,bool pqSource=true) {
    const bool same=psoFmt==rtFmt && psoPq==pqSource;
    if(ready && same)return true;
    if(tried && same)return false;
    // A new color family can require a new PSO with exactly the same RTV.
    if(ready && !gpuIdle())return false;
    lastKey[0].ok=lastKey[1].ok=false;
    tried=true; psoFmt=rtFmt; psoPq=pqSource; ready=false;
    const bool prepared=preparedFmt!=DXGI_FORMAT_UNKNOWN && preparedFmt==rtFmt && preparedPq==pqSource;
    preparedFmt=DXGI_FORMAT_UNKNOWN;
    if(!prepared && !preparePipelines(dev,rtFmt,S && S->afwOn,S ? S->depthLayer : 0L,false,pqSource))return false;
    if (!srv) { D3D12_DESCRIPTOR_HEAP_DESC hd{}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV; hd.NumDescriptors = kNullTemporalSrv+1; hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        if (FAILED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&srv)))) { logf("AFW: descriptor heap failed -> off"); srv = nullptr; return false; }
        srvStep = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        nullTemporalViews(); }
    if (!rtvH) { D3D12_DESCRIPTOR_HEAP_DESC hd{}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; hd.NumDescriptors = 7;   /* 0.18.27 + the layer composite's two targets */
        if (FAILED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&rtvH)))) { logf("AFW: render target heap failed -> off"); rtvH = nullptr; return false; }
        rtvStep = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV); }
    if (!cnt) { cnt = buffer(D3D12_HEAP_TYPE_DEFAULT, 256, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
        if (cnt) { D3D12_UNORDERED_ACCESS_VIEW_DESC u{}; u.Format = DXGI_FORMAT_R32_UINT; u.ViewDimension = D3D12_UAV_DIMENSION_BUFFER; u.Buffer.NumElements = 24; dev->CreateUnorderedAccessView(cnt, nullptr, &u, cpuAt(kCnt)); } }
    for (int i = 0; i < 3; i++) if (!rb[i]) { rb[i] = buffer(D3D12_HEAP_TYPE_READBACK, 256, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_FLAG_NONE); void *p = nullptr; if (rb[i] && SUCCEEDED(rb[i]->Map(0, nullptr, &p))) rbPtr[i] = (u32 *)p; }
    for (int i = 0; i < 3; i++) if (!tsRb[i]) { tsRb[i] = buffer(D3D12_HEAP_TYPE_READBACK, 256, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_FLAG_NONE); void *p = nullptr; if (tsRb[i] && SUCCEEDED(tsRb[i]->Map(0, nullptr, &p))) tsPtr[i] = (u64 *)p; }
    if (!qh) { D3D12_QUERY_HEAP_DESC qd{}; qd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP; qd.Count = 3 * kListStamp + 3; if (FAILED(dev->CreateQueryHeap(&qd, IID_PPV_ARGS(&qh)))) qh = nullptr; if (queue) queue->GetTimestampFrequency(&tsFreq); }
    if (!cbuf) { cbuf = buffer(D3D12_HEAP_TYPE_UPLOAD, 3 * kCbSlot, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_FLAG_NONE); void *p = nullptr; if (cbuf && SUCCEEDED(cbuf->Map(0, nullptr, &p))) cbPtr = (uint8_t *)p; }
    if (!cnt || !cbPtr || !rbPtr[0] || !rbPtr[1] || !rbPtr[2]) { logf("AFW: buffers failed -> off"); return false; }
    ready = true; logf("AFW: per-pixel warp ready (target format %d - %s, GPU timing %s)", (int)rtFmt, srgbTarget(rtFmt) ? "sRGB: the warp writes linear, the target encodes" : "not sRGB: the warp writes the bytes as they are", qh && tsFreq ? "on" : "off"); return true; }
// the destination depth map (R32_UINT, the render's size, UNORDERED_ACCESS between warps) and the two kept results (the eye picture's size, COPY_SOURCE between warps)
static bool temporalPending=false;
static void resetTemporal(){
    if(mtT){mtT->Release();mtT=nullptr;}
    if(miT){miT->Release();miT=nullptr;}
    if(tfT){tfT->Release();tfT=nullptr;}
    tGen=0;temporalPending=false;
}
// Attempt once per target generation. Publish real views only after the
// whole group succeeds. No earlier list could have bound the new slots.
static void prepareTemporal(){
    temporalPending=false;
    D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;
    auto d=mapT->GetDesc();
    auto tiles=d;tiles.Width=(d.Width+7)/8;tiles.Height=(d.Height+7)/8;
    if(FAILED(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,nullptr,IID_PPV_ARGS(&mtT))) ||
       FAILED(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,nullptr,IID_PPV_ARGS(&miT))) ||
       FAILED(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&tiles,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,nullptr,IID_PPV_ARGS(&tfT)))){
        logf("AFW temporal: maps or tile flags %ux%u failed - the temporal source off",(unsigned)d.Width,d.Height);
        resetTemporal();return;
    }
    D3D12_UNORDERED_ACCESS_VIEW_DESC u{};u.Format=DXGI_FORMAT_R32_UINT;
    u.ViewDimension=D3D12_UAV_DIMENSION_TEXTURE2D;
    D3D12_SHADER_RESOURCE_VIEW_DESC s{};s.Format=DXGI_FORMAT_R32_UINT;
    s.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;s.Texture2D.MipLevels=1;
    s.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    dev->CreateUnorderedAccessView(mtT,nullptr,&u,cpuAt(kMTUav));
    dev->CreateShaderResourceView(mtT,&s,cpuAt(kMTSrv));
    dev->CreateUnorderedAccessView(miT,nullptr,&u,cpuAt(kMIUav));
    dev->CreateShaderResourceView(miT,&s,cpuAt(kMISrv));
    dev->CreateUnorderedAccessView(tfT,nullptr,&u,cpuAt(kTFUav));
}
static bool temporalReady(bool use){
    if(!use)return false;
    if(temporalPending)prepareTemporal();
    return mtT && miT && tfT;
}
static bool targets(u32 w, u32 h, u32 W, u32 H,bool deferTemporal=false) {
    // The runtime may pick a new color format at unchanged dimensions.
    // Record the actual output allocation only after the rebuild succeeds.
    static DXGI_FORMAT targetFmt=DXGI_FORMAT_UNKNOWN;
    if (targetFmt==psoFmt && mapT && emT && mapW == w && mapH == h && outT[0] && outD[0] && outN && outW == W && outH == H) return true;
    if(!gpuIdle()) return false;   // a size changed: nothing in flight may still use the old ones
    if (mapT) { mapT->Release(); mapT = nullptr; } if (emT) { emT->Release(); emT = nullptr; } emLast = EmKey{}; for (auto &o : outT) if (o) { o->Release(); o = nullptr; } for (auto &o : outD) if (o) { o->Release(); o = nullptr; } if (outN) { outN->Release(); outN = nullptr; } lastKey[0].ok = lastKey[1].ok = false; outNTex = -1;
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = DXGI_FORMAT_R32_UINT; d.SampleDesc.Count = 1; d.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, nullptr, IID_PPV_ARGS(&mapT)))) { mapT = nullptr; logf("AFW: depth map %ux%u failed -> off", w, h); return false; }
    D3D12_UNORDERED_ACCESS_VIEW_DESC u{}; u.Format = DXGI_FORMAT_R32_UINT; u.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D; dev->CreateUnorderedAccessView(mapT, nullptr, &u, cpuAt(kMapUav));
    D3D12_SHADER_RESOURCE_VIEW_DESC s{}; s.Format = DXGI_FORMAT_R32_UINT; s.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; s.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; s.Texture2D.MipLevels = 1; dev->CreateShaderResourceView(mapT, &s, cpuAt(kMapSrv));
    {   // 0.18.12 the edge mask (R32_UINT, A's size = the map's; UNORDERED_ACCESS between warps)
        D3D12_RESOURCE_DESC ed = d; ed.Format = DXGI_FORMAT_R32_UINT;
        if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &ed, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, nullptr, IID_PPV_ARGS(&emT)))) { emT = nullptr; logf("AFW: edge mask %ux%u failed -> off", w, h); return false; }
        D3D12_UNORDERED_ACCESS_VIEW_DESC eu{}; eu.Format = DXGI_FORMAT_R32_UINT; eu.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D; dev->CreateUnorderedAccessView(emT, nullptr, &eu, cpuAt(kEUav));
        D3D12_SHADER_RESOURCE_VIEW_DESC es = s; es.Format = DXGI_FORMAT_R32_UINT; dev->CreateShaderResourceView(emT, &es, cpuAt(kESrv)); }
    // R3 reads no temporal map. A fallback requiring temporal motion
    // activates the original maps before recording its first dispatch.
    resetTemporal();temporalPending=deferTemporal;
    if(!temporalPending)prepareTemporal();
    D3D12_RESOURCE_DESC o = d; o.Width = W; o.Height = H; o.Format = psoFmt; o.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    for (int e = 0; e < 2; e++) {
        if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &o, D3D12_RESOURCE_STATE_COPY_SOURCE, nullptr, IID_PPV_ARGS(&outT[e])))) { outT[e] = nullptr; logf("AFW: result image %ux%u failed -> off", W, H); return false; }
        D3D12_RENDER_TARGET_VIEW_DESC rv{}; rv.Format = psoFmt; rv.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D; dev->CreateRenderTargetView(outT[e], &rv, rtvAt(e));
        D3D12_SHADER_RESOURCE_VIEW_DESC ov{}; ov.Format = psoFmt; ov.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; ov.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; ov.Texture2D.MipLevels = 1; dev->CreateShaderResourceView(outT[e], &ov, cpuAt(kOutSrv + (u32)e)); }
    D3D12_RESOURCE_DESC od = o; od.Format = DXGI_FORMAT_R32_FLOAT;   // the depths (copied whole into the D32 depth swapchain images, the same size)
    for (int i = 0; i < 3; i++) { ID3D12Resource *&t = i < 2 ? outD[i] : outN;
        if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &od, D3D12_RESOURCE_STATE_COPY_SOURCE, nullptr, IID_PPV_ARGS(&t)))) { t = nullptr; logf("AFW: depth result %ux%u failed -> off", W, H); return false; }
        D3D12_RENDER_TARGET_VIEW_DESC rv{}; rv.Format = DXGI_FORMAT_R32_FLOAT; rv.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D; dev->CreateRenderTargetView(t, &rv, rtvAt(2 + i));
        if (i < 2) { D3D12_SHADER_RESOURCE_VIEW_DESC dv{}; dv.Format = DXGI_FORMAT_R32_FLOAT; dv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; dv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; dv.Texture2D.MipLevels = 1; dev->CreateShaderResourceView(t, &dv, cpuAt(kOutDSrv + (u32)i)); } }   // 0.18.27 the layer composite reads the warp's depth
    for (auto &t : compT) if (t) { t->Release(); t = nullptr; }   // 0.18.27 the layer composite's targets (made when first used)
    targetFmt=psoFmt;
    mapW = w; mapH = h; outW = W; outH = H; return true; }
// the SRV pair (colour i, depth i) for every image of this generation
static void views(LONG gen, ID3D12Resource *const *colour, ID3D12Resource *const *depth, DXGI_FORMAT cf, ID3D12Resource *const *mv = nullptr) {
    if (srvGen == gen) return; srvGen = gen;
    for (int i = 0; i < GV_TEXCOUNT; i++) {
        D3D12_SHADER_RESOURCE_VIEW_DESC c{}; c.Format = cf; c.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; c.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; c.Texture2D.MipLevels = 1;
        if (colour[i]) dev->CreateShaderResourceView(colour[i], &c, cpuAt(2 * i));
        D3D12_SHADER_RESOURCE_VIEW_DESC d = c; d.Format = DXGI_FORMAT_R32_FLOAT;
        if (depth[i]) dev->CreateShaderResourceView(depth[i], &d, cpuAt(2 * i + 1));
        D3D12_SHADER_RESOURCE_VIEW_DESC v = c; v.Format = DXGI_FORMAT_R16G16_FLOAT; if (mv && mv[i]) dev->CreateShaderResourceView(mv[i], &v, cpuAt(kMvSrv + i)); else if (depth[i]) dev->CreateShaderResourceView(depth[i], &d, cpuAt(kMvSrv + i)); } }   // 0.18.32 (a depth stand-in keeps the table valid; never read without vectors)
// 0.18.53 N-AFW-2 resolve 3: the two seed maps (RGBA32F at half the output size) and their depth buffer - created when the output size is first
// seen or changes (audit 1705 note 13: never per frame), the beat line's counters (refusal reasons, 1-in-256 pixel classes)
namespace r3 { static ID3D12Resource *seed[2] = {}, *dsT = nullptr; static ID3D12DescriptorHeap *rtv = nullptr, *dsv = nullptr; static u32 rtvSz = 0, sW = 0, sH = 0; static bool failed = false;
// Created only by the render thread with the first R3 targets. One
// immutable upload serves all eyes, frame slots, sizes and grid steps.
// Hold the resource for device lifetime, including across swapchain rebuilds.
struct SeedRows {
    ID3D12Resource* resource=nullptr;
    D3D12_INDEX_BUFFER_VIEW view{};
    bool indexedShader=true; // Offline A/B can temporarily bind a legacy VS.
    SeedRows()=default;
    SeedRows(const SeedRows&)=delete;
    SeedRows& operator=(const SeedRows&)=delete;
    ~SeedRows() { if(resource)resource->Release(); }
    bool init() {
        if(resource)return true;
        auto* upload=buffer(D3D12_HEAP_TYPE_UPLOAD,afw_seed_row::byteSize,
                            D3D12_RESOURCE_STATE_GENERIC_READ,D3D12_RESOURCE_FLAG_NONE);
        if(!upload)return false;
        void* data=nullptr;
        const D3D12_RANGE noRead{};
        if(FAILED(upload->Map(0,&noRead,&data)) || !data) {
            upload->Release();
            return false;
        }
        afw_seed_row::fill(static_cast<uint16_t*>(data));
        upload->Unmap(0,nullptr);
        view={upload->GetGPUVirtualAddress(),afw_seed_row::byteSize,DXGI_FORMAT_R16_UINT};
        if(!view.BufferLocation) { upload->Release();return false; }
        resource=upload;
        return true;
    }
};
static SeedRows seedRows;
static u64 seedSerial=0;
static u64 nDefault=0,nCommon=0;
// Count the optional PSO actually selected. A refused pipeline stays in
// the common total. Cached presentations do not enter this selection.
static u64 nDownBlade=0,nDownMove=0;
static u64 nDownEmpty=0,nDownEmptyStill=0;
static u64 nFastUpright=0,nFastUprightStill=0,nFastFree=0,nFastNoBlade=0,nFastUprightEmpty=0,nFastUprightEmptyStill=0;
static u64 nStill=0, nMaterial=0; static u64 nDraw = 0, nMaskUnknown = 0, nNoB = 0, nNoRebase = 0, nNoPso = 0, nNoTargets = 0, cls[8] = {}, why[3] = {}, layPx = 0, fgOut = 0, none = 0;   /* 0.18.60 none: class 7 with no candidate (black) */   /* 0.18.57 R3-3: sampled pixels on the native layer's own texel (resolve 1's answer); fresh / held hand texels refused outside the layer */   /* 0.18.56 why: a held world candidate not taken by rule 3 - none within tolerance, stale, the fresh one nearer */ static int rebase = -1;
static bool targets(u32 W, u32 H) { const u32 w = W / 2, h = H / 2; if (w == sW && h == sH && seed[0] && seed[1] && dsT) return true; if (failed && w == sW && h == sH) return false;
    if(!gpuIdle()) return false;
    ++seedSerial;
    for (auto *&r : seed) if (r) { r->Release(); r = nullptr; } if (dsT) { dsT->Release(); dsT = nullptr; } sW = w; sH = h; failed = true; if (!w || !h) return false;
    if (!rtv) { D3D12_DESCRIPTOR_HEAP_DESC hd{}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; hd.NumDescriptors = 2; if (FAILED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&rtv)))) { rtv = nullptr; return false; } rtvSz = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV); }
    if (!dsv) { D3D12_DESCRIPTOR_HEAP_DESC hd{}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV; hd.NumDescriptors = 1; if (FAILED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&dsv)))) { dsv = nullptr; return false; } }
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = 1; d.SampleDesc.Count = 1;
    d.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; d.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET; D3D12_CLEAR_VALUE cv{}; cv.Format = d.Format;
    for (int i = 0; i < 2; i++) { if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &cv, IID_PPV_ARGS(&seed[i])))) { seed[i] = nullptr; return false; }
        D3D12_CPU_DESCRIPTOR_HANDLE h = rtv->GetCPUDescriptorHandleForHeapStart(); h.ptr += (SIZE_T)i * rtvSz; dev->CreateRenderTargetView(seed[i], nullptr, h); dev->CreateShaderResourceView(seed[i], nullptr, cpuAt(i ? kS3B : kS3A)); }
    D3D12_RESOURCE_DESC dd = d; dd.Format = DXGI_FORMAT_D32_FLOAT; dd.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL; D3D12_CLEAR_VALUE dc{}; dc.Format = dd.Format; dc.DepthStencil.Depth = 1.0f;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &dd, D3D12_RESOURCE_STATE_DEPTH_WRITE, &dc, IID_PPV_ARGS(&dsT)))) { dsT = nullptr; return false; } dev->CreateDepthStencilView(dsT, nullptr, dsv->GetCPUDescriptorHandleForHeapStart());
    const bool indexed=seedRows.init();
    failed = false; logf("AFW: resolve 3 seed maps %ux%u (RGBA32F x 2 + D32) for the output %ux%u, %s rows",
                         w, h, W, H, indexed?"indexed":"procedural"); return true; }
}   // namespace r3
// this ring slot's counters and GPU time from its last warp (the host waited for the slot's fence in beginCl)
static void collect(int slot, int w) { // 0 synthesis, 1 left self, 2 right self
    if (slot < 0 || slot > 2 || w < 0 || w >= kWarpKinds) return;
    if (rbUsed[slot][w] && rbPtr[slot]) { rbUsed[slot][w] = false; const u32 *r = rbPtr[slot] + countOffset(w)/sizeof(u32); for (int i = 0; i < 5; i++) pxCnt[i] += r[i]; idN += r[5]; idOk += r[6]; nSpeck += r[7]; if (w == 0) for (int i = 0; i < 8; i++) r3::cls[i] += rbPtr[slot][16 + i]; if (w == 0) for (int i = 0; i < 3; i++) r3::why[i] += rbPtr[slot][24 + i]; if (w == 0) { r3::layPx += rbPtr[slot][27]; r3::fgOut += rbPtr[slot][28]; r3::none += rbPtr[slot][29];r3::nStill+=rbPtr[slot][30];r3::nMaterial+=rbPtr[slot][31]; } }   /* 0.18.53 resolve 3's classes */
    if (tsUsed[slot][w] && tsPtr[slot]) { tsUsed[slot][w] = false; const u64 *t = tsPtr[slot] + w * kTs; const u64 t0 = t[0], t1 = t[kTs - 1]; if (t1 > t0 && t1 - t0 < 1000000000ull) { gpuTicks += t1 - t0; gpuN++; if (t1 - t0 > gpuMaxT) gpuMaxT = t1 - t0;
        bool mono = true; for (u32 i = 1; i < kTs; i++) mono &= t[i] >= t[i - 1]; if (mono) { if(!w && repeatTiming[slot]<3)repeatStats.time[repeatTiming[slot]].add(t,kTs); const int bk = phBucket[slot][w]; for (u32 i = 0; i + 1 < kTs; i++) phT[bk][i] += t[i + 1] - t[i]; phN[bk]++; } } } }
// 0.18.14 (docs/AFW_MASTER_PLAN.md Phase 3 gate: < 0.5 ms): where the warp's time goes - per phase in ms, the other eye's warp and the late warp apart
static void phaseMs(int w, double *o) { const u64 n = phN[w]; for (int i = 0; i < 7; i++) { o[i] = n && tsFreq ? 1000.0 * (double)phT[w][i] / (double)tsFreq / (double)n : 0.0; phT[w][i] = 0; } phN[w] = 0; }
static double gpuMsMax() { const u64 m = gpuMaxT; gpuMaxT = 0; return tsFreq ? 1000.0 * (double)m / (double)tsFreq : 0.0; }   // 0.18.12 the slowest warp since the last call (rubric H1)
static double gpuMsAvg(u64 &t0, u64 &n0) { const u64 dt = gpuTicks - t0, dn = gpuN - n0; t0 = gpuTicks; n0 = gpuN; return dn && tsFreq ? 1000.0 * (double)dt / (double)tsFreq / (double)dn : 0.0; }
struct HSrc { ID3D12Resource *tex = nullptr; Cam cam{}; };   // 0.18.43 nh: eye B's hero layer (the game's native depth of Jin / what he holds for this eye, its game camera)
struct Src { int tex = -1; u64 fence = 0; ID3D12Resource *colour = nullptr, *depth = nullptr; Cam cam{}; ID3D12Resource *mv = nullptr; float tfwd = 0.0f; float rasterUV[2]{}; bool coverBit = false; u32 barRows = 0; bool fineMotion=false, sceneMotion=false; };   // 0.18.32 W2: mv = this image's motion vectors (B only), tfwd = ticks forward / their span
struct WarpTrace {Src a,b;GvPose dst{};float dfov[4]{};int requested=0,actual=0;bool called=false,success=false,reused=false;};
static WarpTrace trace[2];

// the other eye `e` into its swapchain image (`img`, RENDER_TARGET state, W x H): a = the other eye's newest image (required), b = this eye's own
// last image (optional: tex < 0). Colour / depth images are in COMMON on entry and on return. The result is kept per eye: while neither source
// nor the pose changed it is only copied again.
static bool capFixedActor[2];
static u32 capOwnership[2]; static float capK[2][kConsts]; static bool capKOk[2];   // 0.18.28 (docs/AFW_TEMPORAL.md Phase 0) the constants of eye e's last computed warp - the capture saves them with its images
static bool katanaHeld = false;   // 0.18.12 the host sets it each frame (GvShared::swordHeldMs under 250 ms old)
// ---- 0.18.36 afwpy: the background-only hole pyramid (research: Schollmeyer et al. 2017 "Efficient Hybrid Image Warping", FSR 3's inpainting pyramid,
// GFFE's background collection; scored first in afwref.h pyrFill on the owner's W2 capture: all -3.5 / -2.6 %, edge -0.6 / -3.5 %, near not worse).
// The resolve marks what is still a hole (a stretch or B unwarped) with alpha 0; 7 levels, each the average of the children that are trusted and not
// nearer than their block's mean depth (the near side never spreads into a gap), packed in two R32_UINT atlases (SM5 typed UAV loads are 32-bit only):
// Q0 = half r | half g << 16, Q1 = half b | the depth's top 16 bits, 0xFFFFFFFF = empty. One full-screen pass blends the finest covering level in where
// the destination's alpha is 0 (INV_DEST_ALPHA / DEST_ALPHA): every other pixel is left as it is. afw_hole_pyramid (gotvr.ini, default 1)
static const char kPyrSrc[] =
    "cbuffer K : register(b0) { float4 aP, aR0, aR1, aR2, aT, bP, bR0, bR1, bR2, bT, dP, dR0, dR1, dR2, dT, sz, sz2, prm; };\n"
    "cbuffer W : register(b1) { uint which; };\n"
    "Texture2D<float4> OC : register(t0); Texture2D<float> OD : register(t1); RWTexture2D<uint> P0 : register(u3); RWTexture2D<uint> P1 : register(u4);\n"
    "Texture2D<uint> S0 : register(t7); Texture2D<uint> S1 : register(t8);\n"
    "int2 pS(int l) { int2 z = int2(sz.xy); return (z + (1 << l) - 1) >> l; }\n"
    "int2 pO(int l) { int y = 0; [loop] for (int k = 2; k < l; k++) y += pS(k).y; return l == 1 ? int2(0, 0) : int2(pS(1).x, y); }\n"
    "[numthreads(8, 8, 1)] void pyb(uint3 id : SV_DispatchThreadID) { int l = (int)which; int2 s = pS(l); if (any(int2(id.xy) >= s)) return;\n"
    "  float3 cc[4]; float dc[4]; bool vc[4]; float dm = 0.0; int n = 0;\n"
    "  [unroll] for (int j = 0; j < 4; j++) { int2 a = int2(id.xy) * 2 + int2(j & 1, j >> 1); cc[j] = float3(0, 0, 0); dc[j] = 0.0; vc[j] = false;\n"
    "    if (l == 1) { if (all(a < int2(sz.xy))) { float4 c = OC.Load(int3(a, 0)); vc[j] = c.a > 0.5; cc[j] = c.rgb; dc[j] = OD.Load(int3(a, 0)); } }\n"
    "    else if (all(a < pS(l - 1))) { uint q0 = P0[pO(l - 1) + a]; if (q0 != 0xFFFFFFFFu) { uint q1 = P1[pO(l - 1) + a]; vc[j] = true; cc[j] = float3(f16tof32(q0 & 0xFFFFu), f16tof32(q0 >> 16), f16tof32(q1 & 0xFFFFu)); dc[j] = asfloat(q1 & 0xFFFF0000u); } }\n"
    "    if (vc[j]) { dm += dc[j]; n++; } }\n"
    "  int2 o = pO(l) + int2(id.xy); if (n == 0) { P0[o] = 0xFFFFFFFFu; P1[o] = 0u; return; } dm /= (float)n;\n"
    "  float3 cs = float3(0, 0, 0); float ds = 0.0; int m = 0; [unroll] for (int j2 = 0; j2 < 4; j2++) if (vc[j2] && !(dc[j2] > dm * 1.001 + 1e-12)) { cs += cc[j2]; ds += dc[j2]; m++; }\n"   // reversed-Z: larger = nearer - only the far side
    "  if (m == 0) { P0[o] = 0xFFFFFFFFu; P1[o] = 0u; return; } float3 c = cs / (float)m; float d = ds / (float)m;\n"
    "  P0[o] = f32tof16(c.r) | (f32tof16(c.g) << 16); P1[o] = f32tof16(c.b) | (asuint(d) & 0xFFFF0000u); }\n"
    "float4 pvs(uint id : SV_VertexID) : SV_Position { float2 p = float2((id << 1) & 2, id & 2); return float4(p * float2(2, -2) + float2(-1, 1), 0, 1); }\n"
    "float4 pyf(float4 pos : SV_Position) : SV_Target { int2 x = int2(pos.xy);\n"
    "  [loop] for (int l = 1; l <= 7; l++) { int2 b = min(x >> l, pS(l) - 1); uint q0 = S0.Load(int3(pO(l) + b, 0)); if (q0 != 0xFFFFFFFFu) { uint q1 = S1.Load(int3(pO(l) + b, 0)); float3 pc = float3(f16tof32(q0 & 0xFFFFu), f16tof32(q0 >> 16), f16tof32(q1 & 0xFFFFu)); return float4(pc, 1.0); } }\n"
    "  discard; return float4(0, 0, 0, 0); }\n"
    // 0.18.37 (afwref edgeAA): a pixel on a depth discontinuity of the result (3 x 3 range over 1.5 x) takes its 3 x 3 mean - the warped silhouettes are
    // hard (a texel won whole, the nearest texel at an edge) where the native image's are anti-aliased; the image border is left as it is
    "float4 eaa(float4 pos : SV_Position) : SV_Target { int2 x = int2(pos.xy); float4 c0 = OC.Load(int3(x, 0)); if (any(x < int2(1, 1)) || any(x > int2(sz.xy) - 2)) return c0;\n"
    "  float lo = 1e30, hi = 0.0; [unroll] for (int oy = -1; oy <= 1; oy++) [unroll] for (int ox = -1; ox <= 1; ox++) { float d = OD.Load(int3(x + int2(ox, oy), 0)); lo = min(lo, d); hi = max(hi, d); }\n"
    "  if (!(hi > max(lo, 1e-7) * 1.5)) return c0; float3 m = float3(0, 0, 0); [unroll] for (int oy2 = -1; oy2 <= 1; oy2++) [unroll] for (int ox2 = -1; ox2 <= 1; ox2++) m += OC.Load(int3(x + int2(ox2, oy2), 0)).rgb;\n"
    "  return float4(c0.rgb + 1.0 * (m / 9.0 - c0.rgb), c0.a); }\n";
namespace afwpy {
static ID3D12PipelineState *psoA = nullptr; static ID3D12Resource *aaS = nullptr; static ID3D12DescriptorHeap *aaRtv = nullptr; static u32 aW = 0, aH = 0; static bool aTried = false; static DXGI_FORMAT aFmt = DXGI_FORMAT_UNKNOWN; static u64 nAA = 0;   // 0.18.37 the edge anti-aliasing
static ID3D12PipelineState *psoB = nullptr, *psoF = nullptr; static bool tried = false; static DXGI_FORMAT fmt = DXGI_FORMAT_UNKNOWN; static ID3D12Resource *q0 = nullptr, *q1 = nullptr; static u32 qW = 0, qH = 0; static u64 nRuns = 0;
static u32 lsz(u32 v, int l) { return (v + (1u << l) - 1) >> l; }
static bool ready(u32 W, u32 H) {
    if (!dev || !rs || !srv) return false;
    if (!(psoB && psoF && fmt == psoFmt)) { if (tried && fmt == psoFmt) return false; tried = true; fmt = psoFmt; if (psoB) { psoB->Release(); psoB = nullptr; } if (psoF) { psoF->Release(); psoF = nullptr; }
        HMODULE dc = LoadLibraryW(L"d3dcompiler_47.dll"); FnCompileA comp = dc ? (FnCompileA)(void *)GetProcAddress(dc, "D3DCompile") : nullptr; if (!comp) return false;
        ID3DBlob *bb = nullptr, *bv = nullptr, *bp = nullptr, *er = nullptr; HRESULT hr = comp(kPyrSrc, sizeof kPyrSrc - 1, "afwpy", nullptr, nullptr, "pyb", "cs_5_0", 0, 0, &bb, &er);
        if (SUCCEEDED(hr)) { if (er) { er->Release(); er = nullptr; } hr = comp(kPyrSrc, sizeof kPyrSrc - 1, "afwpy", nullptr, nullptr, "pvs", "vs_5_0", 0, 0, &bv, &er); }
        if (SUCCEEDED(hr)) { if (er) { er->Release(); er = nullptr; } hr = comp(kPyrSrc, sizeof kPyrSrc - 1, "afwpy", nullptr, nullptr, "pyf", "ps_5_0", 0, 0, &bp, &er); }
        if (FAILED(hr)) { logf("AFW hole pyramid: shader failed (%s) -> off", er ? (const char *)er->GetBufferPointer() : "?"); if (er) er->Release(); if (bb) bb->Release(); if (bv) bv->Release(); if (bp) bp->Release(); return false; }
        if (er) er->Release();
        D3D12_COMPUTE_PIPELINE_STATE_DESC cd{}; cd.pRootSignature = rs; cd.CS = {bb->GetBufferPointer(), bb->GetBufferSize()}; hr = dev->CreateComputePipelineState(&cd, IID_PPV_ARGS(&psoB));
        D3D12_GRAPHICS_PIPELINE_STATE_DESC pd{}; pd.pRootSignature = rs; pd.VS = {bv->GetBufferPointer(), bv->GetBufferSize()}; pd.PS = {bp->GetBufferPointer(), bp->GetBufferSize()};
        D3D12_RENDER_TARGET_BLEND_DESC &bt = pd.BlendState.RenderTarget[0]; bt.BlendEnable = TRUE; bt.SrcBlend = D3D12_BLEND_INV_DEST_ALPHA; bt.DestBlend = D3D12_BLEND_DEST_ALPHA; bt.BlendOp = D3D12_BLEND_OP_ADD;
        bt.SrcBlendAlpha = D3D12_BLEND_INV_DEST_ALPHA; bt.DestBlendAlpha = D3D12_BLEND_DEST_ALPHA; bt.BlendOpAlpha = D3D12_BLEND_OP_ADD; bt.LogicOp = D3D12_LOGIC_OP_NOOP; bt.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        pd.SampleMask = 0xFFFFFFFFu; pd.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; pd.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; pd.RasterizerState.DepthClipEnable = TRUE;
        pd.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; pd.NumRenderTargets = 1; pd.RTVFormats[0] = psoFmt; pd.SampleDesc.Count = 1;
        if (SUCCEEDED(hr)) hr = dev->CreateGraphicsPipelineState(&pd, IID_PPV_ARGS(&psoF));
        bb->Release(); bv->Release(); bp->Release();
        if (FAILED(hr)) { logf("AFW hole pyramid: pipelines failed 0x%08lx -> off", (unsigned long)hr); if (psoB) psoB->Release(); if (psoF) psoF->Release(); psoB = psoF = nullptr; return false; }
        logf("AFW hole pyramid: ready (7 background-only levels, afw_hole_pyramid)"); }
    if (q0 && q1 && qW == W && qH == H) return true;
    if(!gpuIdle()) return false; if (q0) { q0->Release(); q0 = nullptr; } if (q1) { q1->Release(); q1 = nullptr; }
    u32 hs = 0; for (int l = 2; l <= 7; l++) hs += lsz(H, l);
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = lsz(W, 1) + lsz(W, 2); d.Height = std::max(lsz(H, 1), hs); d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = DXGI_FORMAT_R32_UINT; d.SampleDesc.Count = 1; d.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, nullptr, IID_PPV_ARGS(&q0))) || FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, nullptr, IID_PPV_ARGS(&q1)))) { if (q0) q0->Release(); q0 = nullptr; q1 = nullptr; logf("AFW hole pyramid: atlas failed -> off"); return false; }
    D3D12_UNORDERED_ACCESS_VIEW_DESC u{}; u.Format = DXGI_FORMAT_R32_UINT; u.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D; D3D12_SHADER_RESOURCE_VIEW_DESC v{}; v.Format = DXGI_FORMAT_R32_UINT; v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; v.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; v.Texture2D.MipLevels = 1;
    dev->CreateUnorderedAccessView(q0, nullptr, &u, cpuAt(kPyU0)); dev->CreateUnorderedAccessView(q1, nullptr, &u, cpuAt(kPyU1)); dev->CreateShaderResourceView(q0, &v, cpuAt(kPyS0)); dev->CreateShaderResourceView(q1, &v, cpuAt(kPyS1)); qW = W; qH = H; return true; }
static bool aaReady(u32 W, u32 H) {
    if (!dev || !rs || !srv) return false;
    if (!(psoA && aFmt == psoFmt)) { if (aTried && aFmt == psoFmt) return false; aTried = true; aFmt = psoFmt; if (psoA) { psoA->Release(); psoA = nullptr; }
        HMODULE dc = LoadLibraryW(L"d3dcompiler_47.dll"); FnCompileA comp = dc ? (FnCompileA)(void *)GetProcAddress(dc, "D3DCompile") : nullptr; if (!comp) return false;
        ID3DBlob *bv = nullptr, *bp = nullptr, *er = nullptr; HRESULT hr = comp(kPyrSrc, sizeof kPyrSrc - 1, "afwpy", nullptr, nullptr, "pvs", "vs_5_0", 0, 0, &bv, &er);
        if (SUCCEEDED(hr)) { if (er) { er->Release(); er = nullptr; } hr = comp(kPyrSrc, sizeof kPyrSrc - 1, "afwpy", nullptr, nullptr, "eaa", "ps_5_0", 0, 0, &bp, &er); }
        if (FAILED(hr)) { logf("AFW edge AA: shader failed (%s) -> off", er ? (const char *)er->GetBufferPointer() : "?"); if (er) er->Release(); if (bv) bv->Release(); if (bp) bp->Release(); return false; }
        if (er) er->Release();
        D3D12_GRAPHICS_PIPELINE_STATE_DESC pd{}; pd.pRootSignature = rs; pd.VS = {bv->GetBufferPointer(), bv->GetBufferSize()}; pd.PS = {bp->GetBufferPointer(), bp->GetBufferSize()};
        pd.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL; pd.SampleMask = 0xFFFFFFFFu; pd.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; pd.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; pd.RasterizerState.DepthClipEnable = TRUE;
        pd.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; pd.NumRenderTargets = 1; pd.RTVFormats[0] = psoFmt; pd.SampleDesc.Count = 1;
        hr = dev->CreateGraphicsPipelineState(&pd, IID_PPV_ARGS(&psoA)); bv->Release(); bp->Release();
        if (FAILED(hr)) { logf("AFW edge AA: pipeline failed 0x%08lx -> off", (unsigned long)hr); psoA = nullptr; return false; }
        if (!aaRtv) { D3D12_DESCRIPTOR_HEAP_DESC hd{}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; hd.NumDescriptors = 1; if (FAILED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&aaRtv)))) { aaRtv = nullptr; psoA->Release(); psoA = nullptr; return false; } }
        aW = aH = 0; logf("AFW edge AA: ready (afw_edge_aa)"); }
    if (aaS && aW == W && aH == H) return true;
    if(!gpuIdle()) return false; if (aaS) { aaS->Release(); aaS = nullptr; }
    D3D12_RESOURCE_DESC d = outT[0]->GetDesc(); D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_SOURCE, nullptr, IID_PPV_ARGS(&aaS)))) { aaS = nullptr; logf("AFW edge AA: scratch image failed -> off"); return false; }
    D3D12_RENDER_TARGET_VIEW_DESC rv{}; rv.Format = psoFmt; rv.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D; dev->CreateRenderTargetView(aaS, &rv, aaRtv->GetCPUDescriptorHandleForHeapStart()); aW = W; aH = H; return true; }
// after the resolve (and the pyramid): outT[e] / outD[e] in RENDER_TARGET, left so. The result anti-aliased at its silhouettes into the scratch image, copied back
static void aa(ID3D12GraphicsCommandList *c, int e, D3D12_GPU_VIRTUAL_ADDRESS cba, u32 W, u32 H, int aTex) {
    const D3D12_RESOURCE_STATES PSR = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    D3D12_RESOURCE_BARRIER b0[3] = {barrier(outT[e], D3D12_RESOURCE_STATE_RENDER_TARGET, PSR), barrier(outD[e], D3D12_RESOURCE_STATE_RENDER_TARGET, PSR), barrier(aaS, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET)}; c->ResourceBarrier(3, b0);
    static const u32 dfl[16] = {0, 0, 0, 0, 0, kMapSrv, kMapUav, kCnt, 0, kESrv, kEUav, 0, kPyS0, kPyS1, kPyU0, kPyU1};
    auto tab = [&](int t) { return gpuAt(t == 2 ? kOutSrv + (u32)e : t == 3 ? kOutDSrv + (u32)e : t == 4 || t == 8 ? 2 * (u32)aTex : t == 11 ? kMvSrv + (u32)aTex : dfl[t]); };
    c->SetGraphicsRootSignature(rs); c->SetPipelineState(psoA); c->SetGraphicsRootConstantBufferView(0, cba); c->SetGraphicsRoot32BitConstant(1, 0u, 0); for (int t = 2; t <= 15; t++) c->SetGraphicsRootDescriptorTable(t, tab(t));
    const D3D12_CPU_DESCRIPTOR_HANDLE rt = aaRtv->GetCPUDescriptorHandleForHeapStart(); c->OMSetRenderTargets(1, &rt, FALSE, nullptr);
    D3D12_VIEWPORT vp{0, 0, (float)W, (float)H, 0, 1}; D3D12_RECT sc{0, 0, (LONG)W, (LONG)H}; c->RSSetViewports(1, &vp); c->RSSetScissorRects(1, &sc); c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST); c->DrawInstanced(3, 1, 0, 0);
    D3D12_RESOURCE_BARRIER b1[2] = {barrier(outT[e], PSR, D3D12_RESOURCE_STATE_COPY_DEST), barrier(aaS, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE)}; c->ResourceBarrier(2, b1);
    c->CopyResource(outT[e], aaS);
    D3D12_RESOURCE_BARRIER b2[2] = {barrier(outT[e], D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_RENDER_TARGET), barrier(outD[e], PSR, D3D12_RESOURCE_STATE_RENDER_TARGET)}; c->ResourceBarrier(2, b2); nAA++; }
// after the resolve: outT[e] / outD[e] in RENDER_TARGET; left so. The caller's tables: t0 / t1 = this eye's result / its depth for the build
static void run(ID3D12GraphicsCommandList *c, int e, D3D12_GPU_VIRTUAL_ADDRESS cba, u32 W, u32 H, int aTex) {
    D3D12_RESOURCE_BARRIER b0[2] = {barrier(outT[e], D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE), barrier(outD[e], D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE)}; c->ResourceBarrier(2, b0);
    static const u32 dfl[16] = {0, 0, 0, 0, 0, kMapSrv, kMapUav, kCnt, 0, kESrv, kEUav, 0, kPyS0, kPyS1, kPyU0, kPyU1};
    auto tab = [&](int t) { return gpuAt(t == 2 ? kOutSrv + (u32)e : t == 3 ? kOutDSrv + (u32)e : t == 4 || t == 8 ? 2 * (u32)aTex : t == 11 ? kMvSrv + (u32)aTex : dfl[t]); };
    c->SetComputeRootSignature(rs); c->SetComputeRootConstantBufferView(0, cba); for (int t = 2; t <= 15; t++) c->SetComputeRootDescriptorTable(t, tab(t)); c->SetPipelineState(psoB);
    D3D12_RESOURCE_BARRIER ub{}; ub.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
    for (int l = 1; l <= 7; l++) { c->SetComputeRoot32BitConstant(1, (UINT)l, 0); c->Dispatch((lsz(W, l) + 7) / 8, (lsz(H, l) + 7) / 8, 1); c->ResourceBarrier(1, &ub); }
    for (auto &x : b0) std::swap(x.Transition.StateBefore, x.Transition.StateAfter);
    D3D12_RESOURCE_BARRIER b1[4] = {b0[0], b0[1], barrier(q0, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE), barrier(q1, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE)}; c->ResourceBarrier(4, b1);
    c->SetGraphicsRootSignature(rs); c->SetPipelineState(psoF); c->SetGraphicsRootConstantBufferView(0, cba); c->SetGraphicsRoot32BitConstant(1, 0u, 0); for (int t = 2; t <= 15; t++) c->SetGraphicsRootDescriptorTable(t, tab(t));
    const D3D12_CPU_DESCRIPTOR_HANDLE rt = rtvAt(e); c->OMSetRenderTargets(1, &rt, FALSE, nullptr);
    D3D12_VIEWPORT vp{0, 0, (float)W, (float)H, 0, 1}; D3D12_RECT sc{0, 0, (LONG)W, (LONG)H}; c->RSSetViewports(1, &vp); c->RSSetScissorRects(1, &sc); c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST); c->DrawInstanced(3, 1, 0, 0);
    D3D12_RESOURCE_BARRIER b2[2] = {barrier(q0, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS), barrier(q1, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS)}; c->ResourceBarrier(2, b2); nRuns++; }
} // namespace afwpy
// 0.18.66 audit 0214 FIX 4b: AFW's own targets in MB (the allocation sizes of what the warp created; the readback / constant buffers and the textures the DLL shares are not in it)
static double vramMB(int *nOut = nullptr) { if (!dev) return 0.0; ID3D12Resource *L[] = {compT[0], compT[1], emT, mapT, cnt, outT[0], outT[1], outD[0], outD[1], outN, mtT, miT, tfT, r3::seed[0], r3::seed[1], r3::dsT, afwpy::aaS, afwpy::q0, afwpy::q1};
    u64 b = 0; int n = 0; for (ID3D12Resource *r : L) if (r) { const D3D12_RESOURCE_DESC d = r->GetDesc(); b += dev->GetResourceAllocationInfo(0, 1, &d).SizeInBytes; n++; } if (nOut) *nOut = n; return (double)b / 1048576.0; }
static bool warp(ID3D12GraphicsCommandList *c, int slot, int e, const Src &a, const Src &b, const GvPose &dst, const float *dfov, ID3D12Resource *img, u32 W, u32 H, float agree, int mode, bool self = false, const HSrc *hsrc = nullptr, float eyeSignal = 0.0f, int nasal=0, const visibility::Bands &bands={}, bool repeatA=false) {   /* 0.18.43 hsrc: eye B's native hero layer (nh) */   /* 0.18.8 self: the native eye reprojected from its own image (late warp) - no fringe rejection (its fringe moves with its own tiny pose change) */
    if(e>=0 && e<2){trace[e]=WarpTrace{};auto& t=trace[e];t.called=true;t.a=a;t.b=b;t.dst=dst;memcpy(t.dfov,dfov,16);t.requested=self?1:g_afwResolve;}
    if (!ready || !psoR || !psoClr || !psoSplat || !psoEm || slot < 0 || slot > 2 || e < 0 || e > 1 || !img || a.tex < 0 || a.tex >= GV_TEXCOUNT || !a.colour || !a.depth || !a.cam.dW || !a.cam.dH ||
        !targets(a.cam.dW,a.cam.dH,W,H,!self && S && S->afwOn && g_afwResolve==3 && psoR3 && psoS3)) return false;
    if(eyeSignal!=0.f) {
        if(!psoPq)return false;
        if(!(fabsf(eyeSignal)>=40.f && fabsf(eyeSignal)<=1000.f))return false;
        if(eyeSignal<0.f ? self || g_afwResolve!=3 || psoFmt!=DXGI_FORMAT_R10G10B10A2_UNORM
                         : !srgbTarget(psoFmt))return false;
    }
    const bool hasB = b.tex >= 0 && b.tex < GV_TEXCOUNT && b.tex != a.tex && b.colour && b.depth && b.cam.dW && b.cam.dH;
    const int wk = self ? 1+e : 0; const UINT q0 = (UINT)((slot * kWarpKinds + wk) * kTs); collect(slot, wk);
    phBucket[slot][wk] = self ? (a.fence==lateFence[e]?1:2) : 0;
    if (self) lateFence[e]=a.fence;
    if (r3::rebase < 0) r3::rebase = g_afwRebaseH;
    Key key; key.fa = a.fence; key.fb = hasB ? b.fence : 0; key.dst = dst; key.mode = mode + (self ? 1000 : 0); key.agree = agree; key.ok = true;
    // Fences identify pixels, not their current camera interpretation or policy.
    auto &ki = key.inputs; ki.camera(a.cam); ki.add(a.tex); ki.add(a.colour); ki.add(a.depth); ki.add(a.rasterUV); ki.add(a.coverBit); ki.add(a.barRows); ki.add(a.fineMotion); ki.add(a.sceneMotion);
    repeat::Sections fields; fields.a=ki.used;
    ki.add(hasB); if (hasB) { ki.camera(b.cam); ki.add(b.tex); ki.add(b.colour); ki.add(b.depth); ki.add(b.mv); ki.add(b.tfwd); ki.add(b.rasterUV); ki.add(b.coverBit); ki.add(b.barRows); ki.add(b.fineMotion); ki.add(b.sceneMotion); }
    fields.b=ki.used;
    for (int i=0;i<4;i++) ki.add(dfov[i]); ki.add(W); ki.add(H); ki.add(katanaHeld); ki.add(eyeSignal);
    fields.view=ki.used;
    const bool haveHero = hsrc && hsrc->tex; ki.add(haveHero);
    if (haveHero) { ki.add(hsrc->tex); ki.camera(hsrc->cam); }
    fields.layer=ki.used;
    ki.add(grips.anchored); ki.add(grips.still); ki.add(grips.quiet); ki.add(grips.mask); ki.add(grips.q); ki.add(grips.a); ki.add(grips.b);
    fields.hands=ki.used;
    if(!self && g_afwResolve==3 && (g_r3Policy.ownership&8u))ki.add(grips.material);
    fields.surface=ki.used;
    ki.add(psoR3); ki.add(psoR3Default); ki.add(psoR3Common); ki.add(psoR3Guard); ki.add(psoUpright); ki.add(psoFree); ki.add(psoUprightStill); ki.add(psoNoBlade);
    ki.add(psoDownBlade); ki.add(psoDownMove);
    ki.add(psoDownEmpty); ki.add(psoDownEmptyStill);
    ki.add(psoUprightEmpty); ki.add(psoUprightEmptyStill); ki.add(psoS3); ki.add(psoR2); ki.add(psoHSplat); ki.add(r3::rebase);
    ki.add(g_afwAttach);
    ki.add(g_afwEdge);
    ki.add(g_afwEdgeAA);
    ki.add(g_afwFill);
    ki.add(g_afwFringeFill);
    ki.add(g_afwFringeNearM);
    ki.add(g_afwHandsOwnM);
    ki.add(g_afwHeroSearch);
    ki.add(g_afwHeroTol);
    ki.add(g_afwHistBlend);
    ki.add(g_afwHolePyr);
    ki.add(g_afwHoleStill);
    ki.add(g_afwOwnStatic);
    ki.add(g_afwPlain);
    ki.add(g_afwPlainEdge);
    ki.add(g_afwPlainFringe);
    ki.add(g_afwPlainTrans);
    ki.add(g_afwR3Early);
    ki.add(g_r3Policy.disabled); ki.add(g_r3Policy.ownership);
    ki.add(g_afwR3Grid);
    ki.add(g_afwRebaseH);
    ki.add(g_afwReject);
    ki.add(g_afwResolve);
    ki.add(g_afwSpeck);
    ki.add(g_afwTFarRatioH);
    ki.add(g_afwTMovePx);
    ki.add(g_afwTOtherH);
    ki.add(g_afwTSkipMoving);
    ki.add(g_afwTSplatH);
    ki.add(g_afwTStaticOnly);
    ki.add(g_afwTStaticPx);
    ki.add(g_afwTSubTex);
    ki.add(g_afwTrans);
    ki.add(g_afwTransComp);
    ki.add(g_afwTransGateOwn);
    ki.add(g_afwTransLift);
    ki.add(g_afwTransMargin);
    ki.add(g_afwTransMin);
    ki.add(g_afwTransOcc);
    ki.add(g_afwTransRing);
    ki.add(g_afwTransSrc);
    ki.add(g_tIgnPx);
    ki.add(g_tNearM);
    ki.add(g_tOn);
    const Key &lk=lastKey[e];
    auto reason=repeat::classify(lk,key,fields,nasal,bands);
    repeat::Patch patch;
    const bool candidate=repeatA && !self && !mode && g_afwResolve==3 && lk.resolved==3 &&
        key.fa && key.fb && repeat::coverageOnly(reason) && !r3BenchReq && !r3bHalf &&
        patch.prepare(lk.guarded,lk.bands,nasal,bands,W,H);
    // A smaller rectangular guard may already fit within a wider banded
    // result even when the conservative guard flags alone cannot prove it.
    if(candidate && !patch.gained)reason=repeat::hit;
    const bool same=reason==repeat::hit;
    if(!self && g_afwResolve==3){
        if(repeatA){++repeatStats.repeated;++repeatStats.why[reason];}
        else ++repeatStats.fresh;
    }
    trace[e].reused=same;trace[e].actual=same?lk.resolved:0;
    D3D12_RESOURCE_BARRIER ob = barrier(outT[e], D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    if (!same) {
        if (qh && tsPtr[slot]) c->EndQuery(qh, D3D12_QUERY_TYPE_TIMESTAMP, q0);
        const bool plain = self || g_afwPlain;   // 0.18.21 afw_plain: the other eye's warp with the late warp's rules (below)
        float k[kConsts]; constants(k, a.cam, hasB ? &b.cam : nullptr, dst, dfov, W, H, agree, mode, 128, plain ? 0.0f : g_afwHistBlend, self ? 0.0f : g_afwPlain ? g_afwPlainEdge : g_afwEdge,   /* 0.18.23 the other eye's plain warp: edge dilation (afw_plain_edge_dilate) */ plain ? -g_afwReject : g_afwReject, (self ? false : g_afwPlain ? (g_afwPlainTrans != 0 && g_afwTrans) : g_afwTrans) ? 1.0f : 0.0f   /* 0.18.24 the other eye's plain warp: real transparents (fire, sparks) from this eye's own image again (afw_plain_trans) */, g_afwTrans && g_afwAttach ? 1.0f : 0.0f, katanaHeld ? 1.0f : 0.0f, (float)g_afwSpeck, (float)g_afwFill, 1.1f);
        k[7] = eyeSignal;
        // dR0.w/dR1.w are spare, including the native-eye late and
        // history-free paths. The pair late warp has zero-initialized rows.
        k[47]=float(a.barRows); k[51]=hasB ? float(b.barRows) : 0.0f;
        if (!self && hasB && g_afwResolve==3) {
            // Free rotation-row W lanes. Source color and camera remain unjittered.
            k[11]=a.rasterUV[0]; k[15]=a.rasterUV[1];
            k[31]=b.rasterUV[0]; k[35]=b.rasterUV[1];
            // Resolve 3 samples both images for a change in effect coverage.
            // A raw depth nibble from either side makes that test unreliable.
            if(!a.coverBit || !b.coverBit) k[75]=0.0f;
            // Preserve 0/1 for legacy slots. Only fresh geometry consumes
            // the extra bit and both depth and effect masks must be valid.
            if(a.cam.moveBit && b.cam.moveBit && k[75]>0.f && g_afwTSkipMoving) {
                if(a.fineMotion && b.fineMotion && a.cam.heroBit && b.cam.heroBit &&
                   !a.sceneMotion && !b.sceneMotion) k[78]=2.f;
                else if(a.sceneMotion && b.sceneMotion && !a.cam.heroBit && !b.cam.heroBit &&
                        !a.fineMotion && !b.fineMotion && !grips.mask) k[78]=3.f;
            }
        }
        k[82] = !self && g_afwPlain && g_afwPlainFringe ? g_afwReject : 0.0f;
        k[83] = (float)g_afwTransSrc; k[84] = g_afwTransMin; k[85] = g_afwTransMargin; k[86] = g_afwTransLift; k[87] = g_afwTransRing;   /* 0.18.26 afw_trans_src / _min / _margin / _lift / _ring (afwmath transGate) */
        if (g_afwSpeck == 0) k[79] = 9.0f;   /* 0.18.26 afw_speck_isolation 0 = the speck rule off */   /* 0.18.25 prm4.z afw_plain_fringe: the other eye's plain warp takes the fringe rule from A alone */   /* 0.18.22 afw_splat_fill: the surface fill */   /* 0.18.12 B-lite: the attach (also for the late warp: the native eye's own fire stays on its blade) */   // 0.18.7 afw_edge_dilate   // 0.18.5 afw_history_blend   // 0.18.5 the hole search reaches 128 texels (a hand at 0.4 m against 2.5 m needs ~110)
        const bool tOn = g_tOn && !self && hasB && b.mv && b.tfwd > 0.0f && psoTClr && psoTSplat && psoTIdx;
        static_assert(sizeof(float) * kConsts <= 512, "one warp's constants fit their 512-byte block"); const UINT64 cbo = self ? cbPairOff(slot, e) : cbWarpOff(slot, false);   /* 0.18.34 each eye's late warp its own block */ memcpy(cbPtr + cbo, k, sizeof k);
        const bool hOn = !self && hsrc && hsrc->tex && hsrc->cam.dW && hsrc->cam.dH && psoHSplat && a.cam.heroBit;   /* 0.18.43 only when A's own hero texels are marked (else A's hand AND the layer's: two hands) */ if (hsrc && !self && !psoHSplat) nHeroNoPso++; if (hOn) nHeroWarps++;   // 0.18.43 nh
        // 0.18.65 audits 0120 / 0121 note 8-9: resolve 3 decided here, before anything it does not read is drawn - its lean form (no layer) skips the
        // edge mask, the splat and the temporal source; with the layer it still skips the temporal source (ps3 never reads MT / MI). The temporal
        // generation advances only on a warp that runs the temporal passes (was: on lean warps too, while its wrap clear did not run there)
        const bool r3will = !self && g_afwResolve == 3 && psoR3 && psoS3 && hasB && r3::rebase && r3::targets(W, H);   // = r3on below (its refusals counted there)
        const bool r3lean = r3will && !hOn; if (r3lean) nR3Lean++;
        // Route only verified fixed-camera shots through the existing
        // dynamic PS. Normal gameplay retains the original masked shaders.
        const bool fixedActor=afw_surface::fixedActor(k,r3lean,g_r3Policy,g_afwTrans,
                                                      g_afwTSkipMoving,grips,a,b);
        capFixedActor[e]=fixedActor;
        // Count missing vectors only for a resolve which could use them.
        if (!r3will && g_tOn && !self && hasB && b.tfwd > 0.0f && !b.mv) nNoMv++;
        const bool tRun = temporalReady(tOn && !r3will); if (tRun) { nTemporal++; tGen = tGen % 7u + 1u; }   // 0.18.34 this warp's generation in the temporal maps (cleared when it comes round to 1)
        afw_shader::Mode specialized=afw_shader::Mode::General;
        bool noBlade=false,drawnPair=false;
        ID3D12PipelineState *down=nullptr,*downEmpty=nullptr;
        { float tp[40] = {tRun ? b.tfwd : 0.0f, g_afwTSplatH, g_tIgnPx, tRun ? (float)tGen : 0.0f, g_afwTOtherH, g_tNearM, g_afwTFarRatioH > 0.0f ? g_afwTFarRatioH : 1e30f, g_afwTSkipMoving && b.cam.moveBit ? 1.0f : 0.0f, g_afwTMovePx, g_afwTStaticPx, g_afwFringeNearM, r3will ? g_afwR3Early : 0.0f};   /* 0.18.67 R3-8 tprm3.w: resolve 3's refinement early-out (afw_r3_early_px) */
          if (hOn) { putCam(tp + 12, hsrc->cam.pose, hsrc->cam.fov, hsrc->cam.nearM); tp[32] = 1.0f; tp[33] = a.cam.heroBit ? 1.0f : 0.0f; tp[34] = hasB && b.cam.heroBit ? 1.0f : 0.0f; tp[36] = (float)hsrc->cam.dW; tp[37] = (float)hsrc->cam.dH; tp[38] = g_afwHeroTol; tp[39] = (float)g_afwHeroSearch; }
          if (!hOn && !self && hasB && g_afwResolve == 3 && grips.mask) {   // 0.18.61 R3-3: rule 2's rigid move (host r3m::grips) where the layer's camera would sit
              const Grips &G = grips; memcpy(tp + 12, G.q[0], 16); memcpy(tp + 16, G.a[0], 12); tp[19] = b.cam.heroBit ? 1.2f : 0.3f;   /* guide 9.7: reach 1.2 m with the drawn mask, 30 cm without */
              memcpy(tp + 20, G.b[0], 12); tp[23] = (float)G.mask; memcpy(tp + 24, G.q[1], 16); memcpy(tp + 28, G.a[1], 12); memcpy(tp + 36, G.b[1], 12); nGripWarps++; }
          // Layer-on uses tp[39] for the existing texel search radius.
          // With no layer, resolve 3 alone may read ownership here.
          capOwnership[e]=r3lean && a.cam.heroBit && b.cam.heroBit && a.cam.moveBit && tp[7]>.5f
              ? g_r3Policy.ownershipBits(grips.mask,grips.still,grips.quiet):0u;
          // Only the non-self spatial warp uses the expanded block. Late
          // warps, benchmark pairs and duplicate warps keep private slots.
          static_assert(512+sizeof(afw_surface::Pair)<=1024,"AFW other-eye constants");
          if(r3lean && g_r3Policy.surfaceEnabled(g_afwTrans,a.coverBit,b.coverBit) &&
             afw_surface::ready(grips.material) && afw_surface::source(grips.material,grips.mask) &&
             a.cam.heroBit && b.cam.heroBit && a.cam.moveBit && tp[7]>.5f) {
              capOwnership[e]|=8u;
              memcpy(cbPtr+cbo+512,&grips.material,sizeof grips.material);
          }
          // Outside the native layer, a negative hprm.y reports a fixed
          // shot without exposing stale skin constants.
          if(fixedActor)tp[33]=-1.f;
          if(r3lean)tp[39]=(float)capOwnership[e];
          if(!hOn && r3will) tp[35]=grips.mask==3 && grips.still ? -1.0f : (g_r3Policy.enabled(afw_live::MovingOwn) && grips.mask && a.cam.heroBit && b.cam.heroBit) ? -2.0f : 0.0f;
          if (!hOn && tRun && hasB) tp[35] = g_afwHandsOwnM;   /* 0.18.45 hprm.w afw_hands_own_m: this eye's own hands (AER-like) */   /* 0.18.43 nh: hP..hT, hprm, hprm2 */
          specialized=afw_shader::variant(r3lean,tp[23],tp[39],tp[35],k[50]);
          // Only consider a pair on the existing moving surface paths.
          // Keep the projected footprint in the reserved constant slab.
          if(r3lean && tp[23]==3.f && tp[39]==12.f && tp[35]==0.f) {
              const auto motion=afw_grip_slide::estimate(grips.material,k);
              static_assert(512+sizeof(afw_surface::Pair)+sizeof(motion)<=1024,"AFW grip metadata");
              memcpy(cbPtr+cbo+512+sizeof(afw_surface::Pair),&motion,sizeof(motion));
          } else if(r3lean) {
              // The common shader is also a fallback for an unavailable
              // specialization. Do not retain a previous moving pair.
              memset(cbPtr+cbo+512+sizeof(afw_surface::Pair),0,16);
          }
          if(r3lean && tp[39]==12.f){
              const float nativePose=grips.material.j[1].h[3],blade=grips.material.j[3].f[3];
              noBlade=afw_shader::noBlade(r3lean,tp[23],tp[39],tp[35],nativePose,blade);
              if(psoUprightDrawn || psoUprightStillDrawn)
                  drawnPair=nativePose==0.f && blade==1.f &&
                      grips.material.j[3].h[3]==0.f && k[78]>.5f && tp[7]>.5f;
              down=afw_shader::downBlade(r3lean,tp[23],tp[39],tp[35],k[50],
                  nativePose,blade,k[78],tp[7],psoDownMove,psoDownBlade);
              if(noBlade && psoNoBlade)
                  downEmpty=afw_shader::downNoBlade(r3lean,tp[23],tp[39],tp[35],k[50],
                      nativePose,blade,k[78],tp[7],psoDownEmpty,psoDownEmptyStill);
          }
          static_assert(sizeof(float) * (kConsts + 40) <= 512, "tprm + tprm2 + tprm3 + the hero layer's camera fit the block"); memcpy(cbPtr + cbo + sizeof(float) * kConsts, tp, sizeof tp); } /* 0.18.39 tprm.y = the splat range (afw_mv_splat_range_m), tprm2.x = the range the temporal source replaces the other eye's warp in (afw_mv_other_range_m), tprm2.y = this eye's own image (afw_mv_object_range_m), tprm2.z = how much nearer the other eye's warp may be beyond tprm2.y and the temporal source still wins (afw_mv_far_depth_ratio, 0 = any) */ const D3D12_GPU_VIRTUAL_ADDRESS cba = cbuf->GetGPUVirtualAddress() + cbo;
        D3D12_RESOURCE_BARRIER br[5]; int nb = 0;
        br[nb++] = barrier(a.colour, D3D12_RESOURCE_STATE_COMMON, (D3D12_RESOURCE_STATES)(D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE));   /* 0.18.10 the splat (compute) reads it too */ br[nb++] = barrier(a.depth, D3D12_RESOURCE_STATE_COMMON, (D3D12_RESOURCE_STATES)(D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE));   /* 0.18.12 rubric 3.5: the resolve (a pixel shader) reads A's depth too - DA, and DS when there is no B */
        if (hasB) { br[nb++] = barrier(b.colour, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE); br[nb++] = barrier(b.depth, D3D12_RESOURCE_STATE_COMMON, (D3D12_RESOURCE_STATES)(D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE)); }   /* 0.18.56 audit 2119 FIX 1: resolve 3's seedvs reads B's depth in the VERTEX stage - non-pixel too, always (was: only with the temporal source) */
        if (tRun) br[nb++] = barrier(b.mv, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);   // 0.18.32 W2 (0.18.65: only when the temporal passes run)
        c->ResourceBarrier(nb, br);
        ID3D12DescriptorHeap *hs[1] = {srv}; c->SetDescriptorHeaps(1, hs);
        // 1. clear the map (and the counters), 2. splat A into it
        c->SetComputeRootSignature(rs); c->SetComputeRootConstantBufferView(0, cba); c->SetComputeRoot32BitConstant(1, 0, 0);
        c->SetComputeRootDescriptorTable(2, gpuAt(2 * a.tex)); c->SetComputeRootDescriptorTable(3, gpuAt(2 * a.tex + 1)); c->SetComputeRootDescriptorTable(4, gpuAt(2 * a.tex));
        c->SetComputeRootDescriptorTable(5, gpuAt(kMapSrv)); c->SetComputeRootDescriptorTable(6, gpuAt(kMapUav)); c->SetComputeRootDescriptorTable(7, gpuAt(kCnt)); c->SetComputeRootDescriptorTable(8, gpuAt(2 * a.tex + 1));
        // Without the native hero layer R3 consumes only the 24 counters,
        // never the legacy splat map. All 24 occupy the first row of 3 groups.
        c->SetPipelineState(psoClr); c->Dispatch(r3lean ? 3u : (mapW + 7) / 8, r3lean ? 1u : (mapH + 7) / 8, 1); if (qh && tsPtr[slot]) c->EndQuery(qh, D3D12_QUERY_TYPE_TIMESTAMP, q0 + 1);
        c->SetComputeRootDescriptorTable(10, gpuAt(kEUav));   // 0.18.34: always - the splat reads the edge mask (u1) even when the mask is reused; root tables start undefined in every command list (a reused mask across lists left table 10 unset: undefined reads, a crash on vkd3d)
        { EmKey ek; ek.tex = a.tex; ek.fence = a.fence; ek.k[0] = fabsf(k[74]); ek.k[1] = k[76]; ek.k[2] = k[77]; ek.k[3] = k[78];
          if (r3lean) nEmSkip++;   // 0.18.65 audit 0121 note 9c: lean resolve 3 reads no edge mask
          else if (ek.tex == emLast.tex && ek.fence == emLast.fence && !memcmp(ek.k, emLast.k, sizeof ek.k)) nEmReuse++;   // 0.18.14 A's mask is already in emT
          else { c->SetComputeRootDescriptorTable(10, gpuAt(kEUav)); c->SetPipelineState(psoEm); c->Dispatch((a.cam.dW + 15) / 16, (a.cam.dH + 15) / 16, 1); emLast = ek; } }   // 0.18.12 the edge mask (before the splat: it reads the attach bits)
        D3D12_RESOURCE_BARRIER ub{}; ub.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV; ub.UAV.pResource = nullptr; c->ResourceBarrier(1, &ub);
        if (qh && tsPtr[slot]) c->EndQuery(qh, D3D12_QUERY_TYPE_TIMESTAMP, q0 + 2);
        // 0.18.63 R3-7 (GPU gate): resolve 3 without the hero layer reads neither the splat map nor the temporal source (xrafw3.inc ps3 reads the map
        // only for the layer's own texels) - both skipped (-1.7..1.9 and -1.4..1.7 ms at 2816); every other path as before
        if (!r3lean) { c->SetPipelineState(psoSplat); c->Dispatch((a.cam.dW + 7) / 8, (a.cam.dH + 7) / 8, 1); }
        if (hOn) {   // 0.18.43 nh: eye B's own hero geometry into the same map (CB = the layer in this pass)
            D3D12_SHADER_RESOURCE_VIEW_DESC hv{}; hv.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; hv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; hv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; hv.Texture2D.MipLevels = 1; dev->CreateShaderResourceView(hsrc->tex, &hv, cpuAt(kHSrv + (u32)slot));
            c->SetComputeRootDescriptorTable(4, gpuAt(kHSrv + (u32)slot)); c->SetPipelineState(psoHSplat); c->Dispatch((hsrc->cam.dW + 7) / 8, (hsrc->cam.dH + 7) / 8, 1); c->SetComputeRootDescriptorTable(4, gpuAt(2 * a.tex)); }
        if (qh && tsPtr[slot]) c->EndQuery(qh, D3D12_QUERY_TYPE_TIMESTAMP, q0 + 3);   // 0.18.34 the temporal source timed apart
        c->SetComputeRootDescriptorTable(11, gpuAt(kMvSrv + (u32)(hasB ? b.tex : a.tex))); c->SetComputeRootDescriptorTable(12, gpuAt(kMTSrv)); c->SetComputeRootDescriptorTable(13, gpuAt(kMISrv)); c->SetComputeRootDescriptorTable(14, gpuAt(kMTUav)); c->SetComputeRootDescriptorTable(15, gpuAt(kMIUav));
        if (tRun) {   // 0.18.32 W2 the temporal source: B moved forward by its vectors (DS = B's depth for these passes), nearest wins, then the winner's index
            c->SetComputeRootDescriptorTable(3, gpuAt(2 * b.tex + 1)); c->SetComputeRootDescriptorTable(10, gpuAt(kTFUav));   // 0.18.34 u1 = the tile flags in these passes (the edge mask is not used by them)
            D3D12_RESOURCE_BARRIER tb{}; tb.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
            if (tBenchReq && tBenchReady()) {   // 0.18.35 research afw_temporal_bench: the map clear (the reference: plain memory traffic) then the two temporal passes, 16 x each back to back; idempotent (max), the real passes follow
                tBenchReq = false; c->EndQuery(tbq, D3D12_QUERY_TYPE_TIMESTAMP, 0); for (int i = 0; i < 16; i++) { c->SetPipelineState(psoTClr); c->Dispatch((mapW + 7) / 8, (mapH + 7) / 8, 1); c->ResourceBarrier(1, &tb); }
                c->EndQuery(tbq, D3D12_QUERY_TYPE_TIMESTAMP, 1); for (int i = 0; i < 16; i++) { c->SetPipelineState(psoTSplat); c->Dispatch((b.cam.dW + 7) / 8, (b.cam.dH + 7) / 8, 1); c->ResourceBarrier(1, &tb); c->SetPipelineState(psoTIdx); c->Dispatch((b.cam.dW + 7) / 8, (b.cam.dH + 7) / 8, 1); c->ResourceBarrier(1, &tb); }
                c->EndQuery(tbq, D3D12_QUERY_TYPE_TIMESTAMP, 2); c->ResolveQueryData(tbq, D3D12_QUERY_TYPE_TIMESTAMP, 0, 3, tbRb, 0); tbUsed = true; }
            if (tGen == 1u) { c->SetPipelineState(psoTClr); c->Dispatch((mapW + 7) / 8, (mapH + 7) / 8, 1); c->ResourceBarrier(1, &tb); nTClr++; }
            c->SetPipelineState(psoTSplat); c->Dispatch((b.cam.dW + 7) / 8, (b.cam.dH + 7) / 8, 1); c->ResourceBarrier(1, &tb);
            c->SetPipelineState(psoTIdx); c->Dispatch((b.cam.dW + 7) / 8, (b.cam.dH + 7) / 8, 1); c->ResourceBarrier(1, &tb); }
        // 3. the resolve into this eye's kept result
        D3D12_RESOURCE_BARRIER odb = barrier(outD[e], D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
        D3D12_RESOURCE_BARRIER mb[6] = {barrier(mapT, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE), ob, odb, barrier(emT, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE)}; int nmb = 4;
        if (mtT && miT) { mb[nmb++] = barrier(mtT, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE); mb[nmb++] = barrier(miT, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE); } c->ResourceBarrier(nmb, mb);   // 0.18.32
        const D3D12_CPU_DESCRIPTOR_HANDLE rtv[2] = {rtvAt(e), rtvAt(2 + e)}; c->OMSetRenderTargets(2, rtv, FALSE, nullptr);
        D3D12_VIEWPORT vp{0, 0, (float)W, (float)H, 0, 1}; D3D12_RECT sc{0, 0, (LONG)W, (LONG)H}; c->RSSetViewports(1, &vp); c->RSSetScissorRects(1, &sc);
        const bool pyr = !self && g_afwHolePyr && (mode & 1) == 0 && afwpy::ready(W, H);   /* 0.18.45 tint mode (afwdebug 1): the pyramid off, the hole reasons shown */   // 0.18.36 the hole pyramid after this resolve (its holes marked alpha 0)
        if (qh && tsPtr[slot]) c->EndQuery(qh, D3D12_QUERY_TYPE_TIMESTAMP, q0 + 4);   // 0.18.54 R3-1: the temporal source ends here; 4 -> 5 = resolve 3's seed draws (+ the resolve's setup)
        const bool r3on=r3will; // One decision for preparation and resolve, even on allocation failure.
        if (!self && g_afwResolve==3 && !r3on) {
            if (!psoR3 || !psoS3) r3::nNoPso++; else if (!hasB) r3::nNoB++; else if (!r3::rebase) r3::nNoRebase++; else r3::nNoTargets++; }
        // Same-eye output stays unblended. A change in coverage alone may
        // reveal border pixels, never justify substituting a stale source.
        const bool upgrade=candidate && r3lean && psoR3Guard && psoR3Default &&
            afw_live::useDefaultShader(g_r3Policy.disabled,a.cam.heroBit,b.cam.heroBit,hOn);
        // Both eyes share the seed maps. A rebuild, resize or intervening
        // other-eye write invalidates them independently of the output key.
        const bool keepSeeds=upgrade && lk.seedSerial && lk.seedSerial==r3::seedSerial;
        if(!self)repeatTiming[slot]=!r3on?3:upgrade?2:repeatA?1:0;
        if(r3on) {
            r3::nDraw++; if (!(a.cam.heroBit && b.cam.heroBit)) r3::nMaskUnknown++;
            if(!keepSeeds)++r3::seedSerial;
            key.seedSerial=r3::seedSerial;
        }
        if (r3on && !keepSeeds) {   // the two seed passes: A then B forward into the half-size maps (tables 3 / 8 = B's / A's depth are set below the same way)
            c->SetGraphicsRootSignature(rs); c->SetPipelineState(psoS3); c->SetGraphicsRootConstantBufferView(0, cba);
            c->SetGraphicsRootDescriptorTable(2, gpuAt(2 * a.tex)); c->SetGraphicsRootDescriptorTable(3, gpuAt(2 * b.tex + 1)); c->SetGraphicsRootDescriptorTable(4, gpuAt(2 * b.tex)); c->SetGraphicsRootDescriptorTable(5, gpuAt(kMapSrv)); c->SetGraphicsRootDescriptorTable(6, gpuAt(kMapUav));
            c->SetGraphicsRootDescriptorTable(7, gpuAt(kCnt)); c->SetGraphicsRootDescriptorTable(8, gpuAt(2 * a.tex + 1)); c->SetGraphicsRootDescriptorTable(9, gpuAt(kESrv)); c->SetGraphicsRootDescriptorTable(10, gpuAt(kEUav)); c->SetGraphicsRootDescriptorTable(11, gpuAt(kMvSrv + (u32)b.tex));
            c->SetGraphicsRootDescriptorTable(12, gpuAt(kMTSrv)); c->SetGraphicsRootDescriptorTable(13, gpuAt(kMISrv)); c->SetGraphicsRootDescriptorTable(14, gpuAt(kMTUav)); c->SetGraphicsRootDescriptorTable(15, gpuAt(kMIUav)); c->SetGraphicsRootDescriptorTable(16, gpuAt(kS3A)); c->SetGraphicsRootDescriptorTable(17, gpuAt(kS3B));
            D3D12_VIEWPORT svp{0, 0, (float)r3::sW, (float)r3::sH, 0, 1}; D3D12_RECT ssc{0, 0, (LONG)r3::sW, (LONG)r3::sH}; c->RSSetViewports(1, &svp); c->RSSetScissorRects(1, &ssc); c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            const D3D12_CPU_DESCRIPTOR_HANDLE dsh = r3::dsv->GetCPUDescriptorHandleForHeapStart(); const float z4[4] = {0, 0, 0, 0};
            const bool indexed=r3::seedRows.indexedShader && r3::seedRows.resource &&
                afw_seed_row::fits((a.cam.dW+1u)/2u) && afw_seed_row::fits((b.cam.dW+1u)/2u);
            if(indexed)c->IASetIndexBuffer(&r3::seedRows.view);
            auto drawRows=[&](u32 columns,u32 rows) {
                if(indexed)c->DrawIndexedInstanced(6*columns,rows,0,0,0);
                else c->DrawInstanced(6*columns,rows,0,0);
            };
            const bool r3b = r3BenchReq && r3BenchReady(); if (r3b) { r3BenchReq = false; r3bHalf = true; c->EndQuery(r3bq, D3D12_QUERY_TYPE_TIMESTAMP, 0); }   // 0.18.65 the bench: each seed pass 16 x (idempotent: clear + draw), the real one is the 16th
            for (int si = 0; si < 2; si++) for (int rep = 0; rep < (r3b ? 16 : 1); rep++) { ID3D12Resource *st = r3::seed[si]; D3D12_RESOURCE_BARRIER sb = barrier(st, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET); c->ResourceBarrier(1, &sb);
                D3D12_CPU_DESCRIPTOR_HANDLE rh = r3::rtv->GetCPUDescriptorHandleForHeapStart(); rh.ptr += (SIZE_T)si * r3::rtvSz; c->ClearRenderTargetView(rh, z4, 0, nullptr); c->ClearDepthStencilView(dsh, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
                c->OMSetRenderTargets(1, &rh, FALSE, &dsh); const u32 dw = si ? b.cam.dW : a.cam.dW, dh = si ? b.cam.dH : a.cam.dH; const u32 wb = g_r3Policy.disabled | (indexed?0u:afw_seed_row::linear) | (si ? 8192u : 0u) | (a.cam.heroBit ? 2048u : 0u) | (b.cam.heroBit ? 4096u : 0u);
                if (g_afwR3Grid == 3) {   // 0.18.74 owner B: the mixed mesh - the coarse pass (4) without the foreground's cells, then the fine pass (2) inside them
                    const u32 gw4 = (dw + 3) / 4, gh4 = (dh + 3) / 4, gw2 = (dw + 1) / 2, gh2 = (dh + 1) / 2;
                    c->SetGraphicsRoot32BitConstant(1, wb | 16384u | 32768u, 0); drawRows(gw4,gh4);
                    c->SetGraphicsRoot32BitConstant(1, wb | 65536u, 0); drawRows(gw2,gh2); }
                else { c->SetGraphicsRoot32BitConstant(1, wb | (g_afwR3Grid == 4 ? 16384u : 0u), 0);
                    const u32 G3 = g_afwR3Grid == 4 ? 4u : 2u;
                    const u32 gw = (dw + G3 - 1) / G3, gh = (dh + G3 - 1) / G3;
                    drawRows(gw,gh); }
                std::swap(sb.Transition.StateBefore, sb.Transition.StateAfter); c->ResourceBarrier(1, &sb); if (r3b && rep == 15) c->EndQuery(r3bq, D3D12_QUERY_TYPE_TIMESTAMP, (UINT)(1 + si)); }
            c->OMSetRenderTargets(2, rtv, FALSE, nullptr); c->RSSetViewports(1, &vp); c->RSSetScissorRects(1, &sc); }
        const bool r2 = !r3on && !self && g_afwResolve == 2 && psoR2 != nullptr; if (r2) { nResolve2++; static bool told = false; if (!told) { told = true; logf("AFW: resolve 2 (afw_resolve 2) - the gather resolve draws the warped eye (no hole pyramid, no edge AA)"); } } else if (!self && g_afwResolve == 2 && !psoR2) { static bool told2 = false; if (!told2) { told2 = true; logf("AFW: afw_resolve 2 asked but its pipeline is missing - resolve 1"); } }   /* 0.18.49 resolve 2 (afw_resolve 2): the gather resolve instead of resolve 1 - same inputs, the splat map as its march hint */
        key.resolved=r3on?3:r2?2:1;trace[e].actual=key.resolved;
        const bool maskedView=r3on && psoR3Default && afw_live::useDefaultShader(g_r3Policy.disabled,a.cam.heroBit,b.cam.heroBit,hOn);
        const bool fastR3=maskedView && !fixedActor;
        const bool useCommon=fastR3 && psoR3Common && !(capOwnership[e]&3u);
        if(fastR3)++r3::nDefault;
        if(useCommon)++r3::nCommon;
        ID3D12PipelineState *common=psoR3Common;
        auto *upright=drawnPair && psoUprightDrawn ? psoUprightDrawn : psoUpright;
        auto *uprightStill=drawnPair && psoUprightStillDrawn ? psoUprightStillDrawn : psoUprightStill;
        // Skip both downward-only and blade-only work when their
        // existing tests agree. A refused PSO keeps the prior fallback.
        if(auto *empty=afw_shader::uprightNoBlade(useCommon,specialized,noBlade,psoUprightEmpty,psoUprightEmptyStill)){
            common=empty;
            if(specialized==afw_shader::Mode::Upright)++r3::nFastUprightEmpty;
            else ++r3::nFastUprightEmptyStill;
        }
        else if(useCommon && specialized==afw_shader::Mode::Upright && upright){common=upright; ++r3::nFastUpright;}
        else if(useCommon && down){
            common=down;
            if(down==psoDownMove)++r3::nDownMove;
            else ++r3::nDownBlade;
        }
        else if(useCommon && noBlade && psoNoBlade){
            if(downEmpty){
                common=downEmpty;
                if(downEmpty==psoDownEmpty)++r3::nDownEmpty;
                else ++r3::nDownEmptyStill;
            }else {common=psoNoBlade; ++r3::nFastNoBlade;}
        }
        else if(useCommon && specialized==afw_shader::Mode::Free && psoFree){common=psoFree; ++r3::nFastFree;}
        else if(useCommon && specialized==afw_shader::Mode::UprightStill && uprightStill){common=uprightStill; ++r3::nFastUprightStill;}
        c->SetGraphicsRootSignature(rs); c->SetPipelineState(useCommon ? common : fastR3 ? psoR3Default : r3on ? psoR3 : r2 ? psoR2 : psoR); c->SetGraphicsRootConstantBufferView(0, cba); c->SetGraphicsRoot32BitConstant(1, (srgbTarget(psoFmt) ? 1u : 0u) | (r3on ? g_r3Policy.disabled : 0u) | (r3on && a.cam.heroBit ? 2048u : 0u) | (r3on && b.cam.heroBit ? 4096u : 0u) | (pyr && !r2 && !r3on ? 2u : 0u)   /* audit 0619 note 5: no hole marks for a pyramid that does not run */ | (!self && g_afwOwnStatic ? 4u : 0u) | (g_afwTransGateOwn ? 8u : 0u) | (g_afwTransComp ? 16u : 0u) | (g_afwTransOcc ? 32u : 0u) | (g_afwTStaticOnly ? 64u : 0u) | (g_afwFringeFill ? 384u : 0u) | (g_afwTSubTex ? 512u : 0u) | (g_afwHoleStill ? 1024u : 0u), 0);   // 0.18.38 bit 3: afw_trans_gate_own
        c->SetGraphicsRootDescriptorTable(2, gpuAt(2 * a.tex)); c->SetGraphicsRootDescriptorTable(3, gpuAt(2 * (hasB ? b.tex : a.tex) + 1)); c->SetGraphicsRootDescriptorTable(4, gpuAt(2 * (hasB ? b.tex : a.tex)));
        c->SetGraphicsRootDescriptorTable(5, gpuAt(kMapSrv)); c->SetGraphicsRootDescriptorTable(7, gpuAt(kCnt)); c->SetGraphicsRootDescriptorTable(8, gpuAt(2 * a.tex + 1));   /* 0.18.8 A's depth (the fringe test) */ c->SetGraphicsRootDescriptorTable(9, gpuAt(kESrv));   /* 0.18.12 the edge mask */ c->SetGraphicsRootDescriptorTable(12, gpuAt(kMTSrv)); c->SetGraphicsRootDescriptorTable(13, gpuAt(kMISrv));   /* 0.18.32 the temporal map / index */
        c->SetGraphicsRootDescriptorTable(6, gpuAt(kMapUav)); c->SetGraphicsRootDescriptorTable(10, gpuAt(kEUav)); c->SetGraphicsRootDescriptorTable(11, gpuAt(kMvSrv + (u32)(hasB ? b.tex : a.tex))); c->SetGraphicsRootDescriptorTable(14, gpuAt(kMTUav)); c->SetGraphicsRootDescriptorTable(15, gpuAt(kMIUav)); if (r3::seed[0] && r3::seed[1]) { c->SetGraphicsRootDescriptorTable(16, gpuAt(kS3A)); c->SetGraphicsRootDescriptorTable(17, gpuAt(kS3B)); }   // 0.18.37 every table valid; t6 = B's vectors (the own-static rule); 0.18.53 t9 / t10 resolve 3's seed maps
        if (qh && tsPtr[slot]) c->EndQuery(qh, D3D12_QUERY_TYPE_TIMESTAMP, q0 + 5);
        c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        // Same full viewport throughout. Adjacent half-open scissors
        // partition both color and depth with no overlaps or holes.
        const LONG edge=nasal<0 ? -nasal : nasal;
        if(upgrade) {
            ++repeatStats.patched;
            repeatStats.seedHits+=keepSeeds;
            repeatStats.frame+=u64(W)*H;
            patch.draw(H,[&](int x,int y,int right,int bottom) {
                const D3D12_RECT rect{x,y,right,bottom};
                c->RSSetScissorRects(1,&rect);
                c->DrawInstanced(3,1,0,0);
                ++repeatStats.rects;
                repeatStats.pixels+=u64(right-x)*(bottom-y);
            });
            c->RSSetScissorRects(1,&sc);
            key.guarded=patch.edge;
            key.bands=patch.merged;
        } else if (maskedView && psoR3Guard && !r3bHalf && edge>0 && edge<(LONG)W) {
            const bool skipLeft=nasal<0;
            auto draw=[&](LONG x,LONG y,LONG right,LONG bottom) {
                const D3D12_RECT rect{x,y,right,bottom};
                c->RSSetScissorRects(1,&rect);
                c->DrawInstanced(3,1,0,0);
            };
            const auto part=[&](bool border){
                if(bands.active)bands.draw(border,W,H,draw);
                else if(skipLeft==border)draw(0,0,edge,H);
                else draw(edge,0,W,H);
            };
            part(false);
            c->SetPipelineState(psoR3Guard);
            part(true);
            c->RSSetScissorRects(1,&sc);
            key.guarded=nasal; ++guardDraws; guardColumns+=skipLeft ? edge : W-edge; fullColumns+=W;
            framePixels+=u64(W)*H;
            if(bands.active){
                key.bands=bands;++maskDraws;
                const int previous=skipLeft ? LONG(W)-edge : edge;
                for(int i=0;i<visibility::rows;++i)
                    maskPixels+=u64(previous-bands.right[i]+bands.left[i])*(bands.y(i+1,H)-bands.y(i,H));
            }
        } else c->DrawInstanced(3,1,0,0);
        if (r3on && r3bHalf && r3bq) { r3bHalf = false; c->EndQuery(r3bq, D3D12_QUERY_TYPE_TIMESTAMP, 3); for (int i = 0; i < 16; i++) c->DrawInstanced(3, 1, 0, 0); c->EndQuery(r3bq, D3D12_QUERY_TYPE_TIMESTAMP, 4);   // 0.18.65 the compose 16 x more (same output; the class counters of this one warp x17)
            c->ResolveQueryData(r3bq, D3D12_QUERY_TYPE_TIMESTAMP, 0, 5, r3bRb, 0); r3bUsed = true; }
        if (pyr && !r2 && !r3on) afwpy::run(c, e, cba, W, H, a.tex);   /* 0.18.49 resolve 2 answers its own holes (no pyramid, no edge AA) */   // 0.18.36 inside the resolve's time
        if (!self && !r2 && !r3on && g_afwEdgeAA && afwpy::aaReady(W, H)) afwpy::aa(c, e, cba, W, H, a.tex);   // 0.18.37 the silhouettes anti-aliased
        if (qh && tsPtr[slot]) c->EndQuery(qh, D3D12_QUERY_TYPE_TIMESTAMP, q0 + 6);
        static u32 idTick = 0; if (self && psoId && (++idTick & 15u) == 0u) {   // 0.18.12 the late warp against its own native image (the identity: a still head must give the same picture); 0.18.15 (docs/AFW_REVIEW_0_22_76.md 4): one late warp in 16 - it is a proof, not a feature (0.23 ms each)
            D3D12_RESOURCE_BARRIER ot = barrier(outT[e], D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE); c->ResourceBarrier(1, &ot);
            c->SetComputeRootSignature(rs); c->SetComputeRootConstantBufferView(0, cba); c->SetComputeRoot32BitConstant(1, srgbTarget(psoFmt) ? 1u : 0u, 0);
            c->SetComputeRootDescriptorTable(2, gpuAt(2 * a.tex)); c->SetComputeRootDescriptorTable(4, gpuAt(kOutSrv + (u32)e)); c->SetComputeRootDescriptorTable(7, gpuAt(kCnt));
            c->SetPipelineState(psoId); c->Dispatch((W + 7) / 8, (H + 7) / 8, 1);
            std::swap(ot.Transition.StateBefore, ot.Transition.StateAfter); c->ResourceBarrier(1, &ot); }
        mb[0] = barrier(mapT, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS); mb[1] = barrier(emT, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS); { int n2 = 2; if (mtT && miT) { mb[n2++] = barrier(mtT, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS); mb[n2++] = barrier(miT, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS); } c->ResourceBarrier(n2, mb); }
        // the counters to this slot's readback buffer (read when the slot comes round again)
        D3D12_RESOURCE_BARRIER cb2 = barrier(cnt, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE); c->ResourceBarrier(1, &cb2);
        c->CopyBufferRegion(rb[slot], countOffset(wk), cnt, 0, 32); if (wk == 0) c->CopyBufferRegion(rb[slot], 64, cnt, 32, 64); rbUsed[slot][wk] = true;   /* 0.18.53 CNT[8..15] resolve 3's classes (other eye's warp only) */
        cb2 = barrier(cnt, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS); c->ResourceBarrier(1, &cb2);
        for (int i = 0; i < nb; i++) std::swap(br[i].Transition.StateBefore, br[i].Transition.StateAfter); c->ResourceBarrier(nb, br);
        std::swap(ob.Transition.StateBefore, ob.Transition.StateAfter); std::swap(odb.Transition.StateBefore, odb.Transition.StateAfter); D3D12_RESOURCE_BARRIER bk[2] = {ob, odb}; c->ResourceBarrier(2, bk);
        if (qh && tsPtr[slot]) { c->EndQuery(qh, D3D12_QUERY_TYPE_TIMESTAMP, q0 + kTs - 1); c->ResolveQueryData(qh, D3D12_QUERY_TYPE_TIMESTAMP, q0, kTs, tsRb[slot], (UINT64)wk * kTs * 8); tsUsed[slot][wk] = true; }
        memcpy(capK[e], k, sizeof k); capKOk[e] = true;
        lastKey[e] = key; nWarps++; if (!self) nOtherWarps++; if (hasB) nOwnSrc++;
    } else { nReused++; if (!self) nOtherReused++; }   // 0.18.62 R3-5: the other eye's presents that re-used the last output (same inputs)
    // 4. this eye's result into its swapchain image
    D3D12_RESOURCE_BARRIER ib = barrier(img, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST); c->ResourceBarrier(1, &ib);
    D3D12_TEXTURE_COPY_LOCATION dl{img, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}, sl{outT[e], D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}; c->CopyTextureRegion(&dl, 0, 0, 0, &sl, nullptr);
    std::swap(ib.Transition.StateBefore, ib.Transition.StateAfter); c->ResourceBarrier(1, &ib);
    lastKey[e].displayDst=dst; trace[e].success=true;return true; }
// 0.18.2 the depth layer in AFW: the depth the last warp of eye e wrote (its result's own) into that eye's depth swapchain image (DEPTH_WRITE state)
static bool depthOut(ID3D12GraphicsCommandList *c, int e, ID3D12Resource *dimg) {
    if (!ready || e < 0 || e > 1 || !outD[e] || !dimg || !lastKey[e].ok) return false;
    D3D12_RESOURCE_BARRIER b = barrier(dimg, D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_COPY_DEST); c->ResourceBarrier(1, &b);
    c->CopyResource(dimg, outD[e]);
    std::swap(b.Transition.StateBefore, b.Transition.StateAfter); c->ResourceBarrier(1, &b); nDepthOut++; return true; }
// ... and the native eye's: its render-size depth scaled up to the picture (kept while the image is the same)
static bool nativeDepth(ID3D12GraphicsCommandList *c, int slot, const Src &a, ID3D12Resource *dimg, u32 W, u32 H) {
    if (!ready || !psoDup || slot < 0 || slot > 2 || !dimg || a.tex < 0 || a.tex >= GV_TEXCOUNT || !a.depth || !a.cam.dW || !a.cam.dH || !targets(a.cam.dW, a.cam.dH, W, H)) return false;
    if (outNTex != a.tex || outNFence != a.fence || outNUV[0]!=a.rasterUV[0] || outNUV[1]!=a.rasterUV[1] || outNBarRows!=a.barRows) {
        float k[kConsts]; constants(k, a.cam, nullptr, a.cam.pose, a.cam.fov, W, H, 0.03f, 0, 0);
        k[11]=a.rasterUV[0]; k[15]=a.rasterUV[1]; k[47]=float(a.barRows);
        memcpy(cbPtr + cbDupOff(slot), k, sizeof k); const D3D12_GPU_VIRTUAL_ADDRESS cba = cbuf->GetGPUVirtualAddress() + cbDupOff(slot);   // 0.18.3: its own block - at +256 its 288 bytes overwrote the warp's sz2 / prm (the splat then saw a depth size of 0: an empty map, a black eye)
        D3D12_RESOURCE_BARRIER br[2] = {barrier(a.depth, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE), barrier(outN, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET)}; c->ResourceBarrier(2, br);
        ID3D12DescriptorHeap *hs[1] = {srv}; c->SetDescriptorHeaps(1, hs);
        const D3D12_CPU_DESCRIPTOR_HANDLE rtv = rtvAt(4); c->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
        D3D12_VIEWPORT vp{0, 0, (float)W, (float)H, 0, 1}; D3D12_RECT sc{0, 0, (LONG)W, (LONG)H}; c->RSSetViewports(1, &vp); c->RSSetScissorRects(1, &sc);
        c->SetGraphicsRootSignature(rs); c->SetPipelineState(psoDup); c->SetGraphicsRootConstantBufferView(0, cba); c->SetGraphicsRoot32BitConstant(1, 0, 0);
        c->SetGraphicsRootDescriptorTable(3, gpuAt(2 * a.tex + 1));
        c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST); c->DrawInstanced(3, 1, 0, 0);
        std::swap(br[0].Transition.StateBefore, br[0].Transition.StateAfter); std::swap(br[1].Transition.StateBefore, br[1].Transition.StateAfter); c->ResourceBarrier(2, br);
        outNTex = a.tex; outNFence = a.fence; outNBarRows = a.barRows; memcpy(outNUV,a.rasterUV,sizeof outNUV); }
    D3D12_RESOURCE_BARRIER b = barrier(dimg, D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_COPY_DEST); c->ResourceBarrier(1, &b);
    c->CopyResource(dimg, outN);
    std::swap(b.Transition.StateBefore, b.Transition.StateAfter); c->ResourceBarrier(1, &b); nDepthOut++; return true; }

// ---- 0.18.27 afwl: the other eye's layer over the warp (shared block v30 GvLayer; the game's afwob.h, gotvr.ini afw_other_trans / afw_near_pass) ----
// The game re-rendered this tick's transparents (passes 45 .. 56) for the eye this warp builds (eye B) and published deltaB = what they added to the HDR
// scene (render size, signed) - and, experimental, B's near texels (colour + depth). Composited per pixel (afwmath obComposite; the same equations):
// out = tm(tm_inv(warped) + exposure * deltaB), tm = Reinhard on luminance (the engine's own curve is not known - afw_other_trans_exposure calibrates);
// a near texel nearer than the warp's own depth replaces it. Rendered into compT[e] (warp() keeps outT[e] by key - it must stay unblended), then copied
// into the swapchain image. Any missing piece: the warp as it is (counted)
static const char kLaySrc[] =
    "cbuffer L : register(b0) { float4 l0, l1, l2, lr0, lr1, lr2, ls, ld; };\n"   // 0.22.194 / 0.18.75 owner C: l2 = has A's depth, the occlusion ratio, -, -   // l0 = W, H, layer valid w / its texture width, h / its height; l1 = exposure, has deltaB, has near, target is sRGB (reads / writes linear)
    "Texture2D<float4> WC : register(t0); Texture2D<float> WD : register(t1); Texture2D<float4> LC : register(t2); Texture2D<float> AD : register(t3); Texture2D<float> LZ : register(t4); SamplerState S0 : register(s0);\n"
    "float4 vs(uint id : SV_VertexID) : SV_Position { float2 p = float2((id << 1) & 2, id & 2); return float4(p * float2(2, -2) + float2(-1, 1), 0, 1); }\n"
    "float3 lin(float3 c) { return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4); }\n"
    "float3 enc(float3 c) { return c <= 0.0031308 ? c * 12.92 : 1.055 * pow(max(c, 0.0), 1.0 / 2.4) - 0.055; }\n"
    "float lum(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }\n"
    "float4 ps(float4 pos : SV_Position) : SV_Target {\n"
    "  int2 p = int2(pos.xy); bool srgb = l1.w > 0.5; float3 w = WC.Load(int3(p, 0)).rgb; float3 wl = srgb ? w : lin(w); float3 o = wl;\n"
    "  float2 du = pos.xy / l0.xy; float3 dr = float3(lerp(ld.x,ld.y,du.x),lerp(ld.z,ld.w,du.y),-1.0); float3 sr = float3(dot(lr0.xyz,dr),dot(lr1.xyz,dr),dot(lr2.xyz,dr)); float scale = -sr.z;\n"
    "  if (!(scale > 1e-5)) return float4(w,1); float2 su=float2((sr.x/scale-ls.x)/(ls.y-ls.x),(ls.z-sr.y/scale)/(ls.z-ls.w)); if(any(su<0.0)||any(su>=1.0)) return float4(w,1);\n"
    "  float2 uv = su * l0.zw; float4 lc = LC.SampleLevel(S0, uv, 0); float lz = 0.0;\n"
    "  if (l1.z > 0.5) { uint lw, lh; LZ.GetDimensions(lw, lh); lz = LZ.Load(int3(min(int2(uv * float2(lw, lh)), int2(lw, lh) - 1), 0)); }\n"
    "  if (l1.z > 0.5 && lz > 1e-7) { if ((lz *= scale*l2.z) > WD.Load(int3(p, 0)) && all(lc == lc)) { float3 x = max(l1.x * lc.rgb, 0.0); o = x / (1.0 + lum(x)); } }\n"   // obComposite: the nearer near texel, tone mapped
    // 0.18.75 owner C (resolve 1's occT, the same rule): the layer's transparents were depth-tested against A's depth at this pixel; where the warped eye
    // shows a surface clearly nearer than that (a hand, a post the other eye saw beside), they would be behind it - not added
    "  bool occ = false; if (l2.x > 0.5) { uint aw, ah; AD.GetDimensions(aw, ah); float za = AD.Load(int3(min(int2(su * float2(aw, ah)), int2(aw, ah) - 1), 0)); float zw = WD.Load(int3(p, 0)); occ = zw > 1e-7 && zw > za * scale * l2.y; }\n"
    "  if (occ) { }\n"
    "  else if (l1.y > 0.5 && all(lc == lc) && max(max(abs(lc.r), abs(lc.g)), abs(lc.b)) > 1e-6) { float y = clamp(lum(max(wl, 0.0)), 0.0, 0.999); float3 x = max(max(wl, 0.0) / (1.0 - y) + l1.x * lc.rgb, 0.0); o = x / (1.0 + lum(x)); }\n"   // obTransComposite
    "  o = saturate(o); return float4(srgb ? o : enc(o), 1.0); }\n";
namespace afwl {
static ID3D12PipelineState *pso = nullptr; static bool tried = false; static DXGI_FORMAT fmt = DXGI_FORMAT_UNKNOWN; static u64 nDone = 0, nMiss = 0, nStale = 0, nNoLayer = 0, nOcc = 0;
static bool init() {
    if (pso && fmt == psoFmt) return true; if (tried && fmt == psoFmt) return false; tried = true; fmt = psoFmt; if (pso) { pso->Release(); pso = nullptr; }
    if (!rs) return false; HMODULE dc = LoadLibraryW(L"d3dcompiler_47.dll"); FnCompileA comp = dc ? (FnCompileA)(void *)GetProcAddress(dc, "D3DCompile") : nullptr; if (!comp) return false;
    ID3DBlob *bv = nullptr, *bp = nullptr, *err = nullptr;
    if (FAILED(comp(kLaySrc, sizeof kLaySrc - 1, "afwl", nullptr, nullptr, "vs", "vs_5_0", 0, 0, &bv, &err)) || (err && (err->Release(), err = nullptr, false)) || FAILED(comp(kLaySrc, sizeof kLaySrc - 1, "afwl", nullptr, nullptr, "ps", "ps_5_0", 0, 0, &bp, &err))) {
        logf("AFW: the layer composite's shader failed (%s) -> no layer composite", err ? (const char *)err->GetBufferPointer() : "?"); if (err) err->Release(); if (bv) bv->Release(); if (bp) bp->Release(); return false; }
    if (err) err->Release();
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pd{}; pd.pRootSignature = rs; pd.VS = {bv->GetBufferPointer(), bv->GetBufferSize()}; pd.PS = {bp->GetBufferPointer(), bp->GetBufferSize()};
    pd.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL; pd.SampleMask = 0xFFFFFFFFu; pd.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; pd.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; pd.RasterizerState.DepthClipEnable = TRUE;
    pd.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; pd.NumRenderTargets = 1; pd.RTVFormats[0] = psoFmt; pd.SampleDesc.Count = 1;
    const HRESULT hr = dev->CreateGraphicsPipelineState(&pd, IID_PPV_ARGS(&pso)); bv->Release(); bp->Release();
    if (FAILED(hr)) { logf("AFW: the layer composite's pipeline failed 0x%08lx", (unsigned long)hr); pso = nullptr; return false; }
    logf("AFW: the other eye's layer composite ready (target format %d)", (int)psoFmt); return true; }
// after warp(c, slot, e, ...) built eye e into img: the layer L (its colour / depth images lc / lz, the eye image size tw x th) over it
static float occRatio = 1.18f;   /* 0.18.75 owner C afw_layer_occlusion: the warped eye's surface nearer than A's at the pixel by this ratio (reversed Z) keeps the layer out; 0 = off */
static bool composite(ID3D12GraphicsCommandList *c, int slot, int e, const GvLayer &L, ID3D12Resource *lc, ID3D12Resource *lz, u32 tw, u32 th, ID3D12Resource *img, u32 W, u32 H, float exposure, const afw_layer_view::Mapping &view, float targetNear, int aTex = -1) {
    if (!ready || slot < 0 || slot > 2 || e < 0 || e > 1 || !img || !lc || !outT[e] || !outD[e] || W != outW || H != outH || !(L.nearM>0) || !(targetNear>0) || !L.w || !L.h || L.w > tw || L.h > th || !init()) return false;
    const bool hasNear = (L.flags & GV_LAYER_NEAR) && lz, hasTrans = (L.flags & GV_LAYER_TRANS) != 0; if (!hasNear && !hasTrans) return false;
    if (!compT[e]) { D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC o{}; o.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; o.Width = W; o.Height = H; o.DepthOrArraySize = 1; o.MipLevels = 1; o.Format = psoFmt; o.SampleDesc.Count = 1; o.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &o, D3D12_RESOURCE_STATE_COPY_SOURCE, nullptr, IID_PPV_ARGS(&compT[e])))) { compT[e] = nullptr; return false; }
        D3D12_RENDER_TARGET_VIEW_DESC rv{}; rv.Format = psoFmt; rv.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D; dev->CreateRenderTargetView(compT[e], &rv, rtvAt(5 + e)); }
    {   // this ring slot's two layer views (the slot's last list has finished - the host waited for its fence)
        D3D12_SHADER_RESOURCE_VIEW_DESC sv{}; sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; sv.Texture2D.MipLevels = 1;
        sv.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; dev->CreateShaderResourceView(lc, &sv, cpuAt(kLaySrv + 2 * (u32)slot)); sv.Format = DXGI_FORMAT_R32_FLOAT; dev->CreateShaderResourceView(hasNear ? lz : nullptr, &sv, cpuAt(kLaySrv + 2 * (u32)slot + 1)); }
    const bool occOn = aTex >= 0 && aTex < GV_TEXCOUNT && occRatio > 1.0f; if (occOn) nOcc++;
    float k[32] = {(float)W, (float)H, (float)L.w / (float)tw, (float)L.h / (float)th, exposure, hasTrans ? 1.0f : 0.0f, hasNear ? 1.0f : 0.0f, srgbTarget(psoFmt) ? 1.0f : 0.0f, occOn ? 1.0f : 0.0f, occRatio, targetNear/L.nearM, 0.0f};
    memcpy(k+12,view.rotation,48);memcpy(k+24,view.sourceTan,16);memcpy(k+28,view.targetTan,16);
    const UINT64 cbo = (UINT64)slot * kCbSlot + 1536u; memcpy(cbPtr + cbo, k, sizeof k);
    D3D12_RESOURCE_BARRIER b0[3] = {barrier(outT[e], D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE), barrier(outD[e], D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE), barrier(compT[e], D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET)};
    c->ResourceBarrier(3, b0);
    ID3D12DescriptorHeap *hs[1] = {srv}; c->SetDescriptorHeaps(1, hs); c->SetGraphicsRootSignature(rs); c->SetPipelineState(pso);
    c->SetGraphicsRootConstantBufferView(0, cbuf->GetGPUVirtualAddress() + cbo);
    c->SetGraphicsRootDescriptorTable(2, gpuAt(kOutSrv + (u32)e)); c->SetGraphicsRootDescriptorTable(3, gpuAt(kOutDSrv + (u32)e)); c->SetGraphicsRootDescriptorTable(4, gpuAt(kLaySrv + 2 * (u32)slot)); c->SetGraphicsRootDescriptorTable(8, gpuAt(kLaySrv + 2 * (u32)slot + 1));
    // the root signature's other tables must point at valid descriptors too (t3 the map, t5 the edge mask, u0 .. u2): the warp's own
    c->SetGraphicsRootDescriptorTable(5, occOn ? gpuAt(2 * (u32)aTex + 1) : gpuAt(kMapSrv)); c->SetGraphicsRootDescriptorTable(6, gpuAt(kMapUav)); c->SetGraphicsRootDescriptorTable(7, gpuAt(kCnt)); c->SetGraphicsRootDescriptorTable(9, gpuAt(kESrv)); c->SetGraphicsRootDescriptorTable(10, gpuAt(kEUav));   /* 0.18.75 t3 = A's depth for the occlusion check */
    D3D12_CPU_DESCRIPTOR_HANDLE rt = rtvAt(5 + e); c->OMSetRenderTargets(1, &rt, FALSE, nullptr);
    D3D12_VIEWPORT vp{0, 0, (float)W, (float)H, 0, 1}; D3D12_RECT sc{0, 0, (LONG)W, (LONG)H}; c->RSSetViewports(1, &vp); c->RSSetScissorRects(1, &sc); c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST); c->DrawInstanced(3, 1, 0, 0);
    for (auto &b : b0) std::swap(b.Transition.StateBefore, b.Transition.StateAfter); c->ResourceBarrier(3, b0);
    D3D12_RESOURCE_BARRIER ib = barrier(img, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST); c->ResourceBarrier(1, &ib);
    D3D12_TEXTURE_COPY_LOCATION dl{img, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}, sl{compT[e], D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}; c->CopyTextureRegion(&dl, 0, 0, 0, &sl, nullptr);
    std::swap(ib.Transition.StateBefore, ib.Transition.StateAfter); c->ResourceBarrier(1, &ib); nDone++; return true; }
} // namespace afwl
// ---- 0.18.34 afwp: the pair's late warp, cheap (S6, gotvr.ini pair_late_warp; the owner 2026-11-04: "W2 and S6 are okay - get their GPU time down") ----
// The S6 warp of 0.18.33 ran the whole AFW chain per eye (clear, edge mask, splat with atomics, the resolve's hole search, the kept result, its copy):
// 1.2-3.4 ms per warp in the simulator against the 0.5 ms budget. A pair's late warp moves the image by a few mm / tenths of a degree: no cross-eye
// synthesis, no holes worth filling. So: one full-screen pass straight into the swapchain image, each output pixel marches its own display ray
// through the native image's depth (afwref.h pairWarp: 0.2 m to infinity, 1-16 steps by the parallax - one for a pure turn - the first crossing ON
// a surface, a revealed background taken from beside the near thing), one colour sample, no kept result, no copy. Scored against the full warp
// (afwscore --selftest, AFW_LATE=1 on captures): no worse anywhere. In the diagnostic A/B run, one warp in 16 goes through the kept result for its comparison.
#include "hdr_eye_decode.h"
static const char kPairSrc[] =
    GOTVR_HDR_EYE_HLSL
    "cbuffer K : register(b0) { float4 aP, aR0, aR1, aR2, aT, bP, bR0, bR1, bR2, bT, dP, dR0, dR1, dR2, dT, sz, sz2, prm; };\n"
    "cbuffer W : register(b1) { uint which; };\n"
    "Texture2D<float4> CA : register(t0); Texture2D<float> DS : register(t1); SamplerState S0 : register(s0);\n"
    "RWTexture2D<float> TW : register(u3); RWTexture2D<float> DW : register(u4); Texture2D<float> TS : register(t7); Texture2D<float> DD : register(t8);\n"   // the nearest depth per 32 x 32 tile, and that dilated by 2 tiles
    "groupshared float gm[64], g3[16], g4[4];\n"
    // 0.18.35 the max-depth pyramid in one atlas (TW): level 2 (4 x 4 texel cells) at (0, 0), 3 at (w2, 0), 4 at (w2, h3), 5 (the 32 x 32 tiles) at (w2, h3 + h4)
    "int2 hzS(int l) { int2 z = int2(sz2.xy); return (z + (1 << l) - 1) >> l; }\n"
    "int2 hzO(int l) { return l == 2 ? int2(0, 0) : l == 3 ? int2(hzS(2).x, 0) : l == 4 ? int2(hzS(2).x, hzS(3).y) : int2(hzS(2).x, hzS(3).y + hzS(4).y); }\n"
    "[numthreads(8, 8, 1)] void tmax(uint3 gid : SV_GroupID, uint3 gt : SV_GroupThreadID) { int2 b = int2(gid.xy) * 32 + int2(gt.xy) * 4, mx = int2(sz2.xy) - 1; float m = 0.0;\n"
    // The active guide can occupy a subrect of the colour-sized depth
    // allocation. Use the *allocation* for normalisation and repeat the last
    // valid texel at subrect edges, never sample uninitialised padding.
    "  uint aw,ah; DS.GetDimensions(aw,ah);\n"
    "  if (all(b + 3 <= mx)) {\n"
    "    float2 inv = 1.0 / float2(aw,ah), p = float2(b + 1) * inv;\n"
    "    float4 a = max(DS.GatherRed(S0,p),DS.GatherRed(S0,p,int2(2,0)));\n"
    "    float4 c = max(DS.GatherRed(S0,p,int2(0,2)),DS.GatherRed(S0,p,int2(2,2)));\n"
    "    float4 h = max(a,c); m = max(0.0,max(max(h.x,h.y),max(h.z,h.w)));\n"
    "  } else {\n"
    "  [unroll] for (int y = 0; y < 4; y++) [unroll] for (int x = 0; x < 4; x++) m = max(m, DS.Load(int3(min(b + int2(x, y), mx), 0)));\n"
    "  }\n"
    "  int2 c2 = int2(gid.xy) * 8 + int2(gt.xy); if (all(c2 < hzS(2))) TW[c2] = m;\n"
    "  uint i = gt.y * 8 + gt.x; gm[i] = m; GroupMemoryBarrierWithGroupSync();\n"
    "  if (gt.x < 4 && gt.y < 4) { uint j = gt.y * 16 + gt.x * 2; float m3 = max(max(gm[j], gm[j + 1]), max(gm[j + 8], gm[j + 9])); int2 c3 = int2(gid.xy) * 4 + int2(gt.xy); if (all(c3 < hzS(3))) TW[hzO(3) + c3] = m3; g3[gt.y * 4 + gt.x] = m3; }\n"
    "  GroupMemoryBarrierWithGroupSync();\n"
    "  if (gt.x < 2 && gt.y < 2) { uint j = gt.y * 8 + gt.x * 2; float m4 = max(max(g3[j], g3[j + 1]), max(g3[j + 4], g3[j + 5])); int2 c4 = int2(gid.xy) * 2 + int2(gt.xy); if (all(c4 < hzS(4))) TW[hzO(4) + c4] = m4; g4[gt.y * 2 + gt.x] = m4; }\n"
    "  GroupMemoryBarrierWithGroupSync();\n"
    "  if (i == 0) TW[hzO(5) + int2(gid.xy)] = max(max(g4[0], g4[1]), max(g4[2], g4[3])); }\n"
    "[numthreads(8, 8, 1)] void tdil(uint3 id : SV_DispatchThreadID) { int2 tc = (int2(sz2.xy) + 31) / 32; if (id.x >= (uint)tc.x || id.y >= (uint)tc.y) return; float m = 0.0;\n"
    "  [unroll] for (int y = -2; y <= 2; y++) [unroll] for (int x = -2; x <= 2; x++) m = max(m, TS.Load(int3(hzO(5) + clamp(int2(id.xy) + int2(x, y), int2(0, 0), tc - 1), 0)));\n"
    "  DW[id.xy] = m; }\n"
    "float3 rotR(float4 r0, float4 r1, float4 r2, float3 v) { return float3(dot(r0.xyz, v), dot(r1.xyz, v), dot(r2.xyz, v)); }\n"
    "float3 rotT(float4 r0, float4 r1, float4 r2, float3 v) { return r0.xyz * v.x + r1.xyz * v.y + r2.xyz * v.z; }\n"
    "float3 ray(float4 T, float2 uv) { return float3(T.x + uv.x * (T.y - T.x), T.z - uv.y * (T.z - T.w), -1.0); }\n"
    "float2 proj(float4 T, float3 q) { float z = max(-q.z, 1e-6); float2 t = q.xy / z; return float2((t.x - T.x) / (T.y - T.x), (T.z - t.y) / (T.z - T.w)); }\n"
    "float3 lin(float3 c) { return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4); }\n"
    "float4 vs(uint id : SV_VertexID) : SV_Position { float2 p = float2((id << 1) & 2, id & 2); return float4(p * float2(2, -2) + float2(-1, 1), 0, 1); }\n"
    "float dAt(float2 u) { return DS.Load(int3(clamp(int2(u * sz2.xy), int2(0, 0), int2(sz2.xy) - 1), 0)); }\n"
    "float2 at(float3 o3, float3 wa, float rz) { float z = 1.0 / max(rz, 1e-6); float t = max((-z - o3.z) / wa.z, 0.0); return proj(aT, o3 + wa * t); }\n"   // the display ray's point at A-depth 1 / rz, in A
    "float qmax(float2 u0, float2 u1) { float2 a = min(u0, u1) * sz2.xy, b = max(u0, u1) * sz2.xy; if (!(a.x > -1e6 && a.y > -1e6 && b.x < 1e6 && b.y < 1e6)) return -1.0;\n"
    "  int2 z = int2(sz2.xy) - 1; int2 p0 = clamp(int2(floor(a)) - 1, int2(0, 0), z), p1 = clamp(int2(floor(b)) + 1, int2(0, 0), z);\n"
    "  int l=2;\n"
    "  [unroll] for(int s=2;s<=5;++s) l+=any((p1>>s)-(p0>>s)>1)?1:0;\n"
    "  if(l>5)return -1.0;\n"
    "  int2 lo=p0>>l, hi=p1>>l, diff=hi-lo;\n"
    "  uint tw,th;TS.GetDimensions(tw,th);\n"
    "  float2 p = float2(hzO(l)+lo+1) / float2(tw,th);\n"
    // Gather components are lower left, lower right, upper right, upper left.
    // Mask the unused row/column so adjacent atlas levels never contribute.
    "  float4 v=TS.GatherRed(S0,p);\n"
    "  float m = diff.x!=0 ? max(v.w,v.z) : v.w;\n"
    "  return diff.y!=0 ? max(m, diff.x!=0 ? max(v.x,v.y) : v.x) : m; }\n"
    "bool behindAt(float3 o3, float3 wa, float2 inf, float rz, out float sRz) { float d = dAt(rz > 0.0 ? at(o3, wa, rz) : inf); sRz = d > 1e-7 ? d / aP.w : 0.0; return d > 1e-7 && rz <= sRz; }\n"
    // The root word remains 0/1 for ordinary targets. HDR supplies the bit pattern of paper white in nits.
    "float4 pairColor(float4 value) { [branch] if (which > 1u) return eyeHDR(value, asfloat(which));\n"
    "  return float4(which == 1u ? lin(value.rgb) : value.rgb, value.a); }\n"
    "float4 ps(float4 pos : SV_Position) : SV_Target {\n"
    "  int dm = (int)(prm.y + 0.5); if (dm == 90) { float4 c0 = CA.SampleLevel(S0, pos.xy / sz.xy, 0); return pairColor(c0); }\n"   // research (pair_late_ab): the same pass without the march - what a full-screen pass costs here
    "  float3 wa = rotT(aR0, aR1, aR2, rotR(dR0, dR1, dR2, ray(dT, pos.xy / sz.xy))); float3 o3 = rotT(aR0, aR1, aR2, dP.xyz - aP.xyz); float2 inf = proj(aT, wa); float2 uv = inf;\n"
    "  if (wa.z < -1e-6) {\n"
    "    float rzn = 5.0, rzMax = 1e9; bool small = length(o3) <= 0.008; if (small) { int2 tc = (int2(sz2.xy) + 31) / 32; rzMax = DD.Load(int3(clamp(int2(inf * sz2.xy) / 32, int2(0, 0), tc - 1), 0)) / aP.w; rzn = clamp(rzMax * 1.02 + 0.02, 0.02, 10.0); }\n"   // 0.18.34 from just before the nearest thing within 2 tiles (64-96 depth texels; a move under 8 mm)
    "    float2 un = at(o3, wa, rzn);\n"
    "    if (small && dm != 93) { float m = qmax(un, inf); if (m >= 0.0) { float r2 = m / aP.w * 1.02; if (r2 < rzn) { rzn = max(r2, 1e-4); un = at(o3, wa, rzn); } } }\n"   // 0.18.35 hi-Z: the nearest thing on the ray's own path
    "    float L0 = length((un - inf) * sz2.xy);\n"
    "    if (L0 < 1.0 || dm == 91) { float d = dAt(inf); if (d > 1e-7) { float t = (-(aP.w / d) - o3.z) / wa.z; if (t > 0.0) uv = proj(aT, o3 + wa * t); } }\n"   // the whole ray within one depth texel (a turn, a sub-mm move): one fixed-point step
    "    else {\n"
    // 0.18.34 (references: joeyhodge DIBR's 2 fixed-point steps; Lee et al. 2018 bounded search): the fixed point from the rotation-only guess first; converged with
    // nothing nearer in the region = the answer; else the march covers only the depths between it and the nearest thing, in steps of 2 depth texels
    "    float df = dAt(inf); float2 uf = inf; bool conv = !(df > 1e-7);\n"
    "    [loop] for (int k2 = 0; k2 < 3 && !conv; k2++) { float2 u2 = at(o3, wa, df / aP.w); float d2 = dAt(u2); uf = u2; if (abs(d2 - df) <= 0.01 * df) conv = true; df = d2; if (!(df > 1e-7)) break; }\n"
    "    float rzLow = conv && df > 1e-7 ? df / aP.w : 0.0; bool clr = false;\n"
    "    if (small && dm != 93) { float m = qmax(un, rzLow > 0.0 ? at(o3, wa, rzLow) : inf); if (m >= 0.0) { float mr = m / aP.w; if (conv && mr <= rzLow * 1.01) clr = true; else if (mr * 1.02 < rzn) { rzn = max(mr * 1.02, rzLow); un = at(o3, wa, rzn); } } }\n"   // 0.18.35 nothing nearer than the fixed point's surface on the path: done
    "    if ((conv && small && (rzMax <= rzLow * 1.01 || clr)) || dm == 92) uv = conv ? uf : inf;\n"
    "    else {\n"
    "    float2 ul = rzLow > 0.0 ? at(o3, wa, rzLow) : inf; int n = min(32, max(1, (int)ceil(length((un - ul) * sz2.xy) / 2.0))); float span = rzn - rzLow;\n"
    "    bool hit = false, behind = false; float lo = rzn, hi = rzn, fbF = rzn, fbB = rzn, prevS = 0.0;\n"
    // For larger head translations, do not start 32 steps away on every
    // background pixel. Only skip a prefix proved empty by the existing
    // 5x5 maximum-depth tiles. With the ray in front of the source camera
    // throughout, its screen coordinates stay between the two projections.
    // Expand that box for rounding, and fall back to tap 0 if it won't fit.
    // Use the original step grid and start one sample before a crossing, so
    // the previous-depth edge check and refinement see the same samples.
    "    int firstTap=0;\n"
    "    [branch] if(!small && n>=6 && span>0.01 && (rzn+1e-3)*o3.z > -0.999) {\n"
    "      int2 z=int2(sz2.xy)-1; float2 a=min(un,ul)*sz2.xy, b=max(un,ul)*sz2.xy;\n"
    "      int2 p0=clamp(int2(floor(a))-2,0,z), p1=clamp(int2(floor(b))+2,0,z);\n"
    "      int2 tile=(p0+p1)>>6;\n"
    "      if(all((p1>>5)-tile<=2) && all(tile-(p0>>5)<=2) && all(a > -1e6) && all(b < 1e6)) {\n"
    "        float ceiling=DD.Load(int3(tile,0))/aP.w;\n"
    "        firstTap=max(firstTap,clamp((int)((rzn-ceiling*1.001-0.001)*n/span),0,n-1));\n"
    "      }\n"
    "    }\n"
    "    [loop] for (int i = firstTap; i <= n && !hit; i++) { float rz = rzn - span * (float)i / n, sRz; bool bh = behindAt(o3, wa, inf, rz, sRz);\n"
    "      if (!bh && i > 0 && rz < prevS) { float r0 = lo; [loop] for (int j = 1; j < 4 && !bh; j++) { float rj = r0 + (rz - r0) * (float)j / 4.0; float sj; if (behindAt(o3, wa, inf, rj, sj)) { bh = true; rz = rj; sRz = sj; } else lo = rj; } }\n"   // past the depth the last step saw: four sub-steps (a near edge between)
    "      float sNow = sRz; if (!bh) { if (i == n && sNow == 0.0 && rzLow == 0.0) { hi = 0.0; hit = true; } else lo = rz; prevS = sNow; continue; }\n"
    "      if (small && i == n && conv && rzLow > 0.0 && bh && prevS <= rzLow * 1.05) { hi = rzLow; hit = true; break; }\n"   // reached the fixed point's own surface on a smooth last step: its answer, no halvings
    // Keep the depth fetched at hi instead of reading that texel again.
    "      float crossDepth=sRz; hi = rz; if (i > 0) { [unroll] for (int j = 0; j < 4; j++) { float m = 0.5 * (lo + hi); float sm; if (behindAt(o3, wa, inf, m, sm)) {hi = m;crossDepth=sm;} else lo = m; } }\n"   // four halvings to the crossing
    "      float ds=crossDepth; if (i == 0 || ds - hi <= span / n * 0.125 + 0.01 * ds) hit = true;\n"   // on a surface = the hit
    "      else { if (!behind) { fbF = lo; fbB = hi; } behind = true; lo = rz; prevS = sNow; } }\n"   // passed behind a near thing: march on
    "    if (hit && conv && rzLow > 0.0 && hi == rzLow) uv = uf;\n"
    "    else if (hit) { uv = hi > 0.0 ? at(o3, wa, hi) : inf; float d = dAt(uv); if (d > 1e-7) { float t = (-(aP.w / d) - o3.z) / wa.z; if (t > 0.0) { float2 u2 = proj(aT, o3 + wa * t); if (dAt(u2) >= 0.98 * d) uv = u2; } } }\n"
    "    else if (behind) { uv = at(o3, wa, fbF); float2 e = (uv - at(o3, wa, fbB)) * sz.xy; float el = length(e); if (el > 1e-6) uv += e / el / sz.xy; }\n"
    "    else uv = conv ? uf : inf; } }\n"
    "  }\n"
    // A late turn can expose pixels outside the rendered eye. CLAMP stretches
    // the last row/column across that region (bright, watery peripheral trails).
    // No source image exists there; keep uncovered pixels black, not invented.
    "  if (!(wa.z < -1e-6 && all(uv >= 0.0) && all(uv <= 1.0))) return float4(0, 0, 0, 1);\n"
    "  float4 c = CA.SampleLevel(S0, uv, 0); return pairColor(c); }\n";
// 0.18.34 S6's baseline: the plain copy of an eye image into its swapchain image (what a pair shown without a late warp costs), timed in the same
// conditions - the warp's own GPU time on a GPU the game keeps busy is mostly the game's work in between; the warp's real price is the difference
static bool tBenchReady() { if (tbq && tbP) return true; if (!dev) return false; D3D12_QUERY_HEAP_DESC qd{}; qd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP; qd.Count = 3; if (FAILED(dev->CreateQueryHeap(&qd, IID_PPV_ARGS(&tbq)))) { tbq = nullptr; return false; }
    tbRb = buffer(D3D12_HEAP_TYPE_READBACK, 256, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_FLAG_NONE); void *p = nullptr; if (!tbRb || FAILED(tbRb->Map(0, nullptr, &p))) return false; tbP = (u64 *)p; if (!tsFreq && queue) queue->GetTimestampFrequency(&tsFreq); return true; }
static bool r3BenchReady() { if (r3bq && r3bP) return true; if (!dev) return false; D3D12_QUERY_HEAP_DESC qd{}; qd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP; qd.Count = 5; if (FAILED(dev->CreateQueryHeap(&qd, IID_PPV_ARGS(&r3bq)))) { r3bq = nullptr; return false; }
    r3bRb = buffer(D3D12_HEAP_TYPE_READBACK, 256, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_FLAG_NONE); void *p = nullptr; if (!r3bRb || FAILED(r3bRb->Map(0, nullptr, &p))) { if (r3bRb) { r3bRb->Release(); r3bRb = nullptr; } r3bq->Release(); r3bq = nullptr; return false; }   /* 0.18.71 audit 0321 note 6: no heap per call on a failed buffer */ r3bP = (u64 *)p; if (!tsFreq && queue) queue->GetTimestampFrequency(&tsFreq); return true; }
static bool r3BenchResult(double &sa, double &sb, double &cm) { if (!r3bUsed || !r3bP || !tsFreq) return false; r3bUsed = false; if (!(r3bP[1] > r3bP[0] && r3bP[2] > r3bP[1] && r3bP[4] > r3bP[3])) return false; const double f = 1000.0 / (double)tsFreq / 16.0;
    sa = (double)(r3bP[1] - r3bP[0]) * f; sb = (double)(r3bP[2] - r3bP[1]) * f; cm = (double)(r3bP[4] - r3bP[3]) * f; return true; }
static bool tBenchResult(double &clrMs, double &tMs) { if (!tbUsed || !tbP || !tsFreq) return false; tbUsed = false; if (!(tbP[1] > tbP[0] && tbP[2] > tbP[1])) return false; const double f = 1000.0 / (double)tsFreq / 16.0; clrMs = (double)(tbP[1] - tbP[0]) * f; tMs = (double)(tbP[2] - tbP[1]) * f; return true; }
namespace cpyt {
static ID3D12QueryHeap *qh = nullptr; static ID3D12Resource *rb = nullptr; static u64 *rbP = nullptr; static bool used[6] = {}; static u64 ticks = 0, n = 0; static bool tried = false;
static bool ready() { if (qh && rbP) return true; if (tried || !dev) return false; tried = true; D3D12_QUERY_HEAP_DESC qd{}; qd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP; qd.Count = 12; if (FAILED(dev->CreateQueryHeap(&qd, IID_PPV_ARGS(&qh)))) { qh = nullptr; return false; }
    rb = buffer(D3D12_HEAP_TYPE_READBACK, 256, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_FLAG_NONE); void *p = nullptr; if (!rb || FAILED(rb->Map(0, nullptr, &p))) return false; rbP = (u64 *)p; if (!tsFreq && queue) queue->GetTimestampFrequency(&tsFreq); return true; }
static void begin(ID3D12GraphicsCommandList *c, int slot, int e) { if (slot < 0 || slot > 2 || e < 0 || e > 1 || !ready()) return; const int k = slot * 2 + e;
    if (used[k]) { used[k] = false; const u64 t0 = rbP[2 * k], t1 = rbP[2 * k + 1]; if (t1 > t0 && t1 - t0 < 100000000ull) { ticks += t1 - t0; n++; } }   // this slot's list of 3 frames ago has run (the host waited for it)
    c->EndQuery(qh, D3D12_QUERY_TYPE_TIMESTAMP, (UINT)(2 * k)); }
static void end(ID3D12GraphicsCommandList *c, int slot, int e) { if (slot < 0 || slot > 2 || e < 0 || e > 1 || !qh || !rbP) return; const int k = slot * 2 + e;
    c->EndQuery(qh, D3D12_QUERY_TYPE_TIMESTAMP, (UINT)(2 * k + 1)); c->ResolveQueryData(qh, D3D12_QUERY_TYPE_TIMESTAMP, (UINT)(2 * k), 2, rb, (UINT64)k * 16); used[k] = true; }
static double msAvg(u64 &t0, u64 &n0) { const u64 dt = ticks - t0, dn = n - n0; t0 = ticks; n0 = n; return dn && tsFreq ? 1000.0 * (double)dt / (double)tsFreq / (double)dn : 0.0; }
} // namespace cpyt
namespace afwp {
static ID3D12PipelineState *pso = nullptr; static bool tried = false; static DXGI_FORMAT fmt = DXGI_FORMAT_UNKNOWN; static ID3D12DescriptorHeap *rtv = nullptr; static u32 rtvSz = 0;
static u64 nDirect = 0, nProof = 0; static u32 tick = 0; static int dbg = 0; static ID3D12PipelineState *psoTMax = nullptr, *psoTDil = nullptr; static ID3D12Resource *tileT = nullptr, *dilT = nullptr; static u32 tileW = 0, tileH = 0, pyrDW = 0, pyrDH = 0;   // 0.18.34 the nearest-depth tiles; 0.18.35 tileT = the max-depth pyramid atlas
// 0.18.35 research pair_late_bench: the host's GPU timestamps share the GPU with the game - a pass over ~0.1 ms is often cut by the game's own work and
// reads 2-5 x long (the same variant 0.5 or 1.1 ms in turn). The bench draws the cheap warp, its one-step variant and the plain full-screen pass 16 x
// back to back in one list: each block suffers the same sharing, so their RATIO is the warp's real price in plain passes
static ID3D12QueryHeap *bqh = nullptr; static ID3D12Resource *brb = nullptr; static u64 *brbP = nullptr; static bool benchReq = false, bUsed = false; enum { kBench = 16 };
static bool benchReady() { if (bqh && brbP) return true; if (!dev) return false; D3D12_QUERY_HEAP_DESC qd{}; qd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP; qd.Count = 4; if (FAILED(dev->CreateQueryHeap(&qd, IID_PPV_ARGS(&bqh)))) { bqh = nullptr; return false; }
    brb = buffer(D3D12_HEAP_TYPE_READBACK, 256, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_FLAG_NONE); void *p = nullptr; if (!brb || FAILED(brb->Map(0, nullptr, &p))) return false; brbP = (u64 *)p; if (!tsFreq && queue) queue->GetTimestampFrequency(&tsFreq); return true; }
static bool benchResult(double &warpMs, double &stepMs, double &plainMs) { if (!bUsed || !brbP || !tsFreq) return false; bUsed = false; const u64 *t = brbP; if (!(t[1] > t[0] && t[2] > t[1] && t[3] > t[2])) return false;
    const double f = 1000.0 / (double)tsFreq / (double)kBench; warpMs = (double)(t[1] - t[0]) * f; stepMs = (double)(t[2] - t[1]) * f; plainMs = (double)(t[3] - t[2]) * f; return true; }
static bool tiles(u32 dw, u32 dh) { const u32 tw = (dw + 31) / 32, th = (dh + 31) / 32; if (tileT && dilT && tw == tileW && th == tileH && dw == pyrDW && dh == pyrDH) return true; if((tileT || dilT) && !gpuIdle()) return false; if (tileT) { tileT->Release(); tileT = nullptr; } if (dilT) { dilT->Release(); dilT = nullptr; }
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = tw; d.Height = th; d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = DXGI_FORMAT_R32_FLOAT; d.SampleDesc.Count = 1; d.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    D3D12_RESOURCE_DESC da = d; { auto sz = [](u32 v, int l) { return (v + (1u << l) - 1) >> l; }; da.Width = sz(dw, 2) + sz(dw, 3); da.Height = std::max(sz(dh, 2), sz(dh, 3) + sz(dh, 4) + sz(dh, 5)); }   // 0.18.35 the pyramid atlas (levels 2-5)
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &da, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, nullptr, IID_PPV_ARGS(&tileT))) || FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, nullptr, IID_PPV_ARGS(&dilT)))) { if (tileT) tileT->Release(); tileT = nullptr; dilT = nullptr; return false; }
    D3D12_UNORDERED_ACCESS_VIEW_DESC u{}; u.Format = DXGI_FORMAT_R32_FLOAT; u.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D; D3D12_SHADER_RESOURCE_VIEW_DESC v{}; v.Format = DXGI_FORMAT_R32_FLOAT; v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; v.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; v.Texture2D.MipLevels = 1;
    dev->CreateUnorderedAccessView(tileT, nullptr, &u, cpuAt(kPTUav)); dev->CreateShaderResourceView(tileT, &v, cpuAt(kPTSrv)); dev->CreateUnorderedAccessView(dilT, nullptr, &u, cpuAt(kPDUav)); dev->CreateShaderResourceView(dilT, &v, cpuAt(kPDSrv)); tileW = tw; tileH = th; pyrDW = dw; pyrDH = dh; return true; }   // the constants' debug word (0)
static bool init() {
    if (pso && fmt == psoFmt) return true; if (tried && fmt == psoFmt) return false; tried = true; fmt = psoFmt; if (pso) { pso->Release(); pso = nullptr; }
    if (!rs) return false; HMODULE dc = LoadLibraryW(L"d3dcompiler_47.dll"); FnCompileA comp = dc ? (FnCompileA)(void *)GetProcAddress(dc, "D3DCompile") : nullptr; if (!comp) return false;
    ID3DBlob *bv = nullptr, *bp = nullptr, *err = nullptr;
    if (FAILED(comp(kPairSrc, sizeof kPairSrc - 1, "afwp", nullptr, nullptr, "vs", "vs_5_0", 0, 0, &bv, &err)) || (err && (err->Release(), err = nullptr, false)) || FAILED(comp(kPairSrc, sizeof kPairSrc - 1, "afwp", nullptr, nullptr, "ps", "ps_5_0", 0, 0, &bp, &err))) {
        logf("PAIRWARP: the cheap warp's shader failed (%s) -> the full warp", err ? (const char *)err->GetBufferPointer() : "?"); if (err) err->Release(); if (bv) bv->Release(); if (bp) bp->Release(); return false; }
    if (err) err->Release();
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pd{}; pd.pRootSignature = rs; pd.VS = {bv->GetBufferPointer(), bv->GetBufferSize()}; pd.PS = {bp->GetBufferPointer(), bp->GetBufferSize()};
    pd.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL; pd.SampleMask = 0xFFFFFFFFu; pd.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; pd.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; pd.RasterizerState.DepthClipEnable = TRUE;
    pd.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; pd.NumRenderTargets = 1; pd.RTVFormats[0] = psoFmt; pd.SampleDesc.Count = 1;
    HRESULT hr = dev->CreateGraphicsPipelineState(&pd, IID_PPV_ARGS(&pso)); bv->Release(); bp->Release();
    if (FAILED(hr)) { logf("PAIRWARP: the cheap warp's pipeline failed 0x%08lx -> the full warp", (unsigned long)hr); pso = nullptr; return false; }
    {   // 0.18.34 the nearest-depth tiles (compute)
        const char *en[2] = {"tmax", "tdil"}; ID3D12PipelineState **po[2] = {&psoTMax, &psoTDil};
        for (int i = 0; i < 2 && SUCCEEDED(hr); i++) { ID3DBlob *bc = nullptr, *e2 = nullptr; if (FAILED(comp(kPairSrc, sizeof kPairSrc - 1, "afwp", nullptr, nullptr, en[i], "cs_5_0", 0, 0, &bc, &e2))) { logf("PAIRWARP: shader %s failed (%s)", en[i], e2 ? (const char *)e2->GetBufferPointer() : "?"); hr = E_FAIL; }
            else { D3D12_COMPUTE_PIPELINE_STATE_DESC cd{}; cd.pRootSignature = rs; cd.CS = {bc->GetBufferPointer(), bc->GetBufferSize()}; hr = dev->CreateComputePipelineState(&cd, IID_PPV_ARGS(po[i])); }
            if (bc) bc->Release(); if (e2) e2->Release(); }
        if (FAILED(hr)) { logf("PAIRWARP: the depth tiles' pipelines failed -> the full warp"); pso->Release(); pso = nullptr; return false; } }
    if (!rtv) { D3D12_DESCRIPTOR_HEAP_DESC hd{}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; hd.NumDescriptors = 2; if (FAILED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&rtv)))) { rtv = nullptr; pso->Release(); pso = nullptr; return false; } rtvSz = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV); }
    logf("PAIRWARP: the cheap pair warp ready (one pass into the swapchain image, target format %d)", (int)psoFmt); return true; }
// eye e's native image a (its colour / depth in COMMON) reprojected to dst into img (RENDER_TARGET, W x H); the views must be current (afw::views)
static bool warp(ID3D12GraphicsCommandList *c, int slot, int e, const Src &a, const GvPose &dst, const float *dfov, ID3D12Resource *img, u32 W, u32 H, float hdrPaperWhite = 0.0f, bool repeat = false) {
    const bool hdr = hdrPaperWhite != 0.0f;
    if (hdr && (!(hdrPaperWhite >= 40.0f && hdrPaperWhite <= 1000.0f) || psoFmt != DXGI_FORMAT_R8G8B8A8_UNORM_SRGB)) return false;
    if (!ready || slot < 0 || slot > 2 || e < 0 || e > 1 || !img || a.tex < 0 || a.tex >= GV_TEXCOUNT || !a.colour || !a.depth || !a.cam.dW || !a.cam.dH || !init() || !tiles(a.cam.dW, a.cam.dH)) return false;
    const bool proof = !hdr && g_pairAb && psoId && (++tick & 15u) == 0u && targets(a.cam.dW, a.cam.dH, W, H);   // the identity proof: through the kept result, the full warp's check
    const int wk=1+e;
    const UINT q0=(slot*kWarpKinds+wk)*kTs;
    collect(slot,wk); phBucket[slot][wk]=repeat?1:2;
    float k[kConsts]; constants(k, a.cam, nullptr, dst, dfov, W, H, 0.03f, dbg, 0); const UINT64 cbo = cbPairOff(slot, e); memcpy(cbPtr + cbo, k, sizeof k); const D3D12_GPU_VIRTUAL_ADDRESS cba = cbuf->GetGPUVirtualAddress() + cbo;
    if (qh && tsPtr[slot]) c->EndQuery(qh, D3D12_QUERY_TYPE_TIMESTAMP, q0);
    D3D12_RESOURCE_BARRIER br[2] = {barrier(a.colour, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE), barrier(a.depth, D3D12_RESOURCE_STATE_COMMON, (D3D12_RESOURCE_STATES)(D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE))}; c->ResourceBarrier(2, br);
    if (qh && tsPtr[slot]) c->EndQuery(qh, D3D12_QUERY_TYPE_TIMESTAMP, q0 + 1);   // 0.18.34 phases: barriers, tiles, draw
    ID3D12DescriptorHeap *hs[1] = {srv}; c->SetDescriptorHeaps(1, hs);
    static const u32 dfl[16] = {0, 0, 0, 0, 0, kMapSrv, kMapUav, kCnt, 0, kESrv, kEUav, 0, kPTSrv, kPDSrv, kPTUav, kPDUav};   // every table valid; 12-15 the depth tiles (t7 / t8 / u3 / u4)
    auto tab = [&](int t) { return gpuAt(t == 2 || t == 4 ? 2 * (u32)a.tex : t == 3 || t == 8 ? 2 * (u32)a.tex + 1 : t == 11 ? kMvSrv + (u32)a.tex : dfl[t]); };
    {   // 0.18.34 the nearest depth per 32 x 32 tile of A, dilated by 2 tiles: the march starts just before the nearest thing near the pixel (the background: no march)
        c->SetComputeRootSignature(rs); c->SetComputeRootConstantBufferView(0, cba); c->SetComputeRoot32BitConstant(1, 0, 0); for (int t = 2; t <= 15; t++) c->SetComputeRootDescriptorTable(t, tab(t));
        // Each dispatch writes exactly one UAV and immediately transitions
        // it to the next reader's state. No global UAV dependency is required.
        c->SetPipelineState(psoTMax); c->Dispatch(tileW, tileH, 1);
        auto tilesReady = barrier(tileT, D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
                                  D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        c->ResourceBarrier(1, &tilesReady);
        c->SetPipelineState(psoTDil); c->Dispatch((tileW + 7) / 8, (tileH + 7) / 8, 1);
        auto dilatedReady = barrier(dilT, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        c->ResourceBarrier(1, &dilatedReady);
    }
    if (qh && tsPtr[slot]) c->EndQuery(qh, D3D12_QUERY_TYPE_TIMESTAMP, q0 + 2);
    c->SetGraphicsRootSignature(rs); c->SetPipelineState(pso);
    u32 colorMode = srgbTarget(psoFmt) ? 1u : 0u;
    if (hdr) memcpy(&colorMode, &hdrPaperWhite, sizeof(colorMode));
    c->SetGraphicsRootConstantBufferView(0, cba); c->SetGraphicsRoot32BitConstant(1, colorMode, 0);
    for (int t = 2; t <= 15; t++) c->SetGraphicsRootDescriptorTable(t, tab(t));
    D3D12_CPU_DESCRIPTOR_HANDLE rt = rtv->GetCPUDescriptorHandleForHeapStart(); rt.ptr += (SIZE_T)e * rtvSz; D3D12_RESOURCE_BARRIER ob{};
    if (proof) { rt = rtvAt(e); ob = barrier(outT[e], D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET); c->ResourceBarrier(1, &ob); }
    else { D3D12_RENDER_TARGET_VIEW_DESC rv{}; rv.Format = psoFmt; rv.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D; dev->CreateRenderTargetView(img, &rv, rt); }   // read when the list is recorded (the heap is not shader visible)
    c->OMSetRenderTargets(1, &rt, FALSE, nullptr);
    D3D12_VIEWPORT vp{0, 0, (float)W, (float)H, 0, 1}; D3D12_RECT sc{0, 0, (LONG)W, (LONG)H}; c->RSSetViewports(1, &vp); c->RSSetScissorRects(1, &sc); c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    if (benchReq && !proof && !bUsed && benchReady()) {   // research: the three variants 16 x each, the real draw after (same target, same result)
        benchReq = false; float kb[kConsts]; const UINT64 bo[2] = {cbBenchOff(slot, 0), cbBenchOff(slot, 1)}; const int dv[2] = {93, 90};
        for (int i = 0; i < 2; i++) { constants(kb, a.cam, nullptr, dst, dfov, W, H, 0.03f, dv[i], 0); memcpy(cbPtr + bo[i], kb, sizeof kb); }
        c->EndQuery(bqh, D3D12_QUERY_TYPE_TIMESTAMP, 0); for (int i = 0; i < kBench; i++) c->DrawInstanced(3, 1, 0, 0);
        for (int v = 0; v < 2; v++) { c->EndQuery(bqh, D3D12_QUERY_TYPE_TIMESTAMP, (UINT)(1 + v)); c->SetGraphicsRootConstantBufferView(0, cbuf->GetGPUVirtualAddress() + bo[v]); for (int i = 0; i < kBench; i++) c->DrawInstanced(3, 1, 0, 0); }
        c->EndQuery(bqh, D3D12_QUERY_TYPE_TIMESTAMP, 3); c->ResolveQueryData(bqh, D3D12_QUERY_TYPE_TIMESTAMP, 0, 4, brb, 0); bUsed = true; c->SetGraphicsRootConstantBufferView(0, cba); }
    c->DrawInstanced(3, 1, 0, 0);
    if (qh && tsPtr[slot]) for (UINT i = 3; i < kTs - 1; i++) c->EndQuery(qh, D3D12_QUERY_TYPE_TIMESTAMP, q0 + i);
    if (proof) {   // the identity: the kept result against the native image, then into the swapchain image
        D3D12_RESOURCE_BARRIER ot = barrier(outT[e], D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE); c->ResourceBarrier(1, &ot);
        D3D12_RESOURCE_BARRIER ca = barrier(a.colour, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, (D3D12_RESOURCE_STATES)(D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE)); c->ResourceBarrier(1, &ca);
        c->SetComputeRootSignature(rs); c->SetComputeRootConstantBufferView(0, cba); c->SetComputeRoot32BitConstant(1, srgbTarget(psoFmt) ? 1u : 0u, 0);
        for (int t = 2; t <= 15; t++) { static const u32 dflt[16] = {0, 0, 0, 0, 0, kMapSrv, kMapUav, kCnt, 0, kESrv, kEUav, 0, kMTSrv, kMISrv, kMTUav, kMIUav}; c->SetComputeRootDescriptorTable(t, gpuAt(t == 2 ? 2 * (u32)a.tex : t == 3 || t == 8 ? 2 * (u32)a.tex + 1 : t == 4 ? kOutSrv + (u32)e : t == 11 ? kMvSrv + (u32)a.tex : dflt[t])); }
        c->SetPipelineState(psoClr); c->Dispatch(1, 1, 1); D3D12_RESOURCE_BARRIER ub{}; ub.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV; c->ResourceBarrier(1, &ub);   // zero the counters (and one 8 x 8 corner of the map, cleared again by the next warp)
        c->SetPipelineState(psoId); c->Dispatch((W + 7) / 8, (H + 7) / 8, 1); c->ResourceBarrier(1, &ub);
        std::swap(ca.Transition.StateBefore, ca.Transition.StateAfter); c->ResourceBarrier(1, &ca);
        D3D12_RESOURCE_BARRIER b3[2] = {barrier(outT[e], D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_SOURCE), barrier(cnt, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE)}; c->ResourceBarrier(2, b3);
        c->CopyBufferRegion(rb[slot], countOffset(wk), cnt, 0, 32); rbUsed[slot][wk] = true; std::swap(b3[1].Transition.StateBefore, b3[1].Transition.StateAfter); c->ResourceBarrier(1, &b3[1]);
        D3D12_RESOURCE_BARRIER ib = barrier(img, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST); c->ResourceBarrier(1, &ib);
        D3D12_TEXTURE_COPY_LOCATION dl{img, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}, sl{outT[e], D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}; c->CopyTextureRegion(&dl, 0, 0, 0, &sl, nullptr);
        std::swap(ib.Transition.StateBefore, ib.Transition.StateAfter); c->ResourceBarrier(1, &ib); nProof++; lastKey[e].ok = false; }
    else nDirect++;
    D3D12_RESOURCE_BARRIER restore[]={
        barrier(tileT,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS),
        barrier(dilT,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS), br[0], br[1]};
    for(int i=2;i<4;++i)std::swap(restore[i].Transition.StateBefore,restore[i].Transition.StateAfter);
    c->ResourceBarrier(4,restore);
    if (qh && tsPtr[slot]) { c->EndQuery(qh, D3D12_QUERY_TYPE_TIMESTAMP, q0 + kTs - 1); c->ResolveQueryData(qh, D3D12_QUERY_TYPE_TIMESTAMP, q0, kTs, tsRb[slot], (UINT64)wk * kTs * 8); tsUsed[slot][wk] = true; }
    return true; }
} // namespace afwp
}

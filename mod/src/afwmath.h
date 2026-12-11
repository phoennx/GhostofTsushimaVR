// GoTVR 0.22.55 / host 0.18.0: the AFW warp's CPU side (pure math, no D3D / XR types) - shared by GoTVRHost (xrafw.h) and the game DLL's self-test.
// The shaders in xrafw.h read the 72 constants below as cbuffer K (18 float4s):
//   aP (A's eye position, w = A's near plane m), aR0..2 (A's rotation rows: v_world = R v_eye), aT (A's tangents l r u d),
//   bP, bR0..2, bT (B = this eye's own last image; zeros when there is none),
//   dP (the destination eye's position, w = the near plane of its depth), dR0..2 (its rotation rows), dT (its tangents),
//   sz (output W H, depth map W H), sz2 (A's depth W H, B's depth W H), prm (agree, debug view, has B, fill search radius in map texels),
//   prm2 (0.18.5: the history blend toward this eye's own last image; 0.18.7: the edge dilation ratio; 0.18.8: the fringe rejection ratio; 0.18.11: the
//   transparency composite on / off).
// splat(), crack(), ownAt(), ownAgrees(), pickSource(), fillPick() and reconstruct() below are the shaders' equations written again in C++ for the self-test (stAfwMath);
// the HLSL itself is checked by compiling it and on the OpenXR simulator.
#pragma once
#include <cmath>
#include <cstring>
#include "gotvr_shared.h"
namespace afw {
// 0.22.58 / host 0.18.4 (docs/AFW_REVIEW_0_22_56.md 2.2): each new native AFW image's pose ticket (GvSlot::ticket = the host's poseFrame it was
// rendered with) against the previous one: +1 = the next headset frame (paced), 0 = the same pose again (the game's wait timed out), +n = n - 1 headset
// frames the game missed; and its age when first shown = the host's current poseFrame - its ticket (frames between its pose and its first display)
struct TicketStats { uint64_t next = 0, same = 0, missed = 0, jumps = 0, none = 0, ageSum = 0, ageN = 0; uint32_t ageMax = 0, last = 0; };
static inline void ticketNote(TicketStats &t, uint32_t ticket, uint32_t nowFrame) {
    if (!ticket) { t.none++; return; }
    if (t.last) { const uint32_t d = ticket - t.last; if (d == 0) t.same++; else if (d == 1) t.next++; else if (d < 1000u) { t.missed += d - 1; t.jumps++; } }
    t.last = ticket;
    const uint32_t age = nowFrame - ticket; if (age < 1000u) { t.ageSum += age; t.ageN++; if (age > t.ageMax) t.ageMax = age; } }

// 0.18.20 the constant blocks of one ring slot - see xrafw.h warp() (the other eye's warp and the late warp of one frame shared one block)
// 0.18.34 (S6 GPU pass): the pair late warp runs for BOTH eyes in one frame - each eye has its own block (cbPairOff); before, both eyes' self warps
// wrote cbWarpOff(slot, true) while recording and the GPU ran both with the second eye's constants (the identity proof sampled only that eye)
enum : uint32_t { kCbSlot = 4096 };
static inline uint64_t cbWarpOff(int slot, bool self) { return (uint64_t)slot * kCbSlot + (self ? 1024u : 0u); }
static inline uint64_t cbDupOff(int slot) { return (uint64_t)slot * kCbSlot + 512u; }
static inline uint64_t cbPairOff(int slot, int e) { return (uint64_t)slot * kCbSlot + 2048u + (e ? 512u : 0u); }
static inline uint64_t cbBenchOff(int slot, int k) { return (uint64_t)slot * kCbSlot + 3072u + (k ? 512u : 0u); }   // 0.18.35 research pair_late_bench: the plain pass's and the one-step variant's constants
static inline bool selfTestCbBlocks() { bool ok = true; for (int s = 0; s < 3; s++) { const uint64_t w = cbWarpOff(s, false), l = cbWarpOff(s, true), d = cbDupOff(s), p0 = cbPairOff(s, 0), p1 = cbPairOff(s, 1);
        ok &= w % 256 == 0 && l % 256 == 0 && d % 256 == 0 && w != l && w != d && l != d && w + 512 <= d && d + 512 <= l && l + 512 <= (uint64_t)s * kCbSlot + 1536u;
        ok &= p0 % 256 == 0 && p1 % 256 == 0 && p0 >= (uint64_t)s * kCbSlot + 1536u + 32u && p0 + 512 <= p1 && p1 + 512 <= (uint64_t)(s + 1) * kCbSlot; ok &= p1 + 512 <= cbBenchOff(s, 0) && cbBenchOff(s, 0) + 512 <= cbBenchOff(s, 1) && cbBenchOff(s, 1) + 512 <= (uint64_t)(s + 1) * kCbSlot && cbBenchOff(s, 0) % 256 == 0; } return ok; }
enum : int { kConsts = 88 };   // 0.18.26: + prm5 (the transparent composite's gate: the least cover, the brightness margin, the lift, the ring radius in pixels)   // 0.18.22: + prm4 (the surface fill's widest span in pixels (0 = off, the 1 x 1 splat), its same-surface depth ratio, -, -)
   // 0.18.12: + prm3 (near-depth attach on, the katana in your hand, -, -)   // 0.18.5: + prm2 (history blend, -, -, -)
struct Cam { GvPose pose{}; float fov[4]{}; float nearM = 0.1f; uint32_t dW = 0, dH = 0; bool moveBit = false; bool heroBit = false; };   /* 0.18.43 heroBit: its depth's bit 5 marks Jin / what he holds (GV_SLOT_HEROBIT, game nhero.h) */   /* 0.18.13 moveBit: its depth's bit 4 marks what moves (GV_SLOT_MOVEBIT) */   // an eye image: its pose, fov, depth near plane and depth size
// rotation (x y z w quaternion) as rows: v_world = R v_eye
static void rows(const float q[4], float r[3][4]) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    r[0][0] = 1 - 2 * (y * y + z * z); r[0][1] = 2 * (x * y - w * z); r[0][2] = 2 * (x * z + w * y);
    r[1][0] = 2 * (x * y + w * z); r[1][1] = 1 - 2 * (x * x + z * z); r[1][2] = 2 * (y * z - w * x);
    r[2][0] = 2 * (x * z - w * y); r[2][1] = 2 * (y * z + w * x); r[2][2] = 1 - 2 * (x * x + y * y); r[0][3] = r[1][3] = r[2][3] = 0; }
static void putCam(float *k, const GvPose &p, const float *fov, float nearM) {   // 5 float4s: P(w = near), R0, R1, R2, T
    float r[3][4]; rows(p.q, r); k[0] = p.p[0]; k[1] = p.p[1]; k[2] = p.p[2]; k[3] = nearM;
    for (int i = 0; i < 3; i++) for (int j = 0; j < 4; j++) k[4 + 4 * i + j] = r[i][j];
    for (int i = 0; i < 4; i++) k[16 + i] = tanf(fov[i]); }
static void constants(float k[kConsts], const Cam &a, const Cam *b, const GvPose &dst, const float *dfov, uint32_t W, uint32_t H, float agree, int dbg, int fillR, float blend = 0.0f, float edge = 0.0f, float reject = 0.0f, float trans = 0.0f, float attach = 0.0f, float katana = 0.0f, float speck = 0.0f, float fillSpan = 0.0f, float fillSame = 1.1f) {
    memset(k, 0, sizeof(float) * kConsts); k[76] = attach; k[77] = katana; k[78] = a.moveBit ? 1.0f : 0.0f; k[79] = speck; k[80] = fillSpan; k[81] = fillSame;   /* 0.18.14 prm3.w afw_speck_isolation (0 = 5) */
    putCam(k + 0, a.pose, a.fov, a.nearM); if (b) putCam(k + 20, b->pose, b->fov, b->nearM); putCam(k + 40, dst, dfov, a.nearM);
    k[60] = (float)W; k[61] = (float)H; k[62] = (float)a.dW; k[63] = (float)a.dH;
    k[64] = (float)a.dW; k[65] = (float)a.dH; k[66] = b ? (float)b->dW : 0.0f; k[67] = b ? (float)b->dH : 0.0f;
    k[68] = agree; k[69] = (float)dbg; k[70] = b ? 1.0f : 0.0f; k[71] = (float)fillR; k[72] = blend; k[73] = edge; k[74] = reject; k[75] = trans; }
static void qmulE(const float *a, const float *b, float *o) { o[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]; o[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1]; o[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0]; o[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3]; }
static void qrotE(const float *q, const float *v, float *o) { const float p[4] = {v[0], v[1], v[2], 0}, qc[4] = {-q[0], -q[1], -q[2], q[3]}; float t[4], u[4]; qmulE(q, p, t); qmulE(t, qc, u); o[0] = u[0]; o[1] = u[1]; o[2] = u[2]; }
// The eye-to-eye offset rel = inv(va) * vb (from xrLocateViews), in eye a's frame. hold() keeps the last offset while the new one differs only
// by tracking noise (under 0.02 mm / ~0.001 deg): the other eye's warp target is then bit-identical on a headset frame without a new game image,
// so the warp's cache shows its last result again instead of re-warping the same two images (~2 ms GPU each, on 15-40 % of frames at 120 Hz).
struct EyeOffset { float q[4] = {0, 0, 0, 1}, p[3] = {}; bool ok = false;
    void set(const float va_q[4], const float va_p[3], const float vb_q[4], const float vb_p[3]) {
        const float qai[4] = {-va_q[0], -va_q[1], -va_q[2], va_q[3]}; qmulE(qai, vb_q, q);
        const float dpw[3] = {vb_p[0] - va_p[0], vb_p[1] - va_p[1], vb_p[2] - va_p[2]}; qrotE(qai, dpw, p); ok = true; }
    void hold(const float va_q[4], const float va_p[3], const float vb_q[4], const float vb_p[3]) {
        EyeOffset n; n.set(va_q, va_p, vb_q, vb_p); bool same = ok;
        for (int i = 0; i < 4; i++) same = same && fabsf(n.q[i] - q[i]) < 1e-5f;
        for (int i = 0; i < 3; i++) same = same && fabsf(n.p[i] - p[i]) < 2e-5f;
        if (!same) *this = n; } };
// the other eye's pose for the SAME moment as src: src's pose moved by the eye-to-eye offset
static GvPose otherEye(const GvPose &src, const EyeOffset &rel) {
    GvPose o{}; qmulE(src.q, rel.q, o.q); float dw[3]; qrotE(src.q, rel.p, dw); for (int i = 0; i < 3; i++) o.p[i] = src.p[i] + dw[i]; return o; }
static GvPose otherEye(const GvPose &src, const float va_q[4], const float va_p[3], const float vb_q[4], const float vb_p[3]) {
    EyeOffset rel; rel.set(va_q, va_p, vb_q, vb_p); return otherEye(src, rel); }
// ---- the shaders' equations in C++ (xrafw.h kSrc) ----
static void rotR(const float *c, const float v[3], float o[3]) { for (int i = 0; i < 3; i++) o[i] = c[4 + 4 * i] * v[0] + c[5 + 4 * i] * v[1] + c[6 + 4 * i] * v[2]; }   // R v
static void rotT(const float *c, const float v[3], float o[3]) { for (int i = 0; i < 3; i++) o[i] = c[4 + i] * v[0] + c[8 + i] * v[1] + c[12 + i] * v[2]; }                 // R^T v
static void ray(const float *c, float u, float v, float e[3]) { const float *T = c + 16; e[0] = T[0] + u * (T[1] - T[0]); e[1] = T[2] - v * (T[2] - T[3]); e[2] = -1.0f; }
static void proj(const float *c, const float q[3], float uv[2]) { const float *T = c + 16; const float z = -q[2]; uv[0] = (q[0] / z - T[0]) / (T[1] - T[0]); uv[1] = (T[2] - q[1] / z) / (T[2] - T[3]); }
static inline uint32_t asU(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static inline float asF(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
// 0.18.7 (owner, u1030: "the ghosting on my hands isn't even when they are moving - a double outline at all times", "same with the sword and Jin's
// entire body"; his video: every warped frame shows thin hand-coloured lines ~100 px beside the hand, and dark steps along the fingers): the
// silhouette texels of the source image carry the near thing's colour (anti-aliasing, DLSS upscaling, the depth's sub-texel jitter) but the
// BACKGROUND's depth, so the splat moved them with the background's parallax - a detached copy of every near outline. Each source texel takes
// the nearest depth of its 3 x 3 neighbourhood when that is more than `edge` times nearer (reversed-Z: larger) - the fringe moves with the near
// thing (Meta's stereo shading reprojection: conservative depth at foreground edges). nb: row-major 3 x 3, nb[4] the texel; edge <= 1 = off
static inline float edgeDepth(const float nb[9], float edge) {
    const float d = nb[4]; if (!(edge > 1.0f)) return d; float m = d; for (int i = 0; i < 9; i++) if (nb[i] > m) m = nb[i];
    return m > d * edge ? m : d; }
// 0.18.8 the resolve's fringe test (xrafw.h ps, afw_edge_reject): A's texel at the sampled point, nb = its 5 x 5 neighbourhood of A's reversed-Z depth (row-major,
// nb[12] the texel) - a background texel with a neighbour more than `r` times nearer is the near thing's colour fringe: returns the offset (ox, oy) of the nearest
// neighbour (the colour is then taken from this eye's own last image, else 2 texels the other way), or false; r <= 1 = off
static inline bool fringe(const float nb[25], float r, int &ox, int &oy) {
    ox = oy = 0; if (!(r > 1.0f)) return false; const float dc = nb[12]; float dm = dc;
    for (int y = 0; y < 5; y++) for (int x = 0; x < 5; x++) { const float d = nb[y * 5 + x]; if (d > dm) { dm = d; ox = x - 2; oy = y - 2; } }
    return dm > dc * r; }
// 0.18.25 (owner, headset 0.22.104: "ghosting around my hands even when looking at the floor", "around many bodies and especially Jin"): the other eye's
// plain warp sampled a silhouette's fringe texel (the near thing's anti-aliased / DLSS-soft colour on the background's depth) bilinearly and as it was -
// wherever the background landed, a faint copy of the near thing's outline landed with it, one parallax step away; alternating with the native image
// every frame it flickers at half rate (the ghost). Now, at such a texel, the destination point's own depth (seen from A: zA reversed-Z) picks the
// surface: nearer than the geometric mean of the fringe's own depth and its near neighbour's -> the near thing's texel (the edge stays with the hand);
// else the background two texels further out (no outline left behind). True = take the near neighbour
static inline bool fringePickNear(float dHere, float dNear, float zA) { return dHere > 0.0f && dNear > dHere && zA * zA > dHere * dNear; }
// 0.18.26 (docs/AFW_VIDEOS_20261102_1318.md 2: the 15:14 log - "transparents from this eye's own image: 29.4-30.3 % of the pixels"): pass 56's cover
// (even with the 0.25 absolute floor) marks rain, mist and the torches' glow - a third of a night picture - and 0.18.24 took all of it from this eye's
// OLDER image at no parallax (bodies and Jin drawn twice). The composite is now for fire and sparks only: the cover strong (>= minCv) AND the pixel
// much brighter than the darkest of the image around it (a flame / ember is many times its background; rain and mist a few % - lum, ringMin: the
// picture's luminance, gamma-encoded 0..1), and taken from A - the same moment - so the two eyes never show different flames
// two rings: the near one (r) as the margin says; the far one (3 r - inside a big fire the near ring is fire too) twice as strict - a glow on the ground passes neither
static inline bool transGate(float cover, float lum, float ringNear, float ringFar, float minCv, float margin, float lift) { return cover >= minCv && (lum >= ringNear * margin + lift || lum >= ringFar * margin * 2.0f + lift * 2.0f); }
// 0.18.11 (owner, docs/AFW_TRANSPARENCY_PLAN.md: "Drop the colour-based fire mask. Pass 56 is the complete list of transparent pixels"): the game
// measures, per render pixel, how much pass 56 (the forward / transparent pass: fire, smoke, sparks, mist, flares, the held kunai's blur) changed the
// colour - cover = max channel |after - before| / (eps + max channel before), 3 x 3 dilated - and stores it in the 4 LOW BITS of the depth it hands
// the host (the depth loses 4 of 23 mantissa bits, under 2e-6 relative; an empty sky texel holds only the bits, a denormal still read as infinitely far).
// Transparents write no depth, so warping them through the background's depth puts them on the wall behind; where A's or B's cover is set the resolve
// shows this eye's OWN last render instead, turned by the head's rotation only (plan section 3; afw_trans_cover, 0 = off)
static inline uint32_t coverPack(float depth, float cover) { uint32_t u = asU(depth > 0.0f ? depth : 0.0f); cover = cover < 0.0f ? 0.0f : cover > 1.0f ? 1.0f : cover; return (u & ~15u) | (uint32_t)(cover * 15.0f + 0.5f); }
static inline float coverOf(uint32_t bits) { return (float)(bits & 15u) / 15.0f; }
// 0.22.104 trans.h's cover of one texel (the shader's equation): the relative change max|post - pre| / (eps + max pre), and - with absMin > 0 - no more
// than the absolute change / absMin: night fog or rain (a few hundredths brighter on a dark picture) is not a transparent; fire, sparks and glows are
static inline float coverValue(const float pre[3], const float post[3], float eps, float absMin) {
    float ad = 0.0f, mp = 0.0f; for (int c = 0; c < 3; c++) { const float d = fabsf(post[c] - pre[c]); if (d > ad) ad = d; if (pre[c] > mp) mp = pre[c]; }
    float m = ad / (eps + mp); if (absMin > 0.0f && ad / absMin < m) m = ad / absMin; return m < 0.0f ? 0.0f : m > 1.0f ? 1.0f : m; }
static inline float coverFrom(const float pre[3], const float post[3], float eps) {
    float d = 0.0f, m = 0.0f; for (int i = 0; i < 3; i++) { d = fmaxf(d, fabsf(post[i] - pre[i])); m = fmaxf(m, pre[i]); }
    const float c = d / (eps + m); return c < 0.0f ? 0.0f : c > 1.0f ? 1.0f : c; }
// 0.18.12 (docs/AFW_REVIEW_0_22_72.md 5) the edge-mask prepass (xrafw.h emask) in C++: per A texel, bit 0 fringe (a 5 x 5 neighbour more than `reject`
// times nearer; bits 4-6 / 7-9 its offset + 2, the first of the largest in row order), bit 1 depth edge (the 3 x 3 range over `reject`), bit 2 a cover,
// bits 10-13 the cover nibble. reject <= 1: no fringe / edge bits. D: reversed-Z depths (bigger = nearer), clamped at the borders
static inline uint32_t edgeMask(const float *D, int w, int h, int x, int y, float reject, bool movingOn = false) {   /* 0.18.13 movingOn: GV_SLOT_MOVEBIT - bit 15 from the depth's bit 4 */
    auto at = [&](int xx, int yy) { xx = xx < 0 ? 0 : xx >= w ? w - 1 : xx; yy = yy < 0 ? 0 : yy >= h ? h - 1 : yy; return D[yy * w + xx]; };
    const float dc = at(x, y); uint32_t e = 0;
    const float rj = fabsf(reject);   /* 0.18.14 the late warp passes the ratio negated (its resolve skips the fringe rules) and shares this mask */
    if (rj > 1.0f) { float dm = dc; int bx = 0, by = 0; for (int oy = -2; oy <= 2; oy++) for (int ox = -2; ox <= 2; ox++) { const float dn = at(x + ox, y + oy); if (dn > dm) { dm = dn; bx = ox; by = oy; } }
        if (dm > dc * rj) e |= 1u | ((uint32_t)(bx + 2) << 4) | ((uint32_t)(by + 2) << 7);
        float lo = 1e30f, hi = 0.0f; for (int ey = -1; ey <= 1; ey++) for (int ex = -1; ex <= 1; ex++) { const float dn = at(x + ex, y + ey); lo = fminf(lo, dn); hi = fmaxf(hi, dn); }
        if (hi > fmaxf(lo, 1e-7f) * rj) e |= 2u; }
    const uint32_t cv = asU(dc) & 15u; if (cv) e |= 4u | (cv << 10); if (movingOn && (asU(dc) & 16u)) e |= 1u << 15; return e; }
// 0.18.12 (docs/AFW_REVIEW_0_22_72.md 3, "B-lite"): a transparent texel (cover >= 5/15) riding a near thing - the burning blade's fire - is ATTACHED to
// it: the nearest depth on 6 rings (2, 6 .. 22 texels) x 8 directions, when at least twice as near; at 1.5 m or more (world effects: a torch on a
// wall, a burning enemy), or within 2 m while the katana is in your hand (its own fire); never nearer for the world (a sky beside your hands stays far).
// Returns bit 14 + the ring * 8 + direction in bits 16-21 (xrafw.h emask; the splat moves the texel to that depth, the resolve keeps A for it)
static const int kAttDir[8][2] = {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}};
static inline uint32_t attachBits(const float *D, int w, int h, int x, int y, float nearM, bool katana) {
    auto at = [&](int xx, int yy) { xx = xx < 0 ? 0 : xx >= w ? w - 1 : xx; yy = yy < 0 ? 0 : yy >= h ? h - 1 : yy; return D[yy * w + xx]; };
    const float dc = at(x, y); if ((asU(dc) & 15u) < 5u || !(dc > 0.0f)) return 0;
    float best = 0.0f; uint32_t bi = 0; for (int r = 0; r < 6; r++) for (int j = 0; j < 8; j++) { const int rad = 2 + 4 * r; const float dn = at(x + kAttDir[j][0] * rad, y + kAttDir[j][1] * rad); if (dn > best) { best = dn; bi = (uint32_t)(r * 8 + j); } }
    if (!(best >= 2.0f * dc)) return 0; const float zn = nearM / best;
    return (zn >= 1.5f || (katana && zn <= 2.0f)) ? (1u << 14) | (bi << 16) : 0u; }
// 0.18.12 rubric A2: the game under 90 % of the display rate (new eye images against what the headset shows; at least 50 headset frames counted)
static inline bool rateLow(unsigned long long img, double need, unsigned long long frames) { return frames > 50 && (double)img < 0.9 * need; }
static inline float coverWeight(float cvA, float cvB, bool hasB, bool keepA = false) { const float w = fmaxf(cvA, cvB); return hasB && !keepA && w > 0.02f ? w : 0.0f; }   /* 0.18.13 keepA: A's texel attached or moving (bits 14 / 15) - never the older image */   // the union of both frames' cover; no B: as before
// splat: source `which` (0 = A, 1 = B), source uv and depth d -> destination uv and the map value (0 = not splatted)
static uint32_t splat(const float k[kConsts], int which, float u, float v, float d, float out[2]) {
    const float *S = k + (which ? 20 : 0), *D = k + 40; float e[3], w[3], q[3]; ray(S, u, v, e); rotR(S, e, w);
    const bool inf = !(d > 1e-7f);
    if (inf) rotT(D, w, q); else { const float X[3] = {S[0] + w[0] * (S[3] / d) - D[0], S[1] + w[1] * (S[3] / d) - D[1], S[2] + w[2] * (S[3] / d) - D[2]}; rotT(D, X, q); }
    if (!(-q[2] > 1e-4f)) return 0;
    proj(D, q, out); const uint32_t val = asU(inf ? 0.0f : D[3] / -q[2]); return val > 1u ? val : 1u; }
// 0.18.22 (owner, 0.22.101 video: "my hands are sort of weirdly transparent with all these black lines"; the warped frames show the hand as a screen door -
// rows of the background through the palm): the splat put each texel of A on ONE destination pixel. A is rendered over both eyes' combined view
// (afw_render_union) and a near hand turns toward the other eye, so one texel of A spans 1.2-2 pixels of the destination: rows and columns of pixels got
// no hand texel, the background behind the hand (seen by A just beside it) landed in them, and the resolve's speck rule (afw_speck_isolation 7) keeps
// background that forms a line. Now each texel also covers the pixels of its quad - itself and its right, lower and diagonal neighbours when they are
// the same surface (depths within fillSame of each other) - as a mesh rasterises it: the pixels whose centres lie in the projected corners' box, at most
// fillSpan pixels a side (wider: a silhouette, not a surface - only the 1 x 1 pixel). A silhouette never fills across (its neighbours are not the same surface).
// pix: the four projected corners in destination pixels (0 = this texel, then right, lower, diagonal), ok: that corner is the same surface and projected
static bool fillBox(const float pix[4][2], const bool ok[4], float maxSpan, int &x0, int &y0, int &x1, int &y1) {
    x0 = x1 = (int)floorf(pix[0][0]); y0 = y1 = (int)floorf(pix[0][1]); if (!(maxSpan >= 1.0f)) return false;
    float mn[2] = {pix[0][0], pix[0][1]}, mx[2] = {pix[0][0], pix[0][1]}; int n = 0;
    for (int i = 1; i < 4; i++) if (ok[i]) { n++; for (int c = 0; c < 2; c++) { mn[c] = fminf(mn[c], pix[i][c]); mx[c] = fmaxf(mx[c], pix[i][c]); } }
    if (!n) return false; const int a0 = (int)ceilf(mn[0] - 0.5f), a1 = (int)floorf(mx[0] - 0.5f), b0 = (int)ceilf(mn[1] - 0.5f), b1 = (int)floorf(mx[1] - 0.5f);
    if (a1 < a0 || b1 < b0 || (float)(a1 - a0 + 1) > maxSpan || (float)(b1 - b0 + 1) > maxSpan) return false;
    x0 = a0; x1 = a1; y0 = b0; y1 = b1; return true; }
static inline bool sameSurface(float d, float dn, float ratio) { return d > 1e-7f && dn > 1e-7f && fmaxf(d, dn) <= fminf(d, dn) * ratio; }
// 0.18.1 the resolve's choices. crack: a texel no splat reached takes the nearer of two covered neighbours across it (left / right, else up / down)
static uint32_t crack(uint32_t a, uint32_t l, uint32_t r, uint32_t t, uint32_t b) { if (a) return a; if (l && r) return l > r ? l : r; if (t && b) return t > b ? t : b; return 0; }
// 0.18.6 the resolve's 8-neighbour rule (nb order: tl t tr | l r | bl b br; 0 = not covered): an empty texel with 5+ covered neighbours, or
// covered on both sides across it, is a crack (the nearest); a COVERED texel well behind (25 %) 5+ of its neighbours is the background showing
// through a crack in a nearer surface - it takes the nearest neighbour too
// 0.18.14 iso (afw_speck_isolation; rubric C1): 5 = as above; 7+: a covered texel is a speck only with nearer neighbours on iso+ sides or on all four
// of t / l / r / b, and the sky (1u, covered at infinity) only with all 8 nearer - a one-texel notch of background in a silhouette stays background
// 0.18.26 the splat's map value: bit 0 marks a texel placed from a silhouette (the edge mask's depth-edge / fringe bits, or moved by the edge dilation);
// 1u stays "covered at infinity"; other values even (2+). The speck rule (crack8) leaves the marked ones alone
static inline uint32_t mapMark(uint32_t v, bool sil) { if (v == 1u) return 1u; if (sil) return v | 1u; const uint32_t e = v & ~1u; return e < 2u ? 2u : e; }
static uint32_t crack8(uint32_t a, const uint32_t nb[8], int iso = 5) {
    int nc = 0, nn = 0; uint32_t nmax = 0, nm = 0;
    for (int j = 0; j < 8; j++) if (nb[j]) { nc++; if (nb[j] > nmax) nmax = nb[j]; if (a && asF(nb[j]) > asF(a) * 1.25f) { nn++; nm |= 1u << j; } }
    if (a) return (iso < 9 && (a == 1u || (a & 1u) == 0u) && (iso <= 5 ? nn >= 5 : a == 1u ? nn >= 8 : (nn >= iso || (nm & 0x5Au) == 0x5Au))) ? nmax : a;   // 0.18.26 never on a silhouette-placed texel (bit 0); iso 9 = off
    if (nc >= 5) return nmax;
    auto mx2 = [](uint32_t x, uint32_t y) { return x > y ? x : y; };
    if (nb[3] && nb[4]) return mx2(nb[3], nb[4]); if (nb[1] && nb[6]) return mx2(nb[1], nb[6]); if (nb[0] && nb[7]) return mx2(nb[0], nb[7]); if (nb[2] && nb[5]) return mx2(nb[2], nb[5]);
    return 0; }
// 0.18.6 a hole takes this eye's own last image (found by the backward iteration at destination depth ddOwn) only when that is not nearer than the
// hole's far side fb (15 % slack); with no side found, only when it is 2 m or more away (nearM = the near plane: reversed-Z dd = nearM / z)
static bool holeOwnOk(float ddOwn, uint32_t fb, float nearM) { return fb == 0 ? !(ddOwn > nearM * 0.5f) : !(ddOwn > asF(fb) * 1.15f); }
// B (this eye's own last image) at a destination point: its uv and the reversed-Z depth the point would have in B (false: behind B or outside it)
static bool ownAt(const float k[kConsts], float u, float v, float dd, float ub[2], float &eb, bool &inf) {
    const float *S = k + 20, *D = k + 40; float e[3], w[3], q[3]; ray(D, u, v, e); rotR(D, e, w); inf = !(dd > 1e-30f);
    if (inf) rotT(S, w, q); else { const float X[3] = {D[0] + w[0] * (D[3] / dd) - S[0], D[1] + w[1] * (D[3] / dd) - S[1], D[2] + w[2] * (D[3] / dd) - S[2]}; rotT(S, X, q); }
    if (!(-q[2] > 1e-4f)) return false; proj(S, q, ub); if (ub[0] < 0 || ub[1] < 0 || ub[0] >= 1 || ub[1] >= 1) return false;
    eb = inf ? 0.0f : S[3] / -q[2]; return true; }
// ... and whether B's own depth there (db) is that surface
static bool ownAgrees(float db, float eb, bool inf, float tol) { return inf ? !(db > 1e-7f) : fabsf(db - eb) <= tol * fmaxf(db, eb); }
// 0.18.3 a hole the other eye cannot fill: the pixel of B (this eye one tick earlier) that lands on destination uv - fixed-point iteration
// (Bowles et al. 2012): start at the same uv, move by the miss, until B's pixel through its own depth lands within 0.75 output px. depthB(u, v)
// = B's reversed-Z depth at its uv. ub = B's uv, dd = the destination's reversed-Z depth there
template <class F> static bool ownIter(const float k[kConsts], float u0, float v0, F depthB, float ub[2], float &dd) {
    const float *S = k + 20, *D = k + 40; float u[2] = {u0, v0}; ub[0] = u0; ub[1] = v0; dd = 0;
    for (int i = 0; i < 4; i++) {
        const float db = depthB(u[0], u[1]); const bool inf = !(db > 1e-7f); float e[3], w[3], q[3]; ray(S, u[0], u[1], e); rotR(S, e, w);
        if (inf) rotT(D, w, q); else { const float X[3] = {S[0] + w[0] * (S[3] / db) - D[0], S[1] + w[1] * (S[3] / db) - D[1], S[2] + w[2] * (S[3] / db) - D[2]}; rotT(D, X, q); }
        if (!(-q[2] > 1e-4f)) return false;
        float pd[2]; proj(D, q, pd); const float ex = u0 - pd[0], ey = v0 - pd[1]; dd = inf ? 0.0f : D[3] / -q[2];
        if (fabsf(ex * k[60]) < 0.75f && fabsf(ey * k[61]) < 0.75f) { ub[0] = u[0]; ub[1] = u[1]; return true; }
        u[0] += ex; u[1] += ey; if (u[0] < 0 || u[1] < 0 || u[0] >= 1 || u[1] >= 1) return false; }
    return false; }
// which source a destination pixel shows: 0 = A (the other eye's newest), 1 = B (this eye's own last image), 2 = A's background stretched.
// a = the (crack-closed) map texel; ownHere = B agrees at the covered depth; ownHole = B agrees at the hole's background depth; mode bit 1 = own image first
static int pickSource(uint32_t a, bool hasB, int mode, bool ownHere, bool ownHole) {
    if (a) return (hasB && (mode & 2) && ownHere) ? 1 : 0;
    return (hasB && ownHole) ? 1 : 2; }
// the fill: the farther (smaller reversed-Z value) of the nearest covered texels left / right of x in a row of A's map; 0 = none. qx = its column
static uint32_t fillPick(const uint32_t *row, int n, int x, int R, int &qx) {
    uint32_t l = 0, r = 0; int kl = 0, kr = 0;
    for (int k = 1; k <= R && !l; k++) if (x - k >= 0) { l = row[x - k]; kl = k; }
    for (int k = 1; k <= R && !r; k++) if (x + k <= n - 1) { r = row[x + k]; kr = k; }
    const uint32_t f = !l ? r : !r ? l : (l < r ? l : r); if (!f) return 0;
    qx = (f == l && l) ? x - kl : x + kr; return f; }
// 0.18.6 a hole with only a NEAR side found (the screen edge beyond it, owner u0260 / simulator 0.22.61c: a hard-edged second sleeve at the left edge of
// the warped eye while running - the near side's own colour was sampled through the other eye at infinity): look on PAST the near thing (from the
// near side at column x + dir x k0, onward) for the first texel at least twice as far (reversed-Z under half) - the background on its other side -
// within Rmax; 0 = none. qx = its column
static uint32_t beyondNear(const uint32_t *row, int n, int x, int dir, int k0, uint32_t f, int Rmax, int &qx) {
    for (int k = k0 + 1; k <= Rmax; k++) { const int c = x + dir * k; if (c < 0 || c > n - 1) break; const uint32_t t = row[c]; if (t && asF(t) < asF(f) * 0.5f) { qx = c; return t; } }
    return 0; }
// reconstruct: destination uv with depth dd -> the uv to sample in source `own` (0 = A, 1 = B); false = behind it
static bool reconstruct(const float k[kConsts], int own, float u, float v, float dd, float out[2]) {
    const float *S = k + (own ? 20 : 0), *D = k + 40; float e[3], w[3], q[3]; ray(D, u, v, e); rotR(D, e, w);
    const bool inf = !(dd > 1e-30f);
    if (inf) rotT(S, w, q); else { const float X[3] = {D[0] + w[0] * (D[3] / dd) - S[0], D[1] + w[1] * (D[3] / dd) - S[1], D[2] + w[2] * (D[3] / dd) - S[2]}; rotT(S, X, q); }
    if (!(-q[2] > 1e-4f)) return false;
    proj(S, q, out); return true; }
// ---- GoTVR 0.22.108 / host 0.18.27: the other eye's layer (docs/AFW_TRANSPARENCY_PLAN.md 4 "Plan B", docs/AFW_VIDEOS_20261102_1318.md 3.2-3.3) ----
// The game re-runs the render graph a second time per tick for the eye the host will WARP (eye B), masked to the transparent passes 45 .. 56 (plus the
// always-run 0 .. 13 that build the view constants), over eye A's opaque HDR; deltaB = what B's transparents added. The host composites it over its warp.
// Everything here is pure (the self-test runs it; xrafw.h kLaySrc / afwob.h kObCs are the same equations in HLSL).
enum : int { kObPasses = 69, kObTransFrom = 45, kObTransTo = 56, kObAlways = 14 };   // NPASS; transparents 45 .. 56; passes < 14 are never masked (r1::maskSecondRun)
// the passes the second run SKIPS (r1::maskSecondRun's convention: bit i set = pass i nopped): every pass >= 14 except 45 .. 56, and - near mode 1 only -
// the opaque passes in nearRun (bits 14 .. 44; anything else in it is ignored: pass 59 = the DLSS evaluate never runs twice)
static inline void obSkipMask(uint64_t &m0, uint64_t &m1, uint64_t nearRun = 0) {
    m0 = 0; m1 = 0;
    for (int i = kObAlways; i < kObPasses; i++) { if (i >= kObTransFrom && i <= kObTransTo) continue; if (i < kObTransFrom && ((nearRun >> i) & 1ull)) continue; if (i < 64) m0 |= 1ull << i; else m1 |= 1ull << (i - 64); } }
static inline bool obRuns(uint64_t m0, uint64_t m1, int i) { if (i < 0 || i >= kObPasses) return false; if (i < kObAlways) return true; return !(i < 64 ? ((m0 >> i) & 1ull) : ((m1 >> (i - 64)) & 1ull)); }
// the eye B the second run renders: the other eye of this tick's (A's) - under afw_fixed_eye only the right one (A must be the left); -1 = none
static inline int obOtherEye(int eyeA, bool fixedEye) { if (eyeA != 0 && eyeA != 1) return -1; if (fixedEye) return eyeA == 0 ? 1 : -1; return 1 - eyeA; }
// eye B's camera rows from eye A's (hSlot43's compose: O = Rg^T r, pos = anchor + (dg . r) * unitsPerM, r = the levelled, VR-turned anchor rows):
// r = Rg_A O_A, O_B = Rg_B^T r. oB keeps A's POSITION (BUG-20: the engine renders camera-relative - rfix) and dlt = B's position - A's (game units)
static inline void obEyeRows(const float RgA[3][3], const float dgA[3], const float RgB[3][3], const float dgB[3], const float oA[16], float unitsPerM, bool headPos, float oB[16], float dlt[3]) {
    memcpy(oB, oA, 64); float r[3][3];
    for (int k = 0; k < 3; k++) for (int c = 0; c < 3; c++) { float v = 0; for (int i = 0; i < 3; i++) v += RgA[k][i] * oA[i * 4 + c]; r[k][c] = v; }
    for (int i = 0; i < 3; i++) for (int c = 0; c < 3; c++) { float v = 0; for (int k = 0; k < 3; k++) v += RgB[k][i] * r[k][c]; oB[i * 4 + c] = v; }
    for (int c = 0; c < 3; c++) { float v = 0; if (headPos) for (int k = 0; k < 3; k++) v += (dgB[k] - dgA[k]) * r[k][c]; dlt[c] = v * unitsPerM; } }
// near mode (research): keep only the draw keys whose renderer is near (stable for the kept ones: the executor batches runs of equal keys); returns how many
template <class F> static inline int obCompact(uint64_t *keys, int n, F isNear) { int k = 0; for (int i = 0; i < n; i++) if (isNear(keys[i])) { if (i != k) { const uint64_t t = keys[k]; keys[k] = keys[i]; keys[i] = t; } k++; } return k; }
// a renderer record (view + 0x13B0 [slot * 0x80]): +8 the draw object (vtable; Pass_Draw calls its +0x58), +0x10 an object whose world box is at +0x1E0 (min) /
// +0x1F0 (max) - Pass_Draw reads it relative to CAM-A + 0x550 for type 0x4DD (decompiled 0x9B5C20). The guess: kind bit 0 = one of the two pointers IS a
// near-set entity (Jin, a held model, Jin's gadgets), bit 1 = the box is sane and within `radius` of the camera (types other than 0x4DD may keep other data there)
static inline float obBoxDist(const float mn[3], const float mx[3], const float p[3]) { float s = 0; for (int i = 0; i < 3; i++) { const float d = p[i] < mn[i] ? mn[i] - p[i] : p[i] > mx[i] ? p[i] - mx[i] : 0.0f; s += d * d; } return sqrtf(s); }
static inline bool obBoxSane(const float mn[3], const float mx[3], float maxSide) { for (int i = 0; i < 3; i++) { if (!std::isfinite(mn[i]) || !std::isfinite(mx[i]) || !(mx[i] >= mn[i]) || mx[i] - mn[i] > maxSide) return false; } return true; }
static inline int obNearKind(const void *obj, const void *bnd, const float *box, const void *const *set, int ns, const float cam[3], float radius, float maxSide) {
    int k = 0; for (int i = 0; i < ns; i++) if (set[i] && (set[i] == obj || set[i] == bnd)) { k |= 1; break; }
    if (box && obBoxSane(box, box + 3, maxSide) && obBoxDist(box, box + 3, cam) <= radius) k |= 2; return k; }
// the composite's tone map (the engine's own curve and exposure are unknown - R0 of docs/AFW_REVIEW_0_22_72.md 4 not done): Reinhard on luminance,
// L = X / (1 + Y(X)), exactly invertible below Y = 1: X = L / (1 - Y(L)). The host's images hold gamma-encoded bytes (sRGB curve): L = lin(byte).
// out = tm(tm_inv(warped) + exposure * deltaB) - with deltaB = 0 the warped pixel comes back unchanged (the round trip), so the layer never changes a pixel
// the transparents did not touch; afw_other_trans_exposure scales deltaB (calibrate: fire as bright in the warped eye as in the native one)
static inline float obLum(const float c[3]) { return 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]; }
static inline void obTmInv(const float L[3], float X[3]) { float y = obLum(L); y = y < 0.0f ? 0.0f : y > 0.999f ? 0.999f : y; for (int i = 0; i < 3; i++) X[i] = (L[i] > 0.0f ? L[i] : 0.0f) / (1.0f - y); }
static inline void obTm(const float X[3], float L[3]) { float c[3]; for (int i = 0; i < 3; i++) c[i] = X[i] > 0.0f ? X[i] : 0.0f; const float y = obLum(c); for (int i = 0; i < 3; i++) L[i] = c[i] / (1.0f + y); }
static inline float obLin1(float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
static inline float obEnc1(float c) { return c <= 0.0031308f ? c * 12.92f : 1.055f * powf(c > 0.0f ? c : 0.0f, 1.0f / 2.4f) - 0.055f; }
static inline float obSat(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }
static inline void obTransComposite(const float wLin[3], const float delta[3], float exposure, float out[3]) {
    if (!(delta[0] == delta[0] && delta[1] == delta[1] && delta[2] == delta[2])) { for (int i = 0; i < 3; i++) out[i] = obSat(wLin[i]); return; }   // a NaN anywhere: the warp as it is (kLaySrc: all(dl == dl))
    float X[3]; obTmInv(wLin, X); for (int i = 0; i < 3; i++) { X[i] += exposure * delta[i]; if (X[i] < 0.0f) X[i] = 0.0f; }
    obTm(X, out); for (int i = 0; i < 3; i++) out[i] = obSat(out[i]); }
// the near layer (near mode 1): its depth (reversed-Z, 0 = none) against the warp's - the nearer wins; then its colour is tone mapped (HDR), else the warp
// (with the transparents' delta where the layer has no near texel)
static inline bool obNearWins(float nearD, float warpD) { return nearD > 1e-7f && nearD > warpD; }
static inline void obComposite(const float wLin[3], float warpD, const float layC[3], float layD, bool hasTrans, bool hasNear, float exposure, float out[3]) {
    if (hasNear && layD > 1e-7f) { if (obNearWins(layD, warpD)) { float X[3]; for (int i = 0; i < 3; i++) X[i] = exposure * layC[i]; obTm(X, out); for (int i = 0; i < 3; i++) out[i] = obSat(out[i]); return; }
        for (int i = 0; i < 3; i++) out[i] = obSat(wLin[i]); return; }   // a near texel behind the warped surface: the warp (and no delta - the colour there is the near thing's)
    if (hasTrans) { obTransComposite(wLin, layC, exposure, out); return; }
    for (int i = 0; i < 3; i++) out[i] = obSat(wLin[i]); }
}

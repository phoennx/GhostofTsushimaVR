// afwref.h - GoTVR host 0.18.28 (docs/AFW_TEMPORAL.md, Phase 0): the WHOLE AFW warp of one eye on the CPU - xrafw.h kSrc's emask, splat and resolve (ps)
// transliterated line by line, for the offline ghost metric (tools/afwscore.cpp) and the self-test (stAfwRef). Pure C++ (no Windows / D3D types): the
// constants are the shader's cbuffer K as afwmath constants() fills it (88 floats), the images are plain arrays.
//   colour: RGB 0..1 as the shader samples it (the images hold gamma-encoded bytes; a UNORM view), w x h
//   depth : the 32-bit words of the published depth (reversed-Z float, cover bits 0-3, the moving bit 4), dw x dh
// Any change to kSrc's emask / splat / ps must be made here too: tools/afwscore.cpp reports how many pixels of a capture the GPU's own warp and this
// one agree on (the Phase 0 gate) - a mismatch shows up there.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <vector>
#include <algorithm>
namespace afwref {
typedef uint32_t u32;
struct f2 { float x, y; };
struct f3 { float x, y, z; };
struct i2 { int x, y; };
static inline f3 operator+(f3 a, f3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline f3 operator-(f3 a, f3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline f3 operator*(f3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
static inline float dot3(f3 a, f3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline float asF(u32 u) { float f; memcpy(&f, &u, 4); return f; }
static inline u32 asU(float f) { u32 u; memcpy(&u, &f, 4); return u; }
static inline float sat(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }
static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
// the cbuffer K (afwmath constants(): aP aR0..2 aT | bP bR0..2 bT | dP dR0..2 dT | sz sz2 prm prm2 prm3 prm4 prm5)
struct K { const float *k; const float *P(int c) const { return k + 20 * c; } float aPw() const { return k[3]; } float bPw() const { return k[23]; } float dPw() const { return k[43]; }
    float sz(int i) const { return k[60 + i]; } float sz2(int i) const { return k[64 + i]; } float prm(int i) const { return k[68 + i]; } float prm2(int i) const { return k[72 + i]; }
    float prm3(int i) const { return k[76 + i]; } float prm4(int i) const { return k[80 + i]; } float prm5(int i) const { return k[84 + i]; } };
enum { CA_ = 0, CB_ = 1, CD_ = 2 };   // camera blocks: A, B, the destination
static inline f3 rotR(const K &k, int c, f3 v) { const float *r = k.P(c) + 4; return {r[0] * v.x + r[1] * v.y + r[2] * v.z, r[4] * v.x + r[5] * v.y + r[6] * v.z, r[8] * v.x + r[9] * v.y + r[10] * v.z}; }
static inline f3 rotT(const K &k, int c, f3 v) { const float *r = k.P(c) + 4; return {r[0] * v.x + r[4] * v.y + r[8] * v.z, r[1] * v.x + r[5] * v.y + r[9] * v.z, r[2] * v.x + r[6] * v.y + r[10] * v.z}; }
static inline f3 pos(const K &k, int c) { const float *p = k.P(c); return {p[0], p[1], p[2]}; }
static inline f3 ray(const K &k, int c, f2 uv) { const float *T = k.P(c) + 16; return {T[0] + uv.x * (T[1] - T[0]), T[2] - uv.y * (T[2] - T[3]), -1.0f}; }
static inline f2 proj(const K &k, int c, f3 q) { const float *T = k.P(c) + 16; const float z = -q.z; const float tx = q.x / z, ty = q.y / z; return {(tx - T[0]) / (T[1] - T[0]), (T[2] - ty) / (T[2] - T[3])}; }
struct Col { int w = 0, h = 0; const float *p = nullptr;   // RGB
    f3 load(int x, int y) const { x = clampi(x, 0, w - 1); y = clampi(y, 0, h - 1); const float *c = p + 3 * ((size_t)y * w + x); return {c[0], c[1], c[2]}; }
    f3 sample(f2 uv) const {   // SampleLevel, MIN_MAG_MIP_LINEAR, CLAMP
        const float fx = uv.x * w - 0.5f, fy = uv.y * h - 0.5f; const int x0 = (int)floorf(fx), y0 = (int)floorf(fy); const float ax = fx - x0, ay = fy - y0;
        const f3 a = load(x0, y0), b = load(x0 + 1, y0), c = load(x0, y0 + 1), d = load(x0 + 1, y0 + 1);
        return (a * (1 - ax) + b * ax) * (1 - ay) + (c * (1 - ax) + d * ax) * ay; }
    // 0.18.38 research (afwscore AFW_CR; TAA history resampling - Karis 2014, Jimenez 2016): 4 x 4 Catmull-Rom, clamped to the 2 x 2 bilinear
    // footprint's range (no ringing) - the bilinear read softens every warped pixel a little
    f3 sampleCR(f2 uv) const {
        const float fx = uv.x * w - 0.5f, fy = uv.y * h - 0.5f; const int x0 = (int)floorf(fx), y0 = (int)floorf(fy); const float tx = fx - x0, ty = fy - y0;
        auto wt = [](float t, float *o) { const float t2 = t * t, t3 = t2 * t; o[0] = -0.5f * t3 + t2 - 0.5f * t; o[1] = 1.5f * t3 - 2.5f * t2 + 1.0f; o[2] = -1.5f * t3 + 2.0f * t2 + 0.5f * t; o[3] = 0.5f * t3 - 0.5f * t2; };
        float wx[4], wy[4]; wt(tx, wx); wt(ty, wy); f3 r{0, 0, 0};
        for (int j = 0; j < 4; j++) { f3 row{0, 0, 0}; for (int i = 0; i < 4; i++) row = row + load(x0 - 1 + i, y0 - 1 + j) * wx[i]; r = r + row * wy[j]; }
        const f3 a = load(x0, y0), b = load(x0 + 1, y0), c = load(x0, y0 + 1), d = load(x0 + 1, y0 + 1);
        const f3 lo{std::min(std::min(a.x, b.x), std::min(c.x, d.x)), std::min(std::min(a.y, b.y), std::min(c.y, d.y)), std::min(std::min(a.z, b.z), std::min(c.z, d.z))};
        const f3 hi{std::max(std::max(a.x, b.x), std::max(c.x, d.x)), std::max(std::max(a.y, b.y), std::max(c.y, d.y)), std::max(std::max(a.z, b.z), std::max(c.z, d.z))};
        return {std::min(std::max(r.x, lo.x), hi.x), std::min(std::max(r.y, lo.y), hi.y), std::min(std::max(r.z, lo.z), hi.z)}; } };
static int g_cr = 0;   // 0.18.38 research: 1 = Catmull-Rom for the warp's reads of A (off an edge) and B; 2 = A only; 3 = B only
static inline f3 smpA(const Col &c, f2 uv) { return (g_cr == 1 || g_cr == 2) ? c.sampleCR(uv) : c.sample(uv); }
static inline f3 smpB(const Col &c, f2 uv) { return (g_cr == 1 || g_cr == 3) ? c.sampleCR(uv) : c.sample(uv); }
struct Dep { int w = 0, h = 0; const u32 *p = nullptr; float load(int x, int y) const { if (x < 0 || y < 0 || x >= w || y >= h) return 0.0f; return asF(p[(size_t)y * w + x]); }   // Load out of range = 0
    u32 bits(int x, int y) const { if (x < 0 || y < 0 || x >= w || y >= h) return 0u; return p[(size_t)y * w + x]; } };
static inline i2 adir(int j) { static const int t[8][2] = {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}}; return {t[j][0], t[j][1]}; }
// a source of the warp: colour + depth (A: the other eye's newest; B: this eye's own last image)
struct Src { Col c; Dep d; };
struct Out { int w = 0, h = 0; std::vector<float> c; std::vector<float> d; std::vector<uint8_t> src; std::vector<uint8_t> aedge; };   // colour RGB (gamma-encoded 0..1), depth (reversed-Z), the source per pixel (0 A, 1 B, 2 stretched, 3 B unwarped, 4 transparents)
// ---- emask (A's per-texel tests) ----
static void emask(const K &k, const Dep &DA, std::vector<u32> &E) {
    const int w2 = (int)k.sz2(0), h2 = (int)k.sz2(1); E.assign((size_t)w2 * h2, 0u);
    for (int y = 0; y < h2; y++) for (int x = 0; x < w2; x++) {
        auto tl = [&](int ox, int oy) { return DA.load(clampi(x + ox, 0, w2 - 1), clampi(y + oy, 0, h2 - 1)); };
        const float dc = tl(0, 0); u32 e = 0u; const float rj = fabsf(k.prm2(2));
        if (rj > 1.0f) { float dm = dc; int bx = 0, by = 0;
            for (int oy = -2; oy <= 2; oy++) for (int ox = -2; ox <= 2; ox++) { const float dn = tl(ox, oy); if (dn > dm) { dm = dn; bx = ox; by = oy; } }
            if (dm > dc * rj) e |= 1u | ((u32)(bx + 2) << 4) | ((u32)(by + 2) << 7);
            float lo = 1e30f, hi = 0.0f; for (int ey = -1; ey <= 1; ey++) for (int ex = -1; ex <= 1; ex++) { const float dn = tl(ex, ey); lo = std::min(lo, dn); hi = std::max(hi, dn); }
            if (hi > std::max(lo, 1e-7f) * rj) e |= 2u; }
        const u32 cv = asU(dc) & 15u; if (cv != 0u) e |= 4u | (cv << 10);
        if (k.prm3(2) > 0.5f && (asU(dc) & 16u) != 0u) e |= 1u << 15;
        if (k.prm3(0) > 0.5f && cv >= 5u && dc > 0.0f) { float bst = 0.0f; u32 bi = 0u;
            for (int r = 0; r < 6; r++) for (int j = 0; j < 8; j++) { const int rad = 2 + 4 * r; const i2 a = adir(j); const float dn = DA.load(clampi(x + a.x * rad, 0, w2 - 1), clampi(y + a.y * rad, 0, h2 - 1)); if (dn > bst) { bst = dn; bi = (u32)(r * 8 + j); } }
            if (bst >= 2.0f * dc) { const float zn = k.aPw() / bst; if (zn >= 1.5f || (k.prm3(1) > 0.5f && zn <= 2.0f)) e |= (1u << 14) | (bi << 16); } }
        E[(size_t)y * w2 + x] = e; } }
// ---- splat (A's depth -> the destination map, nearest wins) ----
static float g_jitA[2] = {0.0f, 0.0f};   // research (afwscore AFW_JIT): A's depth texels offset by this many render pixels (the DLSS jitter test)
static bool spl(const K &k, int tx, int ty, float d, f2 &px, u32 &v) {
    const f3 w = rotR(k, CA_, ray(k, CA_, {(tx + 0.5f + g_jitA[0]) / k.sz2(0), (ty + 0.5f + g_jitA[1]) / k.sz2(1)})); const bool inf = !(d > 1e-7f);
    const f3 q = inf ? rotT(k, CD_, w) : rotT(k, CD_, pos(k, CA_) + w * (k.aPw() / d) - pos(k, CD_)); px = {0, 0}; v = 0u; if (!(-q.z > 1e-4f)) return false;
    const f2 pr = proj(k, CD_, q); px = {pr.x * k.sz(2), pr.y * k.sz(3)}; v = std::max(asU(inf ? 0.0f : k.dPw() / -q.z), 1u); return true; }
static int g_thin = 0;   // 0.18.37 research (afwscore AFW_THIN; Botsch 2005 / Schuetz 2021 footprint splats): a texel with no same-surface neighbour (grass, a leaf, an edge-on blade) covers its own footprint, not one pixel
static bool splf(const K &k, float fx, float fy, float d, f2 &px) {   // spl at a texel-space point (corners)
    const f3 w = rotR(k, CA_, ray(k, CA_, {fx / k.sz2(0), fy / k.sz2(1)})); const f3 q = rotT(k, CD_, pos(k, CA_) + w * (k.aPw() / d) - pos(k, CD_)); if (!(-q.z > 1e-4f)) return false;
    const f2 pr = proj(k, CD_, q); px = {pr.x * k.sz(2), pr.y * k.sz(3)}; return true; }
// 0.18.45 afw_hands_own_m (owner: "if the hands look VERY much like they do in AER, that is good enough"): within this range (m) the other eye's
// texels are not warped at all (the hands, the katana, what Jin holds - their warp lands at the other eye's disparity, beside this eye's own hand)
// and this eye's own last image moved by its vectors is taken there instead, also where the game marks the texel moving - each eye's hands
// from its own render, as in alternate-eye. Only with the temporal source (warpT); xrafw.h hprm.w
static float g_handsOwnM = 0.0f; static bool g_inT = false;
static void splat(const K &k, const Dep &DS, const std::vector<u32> &E, std::vector<u32> &M) {
    const int w2 = (int)k.sz2(0), h2 = (int)k.sz2(1), mw = (int)k.sz(2), mh = (int)k.sz(3); M.assign((size_t)mw * mh, 0u);
    auto put = [&](int x, int y, u32 v) { if (x >= 0 && y >= 0 && x < mw && y < mh) { u32 &m = M[(size_t)y * mw + x]; if (v > m) m = v; } };
    for (int y = 0; y < h2; y++) for (int x = 0; x < w2; x++) {
        if (k.k[47]>0.f && k.k[47]*2.f<h2 && std::min(y,h2-1-y)<k.k[47]) continue;
        float d = DS.load(x, y); const float d0 = d;
        if (k.prm2(1) > 1.0f) { float m = d; for (int oy = -1; oy <= 1; oy++) for (int ox = -1; ox <= 1; ox++) m = std::max(m, DS.load(clampi(x + ox, 0, w2 - 1), clampi(y + oy, 0, h2 - 1))); if (m > d * k.prm2(1)) d = m; }
        const u32 em = E[(size_t)y * w2 + x];
        if (k.prm3(0) > 0.5f && (em & (1u << 14)) != 0u) { const u32 bi = (em >> 16) & 63u; const i2 a = adir((int)(bi & 7u)); const int rad = 2 + 4 * (int)(bi >> 3); d = DS.load(clampi(x + a.x * rad, 0, w2 - 1), clampi(y + a.y * rad, 0, h2 - 1)); }
        if (g_inT && g_handsOwnM > 0.0f && d > 1e-7f && k.aPw() / d < g_handsOwnM) continue;
        f2 px; u32 v; if (!spl(k, x, y, d, px, v)) continue; const int pxi = (int)floorf(px.x), pyi = (int)floorf(px.y);
        if (v != 1u) { const bool sil = d != d0 || (k.prm3(3) < 8.5f && (em & 3u) != 0u); v = sil ? (v | 1u) : std::max(v & ~1u, 2u); }
        put(pxi, pyi, v);
        if (k.prm4(0) >= 1.0f && d == d0 && d > 1e-7f) { f2 mn = px, mx = px; int nok = 0;
            for (int i = 1; i < 4; i++) { const int tx = x + (i & 1), ty = y + (i >> 1); if (tx < w2 && ty < h2) { const float dn = DS.load(tx, ty);
                if (dn > 1e-7f && std::max(d, dn) <= std::min(d, dn) * k.prm4(1)) { f2 pn; u32 vn; if (spl(k, tx, ty, dn, pn, vn)) { mn = {std::min(mn.x, pn.x), std::min(mn.y, pn.y)}; mx = {std::max(mx.x, pn.x), std::max(mx.y, pn.y)}; nok++; } } } }
            if (nok > 0) { const int a0x = (int)ceilf(mn.x - 0.5f), a0y = (int)ceilf(mn.y - 0.5f), a1x = (int)floorf(mx.x - 0.5f), a1y = (int)floorf(mx.y - 0.5f);
                if (a1x >= a0x && a1y >= a0y && (float)(a1x - a0x + 1) <= k.prm4(0) && (float)(a1y - a0y + 1) <= k.prm4(0)) for (int yy = a0y; yy <= a1y; yy++) for (int xx = a0x; xx <= a1x; xx++) put(xx, yy, v); }
            else if (g_thin) { f2 cmn{1e9f, 1e9f}, cmx{-1e9f, -1e9f}; bool ok = true; for (int i = 0; i < 4 && ok; i++) { f2 pc; if (!splf(k, (float)x + (float)(i & 1), (float)y + (float)(i >> 1), d, pc)) ok = false; else { cmn = {std::min(cmn.x, pc.x), std::min(cmn.y, pc.y)}; cmx = {std::max(cmx.x, pc.x), std::max(cmx.y, pc.y)}; } }
                if (ok) { const int a0x = (int)ceilf(cmn.x - 0.5f), a0y = (int)ceilf(cmn.y - 0.5f), a1x = (int)floorf(cmx.x - 0.5f), a1y = (int)floorf(cmx.y - 0.5f);   // the pixel centres inside the texel's own footprint (at most 3 x 3)
                    if (a1x >= a0x && a1y >= a0y && a1x - a0x < 3 && a1y - a0y < 3) for (int yy = a0y; yy <= a1y; yy++) for (int xx = a0x; xx <= a1x; xx++) put(xx, yy, v); } } } } }
// ---- the resolve (ps) ----
struct Ctx { const K *k; Src A, B; bool hasB; const std::vector<u32> *M, *E; int mw, mh;
    u32 MA(int x, int y) const { if (x < 0 || y < 0 || x >= mw || y >= mh) return 0u; return (*M)[(size_t)y * mw + x]; }
    u32 ET(int x, int y) const { const int w2 = (int)k->sz2(0), h2 = (int)k->sz2(1); if (x < 0 || y < 0 || x >= w2 || y >= h2) return 0u; return (*E)[(size_t)y * w2 + x]; }
    const Dep &DS() const { return hasB ? B.d : A.d; } const Col &CB() const { return hasB ? B.c : A.c; } };
static inline float dsAt(const Ctx &x, f2 u, int wz, int hz) { return x.DS().load(std::min((int)(u.x * wz), wz - 1), std::min((int)(u.y * hz), hz - 1)); }
static int g_fringeB = 0; static float g_fringeBRatio = 1.15f; static int g_fringeBR = 2; static float g_fringeBNearM = 0.0f;   // 0.18.42 (AFW_FRINGEB; owner's handoff step 1): the fringe test on the FILL source - a texel of this eye's older image with a nearer texel within R (x ratio) is a silhouette fringe texel (anti-aliased: the near thing's colour at the background's depth) and is never taken; bit 0 own(), bit 1 ownIter (hole fill), bit 2 the temporal hole fill, bit 3 every temporal texel
static inline bool fringeB(const Ctx &x, f2 u) { const int wz = (int)x.k->sz2(2), hz = (int)x.k->sz2(3); const int bx = std::min((int)(u.x * wz), wz - 1), by = std::min((int)(u.y * hz), hz - 1); const float dc = x.DS().load(bx, by);
    for (int r = 1; r <= g_fringeBR; r++) for (int j = 0; j < 8; j++) { const i2 a = adir(j); const float dn = x.DS().load(clampi(bx + a.x * r, 0, wz - 1), clampi(by + a.y * r, 0, hz - 1)); if (dn > std::max(dc, 1e-7f) * g_fringeBRatio && !(g_fringeBNearM > 0.0f && !(dn > x.k->bPw() / g_fringeBNearM))) return true; }
    return false; }
static bool own(const Ctx &x, f2 uv, float dd, float tol, f2 &ub) {
    const K &k = *x.k; const f3 w = rotR(k, CD_, ray(k, CD_, uv)); const bool inf = !(dd > 1e-30f);
    const f3 q = inf ? rotT(k, CB_, w) : rotT(k, CB_, pos(k, CD_) + w * (k.dPw() / dd) - pos(k, CB_)); ub = {-1, -1};
    if (!(-q.z > 1e-4f)) return false; ub = proj(k, CB_, q); if (ub.x < 0.0f || ub.y < 0.0f || ub.x >= 1.0f || ub.y >= 1.0f) return false;
    const float db = dsAt(x, ub, (int)k.sz2(2), (int)k.sz2(3));
    if (inf) return !(db > 1e-7f); const float eb = k.bPw() / -q.z; if (!(fabsf(db - eb) <= tol * std::max(db, eb))) return false; if ((g_fringeB & 1) && fringeB(x, ub)) return false; return true; }
static bool ownIterFrom(const Ctx &x, f2 uv, f2 u0, int iters, f2 &ub, float &dd) {
    const K &k = *x.k; f2 u = u0; ub = uv; dd = 0;
    for (int i = 0; i < iters; i++) {
        const float db = dsAt(x, u, (int)k.sz2(2), (int)k.sz2(3)); const bool inf = !(db > 1e-7f);
        const f3 w = rotR(k, CB_, ray(k, CB_, u)); const f3 q = inf ? rotT(k, CD_, w) : rotT(k, CD_, pos(k, CB_) + w * (k.bPw() / db) - pos(k, CD_));
        if (!(-q.z > 1e-4f)) return false;
        const f2 p = proj(k, CD_, q); const f2 e = {uv.x - p.x, uv.y - p.y}; dd = inf ? 0.0f : k.dPw() / -q.z;
        if (fabsf(e.x * k.sz(0)) < 0.75f && fabsf(e.y * k.sz(1)) < 0.75f) { ub = u; if ((g_fringeB & 2) && fringeB(x, ub)) return false; return true; }
        u = {u.x + e.x, u.y + e.y}; if (u.x < 0.0f || u.y < 0.0f || u.x >= 1.0f || u.y >= 1.0f) return false; }
    return false; }
static bool ownIter(const Ctx &x, f2 uv, f2 &ub, float &dd) { return ownIterFrom(x, uv, uv, 4, ub, dd); }
// 0.18.45 (owner: "fill the hole from this eye's own previous frame", not the blocky pyramid). The resolve's hole path took this eye's own last image
// only where it shows the hole's background: where it shows something NEARER (a hand, the arm at the screen edge) it was refused as a possible older copy
// of a thing that has moved, and the hole went to the stretch / the pyramid (the blocks beside the hands and in the corners). Now that nearer surface is
// taken too when B's own motion vector there says it is still (|v| below the own-static threshold): this eye saw it there and it has not moved
static int g_ownSeek = 0; static unsigned long long g_seekIn = 0, g_seekFirst = 0, g_seekHit = 0;   // afwscore AFW_OWNSEEK; xrafw.h `which` bit 10 (afw_hole_own_still)
static bool bStill(const Ctx &x, f2 ub);
static bool ownSeek(const Ctx &x, f2 uv, u32 fb, f2 &ub, float &dd) {
    const K &k = *x.k; g_seekIn++; const bool cv = ownIterFrom(x, uv, uv, 4, ub, dd); if (!cv) return false;
    if (fb == 0u ? !(dd > k.dPw() * 0.5f) : !(dd > asF(fb) * 1.15f)) { g_seekFirst++; return true; }
    if (g_ownSeek && bStill(x, ub)) { g_seekHit++; return true; }
    return false; }
static inline u32 farther(u32 l, u32 r) { return l == 0u ? r : r == 0u ? l : std::min(l, r); }
static inline float L(f3 c) { return dot3(c, {0.2126f, 0.7152f, 0.0722f}); }
static inline f3 lerp3(f3 a, f3 b, float t) { return a + (b - a) * t; }
// 0.18.37 (research: PureDark CombinedWarping / Meta SSR; scored: all -16.6 %, edge -11 %, near -0.6 % with mode bit 2 on the owner's captures): this eye's own
// last image where its depth agrees, but only where B's own motion vector says the surface is static (|v| < ignorePx destination pixels) - swaying
// foliage / moving things stay the other eye's newest image (the 0.18.0 wobble). xrafw.h: `which` bit 2 with the temporal source on (its vectors bound)
static int g_trComp = 1; static int g_trOcc = 0; static float g_trOccNearM = 1.0f;   // 0.18.41 (AFW_TROCC): the composite never pulls an occluder of the other eye (its depth there nearer than the point) or a surface within the hands' range   // 0.18.41 (afwscore AFW_TRCOMP 0): the transparent composite at all (host afw_trans_composite, default 0: it pulled hands / sleeves out beside them in fog - the white ghost edges)
static int g_trFix = 0; static float g_trNear = 1.5f, g_trLift = 0.0f;   // 0.18.38 research (afwscore AFW_TRFIX): the transparent gate (afw_trans_src 2) - bit 0: the brightness test on what is brought in (A at the nearest surface), not the brighter of it and the plain warp (fog beside a dark trunk passed: the trunk pulled into the fog); bit 1: not when that surface is much nearer than this pixel; bit 2: only when what is brought in is brighter than the plain warp there (+ g_trLift) - fire and sparks add light
struct OwnMv { int w = 0, h = 0; const float *p = nullptr; }; static OwnMv g_ownMv; static int g_ownStatic = 0; static float g_ownIgn = 2.5f;
static bool bStill(const Ctx &x, f2 ubt) { if (!g_ownMv.p) return false; const K &k = *x.k; const int bw = (int)k.sz2(2), bh = (int)k.sz2(3); const int vx = std::min(std::max((int)(ubt.x * bw), 0), bw - 1), vy = std::min(std::max((int)(ubt.y * bh), 0), bh - 1);
    const int mx2 = std::min(vx * g_ownMv.w / bw, g_ownMv.w - 1), my2 = std::min(vy * g_ownMv.h / bh, g_ownMv.h - 1); const float *v = g_ownMv.p + 2 * ((size_t)my2 * g_ownMv.w + mx2);
    return fabsf(v[0] * k.sz(0)) + fabsf(v[1] * k.sz(1)) < g_ownIgn; }
static bool g_psAEdge = false;
static void ps(const Ctx &x, int px, int py, f3 &cOut, float &dOut, int &srcOut) { g_psAEdge = false;
    const K &k = *x.k; const f2 uv = {(px + 0.5f) / k.sz(0), (py + 0.5f) / k.sz(1)}; const int mxx = (int)k.sz(2) - 1, mxy = (int)k.sz(3) - 1;
    const int mX = std::min((int)(uv.x * k.sz(2)), mxx), mY = std::min((int)(uv.y * k.sz(3)), mxy); const int mode = (int)k.prm(1); const bool hasB = k.prm(2) > 0.5f;
    const auto atBar=[](float y,float rows,float h) {
        return rows>0.f && rows*2.f<h && std::min(y,1.f-y)*h<rows+1.f;
    };
    const auto heldBar=[&](float y) {
        return k.k[51]>0.f && k.k[51]*2.f<k.sz2(3) && std::min(y,1.f-y)*k.sz2(3)<
               k.k[51]+(k.k[51]*k.sz2(1)>k.k[47]*k.sz2(3)?3.f:1.f);
    };
    const auto direct=[&](bool bar) {
        const float d=x.A.d.load(clampi((int)(uv.x*k.sz2(0)),0,(int)k.sz2(0)-1),clampi((int)(uv.y*k.sz2(1)),0,(int)k.sz2(1)-1));
        dOut=!bar && d<.999f?sat(d*k.dPw()/k.aPw()):0.f;
        cOut=x.A.c.sample(uv); srcOut=0;
    };
    if (atBar(uv.y,k.k[47],k.sz2(1))) { direct(true); return; }
    u32 a = x.MA(mX, mY);
    { u32 nb[8]; int nc = 0, nn = 0; u32 nmax = 0u, nm = 0u; const int iso = k.prm3(3) > 0.5f ? (int)k.prm3(3) : 5;
        for (int j = 0; j < 8; j++) { const int ox = j < 3 ? j - 1 : j < 5 ? (j == 3 ? -1 : 1) : j - 6, oy = j < 3 ? -1 : j < 5 ? 0 : 1; const int qx = mX + ox, qy = mY + oy;
            nb[j] = qx >= 0 && qy >= 0 && qx <= mxx && qy <= mxy ? x.MA(qx, qy) : 0u; if (nb[j] != 0u) { nc++; nmax = std::max(nmax, nb[j]); if (a != 0u && asF(nb[j]) > asF(a) * 1.25f) { nn++; nm |= 1u << j; } } }
        if (a != 0u) { if (k.prm3(3) < 8.5f && (a == 1u || (a & 1u) == 0u) && (iso <= 5 ? nn >= 5 : a == 1u ? nn >= 8 : (nn >= iso || (nm & 0x5Au) == 0x5Au))) a = nmax; }
        else if (nc >= 5) a = nmax; else if (nb[3] != 0u && nb[4] != 0u) a = std::max(nb[3], nb[4]); else if (nb[1] != 0u && nb[6] != 0u) a = std::max(nb[1], nb[6]);
        else if (nb[0] != 0u && nb[7] != 0u) a = std::max(nb[0], nb[7]); else if (nb[2] != 0u && nb[5] != 0u) a = std::max(nb[2], nb[5]); }
    int src = 0; float dd = 0; f2 ud = uv, ub = {0, 0};
    if (a != 0u) { dd = asF(a); f2 ubt; if (hasB && ((mode & 2) != 0 || (g_ownStatic && g_ownMv.p)) && own(x, uv, dd, k.prm(0), ubt)) { bool st = (mode & 2) != 0;
            if (!st) { const int bw = (int)k.sz2(2), bh = (int)k.sz2(3); const int vx = std::min(std::max((int)(ubt.x * bw), 0), bw - 1), vy = std::min(std::max((int)(ubt.y * bh), 0), bh - 1);
                const int mx2 = std::min(vx * g_ownMv.w / bw, g_ownMv.w - 1), my2 = std::min(vy * g_ownMv.h / bh, g_ownMv.h - 1); const float *v = g_ownMv.p + 2 * ((size_t)my2 * g_ownMv.w + mx2);
                st = fabsf(v[0] * k.sz(0)) + fabsf(v[1] * k.sz(1)) < g_ownIgn; }
            if (st) { src = 1; ub = ubt; } } }
    else { u32 l = 0u, r = 0u; int kl = 0, kr = 0; const int R = (int)k.prm(3);
        for (int k1 = 1; k1 <= R && l == 0u; k1++) if (mX - k1 >= 0) { l = x.MA(mX - k1, mY); kl = k1; }
        for (int k2 = 1; k2 <= R && r == 0u; k2++) if (mX + k2 <= mxx) { r = x.MA(mX + k2, mY); kr = k2; }
        f2 ubi; float ddi; const u32 fb = farther(l, r);
        if (hasB && ownSeek(x, uv, fb, ubi, ddi)) { src = 1; ub = ubi; dd = ddi; } else {
            const bool one = (l == 0u) != (r == 0u); const u32 f = fb; const bool nearOne = one && asF(f) > k.dPw() * 0.5f;
            if (f == 0u || nearOne) { f2 ur3 = uv; { const f3 wr3 = rotR(k, CD_, ray(k, CD_, uv)); const f3 qb3 = rotT(k, CB_, wr3); if (-qb3.z > 1e-4f) { const f2 t3 = proj(k, CB_, qb3); if (t3.x >= 0.0f && t3.y >= 0.0f && t3.x < 1.0f && t3.y < 1.0f) ur3 = t3; } }
                const float bd = dsAt(x, ur3, (int)k.sz2(2), (int)k.sz2(3));
                if (hasB && (!(bd > k.bPw() * 0.5f) || (g_ownSeek && bd > 1e-7f && bStill(x, ur3)))) { src = 3; ub = ur3; dd = bd > k.bPw() * 0.5f ? bd : 0.0f; if (bd > k.bPw() * 0.5f) g_seekHit++; } else {
                    u32 g = 0u; int kg = 0; if (f != 0u) { const int dir = r != 0u ? 1 : -1; const int k0 = r != 0u ? kr : kl;
                        for (int k3 = k0 + 1; k3 <= 4 * R && g == 0u; k3++) { const int cx = mX + dir * k3; if (cx < 0 || cx > mxx) break; const u32 t = x.MA(cx, mY); if (t != 0u && asF(t) < asF(f) * 0.5f) { g = t; kg = cx; } } }
                    if (g != 0u) { src = 2; dd = asF(g); ud = {(kg + 0.5f) / k.sz(2), (mY + 0.5f) / k.sz(3)}; } else { src = 2; dd = 0.0f; ud = uv; } } }
            else { dd = asF(f);
                if (hasB && own(x, uv, dd, 4.0f * k.prm(0), ub)) src = 1; else { src = 2; ud = {((f == l && l != 0u) ? mX - kl : mX + kr) + 0.5f, mY + 0.5f}; ud = {ud.x / k.sz(2), ud.y / k.sz(3)}; } } } }
    f3 c;
    const int w2 = (int)k.sz2(0), h2 = (int)k.sz2(1);
    if (src == 1 || src == 3) {
        if (heldBar(ub.y)) { direct(false); return; }
        c = smpB(x.CB(), ub); }
    else { const f3 w = rotR(k, CD_, ray(k, CD_, ud)); const bool inf = !(dd > 1e-30f);
        f3 q = inf ? rotT(k, CA_, w) : rotT(k, CA_, pos(k, CD_) + w * (k.dPw() / dd) - pos(k, CA_));
        if (!(-q.z > 1e-4f)) q = rotT(k, CA_, w);
        f2 ua = proj(k, CA_, q); ua = {sat(ua.x), sat(ua.y)};
        const bool frA = k.prm2(2) > 1.0f || k.prm4(2) > 1.0f;
        if (frA) { const int tax = std::min((int)(ua.x * w2), w2 - 1), tay = std::min((int)(ua.y * h2), h2 - 1); const u32 em = x.ET(tax, tay);
            if ((em & 1u) != 0u && !(k.prm2(3) > 0.0f && (em & 4u) != 0u)) { const int box = (int)((em >> 4) & 7u) - 2, boy = (int)((em >> 7) & 7u) - 2;
                f2 ubf; if (k.prm2(2) > 1.0f && hasB && (em & (1u << 15)) == 0u && own(x, uv, dd, 2.0f * k.prm(0), ubf)) { src = 1; ub = ubf; }
                else { const float dH = x.A.d.load(tax, tay); const int tnx = clampi(tax + box, 0, w2 - 1), tny = clampi(tay + boy, 0, h2 - 1); const float dN = x.A.d.load(tnx, tny); const float zA = !(dd > 1e-30f) || !(-q.z > 1e-4f) ? 0.0f : k.aPw() / -q.z;
                    if (k.prm2(2) <= 1.0f && dH > 0.0f && dN > dH && zA * zA > dH * dN) ua = {(tnx + 0.5f) / w2, (tny + 0.5f) / h2};
                    else { const float ln = std::max(1.0f, sqrtf((float)(box * box + boy * boy))); const float stx = -box / ln, sty = -boy / ln; ua = {sat((tax + 0.5f + stx * 2.0f) / w2), sat((tay + 0.5f + sty * 2.0f) / h2)}; } } } }
        if (src == 1 ? heldBar(ub.y) : atBar(ua.y,k.k[47],k.sz2(1))) { direct(false); return; }
        { const int tcx = std::min((int)(ua.x * w2), w2 - 1), tcy = std::min((int)(ua.y * h2), h2 - 1); g_psAEdge = src != 1 && (x.ET(tcx, tcy) & 2u) != 0u; }   // 0.18.41 research: the other eye's texel sits on its own depth discontinuity (its fringe)
        bool edgeN = false; if (src != 1 && frA) { const int tcx = std::min((int)(ua.x * w2), w2 - 1), tcy = std::min((int)(ua.y * h2), h2 - 1); edgeN = (x.ET(tcx, tcy) & 2u) != 0u; }
        c = src == 1 ? smpB(x.CB(), ub) : edgeN ? x.A.c.sample({(floorf(ua.x * k.sz(0)) + 0.5f) / k.sz(0), (floorf(ua.y * k.sz(1)) + 0.5f) / k.sz(1)}) : smpA(x.A.c, ua); }
    if (src == 0 && hasB && k.prm2(0) > 0.0f) { f2 ub2; if (own(x, uv, dd, 2.0f * k.prm(0), ub2)) { const f3 cb = x.CB().sample(ub2);
        const float ld = fabsf(L(c - cb)); c = lerp3(c, cb, k.prm2(0) * sat(1.0f - ld * 8.0f)); } }
    if (k.prm2(3) > 0.0f && k.prm4(3) > 0.5f && g_trComp) { const f3 wr = rotR(k, CD_, ray(k, CD_, uv));
        const bool infA = !(dd > 1e-30f); const f3 qa = infA ? rotT(k, CA_, wr) : rotT(k, CA_, pos(k, CD_) + wr * (k.dPw() / dd) - pos(k, CA_)); float cvA = 0.0f; bool attA = false;
        if (-qa.z > 1e-4f) { const f2 uaC = proj(k, CA_, qa); if (uaC.x >= 0.0f && uaC.y >= 0.0f && uaC.x < 1.0f && uaC.y < 1.0f) { const u32 emC = x.ET(std::min((int)(uaC.x * w2), w2 - 1), std::min((int)(uaC.y * h2), h2 - 1)); cvA = (float)((emC >> 10) & 15u) / 15.0f; attA = (emC & (1u << 14)) != 0u; } }
        float cvR = 0.0f, lR = 0.0f; { const f3 qr = rotT(k, CA_, wr); if (-qr.z > 1e-4f) { const f2 ur = proj(k, CA_, qr); if (ur.x >= 0.0f && ur.y >= 0.0f && ur.x < 1.0f && ur.y < 1.0f) { cvR = (float)((x.ET(std::min((int)(ur.x * w2), w2 - 1), std::min((int)(ur.y * h2), h2 - 1)) >> 10) & 15u) / 15.0f; if (cvR >= k.prm5(0)) lR = L(x.A.c.sample(ur)); } } }
        if (std::max(cvA, cvR) >= k.prm5(0) && !attA && std::max(L(c), lR) >= k.prm5(2)) { float dt = 0.0f;
            if (k.prm4(3) > 1.5f) { for (int ty = -1; ty <= 1; ty++) for (int tx = -1; tx <= 1; tx++) { const u32 mv = x.MA(clampi(mX + tx * 4, 0, mxx), clampi(mY + ty * 4, 0, mxy)); if (mv > 1u) dt = std::max(dt, asF(mv)); } }
            f3 qt = !(dt > 1e-30f) ? rotT(k, CA_, wr) : rotT(k, CA_, pos(k, CD_) + wr * (k.dPw() / dt) - pos(k, CA_)); if (!(-qt.z > 1e-4f)) qt = rotT(k, CA_, wr);
            const f2 ut = proj(k, CA_, qt); if (ut.x >= 0.0f && ut.y >= 0.0f && ut.x < 1.0f && ut.y < 1.0f) {
                const u32 emT = x.ET(std::min((int)(ut.x * w2), w2 - 1), std::min((int)(ut.y * h2), h2 - 1)); const float cvT = (float)((emT >> 10) & 15u) / 15.0f; const bool attT = (emT & (1u << 14)) != 0u, movT = (emT & (1u << 15)) != 0u;
                const float zT = !(dt > 1e-30f) || !(-qt.z > 1e-4f) ? 0.0f : k.aPw() / -qt.z; const float dAt = x.A.d.load(std::min((int)(ut.x * w2), w2 - 1), std::min((int)(ut.y * h2), h2 - 1)); const bool occT = g_trOcc && (zT > 0.0f ? (dAt > zT * 1.15f || dt > k.dPw() / g_trOccNearM) : dAt > k.dPw() / g_trOccNearM); const float wt = std::max(cvA, cvT); if (wt >= k.prm5(0) && !attT && !movT && !occT && !((g_trFix & 2) && dt > 1e-30f && dd > 1e-30f && dt > dd * g_trNear)) { const f3 ct = x.A.c.sample(ut); const float lc = (g_trFix & 1) ? L(ct) : std::max(L(ct), L(c));
                    float ln = 1e9f; for (int j = 0; j < 8 && lc < ln * k.prm5(1) + k.prm5(2); j++) { const i2 a2 = adir(j); ln = std::min(ln, L(x.A.c.sample({sat(ut.x + a2.x * k.prm5(3) / k.sz(0)), sat(ut.y + a2.y * k.prm5(3) / k.sz(1))}))); }
                    bool gp = lc >= ln * k.prm5(1) + k.prm5(2); if (!gp) { float lf = 1e9f; for (int j = 0; j < 8 && lc < lf * k.prm5(1) * 2.0f + k.prm5(2) * 2.0f; j++) { const i2 a2 = adir(j); lf = std::min(lf, L(x.A.c.sample({sat(ut.x + 3.0f * a2.x * k.prm5(3) / k.sz(0)), sat(ut.y + 3.0f * a2.y * k.prm5(3) / k.sz(1))}))); } gp = lc >= lf * k.prm5(1) * 2.0f + k.prm5(2) * 2.0f; }
                    if (gp && !((g_trFix & 4) && !(L(ct) > L(c) + g_trLift))) { c = ct; src = 4; } } } } }
    if (k.prm2(3) > 0.0f && k.prm4(3) < 0.5f && hasB && g_trComp) { const f3 wr = rotR(k, CD_, ray(k, CD_, uv)); const f3 qb = rotT(k, CB_, wr);
        if (-qb.z > 1e-4f) { const f2 ubr = proj(k, CB_, qb); if (ubr.x >= 0.0f && ubr.y >= 0.0f && ubr.x < 1.0f && ubr.y < 1.0f) {
            const bool infA = !(dd > 1e-30f); const f3 qa = infA ? rotT(k, CA_, wr) : rotT(k, CA_, pos(k, CD_) + wr * (k.dPw() / dd) - pos(k, CA_)); float cvA = 0.0f; bool attA = false, movA = false;
            if (-qa.z > 1e-4f) { const f2 uaC = proj(k, CA_, qa); if (uaC.x >= 0.0f && uaC.y >= 0.0f && uaC.x < 1.0f && uaC.y < 1.0f) { const u32 emC = x.ET(std::min((int)(uaC.x * w2), w2 - 1), std::min((int)(uaC.y * h2), h2 - 1)); cvA = (float)((emC >> 10) & 15u) / 15.0f; attA = (emC & (1u << 14)) != 0u; movA = (emC & (1u << 15)) != 0u; } }
            const int wz = (int)k.sz2(2), hz = (int)k.sz2(3); const float cvB = (float)(asU(x.DS().load(std::min((int)(ubr.x * wz), wz - 1), std::min((int)(ubr.y * hz), hz - 1))) & 15u) / 15.0f; const float wt = std::max(cvA, cvB);
            if (wt > 0.02f && !attA && !movA) { c = lerp3(c, x.CB().sample(ubr), wt); src = 4; } } } }
    if ((mode & 1) != 0) { const f3 t = src == 0 ? f3{1, 0.1f, 0.1f} : src == 1 ? f3{0.1f, 1, 0.1f} : src == 2 ? f3{0.2f, 0.3f, 1} : src == 4 ? f3{1, 0.1f, 1} : f3{1, 0.9f, 0.1f}; c = lerp3(c, t, 0.35f); }
    cOut = c; dOut = dd; srcOut = src; }
// the whole warp: A (+ B when k's prm.z says so) -> out (sz.xy pixels)
static void warp(const float *kk, const Src &A, const Src *B, Out &o) {
    K k{kk}; std::vector<u32> E, M; emask(k, A.d, E); splat(k, A.d, E, M);
    Ctx x; x.k = &k; x.A = A; x.hasB = B != nullptr && k.prm(2) > 0.5f; if (B) x.B = *B; x.M = &M; x.E = &E; x.mw = (int)k.sz(2); x.mh = (int)k.sz(3);
    o.w = (int)k.sz(0); o.h = (int)k.sz(1); o.c.assign((size_t)o.w * o.h * 3, 0.0f); o.d.assign((size_t)o.w * o.h, 0.0f); o.src.assign((size_t)o.w * o.h, 0); o.aedge.assign((size_t)o.w * o.h, 0);
    for (int y = 0; y < o.h; y++) for (int xx = 0; xx < o.w; xx++) { f3 c; float d; int s; ps(x, xx, y, c, d, s); float *p = &o.c[3 * ((size_t)y * o.w + xx)]; p[0] = c.x; p[1] = c.y; p[2] = c.z; o.d[(size_t)y * o.w + xx] = d; o.src[(size_t)y * o.w + xx] = (uint8_t)s; o.aedge[(size_t)y * o.w + xx] = g_psAEdge ? 1 : 0; } }
// ---- 0.18.34 S6 the cheap pair late warp (xrafw.h kPairSrc ps): each output pixel finds what its display ray hits in A - a march along the ray
// from 0.2 m to infinity (even steps in 1 / depth, at most 4 depth texels apart, 1-16 steps; none for a pure turn), the first step behind A's
// surface, then two fixed-point steps there - and samples A's colour (bilinear). The nearest surface on the ray wins (a near hand is found even
// where the guess at infinity lands on the background beside it). No splat, no holes: a revealed background takes what A shows behind the ray.
struct PairStats { uint64_t px = 0, fast = 0, fixed = 0, march = 0, loads = 0, steps = 0; }; static PairStats g_pairStats;
static void pairWarp(const float *kk, const Src &A, Out &o) {
    K k{kk}; o.w = (int)k.sz(0); o.h = (int)k.sz(1); o.c.assign((size_t)o.w * o.h * 3, 0.0f); o.d.assign((size_t)o.w * o.h, 0.0f); o.src.assign((size_t)o.w * o.h, 0);
    const float aPw = k.aPw(); const int zw = (int)k.sz2(0), zh = (int)k.sz2(1); const f3 o3 = rotT(k, 0, pos(k, 2) - pos(k, 0));
    auto prj = [&](f3 q) { q.z = std::min(q.z, -1e-6f); return proj(k, 0, q); };
    auto dAt = [&](f2 u) { g_pairStats.loads++; return A.d.load(clampi((int)(u.x * zw), 0, zw - 1), clampi((int)(u.y * zh), 0, zh - 1)); };
    const int tw = (zw + 31) / 32, th = (zh + 31) / 32; std::vector<float> T((size_t)tw * th, 0.0f), D((size_t)tw * th, 0.0f);   // 0.18.34 the nearest depth per 32 x 32 tile (tmax), dilated by 2 tiles (tdil)
    for (int y = 0; y < zh; y++) for (int x = 0; x < zw; x++) { float &m = T[(size_t)(y / 32) * tw + x / 32]; m = std::max(m, A.d.load(x, y)); }
    for (int ty = 0; ty < th; ty++) for (int tx = 0; tx < tw; tx++) { float m = 0.0f; for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) m = std::max(m, T[(size_t)clampi(ty + dy, 0, th - 1) * tw + clampi(tx + dx, 0, tw - 1)]); D[(size_t)ty * tw + tx] = m; }
    const bool small = sqrtf(dot3(o3, o3)) <= 0.008f;
    // 0.18.35 the max-depth pyramid (xrafw.h tmax's atlas): levels 2..5 = cells of 4 / 8 / 16 / 32 depth texels; hz(l, cx, cy) the nearest depth in that cell
    std::vector<float> HZ[6]; int hw[6] = {}, hh[6] = {};
    for (int l = 2; l <= 5; l++) { hw[l] = (zw + (1 << l) - 1) >> l; hh[l] = (zh + (1 << l) - 1) >> l; HZ[l].assign((size_t)hw[l] * hh[l], 0.0f); }
    for (int y = 0; y < zh; y++) for (int x = 0; x < zw; x++) { const float d = A.d.load(x, y); for (int l = 2; l <= 5; l++) { float &m = HZ[l][(size_t)(y >> l) * hw[l] + (x >> l)]; m = std::max(m, d); } }
    auto hz = [&](int l, int cx, int cy) { g_pairStats.loads++; return HZ[l][(size_t)clampi(cy, 0, hh[l] - 1) * hw[l] + clampi(cx, 0, hw[l] - 1)]; };
    auto qmax = [&](f2 u0, f2 u1) {   // the nearest depth over the box of u0 .. u1 (+ 1 texel): 2 x 2 cells of the finest level that covers it; -1 = too big
        const float ax = std::min(u0.x, u1.x) * zw, ay = std::min(u0.y, u1.y) * zh, bx = std::max(u0.x, u1.x) * zw, by = std::max(u0.y, u1.y) * zh;
        if (!(ax > -1e6f && ay > -1e6f && bx < 1e6f && by < 1e6f)) return -1.0f;
        const int x0 = clampi((int)floorf(ax) - 1, 0, zw - 1), y0 = clampi((int)floorf(ay) - 1, 0, zh - 1), x1 = clampi((int)floorf(bx) + 1, 0, zw - 1), y1 = clampi((int)floorf(by) + 1, 0, zh - 1);
        for (int l = 2; l <= 5; l++) { const int cax = x0 >> l, cay = y0 >> l, cbx = x1 >> l, cby = y1 >> l; if (cbx - cax <= 1 && cby - cay <= 1) { float m = hz(l, cax, cay); if (cbx != cax) m = std::max(m, hz(l, cbx, cay)); if (cby != cay) { m = std::max(m, hz(l, cax, cby)); if (cbx != cax) m = std::max(m, hz(l, cbx, cby)); } return m; } }   // only the cells the box touches
        return -1.0f; };
    for (int y = 0; y < o.h; y++) for (int x = 0; x < o.w; x++) {
        const f3 wa = rotT(k, 0, rotR(k, 2, ray(k, 2, {(x + 0.5f) / o.w, (y + 0.5f) / o.h}))); const f2 inf = prj(wa); f2 uv = inf;
        if (wa.z < -1e-6f) {
            float rzn = 5.0f, rzMax = 1e9f; if (small) { const int tx = clampi((int)(inf.x * zw) / 32, 0, tw - 1), ty = clampi((int)(inf.y * zh) / 32, 0, th - 1); rzMax = D[(size_t)ty * tw + tx] / aPw; rzn = std::min(10.0f, std::max(0.02f, rzMax * 1.02f + 0.02f)); }   // 0.18.34 from just before the nearest thing within 2 tiles
            auto at = [&](float rz) { const float z = 1.0f / std::max(rz, 1e-6f); const float t = std::max((-z - o3.z) / wa.z, 0.0f); return prj(o3 + wa * t); };   // the ray's point at A-depth 1 / rz
            f2 un = at(rzn);
            if (small) { const float m = qmax(un, inf); if (m >= 0.0f) { const float r2 = m / aPw * 1.02f; if (r2 < rzn) { rzn = std::max(r2, 1e-4f); un = at(rzn); } } }   // 0.18.35 hi-Z: the nearest thing on the ray's own path, not within 2 tiles
            const float L0 = sqrtf((un.x - inf.x) * (un.x - inf.x) * zw * zw + (un.y - inf.y) * (un.y - inf.y) * zh * zh);
            g_pairStats.px++; if (L0 < 1.0f) { g_pairStats.fast++; const float d = dAt(inf); if (d > 1e-7f) { const float t = (-(aPw / d) - o3.z) / wa.z; if (t > 0.0f) uv = prj(o3 + wa * t); } }   // the whole ray within one depth texel (a turn, a sub-mm move): one fixed-point step
            else {
            // 0.18.34 (references: joeyhodge DIBR's 2 fixed-point steps; Lee et al. 2018 bounded search): the fixed point from the rotation-only guess first; when it
            // converges and nothing nearer lies within the region, it is the answer - else the march covers only the depths between it and the nearest thing
            float df = dAt(inf); f2 uf = inf; bool conv = !(df > 1e-7f);
            for (int k2 = 0; k2 < 3 && !conv; k2++) { const f2 u2 = at(df / aPw); const float d2 = dAt(u2); uf = u2; if (fabsf(d2 - df) <= 0.01f * df) conv = true; df = d2; if (!(df > 1e-7f)) break; }
            const float rzLow = conv && df > 1e-7f ? df / aPw : 0.0f; bool clear = false;
            if (small) { const float m = qmax(un, rzLow > 0.0f ? at(rzLow) : inf); if (m >= 0.0f) { const float mr = m / aPw; if (conv && mr <= rzLow * 1.01f) clear = true; else if (mr * 1.02f < rzn) { rzn = std::max(mr * 1.02f, rzLow); un = at(rzn); } } }   // 0.18.35 nothing nearer than the fixed point's surface on the path: done; else the march from the nearest thing on it
            if (conv && small && (rzMax <= rzLow * 1.01f || clear)) { uv = uf; g_pairStats.fixed++; }   // nothing nearer than the surface found: done
            else {
            const f2 ul = rzLow > 0.0f ? at(rzLow) : inf; const float L = sqrtf((un.x - ul.x) * (un.x - ul.x) * zw * zw + (un.y - ul.y) * (un.y - ul.y) * zh * zh); const int n = std::min(32, std::max(1, (int)ceilf(L / 2.0f))); const float span = rzn - rzLow;   // steps of 2 depth texels
            g_pairStats.march++; g_pairStats.steps += (uint64_t)n;
            bool hit = false, behind = false; float lo = rzn, hi = rzn, fbF = rzn, fbB = rzn, prevS = 0.0f;
            auto behindAt = [&](float rz, float &sRz) { const float d = dAt(rz > 0.0f ? at(rz) : inf); sRz = d > 1e-7f ? d / aPw : 0.0f; return d > 1e-7f && rz <= sRz; };
            for (int i = 0; i <= n && !hit; i++) { float rz = rzn - span * (float)i / n, sRz; bool bh = behindAt(rz, sRz);
                if (!bh && i > 0 && rz < prevS) { const float r0 = lo; for (int j = 1; j < 4 && !bh; j++) { const float rj = r0 + (rz - r0) * (float)j / 4.0f; float sj; if (behindAt(rj, sj)) { bh = true; rz = rj; sRz = sj; } else lo = rj; } }   // the ray went past the depth the last step saw: a near thing's edge may lie between - four sub-steps
                const float sNow = sRz; if (!bh) { if (i == n && sNow == 0.0f && rzLow == 0.0f) { hi = 0.0f; hit = true; } else lo = rz; prevS = sNow; continue; }   // in front (or the sky at infinity: the hit)
                if (small && i == n && conv && rzLow > 0.0f && bh && prevS <= rzLow * 1.05f) { hi = rzLow; hit = true; break; }   // the march reached the fixed point's own surface: nothing nearer - its answer (no halvings)
                hi = rz; if (i > 0) for (int j = 0; j < 4; j++) { const float m = 0.5f * (lo + hi); float sm; if (behindAt(m, sm)) hi = m; else lo = m; }   // four halvings to the crossing
                float ds; behindAt(hi, ds); if (i == 0 || ds - hi <= span / n * 0.125f + 0.01f * ds) hit = true;   // the crossing ON a surface (within the halvings' precision + 1 %) = the hit
                else { if (!behind) { fbF = lo; fbB = hi; } behind = true; lo = rz; prevS = sNow; } }   // else the ray passed BEHIND a near thing (A cannot see what is there) - march on
            if (hit && conv && rzLow > 0.0f && hi == rzLow) uv = uf;
            else if (hit) { uv = hi > 0.0f ? at(hi) : inf; const float d = dAt(uv);   // onto the surface itself: one fixed-point step, kept only when it stays on the same surface
                if (d > 1e-7f) { const float t = (-(aPw / d) - o3.z) / wa.z; if (t > 0.0f) { const f2 u2 = prj(o3 + wa * t); if (dAt(u2) >= 0.98f * d) uv = u2; } } }
            else if (behind) { uv = at(fbF); const f2 ub = at(fbB); const float ex = uv.x - ub.x, ey = uv.y - ub.y, el = sqrtf(ex * ex * A.c.w * A.c.w + ey * ey * A.c.h * A.c.h); if (el > 1e-6f) { uv.x += ex / el; uv.y += ey / el; } }   // nothing behind it in A: the background beside the near thing, one colour texel off its edge (the full warp's stretch)
            else uv = conv ? uf : inf; } }
            }
        if (!(wa.z < -1e-6f && uv.x >= 0 && uv.x <= 1 && uv.y >= 0 && uv.y <= 1)) continue;
        const f3 c = A.c.sample(uv); float *p = &o.c[3 * ((size_t)y * o.w + x)]; p[0] = c.x; p[1] = c.y; p[2] = c.z; } }
// ---- 0.18.36 research (Schollmeyer et al. 2017 / FSR 3 inpainting / GFFE background collection): the pixels still stretched (src 2) or B unwarped
// (src 3) after the warp and the temporal source take a background-only pyramid instead: each level averages only the trusted texels (src 0 / 1 / 5)
// that are not nearer than their block's mean depth (the near side never spreads into a gap); a gap takes the finest level that covers it.
struct PyrStats { uint64_t filled = 0; };
static float f16r(float x) {   // float -> half (round to nearest even, as HLSL f32tof16) -> float
    uint32_t u; memcpy(&u, &x, 4); const uint32_t sg = (u >> 16) & 0x8000u; int e = (int)((u >> 23) & 0xFF) - 127 + 15; uint32_t m = u & 0x7FFFFFu; uint16_t h;
    if (((u >> 23) & 0xFF) == 0xFF) h = (uint16_t)(sg | 0x7C00u | (m ? 0x200u : 0u));
    else if (e >= 31) h = (uint16_t)(sg | 0x7C00u);
    else if (e <= 0) { if (e < -10) h = (uint16_t)sg; else { m |= 0x800000u; const int sh = 14 - e; uint32_t hm = m >> sh; const uint32_t rem = m & ((1u << sh) - 1u), half = 1u << (sh - 1); if (rem > half || (rem == half && (hm & 1u))) hm++; h = (uint16_t)(sg | hm); } }
    else { uint32_t hm = m >> 13; const uint32_t rem = m & 0x1FFFu; uint32_t he = (uint32_t)e; if (rem > 0x1000u || (rem == 0x1000u && (hm & 1u))) { hm++; if (hm == 0x400u) { hm = 0; he++; } } h = he >= 31 ? (uint16_t)(sg | 0x7C00u) : (uint16_t)(sg | (he << 10) | hm); }
    const uint32_t hs = (h & 0x8000u) << 16, he2 = (h >> 10) & 0x1Fu, hm2 = h & 0x3FFu; uint32_t r;
    if (he2 == 0) { if (hm2 == 0) r = hs; else { float f = (float)hm2 / 1024.0f / 16384.0f; memcpy(&r, &f, 4); r |= hs; } } else if (he2 == 31) r = hs | 0x7F800000u | (hm2 << 13); else r = hs | ((he2 - 15 + 127) << 23) | (hm2 << 13);
    float o; memcpy(&o, &r, 4); return o; }
static float bf16t(float x) { uint32_t u; memcpy(&u, &x, 4); u &= 0xFFFF0000u; float o; memcpy(&o, &u, 4); return o; }
// 0.18.36 xrafw.h afwpy, exactly: holes = src 2 / 3 after the warp and the temporal source; levels 1-7, each texel the mean of its trusted children that are
// not nearer than their mean depth, stored as half colour and the depth's top 16 bits; a hole takes the finest level that has a texel over it
static void pyrFill(Out &o, PyrStats &st, int = 7, bool = false) {
    struct L { int w, h; std::vector<float> c, d; std::vector<uint8_t> v; }; std::vector<L> P(8);
    P[0].w = o.w; P[0].h = o.h; P[0].c = o.c; P[0].d = o.d; P[0].v.resize((size_t)o.w * o.h); for (size_t i = 0; i < P[0].v.size(); i++) { const int s = o.src[i]; P[0].v[i] = !(s == 2 || s == 3); }
    for (int l = 1; l <= 7; l++) { L &a = P[l - 1], &b = P[l]; b.w = (o.w + (1 << l) - 1) >> l; b.h = (o.h + (1 << l) - 1) >> l; b.c.assign((size_t)b.w * b.h * 3, 0.0f); b.d.assign((size_t)b.w * b.h, 0.0f); b.v.assign((size_t)b.w * b.h, 0);
        for (int y = 0; y < b.h; y++) for (int x = 0; x < b.w; x++) { float dm = 0; int n = 0; size_t q[4]; int nq = 0;
            for (int j = 0; j < 4; j++) { const int ax = 2 * x + (j & 1), ay = 2 * y + (j >> 1); if (ax >= a.w || ay >= a.h) continue; const size_t i = (size_t)ay * a.w + ax; if (!a.v[i]) continue; q[nq++] = i; dm += a.d[i]; n++; }
            if (!n) continue; dm /= (float)n; float cs[3] = {0, 0, 0}, ds = 0; int m = 0;
            for (int j = 0; j < nq; j++) { const size_t i = q[j]; if (a.d[i] > dm * 1.001f + 1e-12f) continue; for (int c = 0; c < 3; c++) cs[c] += a.c[3 * i + c]; ds += a.d[i]; m++; }
            if (!m) continue; const size_t o2 = (size_t)y * b.w + x; for (int c = 0; c < 3; c++) b.c[3 * o2 + c] = f16r(cs[c] / (float)m); b.d[o2] = bf16t(ds / (float)m); b.v[o2] = 1; } }
    for (int y = 0; y < o.h; y++) for (int x = 0; x < o.w; x++) { const size_t i = (size_t)y * o.w + x; const int s = o.src[i]; if (!(s == 2 || s == 3)) continue;
        for (int l = 1; l <= 7; l++) { const L &b = P[l]; const int bx = std::min(x >> l, b.w - 1), by = std::min(y >> l, b.h - 1); const size_t j = (size_t)by * b.w + bx; if (!b.v[j]) continue;
            for (int c = 0; c < 3; c++) o.c[3 * i + c] = b.c[3 * j + c]; o.src[i] = 7; st.filled++; break; } } }
// ---- 0.18.37 research (shipped #9 / Zitnick 2004): the warped eye's silhouettes are hard-edged (nearest texel at an edge, a texel won whole) while the
// native image's are anti-aliased - a pixel on a depth discontinuity of the result (3 x 3 depth range over ratio) is blended toward its 3 x 3 mean
static void edgeAA(Out &o, float w, float ratio = 1.5f) {
    const std::vector<float> c0 = o.c; for (int y = 1; y < o.h - 1; y++) for (int x = 1; x < o.w - 1; x++) { const size_t i = (size_t)y * o.w + x; float lo = 1e30f, hi = 0.0f;
        for (int oy = -1; oy <= 1; oy++) for (int ox = -1; ox <= 1; ox++) { const float d = o.d[(size_t)(y + oy) * o.w + x + ox]; lo = std::min(lo, d); hi = std::max(hi, d); }
        if (!(hi > std::max(lo, 1e-7f) * ratio)) continue; float m[3] = {0, 0, 0};
        for (int oy = -1; oy <= 1; oy++) for (int ox = -1; ox <= 1; ox++) { const size_t j = (size_t)(y + oy) * o.w + x + ox; for (int c = 0; c < 3; c++) m[c] += c0[3 * j + c]; }
        for (int c = 0; c < 3; c++) o.c[3 * i + c] = c0[3 * i + c] + w * (m[c] / 9.0f - c0[3 * i + c]); } }
// ---- 0.18.38 research (afwscore AFW_CAS; AMD FidelityFX CAS): contrast-adaptive sharpening of the warped pixels only (A / B / the temporal source,
// mask bits: 1 = src 0, 2 = src 1, 4 = src 5), off depth discontinuities (3 x 3 range over 1.5 x); sharp 0..1 = CAS's lerp(-1/8, -1/5)
static void casSharpen(Out &o, float sharp, int mask = 3) {
    const std::vector<float> c0 = o.c; const float pk = -1.0f / (8.0f - 3.0f * sharp);
    for (int y = 1; y < o.h - 1; y++) for (int x = 1; x < o.w - 1; x++) { const size_t i = (size_t)y * o.w + x; const int s = o.src[i];
        if (!((s == 0 && (mask & 1)) || (s == 1 && (mask & 2)) || (s == 5 && (mask & 4)))) continue;
        float lo = 1e30f, hi = 0.0f; for (int oy = -1; oy <= 1; oy++) for (int ox = -1; ox <= 1; ox++) { const float d = o.d[(size_t)(y + oy) * o.w + x + ox]; lo = std::min(lo, d); hi = std::max(hi, d); }
        if (hi > std::max(lo, 1e-7f) * 1.5f) continue;
        const size_t n = i - o.w, so = i + o.w, e = i + 1, wv = i - 1;
        for (int c = 0; c < 3; c++) { const float cc = c0[3 * i + c], a = c0[3 * n + c], b = c0[3 * so + c], d = c0[3 * e + c], f = c0[3 * wv + c];
            const float mn = std::min(cc, std::min(std::min(a, b), std::min(d, f))), mx = std::max(cc, std::max(std::max(a, b), std::max(d, f)));
            const float amp = mx > 1e-6f ? sqrtf(sat(std::min(mn, 1.0f - mx) / mx)) : 0.0f; const float wgt = amp * pk;
            o.c[3 * i + c] = sat((cc + wgt * (a + b + d + f)) / (1.0f + 4.0f * wgt)); } } }
// ---- 0.18.38 research (afwscore AFW_SEAM): a pixel whose 4-neighbour came from another trusted source (0 / 1 / 5 / 7) on the same surface (depth
// within ratio) is blended toward the mean of those neighbours by w - the switch between the other eye's and this eye's own image is feathered
static void seamFeather(Out &o, float w, float ratio = 1.05f) {
    const std::vector<float> c0 = o.c; auto tr = [](int s) { return s == 0 || s == 1 || s == 5 || s == 7; };
    for (int y = 1; y < o.h - 1; y++) for (int x = 1; x < o.w - 1; x++) { const size_t i = (size_t)y * o.w + x; const int s = o.src[i]; if (!tr(s)) continue;
        const size_t nb[4] = {i - o.w, i + o.w, i - 1, i + 1}; float m[3] = {0, 0, 0}; int k = 0; const float di = o.d[i];
        for (int j = 0; j < 4; j++) { const size_t q = nb[j]; if (o.src[q] == s || !tr(o.src[q])) continue; const float dq = o.d[q];
            if (!(std::max(di, dq) <= std::max(std::min(di, dq), 1e-7f) * ratio)) continue; for (int c = 0; c < 3; c++) m[c] += c0[3 * q + c]; k++; }
        if (!k) continue; for (int c = 0; c < 3; c++) o.c[3 * i + c] = c0[3 * i + c] + w * 0.5f * (m[c] / k - c0[3 * i + c]); } }
// ---- W3 (docs/STEREO_MASTER_PLAN.md W3): the DIBR single-view fork's two hole rules, after the warp (and the temporal source) -
// (1) depth-edge stabilisation: a stretched texel (src 2) that carries the NEAR side of a discontinuity is a foreground smear across the hole - it is
//     not trusted (counted in stab); (2) spatial repair: every untrusted texel (a stretch, B unwarped (3), a stabilised one) searches up to 8 texels
//     along the disparity direction - away from the foreground's shift, where the revealed background lies - for a stable run of 3 trusted texels on
//     one surface (depths within 2 %) no nearer than the hole's own sample, and takes the run's farthest texel. CPU first, scored (afwscore AFW_W3).
struct DibrStats { uint64_t stab = 0, repair = 0; };
static void dibrRules(const K &k, Out &o, DibrStats &st, int reach = 8, bool flip = false) {
    const f3 wc = rotR(k, CA_, ray(k, CA_, {0.5f, 0.5f})); auto toD = [&](float m) { const f3 q = rotT(k, CD_, pos(k, CA_) + wc * m - pos(k, CD_)); return proj(k, CD_, q); };
    const float sh = (toD(1.0f).x - toD(1000.0f).x) * o.w; const int dir = (sh > 0.0f ? -1 : 1) * (flip ? -1 : 1);   // the foreground moves by sh pixels against the background: the revealed side is behind it
    if (fabsf(sh) < 0.25f) return;
    const std::vector<float> c0 = o.c; const std::vector<float> d0 = o.d; const std::vector<uint8_t> s0 = o.src;
    auto trusted = [&](size_t i) { return s0[i] == 0 || s0[i] == 1 || s0[i] == 5; };
    for (int y = 0; y < o.h; y++) for (int x = 0; x < o.w; x++) { const size_t i = (size_t)y * o.w + x; const int s = s0[i]; if (s != 2 && s != 3) continue;
        float dmin = 1e30f; for (int j = 1; j <= reach; j++) { const int xx = x + dir * j; if (xx < 0 || xx >= o.w) break; dmin = std::min(dmin, d0[(size_t)y * o.w + xx]); }
        const float dh = d0[i]; if (s == 2 && dh > 0.0f && dmin < 1e29f && dh > dmin * 1.5f) st.stab++;   // (1) the near side smeared across: untrusted (it is repaired below like the rest)
        for (int j = 1; j + 2 <= reach; j++) { const int x0 = x + dir * j, x2 = x + dir * (j + 2); if (x0 < 0 || x0 >= o.w || x2 < 0 || x2 >= o.w) break;
            const size_t a = (size_t)y * o.w + x0, b = (size_t)y * o.w + x0 + dir, c = (size_t)y * o.w + x2; if (!trusted(a) || !trusted(b) || !trusted(c)) continue;
            const float lo = std::min(d0[a], std::min(d0[b], d0[c])), hi = std::max(d0[a], std::max(d0[b], d0[c])); if (!(hi <= lo * 1.02f + 1e-9f)) continue;
            if (dh > 0.0f && s == 3 ? false : (dh > 0.0f && hi > dh * 1.02f)) continue;   // the run must not be nearer than the hole's own sample (a stretch); B unwarped has no depth of its own
            const size_t f = d0[a] <= d0[b] && d0[a] <= d0[c] ? a : d0[b] <= d0[c] ? b : c; for (int q = 0; q < 3; q++) o.c[3 * i + q] = c0[3 * f + q]; o.d[i] = d0[f]; o.src[i] = 6; st.repair++; break; } } }
// ---- W2 / D1 (docs/STEREO_MASTER_PLAN.md, AFW_SECOND_RUN_VERDICT.md D1): the temporal source - this eye's own previous native image B, its texels
// moved forward by their own motion vectors, then reprojected through B's depth into the destination (nearest wins). The vectors are the game's
// sign (this - previous, in UV, v down) spanning `span` ticks; forward by `ticks`: + v x ticks / span. A vector under ignorePx destination pixels is
// static (0). Merge per pixel after the spatial warp: the temporal sample wins where the spatial one is a hole / a stretch / B unwarped (src 2 / 3), or
// where it is nearer than nearM metres and not farther than the spatial depth (the hands); elsewhere the spatial result stays. CPU first (scored by
// tools/afwscore on captures that carry the vectors); the shader follows only if this improves the score.
struct Mv { int w = 0, h = 0; const float *p = nullptr;   // RG pairs
    f2 load(int x, int y) const { if (!p || x < 0 || y < 0 || x >= w || y >= h) return {0, 0}; const float *q = p + 2 * ((size_t)y * w + x); return {q[0], q[1]}; } };
struct TCfg { float ticks = 2.0f, span = 2.0f, nearM = 1.0f, ignorePx = 2.5f; bool sparse = true; bool dilMv = true, subTex = false, clampT = false; };   // 0.18.36 research (FSR 3 / XeSS-FG / TAA): dilMv = the vector of the nearest depth in 3 x 3, subTex = B sampled at the pixel's own position minus the winner's displacement (not the texel centre), clampT = the temporal colour clamped to the spatial result's 3 x 3   // sparse (0.18.32 attempt 2): only texels that move or are nearer than 1.5 x nearM are splatted - static far texels add nothing the spatial warp's own-image path lacks
struct TStats { uint64_t splat = 0, moved = 0, used = 0, usedHole = 0, usedNear = 0; };
static float g_tMovK = 1.0f, g_tMoveIgn = -1.0f; static int g_tSkipMoving = 0; static int g_tEdgeR = 3; static int g_tCrackR = 0; static int g_tMode = 0; static float g_tOwnNearM = 1.0f, g_tSplatNearM = 0.0f, g_tDTol = 1.05f;   // 0.18.39 research (afwscore AFW_TMODE): bit 0 = the temporal source replaces own-static pixels (src 1) outside holes only nearer than g_tOwnNearM (the hands), other eye's pixels to nearM; bit 1 = blended 50 % with the other eye's warp (src 0) outside holes; bit 2 = the depth tolerance g_tDTol only where the spatial result is beyond g_tOwnNearM (1.05 nearer: the hands)
static void tsplat(const K &k, const Src &B, const Mv &V, const TCfg &cfg, std::vector<u32> &M, std::vector<u32> &I, TStats &st, std::vector<f2> *Dsp = nullptr) {
    const int bw = (int)k.sz2(2), bh = (int)k.sz2(3), mw = (int)k.sz(2), mh = (int)k.sz(3); M.assign((size_t)mw * mh, 0u); I.assign((size_t)mw * mh, 0xFFFFFFFFu);   // 0.18.34: M holds the depth >> 3 (the shader's generation tag takes the top bits)   // bw x bh: B's depth region (the render's size, top-left of its image)
    const float f = cfg.span > 0.0f ? cfg.ticks / cfg.span : 0.0f;
    for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) {
        const float d = B.d.load(x, y); if (!(d > 1e-7f)) continue;   // the sky never comes from the temporal source
        if (g_tSkipMoving && (B.d.bits(x, y) & 16u) != 0u && !(g_handsOwnM > 0.0f && k.bPw() / d < g_handsOwnM)) continue;   // 0.18.41 (host afw_mv_skip_moving, with the slot's move bit): a texel marked moving never comes from the older image
        f2 uv = {(x + 0.5f) / bw, (y + 0.5f) / bh}; const f2 uv0 = uv; int sx = x, sy = y;
        if (cfg.dilMv) { float best = d; for (int oy = -1; oy <= 1; oy++) for (int ox = -1; ox <= 1; ox++) { const int qx = clampi(x + ox, 0, bw - 1), qy = clampi(y + oy, 0, bh - 1); const float dq = B.d.load(qx, qy); if (dq > best) { best = dq; sx = qx; sy = qy; } } }   // the nearest surface's vector (an edge texel moves with the hand)
        const int vx = V.w ? std::min(sx * V.w / bw, V.w - 1) : 0, vy = V.h ? std::min(sy * V.h / bh, V.h - 1) : 0; const f2 v = V.load(vx, vy);
        const bool mv = fabsf(v.x * k.sz(0)) + fabsf(v.y * k.sz(1)) >= (g_tMoveIgn >= 0.0f ? g_tMoveIgn : cfg.ignorePx); if (cfg.sparse && !mv && !(d > k.bPw() / (1.5f * (g_tSplatNearM > 0.0f ? g_tSplatNearM : cfg.nearM)))) continue;
        if (mv) { uv = {uv.x + v.x * f, uv.y + v.y * f}; st.moved++; }
        const f3 w = rotR(k, CB_, ray(k, CB_, uv)); const f3 q = rotT(k, CD_, pos(k, CB_) + w * (k.bPw() / d) - pos(k, CD_)); if (!(-q.z > 1e-4f)) continue;
        const f2 pr = proj(k, CD_, q); const int px = (int)floorf(pr.x * mw), py = (int)floorf(pr.y * mh); if (px < 0 || py < 0 || px >= mw || py >= mh) continue;
        const u32 dv = std::max(asU(k.dPw() / -q.z), 1u) >> 3; u32 &m = M[(size_t)py * mw + px]; if (dv > m) { m = dv; I[(size_t)py * mw + px] = (u32)(y * bw + x); if (Dsp) (*Dsp)[(size_t)py * mw + px] = {pr.x - uv0.x, pr.y - uv0.y}; } st.splat++; } }
// the whole warp with the temporal source: the spatial warp (A + B as today), then the merge
static void warpT(const float *kk, const Src &A, const Src &B, const Mv &V, const TCfg &cfg, Out &o, TStats &st) {
    if (g_ownStatic) { g_ownMv.w = V.w; g_ownMv.h = V.h; g_ownMv.p = V.p; g_ownIgn = cfg.ignorePx; } g_inT = true; warp(kk, A, &B, o); g_inT = false; g_ownMv = OwnMv{}; K k{kk}; std::vector<u32> M, I; std::vector<f2> Dsp((size_t)k.sz(2) * (size_t)k.sz(3), f2{0, 0}); tsplat(k, B, V, cfg, M, I, st, &Dsp); const std::vector<float> sc = o.c; const std::vector<uint8_t> ss = o.src;
    const int mw = (int)k.sz(2), mh = (int)k.sz(3); const float nearD = cfg.nearM > 0.0f ? k.dPw() / cfg.nearM : 1e30f;
    std::vector<uint8_t> nearEdge; if (g_tMode & 16) { nearEdge.assign((size_t)o.w * o.h, 0); const int R = g_tEdgeR; std::vector<uint8_t> e1((size_t)o.w * o.h, 0);
        for (int y = 1; y < o.h - 1; y++) for (int x = 1; x < o.w - 1; x++) { float lo = 1e30f, hi = 0.0f; for (int oy = -1; oy <= 1; oy++) for (int ox = -1; ox <= 1; ox++) { const float d = o.d[(size_t)(y + oy) * o.w + x + ox]; lo = std::min(lo, d); hi = std::max(hi, d); } if (hi > std::max(lo, 1e-7f) * 1.5f) e1[(size_t)y * o.w + x] = 1; }
        std::vector<uint8_t> e2((size_t)o.w * o.h, 0); for (int y = 0; y < o.h; y++) { int last = -100000; for (int x = 0; x < o.w; x++) { if (e1[(size_t)y * o.w + x]) last = x; if (x - last <= R) e2[(size_t)y * o.w + x] = 1; } last = 100000; for (int x = o.w - 1; x >= 0; x--) { if (e1[(size_t)y * o.w + x]) last = x; if (last - x <= R) e2[(size_t)y * o.w + x] = 1; } }
        for (int x = 0; x < o.w; x++) { int last = -100000; for (int y = 0; y < o.h; y++) { if (e2[(size_t)y * o.w + x]) last = y; if (y - last <= R) nearEdge[(size_t)y * o.w + x] = 1; } last = 100000; for (int y = o.h - 1; y >= 0; y--) { if (e2[(size_t)y * o.w + x]) last = y; if (last - y <= R) nearEdge[(size_t)y * o.w + x] = 1; } } }   // 0.18.41 research: within R px of a depth discontinuity of the spatial result (a square window)
    for (int y = 0; y < o.h; y++) for (int x = 0; x < o.w; x++) {
        const int mx = std::min(x * mw / o.w, mw - 1), my = std::min(y * mh / o.h, mh - 1); u32 t = M[(size_t)my * mw + mx]; u32 ti = I[(size_t)my * mw + mx];
        size_t mc = (size_t)my * mw + mx; if (t == 0u) { for (int j = 0; j < 8 && t == 0u; j++) { const i2 a = adir(j); const int qx = mx + a.x, qy = my + a.y; if (qx >= 0 && qy >= 0 && qx < mw && qy < mh && M[(size_t)qy * mw + qx]) { t = M[(size_t)qy * mw + qx]; ti = I[(size_t)qy * mw + qx]; mc = (size_t)qy * mw + qx; } } }   // one-texel cracks
        if (t == 0u && g_tCrackR > 1 && (o.src[(size_t)y * o.w + x] == 0 || o.src[(size_t)y * o.w + x] == 4)) { u32 bt = 0u, bti = 0u; size_t bmc = mc; for (int qy = std::max(my - g_tCrackR, 0); qy <= std::min(my + g_tCrackR, mh - 1); qy++) for (int qx = std::max(mx - g_tCrackR, 0); qx <= std::min(mx + g_tCrackR, mw - 1); qx++) { const u32 tq = M[(size_t)qy * mw + qx]; if (tq == 0u || I[(size_t)qy * mw + qx] == 0xFFFFFFFFu) continue; if (bt == 0u || asF(tq << 3) < asF(bt << 3)) { bt = tq; bti = I[(size_t)qy * mw + qx]; bmc = (size_t)qy * mw + qx; } } if (bt != 0u && asF(bt << 3) * 1.05f < o.d[(size_t)y * o.w + x]) { t = bt; ti = bti; mc = bmc; } }   // 0.18.40 research (AFW_TCRACK): a pixel the other eye's warp fills where the temporal map is empty - the farthest temporal texel within r, when it is farther than what the other eye put there (a disocclusion of this eye's own last image: the background)
        if (t == 0u || ti == 0xFFFFFFFFu) continue; const size_t i = (size_t)y * o.w + x; const float dt = asF(t << 3), ds = o.d[i]; const int s = o.src[i];
        bool hole = s == 2 || s == 3; const bool nearT = dt > nearD && !(ds > dt * (((g_tMode & 4) && ds > k.dPw() / g_tOwnNearM) ? 1.05f : g_tDTol));
        if (!(hole || nearT)) continue;
        if (g_fringeB & 12) { const int bw1 = (int)k.sz2(2), bh1 = (int)k.sz2(3); const int bx1 = (int)(ti % (u32)bw1), by1 = (int)(ti / (u32)bw1); const float dc = B.d.load(bx1, by1); bool fr = false;
            if ((g_fringeB & 8) || hole) for (int r = 1; r <= g_fringeBR && !fr; r++) for (int j = 0; j < 8 && !fr; j++) { const i2 a = adir(j); const float dn = B.d.load(clampi(bx1 + a.x * r, 0, bw1 - 1), clampi(by1 + a.y * r, 0, bh1 - 1)); if (dn > std::max(dc, 1e-7f) * g_fringeBRatio && !(g_fringeBNearM > 0.0f && !(dn > k.bPw() / g_fringeBNearM))) fr = true; }
            if (fr && (g_fringeB & 8)) continue; if (fr && hole) { hole = false; if (!nearT) continue; } }   // 0.18.42 (handoff step 1 / 2): a fringe texel of the older image never fills a hole (GPU: which bit 256) if ((g_tMode & 32) && !hole && !(dt > k.dPw() / g_tOwnNearM) && s == 0 && !o.aedge[i]) continue;   /* 0.18.41 research: beyond the hands an other-eye pixel is replaced only when its texel is on the other eye's own silhouette (its fringe) - swaying leaves keep this moment's picture */ if ((g_tMode & 16) && !hole && !(dt > k.dPw() / g_tOwnNearM) && !nearEdge[i]) continue;   // 0.18.41 research: beyond the hands the temporal source replaces the other eye's newest image only beside its silhouettes (its fringe / disocclusion band) - elsewhere the other eye shows this moment (walking, swaying leaves)
        if ((g_tMode & 8) && !hole && (s == 0 || s == 4) && !(dt > k.dPw() / g_tOwnNearM)) { const int bw0 = (int)k.sz2(2), bh0 = (int)k.sz2(3); const int bx0 = (int)(ti % (u32)bw0), by0 = (int)(ti / (u32)bw0); const f2 v0 = V.load(V.w ? std::min(bx0 * V.w / bw0, V.w - 1) : 0, V.h ? std::min(by0 * V.h / bh0, V.h - 1) : 0); if (fabsf(v0.x * k.sz(0)) + fabsf(v0.y * k.sz(1)) >= cfg.ignorePx * g_tMovK) continue; }   // 0.18.41 research: a MOVING texel of this eye's last image (swaying leaves) does not replace the other eye's newest image beyond the hands - the other eye shows it at this moment, the vector only guesses (double leaves)
        if ((g_tMode & 1) && !hole && s == 1 && !(dt > k.dPw() / g_tOwnNearM)) continue;   // 0.18.39 research: this eye's own static image kept where it is
        const int bw = (int)k.sz2(2), bh = (int)k.sz2(3); const int bx = (int)(ti % (u32)bw), by = (int)(ti / (u32)bw); f3 c = B.c.sample({(bx + 0.5f) / bw, (by + 0.5f) / bh});
        if (cfg.subTex) { const f2 ud = {(x + 0.5f) / o.w, (y + 0.5f) / o.h}; const f2 us = {ud.x - Dsp[mc].x, ud.y - Dsp[mc].y}; if (fabsf(us.x - (bx + 0.5f) / bw) * bw <= 1.5f && fabsf(us.y - (by + 0.5f) / bh) * bh <= 1.5f) c = B.c.sample(us); }   // this pixel's own spot in B (bilinear), kept within the winner's texel neighbourhood
        if (cfg.clampT) { f3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f}; int nv = 0; for (int oy = -1; oy <= 1; oy++) for (int ox = -1; ox <= 1; ox++) { const int qx = x + ox, qy = y + oy; if (qx < 0 || qy < 0 || qx >= o.w || qy >= o.h) continue; const size_t q = (size_t)qy * o.w + qx; if (ss[q] == 2 || ss[q] == 3) continue; const float *pq = &sc[3 * q]; lo = {std::min(lo.x, pq[0]), std::min(lo.y, pq[1]), std::min(lo.z, pq[2])}; hi = {std::max(hi.x, pq[0]), std::max(hi.y, pq[1]), std::max(hi.z, pq[2])}; nv++; }
            if (nv >= 3 && !hole) c = {std::min(std::max(c.x, lo.x), hi.x), std::min(std::max(c.y, lo.y), hi.y), std::min(std::max(c.z, lo.z), hi.z)}; }   // TAA-style: the temporal colour within what the other eye shows here
        if ((g_tMode & 2) && !hole && s == 0) { const float *q0 = &sc[3 * i]; c = {0.5f * (c.x + q0[0]), 0.5f * (c.y + q0[1]), 0.5f * (c.z + q0[2])}; }   // 0.18.39 research: the two estimates averaged
        float *p = &o.c[3 * i]; p[0] = c.x; p[1] = c.y; p[2] = c.z; o.d[i] = dt; o.src[i] = 5; st.used++; if (hole) st.usedHole++; else st.usedNear++; } }
// ---- 0.18.48 N-AFW-2 (night plan section 0: "one clean gather resolve beside the old one", afw_resolve 2): per destination pixel, in this order and nothing
// else - (1) this eye's OWN previous image moved by its motion vectors, found backward (start at the pixel, step by the error of the forward map, the
// ASW / AppSW iteration; two starts, the nearer converged surface wins); (2) where (1) has nothing, the other eye's image A by depth: a march along the
// destination ray in A (even steps of <= 2 depth texels in 1 / depth, then halvings) to the first crossing ON A's surface (a crossing behind a near thing is
// no hit - A cannot see there); colour by depth-aware bilinear (never blended across a depth step); (3) a hole: the nearest gathered pixel along the row
// on the farther side (the revealed background), within R; else A at infinity; (4) hero texels (native hands) never come from A or the old image. No splat,
// no speck / fringe / pyramid rules, no edge AA.
struct GCfg { float ticks = 1.0f, span = 1.0f; int iters = 4; float tolB = 0.02f, tolA = 0.02f; int holeR = 32, maxSteps = 128; bool heroA = false, heroB = false, useB = true, useA = true, checkA = true; float nearM = 0.1f; float stillPx = 0.0f; bool plainBil = false; float tolAB = 0.03f; bool rowFill = false; float keepPx = 0.0f; int mapR = 0; float handM = 0.0f; };   // handM > 0 (xrafw.h ps2 with the hero layer present, R2_HANDM 1.2): A and the old image give nothing nearer than handM, and a pixel whose splat map holds the layer or anything nearer than handM (+-2 px, every 2nd) is resolve 1's answer   // mapR > 0: the march starts just before the nearest destination depth of resolve 1's splat map within mapR px of the pixel (every 4th, the shader's cheap start) instead of the 8 x 8 cell walk   // keepPx > 0: "A sees through the old texel" is not stale when the texel moved less than keepPx on screen (A's depth resolution at thin / edge structure, not motion)   // stillPx > 0: (1) only where the old texel moved less than this on screen; a moving one only after (2) failed
struct GStats { uint64_t px = 0, fromB = 0, fromA = 0, row = 0, inf = 0, sky = 0, steps = 0, stale = 0, r1 = 0; };
static bool g_gPlain = false; static int g_gDbg = 0;
static inline f3 bilinDA(const Col &c, const Dep &d, int dw, int dh, f2 uv, float dRef, float tol, bool &ok) {   // depth-aware bilinear: only the colour texels whose depth is the reference's (within tol)
    if (g_gPlain) { ok = true; return c.sample(uv); }
    const float fx = uv.x * c.w - 0.5f, fy = uv.y * c.h - 0.5f; const int x0 = (int)floorf(fx), y0 = (int)floorf(fy); const float ax = fx - x0, ay = fy - y0;
    f3 acc{0, 0, 0}; float ws = 0.0f; const float wt[4] = {(1 - ax) * (1 - ay), ax * (1 - ay), (1 - ax) * ay, ax * ay};
    for (int j = 0; j < 4; j++) { const int cx = clampi(x0 + (j & 1), 0, c.w - 1), cy = clampi(y0 + (j >> 1), 0, c.h - 1);
        const float dd = d.load(std::min(cx * dw / std::max(c.w, 1), dw - 1), std::min(cy * dh / std::max(c.h, 1), dh - 1));
        const bool same = dRef > 1e-7f ? (dd > 1e-7f && fabsf(dd - dRef) <= tol * std::max(dd, dRef)) : !(dd > 1e-7f);
        if (same && wt[j] > 0.0f) { acc = acc + c.load(cx, cy) * wt[j]; ws += wt[j]; } }
    ok = ws > 1e-6f; if (!ok) return c.load(clampi((int)(uv.x * c.w), 0, c.w - 1), clampi((int)(uv.y * c.h), 0, c.h - 1)); return acc * (1.0f / ws); }
static void warpG(const float *kk, const Src &A, const Src *Bp, const Mv &V, const GCfg &cfg, Out &o, GStats &st) {
    K k{kk}; g_gPlain = cfg.plainBil; o.w = (int)k.sz(0); o.h = (int)k.sz(1); const size_t n = (size_t)o.w * o.h; o.c.assign(n * 3, 0.0f); o.d.assign(n, 0.0f); o.src.assign(n, 255); o.aedge.assign(n, 0);
    const int zw = (int)k.sz2(0), zh = (int)k.sz2(1), bw = (int)k.sz2(2), bh = (int)k.sz2(3); const float aPw = k.aPw(), bPw = k.bPw(), dPw = k.dPw(); const float f = cfg.span > 0.0f ? cfg.ticks / cfg.span : 0.0f;
    const bool useB = cfg.useB && Bp != nullptr && bw > 0 && bh > 0; const Src B = useB ? *Bp : Src{};
    auto dB = [&](f2 u) { return B.d.load(clampi((int)(u.x * bw), 0, bw - 1), clampi((int)(u.y * bh), 0, bh - 1)); };
    auto vB = [&](f2 u) { if (!V.w) return f2{0, 0}; return V.load(clampi((int)(u.x * V.w), 0, V.w - 1), clampi((int)(u.y * V.h), 0, V.h - 1)); };
    // (1) the forward map of B's texel at u: moved by its vector, onto the destination (pixel coords p, the destination depth dd); false = behind the camera
    auto fwdB = [&](f2 u, f2 &p, float &dd, float &db) { db = dB(u); const bool sky = !(db > 1e-7f); const f2 v = sky ? f2{0, 0} : vB(u); const f2 um = {u.x + v.x * f, u.y + v.y * f};
        const f3 w = rotR(k, CB_, ray(k, CB_, um)); const f3 q = sky ? rotT(k, CD_, w) : rotT(k, CD_, pos(k, CB_) + w * (bPw / db) - pos(k, CD_)); if (!(-q.z > 1e-5f)) return false;
        const f2 pr = proj(k, CD_, q); p = {pr.x * o.w, pr.y * o.h}; dd = sky ? 0.0f : dPw / -q.z; return true; };
    auto gatherB = [&](f2 ud, f2 u0, f2 &ub, float &ddOut) {
        f2 u = u0; float dPrev = -1.0f; const f2 pd = {ud.x * o.w, ud.y * o.h};
        for (int i = 0; i < cfg.iters; i++) { f2 p; float dd, db; if (!fwdB(u, p, dd, db)) return false; if (cfg.heroB && db > 1e-7f && (B.d.bits(clampi((int)(u.x * bw), 0, bw - 1), clampi((int)(u.y * bh), 0, bh - 1)) & 32u)) return false; if (cfg.handM > 0.0f && db > 1e-7f && bPw / db < cfg.handM) return false;
            const float ex = pd.x - p.x, ey = pd.y - p.y;
            if (fabsf(ex) < 0.75f && fabsf(ey) < 0.75f) { if (dPrev >= 0.0f && !((dPrev <= 1e-7f && db <= 1e-7f) || fabsf(dPrev - db) <= cfg.tolB * std::max(dPrev, db))) return false; ub = u; ddOut = dd; return true; }
            dPrev = db; u = {u.x + ex / o.w, u.y + ey / o.h}; if (u.x < 0.0f || u.y < 0.0f || u.x >= 1.0f || u.y >= 1.0f) return false; }
        return false; };
    auto gatherBStatic = [&](f2 ud, f2 &ubO, float &ddO) {   // this eye's old image at this ray by its own depth only (the fixed point without vectors), 3 steps
        f2 u = ud; const f2 pd = {ud.x * o.w, ud.y * o.h};
        for (int it = 0; it < 3; it++) { const float db = dB(u); const bool sky = !(db > 1e-7f); const f3 w = rotR(k, CB_, ray(k, CB_, u)); const f3 q = sky ? rotT(k, CD_, w) : rotT(k, CD_, pos(k, CB_) + w * (bPw / db) - pos(k, CD_)); if (!(-q.z > 1e-5f)) return false;
            const f2 pr = proj(k, CD_, q); const float ex = pd.x - pr.x * o.w, ey = pd.y - pr.y * o.h; if (fabsf(ex) < 0.75f && fabsf(ey) < 0.75f) { ubO = u; ddO = sky ? 0.0f : dPw / -q.z; return true; }
            u = {u.x + ex / o.w, u.y + ey / o.h}; if (u.x < 0.0f || u.y < 0.0f || u.x >= 1.0f || u.y >= 1.0f) return false; }
        return false; };
    // (2) the march in A along the destination ray
    const f3 o3 = rotT(k, CA_, pos(k, CD_) - pos(k, CA_));
    auto prjA = [&](f3 q) { q.z = std::min(q.z, -1e-6f); return proj(k, CA_, q); };
    auto dA = [&](f2 u) { return A.d.load(clampi((int)(u.x * zw), 0, zw - 1), clampi((int)(u.y * zh), 0, zh - 1)); };
    auto heroAt = [&](f2 u) { return cfg.heroA && (A.d.bits(clampi((int)(u.x * zw), 0, zw - 1), clampi((int)(u.y * zh), 0, zh - 1)) & 32u) != 0u; };
    const int cw8 = (zw + 7) / 8, ch8 = (zh + 7) / 8; std::vector<float> CM8((size_t)cw8 * ch8, 0.0f);   // A's nearest depth per 8 x 8 cell, dilated by one cell (a line between cell centres)
    { std::vector<float> c0((size_t)cw8 * ch8, 0.0f); for (int y = 0; y < zh; y++) for (int x = 0; x < zw; x++) { if (cfg.heroA && (A.d.bits(x, y) & 32u)) continue; float &m = c0[(size_t)(y / 8) * cw8 + x / 8]; m = std::max(m, A.d.load(x, y)); }
      for (int y = 0; y < ch8; y++) for (int x = 0; x < cw8; x++) { float m = 0.0f; for (int oy = -1; oy <= 1; oy++) for (int ox = -1; ox <= 1; ox++) m = std::max(m, c0[(size_t)clampi(y + oy, 0, ch8 - 1) * cw8 + clampi(x + ox, 0, cw8 - 1)]); CM8[(size_t)y * cw8 + x] = m; } }
    std::vector<u32> Ms; const int mw = (int)k.sz(2), mh = (int)k.sz(3); if (cfg.mapR > 0 || cfg.handM > 0.0f) { std::vector<u32> Es; emask(k, A.d, Es); splat(k, A.d, Es, Ms); }   // the shader's start hint (resolve 1's own splat map)
    auto mapHint = [&](f2 ud) { float m = 0.0f; const int cx = clampi((int)(ud.x * mw), 0, mw - 1), cy = clampi((int)(ud.y * mh), 0, mh - 1);
        for (int oy = -cfg.mapR; oy <= cfg.mapR; oy += 4) for (int ox = -cfg.mapR; ox <= cfg.mapR; ox += 4) { const u32 v = Ms[(size_t)clampi(cy + oy, 0, mh - 1) * mw + clampi(cx + ox, 0, mw - 1)]; if (v > 1u) m = std::max(m, asF(v & ~3u)); }
        return m; };
    f2 uaBg{0, 0}; bool bgOk = false;   // (3) the gather's own hole answer: where the ray passed behind a near thing in A, the background beside it
    auto gatherA = [&](f2 ud, f2 &ua, float &rzHit) {   // rzHit: 1 / (A-view depth) of the hit, 0 = the sky
        bgOk = false;   // audit 0413 finding 6a: first - a ray not in front of A must not keep the previous pixel's background
        const f3 wa = rotT(k, CA_, rotR(k, CD_, ray(k, CD_, ud))); if (!(wa.z < -1e-6f)) return false; const f2 inf = prjA(wa);
        auto at = [&](float rz) { if (!(rz > 0.0f)) return inf; const float z = 1.0f / rz; const float t = std::max((-z - o3.z) / wa.z, 0.0f); return prjA(o3 + wa * t); };
        auto inA = [&](f2 u) { return u.x >= 0.0f && u.y >= 0.0f && u.x < 1.0f && u.y < 1.0f; };   // outside A's view: no information (never a hit, never the sky)
        auto behindAt = [&](float rz, float &sRz) { const f2 u = at(rz); if (!inA(u)) { sRz = -1.0f; return false; } const float d = dA(u); if (heroAt(u) || (cfg.handM > 0.0f && d > 1e-7f && aPw / d < cfg.handM)) { sRz = 0.0f; return false; } sRz = d > 1e-7f ? d / aPw : 0.0f; return d > 1e-7f ? rz <= sRz : (rz <= 0.0f); };
        float rzn = 1.0f / cfg.nearM; f2 un = at(rzn);
        if (cfg.mapR > 0) { const float dh = mapHint(ud); if (dh > 1e-7f) { const f3 P = pos(k, CD_) + rotR(k, CD_, ray(k, CD_, ud)) * (dPw / dh); const f3 qa = rotT(k, CA_, P - pos(k, CA_)); if (-qa.z > 1e-4f) { const float r2 = 1.0f / -qa.z * 1.02f + 0.01f; if (r2 < rzn) { rzn = r2; un = at(rzn); } } } }
        else {   // the nearest thing on the ray's whole path in A (a max-depth map of 8 x 8 texel cells walked along the epipolar segment): the march starts just before it
            const float sx = (un.x - inf.x) * zw, sy = (un.y - inf.y) * zh; const int nc = std::max(1, std::min(2048, (int)ceilf(sqrtf(sx * sx + sy * sy) / 4.0f))); float m = 0.0f;
            for (int j = 0; j <= nc; j++) { const float t = (float)j / nc; const int cx = clampi((int)((inf.x * zw + sx * t) / 8.0f), 0, cw8 - 1), cy = clampi((int)((inf.y * zh + sy * t) / 8.0f), 0, ch8 - 1); m = std::max(m, CM8[(size_t)cy * cw8 + cx]); }
            const float r2 = m / aPw * 1.02f + 0.01f; if (r2 < rzn) { rzn = r2; un = at(rzn); } }
        const float L = sqrtf((un.x - inf.x) * (un.x - inf.x) * zw * zw + (un.y - inf.y) * (un.y - inf.y) * zh * zh);
        const int ns = std::min(cfg.maxSteps, std::max(1, (int)ceilf(L / 2.0f))); float lo = rzn, prev = rzn; st.steps += (uint64_t)ns; bool behindSeen = false; float fbF = rzn, fbB = rzn; bgOk = false;
        for (int i = 0; i <= ns; i++) { const float rz = rzn * (1.0f - (float)i / ns); float sRz; const bool bh = behindAt(rz, sRz);
            if (!bh) { lo = rz; prev = rz; continue; }
            float hi = rz; if (i > 0) for (int j = 0; j < 4; j++) { const float m = 0.5f * (lo + hi); float sm; if (behindAt(m, sm)) hi = m; else lo = m; }
            float sh; behindAt(hi, sh); const float zr = hi > 0.0f ? hi : 0.0f;
            if (sh == 0.0f && zr <= 0.0f && inA(inf)) { ua = inf; rzHit = 0.0f; return true; }   // the sky
            if (sh > 0.0f && fabsf(sh - zr) <= cfg.tolA * sh + (rzn / ns) * 0.125f) { ua = at(hi); rzHit = sh; return true; }   // ON the surface
            if (!behindSeen) { behindSeen = true; fbF = lo; fbB = hi; } lo = rz; prev = rz; (void)prev; }   // behind a near thing: A cannot see there - march on
        if (behindSeen) { f2 u = at(fbF); const f2 ub2 = at(fbB); const float ex = u.x - ub2.x, ey = u.y - ub2.y, el = sqrtf(ex * ex * A.c.w * A.c.w + ey * ey * A.c.h * A.c.h); if (el > 1e-6f) { u.x += ex / el; u.y += ey / el; } if (inA(u)) { uaBg = u; bgOk = true; } }   // the background beside the near thing in A, one colour texel off its edge
        return false; };
    std::vector<uint8_t> got(n, 0);
    Out r1; if (cfg.handM > 0.0f) warp(kk, A, Bp, r1);   // the pixels near the hands: resolve 1's answer (ps2 calls ps())
    for (int y = 0; y < o.h; y++) for (int x = 0; x < o.w; x++) { const size_t i = (size_t)y * o.w + x; const f2 ud = {(x + 0.5f) / o.w, (y + 0.5f) / o.h}; st.px++;
        if (cfg.handM > 0.0f) { const int cx = clampi((int)(ud.x * mw), 0, mw - 1), cy = clampi((int)(ud.y * mh), 0, mh - 1); bool nearH = false;
            for (int oy = -2; oy <= 2; oy += 2) for (int ox = -2; ox <= 2; ox += 2) { const u32 v = Ms[(size_t)clampi(cy + oy, 0, mh - 1) * mw + clampi(cx + ox, 0, mw - 1)]; if (v > 3u && ((v & 2u) != 0u || dPw / asF(v & ~3u) < cfg.handM)) nearH = true; }
            if (nearH) { for (int q = 0; q < 3; q++) o.c[3 * i + q] = r1.c[3 * i + q]; o.d[i] = r1.d[i]; o.src[i] = 10; got[i] = 1; st.r1++; continue; } }
        // (2a) this moment's geometry on the ray from the other eye (the march in A)
        f2 ua{0, 0}; float rz = 0.0f; const bool aHit = cfg.useA && gatherA(ud, ua, rz); float ddA = 0.0f; f3 PA{0, 0, 0};
        const f3 wdD = rotR(k, CD_, ray(k, CD_, ud));
        if (aHit && rz > 0.0f) { const f3 wa = rotT(k, CA_, wdD); const float z = 1.0f / rz; const float t = std::max((-z - o3.z) / wa.z, 0.0f); ddA = t > 0.0f ? dPw / t : 0.0f; PA = pos(k, CD_) + wdD * t; }
        if (useB) {   // (1) this eye's own last image moved by its vectors: starts at the pixel, at the pixel minus the nearest texel's vector, and at A's hit seen from B;
                      // with an A hit the old texel must be at A's depth (this moment's geometry) - else the nearest converged one
            f2 st3[3]; int ns3 = 0; st3[ns3++] = ud; { float best = -1; f2 vb{0, 0}; for (int oy = -1; oy <= 1; oy++) for (int ox = -1; ox <= 1; ox++) { const f2 q = {ud.x + ox / (float)bw, ud.y + oy / (float)bh}; const float dq = dB(q); if (dq > best) { best = dq; vb = vB(q); } } if (vb.x != 0.0f || vb.y != 0.0f) st3[ns3++] = {ud.x - vb.x * f, ud.y - vb.y * f}; }
            if (aHit) { const f3 qb = rz > 0.0f ? rotT(k, CB_, PA - pos(k, CB_)) : rotT(k, CB_, wdD); if (-qb.z > 1e-4f) { const f2 u3 = proj(k, CB_, qb); if (u3.x >= 0.0f && u3.y >= 0.0f && u3.x < 1.0f && u3.y < 1.0f) st3[ns3++] = u3; } }
            bool g = false; f2 ub{0, 0}; float dd = 0.0f;
            for (int c3 = 0; c3 < ns3; c3++) { f2 u2; float d2; if (!gatherB(ud, st3[c3], u2, d2)) continue;
                if (aHit && g_gDbg && (x % 400 == 200) && (y % 400 == 200)) printf("DBG px %d %d start %d: B dd %.6g (z %.3f m) A ddA %.6g (z %.3f m) rz %.4f\n", x, y, c3, d2, d2 > 0 ? dPw / d2 : -1.0, ddA, ddA > 0 ? dPw / ddA : -1.0, rz);
                if (aHit) {   // this moment's geometry: A's first surface on the ray NEARER than the old texel = something is in front now (stale); FARTHER = A sees through the old
                              // texel's spot (it moved away: stale) unless A cannot see that spot at all (something nearer than it in A's view - kept)
                    bool keep = true;
                    if (ddA > d2 * (1.0f + cfg.tolAB)) keep = false;
                    else if (d2 > ddA * (1.0f + cfg.tolAB)) { keep = false; if (cfg.keepPx > 0.0f) { const f2 vv = vB(u2); if (fabsf(vv.x * f * o.w) + fabsf(vv.y * f * o.h) < cfg.keepPx) keep = true; }
                        if (!keep && d2 > 1e-7f) { const f3 P2 = pos(k, CD_) + wdD * (dPw / d2); const f3 qa = rotT(k, CA_, P2 - pos(k, CA_)); if (-qa.z > 1e-4f) { const f2 uA = proj(k, CA_, qa);
                        if (uA.x >= 0.0f && uA.y >= 0.0f && uA.x < 1.0f && uA.y < 1.0f) { const float dAs = dA(uA); if (dAs > 1e-7f && aPw / dAs < -qa.z * (1.0f - cfg.tolAB)) keep = true; } else keep = true; } } }
                    if (!keep) { st.stale++; continue; } }
                if (!g || d2 > dd) { g = true; ub = u2; dd = d2; } }
            if (g) { bool ok; const float db = dB(ub); const f3 c = bilinDA(B.c, B.d, bw, bh, ub, db, cfg.tolB, ok); float *p = &o.c[3 * i]; p[0] = c.x; p[1] = c.y; p[2] = c.z; o.d[i] = dd; o.src[i] = 6; got[i] = 1; st.fromB++; continue; } }
        if (aHit) { bool ok; const float dref = rz > 0.0f ? rz * aPw : 0.0f; const f3 c = bilinDA(A.c, A.d, zw, zh, ua, dref, cfg.tolA, ok); float *p = &o.c[3 * i]; p[0] = c.x; p[1] = c.y; p[2] = c.z; o.d[i] = ddA; if (!(rz > 0.0f)) st.sky++; o.src[i] = 7; got[i] = 1; st.fromA++; continue; }
        if (!cfg.rowFill) {   // (3) a hole, answered at this pixel: the background beside the near thing in A; else this eye's old image where it shows this ray (no vector, its own depth); else A at infinity
            float *p = &o.c[3 * i];
            auto nearA = [&](f2 u) { const float da = dA(u); return cfg.handM > 0.0f && (heroAt(u) || (da > 1e-7f && aPw / da < cfg.handM)); };   // audit 0619 2b: a hole never takes A's own hand (A's hand unwarped = a second pair)
            if (cfg.handM > 0.0f && ((bgOk && nearA(uaBg)) || (!bgOk && nearA(prjA(rotT(k, CA_, wdD)))))) { for (int q = 0; q < 3; q++) o.c[3 * i + q] = r1.c[3 * i + q]; o.d[i] = r1.d[i]; o.src[i] = 10; got[i] = 1; st.r1++; continue; }
            if (bgOk) { const f3 c = A.c.sample(uaBg); p[0] = c.x; p[1] = c.y; p[2] = c.z; const float dbg = dA(uaBg); float dOut = 0.0f;   // audit 0413 finding 6b: that texel's depth seen from the destination (was 0 = a hole at infinity)
                if (dbg > 1e-7f) { const f3 P = pos(k, CA_) + rotR(k, CA_, ray(k, CA_, uaBg)) * (aPw / dbg); const f3 q = rotT(k, CD_, P - pos(k, CD_)); if (-q.z > 1e-5f) dOut = dPw / -q.z; }
                o.d[i] = dOut; o.src[i] = 8; got[i] = 1; st.row++; continue; }
            if (useB) { f2 ub; float dd; if (gatherBStatic(ud, ub, dd) && !(cfg.handM > 0.0f && dd > 1e-7f && dPw / dd < cfg.handM)) { const f3 c = B.c.sample(ub); p[0] = c.x; p[1] = c.y; p[2] = c.z; o.d[i] = dd; o.src[i] = 8; got[i] = 1; st.row++; continue; } }
            const f3 wa = rotT(k, CA_, wdD); const f2 u = prjA(wa); const f3 c = A.c.sample(u); p[0] = c.x; p[1] = c.y; p[2] = c.z; o.d[i] = 0.0f; o.src[i] = 9; got[i] = 1; st.inf++; } }
    // (3, research AFW_G_ROWFILL) holes: the nearest gathered pixel along the row on the FARTHER side (the revealed background), within R; else A at infinity
    if (!cfg.rowFill) return;
    std::vector<float> c0 = o.c; std::vector<float> d0 = o.d;
    for (int y = 0; y < o.h; y++) for (int x = 0; x < o.w; x++) { const size_t i = (size_t)y * o.w + x; if (got[i]) continue;
        int L = -1, R = -1; for (int r = 1; r <= cfg.holeR; r++) { if (L < 0 && x - r >= 0 && got[i - r]) L = x - r; if (R < 0 && x + r < o.w && got[i + r]) R = x + r; if (L >= 0 && R >= 0) break; }
        int pick = -1; if (L >= 0 && R >= 0) pick = d0[(size_t)y * o.w + L] <= d0[(size_t)y * o.w + R] ? L : R; else pick = L >= 0 ? L : R;   // the farther (smaller reversed-Z) side
        if (pick >= 0) { const size_t j = (size_t)y * o.w + pick; for (int q = 0; q < 3; q++) o.c[3 * i + q] = c0[3 * j + q]; o.d[i] = d0[j]; o.src[i] = 8; st.row++; continue; }
        const f3 wa = rotT(k, CA_, rotR(k, CD_, ray(k, CD_, {(x + 0.5f) / o.w, (y + 0.5f) / o.h}))); const f2 u = prjA(wa); const f3 c = A.c.sample(u); for (int q = 0; q < 3; q++) o.c[3 * i + q] = q == 0 ? c.x : q == 1 ? c.y : c.z; o.d[i] = 0.0f; o.src[i] = 9; st.inf++; } }
} // namespace afwref

// afw4_synth - N-AFW-4 (docs/NIGHT_PLAN_20261104.md): the synthetic host test with a negative control per ladder rule.
// A ray-traced scene with known truth: a far wall (z = -6 m), a near pillar (a box 2.0-2.4 m away), a thin bar fixed in the world (3 cm tall,
// 1.2 m away) and a hand quad fixed in TRACKING space (it moves with the player's walk, not with the world). Colours encode the surface: blue =
// which surface (wall .15, pillar .40, bar .65, hand .90), red / green = the surface's own coordinates (sine stripes of 1 m / 30 / 20 / 6 cm, about
// 15 px at each surface's distance), so a texel from the wrong
// place or the wrong surface shows as an error. Depth as the game publishes it (reversed-Z near / z, bit 5 = the drawn hero mask).
// The AFW geometry of the live host: A = the other eye now (fresh), B = this eye one tick ago (held), D = this eye now (the truth).
// Each case moves the tracking origin (walk / turn) or the head between the two ticks. Each ladder rule of resolve 3 (mod/src/afwseed.h, the CPU
// reference) and the stale test is switched off one at a time (SCfg::off): a rule passes only if some case shows the fault with it off.
// A rule that no case can fail is reported as UNTESTED (guide 14.5: retract any "pass" whose scene could not have failed).
// Scores per case: ghost (hand colour where the truth has none), missing (truth hand, output not), wrong (surface id differs), err (mean |RGB| x 255).
// Build: g++ -O2 -std=c++17 -I../../mod/src afw4_synth.cpp -o afw4_synth
#include "afwref.h"
#include "afwseed.h"
#include <cstdio>
#include <cstdlib>
#include <string>
using namespace afwref;
struct Cam { float q[4]; float p[3]; float fov[4]; float nearM; };
static void camK(float *k, const Cam &c) { const float x = c.q[0], y = c.q[1], z = c.q[2], w = c.q[3]; float r[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)}, {2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)}, {2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)}};
    k[0] = c.p[0]; k[1] = c.p[1]; k[2] = c.p[2]; k[3] = c.nearM; for (int i = 0; i < 3; i++) { for (int j = 0; j < 3; j++) k[4 + 4 * i + j] = r[i][j]; k[7 + 4 * i] = 0; } for (int i = 0; i < 4; i++) k[16 + i] = tanf(c.fov[i]); }
static void fillK(float *k, const Cam &a, const Cam *b, const Cam &d, int W, int H) {   // as tools/afwscore/afwscore.cpp (today's defaults)
    memset(k, 0, 88 * 4); camK(k, a); if (b) camK(k + 20, *b); camK(k + 40, d); k[43] = a.nearM; k[60] = (float)W; k[61] = (float)H; k[62] = (float)W; k[63] = (float)H; k[64] = (float)W; k[65] = (float)H; k[66] = b ? (float)W : 0; k[67] = b ? (float)H : 0;
    k[68] = 0.03f; k[69] = 0; k[70] = b ? 1.0f : 0.0f; k[71] = 128; k[72] = 0; k[73] = 1.2f; k[74] = -1.5f; k[75] = 1.0f; k[76] = 1.0f; k[79] = 7.0f; k[80] = 3.0f; k[81] = 1.1f; k[82] = 1.5f; k[83] = 2.0f; k[84] = 8.0f / 15.0f; k[85] = 1.6f; k[86] = 0.12f; k[87] = 10.0f; }
// ---- the scene ----
struct Pose { float ox, oz, yaw; float headYaw; };   // tracking origin in the world (x, z, yaw) and the head's yaw in tracking space
static const float kHeadY = 1.6f, kIpd = 0.064f;
static Cam eyeCam(const Pose &P, int eye) {   // eye 0 left, 1 right; the world yaw = origin yaw + head yaw (about +y); LOCAL -z forward
    const float a = P.yaw + P.headYaw; const float off = eye ? kIpd * 0.5f : -kIpd * 0.5f;
    const float hx = cosf(P.yaw) * 0.0f, hz = 0.0f; (void)hx; (void)hz;   // the head at the tracking origin's (0, 1.6, 0)
    const float ex = off * cosf(a), ez = -off * sinf(a);   // the eye offset along the head's right axis (Ry(a) x (off, 0, 0))
    Cam c{}; c.q[0] = 0; c.q[1] = sinf(a * 0.5f); c.q[2] = 0; c.q[3] = cosf(a * 0.5f); c.p[0] = P.ox + ex; c.p[1] = kHeadY; c.p[2] = P.oz + ez;
    c.fov[0] = -0.75f; c.fov[1] = 0.75f; c.fov[2] = 0.75f; c.fov[3] = -0.75f; c.nearM = 0.05f; return c; }
struct HandQ { float cx = 0.10f, cy = 1.32f, cz = -0.42f, hw = 0.09f, hh = 0.06f; };   // in tracking space (facing +z)
static HandQ g_hand; static bool g_rod = false, g_post = false;   // R3-6: g_post = the rod as WORLD (not hero): the fresh eye sees the world post where the held eye sees the hand   // a thin rod in tracking space 0.2 m away, in front of the hand's left part: the left eye sees it over the hand, the right eye past it
static inline float frac(float v) { return v - floorf(v); }
// trace one world ray (o + t w); the hand quad lives in tracking space of pose P; returns surface id 0 wall 1 pillar 2 bar 3 hand
static bool trace(const Pose &P, const float o[3], const float w[3], float &t, float rgb[3], bool &hero) {
    float best = 1e30f; int id = -1; float su = 0, sv = 0;
    {   // the hand: into tracking space (inverse of the origin's yaw / position), plane z = cz
        const float c = cosf(P.yaw), s = sinf(P.yaw); auto toT = [&](const float *v, bool point, float *r) { const float x = point ? v[0] - P.ox : v[0], z = point ? v[2] - P.oz : v[2]; r[0] = c * x - s * z; r[1] = v[1]; r[2] = s * x + c * z; };
        float to[3], tw[3]; toT(o, true, to); toT(w, false, tw);
        if (fabsf(tw[2]) > 1e-6f) { const float th = (g_hand.cz - to[2]) / tw[2]; if (th > 0 && th < best) { const float x = to[0] + tw[0] * th, y = to[1] + tw[1] * th; if (fabsf(x - g_hand.cx) < g_hand.hw && fabsf(y - g_hand.cy) < g_hand.hh) { best = th; id = 3; su = x - g_hand.cx; sv = y - g_hand.cy; } } } }
    if (g_rod || g_post) {   // the rod: tracking space, plane z = -0.20, x within 1.2 cm of rx, y 1.0-1.7 - drawn as hand (hero) so the hero mask covers it
        const float c = cosf(P.yaw), s = sinf(P.yaw); const float x0 = o[0] - P.ox, z0 = o[2] - P.oz; const float to0 = c * x0 - s * z0, to2 = s * x0 + c * z0, tw0 = c * w[0] - s * w[2], tw2 = s * w[0] + c * w[2];
        const float rx = g_hand.cx - g_hand.hw * 0.5f - 0.035f * (0.42f / 0.2f - 1.0f) * 0.0f + 0.012f;   // over the hand's left half as the left eye sees it
        if (fabsf(tw2) > 1e-6f) { const float tr = (-0.20f - to2) / tw2; if (tr > 0 && tr < best) { const float x = to0 + tw0 * tr, y = o[1] + w[1] * tr; if (fabsf(x - rx) < 0.012f && y > 1.0f && y < 1.7f) { best = tr; id = g_rod ? 3 : 1; su = x; sv = y; } } } }
    if (fabsf(w[2]) > 1e-6f) {   // the bar: plane z = -1.2, y 1.70-1.73, x -1.5..1.5
        const float tb = (-1.2f - o[2]) / w[2]; if (tb > 0 && tb < best) { const float x = o[0] + w[0] * tb, y = o[1] + w[1] * tb; if (fabsf(x) < 1.5f && y > 1.70f && y < 1.73f) { best = tb; id = 2; su = x; sv = y; } } }
    {   // the pillar: x 0.25..0.55, z -2.4..-2.0, front face z = -2.0 and the two side faces
        if (fabsf(w[2]) > 1e-6f) { const float tf = (-2.0f - o[2]) / w[2]; if (tf > 0 && tf < best) { const float x = o[0] + w[0] * tf; if (x > 0.25f && x < 0.55f) { best = tf; id = 1; su = x; sv = o[1] + w[1] * tf; } } }
        for (int sd = 0; sd < 2; sd++) { const float px = sd ? 0.55f : 0.25f; if (fabsf(w[0]) < 1e-6f) continue; const float ts = (px - o[0]) / w[0]; if (ts > 0 && ts < best) { const float z = o[2] + w[2] * ts; if (z < -2.0f && z > -2.4f) { best = ts; id = 1; su = z; sv = o[1] + w[1] * ts; } } } }
    if (fabsf(w[2]) > 1e-6f) { const float tw2 = (-6.0f - o[2]) / w[2]; if (tw2 > 0 && tw2 < best) { best = tw2; id = 0; su = o[0] + w[0] * tw2; sv = o[1] + w[1] * tw2; } }
    if (id < 0) return false;
    static const float idB[4] = {0.15f, 0.40f, 0.65f, 0.90f}; static const float lam[4] = {1.0f, 0.3f, 0.2f, 0.06f};   // stripes >= ~15 px at their distance (no aliasing: an error is a misplaced texel, not resampling)
    const float tp = 6.2831853f / lam[id]; t = best; rgb[0] = 0.5f + 0.35f * sinf(su * tp); rgb[1] = 0.5f + 0.35f * sinf(sv * tp); rgb[2] = idB[id]; hero = id == 3; return true; }
static void render(const Pose &P, const Cam &c, int W, int H, std::vector<float> &col, std::vector<uint32_t> &dep) {
    float k[20]; camK(k, c); col.assign((size_t)W * H * 3, 0); dep.assign((size_t)W * H, 0);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { const float u = (x + 0.5f) / W, v = (y + 0.5f) / H; const float e[3] = {k[16] + u * (k[17] - k[16]), k[18] - v * (k[18] - k[19]), -1.0f};
        const float w[3] = {k[4] * e[0] + k[5] * e[1] + k[6] * e[2], k[8] * e[0] + k[9] * e[1] + k[10] * e[2], k[12] * e[0] + k[13] * e[1] + k[14] * e[2]}; float t, rgb[3]; bool hero = false;
        if (trace(P, c.p, w, t, rgb, hero)) { const float d = c.nearM / t; dep[(size_t)y * W + x] = (asU(d) & ~63u) | (hero ? 32u : 0u); for (int i = 0; i < 3; i++) col[3 * ((size_t)y * W + x) + i] = roundf(rgb[i] * 255.0f) / 255.0f; } } }
// ---- scores ----
static int idOf(const float *c) { if (c[0] == 0 && c[1] == 0 && c[2] == 0) return -1; static const float idB[4] = {0.15f, 0.40f, 0.65f, 0.90f}; int b = 0; float bd = 9; for (int i = 0; i < 4; i++) { const float d = fabsf(c[2] - idB[i]); if (d < bd) { bd = d; b = i; } } return bd < 0.08f ? b : -2; }
struct Sc { long ghost = 0, missing = 0, wrong = 0, black = 0; double err = 0; long n = 0; long bad() const { return ghost + missing + wrong; } };
static Sc scoreOf(const std::vector<float> &o, const std::vector<float> &t, int W, int H) {
    Sc s; for (int i = 0; i < W * H; i++) { const int a = idOf(&o[3 * (size_t)i]), b = idOf(&t[3 * (size_t)i]); if (a == -1) s.black++; if (a == 3 && b != 3) s.ghost++; if (b == 3 && a != 3) s.missing++; if (a != b) s.wrong++;
        double e = 0; for (int q = 0; q < 3; q++) e += fabs(o[3 * (size_t)i + q] - t[3 * (size_t)i + q]); s.err += e * 255.0 / 3.0; s.n++; }
    s.err /= std::max(1L, s.n); return s; }
// ---- the cases ----
struct Case { const char *name; Pose prev, now; HandQ hand; const char *why; };
// 0.18.71 audit 0321 notes 10 / 13b: the shipped configuration - AFW4_GRID (seed grid), AFW4_EARLY (refinement early-out px), AFW4_BAND=1
// (no drawn mask: the 0.6 m band and the grips' reach 0.3 m, as the default AFW ships)
static bool HA = true;
static afwseed::SCfg baseCfg() { afwseed::SCfg c; if(getenv("AFW4_MOVING_OWN"))c.movingHandsOwn=atoi(getenv("AFW4_MOVING_OWN"))!=0; if(getenv("AFW4_DIAGONAL_FILL"))c.diagonalFill=atoi(getenv("AFW4_DIAGONAL_FILL"))!=0; if(getenv("AFW4_EDGE_REFINE"))c.edgeRefine=atoi(getenv("AFW4_EDGE_REFINE"))!=0; if(getenv("AFW4_WORLD_EDGES"))c.worldEdges=atoi(getenv("AFW4_WORLD_EDGES"))!=0; if(getenv("AFW4_SAFE_FILL"))c.safeFill=atoi(getenv("AFW4_SAFE_FILL"))!=0; if (getenv("AFW4_GRID")) c.grid = atoi(getenv("AFW4_GRID")); if (getenv("AFW4_EARLY")) c.early = (float)atof(getenv("AFW4_EARLY")); return c; }
int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    const int W = argc > 1 ? atoi(argv[1]) : 192, H = W;
    HA = !getenv("AFW4_BAND"); printf("afw4_synth config: grid %d, early-out %.2f px, %s\n", baseCfg().grid, baseCfg().early, HA ? "drawn mask (reach 1.2 m)" : "the 0.6 m band (reach 0.3 m)");
    const float d2r = 3.14159265f / 180.0f;
    std::vector<Case> cs = {
        {"still", {0, 0, 0, 0}, {0, 0, 0, 0}, HandQ{}, "nothing moves between the ticks (control: every rule off should change little)"},
        {"walk", {0, 0.05f, 0, 0}, {0, 0, 0, 0}, HandQ{}, "the player walks 5 cm forward between the ticks: the world moves in the held image, the hand does not"},
        {"walk+turn", {0, 0.04f, -2.0f * d2r, 0}, {0, 0, 0, 0}, HandQ{}, "walk 4 cm and the body turns 2 deg (the hand turns with it)"},
        {"head turn", {0, 0, 0, -3.0f * d2r}, {0, 0, 0, 0}, HandQ{}, "the head turns 3 deg, body still: the hand moves on screen in the held image"},
        {"hand at edge", {0, 0, 0, -3.0f * d2r}, {0, 0, 0, 0}, HandQ{0.33f, 1.30f, -0.40f, 0.07f, 0.06f}, "as head turn, the hand at the right frame edge (part of it outside the left eye's view)"},
        {"hand moves", {0, 0, 0, 0}, {0, 0, 0, 0}, HandQ{}, "the hand moves 4 cm between the ticks, head and body still (the held hand is stale)"},
        {"rod over hand", {0, 0, 0, -3.0f * d2r}, {0, 0, 0, 0}, HandQ{0.30f, 1.30f, -0.42f, 0.08f, 0.06f}, "head turn, a held rod 20 cm away in front of the hand at the right edge: parts of the hand the left eye cannot see behind it"},
        {"hand on pillar", {0, 0, 0, 0}, {0, 0, 0, 0}, HandQ{0.40f, 1.60f, -1.99f, 0.14f, 0.12f}, "R3-6: the hand (a big one: it is 2 m away) 1 cm in front of the pillar and moved 4 cm (as \"hand moves\"): the held image shows the pillar where the hand now is, at nearly its depth - only rule 1 keeps the fresh hand"},
        {"post over hand", {0, 0, 0, -3.0f * d2r}, {0, 0, 0, 0}, HandQ{0.30f, 1.30f, -0.42f, 0.08f, 0.06f}, "R3-6: as rod over hand, the rod a WORLD post: the left eye sees the post over parts of the hand the right eye sees - only rule 2 keeps the held hand there"},
        {"post over moving hand", {0, 0, 0, -3.0f * d2r}, {0, 0, 0, 0}, HandQ{0.30f, 1.30f, -0.42f, 0.08f, 0.06f}, "audit 0214 FIX 6: as post over hand, and the hand moved 4 cm between the ticks (its grip with it): where the left eye sees the post, only rule 2's rigid move puts the held hand where it is now"},
        {"fast walk", {0, 0.15f, -4.0f * d2r, 0}, {0, 0, 0, 0}, HandQ{}, "15 cm and 4 deg between the ticks (a run / a quick turn): wide disocclusions round the pillar, the bar and the hand"},
    };
    static const char *rn[10] = {"", "rule 1 F hands", "rule 2 held hands the fresh eye cannot see", "rule 3 held world", "rule 4 silhouette near-miss", "rule 5 F world", "rule 6 held fallback", "rule 7 near-miss < 6 px", "rule 8 fill", "stale test"};
    printf("afw4_synth: %dx%d, %zu cases; A = left eye now, B = right eye one tick ago, D = right eye now (truth); grips %s\n", W, H, cs.size(), getenv("AFW4_NOGRIPS") ? "OFF (AFW4_NOGRIPS)" : "as live (every case, from the hand's world pose)");
    struct Row { Sc on, off[10]; Sc r1; };
    std::vector<Row> rows(cs.size());
    for (size_t ci = 0; ci < cs.size(); ci++) { const Case &c = cs[ci];
        HandQ handPrev = c.hand, handNow = c.hand; if (!strcmp(c.name, "hand moves") || !strcmp(c.name, "hand on pillar") || !strcmp(c.name, "post over moving hand")) handPrev.cx -= 0.04f;
        const Cam A = eyeCam(c.now, 0), D = eyeCam(c.now, 1), B = eyeCam(c.prev, 1);
        std::vector<float> cA, cB, cD; std::vector<uint32_t> zA, zB, zD;
        g_rod = !strcmp(c.name, "rod over hand"); g_post = !strcmp(c.name, "post over hand") || !strcmp(c.name, "post over moving hand"); g_hand = handNow; render(c.now, A, W, H, cA, zA); render(c.now, D, W, H, cD, zD); g_hand = handPrev; render(c.prev, B, W, H, cB, zB); g_hand = handNow;
        Src sA; sA.c = {W, H, cA.data()}; sA.d = {W, H, zA.data()}; Src sB; sB.c = {W, H, cB.data()}; sB.d = {W, H, zB.data()};
        float k[88]; fillK(k, A, &B, D, W, H);
        // 0.18.66 audit 0214 FIX 6: every case runs with the grips the live host has - the hand's grip (its centre) in the world at each tick and the
        // rotation between them (the tracking origin's yaw change: the hand turns with the body), hand 1 (mask bit 1), reach 1.2 m (the drawn mask)
        afwseed::GripT gt; { auto wp = [](const Pose &P, const HandQ &h, float *o) { const float c = cosf(P.yaw), s = sinf(P.yaw); o[0] = P.ox + c * h.cx + s * h.cz; o[1] = h.cy; o[2] = P.oz - s * h.cx + c * h.cz; };
            gt.mask = 2u; gt.reach = HA ? 1.2f : 0.3f; wp(c.prev, handPrev, gt.a[1]); wp(c.now, handNow, gt.b[1]); const float dy = c.now.yaw - c.prev.yaw; gt.q[1][0] = 0; gt.q[1][1] = sinf(dy * 0.5f); gt.q[1][2] = 0; gt.q[1][3] = cosf(dy * 0.5f); }
        const afwseed::GripT *G = getenv("AFW4_NOGRIPS") ? nullptr : &gt;
        long truthHand = 0; for (int i = 0; i < W * H; i++) if (idOf(&cD[3 * (size_t)i]) == 3) truthHand++;
        { afwseed::SCfg cfg = baseCfg(); Out o; afwseed::SStats st; afwseed::warpS(k, sA, sB, HA, HA, cfg, o, st, nullptr, 0.0f, G); rows[ci].on = scoreOf(o.c, cD, W, H);
          printf("\n[%s] %s\n  truth hand %ld px | ladder as written: ghost %ld missing %ld wrong %ld black %ld err %.2f | classes F-hands %.1f%% H-world %.1f%% F-world %.1f%% H-fallback %.1f%% H-hands %.1f%% fill %.1f%% near-miss %.1f%% none %.1f%% | hands by color source, H includes matched own-eye color\n",
                 c.name, c.why, truthHand, rows[ci].on.ghost, rows[ci].on.missing, rows[ci].on.wrong, rows[ci].on.black, rows[ci].on.err,
                 100.0 * st.cls[0] / st.px, 100.0 * st.cls[1] / st.px, 100.0 * st.cls[2] / st.px, 100.0 * st.cls[3] / st.px, 100.0 * st.cls[4] / st.px, 100.0 * st.cls[5] / st.px, 100.0 * st.cls[6] / st.px, 100.0 * st.cls[7] / st.px); }
        if (getenv("AFW4_DIAG")) { afwseed::SCfg cfg = baseCfg(); Out o; afwseed::SStats st; afwseed::warpS(k, sA, sB, HA, HA, cfg, o, st); double e[8] = {0}; long n[8] = {0};
            for (int i = 0; i < W * H; i++) { double d = 0; for (int q = 0; q < 3; q++) d += fabs(o.c[3 * (size_t)i + q] - cD[3 * (size_t)i + q]); e[o.src[i]] += d * 85.0; n[o.src[i]]++; }
            printf("  DIAG per class err:"); for (int q = 0; q < 8; q++) if (n[q]) printf(" c%d %.2f (%ld)", q, e[q] / n[q], n[q]); printf("\n");
            if (!strcmp(c.name, getenv("AFW4_DIAG"))) { const char *dp = getenv("AFW4_DIAG_OUT"); FILE *f = fopen(dp ? dp : "afw4_diag.bin", "wb"); if (!f) { fprintf(stderr, "AFW4_DIAG: cannot write %s\n", dp ? dp : "afw4_diag.bin"); } else { fwrite(o.c.data(), 4, o.c.size(), f); fwrite(cD.data(), 4, cD.size(), f); fwrite(cB.data(), 4, cB.size(), f); fwrite(cA.data(), 4, cA.size(), f); fclose(f); } } }
        { afwseed::SCfg cfg = baseCfg(); cfg.freshFirst = true; Out o; afwseed::SStats st; afwseed::warpS(k, sA, sB, HA, HA, cfg, o, st, nullptr, 0.0f, G); const Sc f = scoreOf(o.c, cD, W, H);
          printf("  ladder with the fresh world first (research AFW_S_FRESHFIRST): ghost %ld missing %ld wrong %ld black %ld err %.2f\n", f.ghost, f.missing, f.wrong, f.black, f.err); }
        if (G) {   // the control: the same case WITHOUT the grips (the edge band alone; what 0.18.60 shipped)
            afwseed::SCfg cfg = baseCfg(); Out o; afwseed::SStats st; afwseed::warpS(k, sA, sB, HA, HA, cfg, o, st); const Sc g = scoreOf(o.c, cD, W, H);
            printf("  without the grips (control): ghost %ld missing %ld wrong %ld black %ld err %.2f | grip moved %.1f cm, turned %.1f deg\n", g.ghost, g.missing, g.wrong, g.black, g.err,
                   100.0f * sqrtf((gt.b[1][0] - gt.a[1][0]) * (gt.b[1][0] - gt.a[1][0]) + (gt.b[1][2] - gt.a[1][2]) * (gt.b[1][2] - gt.a[1][2])), 2.0f * asinf(gt.q[1][1]) * 57.29578f); }
        { Out o; warp(k, sA, &sB, o); rows[ci].r1 = scoreOf(o.c, cD, W, H); printf("  resolve 1 (production warp, A + B): ghost %ld missing %ld wrong %ld black %ld err %.2f\n", rows[ci].r1.ghost, rows[ci].r1.missing, rows[ci].r1.wrong, rows[ci].r1.black, rows[ci].r1.err); }
        for (int r = 1; r <= 9; r++) { afwseed::SCfg cfg = baseCfg(); cfg.off = 1 << r; Out o; afwseed::SStats st; afwseed::warpS(k, sA, sB, HA, HA, cfg, o, st, nullptr, 0.0f, G); rows[ci].off[r] = scoreOf(o.c, cD, W, H);
            const Sc &a = rows[ci].on, &b = rows[ci].off[r];
            printf("  %-44s off: ghost %+ld missing %+ld wrong %+ld black %+ld err %+.2f", rn[r], b.ghost - a.ghost, b.missing - a.missing, b.wrong - a.wrong, b.black - a.black, b.err - a.err);
            if (getenv("AFW4_OFFCLS")) printf(" | classes %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f", 100.0 * st.cls[0] / st.px, 100.0 * st.cls[1] / st.px, 100.0 * st.cls[2] / st.px, 100.0 * st.cls[3] / st.px, 100.0 * st.cls[4] / st.px, 100.0 * st.cls[5] / st.px, 100.0 * st.cls[6] / st.px, 100.0 * st.cls[7] / st.px); printf("\n"); } }
    printf("\n== negative controls: a rule PASSES when some case shows its fault with it off (wrong / ghost / missing up by >= 20 px and >= 10 %%, or err up by >= 0.2) ==\n");
    int untested = 0;
    for (int r = 1; r <= 9; r++) { std::string where; for (size_t ci = 0; ci < cs.size(); ci++) { const Sc &a = rows[ci].on, &b = rows[ci].off[r]; const long d = b.bad() - a.bad();
            if ((d >= 20 && d >= a.bad() / 10) || b.err - a.err >= 0.2) { char t[160]; snprintf(t, sizeof t, " %s (+%ld px, err %+.2f)", cs[ci].name, d, b.err - a.err); where += t; } }
        printf("  %-44s %s%s\n", rn[r], where.empty() ? "UNTESTED - no case fails with it off" : "fault shown in:", where.c_str()); if (where.empty()) untested++; }
    printf("afw4_synth: %d of 9 ladder parts have a case that fails without them; %d untested\n", 9 - untested, untested);
    return 0; }

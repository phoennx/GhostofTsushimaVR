// afwseed.h - N-AFW-2 (plan 0c, docs/research/AFW_RENDERING_GUIDE_DISHONORED.md sections 5-7): resolve 3, the guide's design.
// CPU reference (afwscore AFW_RESOLVE=3) written before the shader so it can be scored on the captures.
//   pass 1 / 2: a seed map per source - the source's depth carried FORWARD into the target view as a mesh (a vertex every 2 depth texels,
//               two triangles per cell) into a half-size map with a depth test; per seed texel: the source uv, the target depth, sheet / fg flags.
//               Foreground (the hero bit, nhero twin A) wins the depth test as the game draws it: its key is in the near half.
//   pass 3:     per target pixel - each source's seed refined by 3 fixed-point steps, the edge rescue from the four grid neighbours, then the
//               decision ladder (guide section 7) in the guide's order; each rule its own class (the debug tint).
// Sources: F = the fresh image (A, the other eye's newest), H = the held image (B, this eye's own previous). Cameras: k blocks A / B / D.
// The held world moves by the XR poses (with afw_anchor_rebase 1 the game camera's motion is in them) and optionally by its own vectors (afwscore AFW_S_MV) - audit 1705 FIX 3 picks one on a moving AFW capture.
#pragma once
#include "afwref.h"
#include "afw_live_policy.h"
namespace afwseed {
using namespace afwref;
struct SCfg { bool worldColorFootprint=false; uint32_t disabled=0; bool enabled(uint32_t bit) const { return !(disabled&bit); } bool movingHandsOwn=true; bool diagonalFill=true; bool edgeRefine=true; bool handsStill=false; bool heldMoveBit = false; bool worldEdges = true; bool safeFill = true; float bandM = 0.6f; int grid = 2; float tolMul = 1.5f; float staleTol = 0.015f; float nearMiss = 6.0f; float sheetArea = 9.0f; bool rule2 = true, rule4 = true, rule7 = true, rescue = true, freshFirst = false; int farR = 0; bool blend = false; int refine = 3; float early = 0.0f; bool vrs = false;   /* 0.18.67 R3-8 research AFW_S_VRS: the compose at 2x2 coarse shading (one sample at the block's centre for its four pixels) */   /* 0.18.67 R3-8 step 2: the refinement stops once a step lands within `early` px of the target (0 = the guide's fixed 3 steps) */ int off = 0; };   // off: N-AFW-4 negative controls (tools/afwscore/afw4_synth.cpp only) - bit r (1..8) switches ladder rule r off, bit 9 the stale test; 0 = the ladder as written
// classes (the tint): 0 F hands (green), 1 H world (none), 2 F world (blue), 3 H fallback (red), 4 H hands the fresh eye cannot see (yellow),
// 5 fill (magenta), 6 near-miss (cyan), 7 none (black)
struct SStats { uint64_t maps = 0, cells4 = 0, cells2 = 0, mapsMain[2] = {}, mapsRes[2] = {}, resTry[2] = {}, resWin[2] = {}, staleTests = 0;   /* 0.18.76 R3-8 compose profile: maps per stage (F / H) */ uint64_t px = 0, cls[8] = {}, rescued = 0, stale = 0, sheetSeeds = 0, seeds[2] = {}; };
struct Seed { float u = 0, v = 0, z = 0; uint8_t ok = 0, sheet = 0, fg = 0; float key = 2.0f; };
// 0.18.61 R3-3 (guide 4.7 / 9.7 run 25): the held eye's foreground moved rigidly with the nearer grip (within reach), held image's grip a -> fresh image's b,
// q = Rb * Ra^T (x y z w); mask bit h = hand h known in both images. The shader takes it from tp[12..31] / hprm2.xyz (xrafw.h), the capture from its grip block
struct GripT { uint32_t mask = 0; float reach = 0.0f; float q[2][4] = {}, a[2][3] = {}, b[2][3] = {}; };
struct SrcCam { const Src *s; int c; int dw, dh; float nearM; bool hero; float bandM; const Mv *mv = nullptr; float f = 0.0f; const GripT *g = nullptr; };   // mv: the held image's own vectors x f (ticks / span) carry its world to this tick - the game camera's motion (walking) is not in the XR poses
static inline float zOf(const SrcCam &S, int x, int y) { const float d = S.s->d.load(clampi(x, 0, S.dw - 1), clampi(y, 0, S.dh - 1)); return d > 1e-7f ? S.nearM / d : INFINITY; }   // metres along -Z
static inline bool fgOf(const SrcCam &S, int x, int y) { if (S.hero) return (S.s->d.bits(clampi(x, 0, S.dw - 1), clampi(y, 0, S.dh - 1)) & 32u) != 0; return S.bandM > 0.0f && zOf(S, x, y) < S.bandM; }   // the drawn mask (nhero twin A, bit 5) when the image carries it; without it the mask is UNKNOWN and the depth band stands in (guide 9.2)
// Mirror r3worldRim. A color tap on the world side of the depth edge
// may already contain a DLSS/TAA mixture of the hand and the background.
static inline f3 worldRim(const SrcCam &S,f2 uv,f3 color) {
    const Col& c=S.s->c;
    if(!S.hero || c.w<S.dw || c.h<S.dh)return color;
    const int x=clampi(int(uv.x*S.dw),0,S.dw-1),y=clampi(int(uv.y*S.dh),0,S.dh-1);
    const int vx=int(fgOf(S,x-1,y))-int(fgOf(S,x+1,y));
    const int vy=vx?0:int(fgOf(S,x,y-1))-int(fgOf(S,x,y+1));
    if((!vx && !vy) || x+2*vx<0 || y+2*vy<0 || x+2*vx>=S.dw || y+2*vy>=S.dh)return color;
    auto dep=[&](int i){return S.s->d.load(x+i*vx,y+i*vy);};
    const float d=dep(0),d1=dep(1),d2=dep(2);
    if(((asU(d)|asU(d1)|asU(d2))&32u) || dep(-1)<=std::max(d*1.15f,1e-7f)
        || std::max(fabsf(d1-d),fabsf(d2-d))>std::max(d*.04f,1e-7f))return color;
    auto col=[&](int i){return c.load(int((x+i*vx+.5f)*c.w/S.dw),int((y+i*vy+.5f)*c.h/S.dh));};
    auto dot3=[](f3 a,f3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
    const f3 hand=col(-1),inner=col(1),outer=col(2),edge=hand-outer,gradient=inner-outer;
    const float energy=dot3(edge,edge);
    if(energy<.0064f || dot3(gradient,gradient)>std::min(.0064f,energy*.08f))return color;
    const f3 delta=color-outer;
    const float mix=dot3(delta,edge)/energy;
    const f3 residual=delta-edge*mix;
    if(mix<.07f || mix>1.12f || dot3(residual,residual)>std::min(energy*.055f,.007f))return color;
    return (inner+outer)*.5f;
}
static inline f3 worldColorFootprint(const SrcCam &S,f2 uv,bool foreground) {
    const Col& c=S.s->c;
    if(foreground || !S.hero)return c.sample(uv);
    const float px=uv.x*c.w-.5f,py=uv.y*c.h-.5f;
    const int x0=(int)floorf(px),y0=(int)floorf(py);
    const float fx=px-x0,fy=py-y0;
    float weight=0;f3 sum{0,0,0};bool rejected=false;
    for(int y=0;y<2;y++)for(int x=0;x<2;x++) {
        const float w=(x?fx:1-fx)*(y?fy:1-fy);
        if(w<=0)continue;
        const int cx=clampi(x0+x,0,c.w-1),cy=clampi(y0+y,0,c.h-1);
        const int dx=(int)((cx+.5f)*S.dw/c.w),dy=(int)((cy+.5f)*S.dh/c.h);
        if(fgOf(S,dx,dy)){rejected=true;continue;}
        sum=sum+c.load(cx,cy)*w;weight+=w;
    }
    return worldRim(S,uv,rejected && weight>1e-6f ? sum*(1.f/weight) : c.sample(uv));
}
// The *interpolated* seed was checked against the depth mask. At a non-integral
// color/depth ratio its nearest color center may belong to a different surface.
// In that case retain the original footprint for the masked gather below.
static inline f2 worldFillUV(const SrcCam &S,f2 uv,bool filter) {
    const Col& c=S.s->c;
    const float x=floorf(uv.x*c.w)+.5f,y=floorf(uv.y*c.h)+.5f;
    if(filter && S.hero && fgOf(S,int(x*S.dw/c.w),int(y*S.dh/c.h)))return uv;
    return {x/c.w,y/c.h};
}
static inline f3 qrotS(const float *q, f3 v) { const f3 u{q[0], q[1], q[2]}; const f3 t{2 * (u.y * v.z - u.z * v.y), 2 * (u.z * v.x - u.x * v.z), 2 * (u.x * v.y - u.y * v.x)};
    return {v.x + q[3] * t.x + (u.y * t.z - u.z * t.y), v.y + q[3] * t.y + (u.z * t.x - u.x * t.z), v.z + q[3] * t.z + (u.x * t.y - u.y * t.x)}; }
static inline f3 gripMove(const GripT *g, f3 w) { if (!g || !g->mask) return w; float d[2] = {INFINITY, INFINITY};
    for (int h = 0; h < 2; h++) if (g->mask & (1u << h)) { const float dx = w.x - g->a[h][0], dy = w.y - g->a[h][1], dz = w.z - g->a[h][2]; d[h] = sqrtf(dx * dx + dy * dy + dz * dz); }
    const int h = d[0] <= d[1] ? 0 : 1; if (!(d[h] <= g->reach)) return w; const f3 r = qrotS(g->q[h], f3{w.x - g->a[h][0], w.y - g->a[h][1], w.z - g->a[h][2]}); return {g->b[h][0] + r.x, g->b[h][1] + r.y, g->b[h][2] + r.z}; }
// a source point (uv, distance z; inf = direction only) -> target uv and target distance; false = behind the target camera
static inline f2 moved(const SrcCam &S, f2 uv, bool inf) { if (!S.mv || !S.mv->w || inf) return uv; const f2 v = S.mv->load(clampi((int)(uv.x * S.mv->w), 0, S.mv->w - 1), clampi((int)(uv.y * S.mv->h), 0, S.mv->h - 1)); return {uv.x + v.x * S.f, uv.y + v.y * S.f}; }
static inline bool mapTo(const K &k, const SrcCam &S, f2 uv, float z, f2 &t, float &tz, bool fg = false) {
    const bool inf = !(z < 1e30f); const f3 w = rotR(k, S.c, ray(k, S.c, moved(S, uv, inf)));
    const f3 q = inf ? rotT(k, CD_, w) : rotT(k, CD_, (fg ? gripMove(S.g, pos(k, S.c) + w * z) : pos(k, S.c) + w * z) - pos(k, CD_)); if (!(-q.z > 1e-5f)) return false;   // 0.18.61: a held foreground point rides its grip (0.18.65 audit 0120/0121 FIX 1: the behind-the-camera test was inside this comment)
    t = proj(k, CD_, q); if (!std::isfinite(t.x) || !std::isfinite(t.y)) return false; tz = inf ? INFINITY : -q.z; return true; }   // audit 1705 FIX 2: a NaN vector never reaches the rasteriser
// target view's point into another camera c (the stale test): uv and distance there
static inline bool mapToCam(const K &k, f3 Pw, int c, f2 &u, float &z) { const f3 q = rotT(k, c, Pw - pos(k, c)); if (!(-q.z > 1e-5f)) return false; u = proj(k, c, q); z = -q.z; return true; }
static void seedMap(const K &k, const SrcCam &S, int sw, int sh, const SCfg &cfg, std::vector<Seed> &M, SStats &st, int si) {
    M.assign((size_t)sw * sh, Seed{}); const int g = cfg.grid == 3 ? 2 : std::max(1, cfg.grid); const int gw = (S.dw + g - 1) / g + 1, gh = (S.dh + g - 1) / g + 1;
    struct V { float x, y, key, u, v, z; bool ok, fg, inf; }; std::vector<V> vs((size_t)gw * gh);
    for (int j = 0; j < gh; j++) for (int i = 0; i < gw; i++) { const int sx = std::min(i * g, S.dw - 1), sy = std::min(j * g, S.dh - 1); V &o = vs[(size_t)j * gw + i];
        const f2 uv{(sx + 0.5f) / S.dw, (sy + 0.5f) / S.dh}; const float z = zOf(S, sx, sy); f2 t; float tz; o.fg = fgOf(S, sx, sy); o.ok = mapTo(k, S, uv, z, t, tz, o.fg); o.inf = !(z < 1e30f);
        o.u = uv.x; o.v = uv.y; o.z = tz; o.x = roundf(t.x * sw * 256.0f) / 256.0f; o.y = roundf(t.y * sh * 256.0f) / 256.0f; /* the rasteriser's 8-bit sub-pixel snap (D3D) */ const float dz = o.inf ? 0.9999f : std::min(tz / (tz + 1.0f), 0.9998f); o.key = o.fg ? 0.5f * dz : 0.5f + 0.5f * dz; }
    float nomA = ((float)sw / S.dw) * ((float)sh / S.dh) * g * g * 0.5f;   // a triangle's nominal area in seed texels
    bool validateDetail=false;
    auto tri = [&](const V &a, const V &b, const V &c) {
        if (!a.ok || !b.ok || !c.ok) return; const float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y); if (fabsf(area) < 1e-9f) return;
        const bool sheet = fabsf(area) > cfg.sheetArea * nomA || (a.inf != b.inf) || (a.inf != c.inf); const bool fg = (a.fg + b.fg + c.fg) >= 2;
        const int x0 = std::max(0, (int)floorf(std::min({a.x, b.x, c.x}))), x1 = std::min(sw - 1, (int)ceilf(std::max({a.x, b.x, c.x})));
        const int y0 = std::max(0, (int)floorf(std::min({a.y, b.y, c.y}))), y1 = std::min(sh - 1, (int)ceilf(std::max({a.y, b.y, c.y}))); if (x0 > x1 || y0 > y1) return;
        if ((size_t)(x1 - x0 + 1) * (y1 - y0 + 1) > (size_t)sw * sh / 4) return;   // a sheet across the whole view (a vertex near the camera plane)
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) { const float px = x + 0.5f, py = y + 0.5f;
            const float w0 = ((b.x - px) * (c.y - py) - (c.x - px) * (b.y - py)) / area, w1 = ((c.x - px) * (a.y - py) - (a.x - px) * (c.y - py)) / area, w2 = 1.0f - w0 - w1;
            auto inE = [&](float w, const V &p, const V &q) { if (w > 0.0f) return true; if (w < 0.0f) return false; const float ex = q.x - p.x, ey = q.y - p.y; return area > 0.0f ? ((ey == 0.0f && ex < 0.0f) || ey > 0.0f) : ((ey == 0.0f && ex > 0.0f) || ey < 0.0f); };   // D3D's top-left rule
            if (!inE(w0, b, c) || !inE(w1, c, a) || !inE(w2, a, b)) continue;
            const float key = fg ? std::min(0.5f, w0 * a.key + w1 * b.key + w2 * c.key) : std::max(0.5f, w0 * a.key + w1 * b.key + w2 * c.key); Seed &s = M[(size_t)y * sw + x]; if (!(key < s.key)) continue;
            if(validateDetail){f2 uv{w0*a.u+w1*b.u+w2*c.u,w0*a.v+w1*b.v+w2*c.v},target;float tz;float z=zOf(S,(int)(uv.x*S.dw),(int)(uv.y*S.dh));if(!mapTo(k,S,uv,z,target,tz))continue;float ex=target.x*sw-px,ey=target.y*sh-py;if(ex*ex+ey*ey>0.5625f)continue;}
            s.key = key; s.u = w0 * a.u + w1 * b.u + w2 * c.u; s.v = w0 * a.v + w1 * b.v + w2 * c.v; s.z = (a.inf || b.inf || c.inf) ? INFINITY : w0 * a.z + w1 * b.z + w2 * c.z; s.ok = 1; s.sheet = sheet; s.fg = fg; } };
    if (cfg.grid == 3) {   // 0.18.74 owner B: the mixed mesh (GPU: xrafw3.inc r3fgCell) - vs is grid 2 here (g = 3 -> built below at 2); a 4-cell whose nine grid-2 points hold a foreground
        // point is drawn at 2, every other at 4 (its corners are grid-2 vertices 2 apart; the GPU's coarse pass first, then the fine one - the key decides, order-free)
        auto at = [&](int i, int j) -> const V & { return vs[(size_t)std::min(j, gh - 1) * gw + std::min(i, gw - 1)]; };
        const int gw4 = (S.dw + 3) / 4 + 1, gh4 = (S.dh + 3) / 4 + 1; std::vector<uint8_t> fc((size_t)gw4 * gh4, 0);
        for (int pj = 0; pj + 1 < gh4; pj++) for (int pi = 0; pi + 1 < gw4; pi++) { bool f = false, sky=false, finiteDepth=false,cornerSky=false,cornerFinite=false; float lo=INFINITY,hi=0,cornerLo=INFINITY,cornerHi=0;
            for (int y = 0; y < 3; y++) for (int x = 0; x < 3; x++) {
                f = f || at(2 * pi + x, 2 * pj + y).fg;
                float z=zOf(S,std::min(pi*4+x*2,S.dw-1),std::min(pj*4+y*2,S.dh-1));
                if(std::isfinite(z)) {finiteDepth=true;lo=std::min(lo,z);hi=std::max(hi,z);} else sky=true;
                if(x!=1 && y!=1){if(std::isfinite(z)){cornerFinite=true;cornerLo=std::min(cornerLo,z);cornerHi=std::max(cornerHi,z);}else cornerSky=true;}
            }
            bool world=cfg.enabled(afw_live::WorldDetailSeeds) && cfg.worldEdges && (((sky && finiteDepth) || (finiteDepth && hi>lo*1.05f+0.01f)) && (!cornerFinite || (!cornerSky && cornerHi<=cornerLo*1.05f+0.01f))); fc[(size_t)pj * gw4 + pi] = f ? 1 : world ? 2 : 0; }
        const float nom2 = nomA; nomA = nom2 * 4.0f;   // the coarse triangles' nominal area (grid 4)
        for (int pj = 0; pj + 1 < gh4; pj++) for (int pi = 0; pi + 1 < gw4; pi++) if (fc[(size_t)pj * gw4 + pi]!=1) { const V &p00 = at(2 * pi, 2 * pj), &p10 = at(2 * pi + 2, 2 * pj), &p01 = at(2 * pi, 2 * pj + 2), &p11 = at(2 * pi + 2, 2 * pj + 2); tri(p00, p10, p11); tri(p00, p11, p01); st.cells4++; }
        nomA = nom2;
        for (int j = 0; j + 1 < gh; j++) for (int i = 0; i + 1 < gw; i++) if (fc[(size_t)std::min(j / 2, gh4 - 2) * gw4 + std::min(i / 2, gw4 - 2)] && j / 2 < gh4 - 1 && i / 2 < gw4 - 1) { validateDetail=fc[(size_t)(j/2)*gw4+i/2]==2; const V &p00 = vs[(size_t)j * gw + i], &p10 = vs[(size_t)j * gw + i + 1], &p01 = vs[(size_t)(j + 1) * gw + i], &p11 = vs[(size_t)(j + 1) * gw + i + 1]; tri(p00, p10, p11); tri(p00, p11, p01); st.cells2++; } }
    else
    for (int j = 0; j + 1 < gh; j++) for (int i = 0; i + 1 < gw; i++) { const V &p00 = vs[(size_t)j * gw + i], &p10 = vs[(size_t)j * gw + i + 1], &p01 = vs[(size_t)(j + 1) * gw + i], &p11 = vs[(size_t)(j + 1) * gw + i + 1]; tri(p00, p10, p11); tri(p00, p11, p01); }
    for (const Seed &s : M) if (s.ok) { st.seeds[si]++; if (s.sheet) st.sheetSeeds++; } }
// refine a seed: fixed-point steps toward the target uv; out: source uv, target distance, miss in target pixels, fg
struct Cand { bool have = false, ok = false, fg = false; f2 su{0, 0}, colorUV{0, 0}; float tz = INFINITY, err = 1e9f, sz = INFINITY; };
struct StaleEvidence {
    enum Reason : unsigned { Geometry = 1u, MovingMask = 2u, Transparency = 4u, FreshHand = 8u };
    bool projected = false, centerFg = false;
    int x = 0, y = 0, minDx = 0, minDy = 0;
    float limit = 0, center = INFINITY, nearest = INFINITY;
    unsigned reasons = 0;
    float coverage = 0;
};
struct PixelEvidence {
    int x, y, rule, sourceMask;
    Cand fresh, held;
    f2 chosen[2];
    bool heldStale, freshNearer;
    StaleEvidence visibility;
};
struct PixelProbe {
    int x = 0, y = 0, width = 0, height = 0, step = 1;
    std::vector<PixelEvidence> samples;
    bool contains(int px, int py) const {
        return px >= x && py >= y && px - x < width && py - y < height
            && (px - x) % step == 0 && (py - y) % step == 0;
    }
};
static Cand refine(const K &k, const SrcCam &S, f2 t, f2 s0, int W, int H, int steps, float tol, float early = 0.0f, uint64_t *nMaps = nullptr, bool edgeRefine = true) {
    Cand c; f2 s = s0; for (int i = 0; i <= steps; i++) { const int sx = clampi((int)(s.x * S.dw), 0, S.dw - 1), sy = clampi((int)(s.y * S.dh), 0, S.dh - 1); const float z = zOf(S, sx, sy); f2 m; float tz;
        const bool fg = fgOf(S, sx, sy); if (!mapTo(k, S, s, z, m, tz, fg)) return c; const float ex = (t.x - m.x) * W, ey = (t.y - m.y) * H;
        c.have = true; c.su = c.colorUV = s; c.tz = tz; c.sz = z; c.err = sqrtf(ex * ex + ey * ey); c.fg = fg; if (nMaps) (*nMaps)++; bool smooth=true; if(edgeRefine && !fg && c.err<=early && early>0){bool anyFg=false;for(int yy=-1;yy<=1;yy++)for(int xx=-1;xx<=1;xx++){float zn=zOf(S,sx+xx,sy+yy);anyFg=anyFg||fgOf(S,sx+xx,sy+yy);smooth=smooth && (std::isfinite(zn)==std::isfinite(z)) && (!std::isfinite(z) || fabsf(zn-z)<=z*0.015f+.01f) && fgOf(S,sx+xx,sy+yy)==fg;} if(anyFg)smooth=true;
            else if (smooth && i<steps && c.err<=.5f) {
                f2 uv{s.x+(t.x-m.x),s.y+(t.y-m.y)};
                if(floorf(uv.x*S.dw)==sx && floorf(uv.y*S.dh)==sy) c.colorUV=uv;
            }
        } if (i == steps || (c.err <= early && smooth)) break;
        s = {sat(s.x + (t.x - m.x)), sat(s.y + (t.y - m.y))}; }
    c.ok = c.err <= tol; return c; }
static void warpS(const float *kk, const Src &A, const Src &B, bool heroA, bool heroB, const SCfg &cfg, Out &o, SStats &st, const Mv *mvB = nullptr, float fB = 0.0f, const GripT *grips = nullptr, PixelProbe *probe = nullptr) {
    K k{kk}; const int W = (int)k.sz(0), H = (int)k.sz(1); o.w = W; o.h = H; const size_t n = (size_t)W * H; o.c.assign(n * 3, 0.0f); o.d.assign(n, 0.0f); o.src.assign(n, 7); o.aedge.assign(n, 0);
    const SrcCam F{&A, CA_, (int)k.sz2(0), (int)k.sz2(1), k.aPw(), heroA, cfg.bandM}, Hd{&B, CB_, (int)k.sz2(2), (int)k.sz2(3), k.bPw(), heroB, cfg.bandM, mvB, fB, grips && grips->mask ? grips : nullptr};
    const int sw = W / 2, sh = H / 2; std::vector<Seed> MF, MH; seedMap(k, F, sw, sh, cfg, MF, st, 0); seedMap(k, Hd, sw, sh, cfg, MH, st, 1);
    const float tol = cfg.tolMul * std::max(1.0f, (float)W / F.dw); const float dPw = k.dPw();
    auto cand = [&](const SrcCam &S, const std::vector<Seed> &M, int x, int y, f2 t) {
        const int qx = clampi(x / 2, 0, sw - 1), qy = clampi(y / 2, 0, sh - 1); const Seed &sd = M[(size_t)qy * sw + qx];
        const int si = &S == &F ? 0 : 1; const uint64_t m0 = st.maps;
        Cand c = refine(k, S, t, sd.ok ? f2{sd.u, sd.v} : t, W, H, cfg.refine, tol, cfg.early, &st.maps, cfg.edgeRefine && cfg.enabled(afw_live::EdgeRefine)); st.mapsMain[si] += st.maps - m0;   // audit 1705 FIX 1: no seed -> refine from t itself (guide: kF.a > 0 ? kF.xy : t)
        if (cfg.rescue && sd.ok && ((cfg.off & 4096) || !cfg.enabled(afw_live::RescueMissOnly) || !c.ok) && (sd.sheet || (c.have && sd.z < 1e30f && c.tz > sd.z * 1.05f + 0.01f))) {   /* Guide pass 3 also rescues a consistent background hit beyond the nearer seed. RescueMissOnly restores the older cost optimization; off 4096 remains the legacy scorer override. */   // edge rescue: from the NEAREST of the four grid neighbours (guide)
            static const int nb[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}}; int bi = -1; float bk = 2.0f;
            for (int j = 0; j < 4; j++) { const int ax = qx + nb[j][0], ay = qy + nb[j][1]; if (ax < 0 || ay < 0 || ax >= sw || ay >= sh) continue; const Seed &s2 = M[(size_t)ay * sw + ax]; if (s2.ok && !s2.sheet && s2.key < bk) { bk = s2.key; bi = j; } }
            if (bi >= 0) { const Seed &s2 = M[(size_t)(qy + nb[bi][1]) * sw + qx + nb[bi][0]]; const uint64_t m1 = st.maps; st.resTry[si]++; const Cand c2 = refine(k, S, t, {s2.u, s2.v}, W, H, cfg.refine, tol, cfg.early, &st.maps, cfg.edgeRefine && cfg.enabled(afw_live::EdgeRefine)); st.mapsRes[si] += st.maps - m1; if (c2.ok && (!c.ok || c2.tz < c.tz)) { c = c2; st.rescued++; st.resWin[si]++; } } }
// Recover isolated world pixels by their actual projected footprint, not a loose near-miss.
        if(cfg.enabled(afw_live::ThinWorld) && cfg.worldEdges && c.have && !c.fg && !S.mv) {
            const int cx=(int)(c.su.x*S.dw),cy=(int)(c.su.y*S.dh);
            const f3 origin=rotT(k,S.c,pos(k,CD_)-pos(k,S.c));
            const f3 direction=rotT(k,S.c,rotR(k,CD_,ray(k,CD_,t)));
            if(!c.ok && direction.z<-.00001f) {
                const float z=zOf(S,cx,cy);
                auto fartherNeighbor=[&](int x,int y){return !fgOf(S,x,y)&&zOf(S,x,y)>z*1.05f+.01f;};
                if((fartherNeighbor(cx-1,cy)&&fartherNeighbor(cx+1,cy)) || (fartherNeighbor(cx,cy-1)&&fartherNeighbor(cx,cy+1))) {
                    const float distance=(-z-origin.z)/direction.z;
                    const f2 uv=proj(k,S.c,origin+direction*distance);
                    if(!(distance>0) || (int)floorf(uv.x*S.dw)!=cx || (int)floorf(uv.y*S.dh)!=cy)c.have=false;
                }
            }
            if(direction.z<-.00001f)for(int dy=-2;dy<=2;dy++)for(int dx=-2;dx<=2;dx++) {
                const int sx=cx+dx,sy=cy+dy;if(sx<0||sy<0||sx>=S.dw||sy>=S.dh||fgOf(S,sx,sy))continue;
                const float z=zOf(S,sx,sy);if(!std::isfinite(z) || (c.ok && z>=c.sz))continue;
                auto farther=[&](int x,int y){return !fgOf(S,x,y) && zOf(S,x,y)>z*1.05f+.01f;};
                const bool thin=(farther(sx-1,sy)&&farther(sx+1,sy)) || (farther(sx,sy-1)&&farther(sx,sy+1));
                if(!thin)continue;
                const float distance=(-z-origin.z)/direction.z;if(!(distance>0))continue;
                const f2 uv=proj(k,S.c,origin+direction*distance);
                // Only accept the source pixel whose projected footprint actually contains this target ray.
                if((int)floorf(uv.x*S.dw)!=sx || (int)floorf(uv.y*S.dh)!=sy)continue;
                f2 mapped;float tz;if(!mapTo(k,S,uv,z,mapped,tz)||(c.ok && !(tz<c.tz)))continue;
                c.have=c.ok=true;c.fg=false;c.su=c.colorUV=uv;c.sz=z;c.tz=tz;c.err=0;
            }
        }
        return c; };
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { const size_t i = (size_t)y * W + x; const f2 t = cfg.vrs ? f2{((x & ~1) + 1.0f) / W, ((y & ~1) + 1.0f) / H} : f2{(x + 0.5f) / W, (y + 0.5f) / H}; st.px++;
        const Cand cF = cand(F, MF, x, y, t), cH = cand(Hd, MH, x, y, t); int cls = 7; f3 col{0, 0, 0}; float tz = INFINITY;
        const bool trace = probe && probe->contains(x, y);
        int sourceMask = 0;
        f2 chosen[2]{};
        StaleEvidence visibility;
        auto shade = [&](const SrcCam &source, f2 uv, bool foreground=false) {
            if (trace) {
                const int slot = &source == &Hd;
                sourceMask |= 1 << slot;
                chosen[slot] = uv;
            }
            return cfg.worldColorFootprint ? worldColorFootprint(source,uv,foreground) : source.s->c.sample(uv);
        };
        // the stale test (guide 7.3): the held point, static, seen from the fresh camera - the fresh eye sees past it (nearest over +-2 x, +-1 y)
        bool stale = false; if (!(cfg.off & 512) && cH.have && cH.err < cfg.nearMiss && cH.sz < 1e30f) { st.staleTests++;   // audit 1705 FIX 1: every held candidate, hands included (guide Appendix A)
            const f3 w = rotR(k, CB_, ray(k, CB_, moved(Hd, cH.su, false))); const f3 Pw = cH.fg ? gripMove(Hd.g, pos(k, CB_) + w * cH.sz) : pos(k, CB_) + w * cH.sz; f2 uf; float mz;
            if (mapToCam(k, Pw, CA_, uf, mz) && uf.x >= 0 && uf.y >= 0 && uf.x < 1 && uf.y < 1) {
                const int fx = (int)(uf.x * F.dw), fy = (int)(uf.y * F.dh);
                const int ry = (cfg.off & 8192) ? 0 : 1; // Research control: sample only the same row.
                float zn = INFINITY;
                for (int dy = -ry; dy <= ry; dy++) for (int dx = -2; dx <= 2; dx++) {
                    const float z = zOf(F, fx + dx, fy + dy);
                    if (trace && dx == 0 && dy == 0) visibility.center = z;
                    if (z < zn) {
                        zn = z;
                        if (trace) { visibility.minDx = dx; visibility.minDy = dy; }
                    }
                }
                const bool centerFg = fgOf(F, fx, fy);
                const float limit = mz * (1.0f + cfg.staleTol) + 0.01f;
                stale = !centerFg && zn > limit;
                // afw_r3_fresh_hand_owns (xrafw3.inc): a held WORLD sample lying on the fresh image's drawn hand is the old hand
                if (cfg.enabled(afw_live::FreshHandOwns) && !cH.fg && F.hero && Hd.hero && centerFg
                    && fabsf(zOf(F, fx, fy) - mz) <= mz * 0.03f + 0.02f) { stale = true; if (trace) visibility.reasons |= StaleEvidence::FreshHand; }
                if (stale) st.stale++;
                if (trace) {
                    visibility.projected = true;
                    visibility.centerFg = centerFg;
                    visibility.x = fx; visibility.y = fy;
                    visibility.limit = limit; visibility.nearest = zn;
                    if (stale) visibility.reasons |= StaleEvidence::Geometry;
                }
            }
        }
        if (cfg.enabled(afw_live::MovingWorld) && cfg.heldMoveBit && cH.have && !cH.fg && cF.ok && !cF.fg) {
            const auto moving=[](const SrcCam &s,f2 uv) {
                return (s.s->d.bits(clampi(int(uv.x*s.dw),0,s.dw-1),clampi(int(uv.y*s.dh),0,s.dh-1)) & 16u)!=0u;
            };
            const bool leading = k.prm3(2)>.5f && cH.ok && std::max(cF.tz,cH.tz)<1e29f &&
                fabsf(cF.tz-cH.tz)<=cfg.staleTol*std::min(cF.tz,cH.tz)+.01f && moving(F,cF.su);
            if (moving(Hd,cH.su) || leading) {
                stale = true;
                if (trace) visibility.reasons |= StaleEvidence::MovingMask;
            }
        }
        if (cfg.enabled(afw_live::TransparentFresh) && g_trComp && k.prm2(3)>0 && k.prm4(3)>.5f && cF.ok && cH.ok && !cF.fg && !cH.fg &&
            ((std::isinf(cF.tz) && std::isinf(cH.tz)) || fabsf(cF.tz-cH.tz)<=cfg.staleTol*std::min(cF.tz,cH.tz)+.01f)) {
            const auto coverAt=[](const SrcCam &s,f2 uv){
                float px=uv.x*s.dw-.5f,py=uv.y*s.dh-.5f;int x=int(floorf(px)),y=int(floorf(py));float fx=px-x,fy=py-y;
                auto c=[&](int dx,int dy){return float(s.s->d.bits(clampi(x+dx,0,s.dw-1),clampi(y+dy,0,s.dh-1))&15u)/15.f;};
                return (c(0,0)*(1-fx)+c(1,0)*fx)*(1-fy)+(c(0,1)*(1-fx)+c(1,1)*fx)*fy;
            };
            const float coverage=std::max(coverAt(F,cF.su),coverAt(Hd,cH.su));
            if (trace) visibility.coverage = coverage;
            if (coverage > 0 && coverage >= k.prm5(0)) {
                stale = true;
                if (trace) visibility.reasons |= StaleEvidence::Transparency;
            }
        }
        const bool freshNearer = cF.ok && cH.ok && cF.tz < cH.tz * (1.0f - cfg.staleTol);
        // rule 2's "the fresh eye cannot see this hand point": outside A's frame or hidden behind something nearer there
        auto freshCannotSee = [&](const Cand &h) { const f3 w = rotR(k, CB_, ray(k, CB_, moved(Hd, h.su, false))); const f3 Pw = h.fg ? gripMove(Hd.g, pos(k, CB_) + w * h.sz) : pos(k, CB_) + w * h.sz; f2 uf; float mz; if (!mapToCam(k, Pw, CA_, uf, mz)) return true;
            if (uf.x < 0 || uf.y < 0 || uf.x >= 1 || uf.y >= 1) return true; const float zf = zOf(F, (int)(uf.x * F.dw), (int)(uf.y * F.dh)); return zf < mz * (1.0f - cfg.staleTol) - 0.005f; };
        const bool edgeBand = t.x < 0.25f || t.x > 0.75f || t.y < 0.25f || t.y > 0.75f;
        auto movingOwn = [&] {
            if(!F.hero || !Hd.hero || !cfg.movingHandsOwn || !cfg.enabled(afw_live::MovingOwn) || !Hd.g || !Hd.g->mask || cF.err>.2f || cH.err>.2f || fabsf(cF.tz-cH.tz)>.01f*cF.tz+.001f)return false;
            const f3 old=pos(k,CB_)+rotR(k,CB_,ray(k,CB_,cH.su))*cH.sz;
            const f3 fresh=pos(k,CA_)+rotR(k,CA_,ray(k,CA_,cF.su))*cF.sz;
            auto length=[](f3 v){return sqrtf(v.x*v.x+v.y*v.y+v.z*v.z);};
            float d[2]={INFINITY,INFINITY};
            for(int h=0;h<2;h++)if(Hd.g->mask&(1u<<h))d[h]=length(old-f3{Hd.g->a[h][0],Hd.g->a[h][1],Hd.g->a[h][2]});
            int hand=d[0]<=d[1]?0:1;
            if(d[hand]>.20f || length(fresh-f3{Hd.g->b[hand][0],Hd.g->b[hand][1],Hd.g->b[hand][2]})>.20f || length(gripMove(Hd.g,old)-fresh)>.005f)return false;
            // Bound history lag; fast rotation failed the specular-light fixture.
            if(fabsf(Hd.g->q[hand][3])<.99984688f)return false; // 2 degrees between images
            const f3 ga{Hd.g->a[hand][0],Hd.g->a[hand][1],Hd.g->a[hand][2]},gb{Hd.g->b[hand][0],Hd.g->b[hand][1],Hd.g->b[hand][2]};
            if(length(gb-ga)>.03f)return false;
            const int other=1-hand;
            if((Hd.g->mask&(1u<<other)) && length(fresh-f3{Hd.g->b[other][0],Hd.g->b[other][1],Hd.g->b[other][2]})<length(fresh-gb))return false;
            const int offsets[4][2]={{-1,0},{1,0},{0,-1},{0,1}};
            for(int b=0;b<2;b++){const SrcCam&src=b?Hd:F;const Cand&c=b?cH:cF;
                for(auto &off:offsets){int x=(int)(c.su.x*src.dw)+off[0],y=(int)(c.su.y*src.dh)+off[1];
                    if(!fgOf(src,x,y) || fabsf(zOf(src,x,y)-c.sz)>.01f*c.sz+.001f)return false;}}
            return true;
        };
        if(cF.ok && cF.fg && cH.ok && cH.fg && !stale && (cfg.handsStill ? fabsf(cH.tz-cF.tz)<=0.03f*cF.tz+0.005f : movingOwn())){cls=4;col=shade(Hd,cH.su,cH.fg);tz=cH.tz;}
        else if (!(cfg.off & 2) && cF.ok && cF.fg) { cls = 0; col = shade(F, cF.su,cF.fg); tz = cF.tz; }                                                                     // 1 hands from the fresh eye
        else if (cfg.rule2 && !(cfg.off & 4) && cH.ok && cH.fg && !stale && (edgeBand || Hd.g) && freshCannotSee(cH)) { cls = 4; col = shade(Hd, cH.su,cH.fg); tz = cH.tz; }                  // 2 hand parts the fresh eye cannot see (0.18.61: anywhere on the held hands once they are moved by grips - guide 7 rule 2 / 9.7 run 23)
        else if (cfg.freshFirst && cF.ok) { cls = 2; col = shade(F, cF.colorUV,cF.fg); tz = cF.tz; }   // research (AFW_S_FRESHFIRST): the fresh world before the held world
        else if (!(cfg.off & 8) && cH.ok && !cH.fg && !stale && !freshNearer) { cls = 1; col = shade(Hd, cH.colorUV,cH.fg); tz = cH.tz; if (cfg.blend && cF.ok && !cF.fg && fabsf(cF.tz - cH.tz) <= 0.03f * cH.tz) col = (col + shade(F, cF.colorUV,cF.fg)) * 0.5f; }   // research AFW_S_BLEND: both agree - the mean                                      // 3 the held eye's own world
        else if (cfg.rule4 && !(cfg.off & 16) && cH.have && !cH.ok && !cH.fg && cH.err < cfg.nearMiss && !stale && cF.ok && !cF.fg && cF.tz > cH.tz * (1.0f + cfg.staleTol)) { cls = 6; col = shade(Hd, cH.su,cH.fg); tz = cH.tz; }   // 4 silhouette near-miss
        else if (!(cfg.off & 32) && cF.ok) { cls = 2; col = shade(F, cF.colorUV,cF.fg); tz = cF.tz; }                                                                           // 5 fresh world
        else if (!(cfg.off & 64) && cH.ok && !stale) { cls = 3; col = shade(Hd, cH.su,cH.fg); tz = cH.tz; }                                                                           // 6 held fallback
        else if (cfg.farR > 0 && [&] {   // research (AFW_S_FARR): a silhouette's background - neither source consistent; refine from the farthest world seed nearby (the guide's rescue goes to the NEAREST)
                for (int si = 0; si < 2; si++) { const std::vector<Seed> &M = si ? MH : MF; const int qx = clampi(x / 2, 0, sw - 1), qy = clampi(y / 2, 0, sh - 1); float bz = -1.0f; f2 bu{0, 0};
                    for (int dy = -1; dy <= 1; dy++) for (int dx = -cfg.farR; dx <= cfg.farR; dx++) { const int ax = qx + dx, ay = qy + dy; if (ax < 0 || ay < 0 || ax >= sw || ay >= sh) continue; const Seed &s2 = M[(size_t)ay * sw + ax]; if (!s2.ok || s2.fg || s2.sheet) continue; const float zz = s2.z < 1e30f ? s2.z : 1e30f; if (zz > bz) { bz = zz; bu = {s2.u, s2.v}; } }
                    if (bz < 0.0f) continue; const SrcCam &S = si ? Hd : F; const Cand c2 = refine(k, S, t, bu, W, H, cfg.refine, tol); if (!c2.ok || c2.fg) continue;
                    if (si == 1) { const f3 w = rotR(k, CB_, ray(k, CB_, moved(Hd, c2.su, false))); const f3 Pw = pos(k, CB_) + w * c2.sz; f2 uf; float mz; if (c2.sz < 1e30f && mapToCam(k, Pw, CA_, uf, mz) && uf.x >= 0 && uf.y >= 0 && uf.x < 1 && uf.y < 1) { float zn = INFINITY; const int fx = (int)(uf.x * F.dw), fy = (int)(uf.y * F.dh); for (int ddy = -1; ddy <= 1; ddy++) for (int ddx = -2; ddx <= 2; ddx++) zn = std::min(zn, zOf(F, fx + ddx, fy + ddy)); if (!fgOf(F, fx, fy) && zn > mz * (1.0f + cfg.staleTol) + 0.01f) continue; } }
                    cls = 6; col = shade(S, c2.su,c2.fg); tz = c2.tz; return true; }
                return false; }()) {}
        else { const bool wF = cF.have && !cF.fg && cF.err < cfg.nearMiss, wH = cH.have && !cH.fg && !stale && cH.err < cfg.nearMiss;                    // 7 near-miss beats fill (world only)
            if (cfg.rule7 && !(cfg.off & 128) && (wF || wH)) { const bool useH = wH && (!wF || cH.err <= cF.err); cls = 6; col = useH ? shade(Hd, cH.su,cH.fg) : shade(F, cF.su,cF.fg); tz = useH ? cH.tz : cF.tz; }
            else if (!(cfg.off & 256)) {                                                                                                                                   // 8 fill: the FARTHEST world seed along the row
                float bz = -1.0f; int bs = -1; f2 bu{0, 0}; static const int offs[6] = {4, 8, 16, 32, 64, 128};
                for (int o2 : offs) for (int sgn = -1; sgn <= 1; sgn += 2) { const int px = x + sgn * o2; if (px < 0 || px >= W) continue; const int qx = std::min(px / 2, sw - 1), qy = std::min(y / 2, sh - 1);   // audit 1705 FIX 2
                    for (int si = 0; si < 2; si++) { const Seed &s = (si ? MH : MF)[(size_t)qy * sw + qx]; if (!s.ok || s.fg || s.sheet || (cfg.safeFill && fgOf(si ? Hd : F,(int)(s.u*(si ? Hd.dw : F.dw)),(int)(s.v*(si ? Hd.dh : F.dh))))) continue; const float zz = s.z < 1e30f ? s.z : 1e30f; if (zz > bz) { bz = zz; bs = si; bu = {s.u, s.v}; } } }
                const bool lastF=cF.have && (!cF.fg || cfg.enabled(afw_live::ForegroundLastResort)) && (!cfg.safeFill || cF.err<cfg.nearMiss),lastH=cH.have && (!cH.fg || cfg.enabled(afw_live::ForegroundLastResort)) && !stale && (!cfg.safeFill || cH.err<cfg.nearMiss);
                // A wide foreground can exhaust the guide's 128-pixel row.
                // Continue only for otherwise black pixels; never replace a
                // valid candidate or use foreground as background fill.
                if(cfg.enabled(afw_live::RowContinuation) && bs<0 && !lastF && !lastH)
                    for(int distance=256;distance<W;distance*=2) {
                        float farthest=-1;int source=-1;f2 uv{};
                        for(int sign:{-1,1}) {
                            const int px=x+sign*distance;if(px<0||px>=W)continue;
                            const int qx=px/2,qy=y/2;
                            for(int si=0;si<2;si++) {
                                const Seed& seed=(si?MH:MF)[(size_t)qy*sw+qx];const SrcCam& src=si?Hd:F;
                                if(!seed.ok||seed.fg||seed.sheet||fgOf(src,int(seed.u*src.dw),int(seed.v*src.dh)))continue;
                                const float z=seed.z<1e30f?seed.z:1e30f;
                                if(z>farthest){farthest=z;source=si;uv={seed.u,seed.v};}
                            }
                        }
                        if(source>=0){bz=farthest;bs=source;bu=uv;break;}
                    }
                if(bs<0 && cfg.safeFill && cfg.enabled(afw_live::ColumnFill)) for(int o2:offs)for(int sign=-1;sign<=1;sign+=2){
                    const int py=y+sign*o2;if(py<0||py>=H)continue;
                    const int qx=std::min(x/2,sw-1),qy=std::min(py/2,sh-1);
                    for(int si=0;si<2;si++){const Seed& s=(si?MH:MF)[(size_t)qy*sw+qx];const SrcCam& S=si?Hd:F;
                        if(!s.ok||s.fg||s.sheet||fgOf(S,(int)(s.u*S.dw),(int)(s.v*S.dh)))continue;
                        float zz=s.z<1e30f?s.z:1e30f;if(zz>bz){bz=zz;bs=si;bu={s.u,s.v};}
                    }
                }
                if(bs<0 && cfg.safeFill && cfg.diagonalFill && cfg.enabled(afw_live::DiagonalFill) && !lastF && !lastH) for(int o2:offs)for(int sx:{-1,1})for(int sy:{-1,1}){
                    const int px=x+sx*o2,py=y+sy*o2;if(px<0||px>=W||py<0||py>=H)continue;
                    const int qx=std::min(px/2,sw-1),qy=std::min(py/2,sh-1);
                    for(int si=0;si<2;si++){const Seed& s=(si?MH:MF)[(size_t)qy*sw+qx];const SrcCam& S=si?Hd:F;
                        if(!s.ok||s.fg||s.sheet||fgOf(S,int(s.u*S.dw),int(s.v*S.dh)))continue;
                        float zz=s.z<1e30f?s.z:1e30f;if(zz>bz){bz=zz;bs=si;bu={s.u,s.v};}
                    }
                }
                if (bs >= 0) { const SrcCam &src = bs ? Hd : F; cls = 5; col = shade(src,worldFillUV(src,bu,cfg.worldColorFootprint)); tz = bz; }
                else if (lastF || lastH) { const bool useH = lastH && (!lastF || cH.err < cF.err); cls = 7;   /* 0.18.58 the last resort: its own class (the shader's) */ col = useH ? shade(Hd, cH.su,cH.fg) : shade(F, cF.su,cF.fg); tz = useH ? cH.tz : cF.tz; } } }   // A completely hidden world row can still have no usable source.
        o.c[3 * i] = col.x; o.c[3 * i + 1] = col.y; o.c[3 * i + 2] = col.z; o.d[i] = tz < 1e29f ? dPw / tz : 0.0f; o.src[i] = (uint8_t)cls; st.cls[cls]++;
        if (trace) probe->samples.push_back({x, y, cls, sourceMask, cF, cH, {chosen[0], chosen[1]}, stale, freshNearer, visibility});
    }
}
}   // namespace afwseed

// afwseed.h - N-AFW-2 (plan 0c, docs/research/AFW_RENDERING_GUIDE_DISHONORED.md sections 5-7): resolve 3, the guide's design.
// CPU reference (afwscore AFW_RESOLVE=3) written before the shader so it can be scored on the captures.
//   pass 1 / 2: a seed map per source - the source's depth carried FORWARD into the target view as a mesh (a vertex every 2 depth texels,
//               two triangles per cell) into a half-size map with a depth test; per seed texel: the source uv, the target depth, sheet / fg flags.
//               Foreground (the hero bit, nhero twin A) wins the depth test as the game draws it: its key is in the near half.
//   pass 3:     per target pixel - each source's seed refined by inverse ray or 3 fixed-point steps, the edge rescue from the four grid neighbours, then the
//               decision ladder (guide section 7) in the guide's order; each rule its own class (the debug tint).
// Sources: F = the fresh image (A, the other eye's newest), H = the held image (B, this eye's own previous). Cameras: k blocks A / B / D.
// The held world moves by the XR poses (with afw_anchor_rebase 1 the game camera's motion is in them) and optionally by its own vectors (afwscore AFW_S_MV) - audit 1705 FIX 3 picks one on a moving AFW capture.
#pragma once
#include "afwref.h"
#include "afw_live_policy.h"
#include "afw_material.h"
namespace afwseed {
using namespace afwref;
struct SCfg { bool worldColorFootprint=false; uint32_t disabled=0; bool enabled(uint32_t bit) const { return !(disabled&bit); } bool movingHandsOwn=true; bool diagonalFill=true; bool edgeRefine=true; bool handsStill=false; bool heldMoveBit = false; bool worldEdges = true; bool safeFill = true; float bandM = 0.6f; int grid = 2; float tolMul = 1.5f; float staleTol = 0.015f; float nearMiss = 6.0f; float sheetArea = 9.0f; bool rule2 = true, rule4 = true, rule7 = true, rescue = true, freshFirst = false; int farR = 0; bool blend = false; int refine = 3; float early = 0.0f; bool vrs = false;   /* 0.18.67 R3-8 research AFW_S_VRS: the compose at 2x2 coarse shading (one sample at the block's centre for its four pixels) */   /* 0.18.67 R3-8 step 2: the refinement stops once a step lands within `early` px of the target (0 = the guide's fixed 3 steps) */ int off = 0; uint32_t ownership=0; float surfaceAgeMs=0; const afw_surface::Pair* material=nullptr; };   // off: N-AFW-4 negative controls (tools/afwscore/afw4_synth.cpp only) - bit r (1..8) switches ladder rule r off, bit 9 the stale test; 0 = the ladder as written
// classes (the tint): 0 fresh foreground (green), 1 H world (none), 2 F world (blue), 3 H fallback (red), 4 own foreground including armor (yellow),
// 5 fill (magenta), 6 near-miss (cyan), 7 none (black)
struct SStats { uint64_t maps = 0, cells4 = 0, cells2 = 0, mapsMain[2] = {}, mapsRes[2] = {}, resTry[2] = {}, resWin[2] = {}, staleTests = 0;   /* 0.18.76 R3-8 compose profile: maps per stage (F / H) */ uint64_t px = 0, cls[8] = {}, rescued = 0, stale = 0, sheetSeeds = 0, seeds[2] = {}, relit = 0; };
struct Seed { float u = 0, v = 0, z = 0; uint8_t ok = 0, sheet = 0, fg = 0; float key = 2.0f; };
// 0.18.61 R3-3 (guide 4.7 / 9.7 run 25): the held eye's foreground moved rigidly with the nearer grip (within reach), held image's grip a -> fresh image's b,
// q = Rb * Ra^T (x y z w); mask bit h = hand h known in both images. The shader takes it from tp[12..31] / hprm2.xyz (xrafw.h), the capture from its grip block
struct GripT { uint32_t mask = 0; float reach = 0.0f; float q[2][4] = {}, a[2][3] = {}, b[2][3] = {}; };
struct SrcCam { const Src *s; int c; int dw, dh; float nearM; bool hero; float bandM; const Mv *mv = nullptr; float f = 0.0f; const GripT *g = nullptr;
    // Ideal image UV to depth raster UV, one measured offset per source.
    f2 jitter{};
    int dx(float u) const { return int(floorf((u+jitter.x)*dw)); }
    int dy(float v) const { return int(floorf((v+jitter.y)*dh)); }
    float ux(int x) const { return (x+.5f)/dw-jitter.x; }
    float uy(int y) const { return (y+.5f)/dh-jitter.y; }
};   // mv: the held image's own vectors x f (ticks / span) carry its world to this tick - the game camera's motion (walking) is not in the XR poses
// The shader reuses these extrema from its 6x6 ridge footprint. Its
// gather centres are {-1,1,3} texels from the resolved depth texel.
static inline float ridgeTile(const SrcCam& s,int x,int y,uint32_t& marks) {
    float nearest=0;marks=0;
    for(int j=-1;j<=3;j+=2)for(int i=-1;i<=3;i+=2) {
        const int ax=clampi(x+i,0,s.dw-1),ay=clampi(y+j,0,s.dh-1);
        for(int b=std::max(0,ay-1);b<=ay;++b)for(int a=std::max(0,ax-1);a<=ax;++a) {
            const float d=s.s->d.load(a,b);
            nearest=std::max(nearest,d);marks|=asU(d);
        }
    }
    return nearest;
}
static inline bool clearSkyRim(const SrcCam& s,f2 uv,bool held,bool cover) {
    uint32_t marks;
    const float nearest=ridgeTile(s,s.dx(uv.x),s.dy(uv.y),marks);
    if(!held)return !(marks&32u) && nearest<=1e-7f;
    return (asU(nearest)&48u)==16u && nearest>s.nearM*.25f && !(marks&(cover?47u:32u));
}
static inline float zOf(const SrcCam &S, int x, int y) { const float d = S.s->d.load(clampi(x, 0, S.dw - 1), clampi(y, 0, S.dh - 1)); return d > 1e-7f ? S.nearM / d : INFINITY; }   // metres along -Z
static inline bool fgOf(const SrcCam &S, int x, int y) { if (S.hero) return (S.s->d.bits(clampi(x, 0, S.dw - 1), clampi(y, 0, S.dh - 1)) & 32u) != 0; return S.bandM > 0.0f && zOf(S, x, y) < S.bandM; }   // the drawn mask (nhero twin A, bit 5) when the image carries it; without it the mask is UNKNOWN and the depth band stands in (guide 9.2)
// Same color-only guard as r3worldRim. Without camera data only the
// original drawn-hand mask test can establish a displaced edge.
static inline f3 worldRim(const SrcCam &s,f2 uv,f3 color,const K* k=nullptr,bool foreground=false,bool ownStill=false) {
    const Col& c=s.s->c;
    if((!k && (!s.hero || foreground)) || c.w<s.dw || c.h<s.dh)return color;
    int x=clampi(s.dx(uv.x),0,s.dw-1),y=clampi(s.dy(uv.y),0,s.dh-1);
    auto at=[&](int dx,int dy) {return s.s->d.load(clampi(x+dx,0,s.dw-1),clampi(y+dy,0,s.dh-1));};
    const float d=at(0,0),left=at(-1,0),right=at(1,0),up=at(0,-1),down=at(0,1);
    auto marked=[&](float value){return s.hero && (asU(value)&32u)!=0u;};
    int nx=int(marked(left))-int(marked(right)),ny=int(marked(up))-int(marked(down));
    bool maskEdge=!foreground && (nx || ny);
    if(!maskEdge) {
        if(!k)return color;
        auto nearer=[&](float q){return q>std::max(1e-7f,d*1.15f) && (!foreground || marked(q));};
        nx=int(nearer(left))-int(nearer(right));ny=int(nearer(up))-int(nearer(down));
    }
    const int vx=nx,vy=vx?0:ny;
    if((!vx&&!vy) || x+2*vx<0 || y+2*vy<0 || x+2*vx>=s.dw || y+2*vy>=s.dh)return color;
    const float dn=at(-vx,-vy),d1=at(vx,vy),d2=at(2*vx,2*vy);
    if((s.hero && (marked(d)!=foreground || marked(d1)!=foreground || marked(d2)!=foreground)) ||
       dn<=std::max(d*1.15f,1e-7f) || std::max(fabsf(d1-d),fabsf(d2-d))>std::max(d*.04f,1e-7f))return color;
    float blend=1;
    if(!maskEdge) {
        const f3 w=rotT(*k,CD_,rotR(*k,s.c,ray(*k,s.c,uv)));
        const f3 delta=rotT(*k,CD_,pos(*k,s.c)-pos(*k,CD_))*(1.f/s.nearM);
        const f3 p=w+delta*d,q=w+delta*dn;
        if(std::max(p.z,q.z)>=-1e-5f)return color;
        const f2 a=proj(*k,CD_,p),b=proj(*k,CD_,q);
        const float shift=fabsf((b.x-a.x)*k->sz(0)*nx+(b.y-a.y)*k->sz(1)*ny)/sqrtf(float(nx*nx+ny*ny));
        if(shift<=.6f)return color;
        float t=sat((shift-.6f)/.8f);
        blend=t*t*(3.f-2.f*t);
    }
    auto col=[&](int i){return c.load(int(s.ux(x+i*vx)*c.w),int(s.uy(y+i*vy)*c.h));};
    const f3 nearColor=col(-1),inner=col(1),outer=col(2),edge=nearColor-outer,gradient=inner-outer;
    const float energy=dot3(edge,edge);
    if(energy<.0064f)return color;
    const f3 delta=color-outer;
    const float mix=dot3(delta,edge)/energy;
    const f3 residual=delta-edge*mix;
    if(dot3(gradient,gradient)<=std::min(.0064f,energy*.08f) && mix>=.07f && mix<=1.12f
        && dot3(residual,residual)<=std::min(energy*.055f,.007f))return lerp3(color,(inner+outer)*.5f,blend);
    if(!k || (maskEdge && s.c==CB_ && ownStill))return color;
    auto clip=[](float v,float a,float b){return std::clamp(v,std::min(a,b),std::max(a,b));};
    const f3 clipped{clip(color.x,inner.x,outer.x),clip(color.y,inner.y,outer.y),clip(color.z,inner.z,outer.z)};
    const f3 spill=color-clipped;
    if(dot3(spill,spill)>.0025f && dot3(spill,nearColor-clipped)>.02f &&
       dot3(residual,residual)<energy*.13f && mix<=1.08f && mix>.06f)return lerp3(color,clipped,blend);
    return color;
}
static inline f3 worldColorFootprint(const SrcCam &S,f2 uv,bool foreground,const K* k=nullptr,bool ownStill=false) {
    const Col& c=S.s->c;
    f3 color=c.sample(uv);
    if(!foreground && S.hero) {
        const float px=uv.x*c.w-.5f,py=uv.y*c.h-.5f;
        const int x0=(int)floorf(px),y0=(int)floorf(py);
        const float fx=px-x0,fy=py-y0;
        float weight=0;f3 sum{0,0,0};bool rejected=false;
        for(int y=0;y<2;y++)for(int x=0;x<2;x++) {
            const float w=(x?fx:1-fx)*(y?fy:1-fy);
            if(w<=0)continue;
            const int cx=clampi(x0+x,0,c.w-1),cy=clampi(y0+y,0,c.h-1);
            if(fgOf(S,S.dx((cx+.5f)/c.w),S.dy((cy+.5f)/c.h))){rejected=true;continue;}
            sum=sum+c.load(cx,cy)*w;weight+=w;
        }
        if(rejected && weight>1e-6f)color=sum*(1.f/weight);
    }
    return worldRim(S,uv,color,k,foreground,ownStill);
}
// The *interpolated* seed was checked against the depth mask. At a non-integral
// color/depth ratio its nearest color center may belong to a different surface.
// In that case retain the original footprint for the masked gather below.
static inline f2 worldFillUV(const SrcCam &S,f2 uv,bool filter) {
    const Col& c=S.s->c;
    const float x=floorf(uv.x*c.w)+.5f,y=floorf(uv.y*c.h)+.5f;
    if(filter && S.hero && fgOf(S,S.dx(x/c.w),S.dy(y/c.h)))return uv;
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
    // During traversal a fully animated actor carries the unmarked
    // attachment in front of marked clothing. Only change depth priority
    // of close A samples. The foreground bit remains the measured one.
    const bool traversal=si==0 && (cfg.ownership&8u) && cfg.material &&
        cfg.material->j[1].h[3]==1 && cfg.material->j[3].f[3]>0;
    const float barRows=k.k[si ? 51 : 47];
    struct V { float x, y, key, u, v, z; bool ok, fg, inf, priority; }; std::vector<V> vs((size_t)gw * gh);
    for (int j = 0; j < gh; j++) for (int i = 0; i < gw; i++) { const int sx = std::min(i * g, S.dw - 1), sy = std::min(j * g, S.dh - 1); V &o = vs[(size_t)j * gw + i];
        if (barRows>0.f && 2.f*barRows<S.dh && std::min(sy,S.dh-1-sy)<barRows) continue;
        const f2 uv{S.ux(sx), S.uy(sy)}; const float z = zOf(S, sx, sy); f2 t; float tz; o.fg = fgOf(S, sx, sy); o.ok = mapTo(k, S, uv, z, t, tz, o.fg); o.inf = !(z < 1e30f);
        o.u = uv.x; o.v = uv.y; o.z = tz; o.x = roundf(t.x * sw * 256.0f) / 256.0f; o.y = roundf(t.y * sh * 256.0f) / 256.0f; /* the rasteriser's 8-bit sub-pixel snap (D3D) */ const float dz = o.inf ? 0.9999f : std::min(tz / (tz + 1.0f), 0.9998f);
        o.priority=traversal && !o.fg && z<.42f;
        o.key = (o.fg || o.priority) ? 0.5f * dz : 0.5f + 0.5f * dz; }
    float nomA = ((float)sw / S.dw) * ((float)sh / S.dh) * g * g * 0.5f;   // a triangle's nominal area in seed texels
    bool validateDetail=false;
    auto tri = [&](const V &a, const V &b, const V &c) {
        if (!a.ok || !b.ok || !c.ok) return; const float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y); if (fabsf(area) < 1e-9f) return;
        const bool sheet = fabsf(area) > cfg.sheetArea * nomA || (a.inf != b.inf) || (a.inf != c.inf); const bool fg = (a.fg + b.fg + c.fg) >= 2;
        const bool priority=fg || (a.priority+b.priority+c.priority)>=2;
        const int x0 = std::max(0, (int)floorf(std::min({a.x, b.x, c.x}))), x1 = std::min(sw - 1, (int)ceilf(std::max({a.x, b.x, c.x})));
        const int y0 = std::max(0, (int)floorf(std::min({a.y, b.y, c.y}))), y1 = std::min(sh - 1, (int)ceilf(std::max({a.y, b.y, c.y}))); if (x0 > x1 || y0 > y1) return;
        if ((size_t)(x1 - x0 + 1) * (y1 - y0 + 1) > (size_t)sw * sh / 4) return;   // a sheet across the whole view (a vertex near the camera plane)
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) { const float px = x + 0.5f, py = y + 0.5f;
            const float w0 = ((b.x - px) * (c.y - py) - (c.x - px) * (b.y - py)) / area, w1 = ((c.x - px) * (a.y - py) - (a.x - px) * (c.y - py)) / area, w2 = 1.0f - w0 - w1;
            auto inE = [&](float w, const V &p, const V &q) { if (w > 0.0f) return true; if (w < 0.0f) return false; const float ex = q.x - p.x, ey = q.y - p.y; return area > 0.0f ? ((ey == 0.0f && ex < 0.0f) || ey > 0.0f) : ((ey == 0.0f && ex > 0.0f) || ey < 0.0f); };   // D3D's top-left rule
            if (!inE(w0, b, c) || !inE(w1, c, a) || !inE(w2, a, b)) continue;
            const float key = priority ? std::min(0.5f, w0 * a.key + w1 * b.key + w2 * c.key) : std::max(0.5f, w0 * a.key + w1 * b.key + w2 * c.key); Seed &s = M[(size_t)y * sw + x]; if (!(key < s.key)) continue;
            if(validateDetail){f2 uv{w0*a.u+w1*b.u+w2*c.u,w0*a.v+w1*b.v+w2*c.v},target;float tz;float z=zOf(S,S.dx(uv.x),S.dy(uv.y));if(!mapTo(k,S,uv,z,target,tz))continue;float ex=target.x*sw-px,ey=target.y*sh-py;if(ex*ex+ey*ey>0.5625f)continue;}
            s.key = key; s.u = w0 * a.u + w1 * b.u + w2 * c.u; s.v = w0 * a.v + w1 * b.v + w2 * c.v; s.z = (a.inf || b.inf || c.inf) ? INFINITY : w0 * a.z + w1 * b.z + w2 * c.z; s.ok = 1; s.sheet = sheet; s.fg = fg; } };
    if (cfg.grid == 3) {   // 0.18.74 owner B: the mixed mesh (GPU: xrafw3.inc r3fgCell) - vs is grid 2 here (g = 3 -> built below at 2); a 4-cell whose nine grid-2 points hold a foreground
        // point is drawn at 2, every other at 4 plus validated detail on world edges (its corners are grid-2 vertices 2 apart; the GPU's coarse pass first, then the fine one - the key decides, order-free)
        auto at = [&](int i, int j) -> const V & { return vs[(size_t)std::min(j, gh - 1) * gw + std::min(i, gw - 1)]; };
        const int gw4 = (S.dw + 3) / 4 + 1, gh4 = (S.dh + 3) / 4 + 1; std::vector<uint8_t> fc((size_t)gw4 * gh4, 0);
        for (int pj = 0; pj + 1 < gh4; pj++) for (int pi = 0; pi + 1 < gw4; pi++) { bool f=false;float lo=INFINITY,hi=0;
            for (int y = 0; y < 3; y++) for (int x = 0; x < 3; x++) {
                f = f || at(2 * pi + x, 2 * pj + y).fg;
                float z=zOf(S,std::min(pi*4+x*2,S.dw-1),std::min(pj*4+y*2,S.dh-1));
                lo=std::min(lo,z);hi=std::max(hi,z);
            }
            bool world=cfg.enabled(afw_live::WorldDetailSeeds) && cfg.worldEdges && hi>lo*1.05f+0.01f;
            fc[(size_t)pj * gw4 + pi] = f ? 1 : world ? 2 : 0; }
        const float nom2 = nomA; nomA = nom2 * 4.0f;   // the coarse triangles' nominal area (grid 4)
        for (int pj = 0; pj + 1 < gh4; pj++) for (int pi = 0; pi + 1 < gw4; pi++) if (fc[(size_t)pj * gw4 + pi]!=1) { const V &p00 = at(2 * pi, 2 * pj), &p10 = at(2 * pi + 2, 2 * pj), &p01 = at(2 * pi, 2 * pj + 2), &p11 = at(2 * pi + 2, 2 * pj + 2); tri(p00, p10, p11); tri(p00, p11, p01); st.cells4++; }
        nomA = nom2;
        for (int j = 0; j + 1 < gh; j++) for (int i = 0; i + 1 < gw; i++) if (fc[(size_t)std::min(j / 2, gh4 - 2) * gw4 + std::min(i / 2, gw4 - 2)] && j / 2 < gh4 - 1 && i / 2 < gw4 - 1) { validateDetail=fc[(size_t)(j/2)*gw4+i/2]==2; const V &p00 = vs[(size_t)j * gw + i], &p10 = vs[(size_t)j * gw + i + 1], &p01 = vs[(size_t)(j + 1) * gw + i], &p11 = vs[(size_t)(j + 1) * gw + i + 1]; tri(p00, p10, p11); tri(p00, p11, p01); st.cells2++; } }
    else
    for (int j = 0; j + 1 < gh; j++) for (int i = 0; i + 1 < gw; i++) { const V &p00 = vs[(size_t)j * gw + i], &p10 = vs[(size_t)j * gw + i + 1], &p01 = vs[(size_t)(j + 1) * gw + i], &p11 = vs[(size_t)(j + 1) * gw + i + 1]; tri(p00, p10, p11); tri(p00, p11, p01); }
    for (const Seed &s : M) if (s.ok) { st.seeds[si]++; if (s.sheet) st.sheetSeeds++; } }
// Refine a seed. Output source UV, target distance, pixel error and ownership.
struct Cand { bool have = false, ok = false, fg = false; f2 su{0, 0}, colorUV{0, 0}; float tz = INFINITY, err = 1e9f, sz = INFINITY; bool coverage=false, fineTile=false; };
// Color-only mirror of r3light. Fresh visibility, classification and
// destination depth survive even when the held eye supplies the lighting.
static bool lighting(const K& k,const SrcCam& F,const SrcCam& H,const Cand& f,
                     const afw_surface::Pair& pair,bool still,bool trackedStill,f2& uv,float& strength) {
    uv={};strength=1;
    if(!f.ok || f.err>1.45f || f.sz>1.65f || f.sz<.025f || (f.fg && still))return false;
    const f3 p=pos(k,CA_)+rotR(k,CA_,ray(k,CA_,f.su))*f.sz;
    const u32 tag=F.s->d.bits(clampi(F.dx(f.su.x),0,F.dw-1),clampi(F.dy(f.su.y),0,F.dh-1));
    const bool moving=(tag&16u)!=0,steel=!f.fg,cover=k.prm2(3)>0;
    auto xyz=[](const float* v){return f3{v[0],v[1],v[2]};};
    auto link=[&](const float* a,const float* b) {
        const f3 r=xyz(b)-xyz(a),v=p-xyz(a);
        const float s=dot3(v,r)/std::max(dot3(r,r),1e-8f);
        const f3 d=p-(xyz(a)+r*sat(s));
        return f2{sqrtf(dot3(d,d)),s};
    };
    const auto* j=pair.j;
    if(steel) {
        if(!j[3].f[3])return false;
        const f2 t=link(j[3].f,pair.tip);
        if((cover && (tag&15u)>3u) || t.x>(trackedStill?.035f:.045f) || t.y<.045f || t.y>1.06f)return false;
    } else if(!(tag&32u) || (cover && (tag&15u)>(moving?1u:0u)))return false;

    auto smooth=[](float low,float high,float x) {
        const float s=sat((x-low)/(high-low));
        return s*s*(3.f-2.f*s);
    };
    f3 old=p;
    bool cloth=false,tuft=false,sleeve=false;
    if(moving || steel) {
        int i=3;
        if(!steel) {
            const f2 l=j[0].f[3] && j[4].f[3] ? link(j[0].f,j[4].f):f2{2,0};
            const f2 r=j[1].f[3] && j[5].f[3] ? link(j[1].f,j[5].f):f2{2,0};
            if(std::min(l.x,r.x)<.15f) {
                if(fabsf(l.x-r.x)<.04f)return false;
                i=(l.x<r.x?0:1)+((l.x<r.x?l.y:r.y)<.16f?0:4);
            } else {
                const f3 d=p-xyz(j[2].f);
                if(!j[2].f[3] || sqrtf(dot3(d,d))>.36f)return false;
                i=2;
                const f3 motion=xyz(j[2].h)-xyz(j[2].f),axis=xyz(j[2].q);
                cloth=d.y>=0.f && d.x*d.x+d.z*d.z<.24f*.24f &&
                    k.P(CD_)[10]>=.42f && f.sz<.45f && std::min(l.x,r.x)>.19f &&
                    j[0].f[3]*j[1].f[3]*j[4].f[3]*j[5].f[3]>0 && j[0].h[3]>0 && j[0].h[3]<=50 &&
                    dot3(motion,motion)<.012f*.012f && dot3(axis,axis)<.000016f;
                tuft=cloth && f.sz>.105f && f.sz<.235f && p.y>j[2].f[1]+.18f &&
                     d.x*d.x+d.z*d.z<.18f*.18f &&
                     dot3(motion,motion)>1.6e-9f*j[0].h[3]*j[0].h[3];
            }
        }
        const f3 axis=xyz(j[i].q);
        const float turn=dot3(axis,axis);
        if(steel)strength=.875f+(still?.125f*(1.f-smooth(.000001f,.00001f,turn)):0.f)-.40f*smooth(.0004f,.01f,turn);
        else {
            if(turn>=.0016f)return false;
            strength=1.f-smooth(.00072f,.0016f,turn);
        }
        old=xyz(j[i].h)+qrotS(j[i].q,p-xyz(j[i].f));
        // A moving sleeve can carry the low bit of haze in either eye.
        // Constrain the relaxation to a tracked wrist or forearm.
        sleeve=!steel && i!=2 && cover && j[0].h[3]>0 && j[0].h[3]<=50 &&
               turn<.00006f && dot3(old-p,old-p)<.006f*.006f;
    }
    if((f.err>.35f && !tuft && !sleeve) || (!sleeve && !steel && (tag&15u)!=0u && cover))return false;
    const f3 v=rotT(k,CB_,old-pos(k,CB_));
    const float z=-v.z;
    if(!(z>=.025f))return false;
    uv=proj(k,CB_,v);
    const int x=H.dx(uv.x),y=H.dy(uv.y);
    if(x<1 || y<1 || x>=H.dw-1 || y>=H.dh-1)return false;
    const u32 h=H.s->d.bits(x,y);
    const float d=asF(h);
    if(!(d>1e-7f) || ((h^tag)&32u) || (steel && cover && (h&15u)>3u))return false;
    const bool mist=cover && ((h|tag)&15u)!=0u;
    const float residual=fabsf(d*z-H.nearM);
    const bool wide=residual>d*(.005f*z+.0005f);
    const bool retry=wide || f.err>.35f;
    sleeve=sleeve && (h&62u)==48u && residual<=d*(z*.016f+.0016f);
    if(!steel && mist && !sleeve)return false;
    if(retry && !sleeve && (!tuft || !(h&16u) || residual>d*.029f))return false;
    cloth=cloth && (h&16u)!=0u;
    bool rimBlend=false;
    if(!steel && moving) {
        rimBlend=residual>d*(.0035f*z+.00035f);
        if(!sleeve && !cloth && rimBlend)return false;
        const f3 before=rotT(k,CB_,p-pos(k,CB_));
        if(!(-before.z>=.025f))return false;
        const f2 previous=proj(k,CB_,before);
        const float sample=H.s->d.load(clampi(H.dx(previous.x),0,H.dw-1),clampi(H.dy(previous.y),0,H.dh-1));
        const float prior=fabsf(-sample*before.z-H.nearM);
        if(sample>0 && prior<sample*(.001f*z+.0001f) && residual*sample>prior*d) {
            if(!cloth && !sleeve)return false;
            rimBlend=true;
        }
    }
    if(trackedStill) {
        const f3 before=rotT(k,CB_,p-pos(k,CB_));
        if(!(-before.z>=.025f) || (h&16u))return false;
        const f2 previous=proj(k,CB_,before);
        const float dx=(previous.x-uv.x)*k.sz(0),dy=(previous.y-uv.y)*k.sz(1);
        const float shift2=dx*dx+dy*dy;
        if(shift2<=.0625f || shift2>81.f)return false;
        strength*=smooth(.0625f,1.44f,shift2)*(1.f-smooth(36.f,81.f,shift2));
    }
    const u32 ring[]={H.s->d.bits(x-1,y),H.s->d.bits(x+1,y),H.s->d.bits(x,y-1),H.s->d.bits(x,y+1)};
    if(trackedStill) {
        // Check the local reversed-Z plane beyond the footprint. A nearby
        // wall can agree at both depths while the attachment slides by.
        const int w=clampi((H.dw+32)/64,1,64);
        const int ox=x+w<H.dw?w:-w,oy=y+w<H.dh?w:-w;
        const float farX=H.s->d.load(clampi(x+ox,0,H.dw-1),y);
        const float farY=H.s->d.load(x,clampi(y+oy,0,H.dh-1));
        const float planeX=d+.5f*ox*(asF(ring[1])-asF(ring[0]));
        const float planeY=d+.5f*oy*(asF(ring[3])-asF(ring[2]));
        if(fabsf(farX-planeX)<=d*.001f && fabsf(farY-planeY)<=d*.001f)return false;
    }
    int ok=0;
    for(u32 r:ring) {
        if((r^tag)&32u)return false;
        const float a=asF(r);
        if(fabsf(a*z-H.nearM)<=a*(z*.016f+.0016f))++ok;
    }
    if(sleeve && (mist || rimBlend || retry || ok<4)) {
        if(ok>=3 && std::all_of(ring,ring+4,[](u32 r){return (r&62u)==48u;})) {
            strength=.8f;
            return true;
        }
        if(mist || rimBlend)return false;
    }
    if(tuft && cloth && ok>=(wide?4:2) &&
       std::all_of(ring,ring+4,[](u32 r){return (r&63u)==48u;})) {
        strength=(rimBlend || ok<4)?.8f:1.f;
        return true;
    }
    if(retry)return false;
    if(cloth && (rimBlend || ok<4))strength=.8f;
    return ok>=((steel || cloth)?3:4);
}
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
// Mirror r3ray. Positive view depth is -Z. The auxiliary CPU motion-vector
// experiment and the held grip use the forward model, which includes motion.
struct InverseRay {
    f3 origin,dir;
    f2 inf,scale;
    InverseRay(const K& k,int src,f2 t) {
        origin=rotT(k,src,pos(k,CD_)-pos(k,src));
        dir=rotT(k,src,rotR(k,CD_,ray(k,CD_,t)));
        const f3 safe={dir.x,dir.y,std::min(-1e-5f,dir.z)};
        inf=proj(k,src,safe);
        const float* T=k.P(src)+16;
        scale={(origin.x-dir.x*(origin.z/safe.z))/(T[1]-T[0]),
               (origin.y-dir.y*(origin.z/safe.z))/(T[3]-T[2])};
    }
    f2 uv(float z) const {return {inf.x+scale.x*(1.f/z),inf.y+scale.y*(1.f/z)};}
    float distance(float z) const {return (-z-origin.z)/dir.z;}
};
static inline bool inside(f2 uv){return uv.x>=0 && uv.x<1 && uv.y>=0 && uv.y<1;}
static Cand refine(const K &k, const SrcCam &S, f2 t, f2 s0, int W, int H, int steps, float tol,
                   float early=0.0f, uint64_t *nMaps=nullptr, bool edgeRefine=true, const InverseRay* cached=nullptr) {
    const InverseRay r=cached?*cached:InverseRay(k,S.c,t);
    Cand c; f2 s=s0;
    for(int i=0;i<=steps;i++) {
        const int sx=S.dx(s.x),sy=S.dy(s.y);
        const float z=zOf(S,sx,sy);
        const bool fg=fgOf(S,sx,sy);
        if(nMaps)(*nMaps)++;
        if(!S.mv && !(fg && S.g && S.g->mask) && r.dir.z<-1e-5f && edgeRefine && early>0) {
            const f2 uv=r.uv(z);
            const float distance=r.distance(z);
            if(distance>1e-5f && inside(uv) && S.dx(uv.x)==sx && S.dy(uv.y)==sy) {
                c.have=c.ok=true;c.fg=fg;c.su=c.colorUV=uv;
                c.tz=distance;c.sz=z;c.err=0;
                return c;
            }
            if(i<steps){s={sat(uv.x),sat(uv.y)};continue;}
        }
        f2 m;float tz;
        if(!mapTo(k,S,s,z,m,tz,fg))return c;
        const float ex=(t.x-m.x)*W,ey=(t.y-m.y)*H;
        c.have=true;c.fg=fg;c.tz=tz;c.sz=z;c.su=c.colorUV=s;
        c.err=sqrtf(ex*ex+ey*ey);c.ok=c.err<=tol;
        if(i==steps || (early>0 && c.err<=early))break;
        s={sat(s.x+(t.x-m.x)),sat(s.y+(t.y-m.y))};
    }
    return c;
}
// Mirror r3rawWorld. A projected foreground sheet can cover every
// row seed, even where the held image has clean background nearby.
static bool rawWorld(const K& k,const SrcCam& H,f2 t,f2& uv,float& depth,bool heldMoveBit) {
    const u32 fields=32u | (heldMoveBit?16u:0u) | (k.prm2(3)>0?15u:0u);
    const InverseRay r(k,H.c,t);
    if(r.dir.z>=-1e-5f || !inside(r.inf))return false;
    const int cx=int(floorf((r.inf.x+H.jitter.x)*H.dw+.5f));
    const int cy=int(floorf((r.inf.y+H.jitter.y)*H.dh+.5f));
    const bool horizontal=fabsf(r.scale.x)*k.sz(0)>=fabsf(r.scale.y)*k.sz(1);
    for(int offset:{0,8,-8,20,-20}) {
        const int x=cx+(horizontal?offset:0),y=cy+(horizontal?0:offset);
        if(x<1 || y<1 || x>=H.dw || y>=H.dh)continue;
        float d=0,lo=INFINITY;u32 flags=0;
        for(int j=y-1;j<=y;j++)for(int i=x-1;i<=x;i++) {
            const float v=H.s->d.load(i,j);
            flags|=asU(v);d=std::max(d,v);lo=std::min(lo,v);
        }
        if((flags&fields) || lo<d*.97f || d>H.nearM/.6f)continue;
        const float z=d>1e-7f?H.nearM/d:INFINITY;
        const f2 aim=r.uv(z);
        const float tz=r.distance(z);
        if(tz<=1e-5f || !inside(aim))continue;
        const float dx=x-(aim.x+H.jitter.x)*H.dw,dy=y-(aim.y+H.jitter.y)*H.dh;
        if(dx*dx+dy*dy>24*24)continue;
        const float block=H.s->d.load(clampi(H.dx(aim.x),0,H.dw-1),clampi(H.dy(aim.y),0,H.dh-1));
        if(!(asU(block)&fields) && fabsf(block-d)<=std::max(d*.03f,1e-7f))uv=aim;
        else if((asU(block)&32u) && block>d*1.05f) {
            uv={r.inf.x+float(x-cx)/H.dw,r.inf.y+float(y-cy)/H.dh};
        } else continue;
        depth=tz;return true;
    }
    return false;
}
// Mirror ps3's moving-world recovery. A blade may have moved away even
// when another blade still touches the stale test neighborhood. A fresh
// world sample normally has to project within four output pixels.
// Only a verified stale, finite world occlusion allows the bounded extension.
static bool revealedWorld(const K& k,const SrcCam& F,f2 t,float backing,f2& uv,float& depth,float staleZ=0.f,bool* localFill=nullptr) {
    if(localFill)*localFill=false;
    const bool wide=staleZ>0.f && localFill;
    const u32 fields=k.prm2(3)>0?(wide?62u:63u):48u;
    const InverseRay r(k,F.c,t);
    if(r.dir.z>=-1e-5f)return false;
    const f2 initial=r.uv(backing);
    const int cx=F.dx(initial.x),y=F.dy(initial.y);
    const float expected=F.nearM/backing;
    if(y<0 || y>=F.dh)return false;
    int reach=2;
    if(wide) {
        const float span=fabsf(r.scale.x*F.dw*(1.f/staleZ-1.f/backing));
        reach=(int)ceilf(std::clamp(span,2.f,11.f));
    }
    for(int j=0;j<=2*reach;j++) {
        const int x=cx+((1+j)/2)*((j&1)?1:-1);
        if(x<0 || x>=F.dw)continue;
        const float d=F.s->d.load(x,y);
        if((asU(d)&fields) || fabsf(d-expected)>std::max(expected*.03f,1e-7f))continue;
        const f2 aim{r.inf.x+r.scale.x*(d/F.nearM),r.inf.y+r.scale.y*(d/F.nearM)};
        const f2 at{F.ux(x),F.uy(y)};
        const float ex=(at.x-aim.x)*k.sz(0),ey=(at.y-aim.y)*k.sz(1);
        if(ex*ex+ey*ey>(wide?289.f:16.f) || !inside(aim))continue;
        uv=F.dx(aim.x)==x && F.dy(aim.y)==y?aim:at;
        depth=d>1e-7f?r.distance(F.nearM/d):INFINITY;
        if(depth>1e-5f) {
            if(localFill)*localFill=wide && (j>4 || ex*ex+ey*ey>16.f);
            return true;
        }
    }
    return false;
}
// Mirror r3bracket. Only fill an otherwise empty pixel. A reprojected
// farther segment must be independently visible on both sides, in the
// two eyes, while the fresh center itself is occluded.
static bool bracket(const K& k,const SrcCam& F,const SrcCam& H,const std::vector<Seed>& held,
                    int x,int y,f2 t,float nearDepth,f3& color,float& depth,f2 chosen[2]) {
    const int w=(int)k.sz(0),sh=(int)k.sz(1)/2,sw=w/2;
    for(int sg:{-1,1}) {
        const Seed& h=held[(size_t)clampi(y/2,0,sh-1)*sw+clampi(x/2+sg*2,0,sw-1)];
        const f2 source{h.u,h.v};
        if(!h.ok || !h.fg || h.sheet || h.z<=nearDepth*1.05f+.01f ||
           !std::isfinite(h.z) || !inside(source))continue;
        int sx=H.dx(h.u),sy=H.dy(h.v);
        if(sx+sg<0 || sx+sg>=H.dw)continue;
        const float dz=zOf(H,sx,sy);
        f2 projected;float tz;
        if(!fgOf(H,sx,sy) || !fgOf(H,sx+sg,sy) || fabsf(zOf(H,sx+sg,sy)-dz)>dz*.015f+.002f ||
           !mapTo(k,H,source,dz,projected,tz,true) || fabsf(tz-h.z)>tz*.015f+.002f)continue;
        const float dx=(projected.x-t.x)*w;
        if(dx*sg<1 || dx*sg>5 || fabsf(projected.y-t.y)*k.sz(1)>1)continue;
        auto fresh=[&](f2 p,f2& q,float& z) {
            const f3 world=pos(k,CD_)+rotR(k,CD_,ray(k,CD_,p))*tz;
            return mapToCam(k,world,CA_,q,z) && inside(q);
        };
        f2 q;float mz;
        if(!fresh(t,q,mz))continue;
        sx=F.dx(q.x);sy=F.dy(q.y);
        if(!fgOf(F,sx,sy) || zOf(F,sx,sy)*1.05f+.01f>=mz)continue;
        const f2 opposite{t.x-sg*4.f/w,t.y};
        if(!inside(opposite) || !fresh(opposite,q,mz))continue;
        sx=F.dx(q.x);sy=F.dy(q.y);
        if(sx-sg<0 || sx-sg>=F.dw || !fgOf(F,sx,sy) || !fgOf(F,sx-sg,sy) ||
           std::max(fabsf(zOf(F,sx,sy)-mz),fabsf(zOf(F,sx-sg,sy)-mz))>mz*.015f+.002f)continue;
        const f3 a=F.s->c.sample(q),b=H.s->c.sample(source);
        if(dot3(a-b,a-b)>.16f)continue;
        color=a+(b-a)*(4.f/(4.f+fabsf(dx)));depth=tz;
        chosen[0]=q;chosen[1]=source;
        return true;
    }
    return false;
}
static inline float squared(f3 p){return p.x*p.x+p.y*p.y+p.z*p.z;}
static inline f3 xyz(const float *p){return {p[0],p[1],p[2]};}
static inline u32 sourceBits(const SrcCam& s,f2 uv){
    return s.s->d.bits(clampi(s.dx(uv.x),0,s.dw-1),clampi(s.dy(uv.y),0,s.dh-1));
}
// Mirror r3nearGap. Recover a true foreground hole by rotation only.
// Require a short same-eye interval, two near masks and coherent depth.
static bool nearGap(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                    f2 t,f2& uv,float& z) {
    float dr=0;
    for(int i=4;i<=12;i+=4)dr+=squared(xyz(k.P(CD_)+i)-xyz(k.P(CB_)+i));
    if(!(cfg.surfaceAgeMs>0 && cfg.surfaceAgeMs<=50 &&
         squared(pos(k,CD_)-pos(k,CB_))<=.004f*.004f && dr<.00060922f))return false;
    const InverseRay a(k,CA_,t),b(k,CB_,t);
    if(!(a.dir.z<-.00001f && b.dir.z<-.00001f && inside(a.inf) && inside(b.inf)))return false;
    const int ax=F.dx(a.inf.x),ay=F.dy(a.inf.y),bx=H.dx(b.inf.x),by=H.dy(b.inf.y);
    if(ax<0 || ay<0 || ax>=F.dw || ay>=F.dh ||
       bx<1 || by<1 || bx>=H.dw-1 || by>=H.dh-1)return false;
    const u32 mask=k.prm2(3)>0?47u:32u;
    const float da=F.s->d.load(ax,ay),db=H.s->d.load(bx,by);
    if((asU(da)&mask)!=32u || (asU(db)&mask)!=32u || !(da>0 && db>0))return false;
    const float za=F.nearM/da,zb=H.nearM/db;
    // At the near plane a much closer old layer can be cloth that
    // has already left this ray. A farther fresh mask vetoes it.
    if(!(za>=.09999f && za<.18f && zb>=.09999f && zb<.18f && za<1.4f*zb))return false;
    int count=0;
    for(int i:{0,2,4,6}){
        const auto side=adir(i);
        const float d=H.s->d.load(bx+side.x,by+side.y);
        if((asU(d)&mask)==32u && fabsf(zb*d-H.nearM)<.005f*d)++count;
    }
    z=b.distance(zb);uv=b.inf;
    return count>=3 && z>=std::max(.09999f,k.dPw()) && z<.18f;
}
// A moving, untracked attachment can hide the same background in both
// sources. The ordinary row may contain nothing except unmarked fragments
// from that same moving surface. Require a new, coherent, unobstructed patch
// of world at its old position, with a near moving foreground closing the ray.
static bool uncoverArm(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                       f2 t,const Cand& h,int& bs,f2& bu,float& bz) {
    if(bs<0 || bz>=cfg.bandM || !h.ok || !h.fg || h.err>=.5f || (H.g && H.g->mask) ||
        (cfg.ownership&8u) ||
        h.sz>=cfg.bandM || !F.hero || !H.hero || !cfg.heldMoveBit || k.prm3(2)<=.5f ||
        !cfg.enabled(afw_live::MovingWorld) || (sourceBits(H,h.su)&48u)!=48u)return false;
    if((sourceBits(bs?H:F,bu)&48u)!=16u)return false;
    InverseRay a(k,CA_,t);
    const float z=-a.origin.z-a.dir.z*h.tz;
    if(z<=.001f || a.dir.z>=-.00001f)return false;
    const f2 uv=a.uv(z);
    if(uv.x<=.001f || uv.y<=.001f || uv.x>=.999f || uv.y>=.999f)return false;
    const float d=asF(sourceBits(F,uv));
    if(d<=F.nearM/128.f || d>=F.nearM/1.65f)return false;
    const u32 fields=k.prm2(3)>0?60u:48u;
    if(asU(d)&fields)return false;
    const int x=F.dx(uv.x),y=F.dy(uv.y);
    for(int t0:{-1,1})for(int axis=0;axis<2;axis++) {
        const float p=F.s->d.load(clampi(x+(axis?t0:0),0,F.dw-1),clampi(y+(axis?0:t0),0,F.dh-1));
        if((asU(p)&fields) || fabsf(p-d)>.08f*d)return false;
    }
    const float dep=F.nearM/d;
    const f2 expected=a.uv(dep);
    if(!inside(expected) || expected.x==0 || expected.y==0)return false;
    const u32 block=sourceBits(F,expected);
    if((block&48u)!=48u || !(asF(block)*(-a.origin.z-a.dir.z*bz)>F.nearM))return false;
    const float dest=a.distance(dep);
    if(!(dest>1.65f))return false;
    bs=0;bu=uv;bz=dest;
    return true;
}

// Mirror r3nearCover. The held ray proposes a nearer moving
// surface. Only fresh agreement at that disparity can supply color.
static inline bool nearCover(const K& k,const SrcCam& F,const SrcCam& H,
                             f2 t,float current,f2& uv,float& z,bool settled=false) {
    InverseRay r(k,CB_,t);
    if(r.dir.z>=-1e-5f)return false;
    float h=-r.origin.z-r.dir.z*current;
    if(h<.025f)return false;
    f2 u=r.uv(h);
    // Both source views must corroborate one motion class and depth.
    const bool stable=settled && squared(pos(k,CB_)-pos(k,CD_))<.001f*.001f;
    u32 flags=16u;
    for(int j=0;j<2;++j) {
        if(!inside(u))return false;
        const auto m=sourceBits(H,u);
        const float d=asF(m);
        if(j==0 && stable && (m&48u)==0u)flags=0u;
        if((m&48u)!=flags || d<=H.nearM/.28f || (k.prm2(3)>0 && (m&15u)>6u))return false;
        h=H.nearM/d;
        z=r.distance(h);
        if(z<.045f || z+.04f>=current)return false;
        u=r.uv(h);
    }
    const f3 p=pos(k,CD_)+rotR(k,CD_,ray(k,CD_,t))*z;
    float a;
    if(!mapToCam(k,p,CA_,uv,a) || !inside(uv))return false;
    const auto m=sourceBits(F,uv);
    const float d=asF(m);
    return (m&48u)==flags && (k.prm2(3)<=0 || (m&15u)<=6u) && fabsf(a*d-F.nearM)<=d*(a*.01f+.002f);
}
// Mirror r3plate. Verify the alternate surface independently in the
// opposite eye, including both the immediate samples and an outer ring.
static bool plate(const K& k,const SrcCam& F,const SrcCam& H,f3 P,int x,int y,float held,bool turning,f2 heldUV,bool smallTurn,bool& textureOnly) {
    f2 u;float z;textureOnly=false;
    if(!mapToCam(k,P,CA_,u,z)||u.x<=0||u.y<=0||u.x>=1||u.y>=1)return false;
    int ax=F.dx(u.x),ay=F.dy(u.y);
    if(ax<1||ay<1||ax>=F.dw-1||ay>=F.dh-1||x<4||y<4||x>=H.dw-4||y>=H.dh-4)return false;
    float ref=F.s->d.load(ax,ay);
    u32 keep=k.prm2(3)>0?63u:48u;
    if(turning){
        textureOnly=((asU(ref)^asU(held))&16u)!=0u;
        keep&=~16u;
    }
    if((asU(ref)&keep)!=32u||fabsf(ref*z-F.nearM)>.015f*F.nearM+.002f*ref)return false;
    for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){
        float center=H.s->d.load(x+i,y+j),outer=H.s->d.load(x+4*i,y+4*j),fresh=F.s->d.load(ax+i,ay+j);
        u32 flags=(asU(center)^32u)|(asU(outer)^32u)|(asU(fresh)^32u);
        if((flags&keep)||std::max(fabsf(center-held),fabsf(outer-held))>.03f*held||fabsf(fresh-ref)>.03f*ref)return false;
    }
    if(textureOnly && smallTurn){
        f2 back;float priorZ;
        f3 seen=pos(k,CA_)+(P-pos(k,CA_))*(F.nearM/(ref*z));
        if(mapToCam(k,seen,CB_,back,priorZ)){
            const float dx=(back.x-heldUV.x)*H.dw,dy=(back.y-heldUV.y)*H.dh;
            if(dx*dx+dy*dy<=1.f)textureOnly=false;
        }
    }
    return true;
}
// Mirror r3movingCrossing. Project the near hit into the older view.
// The 4 mm search grid covers a moving sheet even across uneven ticks.
static bool crossing(const K& k,const SrcCam& H,f3 front,float age) {
    f2 u;float z;
    if(!mapToCam(k,front,CB_,u,z)||u.x<=0||u.y<=0||u.x>=1||u.y>=1)return true;
    const int x=H.dx(u.x),y=H.dy(u.y);
    const float* v=k.P(CB_)+16;
    const f3 p=rotT(k,CB_,front-pos(k,CB_));
    const float dx=H.dw/((v[1]-v[0])*z),dy=H.dh/((v[2]-v[3])*z);
    const float rx=std::max(4.f,(.274f+.04f*fabsf(p.x/z))*age+187.5f/dx);
    const float ry=std::max(4.f,(.274f+.04f*fabsf(p.y/z))*age+187.5f/dy);
    if(rx>13.f || ry>13.f)return true;
    const int rw=int(ceilf(rx)),rh=int(ceilf(ry));
    const float sx=dx*.004f,sy=dy*.004f;
    const float onset=.00018f*age+.0008f;
    const float travel=.00105f*age+.005657f+sqrtf(1.f/(dx*dx)+1.f/(dy*dy));
    for(int j=-rh;j<=rh;++j)for(int i=-rw;i<=rw;++i){
        int ix=int(std::nearbyint(std::clamp(float(i),-rx,rx)*sx));
        int iy=int(std::nearbyint(std::clamp(float(j),-ry,ry)*sy));
        float d=H.s->d.load(clampi(x+ix,0,H.dw-1),clampi(y+iy,0,H.dh-1));
        u32 bits=asU(d)&48u;
        if((bits&32u) && (bits==48u ? fabsf(d*z-H.nearM)<.075f*H.nearM+.0015f*d :
                                      fabsf(d*z-H.nearM)<.002f*H.nearM+onset*d)){
            if(bits==48u || std::max(abs(i),abs(j))<=4)return true;
            const f2 uvH{H.ux(clampi(x+ix,0,H.dw-1)),H.uy(clampi(y+iy,0,H.dh-1))};
            const f3 b=ray(k,CB_,uvH)*H.nearM-p*d;
            const float range=travel*d;
            if(b.x*b.x+b.y*b.y<=range*range)return true;
        }
    }
    return false;
}
// Require the near garment to be visible in both frames at paired
// positions just beyond the overlap.
static bool foldSupport(const K& k,const SrcCam& F,const SrcCam& H,const Cand& f,
                        const afw_surface::Joint& chest) {
    const float* a=k.P(CA_)+16;
    const f2 meters={(f.su.x<.5f?1.f:-1.f)/(a[1]-a[0])/f.sz,1.f/(a[2]-a[3])/f.sz};
    const f2 taps[]={{0,.024f},{.016f,.036f},{.008f,.024f},{0,.036f},{.024f,.024f}};
    const u32 mask=k.prm2(3)>0?47u:32u;
    int needed=2;
    for(auto m:taps) {
        const f2 u{f.su.x+m.x*meters.x,f.su.y+m.y*meters.y};
        if(u.x<=0 || u.x>=1 || u.y<=0 || u.y>=1)continue;
        const u32 raw=sourceBits(F,u);
        const float d=asF(raw);
        if((raw&mask)!=32u || fabsf(f.sz*d-F.nearM)>.006f*d)continue;
        const f3 p=pos(k,CA_)+rotR(k,CA_,ray(k,CA_,u))*(F.nearM/d);
        const f3 before=xyz(chest.h)+qrotS(chest.q,p-xyz(chest.f));
        const f3 v=rotT(k,CB_,before-pos(k,CB_));
        if(-v.z<H.nearM)continue;
        const f2 h=proj(k,CB_,v);
        if(h.x<=0 || h.x>=1 || h.y<=0 || h.y>=1)continue;
        const u32 held=sourceBits(H,h);
        const float old=asF(held);
        if((held&mask)==32u && fabsf(old*v.z+H.nearM)<old*.00030f && --needed==0)return true;
    }
    return false;
}
// Mirror r3body. Resolve a second, ungripped held ray at the chest.
// This path takes its color directly from the matched original eye.
static bool body(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,f2 t,
                 const Cand& f,float& gapZ,f2& uv,float& z,bool& fg,bool* fringe=nullptr) {
    gapZ=0;
    if(fringe)*fringe=false;
    if(!(cfg.ownership&4u) || k.P(CD_)[10]<.42f ||
       squared(pos(k,CB_)-pos(k,CD_))>.004f*.004f)return false;
    const f3 dir=rotR(k,CD_,ray(k,CD_,t));
    if(dir.y>=-.28f)return false;
    const InverseRay r(k,CB_,t);
    auto in=[](f2 u){return u.x>0 && u.y>0 && u.x<1 && u.y<1;};
    if(r.dir.z>=-1e-5f)return false;
    auto depth=[&](f2 q){return H.s->d.load(clampi(H.dx(q.x),0,H.dw-1),clampi(H.dy(q.y),0,H.dh-1));};
    auto at=[&](float d){const float w=d/H.nearM;return f2{r.inf.x+r.scale.x*w,r.inf.y+r.scale.y*w};};
    const f2 q=at(depth(r.inf));
    const float d=depth(q);
    if(!(d>1e-7f))return false;
    uv=at(d);
    const bool exact=in(r.inf) && in(uv) && H.dx(uv.x)==H.dx(q.x) && H.dy(uv.y)==H.dy(q.y);
    z=r.distance(H.nearM/d);
    if(z<=1e-5f)return false;
    fg=(asU(d)&32u)!=0u;
    if(f.ok && !f.fg && f.tz*1.05f+.01f<z)return false;
    const u32 bits=asU(d)|(f.have?sourceBits(F,f.su):0u);
    if(k.prm2(3)>0 && (bits&15u))return false;
    const bool motion=(bits&16u)!=0;
    const GripT& g=*H.g;
    const f3 oldL=xyz(g.a[0]),oldR=xyz(g.a[1]),newL=xyz(g.b[0]),newR=xyz(g.b[1]);
    const float distance2=std::max(squared(newL-oldL),squared(newR-oldR));
    const f3 pair=qrotS(g.q[0],oldR-oldL)-(newR-newL);
    float dot=0;
    for(int j=0;j<4;j++)dot+=g.q[0][j]*g.q[1][j];
    const bool together=squared(pair)<.0005f*.0005f && fabsf(dot)>.999999f && distance2<.012f*.012f;
    const bool settled=together && cfg.handsStill && distance2<.0005f*.0005f &&
                       squared(pos(k,CB_)-pos(k,CD_))<.001f*.001f;
    const f3 p=pos(k,CD_)+dir*z,local=p-(pos(k,CA_)+pos(k,CD_))*.5f;
    const bool close=local.y<-.055f && local.y>-.55f &&
                     local.x*local.x+local.z*local.z<.31f*.31f &&
                     std::min(squared(p-newL),squared(p-newR))>.26f*.26f;
    const bool timed=(cfg.ownership&8u) && cfg.surfaceAgeMs>0 && cfg.surfaceAgeMs<=34.f;
    // A fine clothing edge may carry the floor depth on either eye.
    // Reserve the ungripped held color only. Keep the normal depth winner.
    if(fringe && timed && exact && z>.8f && (!f.ok || f.tz>.8f) && (fg || (f.ok && f.fg)) && !motion) {
        const f3 l0=newL-pos(k,CD_),r0=newR-pos(k,CD_);
        const float d2=squared(dir);
        const f3 la=l0-dir*std::clamp(dot3(l0,dir)/d2,.06f,.46f);
        const f3 ra=r0-dir*std::clamp(dot3(r0,dir)/d2,.06f,.46f);
        const f3 p0=pos(k,CD_)+dir*.22f;
        *fringe=std::min(squared(la),squared(ra))>.14f*.14f &&
            (!cfg.material || !cfg.material->j[2].f[3] || sqrtf(squared(p0-xyz(cfg.material->j[2].f)))<=.41f);
    }
    // Small tracked collar motion can move a highlight over several
    // pixels. Defer the color decision until ordinary depth ownership.
    if(fringe && exact && fg && close && z<.26f && together && (cfg.handsStill || squared(pair)<.0001f*.0001f) &&
       squared(xyz(g.q[0]))<.000001f && distance2<.004f*.004f &&
       squared(pos(k,CB_)-pos(k,CD_))>.0001f*.0001f &&
       timed && cfg.material && cfg.material->j[2].f[3]!=0 &&
       squared(p-xyz(cfg.material->j[2].f))<.36f*.36f &&
       f.ok && f.fg && (sourceBits(F,f.su)&asU(d)&16u) && f.tz>z-.036f && f.tz<z-.010f && f.tz<k.dPw()+.055f && fabsf(ray(k,CA_,f.su).x)>.86f) {
        const auto& chest=cfg.material->j[2];
        const f3 fp=pos(k,CD_)+dir*f.tz;
        const f3 old=xyz(chest.h)+qrotS(chest.q,p-xyz(chest.f));
        const f3 v=rotT(k,CB_,old-pos(k,CB_));
        const f2 aim=proj(k,CB_,v);
        const int x=H.dx(aim.x),y=H.dy(aim.y);
        const float sampleD=asF(sourceBits(H,aim));
        const float dx=(aim.x-uv.x)*H.dw,dy=(aim.y-uv.y)*H.dh;
        const float travel2=squared(old-p);
        if(-v.z>.05f && x>=1 && y>=1 && x<H.dw-1 && y<H.dh-1 &&
           travel2<.004f*.004f && travel2>.0004f*.0004f && dx*dx+dy*dy>.25f &&
           std::min(squared(fp-newL),squared(fp-newR))>.26f*.26f &&
           fabsf(v.z*sampleD+H.nearM)<sampleD*(.005f*z+.0005f) &&
           (asU(sampleD)&(k.prm2(3)>0?47u:32u))==32u) {
            const float side=f.su.x<.5f?1.f:-1.f;
            const float shift=side/((k.P(CA_)[17]-k.P(CA_)[16])*f.sz);
            auto probe=[&](float x){return asF(sourceBits(F,{f.su.x+x*shift,f.su.y}));};
            const float a0=probe(.009f),a1=probe(.009f*2),a2=probe(.009f*3);
            const float minimum=std::min(a0,std::min(a1,a2));
            if((asU(a0)&asU(a1)&asU(a2)&32u) && minimum*(z-.004f)>F.nearM &&
               std::max(a0,std::max(a1,a2))-minimum>.004f*a0 &&
               fabsf(a0*f.sz-F.nearM)<a0*.005f && fabsf(a1*f.sz-F.nearM)<a1*.009f &&
               fabsf(a2*f.sz-F.nearM)<a2*.012f) {
                const f3 center=xyz(chest.h)+qrotS(chest.q,fp-xyz(chest.f));
                const f3 b=rotT(k,CB_,center-pos(k,CB_));
                const f2 mid=proj(k,CB_,b);
                const float per=side/((k.P(CB_)[17]-k.P(CB_)[16])*-b.z);
                auto at=[&](float dx){return asF(sourceBits(H,{mid.x+dx*per,mid.y}));};
                const float c0=at(-.013f),c1=at(.013f),c2=at(.026f),c3=at(.040f);
                if((asU(c0)&asU(c1)&asU(c2)&32u) &&
                   std::max(c0,std::max(c1,c2))*(-b.z+.006f)<H.nearM &&
                   c3*(-b.z+.004f)<H.nearM && fp.y-chest.f[1]>.20f &&
                   fp.y-chest.f[1]<.36f && f.su.y>.69f && foldSupport(k,F,H,f,chest)) {
                    *fringe=true;uv=aim;
                }
            }
        }
    }
    const bool rotated=squared(xyz(k.P(CB_)+12)-xyz(k.P(CD_)+12))>=.000004f;
    const bool turning=together && squared(xyz(g.q[0]))>=.000001f && rotated;
    if(motion && f.ok && f.fg){
        if(!timed)return false;
        if(fabsf(ray(k,CA_,f.su).x)<1.f || f.err>.25f)return false;
        if(turning && (z>.24f || std::min(squared(p-newL),squared(p-newR))<.35f*.35f))return false;
        if((!settled && !turning)||!fg||!exact||!close||(!turning&&(asU(d)&16u))||f.tz*1.05f+.01f>=z)return false;
        const f3 fp=pos(k,CD_)+dir*f.tz;
        if(std::min(squared(fp-newL),squared(fp-newR))<(turning?.35f*.35f:.26f*.26f))return false;
        bool textureOnly;
        const bool smallTurn=!(asU(d)&16u) && distance2<=.004f*.004f && cfg.surfaceAgeMs<=17.f;
        if(!plate(k,F,H,p,H.dx(q.x),H.dy(q.y),d,turning,uv,smallTurn,textureOnly)||crossing(k,H,fp,cfg.surfaceAgeMs))return false;
        if(textureOnly)z=f.tz;
        return true;
    }
    if(motion && !turning)return false;
    if(timed && !f.ok && !close && fg && exact && together && local.y<-.055f && local.y>-.55f &&
       local.x*local.x+local.z*local.z<.33f*.33f && std::min(squared(p-newL),squared(p-newR))>.26f*.26f && rotated){
        f2 af;float az;
        if(mapToCam(k,p,CA_,af,az)&&(af.x<0||af.x>=1||af.y<0||af.y>=1))gapZ=z;
    }
    if(!f.ok && fg!=exact && together && close && z>.06f && z<.58f &&
       fabsf(q.x-uv.x)*k.sz(0)<=2 && fabsf(q.y-uv.y)*k.sz(1)<=2) {
        const f2 bounded={std::clamp(uv.x,0.f,1.f),std::clamp(uv.y,0.f,1.f)};
        if(fabsf(uv.x-bounded.x)*k.sz(0)<=std::min(40.f,k.sz(0)*.017f) &&
           fabsf(uv.y-bounded.y)*k.sz(1)<=std::min(40.f,k.sz(1)*.017f)) {
            const int x=clampi(H.dx(q.x),0,H.dw-1),y=clampi(H.dy(q.y),0,H.dh-1);
            auto offset=[&](int i,int j){return H.s->d.load(clampi(x+i,0,H.dw-1),clampi(y+j,0,H.dh-1));};
            const bool marker=fg || ((asU(offset(1,0))|asU(offset(-1,0))|asU(offset(0,1))|asU(offset(0,-1)))&32u);
            f2 af;float az;
            if(marker && mapToCam(k,p,CA_,af,az)) {
                const u32 mask=k.prm2(3)>0?47u:32u;
                bool valid=fg;
                if(in(af)) {
                    const float ad=F.s->d.load(clampi(F.dx(af.x),0,F.dw-1),clampi(F.dy(af.y),0,F.dh-1));
                    valid=ad>1e-7f && (asU(ad)&mask)==32u;
                    if(valid) {
                        const f3 fresh=pos(k,CA_)+(p-pos(k,CA_))*(F.nearM/(ad*az));
                        if(std::min(squared(fresh-newL),squared(fresh-newR))<.22f*.22f ||
                           az*ad>1.05f*F.nearM+.01f*ad)valid=false;
                    }
                }
                const bool clipped=uv.x<0 || uv.y<0 || uv.x>=1 || uv.y>=1;
                if(valid && !clipped && !exact) {
                    const float center=depth(uv);
                    valid=(asU(center)&mask)==32u && fabsf(center-d)<d*.08f;
                }
                if(valid && clipped) {
                    const float other=offset(uv.x<0?2:uv.x>=1?-2:0,uv.y<0?2:uv.y>=1?-2:0);
                    valid=(asU(other)&mask)==32u && fabsf(other-d)<d*.08f;
                }
                if(valid){uv=bounded;return true;}
            }
        }
    }
    if(!exact || (!fg && !(f.ok && f.fg)))return false;
    if(settled && !motion)return true;
    if(f.ok && f.fg) {
        const f3 fresh=pos(k,CD_)+dir*f.tz;
        if(std::min(squared(fresh-newL),squared(fresh-newR))<.22f*.22f)return false;
    }
    const bool torso=fg && close;
    const bool seam=f.ok && f.fg!=fg && fabsf(f.tz-z)<.03f*std::min(f.tz,z)+.01f;
    return torso || (seam && !motion);
}

// A rigid attachment seen only by the older eye needs a ray in object
// space. Require a locally measured surface and visibility proof in A.
// A world sample in front of the result still wins.
static bool attachment(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                       f2 t,const Cand& f,const Cand& h,f2& uv,float& z,bool stale=false) {
    if(!(cfg.ownership&8u) || !cfg.material || !cfg.enabled(afw_live::MovingWorld) ||
       !F.hero || !H.hero || !cfg.heldMoveBit || k.prm3(2)<=.5f || H.mv ||
       !h.have || h.fg || h.sz>=.42f || (f.ok && f.tz<=h.tz-.02f) ||
       (!(sourceBits(H,h.su)&16u) && !(cfg.material->j[1].h[3]==0.f && h.sz<.17f &&
          (stale || !h.ok) && (!f.ok || f.tz>h.tz-.004f))))return false;
    const auto& pair=*cfg.material;
    const auto& j=pair.j[3];
    const bool native=pair.j[1].h[3]==1.f;
    if(f.ok && f.fg && !(native && f.tz>.11f && f.tz>h.tz+.01f && h.sz<.305f))return false;
    if(!j.f[3] || !(pair.j[0].h[3]>0 && pair.j[0].h[3]<=50))return false;
    const f3 d=rotR(k,CD_,ray(k,CD_,t)),o=pos(k,CD_)-xyz(j.f);
    const f3 origin=rotT(k,CB_,xyz(j.h)-pos(k,CB_)+qrotS(j.q,o));
    const f3 direction=rotT(k,CB_,qrotS(j.q,d));
    if(direction.z>-.10f)return false;
    const float start=(-h.sz-origin.z)/direction.z;
    if(!(start>=.05f && start<=.55f))return false;
    int x=0,y=0;
    float depth=0;
    uv=proj(k,CB_,origin+direction*start);
    for(int i=0;i<3;++i) {
        x=H.dx(uv.x);y=H.dy(uv.y);
        if(x<1 || y<1 || x>=H.dw-1 || y>=H.dh-1)return false;
        depth=H.s->d.load(x,y);
        if(!(depth>1e-7f) || (asU(depth)&32u) || (k.prm2(3)>0 && (asU(depth)&15u)>3u))return false;
        z=(-H.nearM/depth-origin.z)/direction.z;
        if(z<k.dPw() || fabsf(z-start)>.045f)return false;
        uv=proj(k,CB_,origin+direction*z);
        if(x==H.dx(uv.x) && y==H.dy(uv.y))break;
    }
    if(fabsf(uv.x-H.ux(x))*H.dw>.57f || fabsf(uv.y-H.uy(y))*H.dh>.57f)return false;
    const f3 p=pos(k,CD_)+d*z,r=xyz(pair.tip)-xyz(j.f);
    const float s=dot3(p-xyz(j.f),r)/std::max(1e-8f,squared(r));
    if(s<-.055f || s>1.01f || squared(p-(xyz(j.f)+r*sat(s)))>.05f*.05f)return false;
    if(f.ok && f.tz<z-.001f)return false;
    if(f.ok && f.fg && (f.tz<z+.01f || squared(p-(xyz(j.f)+r*sat(s)))>.044f*.044f ||
        s>.34f || pair.j[0].h[3]>36 ||
        squared(xyz(j.h)+qrotS(j.q,o)+qrotS(j.q,d*z)-p)>.013f*.013f))return false;
    const float moved=squared(xyz(j.h)+qrotS(j.q,o)+qrotS(j.q,d*z)-p);
    const bool reveal=f.ok ? f.tz>z+.013f : stale;
    const bool grazing=reveal && pair.j[1].h[3]==0.f && squared(p-(xyz(j.f)+r*sat(s)))<=.048f*.048f &&
        fabsf(s)<.018f && z<.17f && squared(r)>.09f &&
        fabsf(dot3(r,pos(k,CA_)-p))<.018f*sqrtf(squared(r)) && moved<.004f*.004f;
    f2 a{};float za;
    if(!mapToCam(k,p,CA_,a,za))return false;
    if(a.x>=0 && a.x<1 && a.y>=0 && a.y<1) {
        const float da=asF(sourceBits(F,a));
        if(!grazing && da*za<F.nearM+da*.001f && (!native || da*za<F.nearM-da*.002f ||
           (asU(da)&48u)!=16u || (k.prm2(3)>0 && (asU(da)&15u)>3)))return false;
    }
    if(!grazing && (!(sourceBits(H,h.su)&16u) || (pair.j[0].h[3]>40.f &&
        (!reveal || fabsf(a.x-.5f)<.502f || moved>.003f*.003f))))return false;
    int support=0;
    for(int i=0;i<4;++i) {
        const int off=(i&1)?1:-1;
        float n=H.s->d.load(x+(i<2?off:0),y+(i<2?0:off));
        support+=fabsf(n-depth)<.025f*depth && !(asU(n)&32u);
    }
    return support>=3;
}

// A near finger can leave the fresh frustum while a farther part of
// the same hand remains in view. Trust both measured joints and the grip.
static bool finger(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,f2 t,
                   const Cand& f,const Cand& h,f2& uv,float& z) {
    if(!f.ok || !f.fg || f.tz>=.32f || fabsf(f.su.x-.5f)<=.43f ||
       !(cfg.ownership&8u) || !cfg.material || !cfg.heldMoveBit || k.prm3(2)<=.5f ||
       !cfg.enabled(afw_live::MovingWorld)||!H.g||H.g->mask!=3u||!F.hero||!H.hero)return false;
    const auto& pair=*cfg.material;
    if(!(pair.j[0].h[3]>0 && pair.j[0].h[3]<=34) ||
       (k.prm2(3)>0 && (sourceBits(F,f.su)&15u)))return false;
    auto len=[](f3 p){return sqrtf(squared(p));};
    const f3 D=rotR(k,CD_,ray(k,CD_,t)),farP=pos(k,CD_)+D*f.tz;
    const float l=len(farP-xyz(pair.j[0].f)),r=len(farP-xyz(pair.j[1].f));
    if(!pair.j[0].f[3] || !pair.j[1].f[3] || fabsf(l-r)<.04f || std::min(l,r)>.19f)return false;
    const auto& j=pair.j[l<r?0:1];
    const f3 cur=xyz(j.f),prev=xyz(j.h);
    if(squared(xyz(j.q))>.0004f || len(cur-prev)>.012f)return false;
    int x=0,y=0;float d=0;
    if(!h.ok || !h.fg || h.err>=.3f || h.tz>=f.tz-.009f)return false;
    uv=h.su;z=h.tz;x=H.dx(uv.x);y=H.dy(uv.y);d=asF(sourceBits(H,uv));
    const f3 held=pos(k,CB_)+rotR(k,CB_,ray(k,CB_,uv))*h.sz;
    if(z<k.dPw()+.004f || z>f.tz-.009f || len(held-prev)>.14f)return false;
    const f3 pf=pos(k,CD_)+D*z,check=prev+qrotS(j.q,pf-cur);
    if(len(check-held)>.001f || len(gripMove(H.g,held)-pf)>.001f)return false;
    f2 a;float za;
    if(!mapToCam(k,pf,CA_,a,za)||fabsf(a.x-.5f)<.5f+1.5f/F.dw)return false;
    const auto inside=[&](int x,int y){return x>=1&&x<H.dw-1&&y>=1&&y<H.dh-1;};
    const u32 mask=k.prm2(3)>0?47u:32u;
    if(!inside(x,y) || (asU(d)&mask)!=32u)return false;
    if(!(cfg.handsStill && !(asU(d)&16u) && len(cur-prev)<.0002f)) {
        const f2 edge={a.x<0?1.5f/F.dw:1.f-1.5f/F.dw,a.y};
        const float fresh=asF(sourceBits(F,edge));
        if((asU(fresh)&mask)!=32u || fabsf(fresh*za-F.nearM)>fresh*std::min(.015f,(f.tz-z)*.60f))return false;
        const f3 point=pos(k,CA_)+rotR(k,CA_,ray(k,CA_,edge))*(F.nearM/fresh);
        const f3 old=prev+qrotS(j.q,point-cur);
        const f3 v=rotT(k,CB_,old-pos(k,CB_));
        if(-v.z<H.nearM)return false;
        const f2 b=proj(k,CB_,v);
        const float other=asF(sourceBits(H,b));
        if(!inside(H.dx(b.x),H.dy(b.y)) || (asU(other)&mask)!=32u ||
           fabsf(other*v.z+H.nearM)>other*.002f)return false;
    }
    int n=0;
    for(int k=0;k<4;k++){
        const int off=k&1?1:-1;
        const float q=H.s->d.load(x+(k<2?off:0),y+(k<2?0:off));
        n+=(fabsf(q-d)<.025f*d && (asU(q)&32u));
    }
    if(n!=4)return false;
    for(int j:{-2,2})for(int i:{-2,2}) {
        const float q=H.s->d.load(clampi(x+i,0,H.dw-1),clampi(y+j,0,H.dh-1));
        if(!(asU(q)&32u) || fabsf(q-d)*H.nearM>q*d*.008f)return false;
    }
    return true;
}
// A near animated elbow can disappear against a cliff in a climb.
// Reuse only the measured, moved elbow patch that survives reprojection.
static bool recoverElbow(const K& k,const SrcCam& H,const SCfg& cfg,
                         f2 t,const Cand& h,f2& uv,float& z) {
    if((H.g && H.g->mask) || H.mv || !cfg.material || !(cfg.ownership&8u) ||
       k.P(CD_)[10]<=.42f || squared(pos(k,CB_)-pos(k,CD_))>=.004f*.004f ||
       (sourceBits(H,h.su)&63u)!=48u)return false;
    const auto* j=cfg.material->j;
    if(j[1].h[3]!=1.f || !(j[0].h[3]>0 && j[0].h[3]<=50.f))return false;
    const f3 dir=rotR(k,CD_,ray(k,CD_,t)), P=pos(k,CD_)+dir*h.tz;
    auto len=[](f3 p){return sqrtf(squared(p));};
    const float l=len(P-xyz(j[4].f)),r=len(P-xyz(j[5].f));
    if(std::min(l,r)>.18f || fabsf(l-r)<.045f || dir.y>-.28f)return false;
    const auto& joint=j[l<r?4:5];
    const f3 E=xyz(joint.f),O=xyz(joint.h);
    if(!joint.f[3] || squared(xyz(joint.q))>.0004f || len(E-O)>.012f)return false;
    const f3 origin=rotT(k,CB_,O-pos(k,CB_)+qrotS(joint.q,pos(k,CD_)-E));
    const f3 delta=rotT(k,CB_,qrotS(joint.q,dir));
    if(delta.z>-.1f)return false;
    // Match the shader's ray in reciprocal depth. The first depth
    // estimate lives in the source camera, not at its previous pixel.
    const float* tB=k.P(CB_)+16;
    const f2 base=proj(k,CB_,delta);
    const float a=origin.z/delta.z;
    const f2 step={(origin.x-delta.x*a)/(tB[1]-tB[0]),
                   (origin.y-delta.y*a)/(tB[3]-tB[2])};
    auto at=[&](float w){return f2{base.x+step.x*w,base.y+step.y*w};};
    uv=at(1.f/h.sz);
    for(int i=0;i<4;i++) {
        if(uv.x<=.001f||uv.y<=.001f||uv.x>=.999f||uv.y>=.999f)return false;
        const u32 tag=sourceBits(H,uv);
        const float b=asF(tag);
        if((tag&63u)!=48u || b<H.nearM/.25f || b>.99999f)return false;
        z=(-H.nearM/b-origin.z)/delta.z;
        if(fabsf(z-h.tz)>.028f || z<=k.dPw())return false;
        const int x=H.dx(uv.x),y=H.dy(uv.y);
        uv=at(b/H.nearM);
        if(fabsf((uv.x+H.jitter.x)*H.dw-(x+.5f))<=.625f &&
           fabsf((uv.y+H.jitter.y)*H.dh-(y+.5f))<=.625f)return true;
    }
    return false;
}
// Mirror r3nativeFringe. In a traversal, the tracked chest and arms
// replace the grip pair as the ownership check for thin clothing.
static bool nativeFringe(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                         f2 t,const Cand& f,f2& uv,float& z,bool& fg) {
    uv={}; z=0; fg=false;
    if(!(cfg.ownership&8u) || !cfg.material || H.g || H.mv || !F.hero || !H.hero ||
       !cfg.heldMoveBit || k.prm3(2)<=.5f || !cfg.enabled(afw_live::MovingWorld) ||
       k.P(CD_)[10]<.42f || (f.ok && f.tz<=.8f) ||
       squared(pos(k,CB_)-pos(k,CD_))>.004f*.004f)return false;
    const auto& pair=*cfg.material;
    const auto* j=pair.j;
    if(j[1].h[3]!=1 || !j[2].f[3] || !(j[0].h[3]>0 && j[0].h[3]<=34))return false;
    const f3 dir=rotR(k,CD_,ray(k,CD_,t));
    if(dir.y>-.28f)return false;
    const InverseRay r(k,CB_,t);
    if(r.dir.z>=-1e-5f)return false;
    auto in=[](f2 a){return a.x>0 && a.y>0 && a.x<1 && a.y<1;};
    auto sample=[&](float depth){
        const float v=depth/H.nearM;
        return f2{r.inf.x+r.scale.x*v,r.inf.y+r.scale.y*v};
    };
    const f2 q=sample(asF(sourceBits(H,r.inf)));
    const u32 held=sourceBits(H,q);
    const float d=asF(held);
    if(!(d>1e-7f))return false;
    uv=sample(d);
    z=r.distance(H.nearM/d);
    if(z<=.8f || !in(r.inf) || !in(uv) || H.dx(uv.x)!=H.dx(q.x) || H.dy(uv.y)!=H.dy(q.y) ||
       (f.ok && !f.fg && f.tz*1.05f+.01f<z))return false;
    const u32 fresh=f.have?sourceBits(F,f.su):0;
    fg=(held&32u)!=0;
    if((!fg && !(f.ok && f.fg)) || ((held|fresh)&(k.prm2(3)>0?31u:16u)))return false;
    const f3 p=pos(k,CD_)+dir*.22f;
    auto dist=[&](const float* a,const float* b){
        const f3 w=xyz(b)-xyz(a),v=p-xyz(a);
        return sqrtf(squared(v-w*sat(dot3(v,w)/std::max(squared(w),1e-8f))));
    };
    if(sqrtf(squared(p-xyz(j[2].f)))>.41f || !j[0].f[3] || !j[1].f[3] ||
       !j[4].f[3] || !j[5].f[3] ||
       std::min(dist(j[0].f,j[4].f),dist(j[1].f,j[5].f))<.17f ||
       (j[3].f[3] && dist(j[3].f,pair.tip)<.08f))return false;
    return true;
}
// Bit 16 spans the interval preceding each source. If motion ended before
// the held image, reject a stale flag only after the attachment itself has
// an independent visibility check in the fresh image. Keep actual nearer
// occluders, tracked steel, animation, and significant cover on their paths.
static bool quietAttachment(const K& k,const SrcCam& F,const SrcCam& H,
                             const Cand& f,const Cand& h,const afw_surface::Pair& pair,float staleTol,
                             float nearest=INFINITY) {
    const auto* j=pair.j;
    if(!f.ok || !h.ok || h.err>.2f || h.sz>=.32f || f.tz<h.tz-.002f ||
       j[1].h[3]!=0.f || !(j[2].f[3]>0.f) || j[3].f[3]!=0.f)return false;
    f3 p=pos(k,CB_)+rotR(k,CB_,ray(k,CB_,h.su))*h.sz;
    if(h.fg)p=gripMove(H.g,p);
    if(squared(xyz(j[2].h)-xyz(j[2].f))>=.0005f*.0005f ||
       squared(xyz(j[2].q))>=.000001f || squared(p-xyz(j[2].f))>=.36f*.36f)return false;
    f2 q;float z;
    if(!mapToCam(k,p,CA_,q,z) || !inside(q))return false;
    const u32 fresh=sourceBits(F,q),held=sourceBits(H,h.su);
    const float zc=zOf(F,F.dx(q.x),F.dy(q.y));
    if(h.fg) {
        const bool clip=f.tz>.72f && h.sz>k.bPw()+.0006f && h.sz<k.bPw()+.018f;
        const bool direct=(fresh&40u)==32u && fabsf(zc-z)<.012f;
        const float limit=z*(1.f+staleTol)+.01f;
        const bool strip=(held&56u)==32u && (fresh&56u)==48u && fabsf(zc-z)<.008f &&
                         f.tz>.72f && h.sz>k.bPw()+.0006f && h.sz<k.bPw()+.030f;
        return strip || (clip && (direct || (zc>limit && nearest<=limit)) && (held&56u)==48u);
    }
    const bool same=fabsf(zc-z)<.004f*z+.0004f && (fresh&48u)==0u;
    const bool hidden=(fresh&32u)!=0u && zc<z-.028f;
    const bool backed=f.tz>std::max(.72f,h.tz*3.f) && (hidden ||
        (fabsf(zc-z)<=z*staleTol+.01f && (fresh&48u)==0u));
    const u32 cover=k.prm2(3)<=0.f?16u:backed?8u:4u;
    return (same || backed) && ((held|fresh)&15u)<cover;
}

static bool quietGrip(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                      const Cand& f,const Cand& h) {
    const u32 bit=cfg.ownership&3u;
    if((bit!=1 && bit!=2) || cfg.handsStill || cfg.enabled(afw_live::MovingOwn) ||
       !f.ok || !f.fg || f.err>.2f || !h.ok || !h.fg || h.err>.2f ||
       fabsf(h.tz-f.tz)>.01f*f.tz+.001f)return false;
    const f3 p=pos(k,CA_)+rotR(k,CA_,ray(k,CA_,f.su))*f.sz;
    const float l=squared(p-xyz(H.g->b[0])),r=squared(p-xyz(H.g->b[1]));
    if(std::min(l,r)>.1225f || (bit==1?l+.0025f>=r:r+.0025f>=l))return false;
    const u32 mask=k.prm2(3)>0?63u:48u;
    return (sourceBits(F,f.su)&mask)==32u && (sourceBits(H,h.su)&mask)==32u;
}

static void warpS(const float *kk, const Src &A, const Src &B, bool heroA, bool heroB, const SCfg &cfg, Out &o, SStats &st, const Mv *mvB = nullptr, float fB = 0.0f, const GripT *grips = nullptr, PixelProbe *probe = nullptr) {
    K k{kk}; const int W = (int)k.sz(0), H = (int)k.sz(1); o.w = W; o.h = H; const size_t n = (size_t)W * H; o.c.assign(n * 3, 0.0f); o.d.assign(n, 0.0f); o.src.assign(n, 7); o.aedge.assign(n, 0);
    SrcCam F{&A, CA_, (int)k.sz2(0), (int)k.sz2(1), k.aPw(), heroA, cfg.bandM}, Hd{&B, CB_, (int)k.sz2(2), (int)k.sz2(3), k.bPw(), heroB, cfg.bandM, mvB, fB, grips && grips->mask ? grips : nullptr};
    const bool own=cfg.ownership && !mvB && F.hero && Hd.hero && Hd.g && Hd.g->mask==3u &&
                   cfg.heldMoveBit && k.prm3(2)>.5f && cfg.enabled(afw_live::MovingWorld);
    const bool light=!mvB && F.hero && Hd.hero && cfg.heldMoveBit && k.prm3(2)>.5f &&
                     (cfg.ownership&8u) && cfg.material && afw_surface::ready(*cfg.material) &&
                     afw_surface::source(*cfg.material,Hd.g?Hd.g->mask:0) && cfg.enabled(afw_live::MovingWorld);
    F.jitter={kk[11],kk[15]}; Hd.jitter={kk[31],kk[35]};
    const int sw = W / 2, sh = H / 2; std::vector<Seed> MF, MH; seedMap(k, F, sw, sh, cfg, MF, st, 0); seedMap(k, Hd, sw, sh, cfg, MH, st, 1);
    const float tol = cfg.tolMul * std::max(1.0f, (float)W / F.dw); const float dPw = k.dPw();
    const bool sceneHint=k.prm3(2)==3.f && !heroA && !heroB && !Hd.g;
    const bool checkCoverage=F.hero && Hd.hero && cfg.heldMoveBit && k.prm3(2)>.5f &&
        Hd.s->c.w>=Hd.dw && Hd.s->c.h>=Hd.dh;
    const bool canKeepCoverage=cfg.handsStill && Hd.g && Hd.g->mask==3u &&
        std::max(squared(xyz(Hd.g->a[0])-xyz(Hd.g->b[0])),squared(xyz(Hd.g->a[1])-xyz(Hd.g->b[1])))<.0005f*.0005f &&
        std::max(squared(xyz(Hd.g->q[0])),squared(xyz(Hd.g->q[1])))<.000001f;
    auto cand = [&](const SrcCam &S, const std::vector<Seed> &M, int x, int y, f2 t) {
        const int qx = clampi(x / 2, 0, sw - 1), qy = clampi(y / 2, 0, sh - 1); const Seed &sd = M[(size_t)qy * sw + qx];
        const int si = &S == &F ? 0 : 1; const uint64_t m0 = st.maps;
        const InverseRay r(k,S.c,t);
        Cand c = refine(k, S, t, sd.ok ? f2{sd.u, sd.v} : t, W, H, cfg.refine, tol, cfg.early, &st.maps, cfg.edgeRefine && cfg.enabled(afw_live::EdgeRefine),&r); st.mapsMain[si] += st.maps - m0;   // audit 1705 FIX 1: no seed -> refine from t itself (guide: kF.a > 0 ? kF.xy : t)
        bool adjacent=false;
        if(!si && c.ok && !cfg.enabled(afw_live::RescueMissOnly)) {
            const bool horizontal=fabsf(r.scale.x)*W>=fabsf(r.scale.y)*H;
            auto neighbor=[&](int d){
                int ax=clampi(qx+(horizontal?d:0),0,sw-1),ay=clampi(qy+(horizontal?0:d),0,sh-1);
                const auto& n=M[(size_t)ay*sw+ax];
                return n.ok && n.z>0?n.z:INFINITY;
            };
            adjacent=std::min(neighbor(-1),neighbor(1))*1.05f+.01f<c.tz;
        }
        if (cfg.rescue && (sd.ok || adjacent) && ((cfg.off & 4096) || !cfg.enabled(afw_live::RescueMissOnly) || !c.ok) && (adjacent || sd.sheet || (c.have && sd.z < 1e30f && c.tz > sd.z * 1.05f + 0.01f))) {   /* Guide pass 3 also rescues a consistent background hit beyond the nearer seed. RescueMissOnly restores the older cost optimization; off 4096 remains the legacy scorer override. */   // edge rescue: from the NEAREST of the four grid neighbours (guide)
            static const int nb[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}}; int bi = -1; float bk = 2.0f;
            for (int j = 0; j < 4; j++) { const int ax = qx + nb[j][0], ay = qy + nb[j][1]; if (ax < 0 || ay < 0 || ax >= sw || ay >= sh) continue; const Seed &s2 = M[(size_t)ay * sw + ax]; if (s2.ok && !s2.sheet && s2.key < bk) { bk = s2.key; bi = j; } }
            if (bi >= 0) { const Seed &s2 = M[(size_t)(qy + nb[bi][1]) * sw + qx + nb[bi][0]]; const uint64_t m1 = st.maps; st.resTry[si]++; const Cand c2 = refine(k, S, t, {s2.u, s2.v}, W, H, cfg.refine, tol, cfg.early, &st.maps, cfg.edgeRefine && cfg.enabled(afw_live::EdgeRefine),&r); st.mapsRes[si] += st.maps - m1; if (c2.ok && (!c.ok || c2.tz < c.tz)) { c = c2; st.rescued++; st.resWin[si]++; } } }
        // Recover isolated world pixels by their actual projected footprint, not a loose near-miss.
        if(cfg.enabled(afw_live::ThinWorld) && cfg.worldEdges && c.have && !c.fg && !S.mv) {
            const int cx=S.dx(c.su.x),cy=S.dy(c.su.y);
            const auto direction=r.dir;
            if(c.err>.70710678f && std::isfinite(c.sz) && direction.z<-1e-5f) {
                const f2 uv=r.uv(c.sz);
                if(r.distance(c.sz)>0 && inside(uv) && zOf(S,S.dx(uv.x),S.dy(uv.y))>c.sz*1.05f+.01f)
                    c.have=c.ok=false;
            }
            if(c.ok && direction.z<-1e-5f) {
                float zn=INFINITY;
                for(int j=-2;j<=3;j++)for(int i=-2;i<=3;i++)zn=std::min(zn,zOf(S,cx+i,cy+j));
                if(k.prm3(2)>1.5f && c.tz>.65f && c.tz<1.7f) {
                    // Mirror r3cand's clearMask&3, including gathered border taps.
                    uint32_t marks;const float nearest=ridgeTile(S,cx,cy,marks);
                    c.fineTile=!(marks&(sceneHint?15u:47u)) && (!sceneHint || nearest*.6f < S.nearM) &&
                        nearest<=std::max(S.nearM/c.sz*1.15f,1.e-7f);
                    for(int j=-2;j<=3 && c.fineTile;++j)for(int i=-2;i<=3;++i)
                        if(!std::isfinite(zOf(S,cx+i,cy+j))) {c.fineTile=false;break;}
                }
                if(si && checkCoverage && (canKeepCoverage || (!Hd.g && zn>1.65f)) && c.err==0.f) {
                    // r3cand marks the same validated held edge as clear. The
                    // gathered nearest sample and its flags come from one tile.
                    uint32_t marks;
                    const float delta=ridgeTile(S,cx,cy,marks)/S.nearM-1.f/c.sz;
                    const float xShift=r.scale.x*W*delta,yShift=r.scale.y*H*delta;
                    c.coverage=(marks&48u)==32u && xShift*xShift+yShift*yShift<.25f;
                }
                // As in r3cand, the ray is affine in inverse depth. No
                // closer candidate can cover it from a different cell
                // when the whole interval stays in the converged one.
                if(c.err==0.f) {
                    const f2 nearUV=r.uv(zn),hitUV=r.uv(c.sz);
                    if(S.dx(nearUV.x)==cx && S.dy(nearUV.y)==cy &&
                       S.dx(hitUV.x)==cx && S.dy(hitUV.y)==cy)return c;
                }
                if(c.sz>zn*1.05f+.01f) {
                    const f2 uv=r.uv(zn);
                    const int qx=S.dx(uv.x),qy=S.dy(uv.y);
                    const float z=zOf(S,qx,qy),distance=r.distance(z);
                    const f2 exact=r.uv(z);
                    if(!fgOf(S,qx,qy) && fabsf(z-zn)<=zn*.001f && distance>0 && distance<c.tz &&
                       inside(exact) && S.dx(exact.x)==qx && S.dy(exact.y)==qy) {
                        c.su=c.colorUV=exact;c.sz=z;c.tz=distance;c.err=0;c.coverage=c.fineTile=false;
                        return c;
                    }
                }
            }
            if(!c.ok && direction.z<-.00001f) {
                const float z=zOf(S,cx,cy);
                auto fartherNeighbor=[&](int x,int y){return !fgOf(S,x,y)&&zOf(S,x,y)>z*1.05f+.01f;};
                if(std::isfinite(z) && ((fartherNeighbor(cx-1,cy)&&fartherNeighbor(cx+1,cy)) || (fartherNeighbor(cx,cy-1)&&fartherNeighbor(cx,cy+1)))) {
                    const float distance=r.distance(z);
                    const f2 uv=r.uv(z);
                    if(!(distance>0) || (int)S.dx(uv.x)!=cx || (int)S.dy(uv.y)!=cy)c.have=false;
                }
            }
            if(direction.z<-.00001f)for(int dy=-2;dy<=2;dy++)for(int dx=-2;dx<=2;dx++) {
                const int sx=cx+dx,sy=cy+dy;if(sx<0||sy<0||sx>=S.dw||sy>=S.dh||fgOf(S,sx,sy))continue;
                const float z=zOf(S,sx,sy);if(!std::isfinite(z) || (c.ok && z>=c.sz))continue;
                auto farther=[&](int x,int y){return !fgOf(S,x,y) && zOf(S,x,y)>z*1.05f+.01f;};
                const bool thin=(farther(sx-1,sy)&&farther(sx+1,sy)) || (farther(sx,sy-1)&&farther(sx,sy+1));
                if(!thin)continue;
                const float distance=r.distance(z);if(!(distance>0))continue;
                const f2 uv=r.uv(z);
                // Only accept the source pixel whose projected footprint actually contains this target ray.
                if((int)S.dx(uv.x)!=sx || (int)S.dy(uv.y)!=sy)continue;
                f2 mapped;float tz;if(!mapTo(k,S,uv,z,mapped,tz)||(c.ok && !(tz<c.tz)))continue;
                c.have=c.ok=true;c.fg=false;c.su=c.colorUV=uv;c.sz=z;c.tz=tz;c.err=0;c.coverage=c.fineTile=false;
            }
        }
        return c; };
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { const size_t i = (size_t)y * W + x; const f2 t = cfg.vrs ? f2{((x & ~1) + 1.0f) / W, ((y & ~1) + 1.0f) / H} : f2{(x + 0.5f) / W, (y + 0.5f) / H}; st.px++;
        const Cand cF = cand(F, MF, x, y, t), cH = cand(Hd, MH, x, y, t); int cls = 7; f3 col{0, 0, 0}; float tz = INFINITY;
        const auto atBar=[](float uv,float rows,int height) {
            return rows>0.f && rows*2.f<height && std::min(uv,1.f-uv)*height<rows+1.f;
        };
        const bool bar=atBar(t.y,kk[47],F.dh);
        const bool badA=atBar(cF.colorUV.y,kk[47],F.dh);
        const bool opening=kk[51]>0.f && kk[51]*2.f<Hd.dh && kk[51]*F.dh>kk[47]*Hd.dh;
        const bool badB=opening ? std::min(cH.colorUV.y,1.f-cH.colorUV.y)*Hd.dh<kk[51]+3.f
                               : atBar(cH.colorUV.y,kk[51],Hd.dh);
        if (!bar && opening && badB && !badA && cF.ok) {
            const auto c=F.s->c.sample(cF.colorUV);
            o.c[i*3]=c.x;o.c[i*3+1]=c.y;o.c[i*3+2]=c.z;
            o.d[i]=cF.tz<1e29f?sat(dPw/cF.tz):0.f;
            o.src[i]=2;++st.cls[2];continue;
        }
        if (bar || badA || badB) {
            const auto c=F.s->c.sample(t);
            const float d=asF(sourceBits(F,t));
            o.c[i*3]=c.x;o.c[i*3+1]=c.y;o.c[i*3+2]=c.z;
            o.d[i]=!bar && d<.999f?sat(d*dPw/k.aPw()):0.f;
            o.src[i]=2;++st.cls[2];continue;
        }
        const bool trace = probe && probe->contains(x, y);
        int sourceMask = 0;
        f2 chosen[2]{};
        StaleEvidence visibility;
        auto shade = [&](const SrcCam &source, f2 uv, bool foreground=false, bool coverage=false) {
            if (trace) {
                const int slot = &source == &Hd;
                sourceMask |= 1 << slot;
                chosen[slot] = uv;
            }
            return cfg.worldColorFootprint && !coverage ? worldColorFootprint(source,uv,foreground,&k,cfg.handsStill) : source.s->c.sample(uv);
        };
        bool exposed=false,reveal=false;
        float exposedDepth=0,revealZ=0;
        f2 revealUV{};
        bool wide=false,localFill=false;
        // the stale test (guide 7.3): the held point, static, seen from the fresh camera - the fresh eye sees past it (nearest over +-2 x, +-1 y)
        bool clipOwned=false;
        bool stale = false; if (!(cfg.off & 512) && cH.have && cH.err < cfg.nearMiss && cH.sz < 1e30f) { st.staleTests++;   // audit 1705 FIX 1: every held candidate, hands included (guide Appendix A)
            const f3 w = rotR(k, CB_, ray(k, CB_, moved(Hd, cH.su, false))); const f3 Pw = cH.fg ? gripMove(Hd.g, pos(k, CB_) + w * cH.sz) : pos(k, CB_) + w * cH.sz; f2 uf; float mz;
            if (mapToCam(k, Pw, CA_, uf, mz) && uf.x >= 0 && uf.y >= 0 && uf.x < 1 && uf.y < 1) {
                const int fx = F.dx(uf.x), fy = F.dy(uf.y);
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
                exposedDepth=zOf(F,fx,fy);
                const u32 fields=F.s->d.bits(clampi(fx,0,F.dw-1),clampi(fy,0,F.dh-1));
                exposed=exposedDepth>mz*1.05f+.01f && !centerFg && !(fields&(k.prm2(3)>0?63u:48u));
                wide=stale && cH.sz>cfg.bandM && exposedDepth>std::max(1.65f,mz*1.15f+.02f) && exposedDepth<1e29f &&
                     !(fields&(k.prm2(3)>0?62u:48u));
                exposed=exposed||wide;
                // afw_r3_fresh_hand_owns (xrafw3.inc): a held WORLD sample lying on the fresh image's drawn hand is the old hand
                if (cfg.enabled(afw_live::FreshHandOwns) && !cH.fg && F.hero && Hd.hero && centerFg
                    && fabsf(zOf(F, fx, fy) - mz) <= mz * 0.03f + 0.02f) { stale = true; if (trace) visibility.reasons |= StaleEvidence::FreshHand; }
                if(light && cfg.handsStill && cH.fg && !cF.fg && !stale)
                    clipOwned=quietAttachment(k,F,Hd,cF,cH,*cfg.material,cfg.staleTol,zn);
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
        if (cfg.enabled(afw_live::MovingWorld) && cfg.heldMoveBit && cH.have && !cH.fg &&
            ((cF.ok && !cF.fg) || (exposed && cH.ok && k.prm3(2)>.5f))) {
            const auto moving=[&](const SrcCam &s,f2 uv) {
                if(!(sourceBits(s,uv)&16u))return false;
                return !(&s==&Hd && !stale && light && cfg.handsStill &&
                         quietAttachment(k,F,Hd,cF,cH,*cfg.material,cfg.staleTol));
            };
            const bool leading = cF.ok && k.prm3(2)>.5f && cH.ok && std::max(cF.tz,cH.tz)<1e29f &&
                fabsf(cF.tz-cH.tz)<=cfg.staleTol*std::min(cF.tz,cH.tz)+.01f && moving(F,cF.su);
            // Both rays must see sky. Only the held view has a near,
            // marked moving silhouette in its reconstruction footprint.
            const bool skyRim = cfg.worldColorFootprint && cfg.enabled(afw_live::WorldColorFootprint) &&
                cfg.enabled(afw_live::ThinWorld) && cfg.worldEdges && heroA && heroB && k.prm3(2)>.5f &&
                cF.ok && cH.ok && cF.sz>1e29f && cH.sz>1e29f &&
                clearSkyRim(Hd,cH.su,true,k.prm2(3)>0) && clearSkyRim(F,cF.su,false,false);
            const bool moved = moving(Hd,cH.su) || leading || skyRim;
            if (moved && !cF.ok && cH.ok && exposed && heroA && heroB)
                reveal=revealedWorld(k,F,t,exposedDepth,revealUV,revealZ,wide?cH.sz:0.f,&localFill) && !localFill;
            if ((moved && cF.ok && !cF.fg) || reveal) {
                stale = true;
                if (trace) visibility.reasons |= StaleEvidence::MovingMask;
            }
        }
        bool effectOwn=false;
        float skyHeld=0.f;
        if (cfg.enabled(afw_live::TransparentFresh) && g_trComp && k.prm2(3)>0 && k.prm4(3)>.5f && cF.ok && cH.ok && !cF.fg && !cH.fg) {
            const bool same=(std::isinf(cF.tz) && std::isinf(cH.tz)) || std::fabs(cF.tz-cH.tz)<=cfg.staleTol*std::min(cF.tz,cH.tz)+.01f;
            const auto coverAt=[](const SrcCam &s,f2 uv){
                float px=(uv.x+s.jitter.x)*s.dw-.5f,py=(uv.y+s.jitter.y)*s.dh-.5f;int x=int(floorf(px)),y=int(floorf(py));float fx=px-x,fy=py-y;
                auto c=[&](int dx,int dy){return float(s.s->d.bits(clampi(x+dx,0,s.dw-1),clampi(y+dy,0,s.dh-1))&15u)/15.f;};
                return (c(0,0)*(1-fx)+c(1,0)*fx)*(1-fy)+(c(0,1)*(1-fx)+c(1,1)*fx)*fy;
            };
            const float ca=coverAt(F,cF.su),cb=coverAt(Hd,cH.su),coverage=std::max(ca,cb);
            if (trace) visibility.coverage = coverage;
            if (coverage > 0 && coverage >= k.prm5(0)) {
                const bool native=squared(pos(k,CD_)-pos(k,CB_))<squared(pos(k,CD_)-pos(k,CA_));
                const bool sky=cH.tz>=1e29f && cF.tz>28.f;
                if(native && sky && cF.tz>=1e29f && !stale) {
                    if(coverage<1.f && k.prm5(0)<1.f) {
                        float w=sat((coverage-k.prm5(0))/(1.f-k.prm5(0)));
                        skyHeld=1.f-w*w*(3.f-2.f*w);
                    }
                    const bool bars=kk[47]>0.f && kk[47]*2.f<F.dh;
                    if(ca>cb && cb<.5f && (!bars || std::min(cF.su.y,1.f-cF.su.y)*F.dh>kk[47]+3.f+F.dh*(6.5f/304.f))) {
                        f2 u=cF.su;
                        for(int i=0;i<3;++i) {
                            const float s=i==0?3.5f:i==1?2.f:1.f;
                            const float sx=s/288.f,sy=s/304.f,bias=i==0?.125f:.0625f;
                            const auto& c=F.s->c;
                            const float dx=c.sample({u.x+sx,u.y}).x-c.sample({u.x-sx,u.y}).x;
                            const float dy=c.sample({u.x,u.y+sy}).x-c.sample({u.x,u.y-sy}).x;
                            u.x+=sx*dx/(fabsf(dx)+bias);
                            u.y+=sy*dy/(fabsf(dy)+bias);
                        }
                        const int px=F.dx(u.x),py=F.dy(u.y);
                        for(int y:{-1,1})for(int x:{-1,1}) {
                            const auto d=F.s->d.bits(clampi(px+x,0,F.dw-1),clampi(py+y,0,F.dh-1));
                            if(asF(d)>F.nearM && asF(d)<.9999f && (d&48u)==0u)skyHeld=1.f;
                        }
                    }
                }
                if(native && !sky && ((!stale && same) || ca>=.75f || cb>=.75f)) {
                    const SrcCam& s=cb>=ca?Hd:F;
                    const f2 uv=cb>=ca?cH.su:cF.su;
                    const int pitch=int(std::clamp(std::min(cF.tz,cH.tz)*.5f-10.f,3.f,20.f));
                    int count=0;
                    for(int j=0;j<4;j++) {
                        int x=clampi(s.dx(uv.x)+((j&1)?pitch:-pitch),0,s.dw-1);
                        int y=clampi(s.dy(uv.y)+((j&2)?pitch:-pitch),0,s.dh-1);
                        count+=(s.s->d.bits(x,y)&15u)>=4u;
                    }
                    const bool broad=count>=2 && (pitch==3 || (count==4 && k.prm3(2)>.5f && cfg.heldMoveBit));
                    bool stable=!stale && same;
                    if(!stable && k.prm3(2)>.5f && cfg.heldMoveBit && heroA && heroB) {
                        const unsigned marks=sourceBits(F,cF.su)|sourceBits(Hd,cH.su);
                        const bool sheet=std::min(ca,cb)>.93f && count>=3;
                        stable=(marks&32u)==0u && ((marks&16u)==0u || sheet) &&
                               (cF.tz>=cH.tz*.985f || ca>=.5f || (cb>=.93f && squared(pos(k,CD_)-pos(k,CB_))<.004f*.004f));
                    }
                    bool linked=std::min(ca,cb)>0.f;
                    if(stable && !linked && broad) {
                        const SrcCam& other=cb>=ca?F:Hd;
                        const f2 p=cb>=ca?cF.su:cH.su;
                        const auto a=InverseRay(k,CA_,t);
                        const float sign=cb>=ca?1.f:-1.f;
                        for(int j=0;j<5&&!linked;j++) {
                            const float invZ=.125f*(1<<j);
                            const f2 uvp{p.x+sign*a.scale.x*invZ,p.y+sign*a.scale.y*invZ};
                            if(inside(uvp))linked=(sourceBits(other,uvp)&15u)!=0u;
                        }
                    }
                    effectOwn=stable && linked && broad;
                    if(effectOwn && cb>=ca && ca<.25f && cF.sz>8.0f) {
                        const int reach=std::max(12,int(Hd.dw*.021f));
                        const int px=Hd.dx(cH.su.x),py=Hd.dy(cH.su.y);
                        auto hot=[&](int x,int y){return (Hd.s->d.bits(clampi(x,0,Hd.dw-1),clampi(y,0,Hd.dh-1))&15u)>=12u;};
                        effectOwn=cH.sz>1.f && (hot(px+reach,py) || hot(px-reach,py) || hot(px,py+reach) || hot(px,py-reach));
                    }
                }
                if(same) {
                    stale = true;
                    if (trace) visibility.reasons |= StaleEvidence::Transparency;
                }
            }
        }
        const bool freshNearer = cF.ok && cH.ok && cF.tz < cH.tz * (1.0f - cfg.staleTol);
        // rule 2's "the fresh eye cannot see this hand point": outside A's frame or hidden behind something nearer there
        auto freshCannotSee = [&](const Cand &h) { const f3 w = rotR(k, CB_, ray(k, CB_, moved(Hd, h.su, false))); const f3 Pw = h.fg ? gripMove(Hd.g, pos(k, CB_) + w * h.sz) : pos(k, CB_) + w * h.sz; f2 uf; float mz; if (!mapToCam(k, Pw, CA_, uf, mz)) return true;
            if (uf.x < 0 || uf.y < 0 || uf.x >= 1 || uf.y >= 1) return true; const float zf = zOf(F, F.dx(uf.x), F.dy(uf.y)); return zf < mz * (1.0f - cfg.staleTol) - 0.005f; };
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
                for(auto &off:offsets){int x=src.dx(c.su.x)+off[0],y=src.dy(c.su.y)+off[1];
                    if(!fgOf(src,x,y) || fabsf(zOf(src,x,y)-c.sz)>.01f*c.sz+.001f)return false;}}
            return true;
        };
        f2 bodyUV{};float bodyZ=0,gapZ=0;bool bodyFg=false;
        f2 fingerUV{},attachmentUV{};
        float fingerZ=0,attachmentZ=0;
        bool fringe=false,fromAttachment=false,firstChoice=false,noSource=false;
        if(own && body(k,F,Hd,cfg,t,cF,gapZ,bodyUV,bodyZ,bodyFg,&fringe)) {
            fringe=false;
            firstChoice=true;cls=bodyFg?4:1;col=Hd.s->c.sample(bodyUV);tz=bodyZ;
            if(trace){sourceMask=2;chosen[1]=bodyUV;}
        }
        else if(own && finger(k,F,Hd,cfg,t,cF,cH,fingerUV,fingerZ)) {
            firstChoice=true;fringe=false;cls=4;col=Hd.s->c.sample(fingerUV);tz=fingerZ;
            if(trace){sourceMask=2;chosen[1]=fingerUV;}
        }
        else if(light && attachment(k,F,Hd,cfg,t,cF,cH,attachmentUV,attachmentZ,stale)) {
            fringe=false;fromAttachment=true;cls=1;col=Hd.s->c.sample(attachmentUV);tz=attachmentZ;
            if(trace){sourceMask=2;chosen[1]=attachmentUV;}
        }
        else if(own && !stale && quietGrip(k,F,Hd,cfg,cF,cH)) {
            cls=4;col=shade(Hd,cH.su,true);tz=cF.tz;
        }
        else if(cF.ok && cF.fg && cH.ok && cH.fg && !stale && (cfg.handsStill ? fabsf(cH.tz-cF.tz)<=0.03f*cF.tz+0.005f : movingOwn())){cls=4;col=shade(Hd,cH.su,cH.fg);tz=cH.tz;}
        else if (!(cfg.off & 2) && cF.ok && cF.fg) { cls = 0; col = shade(F, cF.su,cF.fg); tz = cF.tz; }                                                                     // 1 hands from the fresh eye
        else if (cfg.rule2 && !(cfg.off & 4) && cH.ok && cH.fg && !stale && (edgeBand || Hd.g) && (clipOwned || freshCannotSee(cH))) { cls = 4; col = shade(Hd, cH.su,cH.fg); tz = cH.tz; }                  // 2 hand parts the fresh eye cannot see (0.18.61: anywhere on the held hands once they are moved by grips - guide 7 rule 2 / 9.7 run 23)
        else if (reveal) { cls=5; col=shade(F,revealUV); tz=revealZ; }
        else if (cfg.freshFirst && cF.ok) { cls = 2; col = effectOwn?shade(Hd,cH.colorUV,false,cH.coverage):shade(F, cF.colorUV,cF.fg); tz = cF.tz; }   // research (AFW_S_FRESHFIRST): the fresh world before the held world
        else if (!(cfg.off & 8) && cH.ok && !cH.fg && !stale && !freshNearer) { cls = 1; col = shade(Hd, cH.colorUV,cH.fg,cH.coverage); tz = cH.tz; if (cfg.blend && cF.ok && !cF.fg && fabsf(cF.tz - cH.tz) <= 0.03f * cH.tz) col = (col + shade(F, cF.colorUV,cF.fg)) * 0.5f; }   // research AFW_S_BLEND: both agree - the mean                                      // 3 the held eye's own world
        else if (cfg.rule4 && !(cfg.off & 16) && cH.have && !cH.ok && !cH.fg && cH.err < cfg.nearMiss && !stale && cF.ok && !cF.fg && cF.tz > cH.tz * (1.0f + cfg.staleTol)) { cls = 6; col = shade(Hd, cH.su,cH.fg); tz = cH.tz; }   // 4 silhouette near-miss
        else if (!(cfg.off & 32) && cF.ok) { cls = 2; col = effectOwn?shade(Hd,cH.colorUV,false,cH.coverage):shade(F, cF.colorUV,cF.fg); tz = cF.tz; }                                                                           // 5 fresh world
        else if (!(cfg.off & 64) && cH.ok && !stale) { cls = 3; col = shade(Hd, cH.su,cH.fg); tz = cH.tz; }                                                                           // 6 held fallback
        else if (cfg.farR > 0 && [&] {   // research (AFW_S_FARR): a silhouette's background - neither source consistent; refine from the farthest world seed nearby (the guide's rescue goes to the NEAREST)
                for (int si = 0; si < 2; si++) { const std::vector<Seed> &M = si ? MH : MF; const int qx = clampi(x / 2, 0, sw - 1), qy = clampi(y / 2, 0, sh - 1); float bz = -1.0f; f2 bu{0, 0};
                    for (int dy = -1; dy <= 1; dy++) for (int dx = -cfg.farR; dx <= cfg.farR; dx++) { const int ax = qx + dx, ay = qy + dy; if (ax < 0 || ay < 0 || ax >= sw || ay >= sh) continue; const Seed &s2 = M[(size_t)ay * sw + ax]; if (!s2.ok || s2.fg || s2.sheet) continue; const float zz = s2.z < 1e30f ? s2.z : 1e30f; if (zz > bz) { bz = zz; bu = {s2.u, s2.v}; } }
                    if (bz < 0.0f) continue; const SrcCam &S = si ? Hd : F; const Cand c2 = refine(k, S, t, bu, W, H, cfg.refine, tol); if (!c2.ok || c2.fg) continue;
                    if (si == 1) { const f3 w = rotR(k, CB_, ray(k, CB_, moved(Hd, c2.su, false))); const f3 Pw = pos(k, CB_) + w * c2.sz; f2 uf; float mz; if (c2.sz < 1e30f && mapToCam(k, Pw, CA_, uf, mz) && uf.x >= 0 && uf.y >= 0 && uf.x < 1 && uf.y < 1) { float zn = INFINITY; const int fx = F.dx(uf.x), fy = F.dy(uf.y); for (int ddy = -1; ddy <= 1; ddy++) for (int ddx = -2; ddx <= 2; ddx++) zn = std::min(zn, zOf(F, fx + ddx, fy + ddy)); if (!fgOf(F, fx, fy) && zn > mz * (1.0f + cfg.staleTol) + 0.01f) continue; } }
                    cls = 6; col = shade(S, c2.su,c2.fg); tz = c2.tz; return true; }
                return false; }()) {}
        else { const bool wF = cF.have && !cF.fg && cF.err < cfg.nearMiss, wH = cH.have && !cH.fg && !stale && cH.err < cfg.nearMiss;                    // 7 near-miss beats fill (world only)
            if (cfg.rule7 && !(cfg.off & 128) && (wF || wH)) { const bool useH = wH && (!wF || cH.err <= cF.err); cls = 6; col = useH ? shade(Hd, cH.su,cH.fg) : shade(F, cF.su,cF.fg); tz = useH ? cH.tz : cF.tz; }
            else if (!(cfg.off & 256)) {                                                                                                                                   // 8 fill: the FARTHEST world seed along the row
                float bz = -1.0f; int bs = -1; f2 bu{0, 0}; static const int offs[6] = {4, 8, 16, 32, 64, 128};
                for (int o2 : offs) for (int sgn = -1; sgn <= 1; sgn += 2) { const int px = x + sgn * o2; if (px < 0 || px >= W) continue; const int qx = std::min(px / 2, sw - 1), qy = std::min(y / 2, sh - 1);   // audit 1705 FIX 2
                    for (int si = 0; si < 2; si++) { const Seed &s = (si ? MH : MF)[(size_t)qy * sw + qx]; if (!s.ok || s.fg || s.sheet || (cfg.safeFill && fgOf(si ? Hd : F,(si ? Hd : F).dx(s.u),(si ? Hd : F).dy(s.v)))) continue; const float zz = s.z < 1e30f ? s.z : 1e30f; if (zz > bz) { bz = zz; bs = si; bu = {s.u, s.v}; } } }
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
                                if(!seed.ok||seed.fg||seed.sheet||fgOf(src,src.dx(seed.u),src.dy(seed.v)))continue;
                                const float z=seed.z<1e30f?seed.z:1e30f;
                                if(z>farthest){farthest=z;source=si;uv={seed.u,seed.v};}
                            }
                        }
                        if(source>=0){bz=farthest;bs=source;bu=uv;break;}
                    }
                if(stale)uncoverArm(k,F,Hd,cfg,t,cH,bs,bu,bz);
                f2 elbowUV{};float elbowZ=0;
                const bool elbowFill=bs>=0 && bz<1.65f && bz>cH.tz+.065f && stale && cH.ok && cH.fg &&
                    cH.sz<.25f && cH.err<.5f && light &&
                    recoverElbow(k,Hd,cfg,t,cH,elbowUV,elbowZ);

                if(bs<0 && cfg.safeFill && cfg.enabled(afw_live::ColumnFill)) for(int o2:offs)for(int sign=-1;sign<=1;sign+=2){
                    const int py=y+sign*o2;if(py<0||py>=H)continue;
                    const int qx=std::min(x/2,sw-1),qy=std::min(py/2,sh-1);
                    for(int si=0;si<2;si++){const Seed& s=(si?MH:MF)[(size_t)qy*sw+qx];const SrcCam& S=si?Hd:F;
                        if(!s.ok||s.fg||s.sheet||fgOf(S,S.dx(s.u),S.dy(s.v)))continue;
                        float zz=s.z<1e30f?s.z:1e30f;if(zz>bz){bz=zz;bs=si;bu={s.u,s.v};}
                    }
                }
                if(bs<0 && cfg.safeFill && cfg.diagonalFill && cfg.enabled(afw_live::DiagonalFill) && !lastF && !lastH) for(int o2:offs)for(int sx:{-1,1})for(int sy:{-1,1}){
                    const int px=x+sx*o2,py=y+sy*o2;if(px<0||px>=W||py<0||py>=H)continue;
                    const int qx=std::min(px/2,sw-1),qy=std::min(py/2,sh-1);
                    for(int si=0;si<2;si++){const Seed& s=(si?MH:MF)[(size_t)qy*sw+qx];const SrcCam& S=si?Hd:F;
                        if(!s.ok||s.fg||s.sheet||fgOf(S,S.dx(s.u),S.dy(s.v)))continue;
                        float zz=s.z<1e30f?s.z:1e30f;if(zz>bz){bz=zz;bs=si;bu={s.u,s.v};}
                    }
                }
                if(bs<0 && !lastF && !lastH && heroA && heroB && cfg.enabled(afw_live::RowContinuation) &&
                   rawWorld(k,Hd,t,bu,bz,cfg.heldMoveBit))bs=1;
                if(elbowFill) {
                    firstChoice=true;fringe=false;col=Hd.s->c.sample(elbowUV);cls=4;tz=elbowZ;
                    if(trace){sourceMask=2;chosen[1]=elbowUV;}
                }
                else if(localFill && (bs<0 || fabsf(bz-revealZ)>revealZ*.05f+.01f)) {
                    cls=5; col=shade(F,revealUV); tz=revealZ;
                }
                else if (bs >= 0) {
                    const SrcCam &src=bs?Hd:F;
                    f2 uv=worldFillUV(src,bu,cfg.worldColorFootprint);
                    if (!cF.have && !cH.have && !cF.fg && !cH.fg &&
                        std::max(cF.err,cH.err)<3.f && cF.tz>cfg.bandM && cF.tz<28.f &&
                        fabsf(cF.tz-cH.tz)<.05f*std::min(cF.tz,cH.tz)+.01f &&
                        heroA && heroB && g_trComp && cfg.enabled(afw_live::TransparentFresh) &&
                        k.prm2(3)>0 && k.prm4(3)>.5f && k.prm3(2)>.5f && cfg.heldMoveBit) {
                        const auto a=sourceBits(F,cF.su)&63u, b=sourceBits(Hd,cH.su)&63u;
                        if (std::min(a,b)>=4u && std::max(a,b)<16u && float(std::max(a,b))/15.f>=k.prm5(0)) {
                            bs=1; uv=cH.su;
                        }
                    }
                    cls=5; col=shade(bs?Hd:F,uv); tz=bz;
                }
                else if(!lastF && !lastH && !stale && heroA && heroB && cF.have && cH.have && cF.fg && cH.fg &&
                        cfg.enabled(afw_live::RowContinuation) && bracket(k,F,Hd,MH,x,y,t,cH.tz,col,tz,chosen)) {
                    cls=5;sourceMask=3;
                }
                else if (lastF || lastH) { const bool useH = lastH && (!lastF || cH.err < cF.err); cls = 7;   /* 0.18.58 the last resort: its own class (the shader's) */ col = useH ? shade(Hd, cH.su,cH.fg) : shade(F, cF.su,cF.fg); tz = useH ? cH.tz : cF.tz; }
                else noSource=!stale && !cF.ok && !cH.ok && light &&
                         cfg.enabled(afw_live::RowContinuation) && kk[47]==0 && kk[51]==0;
            }
        }
        if(!firstChoice && cls==2 && skyHeld>0.f) {
            col=lerp3(col,Hd.s->c.sample(cH.colorUV),skyHeld);
            if(trace){sourceMask|=2;chosen[1]=cH.colorUV;}
        }
        if(!firstChoice && cls==1 && !cF.ok && !cF.fg && cH.tz>=1e29f && cF.tz>28.f && cF.tz<1e29f && cF.err<2.f &&
           heroA && heroB && k.prm3(2)>.5f && cfg.heldMoveBit && g_trComp && cfg.enabled(afw_live::TransparentFresh) &&
           k.prm2(3)>0.f && k.prm4(3)>.5f && inside(cF.su) && (sourceBits(F,cF.su)&63u)==31u) {
            col=F.s->c.sample(cF.su);
            if(trace){sourceMask=1;chosen[0]=cF.su;}
        }
        // A wider marked band can fill an unanswered pixel only.
        if(cls==7 && tz>=1e29f && gapZ>0){
            const f3 p=pos(k,CD_)+rotR(k,CD_,ray(k,CD_,t))*gapZ;
            f2 late;float z;
            if(mapToCam(k,p,CB_,late,z)){
                firstChoice=true;col=Hd.s->c.sample(late);cls=4;tz=gapZ;fringe=false;
                if(trace){sourceMask=2;chosen[1]=late;}
            }
        }
        if(!firstChoice && (cls==0 || cls==4 || (cls==2 && cH.have && !cH.fg && cH.sz<.42f)) &&
           tz>.08f && tz<2.f && Hd.g && Hd.g->mask==3u && heroA && heroB &&
           k.prm3(2)>.5f && cfg.heldMoveBit && cfg.enabled(afw_live::MovingWorld) && !Hd.mv) {
            f2 uv;float distance;
            if(nearCover(k,F,Hd,t,tz,uv,distance,cfg.handsStill)) {
                fringe=false;fromAttachment=true;cls=2;
                col=F.s->c.sample(uv);tz=distance;
                if(trace){sourceMask=1;chosen[0]=uv;}
            }
        }
        if(k.prm3(2)>1.5f && cls==1 && !mvB && !firstChoice && !fromAttachment &&
           cF.ok && !cF.fg && cF.sz>.60f && cF.sz<1.8f && cF.tz>.68f && cF.tz<1.65f &&
           fabsf(cH.tz-cF.tz)<.01f*cF.tz+.004f && cfg.enabled(afw_live::MovingWorld) &&
           (sceneHint || (k.prm3(2)==2.f && heroA && heroB)) &&
           cfg.heldMoveBit && k.prm2(3)>0 && cF.fineTile && cH.fineTile) {
            const u32 first=sourceBits(F,cF.su),held=sourceBits(Hd,cH.su);
            if(asF(first)*1.8f>F.nearM && asF(first)*.6f<F.nearM &&
               fabsf(asF(first)*cF.sz-F.nearM)<.005f*F.nearM &&
               fabsf(asF(held)*cH.sz-Hd.nearM)<.005f*Hd.nearM &&
               (sceneHint ? (first&63u)==32u && !(held&31u) :
                            (first&127u)==64u && !(held&63u))) {
                const f3 now=F.s->c.sample(cF.colorUV),gap=now-col;
                const bool both=k.prm3(2)==2.f && heroA && heroB && k.k[7]<40.f && (held&64u) &&
                    asF(held)*1.8f>Hd.nearM && asF(held)*.6f<Hd.nearM;
                const float contrast=sat((fabsf(gap.x)+fabsf(gap.y)+fabsf(gap.z)-.072f)*(32.f/3.f));
                col=lerp3(col,now,.46f+(both ? .20f*contrast : 0.f));
                if(trace){sourceMask=3;chosen[0]=cF.colorUV;}
            }
        }
        if(light && !fromAttachment && cF.ok && cF.sz<=1.65f && cls<=2) {
            const bool trackedStill=cls==1 && !cF.fg && cH.ok &&
                fabsf(cF.tz-cH.tz)<.006f*std::min(cF.tz,cH.tz)+.0006f;
            f2 uv{};float strength;
            if((cls!=1 || trackedStill) && lighting(k,F,Hd,cF,*cfg.material,cfg.handsStill,trackedStill,uv,strength)) {
                col=lerp3(col,Hd.s->c.sample(uv),strength);
                ++st.relit;
                if(trace && strength>0){sourceMask=strength<1?3:2;chosen[1]=uv;}
            }
        }
        if((cfg.ownership&8u) && cfg.material && cfg.material->j[1].h[3]==1 && tz>.8f)
            fringe=nativeFringe(k,F,Hd,cfg,t,cF,bodyUV,bodyZ,bodyFg);
        if(fringe && ((bodyZ>.8f && (tz>.8f || cls==5)) ||
           (bodyZ<.26f && cls==0 && fabsf(tz-bodyZ)<.036f))) {
            col=Hd.s->c.sample(bodyUV);
            if(cls==7 && tz>=1e29f)tz=bodyZ;
            cls=bodyFg?4:1;
            if(trace){sourceMask=2;chosen[1]=bodyUV;}
        }
        // Do not replace sky, valid near-misses, or any existing fill.
        if(noSource && cls==7 && tz>=1e29f) {
            f2 uv{};float z;
            if(nearGap(k,F,Hd,cfg,t,uv,z)) {
                col=Hd.s->c.sample(uv);tz=z;cls=4;
                if(trace){sourceMask=2;chosen[1]=uv;}
            }
        }
        o.c[3 * i] = col.x; o.c[3 * i + 1] = col.y; o.c[3 * i + 2] = col.z; o.d[i] = tz < 1e29f ? sat(dPw / tz) : 0.0f; o.src[i] = (uint8_t)cls; st.cls[cls]++;
        if (trace) probe->samples.push_back({x, y, cls, sourceMask, cF, cH, {chosen[0], chosen[1]}, stale, freshNearer, visibility});
    }
}
}   // namespace afwseed

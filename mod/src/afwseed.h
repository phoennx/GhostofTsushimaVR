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
#include "afw_grip_slide.h"
namespace afwseed {
using namespace afwref;
// Mirror afwDecision and afwDecisionLerp. Input and returned blend
// remain in the native signal of the sampled source.
static inline bool decisionPQ(const K& k){return fabsf(k.k[7])>=40.f;}
static inline f3 decision(const K& k,f3 raw){
    if(!decisionPQ(k))return raw;
    auto decode=[](float v){
        float u=powf(sat(v),1.f/78.84375f);
        return 10000.f*powf(std::max(u-.8359375f,0.f)/(18.8515625f-18.6875f*u),1.f/.1593017578125f);
    };
    auto show=[&](float v){
        float x=std::max(v,0.f)/fabsf(k.k[7]);
        if(x>.8f)x=.8f+.2f*(1.f-expf(-5.f*(x-.8f)));
        return x<=.0031308f?12.92f*x:1.055f*powf(x,1.f/2.4f)-.055f;
    };
    f3 n{decode(raw.x),decode(raw.y),decode(raw.z)};
    return {show(dot3(n,{1.6605f,-.5876f,-.0728f})),show(dot3(n,{-.1246f,1.1329f,-.0083f})),
            show(dot3(n,{-.0182f,-.1006f,1.1187f}))};
}
static inline f3 decisionPack(const K& k,f3 color){
    if(!decisionPQ(k))return color;
    auto unroll=[](float p){
        float v=sat(p);
        float y=v<=.04045f?v/12.92f:powf((v+.055f)/1.055f,2.4f);
        return y<=.8f?y:.8f-.2f*logf(std::max((1.f-y)*5.f,1.e-6f));
    };
    auto encode=[&](float n){
        float x=powf(sat(n*(fabsf(k.k[7])/10000.f)),.1593017578125f);
        return powf((.8359375f+18.8515625f*x)/(1.f+18.6875f*x),78.84375f);
    };
    f3 a{unroll(color.x),unroll(color.y),unroll(color.z)};
    return {encode(dot3(a,{.62740944f,.32926025f,.04327189f})),
            encode(dot3(a,{.06912484f,.91954861f,.01132077f})),
            encode(dot3(a,{.01642336f,.08804785f,.89561671f}))};
}
static inline f3 decisionLerp(const K& k,f3 a,f3 b,float w,f3 codeA,f3 codeB){
    if(!decisionPQ(k))return lerp3(a,b,w);
    if(w<=0.f || (a.x==b.x && a.y==b.y && a.z==b.z))return a;
    if(w>=1.f)return b;
    f3 base=lerp3(a,b,w);
    f3 change=decisionPack(k,lerp3(codeA,codeB,w))-base;
    auto mag=[](f3 c){return std::max(std::max(fabsf(c.x),fabsf(c.y)),fabsf(c.z));};
    float bound=mag(a-b);
    bool clipped=std::min({codeA.x,codeA.y,codeA.z,codeB.x,codeB.y,codeB.z})<=0.f ||
                 std::max(mag(codeA),mag(codeB))>=.999f;
    float lim=std::min(w,1.f-w)*(clipped?std::min(.8f,2.f*bound):std::min(1.5f,3.5f*bound));
    return base+change*sat(lim/std::max(mag(change),1.e-8f));
}
static inline f3 decisionLerp(const K& k,f3 a,f3 b,float w){
    return decisionLerp(k,a,b,w,decision(k,a),decision(k,b));
}

struct SCfg { bool worldColorFootprint=false; uint32_t disabled=0; bool enabled(uint32_t bit) const { return !(disabled&bit); } bool movingHandsOwn=true; bool diagonalFill=true; bool edgeRefine=true; bool handsStill=false; bool heldMoveBit = false; bool worldEdges = true; bool safeFill = true; float bandM = 0.6f; int grid = 2; float tolMul = 1.5f; float staleTol = 0.015f; float nearMiss = 6.0f; float sheetArea = 9.0f; bool rule2 = true, rule4 = true, rule7 = true, rescue = true, freshFirst = false; int farR = 0; bool blend = false; int refine = 3; float early = 0.0f; bool vrs = false;   /* 0.18.67 R3-8 research AFW_S_VRS: the compose at 2x2 coarse shading (one sample at the block's centre for its four pixels) */   /* 0.18.67 R3-8 step 2: the refinement stops once a step lands within `early` px of the target (0 = the guide's fixed 3 steps) */ int off = 0; uint32_t ownership=0; float surfaceAgeMs=0; const afw_surface::Pair* material=nullptr; bool fixedActor=false; };   // off: N-AFW-4 negative controls (tools/afwscore/afw4_synth.cpp only) - bit r (1..8) switches ladder rule r off, bit 9 the stale test; 0 = the ladder as written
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
static inline float ridgeTile(const SrcCam& s,int x,int y,uint32_t& marks,float* farthest=nullptr) {
    float nearest=0;marks=0;
    if(farthest)*farthest=INFINITY;
    for(int j=-1;j<=3;j+=2)for(int i=-1;i<=3;i+=2) {
        const int ax=clampi(x+i,0,s.dw-1),ay=clampi(y+j,0,s.dh-1);
        for(int b=std::max(0,ay-1);b<=ay;++b)for(int a=std::max(0,ax-1);a<=ax;++a) {
            const float d=s.s->d.load(a,b);
            nearest=std::max(nearest,d);marks|=asU(d);
            if(farthest)*farthest=std::min(*farthest,d);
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
static inline f3 sparkSignal(const K&,const Col&,f2);
// Same color-only guard as r3worldRim. Without camera data only the
// original drawn-hand mask test can establish a displaced edge.
static inline f3 worldRim(const SrcCam &s,f2 uv,f3 color,const K* k=nullptr,bool foreground=false,bool ownStill=false,f2 aim={-1.f,-1.f}) {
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
    float blend=1,toward=0;f2 miss{1.f,1.f};
    if(!maskEdge) {
        const f3 w=rotT(*k,CD_,rotR(*k,s.c,ray(*k,s.c,uv)));
        const f3 delta=rotT(*k,CD_,pos(*k,s.c)-pos(*k,CD_))*(1.f/s.nearM);
        const f3 p=w+delta*d,q=w+delta*dn;
        if(std::max(p.z,q.z)>=-1e-5f)return color;
        const f2 a=proj(*k,CD_,p),b=proj(*k,CD_,q);
        miss={(b.x-aim.x)*k->sz(0),(b.y-aim.y)*k->sz(1)};
        toward=(b.x-a.x)*k->sz(0)*nx+(b.y-a.y)*k->sz(1)*ny;
        const float shift=fabsf(toward)/sqrtf(float(nx*nx+ny*ny));
        if(shift<=.6f)return color;
        float t=sat((shift-.6f)/.8f);
        blend=t*t*(3.f-2.f*t);
    }
    auto col=[&](int i){return c.load(int(s.ux(x+i*vx)*c.w),int(s.uy(y+i*vy)*c.h));};
    auto view=[&](f3 c){return k?decision(*k,c):c;};
    const f3 nearColor=view(col(-1)),innerRaw=col(1),outerRaw=col(2);
    const f3 inner=view(innerRaw),outer=view(outerRaw),edge=nearColor-outer,gradient=inner-outer;
    const float energy=dot3(edge,edge);
    if(energy<.0064f)return color;
    f3 level=view(color);
    if(k && decisionPQ(*k) && energy>.06f){
        const f3 original=c.sample(uv);
        if(color.x==original.x && color.y==original.y && color.z==original.z)
            level=sparkSignal(*k,c,uv);
    }
    // An advancing edge can hide a much brighter translucent
    // layer. Fade its rim correction before it pulls light across.
    if(toward>0.f && s.c==CA_ && s.hero && !foreground &&
       (asU(d)&63u)-4u<12u && (asU(d1)&60u)==12u) {
        const float light=std::min(inner.y,outer.y);
        // Raise the limit only when the foreground is also lit
        // and both background samples remain distinctly brighter.
        const float lift=d>1.e-7f && dn<.25f*s.nearM?std::clamp(std::min(nearColor.y-.25f,light-.75f),0.f,.125f):0.f;
        const float gap=std::min(std::min(.625f+lift-level.y,.5625f-nearColor.y),light-.5f);
        blend*=1.f-sat(8.f*gap);
    }
    // A texel chosen from the background can carry an exact
    // foreground ray. Avoid extrapolating across that silhouette.
    const u32 marks=asU(d)|asU(dn)|asU(d1)|asU(d2);
    if(toward<0.f && s.c==CA_ && s.hero && !foreground && d>1.e-7f && dn<.25f*s.nearM &&
       (marks&48u)==0u) {
        const float aligned=sat(1.25f-32.f*(miss.x*miss.x+miss.y*miss.y));
        const float gap=std::min(inner.y,outer.y)-std::max(level.y,nearColor.y);
        const float weight=(marks&12u)==0u?1.f:sat(8.f*(gap-.125f));
        blend*=1.f-.75f*weight*aligned;
    }
    const f3 delta=level-outer;
    const float mix=dot3(delta,edge)/energy;
    const f3 residual=delta-edge*mix;
    if(dot3(gradient,gradient)<=std::min(.0064f,energy*.08f) && mix>=.07f && mix<=1.12f
        && dot3(residual,residual)<=std::min(energy*.055f,.007f))return lerp3(color,(innerRaw+outerRaw)*.5f,blend);
    if(!k || (maskEdge && s.c==CB_ && ownStill))return color;
    auto clip=[](float v,float a,float b){return std::clamp(v,std::min(a,b),std::max(a,b));};
    auto bound=[&](f3 q,f3 a,f3 b){return f3{clip(q.x,a.x,b.x),clip(q.y,a.y,b.y),clip(q.z,a.z,b.z)};};
    const f3 clipped=bound(level,inner,outer);
    const f3 spill=level-clipped;
    if(dot3(spill,spill)>.0025f && dot3(spill,nearColor-clipped)>.02f &&
       dot3(residual,residual)<energy*.13f && mix<=1.08f && mix>.06f)return lerp3(color,bound(color,innerRaw,outerRaw),blend);
    return color;
}
static inline f3 worldColorFootprint(const SrcCam &S,f2 uv,bool foreground,const K* k=nullptr,bool ownStill=false,f2 aim={-1.f,-1.f}) {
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
    return worldRim(S,uv,color,k,foreground,ownStill,aim);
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
// Bounded subpixel reconstruction of a single visible, opaque world surface.
// Derive the phase from the color texture, not the (possibly smaller) depth.
static inline f3 surfaceDetail(const Col& image,f2 uv,f3 core,float weight=1.f,bool clear=false,float travel2=1.f,float signal=0.f,const Col* fresh=nullptr,f2 checkUV={},const Col* vote=nullptr,bool moderate=false,float rangeM=4.f) {
    const float x=uv.x*image.w-.5f,y=uv.y*image.h-.5f;
    const int i=int(floorf(x)),j=int(floorf(y));
    const float tx=x-i,ty=y-j;
    // Match SampleLevel's constant offsets with one common subpixel phase.
    auto tap=[&](int x0,int y0){
        const f3 a=image.load(x0,y0),b=image.load(x0+1,y0);
        const f3 c=image.load(x0,y0+1),d=image.load(x0+1,y0+1);
        return (a*(1.f-tx)+b*tx)*(1.f-ty)+(c*(1.f-tx)+d*tx)*ty;
    };
    const f3 l=tap(i-1,j),r=tap(i+1,j),u=tap(i,j-1),down=tap(i,j+1);
    const f3 dx=core*2.f-l-r;
    const f3 dy=core*2.f-u-down;
    const f3 delta=dx*(.5f*tx*(1.f-tx))+dy*(.5f*ty*(1.f-ty));
    const f3 a=image.load(i,j),b=image.load(i+1,j),c=image.load(i,j+1),d=image.load(i+1,j+1);
    // When the footprint spans just a few display codes, rounding
    // independent RGB slopes can tint a neutral surface. On stronger
    // texture restore more contrast along the axis near half phase.
    float scale=1.f;
    if(fabsf(signal)>=40.f) {
        float peak=std::max({core.x,core.y,core.z});
        float width=peak-std::min({core.x,core.y,core.z});
        float pw=log2f(fabsf(signal)*(1.f/200.f));
        scale=std::clamp(exp2f(5.f*peak-(.41666667f*pw+.8254f)),1.f,4.5f);
        weight*=sat(std::min((.585f+.07f*pw-peak)*20.f,(.26f-width)*12.5f));
    }
    const float code=(1.f/255.f)/scale;
    const float limit=(moderate ? .96875f/255.f : .030f)/scale;
    const float span=scale*std::max({
        std::max({a.x,b.x,c.x,d.x})-std::min({a.x,b.x,c.x,d.x}),
        std::max({a.y,b.y,c.y,d.y})-std::min({a.y,b.y,c.y,d.y}),
        std::max({a.z,b.z,c.z,d.z})-std::min({a.z,b.z,c.z,d.z})});
    const float quiet=sat((5.f-255.f*span)*.25f);
    const float strong=sat((255.f*span-4.f)*.125f);
    const float yDelta=dot3(delta,{54.f/256.f,183.f/256.f,19.f/256.f});
    const float wx=.5f*tx*(1.f-tx),wy=.5f*ty*(1.f-ty);
    const f3 restore=delta+(dx*(wx*wx)+dy*(wy*wy))*(4.0f*strong)+(f3{yDelta,yDelta,yDelta}-delta)*quiet;
    // Recover a bounded phase correction from the same four contributors.
    const float trust=sat((travel2-.015625f)*(64.f/3.f));
    const f3 twist=a-b-c+d;
    const float ox=1.f-2.f*tx,oy=1.f-2.f*ty;
    const f3 gx=b-a+twist*ty-(r-l)*.5f+dx*(.5f*ox*(1.f+12.f*wx));
    const f3 gy=c-a+twist*tx-(down-u)*.5f+dy*(.5f*oy*(1.f+12.f*wy));
    f3 shape=(gx*(ox*wx)+gy*(oy*wy))*2.f;
    const float codes=255.f*span;
    float witness=0.f,delayed=0.f,supportF=0.f;
    float confidence=0.f;
    if(trust>0.f && codes>1.f && codes<32.f) {
        const f3 left2=tap(i-2,j),right2=tap(i+2,j);
        const f3 up2=tap(i,j-2),down2=tap(i,j+2);
        const float beyond=std::max(fabsf(left2.y-right2.y),fabsf(up2.y-down2.y))*(255.f*scale);
        const float support=std::max(strong,sat((2.f*codes-beyond)*.25f));
        float amount=(1.f-quiet)*support*sat((32.f-codes)*(1.f/16.f));
        auto axis=[&](float k,float o,f3 curve,f3 slope,f3 lo,f3 hi,f3 lo2,f3 hi2) {
            const float odd=o*(.625f*sat(32.f*k)-2.f*k);
            const float dif=.875f*o*k;
            const float fourth=k*(.4375f+2.f*k);
            const float second=k*(k*(32.f*k-7.5f-4.f*strong)-6.f*o*odd);
            const f3 d4=curve*4.f-(core*2.f-lo2-hi2);
            return slope*odd+((hi2-lo2)*.5f-(hi-lo))*dif+d4*fourth+curve*second;
        };
        f3 extra=axis(wx,ox,dx,gx,l,r,left2,right2);
        extra=extra+axis(wy,oy,dy,gy,u,down,up2,down2);
        const float stepCode=.96875f*code;
        const float shift=std::clamp(extra.y,-stepCode,stepCode);
        if(vote) {
            auto phaseAt=[](float pos){float t=pos-floorf(pos);return .5f*t*(1.f-t);};
            const float fx=phaseAt(checkUV.x*vote->w-.5f),fy=phaseAt(checkUV.y*vote->h-.5f);
            const float check=vote->sample(checkUV).y-core.y;
            confidence=sat((8.f-fabsf(check*(255.f*scale)))*.25f)*sat(codes-1.f)*sat((32.f-codes)*.125f);
            const float offsetF=check+fx*dx.y+fy*dy.y-restore.y;
            const float gapF=offsetF*(255.f*scale)-std::clamp(shape.y*(255.f*scale),-.75f,.75f);
            const float direction=6.f*(extra.y*(255.f*scale))*gapF;
            const float nearF=sat((4.f-fabsf(gapF))*.5f),offF=sat((3.f-fabsf(gapF))*.5f);
            const float wide=sat((4.f*codes-beyond)*.25f);
            const float additional=sat((32.f-codes)*(1.f/16.f))*sat((codes-1.f)*2.f)*wide;
            amount+=additional*(1.f-amount)*nearF*sat(direction)-.5f*amount*offF*sat(.5f-direction);
            witness=offsetF;
            delayed=(1.f-amount)*shift;
            supportF=moderate ? 0.f : additional*sat((24.f-codes)*0.08333333f);
            if(clear)supportF*=sat((rangeM-2.f)*2.f);
        }
        const float shiftY=amount*shift;
        shape=shape+f3{shiftY,shiftY,shiftY};
    }
    if(moderate)weight*=trust*confidence;
    const float phaseY=dot3(shape,{54.f/256.f,183.f/256.f,19.f/256.f});
    const f3 phase=shape+(f3{phaseY,phaseY,phaseY}-shape)*quiet;
    const float baseG=core.y+restore.y;
    const float lowG=std::min(0.f,std::min({l.y,r.y,u.y,down.y})-baseG);
    const float highG=std::max(0.f,std::max({l.y,r.y,u.y,down.y})-baseG);
    const float applied=std::clamp(std::clamp(phase.y,lowG,highG),-.75f*code,.75f*code);
    const float room=witness-applied;
    const float shapeG=std::clamp(shape.y+delayed-applied,-.75f*code,.75f*code);
    const float residual=supportF*sat((4.f-fabsf(room*(255.f*scale)))*.5f)*
        std::clamp(shapeG,std::min(0.f,room),std::max(0.f,room));
    auto bound=[&](float f3::*ch){
        const float low=std::min({a.*ch,b.*ch,c.*ch,d.*ch});
        const float high=std::max({a.*ch,b.*ch,c.*ch,d.*ch});
        const float gap=2.f*code;
        const float prior=clear?core.*ch+delta.*ch:core.*ch;
        const float lo=std::min(core.*ch,std::max(low,std::min(prior,std::min({l.*ch,r.*ch,u.*ch,down.*ch})-gap)));
        const float hi=std::max(core.*ch,std::min(high,std::max(prior,std::max({l.*ch,r.*ch,u.*ch,down.*ch})+gap)));
        const float provisional=core.*ch+restore.*ch;
        const float minPhase=std::min(0.f,std::min({l.*ch,r.*ch,u.*ch,down.*ch})-provisional);
        const float maxPhase=std::max(0.f,std::max({l.*ch,r.*ch,u.*ch,down.*ch})-provisional);
        const float amount=std::clamp(phase.*ch,minPhase,maxPhase);
        const float moved=restore.*ch+trust*(std::clamp(amount,-.75f*code,.75f*code)+residual);
        const float diff=std::max(std::max(lo-core.*ch,-limit),std::min(std::min(hi-core.*ch,limit),moved));
        return diff;
    };
    f3 change={bound(&f3::x),bound(&f3::y),bound(&f3::z)};
    if(moderate) {
        const float shared=std::min(0.f,std::max({change.x,change.y,change.z}))+
            std::max(0.f,std::min({change.x,change.y,change.z}));
        change={shared,shared,shared};
    }
    const f3 result=core+change*weight;
    if(!fresh)return result;
    const f3 Y={54.f/256.f,183.f/256.f,19.f/256.f};
    const float dir=dot3(result-core,Y);
    const float factor=(dir>0.f ? 1.f : (dir<0.f ? -1.f : 0.f))*(255.f*scale);
    auto side=[&](f3 c){return dot3(c-core,Y)*factor;};
    const float A=side(l),B=side(r),C=side(u),D=side(down);
    const float slope=std::max({std::min(A,B),std::min(C,D),std::min(std::max(A,B),std::max(C,D))});
    auto shapeWeight=[](float x){float q=x-floorf(x);return .5f*q*(1.f-q);};
    const f3 pred=fresh->sample(checkUV)-core+dx*shapeWeight(checkUV.x*fresh->w-.5f)+dy*shapeWeight(checkUV.y*fresh->h-.5f);
    return core+(result-core)*(trust*sat(slope)*sat(dot3(pred,Y)*factor));
}
struct Cand { bool have = false, ok = false, fg = false; f2 su{0, 0}, colorUV{0, 0}; float tz = INFINITY, err = 1e9f, sz = INFINITY; bool coverage=false, fineTile=false, detailTile=false, faintDetail=false, moderateTile=false, canopy=false, distantTile=false, initialTile=false, weakTile=false; };
// Color-only mirror of r3light. Fresh visibility, classification and
// destination depth survive even when the held eye supplies the lighting.
static float sleeveContrast(f3 fresh,f3 held,float amount) {
    auto ease=[](float lo,float hi,float x) {
        const float u=sat((x-lo)/(hi-lo));
        return u*u*(3.f-2.f*u);
    };
    const f3 y={54.f/256.f,183.f/256.f,19.f/256.f};
    const float a=dot3(fresh,y),b=dot3(held,y),span=fabsf(b-a);
    return 1.f-.20f*amount*ease(8.f/255.f,24.f/255.f,span)*
        ease(.28f,.61f,span/(std::max(a,b)+5.f/255.f));
}


// Mirror r3plane and r3sleeveSlip. Use a measured depth normal in
// tracking space. The extra taps are evidence, never replacement color.
static f3 sleeveNormal(const K& k,const SrcCam& s,f2 uv,int x,int y,float d) {
    const float* t=k.P(s.c)+16;
    auto at=[&](int i,int j){return s.s->d.load(clampi(i,0,s.dw-1),clampi(j,0,s.dh-1));};
    for(float q:{at(x-1,y),at(x+1,y),at(x,y-1),at(x,y+1)})
        if((asU(q)&63u)!=48u || fabsf(q-d)>.025f*d)return {};
    const float gx=.5f*(at(x+1,y)-at(x-1,y))*s.dw/(t[1]-t[0]);
    const float gy=.5f*(at(x,y+1)-at(x,y-1))*s.dh/(t[3]-t[2]);
    const f3 v=ray(k,s.c,uv),n={gx,gy,gx*v.x+gy*v.y-d};
    return rotR(k,s.c,n*(1.f/sqrtf(std::max(1.e-18f,dot3(n,n)))));
}
static float sleeveSlip(const K& k,const SrcCam& F,const SrcCam& H,const afw_surface::Pair& pair,
                        const Cand& f,f2 uv,f3 now,f3 held,int hand) {
    auto xyz=[](const float* v){return f3{v[0],v[1],v[2]};};
    auto cross=[](f3 a,f3 b){return f3{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};
    auto ease=[](float a,float b,float x){const float t=sat((x-a)/(b-a));return t*t*(3.f-2.f*t);};
    auto length=[](f3 v){return sqrtf(dot3(v,v));};
    auto outside=[](f2 p){return fabsf(p.x-.5f)>.495f || fabsf(p.y-.5f)>.495f;};
    const float dt=pair.j[0].h[3];
    const f3 diff=held-now;
    const float contrast=length(diff);
    if(contrast<=10.f/255.f || !(dt>0 && dt<=34.f) || pair.tip[3]!=1.f)return 0;
    const auto& w=pair.j[hand];const auto& e=pair.j[hand+4];
    const float speed=dot3(xyz(w.q),xyz(w.q))/(dt*dt);
    if(speed>=9.87e-6f)return 0;
    const f3 p=pos(k,CA_)+rotR(k,CA_,ray(k,CA_,f.su))*f.sz;
    const f3 axis=xyz(w.h)-xyz(e.h);
    const f3 local=qrotS(e.q,p-xyz(e.f)),old=xyz(e.h)+local;
    const f3 move=cross(axis,local)*((e.q[3]>=0?2.f:-2.f)*dot3(xyz(e.q),axis)/std::max(dot3(axis,axis),1.e-8f));
    const float inv[4]={-e.q[0],-e.q[1],-e.q[2],e.q[3]};
    const f3 left=rotT(k,CA_,p-qrotS(inv,move)-pos(k,CA_)),right=rotT(k,CB_,old+move-pos(k,CB_));
    const float za=-left.z,zh=-right.z;
    if(!(za>1.e-5f && zh>.08f && zh<.55f))return 0;
    const f2 u=proj(k,CA_,left),v=proj(k,CB_,right);
    const float dx=(v.x-uv.x)*k.sz(0),dy=(v.y-uv.y)*k.sz(1),shift=sqrtf(dx*dx+dy*dy);
    if(outside(u) || outside(v) || shift<=.50f || shift>=18.f)return 0;
    const float a=F.s->d.load(F.dx(u.x),F.dy(u.y)),b=H.s->d.load(H.dx(v.x),H.dy(v.y));
    if((asU(a)&63u)!=48u || (asU(b)&63u)!=48u)return 0;
    const float errA=fabsf(F.nearM/a-za)/(.001f*za+.0001f);
    const float errH=fabsf(H.nearM/b-zh)/(.001f*zh+.0001f);
    if(std::max(errA,errH)>=2.5f)return 0;
    const float err=std::max(length(decision(k,H.s->c.sample(v))-now),length(decision(k,F.s->c.sample(u))-held));
    const float ratio=err/(contrast+4.f/255.f);
    if(ratio>=.76f)return 0;
    const int x=clampi(F.dx(f.su.x),0,F.dw-1),y=clampi(F.dy(f.su.y),0,F.dh-1);
    const int i=H.dx(uv.x),j=H.dy(uv.y);
    const float da=F.s->d.load(x,y),dh=H.s->d.load(i,j);
    const f3 nh=sleeveNormal(k,H,uv,i,j,dh),na=sleeveNormal(k,F,f.su,x,y,da);
    if(dot3(nh,nh)<.5f || dot3(na,na)<.5f)return 0;
    const f3 pb=pos(k,CB_)+rotR(k,CB_,ray(k,CB_,{H.ux(i),H.uy(j)}))*(H.nearM/dh);
    const f3 pa=pos(k,CA_)+rotR(k,CA_,ray(k,CA_,{F.ux(x),F.uy(y)}))*(F.nearM/da);
    const float residual=dot3(nh,pb-old)-dot3(nh,qrotS(e.q,na))*dot3(na,pa-p);
    const float gain=1.f-ease(.70f,1.15f,(fabsf(residual-dot3(move,nh))+.00001f)/(fabsf(residual)+.00001f));
    const float support=ease(.50f,2.5f,shift)*(1.f-ease(10.f,18.f,shift))*
        (1.f-ease(.65f,2.5f,errA))*(1.f-ease(.65f,2.5f,errH))*(1.f-ease(6.85e-6f,9.87e-6f,speed));
    const float cap=std::min(.70f,(12.f/255.f)/std::max({fabsf(diff.x),fabsf(diff.y),fabsf(diff.z)}));
    return cap*gain*support*ease(10.f/255.f,35.f/255.f,contrast)*(1.f-ease(.25f,.76f,ratio));
}

// Mirror r3steelColor. A corner of the color filter can project
// onto another depth sheet even if the axial guide taps agree.
static f3 steelColor(const SrcCam& H, f2 uv,f3 fresh) {
    const Col& c=H.s->c;
    const float x=uv.x*c.w-.5f,y=uv.y*c.h-.5f;
    const int i=int(floorf(x)),j=int(floorf(y));
    const float tx=x-i,ty=y-j;
    const float center=H.s->d.load(H.dx(uv.x),H.dy(uv.y));
    if((asU(center)&15u)!=0u)return c.sample(uv);
    f3 sum={};
    float total=0;
    for(int v=0;v<2;v++)for(int u=0;u<2;u++) {
        const int a=clampi(i+u,0,c.w-1),b=clampi(j+v,0,c.h-1);
        const int dx=clampi(H.dx((a+.5f)/c.w),0,H.dw-1);
        const int dy=clampi(H.dy((b+.5f)/c.h),0,H.dh-1);
        const float d=H.s->d.load(dx,dy);
        if((asU(d)&32u)!=0u || (d>H.nearM/1.65f && fabsf(d-center)>.02f*center))continue;
        const float w=(u?tx:1.f-tx)*(v?ty:1.f-ty);
        total+=w;sum=sum+c.load(a,b)*w;
    }
    if(total>=.99999f)return c.sample(uv);
    return total>.00001f?sum*(1.f/total):fresh;
}

// Same-eye color for two stationary armor plates with a weak haze mark.
// Keep the existing visibility decision and output Z.
static bool stillPlate(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                       const Cand& f,const Cand& h,f2 target) {
    const auto& pair=*cfg.material;
    if(!cfg.handsStill || !H.g || H.g->mask!=3 || pair.j[1].h[3]!=0 ||
       !h.ok || !h.fg || h.err>.35f || f.tz>.65f || h.tz<.08f ||
       f.tz-h.tz<=.03f*f.tz+.005f || f.tz-h.tz>.13f || !F.hero || !H.hero ||
       k.prm2(3)<=0 || pair.j[0].h[3]<=0 || pair.j[0].h[3]>34 || pair.tip[3]!=1)return false;
    const float dx=(h.su.x-target.x)*k.sz(0),dy=(h.su.y-target.y)*k.sz(1);
    const f3 travel=pos(k,CB_)-pos(k,CD_);
    if(dx*dx+dy*dy>.04f || dot3(travel,travel)>.0005f*.0005f)return false;
    const int x=H.dx(h.su.x),y=H.dy(h.su.y);
    if(x<1 || y<1 || x>=H.dw-1 || y>=H.dh-1)return false;
    const float a=F.s->d.load(clampi(F.dx(f.su.x),0,F.dw-1),clampi(F.dy(f.su.y),0,F.dh-1));
    const float b=H.s->d.load(x,y);
    const u32 ta=asU(a)&63u,tb=asU(b)&63u;
    if(fabsf(b*h.sz-H.nearM)>b*(.006f*h.sz+.0006f))return false;
    const bool fold=ta==33u && tb==33u && f.tz-h.tz<=.10f;
    if(!fold) {
        const auto* j=pair.j;
        if((ta&62u)!=32u || ((tb&62u)!=32u && tb!=48u) || h.sz>.24f || f.tz>.40f ||
           !j[0].f[3] || !j[1].f[3] || !j[2].f[3] || !j[4].f[3] || !j[5].f[3])return false;
        const f3 pt=pos(k,CB_)+rotR(k,CB_,ray(k,CB_,h.su))*h.sz;
        f2 u;float z;
        if(!mapToCam(k,pt,CA_,u,z))return false;
        if(fabsf(u.x-.5f)<.5f+1.5f/F.dw) {
            if(tb==48u || fabsf(u.x-.5f)>.498f || fabsf(u.y-.5f)>.498f)return false;
            const float d=F.s->d.load(F.dx(u.x),F.dy(u.y));
            if((asU(d)&62u)!=32u || fabsf(d*z-F.nearM)>d*(.012f*z+.0012f))return false;
        }
        auto xyz=[](const float* p){return f3{p[0],p[1],p[2]};};
        auto squared=[](f3 p){return dot3(p,p);};
        const f3 local=pt-xyz(j[2].f);
        auto arm=[&](int i) {
            const f3 a=xyz(j[i].f),r=xyz(j[i+4].f)-a,b=pt-a;
            return sqrtf(squared(b-r*sat(dot3(b,r)/std::max(squared(r),1.e-8f))));
        };
        if(local.y<=0 || squared(local)>.38f*.38f || std::min(arm(0),arm(1))<.20f)return false;
        const f3 shift=xyz(j[2].h)-xyz(j[2].f);
        const f3 residual=xyz(j[2].h)+qrotS(j[2].q,local)-pt;
        if(squared(shift)>.00025f*.00025f || squared(xyz(j[2].q))>.00055f*.00055f ||
           squared(residual)>.00030f*.00030f)return false;
    }
    int support=0;
    for(float d:{H.s->d.load(x-1,y),H.s->d.load(x+1,y),H.s->d.load(x,y-1),H.s->d.load(x,y+1)})
        if((asU(d)&62u)==(tb&62u) && fabsf(d*h.sz-H.nearM)<=d*(.012f*h.sz+.0012f))++support;
    return support>=(fold?2:3);
}
// The chest estimate supplies the color. The inverse grip is a
// separate witness and may only reduce the proposed correction.
static float coatGain(const K& k,const SrcCam& H,const Cand& f,f3 fresh,f3 carried) {
    const f3 luma{54.f/256.f,183.f/256.f,19.f/256.f};
    const f3 change=carried-fresh;
    const float gap=dot3(change,luma);
    if(fabsf(gap)<=10.f/255.f)return 0;
    if(!H.g || H.g->mask!=3u || !H.s->c.p)return 0;
    auto xyz=[](const float* u){return f3{u[0],u[1],u[2]};};
    const f3 p=pos(k,CA_)+rotR(k,CA_,ray(k,CA_,f.su))*f.sz;
    const f3 l=p-xyz(H.g->b[0]),r=p-xyz(H.g->b[1]);
    const int side=dot3(l,l)<=dot3(r,r) ? 0:1;
    const f3 u=side==0?l:r;
    if(dot3(u,u)>H.g->reach*H.g->reach)return 0;
    const float* q=H.g->q[side];
    const float inverse[]={-q[0],-q[1],-q[2],q[3]};
    const f3 old=xyz(H.g->a[side])+qrotS(inverse,u);
    const f3 a=old-xyz(H.g->a[0]),b=old-xyz(H.g->a[1]);
    if((side==0)!=(dot3(a,a)<=dot3(b,b)))return 0;
    const f3 v=rotT(k,CB_,old-pos(k,CB_));
    if(v.z>=-.025f)return 0;
    const f2 at=proj(k,CB_,v);
    if(fabsf(at.x-.5f)>.495f || fabsf(at.y-.5f)>.495f)return 0;
    const u32 bits=H.s->d.bits(clampi(H.dx(at.x),0,H.dw-1),clampi(H.dy(at.y),0,H.dh-1));
    const float d=asF(bits);
    if((bits&63u)!=49u || !(d>1.e-7f) || fabsf(-v.z*d-H.nearM)>.003f*d*(.1f-v.z))return 0;
    const f3 other=decision(k,H.s->c.sample(at));
    const float common=std::min(fabsf(gap),(gap<0?-1.f:1.f)*dot3(other-fresh,luma));
    if(common<=10.f/255.f)return 0;
    auto peak=[](f3 a){return std::max(fabsf(a.x),std::max(fabsf(a.y),fabsf(a.z)));};
    auto smooth=[](float lo,float hi,float v){float a=sat((v-lo)/(hi-lo));return a*a*(3.f-2.f*a);};
    const float risk=peak(carried-other)/(common+8.f/255.f);
    const float gain=.8f*(common/fabsf(gap))*smooth(10.f/255.f,28.f/255.f,common)*(1.f-smooth(.25f,.75f,risk));
    return std::min(gain,(36.f/255.f)/peak(change));
}
static bool lighting(const K& k,const SrcCam& F,const SrcCam& H,const Cand& f,
                     const afw_surface::Pair& pair,bool still,bool trackedStill,f2& uv,float& strength,
                     bool confirmed=false,float *sleeveTurn=nullptr,int *wristHand=nullptr,bool *coat=nullptr,bool allowCoat=false,const Cand* held=nullptr,bool* fold=nullptr,bool active=false,f2 target={}) {
    if(fold)*fold=false;
    uv={};strength=1;
    if(sleeveTurn)*sleeveTurn=0.f;
    if(wristHand)*wristHand=0;
    if(coat)*coat=false;
    float outer=0;
    const bool native=pair.j[1].h[3]==1.f && pair.j[2].f[3]>0 && pair.j[0].h[3]>0 && pair.j[0].h[3]<=50;
    const bool nearNative=native && f.fg && f.sz<.65f && f.err<=2.2f;
    if(!f.ok || f.sz>1.65f || f.sz<.025f || (f.fg && still))return false;
    f3 p=pos(k,CA_)+rotR(k,CA_,ray(k,CA_,f.su))*f.sz;
    const u32 tag=F.s->d.bits(clampi(F.dx(f.su.x),0,F.dw-1),clampi(F.dy(f.su.y),0,F.dh-1));
    // Extra coverage only on the measured upper torso in both guides.
    bool haze=f.err>.35f && f.fg && f.sz<.45f && k.prm2(3)>0 &&
                    F.hero && H.hero && (tag&63u)==49u;
    const bool collarEdge=confirmed && f.fg && (tag&62u)==48u && f.err<=2.2f && fabsf(f.su.x-.5f)>.49f;
    if(f.err>1.45f && !haze && !collarEdge && !(nearNative && (tag&63u)==32u))return false;
    // A paused hand may lose its motion bit while the elbow turns.
    // At larger reprojection error follow the destination ray, while
    // keeping the confirmed peripheral fold on its own held sample.
    const bool paused=(tag&63u)==33u && f.err<=.10f;
    const bool slipped=(tag&63u)==49u && f.err>1.45f && f.err<=2.2f &&
        !(confirmed && held && f.tz<.32f && fabsf(f.su.x-.5f)>.43f && held->su.x>=0.f &&
          held->err<.10f && held->sz>.11f && held->sz<.25f);
    const bool armLight=active && f.fg && !still && (paused || slipped) && f.sz>.11f && f.sz<.25f &&
        F.hero && H.hero && H.g && H.g->mask==3u && k.prm2(3)>0 && k.P(CD_)[10]<.42f &&
        pair.j[3].f[3]>0 && pair.j[1].h[3]==0 && pair.tip[3]==1 &&
        pair.j[0].h[3]>0 && pair.j[0].h[3]<=24 && allowCoat;
    if(armLight && slipped)p=pos(k,CD_)+rotR(k,CD_,ray(k,CD_,target))*f.tz;
    const bool moving=armLight || (tag&16u)!=0,steel=!f.fg,cover=k.prm2(3)>0;
    auto xyz=[](const float* v){return f3{v[0],v[1],v[2]};};
    auto link=[&](const float* a,const float* b) {
        const f3 r=xyz(b)-xyz(a),v=p-xyz(a);
        const float s=dot3(v,r)/std::max(dot3(r,r),1e-8f);
        const f3 d=p-(xyz(a)+r*sat(s));
        return f2{sqrtf(dot3(d,d)),s};
    };
    const auto* j=pair.j;
    float collar=.045f;
    if(steel) {
        if(!j[3].f[3])return false;
        const f2 t=link(j[3].f,pair.tip);
        if((cover && (tag&15u)>3u) || t.x>(trackedStill?.035f:.045f) || t.y>1.06f)return false;
        // Close to the guard the old longitudinal cutoff split one
        // continuous blade highlight between opposite eyes. Only the
        // measured opaque moving attachment can cross that seam.
        if(t.y<.045f) {
            if(t.y<=-.012f || t.x>.022f || f.sz>.40f || trackedStill ||
               j[1].h[3]!=0 || j[0].h[3]<=0 || j[0].h[3]>50 || !cover || (tag&63u)!=16u)return false;
            collar=t.y;
        }
    } else if(!(tag&32u) || (cover && (tag&15u)>(moving?1u:0u)))return false;

    auto smooth=[](float low,float high,float x) {
        const float s=sat((x-low)/(high-low));
        return s*s*(3.f-2.f*s);
    };
    f3 old=p;
    bool cloth=false,tuft=false,sleeve=false,plate=false,mantle=false;
    float roll=0.f,arm=0.f,wrist2=0.f,cuff=0.f,innerCuff=0.f;
    if(moving || steel) {
        int i=3;
        if(!steel) {
            const f2 l=j[0].f[3] && j[4].f[3] ? link(j[0].f,j[4].f):f2{2,0};
            const f2 r=j[1].f[3] && j[5].f[3] ? link(j[1].f,j[5].f):f2{2,0};
            if(armLight && (std::min(l.x,r.x)<.025f || std::min(l.x,r.x)>.10f ||
               (l.x<r.x?l.y:r.y)<.50f || (l.x<r.x?l.y:r.y)>1.05f))return false;
            // The near mantle can sit beyond an elbow while still
            // falling inside its radius. Follow the torso only on
            // a translating one-tick pair with matching depths.
            if(confirmed && cover && F.hero && H.hero && H.g && H.g->mask==3u &&
               j[3].f[3]==0 && j[3].h[3]==1 && j[1].h[3]==0 && pair.tip[3]==1 &&
               j[0].h[3]>0 && j[0].h[3]<=17 && j[0].f[3]*j[1].f[3]*j[2].f[3]*j[4].f[3]*j[5].f[3]>0 &&
               k.P(CD_)[10]>.70f && f.sz>.15f && f.sz<.285f && (f.err<=.35f || collarEdge) &&
               std::min(l.x,r.x)>.105f && std::min(l.x,r.x)<(collarEdge?.20f:.19f) && fabsf(l.x-r.x)>.04f && (l.x<r.x?l.y:r.y)>1.22f) {
                const f3 d=p-xyz(j[2].f),motion=xyz(j[2].h)-xyz(j[2].f);
                const f3 spin=xyz(j[2].q),slip=pos(k,CB_)-pos(k,CD_)-motion;
                const f3 turn=xyz(k.P(CB_)+12)-xyz(k.P(CD_)+12),tilt=xyz(k.P(CB_)+4)-xyz(k.P(CD_)+4);
                const float dt2=j[0].h[3]*j[0].h[3];
                mantle=d.y>.10f && d.y<.24f && dot3(d,d)<.36f*.36f &&
                    dot3(motion,motion)>1.6e-9f*dt2 && dot3(motion,motion)<2.5e-7f*dt2 &&
                    dot3(motion,motion)<.006f*.006f && dot3(spin,spin)<1.e-7f &&
                    dot3(slip,slip)<.00075f*.00075f && dot3(turn,turn)+dot3(tilt,tilt)<.0005f*.0005f;
            }
            if(!mantle && collarEdge && !haze && f.err>1.45f)return false;
            if(mantle) {
                i=2;cloth=true;
                // At a clipped collar follow the destination ray. The
                // tracked center and all four held neighbors must agree.
                if(f.err>.35f) {
                    haze=true;
                    p=pos(k,CD_)+rotR(k,CD_,ray(k,CD_,target))*f.tz;
                }
            }
            else if(std::min(l.x,r.x)<.15f) {
                if(fabsf(l.x-r.x)<.04f)return false;
                const int hand=l.x<r.x?0:1;
                const float along=l.x<r.x?l.y:r.y;
                i=hand+(along<.16f?0:4);
                if(H.g && H.g->mask==3 && F.hero && H.hero && cover && (tag&63u)==48u &&
                   j[1].h[3]==0 && j[0].h[3]>0 && j[0].h[3]<=50) {
                    if(wristHand)*wristHand=hand;
                    const f3 wrist=xyz(j[hand].q);
                    wrist2=dot3(wrist,wrist);
                    roll=smooth(.00010f,.00048f,wrist2);
                    arm=smooth(.16f,.40f,along);
                    const float blend=smooth(-.12f,.30f,along);
                    const float turnMix=roll*(1.f-smooth(.0025f,.009975f,wrist2));
                    cuff=roll*(i<2?blend:1.f-blend)*(1.f-smooth(.0025f,.009975f,wrist2));
                    const float radius=std::min(l.x,r.x);
                    innerCuff=turnMix*smooth(.10f,.15f,along)*(1.f-smooth(.19f,.25f,along))*
                        smooth(.005f,.020f,radius)*(1.f-smooth(.035f,.045f,radius));
                    if(sleeveTurn)*sleeveTurn=roll*arm*(1.f-smooth(.80f,1.f,along))*
                        smooth(.045f,.065f,radius)*(1.f-smooth(.115f,.14f,radius));
                }
            } else {
                const f3 d=p-xyz(j[2].f);
                // Lower armor can lie beyond 36 cm from the chest. Require a
                // measured native torso clear of both arms. With dt in ms,
                // bound translation to 0.35 m/s and rotation to 23 deg/s.
                if(!j[2].f[3])return false;
                if(dot3(d,d)>.36f*.36f){
                    plate=true;
                    const float dt=j[0].h[3];
                    const f3 shift=xyz(j[2].h)-xyz(j[2].f),rot=xyz(j[2].q);
                    // Outer shoulder flaps can slip against the chest during turns.
                    const float turn2=d.y>-.20f && f.sz<.36f ? 1.e-8f : 4.e-8f;
                    if(!native || !j[0].f[3] || !j[1].f[3] || !j[4].f[3] || !j[5].f[3] ||
                       dot3(d,d)>.55f*.55f || d.y<-.42f || d.y>.08f ||
                       (tag&15u)!=0 || f.sz>.78f || std::min(l.x,r.x)<.22f ||
                       dot3(shift,shift)>1.225e-7f*dt*dt || dot3(rot,rot)>turn2*dt*dt)return false;
                }
                i=2;
                const f3 motion=xyz(j[2].h)-xyz(j[2].f),axis=xyz(j[2].q);
                // Preserve the small-turn tolerance. Limit additional upper
                // torso motion to 90 deg/s using the camera timestamps.
                const float turnMax=std::max(.000016f,std::min(.00016f,6.16e-7f*j[0].h[3]*j[0].h[3]));
                cloth=d.y>=0.f && d.x*d.x+d.z*d.z<.24f*.24f &&
                    k.P(CD_)[10]>=.42f && f.sz<.45f && std::min(l.x,r.x)>.19f &&
                    j[0].f[3]*j[1].f[3]*j[4].f[3]*j[5].f[3]>0 && j[0].h[3]>0 && j[0].h[3]<=50 &&
                    dot3(motion,motion)<.020f*.020f && dot3(axis,axis)<turnMax;
                if(coat && !cloth && allowCoat && H.g && H.g->mask==3 && j[1].h[3]==0 && pair.tip[3]==1 &&
                   F.hero && H.hero && cover && (tag&63u)==49u && f.err<=.35f &&
                   f.sz>.10f && f.sz<.31f && d.y>=0.f && k.P(CD_)[10]>=.42f &&
                   j[0].f[3]*j[1].f[3]*j[4].f[3]*j[5].f[3]>0 && j[0].h[3]>0 && j[0].h[3]<=50) {
                    const float dt2=j[0].h[3]*j[0].h[3];
                    outer=smooth(1.6e-9f*dt2,6.4e-9f*dt2,dot3(motion,motion))*
                        (1.f-smooth(.29f*.29f,.35f*.35f,d.x*d.x+d.z*d.z))*(1.f-smooth(.27f,.31f,f.sz))*
                        (1.f-smooth(1.96e-8f*dt2,4.e-8f*dt2,dot3(axis,axis)))*
                        (1.f-smooth(1.225e-7f*dt2,2.50e-7f*dt2,dot3(motion,motion)));
                }
                tuft=cloth && f.sz>.105f && f.sz<.235f && p.y>j[2].f[1]+.18f &&
                     d.x*d.x+d.z*d.z<.18f*.18f &&
                     dot3(motion,motion)>1.6e-9f*j[0].h[3]*j[0].h[3];
            }
        }
        const f3 axis=xyz(j[i].q);
        const float turn=dot3(axis,axis);
        if(steel)strength=.875f+(still?.125f*(1.f-smooth(.000001f,.00001f,turn)):0.f)-.40f*smooth(.0004f,.01f,turn);
        else {
            if(turn>=.0016f && !(i<2 && roll>0 && turn<.009975f))return false;
            strength=1.f-smooth(.00072f,.0016f,turn);
        }
        old=xyz(j[i].h)+qrotS(j[i].q,p-xyz(j[i].f));
        // Keep most of the pose shift. Damp residual jitter against the
        // measured camera shift only on a verified collar patch.
        if(mantle)old=old+(pos(k,CB_)-pos(k,CD_)-(old-p))*.125f;
        const bool close=dot3(old-p,old-p)<.006f*.006f;
        if(cuff>0) {
            const int other=(i&1)+(i<2?4:0);
            const f3 delta=xyz(j[other].h)+qrotS(j[other].q,p-xyz(j[other].f))-old;
            cuff*=1.f-smooth(.012f*.012f,.024f*.024f,dot3(delta,delta));
            const float angle2=dot3(delta,delta)*cuff*cuff;
            cuff*=smooth(1.e-8f*f.sz*f.sz,9.e-8f*f.sz*f.sz,angle2);
            old=old+delta*cuff;
            // The exposed wrist follows the distal twist joint. The
            // larger, rigid outer sleeve stays on the elbow transform.
            if(innerCuff>0.f && cuff>0.f) {
                const auto& w=j[i&1];const auto& e=j[(i&1)+4];
                auto cross=[](f3 a,f3 b){return f3{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};
                const f3 axis=xyz(w.f)-xyz(e.f);
                const f3 rel=xyz(w.q)*e.q[3]-xyz(e.q)*w.q[3]-cross(xyz(e.q),xyz(w.q));
                const float deltaRoll=dot3(rel,axis)*(w.q[3]*e.q[3]<0 ? -.75f:.75f)/std::max(1.e-8f,dot3(axis,axis));
                const f3 u=(xyz(w.h)-xyz(e.h))*deltaRoll;
                const float twist[4]={u.x,u.y,u.z,1.f-.5f*dot3(u,u)};
                const f3 rigid=qrotS(e.q,p-xyz(e.f));
                const f3 skin=xyz(e.h)+qrotS(twist,rigid);
                const f3 adjust=skin-old;
                const float a=dot3(adjust,adjust);
                const float gate=smooth(1.e-8f*f.sz*f.sz,9.e-8f*f.sz*f.sz,a)*(1.f-smooth(.004f*.004f,.010f*.010f,a));
                old=old+adjust*(innerCuff*gate);
            }
        }
        // A sleeve or collar can carry one bit of haze. Require a
        // tracked torso and independent depth support for a larger footprint.
        sleeve=!steel && close && (i!=2 || outer>0 || (cloth && (f.err<=.35f || haze))) && cover && j[0].h[3]>0 && j[0].h[3]<=50 &&
               turn<.00006f && dot3(old-p,old-p)<.006f*.006f;
    }
    // Allow subpixel reprojection error on opaque near material. A stationary
    // hero sample on a measured native pose may span a depth texel. Require
    // matching held ownership and all four depths on these extra samples.
    const bool edgeFold=!armLight && haze && !cloth && f.err>1.45f;
    if(edgeFold && !(confirmed && held && fold && H.g && H.g->mask==3u &&
       j[3].f[3]>0 && j[1].h[3]==0 && sleeve && f.tz<.32f &&
       fabsf(f.su.x-.5f)>.43f && std::max(fabsf(f.su.x-.5f),fabsf(f.su.y-.5f))<=.48f &&
       held->err<.10f && held->sz>.11f && held->sz<.25f && pair.tip[3]==1 && j[0].h[3]<=24))return false;
    const bool aligned=f.fg && ((f.sz<.45f && f.err<=.85f) || (nearNative && !moving)) && (tag&15u)==0u;
    if((f.err>.35f && !aligned && !tuft && !sleeve) || (!sleeve && !steel && (tag&15u)!=0u && cover))return false;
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
    if(edgeFold) {
        const float dx=(held->su.x-uv.x)*k.sz(0),dy=(held->su.y-uv.y)*k.sz(1);
        const int hx=clampi(H.dx(held->su.x),0,H.dw-1),hy=clampi(H.dy(held->su.y),0,H.dh-1);
        if(dx*dx+dy*dy>9.f || (h&62u)!=48u || residual>d*(.006f*z+.0006f) ||
           (H.s->d.bits(hx,hy)&62u)!=48u)return false;
        uv=held->su;*fold=true;
        return true;
    }
    const bool wide=residual>d*(.005f*z+.0005f);
    const bool retry=wide || (f.err>.35f && !aligned);
    sleeve=sleeve && ((h&62u)==48u || (armLight && (h&63u)==33u)) && residual<=d*(z*.016f+.0016f);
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
        // Keep the same time-based steel response at every cadence.
        if(still && j[0].h[3]>0 && j[0].h[3]<=50) {
            const f3 offset=pos(k,CB_)-pos(k,CD_);
            const f3 heading=xyz(k.P(CB_)+12)-xyz(k.P(CD_)+12);
            const f3 rotation=xyz(j[3].q),drift=xyz(j[3].f)-xyz(j[3].h);
            const float time2=j[0].h[3]*j[0].h[3];
            if(dot3(offset,offset)<1.e-10f && dot3(heading,heading)<1.e-10f && dot3(rotation,rotation)<4.e-8f)
                strength*=smooth(3.24e-10f*time2,6.76e-10f*time2,dot3(drift,drift));
        }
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
    if(armLight) {
        if(!sleeve || ok!=4 || (h&47u)!=33u || residual>d*(z*.006f+.0006f))return false;
        for(u32 bits:ring)if((bits&47u)!=33u)return false;
        // The CPU has a separate fold flag. Match the elbow marker in r3light.
        if(sleeveTurn)*sleeveTurn=-2.f;
        strength=1;
        return true;
    }
    if(outer>0) {
        if(!sleeve || (h&63u)!=49u || ok!=4)return false;
        float edge=0;
        for(u32 bits:ring){
            if((bits&62u)!=48u)return false;
            edge=std::max(edge,fabsf(asF(bits)*z-H.nearM)/asF(bits));
        }

        const float w=float(H.s->c.w),rows=float(H.s->c.h);
        const f2 first{(floorf(uv.x*w-.5f)+.5f)/w,(floorf(uv.y*rows-.5f)+.5f)/rows};
        const int x0=H.dx(first.x),y0=H.dy(first.y),x1=H.dx(first.x+1.f/w),y1=H.dy(first.y+1.f/rows);
        if(x1-x0>1 || y1-y0>1 || x<x0 || y<y0 || x>x1 || y>y1)return false;
        if(x0!=x1 && y0!=y1){
            const u32 bits=H.s->d.bits(x0+x1-x,y0+y1-y);
            const float corner=asF(bits);
            if((bits&62u)!=48u || !(corner>1.e-7f))return false;
            edge=std::max(edge,fabsf(corner*z-H.nearM)/corner);
        }
        const float margin=std::max(residual/d,.5f*edge)/(z+.1f);
        strength=outer*(1.f-smooth(.002f,.007f,margin));
        *coat=true;
        return strength>0;
    }
    if(roll>0) {
        const bool opaque=(h&63u)==48u && std::all_of(ring,ring+4,[](u32 a){return (a&63u)==48u;});
        if(cuff>0 && !opaque)return false;
        if(!opaque && sleeveTurn)*sleeveTurn=0.f;
        if(opaque) {
            float edge=0.f;
            for(u32 r:ring)edge=std::max(edge,fabsf(asF(r)*z-H.nearM));
            const float risk=std::max(residual,.5f*edge)/(d*(.001f*z+.0001f));
            const float palm=.72f-.37f*smooth(.0005f,.0025f,wrist2);
            // Reversed depth is affine across a plane. The existing
            // cardinal taps measure its incidence and local support.
            const auto* frustum=k.P(CB_);
            const float gx=.5f*(asF(ring[1])-asF(ring[0]))*H.dw/(frustum[17]-frustum[16]);
            const float gy=.5f*(asF(ring[3])-asF(ring[2]))*H.dh/(frustum[19]-frustum[18]);
            const f3 normal{gx*z,gy*z,gx*v.x+gy*v.y-d*z};
            const float projected=d*z*z;
            const float facing=projected*projected/std::max(1.e-18f,dot3(normal,normal)*dot3(v,v));
            const float tilt=(.48f+.52f*smooth(.40f,.96f,facing))*(.10f+.90f/(1.f+risk*risk));
            const float front=.10f+.90f/(1.f+risk*risk*risk);
            const float skin=tilt+(front-tilt)*smooth(.89f,.98f,facing);
            const auto gap=[&](int i){return fabsf(asF(ring[i])*z-H.nearM);};
            const float across=std::max(std::min(gap(0),gap(1)),std::min(gap(2),gap(3)));
            const float inner=std::max(residual,.5f*across)/(d*(.001f*z+.0001f));
            const float facingSupport=smooth(.08f,.30f,facing);
            const float rim=.72f*smooth(1.f,2.f,risk)*(1.f-smooth(.45f,1.05f,inner))*
                (1.f-facingSupport);
            // A tracked plane keeps its depth confidence except at grazing
            // incidence, where a strong highlight can slide across it.
            const float confidence=palm+arm*(std::max(front*facingSupport,std::max(skin,rim))-palm);
            const float ceiling=1.f-(1.f-arm)*smooth(.0025f,.009975f,wrist2);
            const float weight=arm>0.f && strength>0.f?std::min(strength,ceiling*confidence):ceiling*confidence;
            if(ok==4 || strength>0)strength+=roll*(weight-strength);
        }
        if(strength<=0)return false;
    }
    if(sleeve && (mist || rimBlend || retry || ok<4)) {
        // Only the component about the camera's right axis predicts
        // collar slip. Joint quaternion XYZ stores sin(half angle).
        float limit=mantle?.975f:.8f;
        if(cloth && mist && !native && H.g && H.g->mask==3u) {
            const float dt2=j[0].h[3]*j[0].h[3];
            const float pitch=dot3(rotR(k,CA_,{1.f,0.f,0.f}),xyz(j[2].q));
            limit*=1.f-.92f*smooth(1.96e-8f*dt2,5.29e-8f*dt2,pitch*pitch)*(1.f-smooth(.12f,.18f,f.sz));
        }
        if(haze && cloth) {
            if(ok<4)return false;
            float edge=0;
            for(u32 r:ring) {
                if((r&62u)!=48u)return false;
                const float a=asF(r);
                edge=std::max(edge,fabsf(a*z-H.nearM)/a);
            }
            const float margin=std::max(residual/d,edge/1.5f)/(.004f*z+.0004f);
            const float guide=std::max(1.f,std::max(k.sz(0)/F.dw,k.sz(1)/F.dh));
            strength=limit*(1.f-smooth(.5f,1.f,margin))*(1.f-smooth(1.414214f,1.914214f,f.err/guide));
            return strength>0;
        }
        if(ok>=3 && std::all_of(ring,ring+4,[](u32 r){return (r&62u)==48u;})) {
            strength=std::min(strength,limit);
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
    if(collar<.045f) {
        if(ok<4 || (h&63u)!=16u || !std::all_of(ring,ring+4,[](u32 b){return (b&63u)==16u;}))return false;
        strength*=smooth(-.012f,.002f,collar);
        strength*=1.f-.36f*smooth(14.f,30.f,j[0].h[3])*(1.f-smooth(.026f,.041f,collar));
    }
    if(plate || (f.err>.35f && !tuft && !sleeve)) {
        if(ok<4 || (h&63u)!=(tag&63u) ||
           !std::all_of(ring,ring+4,[&](u32 r){return (r&63u)==(tag&63u);}))return false;
        // Reject uncertain moving samples during a fast tracked turn.
        if(moving && !native && (!j[2].f[3] ||
           dot3(xyz(j[2].q),xyz(j[2].q))>6.16e-7f*j[0].h[3]*j[0].h[3]))return false;
    }
    // Two adjacent folds can land on different depths. Use the same
    // native sample only where the two independent solves agree.
    if(confirmed && !H.g && nearNative && cover && F.hero && H.hero &&
       f.sz>.075f && f.err<=.35f && (tag&63u)==32u && (h&63u)==32u &&
       ok>=2 && ok<4 && std::all_of(ring,ring+4,[](u32 r){return (r&63u)==32u;})){
        const f3 shift=xyz(j[2].h)-xyz(j[2].f);
        const float dt2=j[0].h[3]*j[0].h[3];
        const float speed=dot3(shift,shift)/dt2;
        const float depth=residual/(d*(z+.1f));
        strength=(.65f+.35f*smooth(.10f,.20f,f.sz))*(1.f-smooth(.002f,.0035f,depth))*
                 (1.f-smooth(9.e-10f,3.6e-9f,speed));
        return strength>0;
    }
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
        const f3 va=sparkSignal(k,F.s->c,q),vb=sparkSignal(k,H.s->c,source);
        if(dot3(va-vb,va-vb)>.16f)continue;
        color=decisionLerp(k,a,b,4.f/(4.f+fabsf(dx)),va,vb);depth=tz;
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
// A narrow moving world edge can leave a bright fragment when the
// fresh solve misses. Only use the revealed fresh color at the old
// material position, retaining the held depth and classification.
static float exposedTip(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                        const Cand& f,const Cand& h,f2 target,f2& uv,f3& color) {
    if(!cfg.handsStill || !cfg.material || !h.ok || h.fg || f.ok || f.fg || h.err>.10f ||
       k.k[50]>=.42f || !H.g || H.g->mask!=3u || cfg.ownership!=12u || cfg.material->j[1].h[3]!=0.f ||
       h.sz<=4.f || h.sz>=24.f || k.prm2(3)<=0 || cfg.material->tip[3]!=1 ||
       cfg.material->j[0].h[3]<=0 || cfg.material->j[0].h[3]>24 ||
       !cfg.enabled(afw_live::ThinWorld) || !cfg.enabled(afw_live::TransparentFresh) ||
       !cfg.enabled(afw_live::WorldColorFootprint) || (sourceBits(H,h.su)&63u)!=17u)return 0;
    const float x=(h.su.x-target.x)*k.sz(0),y=(h.su.y-target.y)*k.sz(1);
    const f3 p=pos(k,CB_)+rotR(k,CB_,ray(k,CB_,h.su))*h.sz;
    float z;
    if(x*x+y*y>=.04f || !mapToCam(k,p,CA_,uv,z) || uv.x<=.005f || uv.x>=.995f ||
       uv.y<=.005f || uv.y>=.995f)return 0;
    const u32 raw=sourceBits(F,uv);const float depth=asF(raw);
    if((raw&63u)!=1u || !(depth>1e-7f && depth*(1.05f*z+.01f)<F.nearM))return 0;
    const f3 now=F.s->c.sample(uv),a=decision(k,color),b=decision(k,now);
    const f3 w={54.f/256,183.f/256,19.f/256};
    const float r=sat((255.f*(dot3(a,w)-dot3(b,w))-12.f)/16.f);
    const float weight=r*r*(3.f-2.f*r);
    if(weight>0)color=decisionLerp(k,color,now,weight,a,b);
    return weight;
}
// Mirror r3sourceRim. Keep the finite fresh depth and existing class.
static inline float sourceRim(const K& k,const SrcCam& F,const SrcCam& H,
                            const Cand& f,const Cand& h,float age) {
    const float x=f.colorUV.x,px=std::min(x,1.f-x)*k.sz(0);
    const float *a=k.P(CA_)+16,*d=k.P(CD_)+16;
    const float gap=x<.5f?a[0]-d[0]:d[1]-a[1];
    if(px<4.f && gap*k.sz(0)>8.f*(a[1]-a[0]) && h.ok && !h.fg &&
       f.tz>3.f && f.tz<80.f && h.tz>3.f && h.err<.30f &&
       age>0.f && age<=50.f &&
       !((sourceBits(F,f.su)|sourceBits(H,h.su))&48u)) {
        const float w=sat((4.f-px)/3.f);
        return w*w*(3.f-2.f*w);
    }
    return 0.f;
}
// Only a failed row/background fill can reach this path. Confirm that
// both rasters cross the same moving cuff and the old center is background.
static bool cuffEdge(const SrcCam& s,f2 uv,float z,bool held,float farZ) {
    const int x=s.dx(uv.x),y=s.dy(uv.y);
    if(x<1 || y<1 || x>=s.dw-1 || y>=s.dh-1)return false;
    bool rim=false,back=false;
    const int dx[5]={0,-1,1,0,0},dy[5]={0,0,0,-1,1};
    for(int i=0;i<5;i++) {
        const float d=s.s->d.load(x+dx[i],y+dy[i]); const u32 bits=asU(d)&62u;
        const bool farHit=bits==0u && d>1.e-7f && d<s.nearM;
        if(held && i==0 && !(farHit && fabsf(d*farZ-s.nearM)<.15f*s.nearM))return false;
        back|=farHit;
        rim|=bits==48u && fabsf(d*z-s.nearM)<.05f*s.nearM;
    }
    return rim && back;
}
static bool movingCuff(const K& k,const SrcCam& F,const SrcCam& H,const afw_surface::Pair& pair,
                       const Cand& f,const Cand& h,f2 t,float farZ,f2& uv,f3& color) {
    const auto* j=pair.j;
    if(!(f.have && h.have && !f.ok && !h.ok && farZ>1.f && farZ<80.f && k.P(CD_)[10]<.42f &&
         j[0].h[3]>0 && j[0].h[3]<=24.f && pair.tip[3]==1 && j[1].h[3]==0 &&
         j[3].f[3]==0 && j[3].h[3]==1))return false;
    const bool nearF=f.fg && f.tz>.30f && f.tz<.48f;
    if(!nearF && !(h.fg && h.tz>.30f && h.tz<.48f))return false;
    if(((nearF?sourceBits(F,f.su):sourceBits(H,h.su))&62u)!=48u)return false;
    const float z=nearF?f.tz:h.tz;
    const f3 p=pos(k,CD_)+rotR(k,CD_,ray(k,CD_,t))*z;
    const float l=squared(p-xyz(j[0].f)),r=squared(p-xyz(j[1].f));
    const int w=l<r?0:1;
    if(!(std::min(l,r)<.0225f && std::max(l,r)>.04f && j[w].f[3] && j[w+4].f[3]))return false;
    const f3 shift=xyz(j[w].f)-xyz(j[w].h),arm=xyz(j[w+4].f)-xyz(j[w+4].h);
    const float motion=squared(shift);
    if(!(motion>6.25e-8f && motion<8.1e-5f && squared(shift-arm)<2.25e-6f &&
         squared(xyz(j[w].q))<4.e-6f && squared(xyz(j[w+4].q))<6.4e-5f))return false;
    float za,zb; f2 now;
    const f3 old=xyz(j[w].h)+qrotS(j[w].q,p-xyz(j[w].f));
    if(!mapToCam(k,old,CB_,uv,zb) || !mapToCam(k,p,CA_,now,za) ||
       !cuffEdge(H,uv,zb,true,farZ) || !cuffEdge(F,now,za,false,farZ))return false;
    const f3 prior=H.s->c.sample(uv),a=decision(k,color),b=decision(k,prior);
    auto span=[](f3 v){return std::max({fabsf(v.x),fabsf(v.y),fabsf(v.z)});};
    float gap=span(b-a);
    // Keep both PQ endpoints in their native gamut. Fade unrelated hues
    // and recheck display and raw values after limiting the blend.
    if(decisionPQ(k))gap=std::max(gap,span(prior-color));
    const float cap=(decisionPQ(k)?8.f:4.f)/255.f;
    const float amount=std::min(.55f,cap/std::max(gap,cap));
    f3 tone=prior-color;
    const float spread=std::max({tone.x,tone.y,tone.z})-std::min({tone.x,tone.y,tone.z});
    f3 mixed=lerp3(color,prior,decisionPQ(k)?amount*sat((.16f-spread)*10.f):amount);
    if(decisionPQ(k)) {
        const float peak=255.f*std::max(span(mixed-color),span(decision(k,mixed)-a));
        if(peak>6.f) {
            mixed=lerp3(color,mixed,sat((12.f-peak)/6.f));
            if(!(std::max(span(mixed-color),span(decision(k,mixed)-a))<=8.25f/255.f))return false;
        }
    }
    color=mixed;
    return true;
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
// Mirror r3clippedSheet. Preserve valid rays, brackets, sky and local fills.
static bool clippedSheet(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                         f2 t,f3& rgb,float& z,f2& ah,f2& bh,int& sources,bool rejectedOnly,bool remote=false) {
    float rot=0;
    for(int i=4;i<=12;i+=4)rot+=squared(xyz(k.P(CD_)+i)-xyz(k.P(CB_)+i));
    const float shift=sqrtf(squared(pos(k,CD_)-pos(k,CB_)));
    if(!(cfg.surfaceAgeMs>0 && cfg.surfaceAgeMs<=50 && rot<.015f && shift<.065f &&
         k.prm2(3)>0 && cfg.heldMoveBit && k.prm3(2)>.5f && k.dPw()>0))return false;
    const InverseRay a(k,CA_,t),b(k,CB_,t);
    if(!(a.dir.z<-.00001f && b.dir.z<-.00001f && a.inf.y>=0 && a.inf.y<1 &&
         std::fabs(a.inf.x-.5f)<.565f && inside(b.inf)))return false;
    const int ax=F.dx(a.inf.x),ay=F.dy(a.inf.y),bx=H.dx(b.inf.x),by=H.dy(b.inf.y);
    if(ay<0 || ay>=F.dh || bx<1 || by<1 || bx>=H.dw-1 || by>=H.dh-1)return false;
    const bool outside=a.inf.x<0 || a.inf.x>=1 || ax<0 || ax>=F.dw;
    const float da=F.s->d.load(clampi(ax,0,F.dw-1),ay),db=H.s->d.load(bx,by);
    if(!(da>0 && db>0))return false;
    const float za=F.nearM/da,zb=H.nearM/db;
    if(!(zb>=H.nearM*.9999f && za>=F.nearM*.9999f))return false;
    const u32 tags=asU(db)|asU(da);
    // Only an empty ray outside the old angular limit can use the
    // independently confirmed second fold in the destination eye.
    if(std::fabs(a.inf.x-.5f)>=.51f) {
        // An isolated moving texel may lie between marked near folds at
        // the outer cut. A tracked ray must lock inside the closer fold.
        if(k.P(CD_)[10]>.70f && cfg.ownership==12u && H.g && H.g->mask==3u &&
           outside && !remote && !rejectedOnly && cfg.surfaceAgeMs<=17.f &&
           rot<.00060922f && shift<.002f && std::fabs(ray(k,CD_,t).x)>1.f &&
           (asU(da)&63u)==48u && (asU(db)&63u)==16u &&
           za>.11f && za<.18f && zb>.11f && zb<.14f &&
           (cfg.ownership&8u) && cfg.material && cfg.enabled(afw_live::TransparentFresh) &&
           cfg.material->j[3].f[3]==0.f && cfg.material->j[3].h[3]==1.f &&
           cfg.material->tip[3]==1.f && cfg.material->j[2].f[3]>0.f) {
            const auto& j=cfg.material->j[2];
            const f3 dir=rotR(k,CD_,ray(k,CD_,t));
            const f3 near=pos(k,CD_)+dir*k.dPw(),rel=near-xyz(j.f);
            const f3 moved=xyz(j.h)+qrotS(j.q,rel);
            if(!(dir.y<-.28f && squared(rel)<.45f*.45f &&
                 squared(xyz(j.q))<.00018f*.00018f && squared(moved-near)<.002f*.002f))return false;
            const f3 v=rotT(k,CB_,qrotS(j.q,dir)),probe=rotT(k,CB_,moved-pos(k,CB_));
            if(!(v.z<-.5f && probe.z<-.05f))return false;
            const f2 aim=proj(k,CB_,probe);
            if(!inside(aim))return false;
            const int x=H.dx(aim.x),y=H.dy(aim.y),sx=x-bx;
            if(std::abs(sx)!=1 || std::abs(y-by)>1 || x<1 || x>=H.dw-1 || y<1 || y>=H.dh-1)return false;
            const float m=H.s->d.load(x,y);
            if((asU(m)&63u)!=48u || !(m>0))return false;
            const float hz=H.nearM/m,adjust=(-hz-probe.z)/v.z;
            const f2 hit=proj(k,CB_,probe+v*adjust);
            if(!(hz>H.nearM+.0002f && hz<H.nearM+.005f && adjust>.0002f && adjust<.005f &&
                 inside(hit) && H.dx(hit.x)==x && H.dy(hit.y)==y))return false;
            for(int a=0;a<=1;++a)for(int b=-1;b<=1;++b){
                const float d=H.s->d.load(x+a*sx,y+b);
                if(!((asU(d)&63u)==48u && fabsf(hz*d-H.nearM)<.00065f*d))return false;
            }
            z=k.dPw()+adjust;bh=hit;rgb=H.s->c.sample(hit);sources=2;
            return true;
        }
        if(remote || rejectedOnly || rot>=.0014f || shift>.008f ||
           std::fabs(ray(k,CD_,t).x)<1.f || za>=.20f || zb>=H.nearM*1.03f ||
           (asU(da)&62u)!=48u || (asU(db)&62u)!=48u)return false;
        const f2 mid=b.uv(2.f*zb);
        if(!inside(mid))return false;
        const float m=asF(sourceBits(H,mid));
        if((asU(m)&62u)!=48u || !(m>H.nearM/.22f && m<H.nearM/.125f))return false;
        const f2 tap=b.uv(H.nearM/m);
        if(!inside(tap))return false;
        const float d=asF(sourceBits(H,tap));
        if((asU(d)&62u)!=48u || fabsf(d-m)>.03f*m)return false;
        f2 hit=b.uv(H.nearM/d);
        if(!inside(hit))return false;
        float e=asF(sourceBits(H,hit));
        if((asU(e)&62u)!=48u)return false;
        if(fabsf(e-d)>.004f*d) {
            if(fabsf(e-d)>.0125f*std::min(e,d) || ((asU(e)^asU(d))&63u)!=0u)return false;
            const f2 back=b.uv(H.nearM/e);
            const int px=H.dx(tap.x),py=H.dy(tap.y),qx=H.dx(hit.x),qy=H.dy(hit.y);
            if(std::abs(px-qx)>1 || std::abs(py-qy)>1 ||
               H.dx(back.x)!=px || H.dy(back.y)!=py)return false;
            hit={(hit.x+back.x)*.5f,(hit.y+back.y)*.5f};
            if(H.dx(hit.x)==px && H.dy(hit.y)==py)e=d;
            else if(H.dx(hit.x)!=qx || H.dy(hit.y)!=qy)return false;
        }
        z=b.distance(H.nearM/e);
        if(!(z>.12f && z<.23f))return false;
        bh=hit;rgb=H.s->c.sample(hit);sources=2;
        return true;
    }
    // The opposite eye misses the lens edge. Require the near sheet
    // on both sides of the cut before using a measured held angle.
    if(outside || ((asU(db)&32u)==0u && zb>=.60f)) {
        const bool shortTurn=rot<.00060922f;
        const bool crossed=!outside && shift<=.002f && rot<.0024367f;
        if(remote || rejectedOnly || (!shortTurn && !crossed) || shift>.008f ||
           (tags&14u)!=0u || (asU(da)&32u)==0u || za>=.22f || std::fabs(ray(k,CD_,t).x)<1.f)return false;
        const auto cut=a.uv(za),nearB=b.uv(2.f*H.nearM);
        if((cut.x>=0 && cut.x<1) || cut.y<0 || cut.y>=1 || !inside(nearB))return false;
        const u32 fa=sourceBits(F,cut),hb=sourceBits(H,nearB);
        if((fa&46u)!=32u || !(asF(fa)>F.nearM/.22f && asF(fa)<=1.0001f))return false;
        if(outside ? ((asU(db)&32u)==0u || zb>=.13f) : ((asU(db)&16u)!=0u || zb>=3.f))return false;
        const bool halfHit=(hb&46u)==32u && asF(hb)>H.nearM/.13f && asF(hb)<=1.0001f;
        const bool paired=shortTurn && halfHit;
        if(!paired) {
            // Preserve the old half-depth guard. Only a measured, clipped
            // blocker may expose a directly adjacent angular wall sample.
            if(!crossed)return false;
            const f2 hit=b.uv(zb);
            const float dx=(hit.x-b.inf.x)*k.sz(0),dy=(hit.y-b.inf.y)*k.sz(1);
            const int ex=H.dx(hit.x),ey=H.dy(hit.y);
            if(dx*dx+dy*dy>1.f || std::abs(ex-bx)>1 || std::abs(ey-by)>1)return false;
            const u32 last=H.s->d.bits(ex,ey),other=H.s->d.bits(2*bx-ex,2*by-ey);
            if((last&62u)!=48u || (other&62u)!=0u ||
               !(asF(last)>H.nearM/.13f && asF(last)<=1.0001f && std::fabs(asF(other)-db)<.01f*db &&
                 b.distance(H.nearM/asF(last))<k.dPw()-.0001f))return false;
        }
        // Keep a matching moving fringe only if still in front of the clip.
        const float edgeZ=b.distance(H.nearM/(paired?asF(hb):db));
        const bool fringe=paired && !outside && (fa&hb&17u)==17u && edgeZ>=k.dPw();
        z=fringe?edgeZ:std::max(k.dPw(),b.distance(zb));
        bh=fringe?nearB:b.inf;rgb=H.s->c.sample(bh);sources=2;
        return true;
    }
    if(remote) {
        if(rejectedOnly || za>=.30f || zb>=.30f || (tags&14u)!=0u ||
           (asU(da)&asU(db)&32u)==0u)return false;
        const f2 ua=a.uv(za),ub=b.uv(zb);
        if(!inside(ua) || !inside(ub))return false;
        const float d0=asF(sourceBits(F,ua)),d1=asF(sourceBits(H,ub));
        if((asU(d0)&46u)!=32u || (asU(d1)&46u)!=32u ||
           !(d0>F.nearM/.30f && d1>H.nearM/.30f && std::max(d0,d1)<=1.0001f))return false;
        if(zb<1.03f*H.nearM && H.nearM>1.5f*zb*d1)return false;
        z=std::max(k.dPw(),b.distance(zb));
        if(!(z<.35f))return false;
        const f3 own=H.s->c.sample(b.inf);
        if(shift<.001f && (asU(db)&16u)!=0u) {
            const f3 diff=decision(k,own)-decision(k,F.s->c.sample(a.inf));
            if(std::max({fabsf(diff.x),fabsf(diff.y),fabsf(diff.z)})>.09f)return false;
        }
        rgb=own;sources=2;bh=b.inf;
        if(shift<.012f && fabsf(zb*d1-H.nearM)<.045f*d1) {
            const f3 back=H.s->c.sample(ub),live=F.s->c.sample(ua);
            auto mid=[](float c,float a,float b){return std::min(std::max(c,std::min(a,b)),std::max(a,b));};
            rgb={mid(live.x,own.x,back.x),mid(live.y,own.y,back.y),mid(live.z,own.z,back.z)};
            sources=3;ah=ua;
        }
        return true;
    }
    bool edgeOnly=rejectedOnly || (asU(db)&46u)!=32u || zb>=.32f;
    const bool small=shift<=.004f && rot<.003f && zb<.60f && (tags&14u)==0u &&
                     (((asU(db)&32u)!=0u) || ((asU(da)&32u)!=0u && za<.42f));
    if(rejectedOnly && !small && shift<=.020f && rot<.003f && zb<.125f && za<.13f &&
       (tags&14u)==0u && (asU(db)&asU(da)&32u)!=0u) {
        const auto aEdge=a.uv(za),mid=b.uv(zb*2),nearer=b.uv(zb*1.5f);
        if(!inside(aEdge)||!inside(mid)||!inside(nearer))return false;
        const float fillA=F.s->d.load(F.dx(aEdge.x),F.dy(aEdge.y));
        const float d0=H.s->d.load(H.dx(mid.x),H.dy(mid.y)),d1=H.s->d.load(H.dx(nearer.x),H.dy(nearer.y));
        if(((asU(fillA)|asU(d0)|asU(d1))&14u)!=0 || !(fillA>0 && std::min(d0,d1)>0 && std::max(d0,d1)<1.0001f))return false;
        z=std::max(k.dPw(),b.distance(H.nearM/std::min(d0,d1)));
        if(!(z<1.5f))return false;
        const f3 x=H.s->c.sample(mid),y=H.s->c.sample(nearer),live=F.s->c.sample(aEdge);
        auto luma=[](f3 a){return a.x*54+a.y*183+a.z*19;};
        const bool first=luma(x-y)<=0;
        const f3 local=first?x:y;
        const bool held=luma(local-live)<=0;
        rgb=held?local:live;sources=held?2:1;bh=first?mid:nearer;ah=aEdge;
        return true;
    }
    if(rejectedOnly && !small)return false;
    int count=0;
    for(int i:{0,2,4,6}) {
        const auto side=adir(i);
        const float d=H.s->d.load(bx+side.x,by+side.y);
        if((asU(d)&46u)==32u && fabsf(zb*d-H.nearM)<.008f*d)++count;
    }
    edgeOnly=edgeOnly || count<3;
    const auto ua=a.uv(za),ub=b.uv(zb);
    if(!edgeOnly && ((asU(da)&46u)!=32u || za>=.45f)) {
        const float dd=inside(ua)?F.s->d.load(F.dx(ua.x),F.dy(ua.y)):0;
        edgeOnly=!((asU(dd)&46u)==32u && dd>0 && fabsf(F.nearM-zb*dd)<.09f*dd && F.nearM<.28f*dd);
    }
    if(edgeOnly && !small) {
        if(rot>=.007f || (tags&14u)!=0u || (asU(db)&32u)==0u)return false;
        f2 at=b.inf;
        float depth=zb;
        if(shift<=.012f) {
            if(za>=cfg.bandM || zb>=2.f || (asU(da)&32u)==0u)return false;
            at=b.uv(2.f*zb);
            if(!inside(at))return false;
            const float d=asF(sourceBits(H,at));
            if((asU(d)&46u)!=32u || !(d>H.nearM*.5f && d<=1.0001f))return false;
            depth=H.nearM/d;
        } else {
            if(cfg.surfaceAgeMs>25 || zb>=.15f)return false;
            const f2 edge=a.uv(zb);
            if((edge.x>=0 && edge.x<1) || edge.y<=0 || edge.y>=1)return false;
            const float d=asF(sourceBits(F,{sat(edge.x),sat(edge.y)}));
            if((asU(d)&46u)!=32u || !(d>F.nearM/.18f && d<=1.0001f))return false;
        }
        z=std::max(k.dPw(),b.distance(depth));
        if(!(z<2.f))return false;
        rgb=H.s->c.sample(at);sources=2;bh=at;
        return true;
    }
    z=std::max(k.dPw(),b.distance(zb));
    if(edgeOnly) {
        if(!small || !(z<.60f))return false;
        rgb=H.s->c.sample(b.inf);sources=2;bh=b.inf;
        return true;
    }
    if(!(z<.35f))return false;
    auto smooth=[](float a,float b,float v){float s=sat((v-a)/(b-a));return s*s*(3-2*s);};
    float stay=smooth(.0005f,.003f,shift)*(1-smooth(.010f,.035f,shift));
    f3 axial=H.s->c.sample(b.inf);
    rgb=lerp3(axial,H.s->c.sample(t),stay);sources=2;bh=stay>.5f?t:b.inf;
    const float span=smooth(.0025f,.005f,shift)*(1-smooth(.011f,.020f,shift))*
        (1-smooth(.0008f,.0038f,rot))*(1-smooth(.111f,.138f,zb));
    if(inside(ua) && inside(ub) && span>0) {
        f3 other=F.s->c.sample(ua),back=H.s->c.sample(ub);
        auto mid=[](float c,float a,float b){return std::min(std::max(c,std::min(a,b)),std::max(a,b));};
        f3 m{mid(other.x,axial.x,back.x),mid(other.y,axial.y,back.y),mid(other.z,axial.z,back.z)};
        rgb=lerp3(rgb,m,span);ah=ua;sources=3;
    }
    return true;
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

// A drawn weapon can expose another unmarked surface in front
// of the garment. Keep both the active blade and its guard out of
// this decision. Check one common 2x2 block for color and the
// whole 3x3 footprint for depth. At a fold require a neighboring
// hit, no closer fresh surface, and keep the current depth.
static int torsoCover(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                      f2 t,const Cand& f,const Cand& h) {
    if(!cfg.material || !(cfg.ownership&8u) || !cfg.handsStill || k.P(CD_)[10]<.42f ||
       !cfg.enabled(afw_live::TransparentFresh) || !g_trComp || k.prm2(3)<=0 || k.prm4(3)<=.5f ||
       !f.ok || !f.fg || !h.ok || h.fg || h.err>.2f || h.tz<=.38f || h.tz>=.60f ||
       f.tz<=1.03f*h.tz+.01f || f.tz>=.85f)return 0;
    const auto& pair=*cfg.material;const auto& torso=pair.j[2];
    if(!(pair.j[3].f[3]>0 && pair.j[1].h[3]==0 && pair.tip[3]==1 &&
         pair.j[0].h[3]>0 && pair.j[0].h[3]<=24 && torso.f[3]>0))return 0;
    const f3 point=pos(k,CB_)+rotR(k,CB_,ray(k,CB_,h.su))*h.sz;
    const f3 local=point-xyz(torso.f),shift=xyz(torso.h)-xyz(torso.f);
    const float inverse[]={-torso.q[0],-torso.q[1],-torso.q[2],torso.q[3]};
    const f3 residual=qrotS(inverse,local-shift)-local;
    const f3 offset=point-xyz(pair.j[3].f),blade=xyz(pair.tip)-xyz(pair.j[3].f);
    const float s=sat(dot3(offset,blade)/std::max(1.e-8f,squared(blade)));
    const float u=(h.su.x-t.x)*k.sz(0),v=(h.su.y-t.y)*k.sz(1);
    if(!(squared(local)<.40f*.40f && squared(offset)>.20f*.20f &&
         squared(offset-blade*s)>.08f*.08f && squared(shift)<.001f*.001f &&
         squared(xyz(torso.q))<.000001f && squared(residual)<1.e-6f*h.tz*h.tz &&
         u*u+v*v<4.f && squared(pos(k,CB_)-pos(k,CD_))<.001f*.001f))return 0;
    f2 uv;float z;
    if(!mapToCam(k,point+residual,CA_,uv,z) || !inside(uv))return 0;
    const int x=F.dx(uv.x),y=F.dy(uv.y),a=H.dx(h.su.x),b=H.dy(h.su.y);
    if(x<1 || y<1 || a<1 || b<1 || x>=F.dw-1 || y>=F.dh-1 || a>=H.dw-1 || b>=H.dh-1)return 0;
    const u32 fa=sourceBits(F,uv),hb=sourceBits(H,h.su);
    const float error=asF(fa)*z-F.nearM;
    const bool direct=fabsf(error)<.005f*asF(fa);
    if(((fa|hb)&62u)!=0u || (sourceBits(F,f.su)&62u)!=32u ||
       !(error<.005f*asF(fa) && error>-.03f*F.nearM && fabsf(asF(hb)*h.sz-H.nearM)<.003f*asF(hb)))return 0;
    int agree=0;
    const float limit=direct?.020f:.035f;
    auto same=[&](int dx,int dy){
        const auto m=F.s->d.bits(x+dx,y+dy),n=H.s->d.bits(a+dx,b+dy);
        return !((m|n)&62u) && fabsf(asF(m)-asF(fa))<limit*asF(fa) &&
               fabsf(asF(n)-asF(hb))<limit*asF(hb);
    };
    auto fresh=[&](int dx,int dy){
        const float v=F.s->d.load(x+dx,y+dy);
        return fabsf(v*z-F.nearM)<.005f*v;
    };
    for(int dx:{-1,1})for(int dy:{-1,1})
        agree+=same(dx,0) && same(0,dy) && same(dx,dy) &&
               (direct || fresh(dx,0) || fresh(0,dy) || fresh(dx,dy));
    return direct && agree==4?2:(agree!=0);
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
// A seated hilt crossing the bottom of a level view must be
// supported by both measured footprints without an actor or effect.
static bool seatTile(const SrcCam& s,f2 uv,float d,bool requireMoving=false,float tolerance=.015f) {
    const int x=s.dx(uv.x),y=s.dy(uv.y);
    if(x<1 || y<1 || x>=s.dw-1 || y>=s.dh-1)return false;
    for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i) {
        const float n=s.s->d.load(x+i,y+j);
        if((asU(n)&(requireMoving?62u:46u))!=(requireMoving?16u:0u) || !(fabsf(n-d)<tolerance*d))return false;
    }
    return true;
}

// Preserve the partial-coverage fallback at a moving edge. Only
// fully covered, paired interior contacts can replace distant depth.
static bool solidHilt(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                      f2 t,f2 uv,float z) {
    if(!(z>.13f && z<.42f && cfg.material->tip[3]==1.f &&
         cfg.material->j[0].h[3]<=24.f))return false;
    const InverseRay ra(k,CA_,t);
    const float az=-ra.origin.z-ra.dir.z*z;
    if(!(az>F.nearM && ra.dir.z<-.001f))return false;
    const f2 fs=ra.uv(az);
    if(!inside(fs))return false;
    const auto& h=cfg.material->j[3];
    const bool small=squared(xyz(h.h)-xyz(h.f))<2.25e-6f;
    return seatTile(F,fs,asF(sourceBits(F,fs)),small) && seatTile(H,uv,asF(sourceBits(H,uv)),small);
}

// Resolve the parked grip from paired raw surfaces. The socket bounds the
// search; it never supplies a depth or a color.
static bool parked(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
        f2 t,const Cand& f,f2& outUV,float& outZ,bool retry=false) {
    if(!cfg.material || (cfg.ownership&12u)!=12u || cfg.material->j[3].h[3]!=1.f || !f.ok ||
       !afw_surface::ready(*cfg.material) ||
       cfg.material->j[3].f[3]!=0.f || cfg.material->j[1].h[3]!=0.f ||
       !g_trComp || k.prm2(3)<=0 || k.prm4(3)<=.5f || !cfg.enabled(afw_live::TransparentFresh) ||
       k.P(CD_)[7]!=0 || k.P(CD_)[11]!=0)return false;
    const auto& h=cfg.material->j[3];
    const bool low=!retry && k.P(CD_)[10]<.42f;
    const float move=squared(xyz(h.h)-xyz(h.f));
    if(low && !(f.fg && f.tz>.18f && f.tz<.85f && F.hero && H.hero && cfg.heldMoveBit &&
          cfg.enabled(afw_live::MovingWorld) && k.prm3(2)>.5f &&
          cfg.material->tip[3]==1.f && cfg.material->j[0].h[3]<=24.f &&
          move<.008f*.008f && squared(xyz(h.q))<.0001f))return false;
    const float limit=std::min(.04f,.0015f*cfg.material->j[0].h[3]);
    if(!f.fg && (!(move>=(retry?.00075f*.00075f:2.25e-6f) && move<limit*limit) || squared(xyz(h.q))>.0003f ||
       !F.hero || !H.hero || !cfg.heldMoveBit ||
       !cfg.enabled(afw_live::MovingWorld) || k.prm3(2)<=.5f || !(f.tz<1e29f)))return false;
    const f3 dir=rotR(k,CD_,ray(k,CD_,t));
    if(dir.y>=-.28f)return false;
    const f3 r=xyz(cfg.material->tip)-xyz(h.f),o=pos(k,CD_)-xyz(h.f);
    const float l=squared(r),dd=squared(dir);
    if(!(l>.11f*.11f && l<.60f*.60f))return false;
    const float a=dot3(r*.45f-o,dir)/dd;
    if(a<.02f || squared(o+dir*a-r*.45f)>.58f*l || f.tz<a-.72f*sqrtf(l))return false;
    if(sourceBits(F,f.su)&((retry && move<2.25e-6f)?62u:14u))return false;
    const f3 u=rotT(k,CB_,xyz(h.h)+qrotS(h.q,o)-pos(k,CB_));
    const f3 v=rotT(k,CB_,qrotS(h.q,dir));
    if(u.z+v.z*a>=-H.nearM || v.z>=-.001f)return false;
    const f2 s0=proj(k,CB_,u+v*a);
    if(!inside(s0))return false;
    const u32 b0=sourceBits(H,s0);
    if((b0&46u) || !(asF(b0)>1.e-7f))return false;
    const float t0=(-H.nearM/asF(b0)-u.z)/v.z;
    const f2 s=proj(k,CB_,u+v*t0);
    if(!inside(s))return false;
    const u32 b=sourceBits(H,s);
    if((b&46u) || !(asF(b)>1.e-7f))return false;
    const float z=(-H.nearM/asF(b)-u.z)/v.z;
    if(z<=.04f)return false;
    const bool equal=!f.fg && fabsf(f.tz-z)<.0025f;
    if(f.fg ? f.tz<=z*1.018f+.004f : (!equal && f.tz<z+.25f))return false;
    const f2 uv=proj(k,CB_,u+v*z);
    if(!inside(uv) || H.dx(uv.x)!=H.dx(s.x) || H.dy(uv.y)!=H.dy(s.y))return false;
    const f3 p=o+dir*z;
    const float along=dot3(p,r)/l,radius=squared(p-r*along);
    bool fits=(along>=-.014f && along<=1.06f && radius<.090f*.090f*l) ||
              (along>=-.09f && along<-.014f && radius<.20f*.20f*l);
    if((low || (retry && move<2.25e-6f)) && !(fits && along>=0 && along<=1.03f && z>=std::max(k.dPw(),.13f) &&
                 z<.42f && f.tz>z+.05f))return false;
    if(!fits) {
        // Use this companion grip estimate only to bound the raw, paired test.
        const float horizontal=r.x*r.x+r.z*r.z;
        if(horizontal<.1f*l)return false;
        const f3 x=f3{-r.z,0,r.x}*sqrtf(l/horizontal);
        const f3 y=f3{-x.z*r.y,x.z*r.x-x.x*r.z,x.x*r.y}*(1.f/sqrtf(l));
        const f3 j=p-(x*.240f-y*.225f-r*.040f),w=x*.288f-y*.091f+r*.533f;
        if(!(squared(j-w*sat(dot3(j,w)/squared(w)))<.08f*.08f*l))return false;
    }
    const InverseRay rayA(k,CA_,t);
    const float az=-rayA.origin.z-rayA.dir.z*z;
    if(az<=F.nearM || rayA.dir.z>=-.001f)return false;
    const f2 fs=rayA.uv(az);
    if(!inside(fs))return false;
    const u32 m=sourceBits(F,fs);
    if((m&46u) || !(fabsf(asF(m)*az-F.nearM)<asF(m)*.004f+.018f*F.nearM))return false;
    if(low) {
        if(move>=.00075f*.00075f && (m&b&16u)==0u)return false;
        if(!(fabsf(asF(m)*az-F.nearM)<.003f*asF(m) &&
             seatTile(F,fs,asF(m)) && seatTile(H,uv,asF(b))))return false;
    }
    if(!f.fg) {
        if((b&62u)!=16u || (m&62u)!=16u || fabsf(asF(m)*az-F.nearM)>=asF(m)*.003f)return false;
        if(equal && (f.err>.25f || F.dx(f.su.x)!=F.dx(fs.x) || F.dy(f.su.y)!=F.dy(fs.y)))return false;
        auto ring=[](const SrcCam& view,f2 at,float d,int exposed) {
            const int x=view.dx(at.x),y=view.dy(at.y);
            if(x<1 || y<1 || x>=view.dw-1 || y>=view.dh-1)return false;
            for(int i=0;i<4;++i) {
                const int side=(i&1)?1:-1;
                const float n=view.s->d.load(x+(i<2?side:0),y+(i<2?0:side));
                if((asU(n)&62u)==16u && fabsf(n-d)<.015f*d)continue;
                if(i>=2 || side!=exposed || (asU(n)&62u)!=0u || !(n>1.e-7f &&
                   n*(view.nearM+.25f*d)<view.nearM*d))return false;
            }
            return true;
        };
        const float dx=(f.su.x-fs.x)*F.dw,dy=(f.su.y-fs.y)*F.dh;
        const int exposed=retry && fabsf(dx)>std::max(2.f,4.f*fabsf(dy)) ? (dx>0?-1:1) : 0;
        if(!ring(F,fs,asF(m),exposed) || !ring(H,uv,asF(b),0))return false;
        if(retry) {
            const u32 fd=F.s->d.bits(int(fs.x*F.dw),int(fs.y*F.dh));
            const u32 hd=H.s->d.bits(int(uv.x*H.dw),int(uv.y*H.dh));
            if((fd&62u)!=16u || (hd&62u)!=16u ||
               !(fabsf(asF(fd)-asF(m))<.015f*asF(m) && fabsf(asF(hd)-asF(b))<.015f*asF(b)))return false;
        }
    }
    outUV=uv;outZ=equal?f.tz:z;
    return true;
}
// Mirror r3lowHilt. Neither unjittered center may contradict
// the stale center or either of the two measured depth rings.
static bool lowHilt(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                    f2 t,const Cand& f,const Cand& h,bool stale,f2& uv,float& z) {
    if(cfg.handsStill || !stale || !(k.k[7]<40) || k.P(CD_)[10]>=.42f || !h.ok || h.fg || !f.ok || f.fg || h.err>.20f ||
       !(h.tz>.13f && h.tz<.70f && f.tz>h.tz+.25f) ||
       (sourceBits(H,h.su)&62u)!=16u)return false;
    if(!(parked(k,F,H,cfg,t,f,uv,z,true) && fabsf(z-h.tz)<=.003f && z>=k.dPw()))return false;
    const auto& mount=cfg.material->j[3];
    if(squared(xyz(mount.h)-xyz(mount.f))>=2.25e-6f)return true;
    // A small socket displacement may still move the image several
    // guide cells. Check the original ray as well as the tracked hit.
    const float dx=(uv.x-h.su.x)*H.dw,dy=(uv.y-h.su.y)*H.dh;
    f2 check;float expected;
    const f3 point=pos(k,CB_)+rotR(k,CB_,ray(k,CB_,h.su))*h.sz;
    if(!(cfg.material->tip[3]==1.f && cfg.material->j[0].h[3]<=24.f && dx*dx+dy*dy>4.f &&
         mapToCam(k,point,CA_,check,expected) && inside(check)))return false;
    const u32 d=sourceBits(F,check);
    return (d&62u)==16u && fabsf(asF(d)*expected-F.nearM)<.003f*asF(d);
}
static float lowCoverage(float tz,float measured,float stale,f3 delta) {
    if(!(tz>measured+.25f && tz<1.e29f))return 0;
    const float weight=.25f*sat((.003f-fabsf(measured-stale))/.0015f);
    const float span=std::max({6.f/255.f,fabsf(delta.x),fabsf(delta.y),fabsf(delta.z)});
    return std::min(weight,(6.f/255.f)/span);
}
// A measured upper garment beyond the fresh horizontal field
// follows the chest. Keep the held geometry and validate the new
// color footprint on a continuous sheet of the same moving actor.
static f2 garmentEdge(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                      const Cand& f,const Cand& h,f2 t) {
    if(!cfg.material || cfg.handsStill || !H.g || H.g->mask!=3u || !F.hero || !H.hero ||
       k.prm2(3)<=0 || k.P(CD_)[10]<=.70f || f.ok || !f.have || !f.fg || h.err>.20f ||
       h.tz<=.16f || h.tz>=.225f || fabsf(f.tz-h.tz)>.008f)return h.su;
    const auto& pair=*cfg.material;const auto* j=pair.j;
    if(j[3].f[3]!=0 || j[3].h[3]!=1 || j[1].h[3]!=0 || pair.tip[3]!=1 ||
       j[0].h[3]<=0 || j[0].h[3]>17 || j[0].f[3]*j[1].f[3]*j[2].f[3]*j[4].f[3]*j[5].f[3]<=0)return h.su;
    const f3 p=pos(k,CD_)+rotR(k,CD_,ray(k,CD_,t))*h.tz;
    const f3 rel=p-xyz(j[2].f),shift=xyz(j[2].h)-xyz(j[2].f),camera=pos(k,CB_)-pos(k,CD_);
    const float dt2=j[0].h[3]*j[0].h[3],motion=squared(shift);
    if(rel.y<=.14f || rel.y>=.22f || squared(rel)<.28f*.28f || squared(rel)>.36f*.36f ||
       std::min(squared(p-xyz(j[0].f)),squared(p-xyz(j[1].f)))<.32f*.32f ||
       motion<=1.6e-9f*dt2 || motion>=2.5e-7f*dt2 || motion>=.006f*.006f ||
       squared(xyz(j[2].q))>=1.e-7f || squared(camera-shift)>=.00075f*.00075f ||
       squared(xyz(k.P(CB_)+12)-xyz(k.P(CD_)+12))+squared(xyz(k.P(CB_)+4)-xyz(k.P(CD_)+4))>=.0005f*.0005f)return h.su;
    f2 u;float z;
    if(!mapToCam(k,p,CA_,u,z) || u.y<0 || u.y>=1 || (u.x>=0 && u.x<1))return h.su;
    const f3 old=xyz(j[2].h)+qrotS(j[2].q,rel);
    if(!mapToCam(k,old+(camera-(old-p))*.25f,CB_,u,z) || !inside(u))return h.su;
    const int x=H.dx(u.x),y=H.dy(u.y);
    if(x<1 || y<1 || x>=H.dw-1 || y>=H.dh-1)return h.su;
    for(int i=-1;i<=1;++i)for(int r=-1;r<=1;++r){
        const float d=H.s->d.load(x+i,y+r);
        if((asU(d)&62u)!=48u || !(fabsf(d*z-H.nearM)<d*(.0035f*z+.00035f)))return h.su;
    }
    // Preserve the proven outer footprint. Follow the torso closer
    // only while the color remains in the same measured guide cell.
    f2 adjusted;
    if(mapToCam(k,old+(camera-(old-p))*.125f,CB_,adjusted,z) &&
       H.dx(adjusted.x)==x && H.dy(adjusted.y)==y)return adjusted;
    return u;
}
// Mirror r3body. Resolve a second, ungripped held ray at the chest.
// This path takes its color directly from the matched original eye.
static bool body(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,f2 t,
                 const Cand& f,float& gapZ,f2& uv,float& z,bool& fg,bool* fringe=nullptr,bool* recent=nullptr,const Seed& anchor={}) {
    if(recent)*recent=false;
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
    const float angular=depth(r.inf);
    const f2 q=at(angular);
    float d=depth(q);
    if(!(d>1e-7f))return false;
    uv=at(d);
    bool exact=in(r.inf) && in(uv) && H.dx(uv.x)==H.dx(q.x) && H.dy(uv.y)==H.dy(q.y);
    z=r.distance(H.nearM/d);
    if(z<=1e-5f)return false;
    fg=(asU(d)&32u)!=0u;
    if(f.ok && !f.fg && f.tz*1.05f+.01f<z)return false;
    const u32 fresh=f.have?sourceBits(F,f.su):0u;
    // The initial angular sample can see a marked near fold while
    // its static retry hits backing cloth. Only use this first depth
    // as a proposal for the exact moving-surface solve below.
    if(!cfg.handsStill && cfg.material && cfg.material->j[3].f[3]==0.f &&
       cfg.material->j[3].h[3]==1.f && cfg.material->tip[3]==1.f &&
       f.ok && f.fg && (fresh&63u)==49u && f.tz>.20f && f.tz<.245f && k.prm2(3)>0.f &&
       fg && z>.110f && z<.32f && (z>=.145f || (asU(d)&47u)!=32u) &&
       (asU(angular)&63u)==48u && angular>1e-7f) {
        const float nearZ=r.distance(H.nearM/angular);
        if(nearZ>.110f && nearZ<.145f && f.tz>nearZ+.048f) {
            d=angular;z=nearZ;uv=q;exact=false;
        }
    }
    const u32 bits=asU(d)|fresh;
    // Mirror the close unmarked surface check in r3body.
    if(exact && !fg && f.ok && (f.fg || (asU(d)&16u)) &&
       z>.38f && z<.80f && f.tz>1.03f*z+.01f &&
       (cfg.ownership&8u) && cfg.material && cfg.material->j[0].h[3]>0.f && cfg.material->j[0].h[3]<=50.f &&
       !(bits&14u) && g_trComp && k.prm2(3)>0.f && k.prm4(3)>.5f &&
       cfg.enabled(afw_live::TransparentFresh) && k.P(CD_)[7]==0.f && k.P(CD_)[11]==0.f) {
        const InverseRay a(k,CA_,t);
        const float expected=-a.origin.z-a.dir.z*z;
        if(a.dir.z<-.001f && expected>.1f && in(a.uv(expected))) {
            const float d0=asF(sourceBits(F,a.uv(expected)));
            auto agree=[&](float q){return !(asU(q)&46u) && fabsf(q*expected-F.nearM)<.02f*F.nearM+.002f*q;};
            if(agree(d0)) {
                const f2 stepUV=a.uv(F.nearM/d0);
                const float d1=asF(sourceBits(F,stepUV));
                const f2 hit=a.uv(F.nearM/std::max(1.e-7f,d1));
                if(agree(d1) && in(hit)) {
                    const int ax=F.dx(stepUV.x),ay=F.dy(stepUV.y);
                    const bool solved=F.dx(hit.x)==ax && F.dy(hit.y)==ay;
                    u32 marks;float lo;
                    const float hi=ridgeTile(H,H.dx(q.x),H.dy(q.y),marks,&lo);
                    const bool full=!(marks&46u) && lo*1.035f>d && hi<1.035f*d;
                    if(solved && full) {
                        const bool moved=((asU(d)|asU(d1))&16u)!=0u;
                        if(recent)*recent=moved;
                        if(moved)uv=hit;
                        z=a.distance(F.nearM/d1);
                        return true;
                    }
                    // Motion can use only the exact, fully supported fresh ray.
                    const auto& pose=*cfg.material;
                    const auto& grip=*H.g;
                    const auto& torso=pose.j[2];
                    const float hand=std::max(squared(xyz(grip.a[0])-xyz(grip.b[0])),
                                              squared(xyz(grip.a[1])-xyz(grip.b[1])));
                    const float chest=squared(xyz(torso.f)-xyz(torso.h));
                    const bool quiet=cfg.handsStill && hand<.0005f*.0005f && chest<.003f*.003f &&
                       hi<1.01f*d && !((marks|bits|asU(d0)|asU(d1))&30u) &&
                       (solved || (full && fabsf(d1-d0)<.01f*d1 &&
                         fabsf((hit.x+F.jitter.x)*F.dw-(ax+.5f))<=.6f &&
                         fabsf((hit.y+F.jitter.y)*F.dh-(ay+.5f))<=.6f));
                    const bool moving=!cfg.handsStill && solved && hand<.004f*.004f && chest<.004f*.004f &&
                       ((asU(d)|asU(d1))&16u) && !(marks&14u) && lo*2>d && hi<1.035f*d;
                    if(f.fg && (quiet || moving) && pose.j[3].f[3]==0 && torso.f[3]>0 && pose.j[1].h[3]==0 &&
                       squared(xyz(grip.q[0]))<.000001f && squared(xyz(grip.q[1]))<.000001f &&
                       squared(xyz(torso.q))<.000001f) {
                        u32 maskA;float lowA;
                        const float highA=ridgeTile(F,ax,ay,maskA,&lowA);
                        if(!(maskA&(moving?14u:30u)) && highA*expected<1.035f*F.nearM &&
                           (full || (!(maskA&32u) && lowA*expected*1.035f>F.nearM))) {
                            bool clear=true;
                            for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i) {
                                float nb=H.s->d.load(clampi(H.dx(q.x)+i,0,H.dw-1),clampi(H.dy(q.y)+j,0,H.dh-1));
                                if((asU(nb)&32u) || nb*(moving?1.035f:1.01f)<=d)clear=false;
                            }
                            if(clear) {
                                if(moving) {
                                    if(recent)*recent=true;
                                    uv=hit;
                                    z=a.distance(F.nearM/d1);
                                }
                                return true;
                            }
                        }
                    }
                }
            }
        }
    }
    // A translating torso can expose a larger near fold even when
    // both guides are opaque. Both movers must be marked independently.
    const bool lateral=!cfg.handsStill && cfg.material && k.prm2(3)>0 && f.ok && f.fg &&
                       (asU(d)&62u)==48u && (fresh&62u)==48u && z<.12f &&
                       f.tz<.20f && f.tz>z+.02f && squared(xyz(cfg.material->j[2].q))<1.e-8f;
    // A sheathed chest can move less than one guide texel while
    // revealing a much farther layer in the opposite eye.
    const bool chest=!lateral && z>.110f && (asU(d)&47u)==32u && (fresh&47u)==33u &&
                     (bits&16u) && z<.145f && f.tz>.18f && f.tz<.245f && f.tz>z+.048f;
    const bool partial=lateral || (k.prm2(3)>0 && (bits&15u));
    // The lower chest can cross the near plane on a vertical nod.
    // Require an opaque mover in B and the separate torso proof below.
    const bool nod=!cfg.handsStill && (asU(d)&63u)==48u && (fresh&63u)==49u &&
                   z<.12f && f.tz<.16f && f.tz>z+.02f;
    // The untracked ray can step to a neighboring texel on a near
    // fold. Permit that start only when the tracked ray below locks
    // to one texel, with the whole moving footprint supporting it.
    const bool adjacent=chest && (asU(d)&63u)==48u && (fresh&63u)==49u &&
        in(uv) && in(r.inf) && in(q) && abs(H.dx(uv.x)-H.dx(q.x))<=1 && abs(H.dy(uv.y)-H.dy(q.y))<=1;
    // With both grips parked, static chest cloth can be absent from
    // the other eye. Keep one continuous surface behind the sword.
    const bool parkedFold=cfg.handsStill && cfg.material && cfg.material->j[3].f[3]==1.f &&
        cfg.material->j[3].h[3]==0.f && (asU(d)&63u)==32u && (fresh&63u)==33u &&
        z>.12f && z<.15f && f.tz>.15f && f.tz<.2f && f.tz>z+.03f;
    // At the last garment column the usual held candidate may land on
    // the distant scene. Track one column inward and verify both sides.
    const bool hem=cfg.handsStill && !f.ok && f.have && f.fg && f.err>8.f &&
        (asU(d)&62u)==48u && (fresh&62u)==48u && z>.175f && z<.225f &&
        f.tz>.15f && f.tz<.215f && fabsf(f.tz-z)<.035f;
    if(partial && !((exact || adjacent) && fg && (f.ok || hem) && f.fg && (fresh&32u) && (bits&46u)==32u &&
       z>k.dPw() && z<.25f && (hem || f.tz-z>.03f*f.tz+.005f) && f.tz<.60f &&
       (cfg.handsStill || nod || lateral || chest) && (cfg.ownership&8u) && cfg.material && g_trComp &&
       (parkedFold || (cfg.material->j[3].f[3]==0.f && (cfg.material->j[3].h[3]==1.f || (lateral && cfg.material->j[3].h[3]==0.f)))) &&
       k.prm4(3)>.5f && cfg.enabled(afw_live::TransparentFresh) &&
       k.P(CD_)[7]==0.f && k.P(CD_)[11]==0.f))return false;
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
    // At rest even a motion mark can alternate on a stationary surface.
    // A low coverage bit can still describe continuous armor close to
    // the wearer. A closer fold in A may hide it only if the blocker
    // is independently visible on another ray in B.
    if(partial) {
        const auto& pair0=*cfg.material;const auto& j=pair0.j[2];
        const f2 travel{(uv.x-t.x)*k.sz(0),(uv.y-t.y)*k.sz(1)};
        const f3 rel=p-xyz(j.f),shift=xyz(j.h)-xyz(j.f)+qrotS(j.q,rel)-rel;
        // A close, moving garment can remain visible through the near
        // clip interval while the other eye sees only its backing.
        const bool rim=cfg.handsStill && (asU(d)&62u)==48u && (fresh&62u)==48u && (bits&1u) &&
                        f.tz>.145f && f.tz<.185f && f.tz>z+.048f &&
                        z>k.dPw()+.0002f && z<k.dPw()+.005f &&
                        squared(shift)>.00015f*.00015f && squared(rel)>.315f*.315f &&
                        std::min(squared(p-newL),squared(p-newR))>.44f*.44f;
        if(parkedFold) {
            const f3 grip=p-xyz(pair0.j[3].f),blade=xyz(pair0.tip)-xyz(pair0.j[3].f);
            if(!(settled && exact && pair0.j[0].h[3]<=17.f && squared(pair)<.0001f*.0001f &&
                 distance2<.0001f*.0001f && squared(pos(k,CB_)-pos(k,CD_))<.0001f*.0001f &&
                 squared(shift)<.0006f*.0006f && squared(xyz(j.q))<.00018f*.00018f &&
                 squared(rel)>.25f*.25f && squared(rel)<.31f*.31f &&
                 std::min(squared(p-newL),squared(p-newR))>.30f*.30f &&
                 squared(grip)>.25f*.25f && dot3(grip,blade)<0.f))return false;
        }
        // The lower fold can move slightly even with a fixed camera
        // and stationary grips. Require a measured tracked contact.
        const bool rest=!motion && z>k.dPw()+.0002f && z<.115f && f.tz>.24f &&
            squared(pos(k,CB_)-pos(k,CD_))<1.e-10f &&
            distance2<1.e-8f && squared(shift)<.00025f*.00025f && squared(xyz(j.q))<.00018f*.00018f &&
            squared(rel)>.315f*.315f &&
            std::min(squared(p-newL),squared(p-newR))>.40f*.40f &&
            (squared(xyz(j.h)-xyz(j.f))>=1.e-8f || z<=k.dPw()+.002f);
        const bool travelProof=nod || lateral,track=hem || rim || (chest && squared(shift)>.00015f*.00015f) || travelProof || rest || z<=k.dPw()+.002f;
        if(!((exact || track) && together && close && timed && pair0.tip[3]==1.f && pair0.j[1].h[3]==0.f &&
             pair0.j[0].h[3]>0.f && pair0.j[0].h[3]<=24.f && j.f[3]>0.f &&
             squared(xyz(j.q))<(nod?.000004f:.000001f) && squared(rel)<.45f*.45f &&
             std::max(squared(xyz(g.q[0])),squared(xyz(g.q[1])))<.000001f))return false;
        // A shallow motion right at the near plane needs a tracked hit
        // on the same guide texel and a wider marked neighborhood.
        f2 hit=uv;float depthHit=z;
        float heldZ=H.nearM/d;
        if(track) {
            const float eye=squared(pos(k,CB_)-pos(k,CD_));
            if(!(pair0.j[0].h[3]<=17.f && squared(pair)<.0001f*.0001f &&
                 (rest || ((chest || eye>.0001f*.0001f) && squared(shift)>.00015f*.00015f))))return false;
            if(chest) {
                const f3 residual=shift+(newL-oldL);
                if(!(std::min(squared(p-newL),squared(p-newR))>.41f*.41f &&
                     squared(rel)>.29f*.29f && squared(rel)<.35f*.35f && distance2<.002f*.002f &&
                     squared(shift)<.002f*.002f && squared(xyz(j.q))<.00018f*.00018f &&
                     squared(residual)<.0009f*.0009f && eye<.002f*.002f))return false;
            } else if(lateral) {
                // Both measured wrists must share the torso translation.
                const f3 residual=shift+(newL-oldL);
                if(!(std::min(squared(p-newL),squared(p-newR))>.44f*.44f &&
                     squared(rel)<.35f*.35f && distance2<.004f*.004f &&
                     squared(shift)<.004f*.004f && squared(residual)<.0005f*.0005f &&
                     dot3(shift,pos(k,CB_)-pos(k,CD_))>0.f))return false;
            } else if(nod) {
                if(!(std::min(squared(p-newL),squared(p-newR))>.44f*.44f &&
                     squared(rel)<.315f*.315f && distance2<.002f*.002f &&
                     squared(shift)<.002f*.002f))return false;
            } else if(hem) {
                if(!(squared(rel)>.29f*.29f && squared(rel)<.36f*.36f &&
                     std::min(squared(p-newL),squared(p-newR))>.40f*.40f &&
                     distance2<.001f*.001f && squared(shift)<.0007f*.0007f &&
                     squared(xyz(j.q))<.00018f*.00018f && eye<.001f*.001f))return false;
            } else if(!((rest || rim || ((asU(d)&63u)==49u && (fresh&63u)==48u)) &&
                   squared(rel)<.36f*.36f && distance2<.001f*.001f &&
                   eye<.0006f*.0006f && squared(shift)<.0006f*.0006f))return false;
            const f3 sample=rotT(k,CB_,p+shift-pos(k,CB_)),v=rotT(k,CB_,qrotS(j.q,dir));
            if(!(sample.z<-.05f && v.z<-.5f))return false;
            const f2 aim=proj(k,CB_,sample);
            if(!inside(aim))return false;
            const u32 measured=sourceBits(H,aim);
            // A partially covered moving edge can resolve to a solid texel
            // just behind it. Require both initial coverage marks and ignore
            // the tag bits when comparing reverse depth. Lateral translation
            // still allows both transitions. All 25 taps must retain motion.
            const bool clears=rim && (fresh&asU(d)&1u) && (measured>>6)<(asU(d)>>6);
            if(((measured^asU(d)) & ((lateral || clears)?62u:63u))!=0u || !(asF(measured)>1.e-7f))return false;
            heldZ=H.nearM/asF(measured);
            float adjust=(-heldZ-sample.z)/v.z;
            depthHit=z+adjust;
            if(!(depthHit>k.dPw()+.0002f && depthHit<=(hem?.225f:chest?.145f:(travelProof || rest)?.12f:rim?k.dPw()+.005f:k.dPw()*(1.f+cfg.staleTol)) &&
                 heldZ>H.nearM+.0002f && heldZ<=(hem?.225f:chest?.145f:(travelProof || rest)?.12f:rim?H.nearM+.005f:H.nearM*(1.f+cfg.staleTol)) && fabsf(adjust)<(hem?.002f:chest?.060f*depthHit:lateral?cfg.staleTol*depthHit:.0007f)))return false;
            hit=proj(k,CB_,sample+v*adjust);
            // At most one more measured step across a guide boundary.
            // The new sample must have the same owner and lock exactly.
            if(H.dx(hit.x)!=H.dx(aim.x) || H.dy(hit.y)!=H.dy(aim.y)) {
                if(!chest || (asU(d)&63u)!=48u || (fresh&63u)!=49u || !inside(hit) ||
                   abs(H.dx(hit.x)-H.dx(aim.x))>1 || abs(H.dy(hit.y)-H.dy(aim.y))>1)return false;
                const u32 raw2=sourceBits(H,hit);
                if((raw2&63u)!=48u || !(asF(raw2)>1e-7f))return false;
                const float z2=H.nearM/asF(raw2);
                if(!(fabsf(z2-heldZ)<.0015f && z2>H.nearM+.0002f && z2<=.145f))return false;
                const f2 prev=hit;
                heldZ=z2;adjust=(-heldZ-sample.z)/v.z;depthHit=z+adjust;
                if(!(depthHit>k.dPw()+.0002f && depthHit<=.145f && fabsf(adjust)<.060f*depthHit))return false;
                hit=proj(k,CB_,sample+v*adjust);
                if(H.dx(hit.x)!=H.dx(prev.x) || H.dy(hit.y)!=H.dy(prev.y))return false;
            }
            const float sx=(hit.x-t.x)*k.sz(0),sy=(hit.y-t.y)*k.sz(1);
            if(chest ? sx*sx+sy*sy>36.f : travelProof ? (sy<6.f || fabsf(sx)>(lateral?.60f:.4f)*sy || sx*sx+sy*sy>(lateral?1024.f:4096.f)) : sx*sx+sy*sy>36.f)return false;
        } else if(!parkedFold && !(settled && squared(shift)<.001f*.001f*z*z &&
            travel.x*travel.x+travel.y*travel.y<.04f && squared(xyz(j.h)-xyz(j.f))<.0001f*.0001f))return false;
        f2 a;float expected;
        if(!mapToCam(k,pos(k,CD_)+dir*depthHit,CA_,a,expected) || a.y<0.f || a.y>=1.f)return false;
        if(a.x>=0.f && a.x<1.f) {
            if(motion || parkedFold || rest)return false;
            const u32 raw=sourceBits(F,a);
            if(!((raw&62u)==32u && asF(raw)*(expected*.985f-.005f)>F.nearM))return false;
            const f3 cover=pos(k,CA_)+(p-pos(k,CA_))*(F.nearM/(asF(raw)*expected));
            f2 other;float nearZ;
            if(!mapToCam(k,cover,CB_,other,nearZ) || !inside(other))return false;
            const float dx=(other.x-uv.x)*H.dw;
            const u32 occluder=sourceBits(H,other);
            if(!(fabsf(dx)>2.f && (occluder&62u)==32u &&
                 fabsf(asF(occluder)*nearZ-H.nearM)<.001f*asF(occluder)))return false;
        }
        const f2 ang=r.inf;
        const int x=H.dx(hit.x),y=H.dy(hit.y),r=(track || parkedFold) && !hem?3:1;
        if(x<r || y<r || x>=H.dw-r || y>=H.dh-r)return false;
        if(hem) {
            const int dx=a.x<0.f?-2:2;
            if(x+dx<0 || x+dx>=H.dw || (hit.x-t.x)*dx>=0.f)return false;
            if((x-H.dx(ang.x))*dx!=-2 || abs(y-H.dy(ang.y))>1)return false;
            for(int off=-1;off<=1;++off){
                const float raw=H.s->d.load(x+dx,y+off);
                if(!((asU(raw)&62u)==0u && raw>1.e-7f && raw*.8f<H.nearM))return false;
            }
        }
        for(int j=-r;j<=r;++j)for(int i=-r;i<=r;++i) {
            if((abs(i)>1)!=(abs(j)>1))continue;
            const float n=H.s->d.load(x+i,y+j);
            if((asU(n)&((track || parkedFold)?62u:46u))!=((track || parkedFold)?(asU(d)&62u):32u))return false;
            const float margin=(track && chest)?.014f*(heldZ+.1f):.006f*heldZ+.0006f;
            const float dz=n*heldZ-H.nearM;
            if(!(fabsf(dz)<n*margin)){
                // A sloping fold can be closer on the outer taps. Only
                // a separate moving foreground seed can attest this depth.
                if(!(std::abs(i)>1 && track && chest && !cfg.handsStill &&
                     (asU(d)&63u)==48u && (fresh&63u)==49u && f.tz>.20f && f.err<.25f &&
                     dz>0.f && dz<n*(.022f*(heldZ+.1f)) && anchor.ok && anchor.fg && !anchor.sheet &&
                     fabsf(anchor.z-depthHit)<.0005f))return false;
            }
        }
        uv=hit;z=depthHit;
        return true;
    }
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
// The stationary handle can lie behind the glove in the fresh eye.
static bool quietHilt(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,f2 t,const Cand& h,bool farFill=false,bool behind=false) {
    const auto& pair=*cfg.material;
    const auto& blade=pair.j[3];
    if(!(blade.f[3]>0 && pair.j[1].h[3]==0 && pair.j[0].h[3]>0 && pair.j[0].h[3]<=50) ||
       !cfg.worldEdges || !cfg.worldColorFootprint || k.prm2(3)<=0 ||
       !cfg.enabled(afw_live::ThinWorld) || !cfg.enabled(afw_live::TransparentFresh) ||
       !cfg.enabled(afw_live::WorldColorFootprint))return false;
    const float sx=(h.su.x-t.x)*k.sz(0),sy=(h.su.y-t.y)*k.sz(1);
    const float travel=squared(xyz(blade.f)-xyz(blade.h));
    const bool drift=travel>.0005f*.0005f;
    if(drift){
        if(travel>.0009f*.0009f || squared(xyz(blade.q))>=4.e-10f)return false;
        for(int i=0;i<2;i++)
            if(squared(xyz(H.g->a[i])-xyz(H.g->b[i]))>=1.e-10f ||
               squared(xyz(H.g->q[i]))>=4.e-10f)return false;
    }
    if(sx*sx+sy*sy>.04f ||
       squared(xyz(blade.q))>=.000001f)return false;
    const f3 p=pos(k,CB_)+rotR(k,CB_,ray(k,CB_,h.su))*h.sz;
    const f3 shaft=xyz(pair.tip)-xyz(blade.f),off=p-xyz(blade.h);
    const float along=dot3(shaft,off)/std::max(.0001f,squared(shaft));
    if(squared(shaft)<.09f || along>=0 || squared(off)>.20f*.20f ||
       squared(off-shaft*along)>.055f*.055f || squared(p-xyz(H.g->a[1]))>.10f*.10f)return false;
    const float radius2=squared(off-shaft*along);
    const bool original=!drift && radius2<=.048f*.048f && h.sz<.35f;
    const bool wrap=h.sz>.20f && h.sz<.30f && radius2>.044f*.044f && squared(off)>.14f*.14f;
    const bool neck=h.sz>=.30f && h.sz<.40f && radius2<.032f*.032f && squared(off)<.12f*.12f;
    const bool proof=behind && (wrap || neck) && sx*sx+sy*sy<.0004f;
    if(!original && !proof)return false;
    f2 uv;float z;
    if(!mapToCam(k,p,CA_,uv,z) || !inside(uv))return false;
    const u32 d=sourceBits(F,uv);
    const int x=H.dx(h.su.x),y=H.dy(h.su.y);
    if((d&62u)!=32u || x<1 || y<1 || x>=H.dw-1 || y>=H.dh-1)return false;
    const u32 b=H.s->d.bits(x,y);
    if(b&46u)return false;
    const bool narrow=squared(off-shaft*along)<=.044f*.044f;
    const bool covered=asF(d)*(z-.004f)>F.nearM;
    int count=0;
    int flat=0;
    bool marked=(b&63u)==16u,unmarked=true,glove=false;
    for(int j=0;j<4;j++){
        const u32 a=H.s->d.bits(x+(j==0?-1:j==1?1:0),y+(j==2?-1:j==3?1:0));
        const float diff=fabsf(asF(a)-asF(b));
        if(!(a&46u) && diff<.025f*asF(b))count++;
        marked=marked && (a&63u)==16u && diff<.010f*asF(b);
        unmarked=unmarked && !(a&62u) && diff<.020f*asF(b);
        if(!(a&62u) && diff<.005f*asF(b))flat++;
        if((a&62u)==32u && fabsf(asF(a)*F.nearM-asF(d)*H.nearM)<.004f*asF(a)*asF(d))glove=true;
    }
    if(b&16u)
        return !drift && farFill && narrow && covered && h.sz<.245f && asF(d)*(z-.035f)<F.nearM && marked;
    const bool seam=neck && flat==3 && glove;
    if(proof && (flat==4 || seam) && asF(d)*(z-.010f)>F.nearM && asF(d)*(z-(drift && neck?.025f:.035f))<F.nearM) {
        const int fx=F.dx(uv.x),fy=F.dy(uv.y);
        if(fx>=1 && fy>=1 && fx<F.dw-1 && fy<F.dh-1) {
            int neighbors=0;
            for(int j=0;j<4;j++){
                const u32 a=F.s->d.bits(fx+(j==0?-1:j==1?1:0),fy+(j==2?-1:j==3?1:0));
                if((a&62u)==32u && fabsf(asF(a)-asF(d))<.018f*asF(d))neighbors++;
            }
            if(neighbors>=(seam?3:2))return true;
        }
    }
    if(!original)return false;
    if(narrow && covered && h.sz<.30f)return count>=3;
    if(!farFill || h.sz<.27f || h.sz>=.35f || asF(d)*(z-.035f)>=F.nearM ||
       asF(d)*(z+.016f)<=F.nearM || !unmarked)return false;
    const int fx=F.dx(uv.x),fy=F.dy(uv.y);
    if(fx<1 || fy<1 || fx>=F.dw-1 || fy>=F.dh-1)return false;
    for(int j=0;j<4;j++){
        const u32 a=F.s->d.bits(fx+(j==0?-1:j==1?1:0),fy+(j==2?-1:j==3?1:0));
        if(!(a&62u) && fabsf(asF(a)*z-F.nearM)<.003f*asF(a))return true;
    }
    return false;
}

// Mirror r3dimSteel. Bound the decrease in the native signal
// independently for each channel, including saturated HDR highlights.
static f3 dimSteel(const K& k,f3 raw,f3 level,f3 amount) {
    if(!decisionPQ(k))return raw-amount;
    const f3 target=decisionPack(k,level-amount);
    auto limit=[](float x,float v,float a){return std::min(x,std::max(x-2.f*a,v));};
    return {limit(raw.x,target.x,amount.x),limit(raw.y,target.y,amount.y),limit(raw.z,target.z,amount.z)};
}

// A moving blade can hide the world in both source images. The row
// search still supplies its depth. Suppress a remote bright sample only
// when at least two distinct probes find quieter background.
static f3 bladeFill(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                    f2 t,const Cand& h,float farZ,f2 fill,f3 color) {
    const auto& pair=*cfg.material;
    const auto& blade=pair.j[3];
    if(!blade.f[3] || pair.j[1].h[3]!=0 || !h.ok || h.fg || h.err>=.4f ||
       h.tz<=.06f || h.tz>=1.32f || farZ<=4.f || farZ>=130.f ||
       fabsf(fill.x-t.x)*k.sz(0)<=32 || !cfg.worldEdges || !cfg.worldColorFootprint || k.prm2(3)<=0 ||
       !cfg.enabled(afw_live::ThinWorld) || !cfg.enabled(afw_live::TransparentFresh) ||
       !cfg.enabled(afw_live::WorldColorFootprint) || (sourceBits(H,h.su)&46u))return color;
    const f3 w=pos(k,CB_)+rotR(k,CB_,ray(k,CB_,h.su))*h.sz;
    const f3 base=xyz(blade.h),axis=qrotS(blade.q,xyz(pair.tip)-xyz(blade.f));
    const float along=dot3(w-base,axis)/std::max(squared(axis),1.e-7f);
    if(along<.02f || along>1.06f || squared(w-base-axis*along)>.040f*.040f)return color;
    const InverseRay fresh(k,CA_,t),old(k,CB_,t);
    const f2 back=fresh.uv(-fresh.origin.z-fresh.dir.z*farZ);
    const f2 front=fresh.uv(-fresh.origin.z-fresh.dir.z*h.tz);
    const float expected=-old.origin.z-old.dir.z*farZ;
    const f2 uv=old.uv(expected);
    if(fresh.dir.z>=-.10f || old.dir.z>=-.10f || expected<=1 ||
       !inside(back) || !inside(front) || !inside(uv))return color;
    const u32 a=sourceBits(F,back),b=sourceBits(F,front);
    if((a&62u)!=16u || asF(a)*1.25f<=F.nearM || (b&62u) || asF(b)*1.30f>=F.nearM)return color;
    // Reject another marked object crossing the old sword.
    const f3 measured=pos(k,CA_)+rotR(k,CA_,ray(k,CA_,back))*(F.nearM/asF(a));
    const f3 span=xyz(pair.tip)-xyz(blade.f),delta=measured-xyz(blade.f);
    const float fraction=dot3(span,delta)/std::max(squared(span),1.e-7f);
    if(fraction<.01f || fraction>1.08f || squared(delta-span*fraction)>.05f*.05f)return color;
    f3 ceiling{},second{};
    const int steps[]={3,8,20};
    int support=0;
    for(int camera=0;camera<2;++camera) {
        const SrcCam& S=camera?H:F;
        const float plane=camera?expected:-fresh.origin.z-fresh.dir.z*farZ;
        const auto& image=S.s->c;
        const f2 anchor=camera?uv:back;
        const int x=S.dx(anchor.x),y=S.dy(anchor.y);
        const f3 center=camera?base:xyz(blade.f),along=camera?axis:xyz(pair.tip)-xyz(blade.f);
        const f3 u=rotT(k,S.c,center-pos(k,S.c)),v=rotT(k,S.c,along);
        const auto* lens=k.P(S.c);
        const float nx=(u.y*v.z-u.z*v.y)*(lens[17]-lens[16])/S.dw;
        const float ny=(u.z*v.x-u.x*v.z)*(lens[19]-lens[18])/S.dh;
        const float spread=std::max(fabsf(nx),fabsf(ny));
        if(!(spread>1.e-9f))continue;
        const auto get=[&](int a,int b){return image.load(int(S.ux(a)*image.w),int(S.uy(b)*image.h));};
        for(int dir:{-1,1}) {
            for(int offset:steps) {
                const auto dx=[&](int s){return int(nearbyintf(s*dir*nx/spread));};
                const auto dy=[&](int s){return int(nearbyintf(s*dir*ny/spread));};
                const int u=x+dx(offset),v=y+dy(offset),r=x+dx(offset+2),s=y+dy(offset+2);
                if(std::min(u,r)<2||std::min(v,s)<2||std::max(u,r)>=S.dw-2||std::max(v,s)>=S.dh-2)break;
                const float d=S.s->d.load(u,v),e=S.s->d.load(r,s);
                if(((asU(d)|asU(e))&62u) || !(d*1.30f<S.nearM &&
                   d*plane*.65f<S.nearM && d*plane*1.35f>S.nearM) || fabsf(d-e)>=.08f*e)continue;
                const f3 i=decision(k,get(u,v)),o=decision(k,get(r,s)),g=i-o;
                // Contrasting detail cannot vote for a quiet surface. Its
                // light still limits how much can be removed nearby.
                const bool quiet=std::max(fabsf(g.x),std::max(fabsf(g.y),fabsf(g.z)))<=.06f;
                const float keep=quiet?1.f:0.75f;
                const auto vote=[&](float& cap,float& other,float inner,float outer){
                    const float light=keep*std::max(inner,outer);
                    other=std::max(other,std::min(cap,light));
                    cap=std::max(cap,light);
                };
                vote(ceiling.x,second.x,i.x,o.x);vote(ceiling.y,second.y,i.y,o.y);
                vote(ceiling.z,second.z,i.z,o.z);
                if(quiet)++support;
                break;
            }
        }
    }
    // Do not let a lone bright patch preserve a distant row glint
    // behind a moving blade. Two probes retain the original ceiling.
    const f3 travel=xyz(blade.f)-base+(span-axis)*along;
    const float plane=-fresh.origin.z-fresh.dir.z*farZ;
    if(fabsf(asF(b)*plane-F.nearM)<.06f*F.nearM && squared(travel)>.010f*.010f) {
        const auto bound=[](float a,float b){return std::min(a,std::max(a-.24f,b+.02f));};
        ceiling={bound(ceiling.x,second.x),bound(ceiling.y,second.y),bound(ceiling.z,second.z)};
    }
    const f3 level=decision(k,color),excess=level-ceiling;
    if(support<2 || std::min(excess.x,std::min(excess.y,excess.z))<=0 ||
       dot3(excess,{.2126f,.7152f,.0722f})<.043f)return color;
    return dimSteel(k,color,level,excess*.875f);
}

// A bright strip in the previous eye can move with background depth
// instead of with the blade. Test the two projected axes at the same
// target ray. Preserve actual metal and all measured depth.
static f3 bladeTrail(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                     f2 t,const Cand& f,const Cand& h,f3 color) {
    const auto& pair=*cfg.material;
    const auto& blade=pair.j[3];
    if(!blade.f[3] || pair.j[1].h[3]!=0 || !f.ok || f.fg || !h.ok || h.fg ||
       !f.initialTile || !h.initialTile || f.err>.4f || h.err>.4f ||
       !(f.tz>1.8f && h.tz>1.8f) ||
       !(fabsf(f.tz-h.tz)<.035f*std::min(f.tz,h.tz)+.01f) ||
       !cfg.worldEdges || !cfg.worldColorFootprint || k.prm2(3)<=0 ||
       !cfg.enabled(afw_live::ThinWorld) || !cfg.enabled(afw_live::TransparentFresh) ||
       !cfg.enabled(afw_live::WorldColorFootprint) || (sourceBits(H,h.su)&48u))return color;
    u32 mf,mh;
    const int x=H.dx(h.su.x),y=H.dy(h.su.y);
    const float nearH=ridgeTile(H,x,y,mh);
    if((mh&32u) || (asU(nearH)&48u)!=16u || nearH*1.15f<=H.nearM)return color;
    float far;
    const float nearF=ridgeTile(F,F.dx(f.su.x),F.dy(f.su.y),mf,&far);
    if((mf&48u) || far<=1.e-7f || nearF>std::max(F.nearM/f.sz*1.15f,1.e-7f))return color;
    const u32 a=sourceBits(F,f.su)&63u,b=sourceBits(H,h.su)&63u;
    // Behind haze require both world centers to agree. Even in
    // the straight section the old steel must have moved off this ray.
    const bool mist=(mf&14u) || (mh&12u) || ((asU(nearH)|b)&14u);
    if(mist) {
        if(std::min(a,b)<2u || std::max(a,b)>12u || std::max(a,b)-std::min(a,b)>1u ||
           h.tz<3.5f || fabsf(f.tz-h.tz)>.015f*std::min(f.tz,h.tz)+.01f)return color;
    } else if(((mh|mf)&3u) && !(a&b&1u))return color;
    const f3 p=pos(k,CB_)+rotR(k,CB_,ray(k,CB_,h.su))*(H.nearM/nearH);
    const f3 base=xyz(blade.f),old=xyz(blade.h),axis=xyz(pair.tip)-base,prior=qrotS(blade.q,axis);
    const float u=dot3(p-old,prior)/std::max(squared(prior),1.e-8f);
    const float radius2=squared(p-old-prior*u);
    if(u<.03f || u>1.06f || radius2>.035f*.035f)return color;
    f2 normal{};
    auto line=[&](int eye,f3 point,f3 span,f2 uv,f2& direction){
        const auto* lens=k.P(eye);
        const f3 a=rotT(k,eye,point-pos(k,eye)),b=rotT(k,eye,span);
        const f3 n={a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
        const float nx=n.x*(lens[17]-lens[16])/H.dw,ny=n.y*(lens[19]-lens[18])/H.dh;
        const float scale=std::max(1.e-9f,std::max(fabsf(nx),fabsf(ny)));
        direction={nx/scale,ny/scale};
        return dot3(n,ray(k,eye,uv))/std::max(1.e-9f,sqrtf(nx*nx+ny*ny));
    };
    f2 newNormal;
    const float before=line(CB_,old,prior,h.su,normal),after=line(CD_,base,axis,t,newNormal);
    const float shift=after-before;
    // A curved tip can recede from the pixel while moving closer to
    // the line from the hand to the tip. In that case require measured
    // lateral travel, aligned normals and a bright steel witness.
    const bool outer=mist || radius2>.018f*.018f || fabsf(after)<std::max(3.5f,fabsf(before)+1.6f);
    if(outer) {
        const float cosine=normal.x*newNormal.x+normal.y*newNormal.y;
        const float a2=normal.x*normal.x+normal.y*normal.y,b2=newNormal.x*newNormal.x+newNormal.y*newNormal.y;
        if(!(fabsf(shift)>=5.f && cosine>0.f && cosine*cosine>.85f*a2*b2 &&
             squared((base-old)+(axis-prior)*u)>.004f*.004f))return color;
    }
    const auto& fresh=F.s->c;
    const int ix=int(floorf(f.colorUV.x*fresh.w-.5f)),iy=int(floorf(f.colorUV.y*fresh.h-.5f));
    f3 ceiling{};
    for(int j=0;j<=1;++j)for(int i=0;i<=1;++i) {
        const f3 v=decision(k,fresh.load(ix+i,iy+j));
        ceiling={std::max(v.x,ceiling.x),std::max(v.y,ceiling.y),std::max(v.z,ceiling.z)};
    }
    const f3 weight{.2126f,.7152f,.0722f},level=decision(k,color),gap=level-ceiling;
    if(std::min(gap.x,std::min(gap.y,gap.z))<=0 || dot3(gap,weight)<.035f)return color;
    if(mist && (gap.z<.7f*gap.x || dot3(gap,weight)<.055f))return color;
    for(int step:{-1,1,-2,2,-3,3}) {
        if(outer && step*shift>=0.f && !(fabsf(shift)>=16.f && fabsf(after)>=5.f &&
            u>.45f && squared((base-old)+(axis-prior)*u)>.020f*.020f))continue;
        const int px=x+int(nearbyintf(step*normal.x)),py=y+int(nearbyintf(step*normal.y));
        if(px<1 || py<1 || px>=H.dw-1 || py>=H.dh-1)continue;
        const float d=H.s->d.load(px,py);
        if((asU(d)&(mist?48u:62u))!=16u || fabsf(d-nearH)>.05f*nearH)continue;
        const auto& image=H.s->c;
        const f3 witness=decision(k,image.load(int(H.ux(px)*image.w),int(H.uy(py)*image.h)));
        if((outer || ((mh|mf)&3u)) && dot3(witness,weight)<.33f)continue;
        if(mist && (witness.z+.03f<witness.x || dot3(witness-level,weight)<.03f))continue;
        if(dot3(level-witness,weight)<(abs(step)>2 ? 0.f : .04f))return dimSteel(k,color,level,gap*.9f);
    }
    return color;
}

// A thin steel center can sit between the fresh search seeds. The
// moving previous hit only proposes a distance. The current depth must
// solve the exact destination ray and carry both its color and depth.
static bool steelCenter(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                        f2 t,const Cand& f,const Cand& h,f2& uv,float& z) {
    const auto& pair=*cfg.material;
    const auto& blade=pair.j[3];
    if(!h.ok || h.fg || h.err>.2f || !f.ok || f.fg ||
       !(h.tz>.17f && h.tz<1.25f && f.tz>1.65f) || !blade.f[3] ||
       pair.j[1].h[3]!=0 || !cfg.heldMoveBit || !(k.prm2(3)>0) ||
       !cfg.worldEdges || !cfg.worldColorFootprint || !cfg.enabled(afw_live::WorldColorFootprint) ||
       !cfg.enabled(afw_live::ThinWorld) || !cfg.enabled(afw_live::TransparentFresh))return false;
    if((sourceBits(H,h.su)&62u)!=16u || (sourceBits(F,f.su)&62u))return false;
    const InverseRay a(k,CA_,t);
    const float expected=-a.origin.z-a.dir.z*h.tz;
    if(a.dir.z>=-.001f || expected<=.1f)return false;
    const f2 first=a.uv(expected);
    if(!inside(first))return false;
    const u32 nearA=sourceBits(F,first);
    const float d=asF(nearA);
    if((nearA&62u)!=16u || !(d>1.e-7f) || fabsf(d*expected-F.nearM)>.006f*F.nearM+.001f*d)return false;
    uv=a.uv(F.nearM/d);
    const int x=F.dx(first.x),y=F.dy(first.y);
    if(!inside(uv) || F.dx(uv.x)!=x || F.dy(uv.y)!=y || x<1 || y<1 || x>=F.dw-1 || y>=F.dh-1)return false;
    z=a.distance(F.nearM/d);
    const f3 p=pos(k,CD_)+rotR(k,CD_,ray(k,CD_,t))*z;
    const f3 axis=xyz(pair.tip)-xyz(blade.f),off=p-xyz(blade.f);
    const float s=dot3(axis,off)/std::max(1.e-8f,squared(axis));
    if(s<.05f || s>1.03f || squared(off-axis*s)>.018f*.018f ||
       squared(xyz(blade.q))>=.001f*.001f)return false;
    const int hx=H.dx(h.su.x),hy=H.dy(h.su.y);
    const float old=H.s->d.load(hx,hy);
    if(hx<1 || hy<1 || hx>=H.dw-1 || hy>=H.dh-1)return false;
    int support=0;
    for(int i=0;i<4;++i) {
        const int delta=i&1?1:-1;
        const float b=F.s->d.load(x+(i<2?delta:0),y+(i<2?0:delta));
        const float prev=H.s->d.load(hx+(i<2?delta:0),hy+(i<2?0:delta));
        support+=((asU(b)&46u)==0u && fabsf(b-d)<.025f*d &&
                  (asU(prev)&46u)==0u && fabsf(prev-old)<.025f*old);
    }
    return support==4;
}

// A rigid attachment seen only by the older eye needs a ray in object
// space. Require a locally measured surface and visibility proof in A.
// A world sample in front of the result still wins.

// B must see the same foreground surface off the target ray. Check A
// again at its foreground depth to rule out a real occlusion here.
static bool gripVisibility(const K& k,const SrcCam& F,const SrcCam& H,
                           const afw_grip_slide::Shift& motion,f3 d,f3 p,
                           int ex,int ey,float za,float da) {
    const u32 mark=asU(da)&62u;
    if(mark!=16u && mark!=48u)return false;
    const float delta=za*da-F.nearM;
    if(fabsf(delta)<.003f*da) {
        if(mark!=16u || ex<1 || ey<1 || ex>=F.dw-1 || ey>=F.dh-1)return false;
        int ok=0;
        for(int j=0;j<4;++j) {
            const float a=F.s->d.load(ex+(j<2?2*j-1:0),ey+(j<2?0:2*j-5));
            if(asU(a)&32u)return false;
            if((asU(a)&62u)==16u && fabsf(a*za-F.nearM)<.003f*a)++ok;
        }
        return ok>=2;
    }
    if(delta<=.003f*da || delta>.15f*da)return false;
    const f3 eye=rotT(k,CD_,pos(k,CA_)-pos(k,CD_));
    const f3 front=eye+(p-eye)*(F.nearM/(da*za));
    const float z=-front.z;
    if(z<=k.dPw() || fabsf(front.x-d.x*z)*H.dw<=2.f*z*(k.P(CD_)[17]-k.P(CD_)[16]))return false;
    const auto& u=motion.held;
    const f3 b{dot3(xyz(u[0]),front)+u[0][3],dot3(xyz(u[1]),front)+u[1][3],dot3(xyz(u[2]),front)+u[2][3]};
    if(b.z>=-H.nearM)return false;
    const int bx=H.dx(b.x/(-b.z)),by=H.dy(b.y/(-b.z));
    if(bx<0 || by<0 || bx>=H.dw || by>=H.dh)return false;
    const float db=H.s->d.load(bx,by);
    if((asU(db)&62u)!=mark || !(fabsf(-b.z*db-H.nearM)<.0025f*db))return false;
    const auto& a=motion.fresh;
    const f3 v=d*z;
    const f3 c{dot3(xyz(a[0]),v)+a[0][3],dot3(xyz(a[1]),v)+a[1][3],dot3(xyz(a[2]),v)+a[2][3]};
    if(c.z>=-F.nearM)return false;
    const int cx=F.dx(c.x/(-c.z)),cy=F.dy(c.y/(-c.z));
    if(cx<0 || cy<0 || cx>=F.dw || cy>=F.dh)return false;
    const float dc=F.s->d.load(cx,cy);
    return dc>1e-7f && dc*(za+.012f)<F.nearM;
}

static bool carriedGrip(const K& k,const SrcCam& F,const SrcCam& H,
                        const afw_grip_slide::Shift& motion,
                        f2 t,const Cand& f,const Cand& h,bool stale,int cls,float chosen,f2& uv,float& z) {
    if(!(chosen>.35f && motion.valid>0) || (cls!=1 && cls!=2 && cls!=5 && cls!=6))return false;
    if(t.x<motion.bounds[0] || t.y<motion.bounds[1] || t.x>motion.bounds[2] || t.y>motion.bounds[3])return false;
    const bool outer=motion.valid>1.5f;
    // A failed foreground seed has no claim over a distant class-5 fill.
    // Protect valid foreground and the entire near-cut path.
    if((f.fg || h.fg) && !(outer && cls==5 && !f.ok && !h.ok))return false;
    if(outer) {
        if(cls==1 || chosen<.85f || chosen>=5.f || (f.ok && f.tz<.85f) ||
           (h.ok?(!stale || h.err>.25f || h.sz<.115f || h.sz>.5f):
            !(h.err>.71f && h.err<.020f*H.dh)))return false;
    }
    const bool missed=!h.ok && ((h.sz>=k.dPw() && h.sz<.16f) || (h.sz>.7f && h.sz<2.f)) &&
        h.err>.71f && h.err<.02f*H.dh;
    const bool clipped=h.ok && h.sz<.16f && h.sz>=k.dPw() && h.err<=.2f && stale;
    const bool rim=!f.ok && f.have && f.err>4.f && f.sz>=k.dPw() && f.sz<.16f &&
        (f.su.x>.999f || f.su.x<.001f);
    const bool edgeMiss=!f.ok && f.have && f.err>4.f && !rim &&
        ((f.sz>=k.dPw() && f.sz<.16f) || (f.sz>.8f && f.sz<2.f));
    u32 now=0;
    if(!outer) {
        if(cls==6 && !edgeMiss)return false;
        if(!(missed || clipped) || !(rim || edgeMiss || (f.ok && f.tz>.8f && f.tz<2.f)))return false;
        const u32 old=sourceBits(H,h.su)&62u;now=sourceBits(F,f.su)&62u;
        if(now!=((rim || (edgeMiss && f.sz<.16f))?16u:0u) || !(old==16u || (old==0u && h.sz>.7f)))return false;
    }
    const f3 d=ray(k,CD_,t);
    const auto& m=motion.held;
    const f3 origin{m[0][3],m[1][3],m[2][3]};
    const f3 direction{dot3(xyz(m[0]),d),dot3(xyz(m[1]),d),dot3(xyz(m[2]),d)};
    const float initial=-origin.z-direction.z*(outer?.25f:.13f);
    if(!(direction.z<=-.10f && initial>1e-5f && H.nearM>1e-5f))return false;
    const float inv=1.f/(-direction.z);
    const f2 base{direction.x*inv,direction.y*inv};
    const f2 slope{(origin.x+base.x*origin.z)/H.nearM,(origin.y+base.y*origin.z)/H.nearM};
    const float lo=-origin.z-direction.z*(outer?.11f:std::max(k.dPw(),.085f));
    const float hi=-origin.z-direction.z*(outer?.51f:.175f);
    int x=0,y=0;
    float depth=0;
    const float start=H.nearM/initial;
    uv={base.x+slope.x*start,base.y+slope.y*start};
    for(int i=0;i<3;++i) {
        x=H.dx(uv.x);y=H.dy(uv.y);
        if(x<1 || y<1 || x>=H.dw-1 || y>=H.dh-1)return false;
        depth=H.s->d.load(x,y);
        if(!(depth>1e-7f && depth<=1.00001f) || (asU(depth)&32u) || (asU(depth)&15u)>3u)return false;
        if(lo*depth>H.nearM || hi*depth<H.nearM)return false;
        uv={base.x+slope.x*depth,base.y+slope.y*depth};
        if(x==H.dx(uv.x) && y==H.dy(uv.y))break;
    }
    z=(H.nearM/depth+origin.z)*inv;
    if(!(outer?(z>=.12f && z<.5f):(z>=k.dPw()*1.0005f && z<.16f)) || (asU(depth)&62u)!=16u ||
       (f.ok && f.tz<=(outer?3.f:6.f)*z) || fabsf(uv.x-H.ux(x))*H.dw>.57f || fabsf(uv.y-H.uy(y))*H.dh>.57f)return false;
    // Register the hit at the fresh source's own time before testing the border.
    const f3 p=d*z;
    const f3 local=p+xyz(motion.pivot),axis=xyz(motion.axis);
    const float s=dot3(local,axis)*fabsf(motion.axis[3]),width=.035f-.190f*s;
    const float radial=squared(local-axis*s);
    const bool guard=outer && fabsf(s)<.036f && radial<.060f*.060f;
    if(!guard && (s<-.38f || s>(outer?-.06f:-.12f) || radial*fabsf(motion.axis[3])>width*width))return false;
    const auto& f0=motion.fresh;
    const f3 q{dot3(xyz(f0[0]),p)+f0[0][3],dot3(xyz(f0[1]),p)+f0[1][3],dot3(xyz(f0[2]),p)+f0[2][3]};
    const float za=-q.z;
    if(!(za>1e-5f))return false;
    const f2 a{q.x/za,q.y/za};
    if(fabsf(a.x-.5f)>.75f || a.y<0 || a.y>=1)return false;
    const bool outside=!inside(a);
    const int ex=outside?(a.x<0?0:F.dw-1):F.dx(a.x),ey=F.dy(a.y);
    if(ex<0 || ex>=F.dw || ey<1 || ey>=F.dh-1 || F.dw<2)return false;
    const u32 av=F.s->d.bits(ex,ey);
    const float da=asF(av);
    if(!(da>1e-7f && da<=1.f))return false;
    if(outer) {
        if(outside || z<k.dPw()*1.0005f)return false;
        if((av&62u)==0u && da*za*4.f<F.nearM && s<-.20f && h.ok && stale && fabsf(h.sz-z)<.010f) {
            // The silhouette can cover neighbors of a rear sample.
            // Every tap must support either the grip or distant scenery.
            if(ex<1 || ex>=F.dw-1)return false;
            int support=0;
            for(int j=0;j<9;++j) {
                const float a=F.s->d.load(ex+j%3-1,ey+j/3-1);
                const u32 mask=asU(a)&62u;
                if(!(a>1e-7f && a<=1.f))return false;
                if(!mask && a*za*4.f<F.nearM)continue;
                if(mask!=16u || !(fabsf(za*a-F.nearM)<.004f*a))return false;
                if(fabsf(za*a-F.nearM)<.002f*a)++support;
            }
            if(support<3)return false;
        } else if(!gripVisibility(k,F,H,motion,d,p,ex,ey,za,da))return false;
    } else {
        const bool rear=(av&62u)==0u && da*za*4.f<F.nearM;
        const bool wrap=(av&62u)==16u && da*za<F.nearM+.004f*da &&
            fabsf(da*za-F.nearM)<(outside?.022f:.002f)*da;
        if((!wrap && !(rear && outside)) || (rim && (!wrap || fabsf(da*f.sz-F.nearM)>.002f*da)))return false;
        // A failed seed at a visible edge carries no support by itself.
        // Require direct two-eye agreement near its measured raster sample.
        if(edgeMiss) {
            if(outside || !wrap || (now==16u && fabsf(f.sz-za)>.004f))return false;
            const bool projected=fabsf(da*za-F.nearM)<.0005f*da;
            if(!projected && (cls==6 || fabsf(a.x-f.su.x)>.008f || fabsf(a.y-f.su.y)>.008f ||
                 (now==16u && fabsf(da*f.sz-F.nearM)>.002f*da)))return false;
        }
        // At a projected silhouette, inspect the adjacent source ray on
        // the side reached first as depth increases. Mirror in the other eye.
        const int inward=(ex==0 || (ex<F.dw-1 && motion.axis[3]<0.f))?1:-1;
        int seam=0;
        for(int i=0;i<3;++i) {
            const float n=F.s->d.load(i==0?ex+inward:ex,ey+(i==0?0:(i==1?1:-1)));
            if(((asU(n)^av)&62u)==0u && fabsf(n-da)<.015f*da)continue;
            // A depth edge can split the four samples between verified steel
            // and an unmarked rear surface. A closer or actor tap is a veto.
            const bool farTap=(asU(n)&62u)==0u && n>1e-7f && n*za*6.f<F.nearM;
            const bool wrapTap=(asU(n)&62u)==16u && n>1e-7f && n<=1.f &&
                n*za<F.nearM+.002f*n && fabsf(n*za-F.nearM)<.022f*n;
            if(++seam>1 || !((wrap && farTap) || (outside && rear && wrapTap)))return false;
        }
    }
    float nearest=depth;
    for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx) {
        if(!dx && !dy)continue;
        const float n=H.s->d.load(x+dx,y+dy);
        if((asU(n)&62u)!=16u || !(fabsf(n-depth)<(outer?.012f:.025f)*depth))return false;
        nearest=std::max(nearest,n);
    }
    // Keep the entire held depth footprint on the visible side of the
    // destination near plane, including the closest part of its slope.
    return H.nearM+nearest*(origin.z+k.dPw()*1.0005f*direction.z)>0;
}

static bool attachment(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                       f2 t,const Cand& f,const Cand& h,f2& uv,float& z,bool stale=false) {
    if(!(cfg.ownership&8u) || !cfg.material || !cfg.enabled(afw_live::MovingWorld) ||
       !F.hero || !H.hero || !cfg.heldMoveBit || k.prm3(2)<=.5f || H.mv || h.fg)return false;
    const auto& pair=*cfg.material;
    const auto& j=pair.j[3];
    const bool stillGrip=cfg.handsStill && pair.j[1].h[3]==0.f &&
        squared(xyz(j.f)-xyz(j.h))<=1e-6f && squared(xyz(j.q))<=1e-6f;
    const bool overArm=stillGrip && f.ok && f.fg && h.ok && h.sz<.305f &&
        f.tz>h.tz+.015f && f.tz<.45f;
    // A translating wrist and grip can follow the eye while the ordinary
    // held ray lands on a sleeve or a discarded moving silhouette.
    bool carry=false;
    if(!cfg.handsStill && cfg.ownership==12u && k.prm2(3)>0 && pair.j[1].h[3]==0.f && pair.j[1].f[3]>0 &&
       (pair.tip[3]==1.f || pair.tip[3]==3.f) && pair.j[0].h[3]<=48.f &&
       k.P(CD_)[10]>.45f && h.have && h.sz>.15f && h.sz<.335f &&
       ((f.ok && f.fg && f.tz>.255f && f.tz<.45f &&
         !(k.k[47]>0 && k.k[47]*2<F.dh) && !(k.k[51]>0 && k.k[51]*2<H.dh)) ||
        (!f.ok && !f.fg && (!h.ok || stale)))) {
        const f3 step=xyz(j.f)-xyz(j.h);
        carry=squared(step)>1.e-6f && squared(step)<.018f*.018f && squared(xyz(j.q))<1.e-6f &&
              squared(pos(k,CD_)-pos(k,CB_)-step)<.0015f*.0015f &&
              squared(xyz(pair.j[1].f)-xyz(pair.j[1].h)-step)<.001f*.001f;
    }
    const bool guardMiss=!(h.have && h.sz<.42f) && !h.ok && f.ok && !f.fg &&
        f.tz>16.f && f.tz<1e29f && pair.j[1].h[3]==0.f && pair.j[0].h[3]<=36.f && k.prm2(3)>0;
    if(!guardMiss && (!h.have || h.sz>=.42f || (f.ok && f.tz<=h.tz-.02f) ||
       (!overArm && !(sourceBits(H,h.su)&16u) && !(pair.j[1].h[3]==0.f && h.sz<.17f &&
          (stale || !h.ok) && (!f.ok || f.tz>h.tz-.004f)))))return false;
    const bool native=pair.j[1].h[3]==1.f;
    if(!carry && f.ok && f.fg && !overArm && !(native && f.tz>.11f && f.tz>h.tz+.01f && h.sz<.305f))return false;
    if(!j.f[3] || !(pair.j[0].h[3]>0 && pair.j[0].h[3]<=50))return false;
    const f3 d=rotR(k,CD_,ray(k,CD_,t)),o=pos(k,CD_)-xyz(j.f);
    const f3 origin=rotT(k,CB_,xyz(j.h)-pos(k,CB_)+qrotS(j.q,o));
    const f3 direction=rotT(k,CB_,qrotS(j.q,d));
    if(direction.z>-.10f)return false;
    float start=(-h.sz-origin.z)/direction.z;
    const f3 r=xyz(pair.tip)-xyz(j.f);
    if(guardMiss) {
        const float L=sqrtf(squared(r)),side=dot3(r,o),den=dot3(r,d);
        if(L<=.3f || fabsf(side)<=.030f*L || fabsf(den)<.1f*L ||
           fabsf(dot3(r,pos(k,CA_)-xyz(j.f)))>=.018f*L)return false;
        start=-side/den;
        if(start<.17f || start>=.22f || squared(o+d*start)>.048f*.048f)return false;
    }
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
        if(guardMiss)return false;
    }
    if(fabsf(uv.x-H.ux(x))*H.dw>.57f || fabsf(uv.y-H.uy(y))*H.dh>.57f)return false;
    const f3 p=pos(k,CD_)+d*z;
    const float s=dot3(p-xyz(j.f),r)/std::max(1e-8f,squared(r));
    if(carry && (f.ok || s<-.055f)) {
        const float width=.035f-.190f*s;
        if(!(s>-.38f && s<-.19f && z>.16f && z<.30f && z>=k.dPw() &&
             (!f.ok || f.tz>z+.025f) && (asU(depth)&62u)==16u &&
             H.dx(uv.x)==x && H.dy(uv.y)==y &&
             fabsf(h.sz-z)<.014f && squared(p-xyz(j.f)-r*s)<std::min(.075f*.075f,squared(r)*width*width)))return false;
        f2 a{};float za;
        if(!mapToCam(k,p,CA_,a,za) || !inside(a))return false;
        const unsigned m=sourceBits(F,a);
        const float d0=asF(m);
        return (m&62u)==16u && d0>1e-7f && fabsf(d0*za-F.nearM)<.002f*d0;
    }
    if(s<-.055f) {
        if(s<-.38f || !f.ok || !h.ok || h.err>.20f || native || !(k.prm2(3)>0))return false;
        // Outside A's horizontal extent, check continuity at the
        // border and require full support at B's measured position.
        const float drift2=squared(xyz(j.h)-xyz(j.f));
        const float allowed=std::min(.006f,.0002f*pair.j[0].h[3]);
        const f3 slide=pos(k,CB_)-pos(k,CD_);
        const float camera2=squared(slide);
        const bool ride=!cfg.handsStill && !native && drift2<allowed*allowed && drift2>.0005f*.0005f &&
            camera2>.0005f*.0005f && camera2<.010f*.010f &&
            dot3(slide,xyz(j.h)-xyz(j.f))>.25f*std::max(camera2,drift2) && squared(xyz(j.q))<=1e-6f;
        // At face distance the wrap can cross the other eye's border
        // while only the measured grip drifts. Verify both old footprints.
        const bool drift=cfg.handsStill && drift2>1.e-6f && drift2<=.003f*.003f &&
            camera2<=.0005f*.0005f && squared(xyz(j.q))<=1e-6f &&
            pair.j[1].f[3]>0 && squared(xyz(pair.j[1].f)-xyz(pair.j[1].h))<=.00025f*.00025f &&
            pair.tip[3]>=1.f && pair.tip[3]<=3.f && pair.j[0].h[3]>0 && pair.j[0].h[3]<=50 &&
            s<-.12f && h.tz>=k.dPw() && fabsf(h.tz-z)<.003f;
        const bool edge=(stillGrip || ride || drift) && !f.fg && z<.16f && f.tz>z*6.f;
        if(overArm ? f.tz<=z+.015f : (f.fg || !stale || !((edge || f.tz>=2.f) && f.tz<1e29f) || (asU(depth)&62u)!=16u))return false;
        const float width=.035f-.190f*s;
        if(squared(p-xyz(j.f)-r*s)>squared(r)*width*width)return false;
        f2 a{};float za;
        if(!mapToCam(k,p,CA_,a,za))return false;
        const bool outside=!inside(a);
        if(outside && drift) {
            const auto old=sourceBits(H,h.su);
            if((old&62u)!=16u || !seatTile(H,h.su,asF(old)) || !seatTile(H,uv,depth))return false;
        }
        if(outside && (!edge || fabsf(a.x-.5f)>.75f || a.y<0 || a.y>=1 ||
            (sourceBits(F,f.su)&62u)!=0u))return false;
        const unsigned av=outside ?
            asU(F.s->d.load(a.x<0?0:F.dw-1,std::clamp(F.dy(a.y),0,F.dh-1))) : sourceBits(F,a);
        const float da=asF(av);
        if(!(da>1e-7f && da<=1.f))return false;
        // A submillimetre grip update can move a silhouette by several
        // texels. Check the full held footprint in the socket frame.
        if(edge && stillGrip && cfg.ownership==12u && k.P(CD_)[10]<.42f &&
           !overArm && pair.tip[3]==1.f && pair.j[0].h[3]<=24.f && s<-.12f &&
           drift2<=.0005f*.0005f && camera2<=.0005f*.0005f && squared(xyz(j.q))<=1e-8f &&
           fabsf(h.tz-z)<.003f && h.tz>=k.dPw() && (sourceBits(H,h.su)&62u)==16u &&
           (sourceBits(F,f.su)&62u)==0u) {
            const bool rear=(av&62u)==0u && da*za*4.f<F.nearM;
            const bool grip=(av&62u)==16u && da*za<F.nearM+.004f*da && fabsf(da*za-F.nearM)<.022f*da;
            const bool exact=(av&62u)==0u && fabsf(da*za-F.nearM)<.002f*da;
            const int ex=outside ? (a.x<0?0:F.dw-1) : F.dx(a.x),ey=F.dy(a.y);
            bool good=(outside ? (rear || grip) : (exact && f.tz<2.f)) &&
                ey>=1 && ey<F.dh-1 && F.dw>=2 && (outside || (ex>=1 && ex<F.dw-1));
            // Only recover a lost edge, where the original held ray
            // saw background immediately ahead of the wrap's motion.
            if(good && outside) {
                // Without a direct view, a loose sword marker alone is
                // insufficient. Its movement must agree with the body.
                const auto& chest=pair.j[2];
                const f3 trunk=xyz(chest.f)-xyz(chest.h);
                const bool coMotion=chest.f[3]>0 &&
                    dot3(trunk,xyz(j.f)-xyz(j.h))>.5f*std::max(squared(trunk),drift2);
                const int hx=H.dx(h.su.x),hy=H.dy(h.su.y);
                const float u=(h.su.x-uv.x)*H.dw,v=(h.su.y-uv.y)*H.dh;
                const int sx=(u>=0)?1:-1,sy=(v>=0)?1:-1;
                const bool lateral=fabsf(u)>=fabsf(v);
                const bool wide=fabsf(da*za-F.nearM)>.008f*da && std::max(fabsf(u),fabsf(v))>.5f;
                bool gap=false;
                good=coMotion && hx>=2 && hy>=2 && hx<H.dw-2 && hy<H.dh-2;
                for(int i=0;i<4 && good;++i) {
                    const int step=i==2?-2:2;
                    const int dx=i<2?(i==0?sx:0):(lateral?2*sx:step);
                    const int dy=i<2?(i==1?sy:0):(lateral?step:2*sy);
                    const float n=H.s->d.load(hx+dx,hy+dy);
                    good=(asU(n)&46u)==0u && n>1e-7f && n<1.025f*depth;
                    gap|=(i<2 ? fabsf(i==0?u:v)>.5f : wide) && (asU(n)&62u)==0u && 4.f*n<depth;
                }
                good=good && gap;
            }
            for(int i=0;i<(outside?3:4) && good;++i) {
                const int dx=i==0?(ex==0?1:-1):(i==3?1:0),dy=i==1?1:(i==2?-1:0);
                const float n=F.s->d.load(ex+dx,ey+dy);
                good=((asU(n)^av)&62u)==0u && fabsf(n-da)<.015f*da;
            }
            // A thin occluder can cover only a corner of a footprint.
            // Protect both the old ray and the current projected ray.
            const int ox=H.dx(h.su.x),oy=H.dy(h.su.y);
            // The two 3x3 footprints must overlap or share an edge.
            // A blind strip or corner-only contact can hide thin geometry.
            const int mx=std::abs(ox-x),my=std::abs(oy-y);
            good=good && ox>=1 && oy>=1 && ox<H.dw-1 && oy<H.dh-1 &&
                 mx<=3 && my<=3 && mx+my<=5;
            for(int y0=y-1;y0<=y+1 && good;++y0)for(int x0=x-1;x0<=x+1 && good;++x0) {
                const float n=H.s->d.load(x0,y0);
                const float hn=H.s->d.load(ox+x0-x,oy+y0-y);
                const float an=F.s->d.load(std::clamp(ex+x0-x,0,F.dw-1),ey+y0-y);
                good=((asU(hn)|asU(an))&46u)==0u && hn>1e-7f && hn<1.025f*depth &&
                     an>1e-7f && an*za<=F.nearM+.004f*an &&
                     (asU(n)&62u)==16u && fabsf(n-depth)<.015f*depth &&
                     H.nearM+n*(origin.z+k.dPw()*1.0005f*direction.z)>0;
            }
            if(good)return true;
        }
        if(!outside && !overArm && f.tz<2.f)return false;
        // The border can show only background. Require coherent
        // held samples across both footprints before restoring it.
        const bool beyond=outside && fabsf(da*za-F.nearM)>.008f*da;
        if(beyond) {
            const bool rear=(av&62u)==0u && da*za*4.f<F.nearM;
            // A settled near grip can lose its motion bit on the fresh
            // border a frame before B. Only trust a farther border with
            // a coherent measured ring and a complete tagged grip in B.
            const bool settled=stillGrip && cfg.ownership==12u && k.P(CD_)[10]<.42f && H.g && H.g->mask==3u &&
                !overArm && pair.tip[3]==1.f && pair.j[0].h[3]<=24.f &&
                drift2<=.0005f*.0005f && camera2<=.0005f*.0005f && squared(xyz(j.q))<=1e-8f &&
                (av&62u)==0u && da*za<F.nearM;
            if(settled && fabsf(da*za-F.nearM)<.022f*da) {
                const int bx=a.x<0?1:F.dw-2,by=F.dy(a.y);
                if(by<1 || by>=F.dh-1 || F.dw<2)return false;
                for(int dy:{-1,1}) {
                    const float n=F.s->d.load(bx,by+dy);
                    if((asU(n)&62u) || !(fabsf(n-da)<.015f*da))return false;
                }
            }
            const bool nearEdge=((av&62u)==16u || settled) && fabsf(da*za-F.nearM)<.022f*da;
            if(!(rear || nearEdge) || s>-.12f || h.tz<k.dPw() || !(fabsf(h.tz-z)<.003f) ||
               (sourceBits(H,h.su)&62u)!=16u || drift2>.003f*.003f)return false;
        }
        if(outside && (beyond || (av&62u)!=16u)) {
            if(!beyond && (!stillGrip || drift2>.0005f*.0005f || (av&62u)!=0u))return false;
            const int ex=a.x<0?0:F.dw-1,ey=F.dy(a.y);
            if(ey<1 || ey>=F.dh-1 || F.dw<2)return false;
            for(int i=0;i<3;++i) {
                const float n=F.s->d.load(i==0?(ex==0?1:ex-1):ex,ey+(i==0?0:(i==1?1:-1)));
                if(((asU(n)^av)&62u)!=0u || !(fabsf(n-da)<.015f*da))return false;
            }
        }
        if(outside && (drift || drift2<=.0005f*.0005f) &&
           fabsf(h.tz-z)<.003f && h.tz>=k.dPw() && (sourceBits(H,h.su)&62u)==16u) {
            x=H.dx(h.su.x);y=H.dy(h.su.y);
            if(x<1 || y<1 || x>=H.dw-1 || y>=H.dh-1)return false;
            depth=H.s->d.load(x,y);
            uv=h.su;z=h.tz;
        }
        if(!outside && fabsf(da*za-F.nearM)>.003f*da) {
            // The other eye can see the nearer wrap across the stationary
            // pommel. Keep the held intersection only on the same grip.
            return overArm && !stale && cfg.ownership==12u && pair.tip[3]==1.f &&
                pair.j[0].h[3]<=24.f && k.P(CD_)[10]>.42f && camera2<1.e-8f &&
                squared(xyz(pair.j[1].f)-xyz(pair.j[1].h))<1.e-8f &&
                s>-.355f && s<-.25f && h.err<.02f && f.err<.25f &&
                z>.20f && h.tz>.20f && z<.26f && f.tz>z+.035f && fabsf(h.tz-z)<.006f &&
                (asU(depth)&63u)==1u && (av&46u)==0u &&
                da*(za-.013f)>F.nearM && da*(za-.08f)<F.nearM &&
                (sourceBits(F,f.su)&62u)==32u && (sourceBits(H,h.su)&63u)==1u;
        }
        if(beyond) {
            const int radius=2;
            if(x<radius || x>=H.dw-radius || y<radius || y>=H.dh-radius)return false;
            for(int i=0;i<4;++i) {
                const int dx=(i&1)?radius:-radius,dy=(i&2)?radius:-radius;
                const float n=H.s->d.load(x+dx,y+dy);
                if((asU(n)&62u)!=16u || !(fabsf(n-depth)<.025f*depth))return false;
            }
        }
        if(overArm || (!outside && (av&62u)!=16u)) {
            if(!stillGrip || ((av|asU(depth))&46u)!=0u || fabsf(da*za-F.nearM)>.002f*da)return false;
            const int u=F.dx(a.x),v=F.dy(a.y);
            if(u<1 || v<1 || u>=F.dw-1 || v>=F.dh-1)return false;
            int fresh=0,held=0;
            for(int i=0;i<4;++i) {
                const int side=(i&1)?1:-1,dx=i<2?side:0,dy=i<2?0:side;
                const float l=F.s->d.load(u+dx,v+dy),m=H.s->d.load(x+dx,y+dy);
                fresh+=(asU(l)&46u)==0u && fabsf(l-da)<.015f*da;
                held+=(asU(m)&46u)==0u && fabsf(m-depth)<.015f*depth;
            }
            return fresh>=3 && held>=3;
        }
        int support=0;
        for(int i=0;i<4;++i) {
            const int side=(i&1)?1:-1;
            const float old=H.s->d.load(x+(i<2?side:0),y+(i<2?0:side));
            support+=(asU(old)&62u)==16u && fabsf(old-depth)<.025f*depth;
        }
        return support>=(outside?4:3);
    }
    if(overArm)return false;
    if(s>1.01f || squared(p-(xyz(j.f)+r*sat(s)))>.05f*.05f)return false;
    if(f.ok && f.tz<z-.001f)return false;
    if(f.ok && f.fg && (f.tz<z+.01f || squared(p-(xyz(j.f)+r*sat(s)))>.044f*.044f ||
        s>.34f || pair.j[0].h[3]>36 ||
        squared(xyz(j.h)+qrotS(j.q,o)+qrotS(j.q,d*z)-p)>.013f*.013f))return false;
    const float moved=squared(xyz(j.h)+qrotS(j.q,o)+qrotS(j.q,d*z)-p);
    const bool reveal=f.ok ? f.tz>z+.013f : stale;
    const bool plate=h.sz>=.17f && h.sz<.22f && z<.22f && stale && h.ok && f.ok && h.err<=.2f && f.tz>16.f && f.tz<1e29f &&
        k.prm2(3)>0 && pair.j[0].h[3]<=36.f && (asU(depth)&60u)==16u &&
        fabsf(dot3(r,pos(k,CD_)-p))>.03f*sqrtf(squared(r));
    const bool grazing=reveal && pair.j[1].h[3]==0.f && squared(p-(xyz(j.f)+r*sat(s)))<=.048f*.048f &&
        fabsf(s)<.018f && (z<.17f || plate || guardMiss) && squared(r)>.09f &&
        fabsf(dot3(r,pos(k,CA_)-p))<.018f*sqrtf(squared(r)) && moved<.004f*.004f;
    if(guardMiss && (!grazing || z<.17f || z>=.22f || fabsf(z-start)>.010f ||
       (asU(depth)&60u)!=16u || x<3 || y<3 || x>=H.dw-3 || y>=H.dh-3 ||
       (sourceBits(F,f.su)&60u)!=0u))return false;
    f2 a{};float za;
    if(!mapToCam(k,p,CA_,a,za))return false;
    if(a.x>=0 && a.x<1 && a.y>=0 && a.y<1) {
        const float da=asF(sourceBits(F,a));
        if(guardMiss && ((asU(da)&40u)!=0u || da*za>F.nearM+da*.010f))return false;
        if(!grazing && da*za<F.nearM+da*.001f && (!native || da*za<F.nearM-da*.002f ||
           (asU(da)&48u)!=16u || (k.prm2(3)>0 && (asU(da)&15u)>3)))return false;
    }
    if(!grazing && (!(sourceBits(H,h.su)&16u) || (pair.j[0].h[3]>40.f &&
        (!reveal || fabsf(a.x-.5f)<.502f || moved>.003f*.003f))))return false;
    int support=0;
    for(int i=0;i<4;++i) {
        const int off=(i&1)?1:-1;
        float n=H.s->d.load(x+(i<2?off:0),y+(i<2?0:off));
        if(guardMiss) {
            const float rim=H.s->d.load(x+(i<2?3*off:0),y+(i<2?0:3*off));
            if((asU(n)&60u)!=16u || (asU(rim)&60u)!=16u ||
               std::max(fabsf(n-depth),fabsf(rim-depth))>=.025f*depth)return false;
        }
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

// A foreground garment and a second fold or a seated attachment
// can both land on this ray. Check the actual fresh guide at the
// nearer depth, not only the seed selected on the farther layer.
static bool torsoFold(const K& k,const SrcCam& F,const SrcCam& H,const afw_surface::Pair& pair,
                      const Cand& f,const Cand& h,f3 point,float z,float measured,u32 raw,f2 t,f2 uf,bool& color) {
    if(!(k.P(CD_)[10]>=.42f && pair.j[3].h[3]==1.f && pair.j[3].f[3]==0.f &&
         pair.j[2].f[3]>0 && pair.tip[3]==1.f && pair.j[1].h[3]==0 &&
         pair.j[0].h[3]>0 && pair.j[0].h[3]<=24.f &&
         f.ok && h.ok && h.fg && h.err<=.20f && h.tz>.20f && h.tz<.50f &&
         f.tz-h.tz>.03f*f.tz+.005f && f.tz<.85f && (raw&62u)==32u &&
         measured>z-(.006f*z+.0006f) && measured<z+.20f && (sourceBits(H,h.su)&62u)==32u &&
         (sourceBits(F,f.su)&30u)==0u))return false;
    const auto& j=pair.j[2];const f3 local=point-xyz(j.f);
    const f3 shift=xyz(j.h)-xyz(j.f);
    const f3 residual=shift+qrotS(j.q,local)-local;
    const f2 offset{(h.su.x-t.x)*k.sz(0),(h.su.y-t.y)*k.sz(1)};
    if(!(squared(local)<.26f*.26f && squared(shift)<.001f*.001f &&
           squared(xyz(j.q))<.000001f && squared(residual)<4.9e-7f*h.tz*h.tz &&
           offset.x*offset.x+offset.y*offset.y<9.f))return false;
    // At a partial edge the independent depth samples can straddle
    // adjacent coverage phases. Retain the current geometry there.
    const int hx=H.dx(h.su.x),hy=H.dy(h.su.y);
    if(hx<1 || hy<1 || hx>=H.dw-1 || hy>=H.dh-1)return false;
    const bool direct=fabsf(measured-z)<.006f*z+.0006f;
    bool full=true,edge=false;
    for(int i=0;i<4;++i) {
        const int x=hx+(i==0?-1:i==1),y=hy+(i==2?-1:i==3);
        const auto d=H.s->d.bits(x,y);
        const bool on=(d&62u)==32u && fabsf(asF(d)*h.sz-H.nearM)<.020f*H.nearM;
        full&=on;
        if(!direct && on && offset.x*offset.x+offset.y*offset.y<.5625f &&
           F.dx(uf.x)>=1 && F.dx(uf.x)<F.dw-1 && F.dy(uf.y)>=1 && F.dy(uf.y)<F.dh-1) {
            const int ax=F.dx(uf.x)+x-hx,ay=F.dy(uf.y)+y-hy;
            if(ax>=0 && ax<F.dw && ay>=0 && ay<F.dh) {
                const auto n=F.s->d.bits(ax,ay);
                edge|=(n&62u)==32u && fabsf(asF(n)*z-F.nearM)<asF(n)*(.006f*z+.0006f);
            }
        }
    }
    if(full && direct) {
        int corners=0;
        for(int dx:{-1,1})for(int dy:{-1,1}) {
            const auto d=H.s->d.bits(hx+dx,hy+dy);
            corners+=(d&62u)==32u && fabsf(asF(d)*h.sz-H.nearM)<.020f*H.nearM;
        }
        full=corners>=3;
    }
    color=direct?!full:edge;
    return direct && full;
}

// A coarse fresh seed can hit scenery through a subpixel gap in the
// forearm. In A, require the same stationary arm and depth. A fully
// aligned edge with only adjacent support can recover color, never Z.
static bool quietArm(const SrcCam& F,const SrcCam& H,const afw_surface::Pair& pair,const Cand& f,const Cand& h,
                     f3 point,float z,float measured,u32 fresh,f2 projected,f2 shift,bool& colorOnly) {
    colorOnly=false;
    const auto* j=pair.j;
    const bool deeper=f.fg && f.tz<.65f && f.tz-h.tz>.03f*f.tz+.005f && f.tz-h.tz<.060f;
    if(!f.ok || !h.ok || !h.fg || !(deeper || (!f.fg && f.tz>1.f)) ||
       !(h.err<=.2f && h.sz>.25f && h.sz<.60f) ||
       pair.tip[3]!=1.f || !(j[0].h[3]>0.f && j[0].h[3]<=34.f) ||
       j[1].h[3]!=0.f || j[3].f[3]!=0.f || !(j[0].f[3]*j[1].f[3]*j[4].f[3]*j[5].f[3]>0.f) ||
       (sourceBits(H,h.su)&62u)!=32u || (deeper && (sourceBits(F,f.su)&62u)!=32u))return false;
    const float tol=.006f*z+.0006f;
    const bool center=(fresh&62u)==32u && fabsf(measured-z)<tol;
    if(!center) {
        if(f.fg || !(measured>1.f && measured<1e29f && shift.x*shift.x+shift.y*shift.y<.04f) ||
           ((fresh|sourceBits(F,f.su))&62u)!=0u)return false;
        const int x=F.dx(projected.x),y=F.dy(projected.y);
        auto agrees=[&](int a,int b) {
            const auto raw=F.s->d.bits(clampi(a,0,F.dw-1),clampi(b,0,F.dh-1));
            const float d=asF(raw);
            return (raw&62u)==32u && d>1e-7f && fabsf(d*z-F.nearM)<d*tol;
        };
        if(!agrees(x-1,y) && !agrees(x+1,y) && !agrees(x,y-1) && !agrees(x,y+1))return false;
    }
    const float l=sqrtf(squared(point-xyz(j[0].f))),r=sqrtf(squared(point-xyz(j[1].f)));
    const bool finger=!f.fg && shift.x*shift.x+shift.y*shift.y<.04f && fabsf(l-r)>=.04f;
    for(int i=0;i<2;i++) {
        const auto& elbow=j[i+4];
        const f3 a=xyz(j[i].f),r=xyz(elbow.f)-a;
        const float t=sat(dot3(point-a,r)/std::max(squared(r),1e-8f));
        if((squared(point-(a+r*t))<.15f*.15f || (finger && squared(point-a)<=.19f*.19f)) &&
           squared(xyz(elbow.h)-xyz(elbow.f))<.0005f*.0005f &&
           squared(xyz(elbow.q))<.000001f) {
            colorOnly=!center;
            return true;
        }
    }
    return false;
}

// A depth-clipped armor strip can lie outside the fresh eye. Require
// two current depths on a shared scanline and reproject the
// visible end into the held eye to reject independently moving cloth.
// Mask 47 keeps the hero and coverage fields. The motion bit is
// unreliable at this clip plane. Test motion with the shared depth.
static bool stillStrip(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                       const Cand& f,const Cand& h,f2 t) {
    const auto& pair=*cfg.material;
    const auto* j=pair.j;
    if(!(f.ok && f.fg && h.ok && h.fg && h.sz>H.nearM+.00005f && h.sz<H.nearM+.0125f &&
         f.tz-h.tz>.03f*f.tz+.005f && f.tz<.25f && h.err<=.2f &&
         k.P(CD_)[10]<.42f && cfg.handsStill && H.g && H.g->mask==3u &&
         k.prm2(3)>0 && pair.tip[3]==1.f && j[0].h[3]>0.f && j[0].h[3]<=34.f &&
         j[1].h[3]==0 && j[3].f[3]>0 && j[0].f[3]*j[1].f[3]*j[4].f[3]*j[5].f[3]>0 &&
         cfg.enabled(afw_live::ThinWorld) && cfg.enabled(afw_live::TransparentFresh) &&
         cfg.enabled(afw_live::WorldColorFootprint)))return false;
    const float dx=(h.su.x-t.x)*k.sz(0),dy=(h.su.y-t.y)*k.sz(1);
    if(dx*dx+dy*dy>=.04f || squared(pos(k,CB_)-pos(k,CD_))>=.0005f*.0005f ||
       squared(xyz(j[3].f)-xyz(j[3].h))>1.e-6f || squared(xyz(j[3].q))>1.e-6f ||
       (sourceBits(F,f.su)&47u)!=32u)return false;
    const f3 p=gripMove(H.g,pos(k,CB_)+rotR(k,CB_,ray(k,CB_,h.su))*h.sz);
    f2 uv;float z;
    if(!mapToCam(k,p,CA_,uv,z) || uv.y<=0 || uv.y>=1 ||
       fabsf(uv.x-.5f)<.484375f || fabsf(uv.x-.5f)>.5625f)return false;
    const int px=H.dx(h.su.x),py=H.dy(h.su.y);
    if(px<1 || py<1 || px>=H.dw-1 || py>=H.dh-1)return false;
    const float d=H.s->d.load(px,py);
    if((asU(d)&47u)!=33u || !(fabsf(d*h.sz-H.nearM)<d*.00075f))return false;
    const float lo=H.s->d.load(px-1,py),hi=H.s->d.load(px+1,py);
    const auto same=[&](float q){return (asU(q)&47u)==33u && fabsf(q*h.sz-H.nearM)<q*.00075f;};
    if(!(same(lo) || same(hi)))return false;
    // Just inside the edge, require the projected texel too. The
    // strip must agree on both sides in B and at the shared end.
    if(uv.x>=0 && uv.x<1) {
        const int qx=F.dx(uv.x),qy=F.dy(uv.y);
        if(qx<0 || qy<0 || qx>=F.dw || qy>=F.dh || h.err>=.01f || !same(lo) || !same(hi) || f.tz-h.tz<=.048f)return false;
        const float direct=F.s->d.load(qx,qy);
        if(!(((asU(direct)^asU(d))&63u)==0u && fabsf(direct*z-F.nearM)<direct*.00075f))return false;
    }
    const int x=uv.x<.5f?0:F.dw-1,dir=uv.x<.5f?1:-1;
    const int row=F.dy(uv.y),step=std::max(1,F.dh/120)*(uv.y<.5f?1:-1);
    // If the strip ends against scenery, move one small step toward
    // the center. Never skip a measured motion disagreement.
    for(int tap=0;tap<2;tap++){
        const int y=row+tap*step;
        if(y<1 || y>=F.dh-1 || F.dw<3)return false;
        const float a=F.s->d.load(x,y),n=F.s->d.load(x+dir,y);
        if(!((asU(a)&47u)==33u && (asU(n)&47u)==33u && a>.0f &&
              a*(F.nearM+.015f)>F.nearM && fabsf(n-a)<.01f*a))continue;
        const float az=F.nearM/a;
        const f3 front=pos(k,CA_)+rotR(k,CA_,ray(k,CA_,{F.ux(x),F.uy(y)}))*az;
        f2 peer;float expected;
        if(!mapToCam(k,front,CB_,peer,expected) || !inside(peer))return false;
        const float b=H.s->d.load(H.dx(peer.x),H.dy(peer.y));
        if((asU(b)&47u)==33u && b*(H.nearM+.015f)>H.nearM)return fabsf(b*expected-H.nearM)<b*.00075f;
    }
    return false;
}

// A stationary sleeve can lose its own lighting when the fresh
// seed sees scenery or a deeper fold. Confirm the tracked surface on
// both guides. Require two matching axial neighbors for a direct hit,
// all four to replace far depth and extra color proof at a silhouette.
static int stillSleeve(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                      const Cand& f,const Cand& h,f2 t,f3 point,f2 uf,float z,u32 raw) {
    const auto& pair=*cfg.material;
    const auto* j=pair.j;
    const bool fold=f.fg && f.tz<.65f && f.tz-h.tz>.03f*f.tz+.005f && f.tz-h.tz<.060f;
    if(!(f.ok && (fold || (!f.fg && f.tz>1.f && f.tz<1.e29f)) && f.err<=.2f &&
         h.ok && h.fg && h.err<=.2f && h.sz>H.nearM+.01f && h.sz<(fold?.32f:.25f) &&
         k.P(CD_)[10]<.42f && cfg.handsStill && H.g && H.g->mask==3u &&
         k.prm2(3)>0 && pair.tip[3]==1.f && j[0].h[3]>0.f && j[0].h[3]<=34.f &&
         j[1].h[3]==0 && j[3].f[3]>0 && j[0].f[3]*j[1].f[3]*j[4].f[3]*j[5].f[3]>0 &&
         cfg.enabled(afw_live::ThinWorld) && cfg.enabled(afw_live::TransparentFresh) &&
         cfg.enabled(afw_live::WorldColorFootprint)))return 0;
    const float dx=(h.su.x-t.x)*k.sz(0),dy=(h.su.y-t.y)*k.sz(1);
    const float A=.006f*z+.0006f,B=.006f*h.sz+.0006f;
    const bool direct=(raw&48u)==32u && fabsf(asF(raw)*z-F.nearM)<asF(raw)*A;
    // At a settled fold the projected center can hit a slightly deeper
    // fabric layer. Require the same depth and color witnesses as an edge.
    const bool edge=f.fg ? (raw&63u)==33u && asF(raw)*(z+.006f)<F.nearM && asF(raw)*(z+.020f)>F.nearM
                         : (raw&48u)==0u && asF(raw)>1.e-7f && asF(raw)<F.nearM;
    if(!((direct || edge) && dx*dx+dy*dy<.04f && squared(pos(k,CB_)-pos(k,CD_))<.0005f*.0005f &&
         squared(xyz(j[3].f)-xyz(j[3].h))<=1.e-6f && squared(xyz(j[3].q))<=1.e-6f &&
         (fold?(sourceBits(F,f.su)&63u)==32u:(sourceBits(F,f.su)&48u)==0u)))return 0;
    auto reach=[&](int i) {
        const f3 wrist=xyz(j[i].f),dir=xyz(j[i+4].f)-wrist;
        const float u=sat(dot3(point-wrist,dir)/std::max(squared(dir),1.e-8f));
        return sqrtf(squared(point-(wrist+dir*u)));
    };
    const float l=reach(0),r=reach(1);
    if(std::min(l,r)>.09f || fabsf(l-r)<.04f)return 0;
    const int i=l<r?0:1;
    const f3 blade=xyz(pair.tip)-xyz(j[3].f),local=point-xyz(j[3].f);
    const float u=sat(dot3(local,blade)/std::max(squared(blade),1.e-8f));
    if(squared(local-blade*u)<.06f*.06f ||
       squared(xyz(H.g->a[i])-xyz(H.g->b[i]))>.0005f*.0005f ||
       squared(xyz(H.g->q[i]))>1.e-6f || squared(xyz(j[i].q))>1.e-6f ||
       squared(xyz(j[i].f)-xyz(j[i].h))>.0005f*.0005f ||
       squared(xyz(j[i+4].q))>1.e-6f ||
       squared(xyz(j[i+4].f)-xyz(j[i+4].h))>.0005f*.0005f)return 0;
    const int fx=F.dx(uf.x),fy=F.dy(uf.y),hx=H.dx(h.su.x),hy=H.dy(h.su.y);
    if(fx<1 || fy<1 || fx>=F.dw-1 || fy>=F.dh-1 ||
       hx<1 || hy<1 || hx>=H.dw-1 || hy>=H.dh-1)return 0;
    const float held=H.s->d.load(hx,hy);
    if(!((asU(held)&48u)==32u && fabsf(held*h.sz-H.nearM)<held*B))return 0;
    if(fold && ((asU(held)&63u)!=33u || (raw&62u)!=32u))return 0;
    int count=0,prior=0;
    for(int j=0;j<4;j++) {
        const int x=(j&1)?0:((j&2)?1:-1),y=(j&1)?((j&2)?1:-1):0;
        const float a=F.s->d.load(fx+x,fy+y),b=H.s->d.load(hx+x,hy+y);
        const float da=a*z-F.nearM,db=b*h.sz-H.nearM;
        if(da>a*A || db>b*B || ((asU(a)&16u) && da>=-a*A) ||
           ((asU(b)&16u) && db>=-b*B))return 0;
        if((asU(b)&48u)==32u && fabsf(db)<b*B) {
            ++prior;
            if((asU(a)&48u)==32u && fabsf(da)<a*A)++count;
        }
    }
    if(direct)return count;
    // A silhouette may miss the fresh depth center by one guide texel.
    // Keep current depth and require the fresh color to corroborate B.
    if(!count || prior<2)return 0;
    const f3 current=decision(k,F.s->c.sample(uf));
    const f3 own=decision(k,H.s->c.sample(h.su));
    const f3 backdrop=decision(k,F.s->c.sample(f.su));
    return squared(current-own)<squared(current-backdrop)?2:0;
}
// Mirror r3armWitness. Track the same wrist and elbow and require
// a current-eye sample that independently supports the held color.
static bool armWitness(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                       const Cand& f,const Cand& h,f2 t,f3 point,f2 uf,float mz,u32 raw) {
    const auto *j=cfg.material->j;
    const float *b=k.P(CB_);
    const f2 turn={(h.su.x-t.x)*(b[17]-b[16]),(h.su.y-t.y)*(b[19]-b[18])};
    if(!(H.g && H.g->mask==3u && k.prm2(3)>0 &&
         cfg.material->tip[3]==1.f && j[0].h[3]>0.f && j[0].h[3]<=34.f &&
         j[1].h[3]==0.f && j[0].f[3]*j[1].f[3]*j[4].f[3]*j[5].f[3]>0 &&
         turn.x*turn.x+turn.y*turn.y<.020f*.020f &&
         squared(pos(k,CB_)-pos(k,CD_))<.007f*.007f))return false;
    const float dl=sqrtf(squared(point-xyz(j[0].f))),dr=sqrtf(squared(point-xyz(j[1].f)));
    if(std::min(dl,dr)>.19f || fabsf(dl-dr)<.04f)return false;
    const int i=dl<dr?0:1;
    const f3 grip=xyz(H.g->b[i])-xyz(H.g->a[i]);
    const f3 wrist=xyz(j[i].f)-xyz(j[i].h);
    const f3 elbow=xyz(j[i+4].f)-xyz(j[i+4].h);
    if(squared(grip)>.006f*.006f || squared(xyz(H.g->q[i]))>.001f*.001f ||
       squared(wrist-grip)>.0005f*.0005f || squared(elbow-wrist)>.00075f*.00075f ||
       squared(xyz(j[i].q))>.001f*.001f || squared(xyz(j[i+4].q))>.003f*.003f)return false;
    const int x=F.dx(uf.x),y=F.dy(uf.y);
    const u32 old=sourceBits(H,h.su)&62u;
    if((old&46u)!=32u || (sourceBits(F,f.su)&62u)!=0u)return false;
    const float tol=.006f*mz+.0006f;
    auto agrees=[&](u32 bits) {
        const float d=asF(bits);
        return (bits&62u)==old && fabsf(d*mz-F.nearM)<d*tol;
    };
    if(!agrees(raw)) {
        if(!((raw&62u)==0u && asF(raw)>1.e-7f && asF(raw)<F.nearM &&
             x>0 && y>0 && x<F.dw-1 && y<F.dh-1))return false;
        if(!agrees(F.s->d.bits(x-1,y)) && !agrees(F.s->d.bits(x+1,y)) &&
           !agrees(F.s->d.bits(x,y-1)) && !agrees(F.s->d.bits(x,y+1)))return false;
    }
    const f3 current=decision(k,F.s->c.sample(uf));
    const f3 prior=decision(k,H.s->c.sample(h.su));
    const f3 backdrop=decision(k,F.s->c.sample(f.su));
    return squared(current-prior)<squared(current-backdrop);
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

static float coverAt(const SrcCam &s,f2 uv){
    float px=(uv.x+s.jitter.x)*s.dw-.5f,py=(uv.y+s.jitter.y)*s.dh-.5f;int x=int(floorf(px)),y=int(floorf(py));float fx=px-x,fy=py-y;
    auto c=[&](int dx,int dy){return float(s.s->d.bits(clampi(x+dx,0,s.dw-1),clampi(y+dy,0,s.dh-1))&15u)/15.f;};
    return (c(0,0)*(1-fx)+c(1,0)*fx)*(1-fy)+(c(0,1)*(1-fx)+c(1,1)*fx)*fy;
}
// Mirror r3armorColor, including both jittered coverage grids.
static f3 armorColor(const K& k,const SrcCam& F,const SrcCam& H,f2 fresh,f2 prev,
                     f2 uv,f3 original,f3 lit) {
    const float dx=uv.x-prev.x,dy=uv.y-prev.y,d=dx*dx+dy*dy;
    if(d>2.25e-6f) {
        auto smooth=[&](float lo,float hi) {
            const float t=sat((d-lo)/(hi-lo));
            return t*t*(3.f-2.f*t);
        };
        if(d>=1.e-4f)return original;
        const float support=1.f-smooth(4.e-6f,1.e-4f);
        const float coverRisk=sat(15.f*std::max(coverAt(F,fresh),coverAt(H,prev)));
        const f3 prevCode=decision(k,original),litCode=decision(k,lit);
        const f3 v=litCode-prevCode;
        const float change=.2126f*fabsf(v.x)+.7152f*fabsf(v.y)+.0722f*fabsf(v.z);
        const float weight=1.f/sqrtf(1.f+256.f*change*change);
        return decisionLerp(k,original,lit,support*(1.f+(weight-1.f)*coverRisk*smooth(2.25e-6f,1.6e-5f)),prevCode,litCode);
    }
    return lit;
}
// Mirror r3diagonalSteel. The existing center and side tests run first.
static bool diagonalSteel(const SrcCam& F,const SrcCam& H,int px,int py,int fx,int fy,
                          float oldZ,float az) {
    if(fx<1 || fy<1 || fx>=F.dw-1 || fy>=F.dh-1)return false;
    bool live=false;
    for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x) {
        const u32 flags=F.s->d.bits(fx+x,fy+y);
        const float d=asF(flags);
        const float reach=(x || y) && (flags&60u)==16u ? .041f : .025f;
        if((flags&32u) || d*(az-reach)>F.nearM)return false;
        if((x==0)==(y==0) && (flags&60u)==16u &&
           fabsf(d*az-F.nearM)<=d*(.020f*az+.002f))live=true;
        if(x && y) {
            const u32 saved=H.s->d.bits(px+x,py+y);
            const float depth=asF(saved);
            if((saved&60u)!=16u || !(fabsf(depth*oldZ-H.nearM)<=depth*(.020f*oldZ+.002f)))return false;
        }
    }
    return live;
}
// Mirror r3steelBoundary. The original search and color-only rules
// still own all ordinary hits.
static bool steelBoundary(const K& k,const SrcCam& F,const SrcCam& H,int px,int py,
                          f2 uv,f3 hit,float oldZ,bool outer) {
    f2 live;float z;
    if(!mapToCam(k,hit,CA_,live,z) || fabsf(live.x-.5f)>.495f || fabsf(live.y-.5f)>.495f)return false;
    const int fx=F.dx(live.x),fy=F.dy(live.y);
    if(fx<1 || fy<1 || fx>=F.dw-1 || fy>=F.dh-1)return false;
    const u32 center=F.s->d.bits(fx,fy);
    if((center&62u)!=16u || fabsf(asF(center)*z-F.nearM)>asF(center)*.006f)return false;
    int fresh=0,prior=0,axes=0,corners=0,liveCorners=0;
    const float extent=outer?.022f:.006f;
    for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x) {
        if(!x && !y)continue;
        const bool corner=x && y;
        const u32 a=H.s->d.bits(px+x,py+y);
        const float da=asF(a);
        const bool held=(a&60u)==16u && fabsf(da*oldZ-H.nearM)<=da*extent;
        if((a&32u) || (!held && da*oldZ>.75f*H.nearM))return false;
        const u32 b=F.s->d.bits(fx+x,fy+y);
        const float db=asF(b);
        const bool current=(b&60u)==16u && fabsf(db*z-F.nearM)<=db*extent;
        if((b&32u) || (!current && db*z>.75f*F.nearM))return false;
        if(corner) {
            if(held)++corners;
            if(current)++liveCorners;
            continue;
        }
        if(current)++fresh;
        if(held)++prior;
        if(current && held)axes|=x?1:2;
    }
    if(fresh<3 || corners<2 || liveCorners<2 || (outer ? prior<4 : axes!=3))return false;
    if(!H.s->c.p || !F.s->c.p)return false;
    const f3 gap=decision(k,H.s->c.sample(uv))-decision(k,F.s->c.sample(live));
    return fabsf(gap.x)<=.125f && fabsf(gap.y)<=.125f && fabsf(gap.z)<=.125f;
}
// Mirror r3movingWrap. The first accepted view is always the
// reprojected grip. The projected current glove is a visibility test.
static bool movingWrap(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                       f3 dir,f3 hit,f2 uv,float z,float oldZ,float along) {
    const auto& pair=*cfg.material;
    const auto& wrist=pair.j[1];
    const auto& blade=pair.j[3];
    if(!(wrist.f[3]>0.f && fabsf(fabsf(wrist.q[3])-1.f)<.0001f))return false;
    const f3 arm=xyz(wrist.f)-xyz(wrist.h),move=xyz(blade.f)-xyz(blade.h);
    if(squared(move)<.001f*.001f || squared(move)>.012f*.012f ||
       squared(arm-move)>.0015f*.0015f || squared(xyz(wrist.q))>1e-6f)return false;
    const f3 axis=xyz(pair.tip)-xyz(blade.f),rad=hit-xyz(blade.f)-axis*along;
    if(squared(axis)<.09f || squared(rad)>.060f*.060f)return false;
    const int px=H.dx(uv.x),py=H.dy(uv.y);
    if(px<1 || py<1 || px>=H.dw-1 || py>=H.dh-1)return false;
    const u32 hb=H.s->d.bits(px,py);
    const float b=asF(hb);
    if((hb&62u)!=16u || !(fabsf(b*oldZ-H.nearM)<.0008f*b))return false;
    constexpr int dx[4]={-1,1,0,0},dy[4]={0,0,-1,1};
    int held=0;
    for(int j=0;j<4;j++){
        const u32 raw=H.s->d.bits(px+dx[j],py+dy[j]);
        const float d=asF(raw);
        if((raw&32u) || d*(oldZ-.004f)>H.nearM)return false;
        if((raw&62u)==16u && fabsf(d*oldZ-H.nearM)<.004f*d)++held;
    }
    if(held<3)return false;
    f2 u;float za;
    if(!mapToCam(k,hit,CA_,u,za))return false;
    const int qx=F.dx(u.x),qy=F.dy(u.y);
    if(qx<1 || qy<1 || qx>=F.dw-1 || qy>=F.dh-1)return false;
    const u32 fa=F.s->d.bits(qx,qy);
    const u32 tag=fa&62u;
    const float a=asF(fa);
    if(!(a>1e-7f && a<=1.f))return false;
    if(tag!=48u){
        const bool exact=tag==16u && fabsf(a*za-F.nearM)<.003f*a;
        if(!exact && !(tag==0u && 4.f*za*a<F.nearM))return false;
        int same=exact?1:0;
        for(int j=0;j<4;j++){
            const u32 raw=F.s->d.bits(qx+dx[j],qy+dy[j]);
            const float d=asF(raw);
            if((raw&62u)==16u && fabsf(d*za-F.nearM)<.003f*d)++same;
            else if(!((raw&62u)==0u && d>1e-7f && d*(4.f*za)<F.nearM))return false;
        }
        return same>=2;
    }
    if(held<4 || !(a*(za-.006f)>F.nearM && a*(za-.035f)<F.nearM))return false;
    const float front=F.nearM/a;
    int glove=0;
    for(int j=0;j<4;j++){
        const u32 raw=F.s->d.bits(qx+dx[j],qy+dy[j]);
        const float d=asF(raw);
        if((raw&62u)==48u && fabsf(d*front-F.nearM)<.003f*d)++glove;
    }
    if(glove<3)return false;
    const f3 cover=pos(k,CA_)+(hit-pos(k,CA_))*(front/za);
    const f3 prior=xyz(wrist.h)+qrotS(wrist.q,cover-xyz(wrist.f));
    const f3 v=rotT(k,CB_,prior-pos(k,CB_));
    if(v.z>=-H.nearM)return false;
    const f2 old=proj(k,CB_,v);
    if(fabsf(old.x-.5f)>.495f || fabsf(old.y-.5f)>.495f)return false;
    const f3 rest=rotT(k,CB_,hit-pos(k,CB_));
    if(rest.z>=-H.nearM)return false;
    const float sweep=proj(k,CB_,rest).x-uv.x,gap=old.x-uv.x;
    if(sweep*gap>=-gap*gap)return false;
    const u32 hd=sourceBits(H,old);
    const float d=asF(hd);
    if((hd&62u)!=48u || !(fabsf(-v.z*d-H.nearM)<.0025f*d))return false;
    const float nearZ=-rotT(k,CD_,cover-pos(k,CD_)).z;
    float depth;
    if(!(nearZ>k.dPw() && nearZ<z-.004f) ||
       !mapToCam(k,pos(k,CD_)+dir*nearZ,CA_,u,depth) ||
       fabsf(u.x-.5f)>.495f || fabsf(u.y-.5f)>.495f)return false;
    const u32 exposed=sourceBits(F,u);
    return std::abs(F.dx(u.x)-qx)>2 && (exposed&62u)==16u &&
           asF(exposed)*(depth+.006f)<F.nearM &&
           fabsf(asF(exposed)*za-F.nearM)<.012f*asF(exposed);
}


// A narrow steel glint can disappear in one eye on a short stroke.
// Refine the target ray in the old pose and check the fresh blade
// independently. Limit a two-background miss to a narrower radius
// and a shorter image displacement than a measured blade facet.
static bool sweepSteel(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                         f2 t,f3 color,bool far,bool blind,bool sky,float limit,f2& uv,float& depth,f3& own,bool extended=false) {
    if(cfg.handsStill || !cfg.material || !H.g || H.g->mask!=3 || !cfg.worldColorFootprint ||
       !cfg.enabled(afw_live::WorldColorFootprint) || !cfg.enabled(afw_live::MovingWorld) ||
       !cfg.enabled(afw_live::ThinWorld) || !cfg.enabled(afw_live::TransparentFresh) ||
       !(k.prm2(3)>0))return false;
    const auto& pair=*cfg.material;
    const auto& blade=pair.j[3];
    const float dt=pair.j[0].h[3];
    if(!(blade.f[3]>0) || pair.j[1].h[3]!=0 || !(dt>0 && dt<=50) ||
       squared(xyz(blade.f)-xyz(blade.h))>4.e-7f*dt*dt ||
       squared(xyz(blade.q))>6.e-8f*dt*dt)return false;
    const f3 dir=rotR(k,CD_,ray(k,CD_,t));
    const f3 base=xyz(blade.f)-pos(k,CD_),axis=xyz(pair.tip)-xyz(blade.f);
    auto cross=[](f3 a,f3 b){return f3{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};
    const f3 normal=cross(dir,axis);
    const float scale=squared(normal),side=dot3(normal,base);
    if(scale<.012f || side*side>.032f*.032f*scale)return false;
    depth=dot3(cross(base,axis),normal)/scale;
    if(depth<.4f || depth>1.25f)return false;
    const float along=dot3(dir*depth-base,axis)/std::max(1.e-8f,squared(axis));
    if(along<=.08f || along>=.95f)return false;
    f3 hit=pos(k,CD_)+dir*depth;
    const f3 old=xyz(blade.h)+qrotS(blade.q,hit-xyz(blade.f));
    f3 v=rotT(k,CB_,old-pos(k,CB_));
    if(v.z>=-.15f)return false;
    auto interior=[](f2 p){return fabsf(p.x-.5f)<=.49f && fabsf(p.y-.5f)<=.49f;};
    uv=proj(k,CB_,v);
    if(!interior(uv))return false;
    const u32 first=sourceBits(H,uv);
    const float d=asF(first);
    if((first&48u)!=16u || !(d>1.e-7f))return false;
    const f3 step=rotT(k,CB_,qrotS(blade.q,dir));
    if(step.z>-.4f)return false;
    const float delta=(-H.nearM/d-v.z)/step.z;
    if(fabsf(delta)>.115f*depth+.004f)return false;
    depth+=delta;
    v=v+step*delta;
    hit=hit+dir*delta;
    uv=proj(k,CB_,v);
    if(!interior(uv))return false;
    const f3 off=hit-xyz(blade.f);
    const float s=dot3(off,axis)/std::max(1.e-8f,squared(axis));
    const bool widened=blind && squared(off-axis*s)>=.030f*.030f;
    if(depth<.48f || depth>1.2f || s<=.10f || s>=.95f || squared(off-axis*s)>=.032f*.032f ||
       limit<depth-.025f || (!far && limit>depth+.040f))return false;
    f2 current,rest;float z,unused;
    if(!mapToCam(k,hit,CB_,rest,unused) || !mapToCam(k,hit,CA_,current,z) || !interior(current))return false;
    const float dx=(uv.x-rest.x)*k.sz(0),dy=(uv.y-rest.y)*k.sz(1);
    const float travel=dx*dx+dy*dy;
    if(travel<1.5f*1.5f || travel>9.f*9.f)return false;
    const bool fast=travel>4.5f*4.5f;
    const bool tilted=!far && !fast && limit>depth+.025f;
    // An outer fast facet needs actual steel in both centers.
    const bool outer=fast && squared(off-axis*s)>=.025f*.025f;
    const bool extra=along<=.22f || s<=.20f || (blind && travel>3.f*3.f);

    const bool reach=!fast && travel>3.f*3.f && (blind || extended || tilted) &&
                     side*side<.009f*.009f*scale && delta>.025f;
    if((widened || tilted || (extended && !(extra || fast))) && !reach)return false;
    const u32 center=sourceBits(H,uv),now=sourceBits(F,current);
    bool seam=widened || tilted || (extended && !(extra || fast)) || (center&15u)>8u || (far && (center&8u));
    if((center&48u)!=16u || (seam && !reach) ||
       ((now&32u) || (center&now&8u)) ||
       fabsf(asF(center)*v.z+H.nearM)>asF(center)*(.015f*depth+.0015f) ||
       asF(now)*(z-std::min(.024f,.03f*z))>F.nearM)return false;
    if(outer && (!far || (now&56u)!=16u))return false;
    // A return stroke can run away from the supporting edge.
    // Require a measured bright facet in both eyes before reversing.
    const float horizontal=rotT(k,CD_,normal).x;
    const bool back=fast && !far && (now&62u)==16u && fabsf(asF(now)*z-F.nearM)<=asF(now)*.008f &&
                    side*side<.008f*.008f*scale && side*horizontal*dx<0.f;
    const float w=std::max(fabsf(dx),fabsf(dy));
    const int ix=int(roundf((back?-dx:dx)/w)),iy=int(roundf(dy/w));
    const int hx=H.dx(uv.x)+ix,hy=H.dy(uv.y)+iy,fx=F.dx(current.x)+ix,fy=F.dy(current.y)+iy;
    if(hx<0 || hx>=H.dw || hy<0 || hy>=H.dh || fx<0 || fx>=F.dw || fy<0 || fy>=F.dh)return false;
    const u32 h1=H.s->d.bits(hx,hy),f1=F.s->d.bits(fx,fy);
    if((h1&48u)!=16u || (f1&48u)!=16u ||
       fabsf(asF(h1)*v.z+H.nearM)>asF(h1)*.024f ||
       fabsf(asF(f1)*z-F.nearM)>asF(f1)*.040f)return false;
    // A steep facet changes range in both eyes along the same step.
    // A closer tap on just one side may be a different object.
    const float hz=-v.z;
    if(asF(now)*(z-(.025f*z+.0025f))>F.nearM &&
       (((now|center)&60u)!=16u || asF(f1)<=asF(now)))return false;
    const bool slopeH=asF(h1)*(hz-.004f)>H.nearM;
    const bool slopeF=asF(f1)*(z-.004f)>F.nearM;
    // Leave a flat glint alone when both current and old taps are mixed.
    if(!far && (center&now&4u) && !slopeH && !slopeF)return false;
    if((asF(h1)*(hz-(.015f*depth+.0015f))>H.nearM && !slopeF) ||
       (asF(f1)*(z-(.020f*z+.002f))>F.nearM && !slopeH) ||
       (asF(now)*(z-(.015f*z+.0015f))>F.nearM && !(slopeH && slopeF)))return false;
    const f3 Y={54.f/256.f,183.f/256.f,19.f/256.f};
    own=H.s->c.sample(uv);
    const float held=dot3(sparkSignal(k,H.s->c,uv),Y),baseY=dot3(decision(k,color),Y);
    const float inside=dot3(sparkSignal(k,H.s->c,{H.ux(hx),H.uy(hy)}),Y);
    // For a steep measured edge the inner color can be quite dark.
    // Keep an average contrast of 32 levels across the two old taps.
    const bool strong=extra || fast || seam;
    if(held<=baseY+(sky?.25f:(strong?.125f:.15625f)) ||
       inside<=baseY+(strong?.09375f:.125f) || (strong && inside+held<=2*baseY+.25f) ||
       inside<held-.125f || inside>held+.15625f)return false;
    if(strong) {
        // Compare the projected blade interval at a fixed row. The nearest
        // axis point changes with x and can split the last restored row.
        const f3 av=rotT(k,CD_,axis),gate=rotT(k,CD_,base+axis*.18f);
        const float ry=ray(k,CD_,t).y;
        const float y0=gate.y+ry*gate.z, slope=av.y+ry*av.z;
        // The projected root can lie below the measured facet.
        // Keep both centers clear and retain a margin at the grip.
        if((y0-.08f*slope)*slope>=0.f ||
           ((y0-.06f*slope)*slope>=0.f && (s<=.11f || ((now|center)&62u)!=16u)))return false;
        // A slower sweep can also expose the central blade when
        // both world rays missed. Keep the tip and outer strip out.
        if(!fast && (y0+.04f*slope)*slope<0.f &&
           (!blind || side*side>=.008f*.008f*scale || (y0+.52f*slope)*slope<0.f))seam=true;
        // An inclined facet can alternate between fresh steel and the
        // background. Require steel on both inner taps and the fresh ray.
        if(seam && (!reach || (y0+.52f*slope)*slope<0.f || (y0+.12f*slope)*slope>=0.f ||
           ((h1|f1)&60u)!=16u || (now&56u)!=16u || ((now&4u) && (center&62u)!=16u) ||
           !slopeH || !slopeF ||
           held<=.65f || inside<=.65f))return false;
        if(back && ((y0+.12f*slope)*slope>=0.f || (y0+.52f*slope)*slope<=0.f ||
                    !slopeH || !slopeF || (f1&60u)!=16u))return false;
        const bool lower=y0*slope>=0.f;
        // At the hilt keep to the projected inner span. The
        // refined facet radius can vary across neighboring pixels.
        if(lower && ((now&56u)!=16u || side*side>=.008f*.008f*scale ||
                     squared(off-axis*s)>=.025f*.025f))return false;
        // A one-texel horizontal lookup must deviate by no more than a
        // third texel from the normal. Require the measured far facet.
        const bool incline=asF(h1)*(hz-.004f*hz)>H.nearM;
        const bool repeated=fabsf(asF(h1)*hz-H.nearM)<asF(h1)*.0005f && delta>(lower?.010f:.020f);
        if(dt>34.f || horizontal*horizontal<.90f*scale || (!back && side*horizontal*dx<=0.f) ||
           iy!=0 || !(incline || repeated) || delta<=0.f ||
           !(pair.j[0].f[3]>0 && pair.j[1].f[3]>0) ||
           squared(hit-xyz(pair.j[0].f))<=.20f*.20f || squared(hit-xyz(pair.j[1].f))<=.20f*.20f ||
           (!seam && ((center|h1)&60u)!=16u) || held<=.5f || inside<=.5f)return false;
    }
    // Allow four display codes for interpolation and HDR quantization
    // at the outer sample and its second supporting tap only.
    // A measured glint outside the inner band can be restored only
    // when the fresh color independently supports a bright surface.
    if(outer || seam || back) {
        const float light=dot3(sparkSignal(k,F.s->c,current),Y);
        if((seam && (now&4u)) ? fabsf(light-held)>.03125f :
           light<=held-((seam || back)?.125f:(.21875f+4.f/255.f)))return false;
    }
    // Do not extend a blade behind a hand or a nearer static edge.
    for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i) {
        const u32 h=H.s->d.bits(clampi(hx-ix+i,0,H.dw-1),clampi(hy-iy+j,0,H.dh-1));
        const u32 f=F.s->d.bits(clampi(fx-ix+i,0,F.dw-1),clampi(fy-iy+j,0,F.dh-1));
        if(((h|f)&32u) || asF(h)*(hz-((h&16u)?.040f:.004f))>H.nearM ||
                          asF(f)*(z-((f&16u)?.040f:.004f))>F.nearM)return false;
    }
    if(now&16u)return asF(now)*(z+.040f)>=F.nearM;
    if((fast || (extra && (!(f1&8u) || (center&62u)==16u))) && asF(now)*(z+.50f)<F.nearM)return true;
    // At an oblique edge the opposite eye may see past the facet.
    // Require a connected pair moving into the blade in both sensors.
    if((center&62u)!=16u || asF(now)*(z+.5f)>F.nearM ||
       fabsf(asF(f1)*z-F.nearM)>asF(f1)*(.015f*z+.0015f) ||
       hx+ix<0 || hx+ix>=H.dw || hy+iy<0 || hy+iy>=H.dh ||
       fx+ix<0 || fx+ix>=F.dw || fy+iy<0 || fy+iy>=F.dh)return false;
    const u32 f2nd=F.s->d.bits(fx+ix,fy+iy),h2nd=H.s->d.bits(hx+ix,hy+iy);
    if((f2nd&48u)!=16u || (h2nd&48u)!=16u ||
       fabsf(asF(f2nd)*z-F.nearM)>asF(f2nd)*.040f ||
       fabsf(asF(h2nd)*hz-H.nearM)>asF(h2nd)*.040f)return false;
    const float second=dot3(sparkSignal(k,H.s->c,{H.ux(hx+ix),H.uy(hy+iy)}),Y);
    if(fabsf(second-held)<.125f+4.f/255.f)return true;
    // On bright steel a smooth falloff can span more than one
    // contrast step. Tighten the limit near the tip or when both
    // world rays missed, and require both depth slopes there.
    return far && slopeH && ((h1|h2nd|f2nd)&60u)==16u &&
           ((!blind && s<.875f && held-second<.1875f) ||
            (slopeF && s<.90f && held-second<.125f+6.f/255.f)) &&
           held>.65f && second>.5f && held>inside && inside>second &&
           inside-second<.125f && fabsf(held+second-2.f*inside)<.0625f;
}

// Mirror r3slideSteel. Keep light-only retries separate from a missing
// facet where a current steel witness is required before restoring depth.
static bool slideSteel(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                       const Cand& f,const Cand& h,f2 t,bool missing,f2& uv,float& depth,float& weight,bool search=false,bool gap=false) {
    if(cfg.handsStill || !cfg.material || !H.g || H.g->mask!=3 || !cfg.worldColorFootprint ||
       !cfg.enabled(afw_live::WorldColorFootprint) || !cfg.enabled(afw_live::MovingWorld) ||
       !cfg.enabled(afw_live::ThinWorld) || !cfg.enabled(afw_live::TransparentFresh) ||
       !(k.prm2(3)>0) || f.fg)return false;
    const auto& pair=*cfg.material;
    const auto& blade=pair.j[3];
    const float dt=pair.j[0].h[3];
    if(!(blade.f[3]>0) || pair.j[1].h[3]!=0 || !(dt>0 && dt<=50) ||
       squared(xyz(blade.f)-xyz(blade.h))>4.e-7f*dt*dt ||
       squared(xyz(blade.q))>6.e-8f*dt*dt)return false;
    bool haze=false,wrap=false;
    if(!search) {
        const u32 tag=(missing?sourceBits(H,h.su):sourceBits(F,f.su))&63u;
        if((tag&48u)!=16u)return false;
        wrap=(tag&62u)==16u;
        haze=(tag&15u)>3u;
        if(haze && (missing?(h.tz<.35f || (tag&8u)!=0u):
                    (f.err>.35f || f.tz>.48f || !h.ok || h.fg || fabsf(h.tz-f.tz)>.04f*f.tz+.002f)))return false;
    }
    auto interior=[](f2 s){return fabsf(s.x-.5f)<=.495f && fabsf(s.y-.5f)<=.495f;};
    const f3 dir=rotR(k,CD_,ray(k,CD_,t));
    depth=missing?h.tz:f.tz;
    if(search) {
        const f3 base=xyz(blade.f)-pos(k,CD_),axis=xyz(pair.tip)-xyz(blade.f);
        auto cross=[](f3 a,f3 b){return f3{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};
        const f3 normal=cross(dir,axis);
        const float scale=squared(normal),side=dot3(normal,base);
        if(scale<.012f || side*side>.024f*.024f*scale)return false;
        depth=dot3(cross(base,axis),normal)/scale;
        if(depth<.20f || depth>1.2f)return false;
    }
    f3 hit=pos(k,CD_)+dir*depth;
    const f3 old=xyz(blade.h)+qrotS(blade.q,hit-xyz(blade.f));
    f3 v=rotT(k,CB_,old-pos(k,CB_));
    if(v.z>=-.15f)return false;
    uv=proj(k,CB_,v);
    if(!interior(uv))return false;
    bool check=haze;
    const u32 mask=(missing && !search && h.tz>=.35f)?56u:60u;
    if(missing) {
        const u32 oldBits=sourceBits(H,uv);
        const float d=asF(oldBits);
        check=check || (oldBits&4u)!=0u;
        wrap=wrap && (oldBits&62u)==16u;
        if((oldBits&mask)!=16u || !(d>1.e-7f))return false;
        const f3 step=rotT(k,CB_,qrotS(blade.q,dir));
        if(step.z>-.4f)return false;
        const float delta=(-H.nearM/d-v.z)/step.z;
        if(fabsf(delta)>(search?.115f:.075f)*depth+.004f)return false;
        depth+=delta;
        v=v+step*delta;
        hit=hit+dir*delta;
        uv=proj(k,CB_,v);
    }
    const f3 axis=xyz(pair.tip)-xyz(blade.f),off=hit-xyz(blade.f);
    const float s=dot3(off,axis)/std::max(1.e-8f,squared(axis));
    const float radius2=squared(off-axis*sat(s));
    if(gap && wrap && missing && !search && f.have && !f.ok && h.ok &&
       s<-.10f && s>-.36f && depth>.20f && depth<.38f &&
       h.tz<.38f && fabsf(depth-h.tz)<.012f && (cfg.ownership&8u)!=0u &&
       cfg.heldMoveBit && k.prm3(2)>.5f)
        return movingWrap(k,F,H,cfg,dir,hit,uv,depth,-v.z,s);
    if(s<=.075f || s>=1.01f || radius2>=0.035f*0.035f)return false;
    const bool outer=radius2>=.032f*.032f;
    if(search && depth<.35f)return false;
    const int px=H.dx(uv.x),py=H.dy(uv.y);
    if(px<1 || py<1 || px>=H.dw-1 || py>=H.dh-1)return false;
    const u32 center=H.s->d.bits(px,py);
    if(search && (center&2u))return false;
    const float d=asF(center),z=missing?depth:-v.z;
    check=check || (center&4u)!=0u;
    if((center&mask)!=16u || !(d>1.e-7f) ||
       fabsf(d*v.z+H.nearM)>d*((missing?.009f:.012f)*(z+.1f)))return false;
    static constexpr int dx[]={-1,1,0,0},dy[]={0,0,-1,1};
    int support=0,coverage=0;
    for(int i=0;i<4;i++) {
        const u32 bits=H.s->d.bits(px+dx[i],py+dy[i]);
        if(bits&32u)return false;
        const float a=asF(bits);
        if((bits&mask)==16u && fabsf(a*v.z+H.nearM)<=a*(.016f*z+.0016f)) {
            ++support;
            if(!(bits&4u))++coverage;
        }
    }
    if(outer || support<3) {
        if(!missing || check || depth<.35f || s<=.20f || s>=.95f || (center&62u)!=16u)return false;
        if(outer ? (!search || support!=4) : (search || radius2>=.012f*.012f || support!=2))return false;
        weight=1.f;
        return steelBoundary(k,F,H,px,py,uv,hit,-v.z,outer);
    }
    if(!missing) {
        weight=haze?.70f:.875f;
        return !haze || support==4;
    }
    check=check || coverage<3 || ((center&3u)==3u && coverage<4);
    if((center&3u)==3u && support!=4)return false;
    f2 a;float az;
    if(!mapToCam(k,hit,CA_,a,az) || !interior(a))return false;
    const u32 f0=sourceBits(F,a);
    if((f0&32u) || asF(f0)*(az-.025f)>F.nearM)return false;
    const int fx=F.dx(a.x),fy=F.dy(a.y);
    bool witness=false;
    int covered=0;
    for(int i=0;i<4;i++) {
        const u32 bits=F.s->d.bits(clampi(fx+dx[i],0,F.dw-1),clampi(fy+dy[i],0,F.dh-1));
        if(bits&32u)return false;
        const float w=asF(bits);
        if((bits&60u)==16u && fabsf(w*az-F.nearM)<=w*(.020f*az+.002f))witness=true;
        if((bits&56u)==16u && fabsf(w*az-F.nearM)<=w*(.015f*az+.0015f))++covered;
    }
    // Only one side may rely on haze-covered steel.
    if(check) {
        if(support!=4 || (f0&60u)!=16u || fabsf(asF(f0)*az-F.nearM)>asF(f0)*(.015f*az+.0015f))return false;
        if(!H.s->c.p || !F.s->c.p)return false;
        const f3 gap=sparkSignal(k,H.s->c,uv)-sparkSignal(k,F.s->c,a);
        if(fabsf(gap.x)>.125f || fabsf(gap.y)>.125f || fabsf(gap.z)>.125f)return false;
    }
    if(!witness) {
        if(check || depth<.35f || (center&62u)!=16u || support!=4)return false;
        const bool match=(f0&56u)==16u && fabsf(asF(f0)*az-F.nearM)<=asF(f0)*(.015f*az+.0015f);
        if(!covered || (!match && covered<2)) {
            if(!search || coverage<4 || !diagonalSteel(F,H,px,py,fx,fy,-v.z,az))return false;
        }
    }
    weight=1.f;
    return true;
}
// Mirror r3sleeveRim. Only the stationary held pixel can supply color.
static bool sleeveRim(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                      const Cand& f,const Cand& h,f2 t,f3& color,float& weight) {
    if(!cfg.handsStill || !cfg.material || !H.g || H.g->mask!=3 || !F.hero || !H.hero ||
       !f.fg || !h.ok || (!h.fg && h.tz<=1.8f) || h.err>.2f || f.tz<.15f || f.tz>.6f ||
       f.err>2.2f || k.prm2(3)<=0)return false;
    if(h.fg && !(f.err<=.20f && h.tz>f.tz+.010f && h.tz<f.tz+.023f))return false;
    const auto* j=cfg.material->j;
    if(j[1].h[3]!=0 || j[0].h[3]<=0 || j[0].h[3]>50 ||
       fabsf(h.su.x-t.x)*k.sz(0)>.02f || fabsf(h.su.y-t.y)*k.sz(1)>.02f ||
       squared(pos(k,CB_)-pos(k,CD_))>1.e-10f || !j[0].f[3] || !j[1].f[3] ||
       !j[4].f[3] || !j[5].f[3] || (sourceBits(F,f.su)&63u)!=33u)return false;
    const f3 p=pos(k,CA_)+rotR(k,CA_,ray(k,CA_,f.su))*f.sz;
    auto arm=[&](int i) {
        const f3 a=xyz(j[i].f),r=xyz(j[i+4].f)-a,b=p-a;
        return sqrtf(squared(b-r*sat(dot3(b,r)/std::max(squared(r),1e-8f))));
    };
    const float d0=arm(0),d1=arm(1);
    const int w=d0<d1?0:1;
    const f3 a=xyz(j[w].f)-xyz(j[w].h),b=xyz(j[w+4].f)-xyz(j[w+4].h);
    if(std::min(d0,d1)>.18f || std::max(squared(a),squared(b))>2.5e-7f*f.tz*f.tz ||
       std::max(squared(xyz(j[w].q)),squared(xyz(j[w+4].q)))>2.5e-7f)return false;
    const int x=H.dx(h.su.x),y=H.dy(h.su.y);
    if(x<1 || y<1 || x>=H.dw-1 || y>=H.dh-1)return false;
    const auto mask=asU(H.s->d.load(x,y))&63u;
    if(h.fg?mask!=33u:(mask&48u)!=0u)return false;
    auto ok=[&](int dx,int dy) {
        const float z=H.s->d.load(x+dx,y+dy);
        return (asU(z)&62u)==32u && fabsf(z*f.tz-H.nearM)<.035f*H.nearM;
    };
    // A displaced sleeve needs both the measured inside edge and
    // a continuous far surface across the silhouette.
    if(h.fg || f.err>1.5f) {
        if(!h.fg && mask!=1u)return false;
        const float l=H.s->d.load(x-1,y),r=H.s->d.load(x+1,y);
        const bool inside=(asU(l)&63u)==33u;
        const float edge=inside?l:r,far=inside?r:l;
        if((asU(edge)&63u)!=33u || (asU(far)&63u)!=1u ||
           !(far>1e-7f && far*1.8f<H.nearM &&
             fabsf(edge*f.tz-H.nearM)<(h.fg?.003f:.018f)*edge)){
            // A closed fold has no distant opening. Require both depths
            // within a contiguous, stationary patch of the same sleeve.
            if(!(h.fg && j[3].f[3]==1 && j[3].h[3]==0 && cfg.material->tip[3]==1 &&
                 j[0].h[3]<=17 && f.tz>.20f && h.tz<.32f &&
                 std::min(d0,d1)<.09f && fabsf(d0-d1)>.04f))return false;
            const f3 blade=xyz(cfg.material->tip)-xyz(j[3].f),off=p-xyz(j[3].f);
            if(squared(off-blade*sat(dot3(off,blade)/std::max(squared(blade),1.e-8f)))<.08f*.08f)return false;
            bool nearLayer=false,farLayer=false;
            for(float d:{l,r,H.s->d.load(x,y-1),H.s->d.load(x,y+1)}) {
                if(!((asU(d)&62u)==32u && d*(f.tz-.004f)<=H.nearM && d*(h.tz+.004f)>=H.nearM))return false;
                nearLayer|=fabsf(d*f.tz-H.nearM)<.007f*d;
                farLayer|=fabsf(d*h.tz-H.nearM)<.003f*d;
            }
            if(!nearLayer || !farLayer)return false;
        }
        if(!h.fg) {
            if(!(fabsf(far*h.tz-H.nearM)<.02f*H.nearM && f.sz>F.nearM))return false;
            const InverseRay rayA(k,CA_,t);
            const f2 projected=rayA.uv(f.sz);
            const f2 miss{f.su.x-projected.x,f.su.y-projected.y};
            if(!((inside?-miss.x:miss.x)*F.dw>.60f && fabsf(miss.y)*F.dh<.1f &&
                 projected.x>0 && projected.x<1 && projected.y>0 && projected.y<1))return false;
            const auto p=sourceBits(F,projected);
            if((p&63u)!=33u || !(fabsf(asF(p)*f.sz-F.nearM)<.005f*asF(p)))return false;
        }
    } else if(!ok(-1,0) && !ok(1,0) && !ok(0,-1) && !ok(0,1))return false;
    const f3 own=H.s->c.sample(h.su);
    const f3 now=decision(k,color),prior=decision(k,own);
    const float excess=dot3(now-prior,{54.f/256.f,183.f/256.f,19.f/256.f});
    const float u=sat((fabsf(excess)*255.f-8.f)/24.f);
    if(u<=0)return false;
    weight=.9375f*u*u*(3.f-2.f*u);
    color=decisionLerp(k,color,own,weight,now,prior);
    return true;
}

// Mirror the stationary blade interior and rim in r3heldSteelRim.
// Keep the correction local to the current measured surface.
static bool actorLuma(const K& k,const SrcCam& F,const SrcCam& H,
                      const Cand& f,const Cand& h,f3& color) {
    if(!F.hero || !H.hero || !f.ok || !h.ok || f.fg || h.fg ||
       !f.initialTile || !h.initialTile || f.err>.20f || h.err>.40f ||
       f.tz<=1.15f || f.tz>=4.f || fabsf(f.tz-h.tz)>=.016f*f.tz+.003f ||
       k.prm2(3)<=0.f)return false;
    int x=F.dx(f.su.x),y=F.dy(f.su.y);
    if(x<=0 || y<=0 || x>=F.dw-1 || y>=F.dh-1 ||
        (sourceBits(F,f.su)&63u)!=17u || (sourceBits(H,h.su)&63u)!=17u)return false;
    auto clear=[](const SrcCam& view,const Cand& g) {
        uint32_t marks;
        const float nearZ=ridgeTile(view,view.dx(g.su.x),view.dy(g.su.y),marks);
        return !(marks&32u) && nearZ<=std::max(view.nearM/g.sz*1.15f,1.e-7f);
    };
    if(!clear(F,f)||!clear(H,h))return false;
    for(int i=0;i<4;++i) {
        const int s=(i&1)?1:-1;
        const float d=F.s->d.load(x+(i<2?s:0),y+(i<2?0:s));
        if((asU(d)&63u)!=17u || fabsf(d*f.sz-F.nearM)>=.01f*F.nearM)return false;
    }
    const f3 lum{54.f/256.f,183.f/256.f,19.f/256.f};
    auto at=[&](float dx,float dy) {
        return F.s->c.sample({f.su.x+dx/k.sz(0),f.su.y+dy/k.sz(1)});
    };
    const f3 mean=(at(1,0)+at(-1,0)+at(0,1)+at(0,-1))*.25f;
    const f3 now=decision(k,color),local=decision(k,mean),dx=local-now;
    const float guide=dot3(decision(k,H.s->c.sample(h.su))-now,lum);
    const float a=dot3(dx,lum);
    const float span=std::max({.00001f,fabsf(dx.x),fabsf(dx.y),fabsf(dx.z)});
    const float weight=std::min(.1875f*sat(guide*a/std::max(1.e-7f,a*a)),3.5f/255.f/span);
    if(!(weight>0.f))return false;
    color=decisionLerp(k,color,mean,weight,now,local);
    return true;
}

// Same tracked edge and signed range as r3steelRange.
static bool steelRange(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                       const Cand& f,const Cand& h,f2 t,f3& color,float& weight) {
    if(!cfg.handsStill || !cfg.material || !cfg.worldColorFootprint || !H.g || H.g->mask!=3 ||
       !(cfg.enabled(afw_live::ThinWorld) && cfg.enabled(afw_live::TransparentFresh) &&
         cfg.enabled(afw_live::WorldColorFootprint)) || !(k.prm2(3)>0) ||
       !f.initialTile || !h.initialTile)return false;
    const auto* j=cfg.material->j;
    if(!(j[3].f[3]>0) || j[1].h[3]!=0 || !(j[0].h[3]>0 && j[0].h[3]<=50))return false;
    const float drift=sqrtf(squared(xyz(j[3].f)-xyz(j[3].h)))+1.55f*sqrtf(squared(xyz(j[3].q)));
    const float shift=squared(pos(k,CB_)-pos(k,CD_));
    const auto b=k.P(CB_);
    const f2 travel{(h.su.x-t.x)*(b[17]-b[16]),(h.su.y-t.y)*(b[19]-b[18])};
    if(shift>.0004f*.0004f || drift>=.0018f*f.tz ||
       travel.x*travel.x+travel.y*travel.y>.001f*.001f)return false;
    const f3 p=pos(k,CA_)+rotR(k,CA_,ray(k,CA_,f.su))*f.sz;
    const f3 axis=xyz(cfg.material->tip)-xyz(j[3].f),off=p-xyz(j[3].f);
    const float s=dot3(off,axis)/std::max(1.e-8f,squared(axis));
    if(s<=.08f || s>=1.02f || squared(off-axis*sat(s))>=.042f*.042f)return false;
    const int x=H.dx(h.su.x),y=H.dy(h.su.y);
    uint32_t mf,mh;
    const float nearF=ridgeTile(F,F.dx(f.su.x),F.dy(f.su.y),mf);
    const float nearH=ridgeTile(H,x,y,mh);
    const float tolerance=.05f*f.tz+.005f;
    if(((mf|mh)&48u) || nearF>F.nearM/f.sz*1.15f || nearH<=0 ||
       fabsf(nearH*f.tz-H.nearM)>nearH*(.07f*f.tz+.005f))return false;
    bool nearby=false,slope=false;
    unsigned matching=0;
    float upper=0,lower=0,back=0;
    const f3 own=H.s->c.sample(h.su);
    const f3 now=decision(k,color),prior=decision(k,own);
    const f3 lum{54.f/256.f,183.f/256.f,19.f/256.f};
    const float gap=dot3(now-prior,lum);
    if(fabsf(gap)<=8.f/255.f)return false;
    for(int i=0;i<4;i++) {
        int dx=i==0?-1:i==1?1:0,dy=i==2?-1:i==3?1:0;
        const float d=H.s->d.load(x+dx,y+dy);
        const bool facet=fabsf(d*f.tz-H.nearM)<d*tolerance;
        nearby|=facet;
        matching+=facet;
        slope|=fabsf(d*h.sz-H.nearM)>=.007f*H.nearM;
        const f2 uv{h.su.x+dx/k.k[60],h.su.y+dy/k.k[61]};
        const float edge=dot3(decision(k,H.s->c.sample(uv))-prior,lum);
        upper=std::max(upper,edge);
        lower=std::max(lower,-edge);
        if(!facet)back=std::max(back,fabsf(edge));
    }
    if(!nearby || !slope)return false;
    auto smooth=[](float a,float b,float v){float q=sat((v-a)/(b-a));return q*q*(3.f-2.f*q);};
    weight=sat((fabsf(gap)-(gap<0?lower:upper))*(255.f/10.f)-.8f)*
           (1.f-smooth(30.f/255.f,48.f/255.f,std::max(upper,lower)))*
           (1.f-smooth(.001f,.0018f,drift/f.tz))*smooth(.30f,.40f,f.tz);
    if(fabsf(nearH*f.tz-H.nearM)>nearH*tolerance)weight=0.f;
    if(h.tz>1.8f && gap>42.f/255.f && f.tz>.40f && matching<=2 && upper>24.f/255.f) {
        const float amount=(1.f-smooth(8.f/255.f,16.f/255.f,back))*
               smooth(42.f/255.f,64.f/255.f,gap)*smooth(.40f,.48f,f.tz)*smooth(2.f/255.f,14.f/255.f,gap-upper);
        weight=std::max(weight,amount*(1.f-smooth(.001f,.0018f,drift/f.tz)));
    }
    color=decisionLerp(k,color,own,weight,now,prior);
    return weight>0;
}

// A small gap can reveal a slightly different background in the two
// views. Use the settled donor only if the same closer surface surrounds
// the gap in both depth tiles. Cap the extra correction at 24 codes.
static inline float quietCutout(const K& k,const SrcCam& F,const SrcCam& Hd,
                                const Cand& cF,const Cand& cH,const SCfg& cfg,
                                float holdWeight,float span,float weight) {
    if(holdWeight>.499999f && cF.weakTile && cH.weakTile && cfg.handsStill &&
       cF.err<=.2f && cH.tz<1.10f*cF.tz && cfg.surfaceAgeMs>0.f && cfg.surfaceAgeMs<=24.f &&
       k.P(CD_)[10]<.42f && cfg.ownership==12u && Hd.g && Hd.g->mask==3u) {
        u32 mf,mh;
        const float a=ridgeTile(F,F.dx(cF.su.x),F.dy(cF.su.y),mf);
        const float b=ridgeTile(Hd,Hd.dx(cH.su.x),Hd.dy(cH.su.y),mh);
        if((mf&63u)==1u && a*cF.sz>1.15f*F.nearM && b*cH.sz>1.15f*Hd.nearM &&
           fabsf(b*F.nearM-a*Hd.nearM)<.08f*a*Hd.nearM) {
            const float rise=sat((span*255.f-16.f)/16.f);
            weight=std::max(weight,rise*std::min(.5f,(24.f/255.f)/std::max(span,24.f/255.f)));
        }
    }
    return weight;
}

// Limit extra donor influence to settled, distant silhouettes.
// The caller already verified weak coverage and the same foreground.
static inline float quietDistantWeight(const K&,const Cand& f,const Cand& h,
                                        float hold,float span,float weight) {
    // Both renderer paths supply the same display-domain span.
    const float settled=h.tz<80.f ? sat(1.f-(.5f-hold)*1.e6f) : sat(1.f-(.18f-hold)*4096.f);
    const float threshold=h.tz<80.f ? 16.f : 24.f;
    const float d=sat((f.tz-16.f)/4.f),a=sat((span*255.f-threshold)/8.f);
    const float lift=settled*d*d*(3.f-2.f*d)*a*a*(3.f-2.f*a);
    return weight+lift*std::min(.75f*(1.f-weight),(7.f/255.f)/std::max(span,8.f/255.f));
}

// Mirror the finite weak-coverage tie in the class-2 donor branch.
static float stillDistantPair(const K& k,bool backed,const SrcCam& F,const SrcCam& H,
                              const Cand& f,const Cand& h,f2 target,float hold,float age,
                              float span,f3& prior,float weight) {
    if(backed && hold>0.f) {
        // When the gap is deep, a real disocclusion is more likely.
        // Reduce the cap across the same 15 percent support boundary.
        const float drop=sat(((h.tz-f.tz)/f.tz-.10f)/.07f);
        const float cap=(12.f-6.5f*drop*drop*(3.f-2.f*drop))/255.f;
        const float rise=sat((span*255.f-8.f)/8.f);
        const float lift=rise*rise*(3.f-2.f*rise);
        weight=std::max(weight,sat(hold/.45f)*std::min(.75f,cap/std::max(span,8.f/255.f))*lift);
        const float shift=fabsf(h.su.x-target.x)*k.k[60]-fabsf(h.su.y-target.y)*k.k[61];
        if(shift>.5f && span<16.f/255.f) {
            const float du=1.f/k.k[60];
            const float left=decision(k,H.s->c.sample({h.su.x-du,h.su.y})).y;
            const float right=decision(k,H.s->c.sample({h.su.x+du,h.su.y})).y;
            const float x=h.su.x*k.k[60]-.5f,v=x-floorf(x);
            float d=2.5f*v*(1.f-v)*(prior.y-.5f*(left+right));
            d=std::clamp(d,-6.f/255.f,6.f/255.f)*(1.f-lift)*sat(shift-.5f);
            prior={sat(prior.x+d),sat(prior.y+d),sat(prior.z+d)};
        }
    }
    if(!(hold>.499999f && f.weakTile && h.weakTile && f.tz>16.f && h.tz<1.035f*f.tz &&
         f.err<=.2f && age>0.f && age<=50.f))return weight;
    u32 mf,mh;
    const float a=ridgeTile(F,F.dx(f.su.x),F.dy(f.su.y),mf);
    const float b=ridgeTile(H,H.dx(h.su.x),H.dy(h.su.y),mh);
    if((mf&63u)!=1u || !(mh&3u) || (mh&60u) || fabsf(a*f.sz-F.nearM)>=.04f*F.nearM ||
       fabsf(b*f.tz-H.nearM)>=.04f*H.nearM)return weight;
    const float t=sat(((h.tz-f.tz)/f.tz-.023f)/.012f);
    const float tie=1.f-t*t*(3.f-2.f*t);
    const float lift=sat((span-8.f/255.f)*(255.f/12.f));
    const float settled=sat(1.f-(.5f-hold)*1.e6f);
    return std::max(weight,settled*tie*lift*std::min(.75f,(12.f/255.f)/std::max(span,12.f/255.f)));
}


static bool heldSteelRim(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                         const Cand& f,const Cand& h,f2 t,bool nearFace,f3& color,float& weight) {
    if(!cfg.handsStill || !cfg.material || !cfg.worldColorFootprint || !H.g || H.g->mask!=3 ||
       !(cfg.enabled(afw_live::ThinWorld) && cfg.enabled(afw_live::TransparentFresh) &&
         cfg.enabled(afw_live::WorldColorFootprint)) || !(k.prm2(3)>0) ||
       f.fg || !h.ok || h.fg || f.tz>=1.15f)return false;
    const bool face=nearFace && f.err<=.9f && h.err<=.4f && f.tz>.18f && h.tz<1.04f*f.tz;
    const bool rim=f.err<=.20f && h.err<=.20f &&
                   f.tz>.4f && h.tz>1.8f;
    if(!face && !rim)return false;
    const auto* j=cfg.material->j;
    if(!(j[3].f[3]>0) || j[1].h[3]!=0 || !(j[0].h[3]>0 && j[0].h[3]<=50))return false;
    const float drift=sqrtf(squared(xyz(j[3].f)-xyz(j[3].h)))+1.55f*sqrtf(squared(xyz(j[3].q)));
    const float shift=squared(pos(k,CB_)-pos(k,CD_));
    const float travel=std::max(fabsf(h.su.x-t.x)*k.k[60],fabsf(h.su.y-t.y)*k.k[61]);
    if(face ? shift>6.25e-6f || drift>.004f || travel>8.f :
              shift>1.e-10f || drift>=.001f*f.tz || travel>.02f)return false;
    const f3 p=pos(k,CA_)+rotR(k,CA_,ray(k,CA_,f.su))*f.sz;
    const f3 axis=xyz(cfg.material->tip)-xyz(j[3].f),off=p-xyz(j[3].f);
    const float s=dot3(off,axis)/std::max(1.e-8f,squared(axis));
    const float radius=face?.032f:.042f;
    if(s<=.08f || s>=1.02f || squared(off-axis*sat(s))>=radius*radius)return false;
    // Only the original 6 by 6 guide tiles retain measured coverage.
    if(!f.initialTile || !h.initialTile)return false;
    uint32_t mf,mh;
    float farF,farH;
    const float nearF=ridgeTile(F,F.dx(f.su.x),F.dy(f.su.y),mf,&farF);
    const float nearH=ridgeTile(H,H.dx(h.su.x),H.dy(h.su.y),mh,&farH);
    if(((mf|mh)&48u) || (face && std::min(farF,farH)<=1.e-7f) || nearF>F.nearM/f.sz*1.15f)return false;
    if(face) {
        if(mh&12u)return false;
        auto keep=[](float v) { float x=sat(v);return 1.f-x*x*(3.f-2.f*x); };
        const float depthGap=(h.tz-f.tz)/f.tz;
        const bool smooth=!(mf&14u) && fabsf(F.nearM-nearF*f.sz)<=.020f*F.nearM &&
            fabsf(H.nearM-nearH*h.sz)<=.020f*H.nearM;
        const float base=smooth?keep((depthGap-.018f)/.007f)*keep((drift-.002f)/.002f):0.f;
        float extra=0;
        if(f.tz>.40f && f.err<=.2f && h.err<=.2f && h.tz>f.tz &&
           shift<=1.e-10f && drift<.001f*f.tz && travel<=.02f &&
           nearH<=H.nearM/h.sz*1.15f &&
           fabsf(H.nearM-nearH*f.tz)<=nearH*(.05f*f.tz+.005f)) {
            const f3 own=H.s->c.sample(h.su);
            const f3 now=decision(k,color),prior=decision(k,own);
            const float gap=dot3(now-prior,{54.f/256.f,183.f/256.f,19.f/256.f});
            extra=keep((depthGap-.03f)/.01f)*(1.f-keep((gap*255.f-16.f)/32.f));
            color=decisionLerp(k,color,own,extra,now,prior);
        }
        weight=base+(1.f-base)*extra;
        if(weight<=0.f)return false;
        if(base>0.f)color=lerp3(color,H.s->c.sample(h.su),base);
        return true;
    }
    if(fabsf(H.nearM-nearH*f.tz)>nearH*(.05f*f.tz+.005f))return false;
    const f3 own=H.s->c.sample(h.su);
    const f3 now=decision(k,color),prior=decision(k,own);
    const float excess=dot3(now-prior,{54.f/256.f,183.f/256.f,19.f/256.f});
    const float s2=sat((excess*255.f-32.f)/64.f);
    if(s2<=0.f && excess>=-16.f/255.f)return false;
    const float relative=excess/(dot3(now,{54.f/256.f,183.f/256.f,19.f/256.f})+8.f/255.f);
    const float edge=sat((relative-.55f)/.2625f);
    weight=(.6875f+.265625f*edge*edge*(3.f-2.f*edge))*s2*s2*(3.f-2.f*s2);
    if((excess>32.f/255.f && excess*(1.f-weight)>8.f/255.f) || excess< -16.f/255.f) {
        const float direction=excess<0.f?-1.f:1.f;
        const f3 y=f3{54.f/256.f,183.f/256.f,19.f/256.f}*direction;
        auto probe=[&](float x,float v) {
            const f2 u{h.su.x+x/k.sz(0),h.su.y+v/k.sz(1)};
            return dot3(decision(k,H.s->c.sample(u)),y);
        };
        auto ease=[](float lo,float hi,float v) {
            const float t=sat((v-lo)/(hi-lo));return t*t*(3.f-2.f*t);
        };
        const float center=dot3(prior,y);
        const float peak=std::max({center,probe(-1,0),probe(1,0),probe(0,-1),probe(0,1)});
        float extra=.9375f*ease(16.f,28.f,(dot3(now,y)-peak)*255.f);
        extra*=excess<0.f?(1.f-ease(24.f,56.f,(peak-center)*255.f)):
            ease(32.f,48.f,excess*255.f)*ease(8.f,24.f,excess*(1.f-weight)*255.f)*
            (1.f-ease(.35f,.50f,center));
        weight+=(1.f-weight)*extra;
    }
    if(weight<=0.f)return false;
    color=decisionLerp(k,color,own,weight,now,prior);
    return true;
}
// The shaded side of a sheathed hilt can differ between eyes even
// when both depth solutions are correct. Preserve the current surface.
// Require the stationary and socket-tracked rays to agree on color.
static bool seatedColor(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
        const Cand& f,const Cand& h,float z,f2& at,f3& color) {
    if(!h.ok || h.fg || f.fg || f.err>.20f || h.err>.20f || !(z>.13f && z<.30f && z==f.tz) ||
       !cfg.material || !g_trComp || k.prm2(3)<=0 || !cfg.enabled(afw_live::TransparentFresh))return false;
    const auto& pair=*cfg.material;const auto& j=pair.j[3];
    if(!(j.f[3]==0 && j.h[3]==1 && pair.j[1].h[3]==0 && pair.tip[3]==1 &&
         pair.j[0].h[3]>0 && pair.j[0].h[3]<=24 &&
         squared(xyz(j.f)-xyz(j.h))<.0025f*.0025f && squared(xyz(j.q))<.0001f &&
         fabsf(f.tz-h.tz)<.0025f))return false;
    const f3 axis=xyz(pair.tip)-xyz(j.f);
    const f3 off=pos(k,CA_)+rotR(k,CA_,ray(k,CA_,f.su))*f.sz-xyz(j.f);
    const float l=squared(axis),s=dot3(off,axis)/std::max(l,1.e-8f);
    if(!(l>.11f*.11f && l<.60f*.60f && s>=0 && s<=1.03f && squared(off-axis*s)<.090f*.090f*l))return false;
    const u32 a=sourceBits(F,f.su);
    if((a&63u)!=17u || (sourceBits(H,h.su)&63u)!=17u)return false;
    float sz;
    if(!mapToCam(k,xyz(j.h)+qrotS(j.q,off),CB_,at,sz) || !(sz>H.nearM) || !inside(at))return false;
    const float dx=(at.x-h.su.x)*k.sz(0),dy=(at.y-h.su.y)*k.sz(1);
    const float travel=dx*dx+dy*dy;
    if(travel>=24.f*24.f)return false;
    const u32 b=sourceBits(H,at);
    if((b&63u)!=17u || !(fabsf(asF(b)*sz-H.nearM)<.001f*asF(b)))return false;
    const f3 old=H.s->c.sample(at),prior=decision(k,old),now=decision(k,color);
    const f3 nominal=decision(k,H.s->c.sample(h.su)),gap=prior-now,err=nominal-prior;
    const float span=std::max({fabsf(gap.x),fabsf(gap.y),fabsf(gap.z)});
    const float risk=std::max({fabsf(err.x),fabsf(err.y),fabsf(err.z)});
    const f3 lum={54.f/256.f,183.f/256.f,19.f/256.f};
    const float y=fabsf(dot3(gap,lum)),common=std::min(y,fabsf(dot3(nominal-now,lum)));
    // As the tracked point crosses more texels require a stronger
    // shared contrast. Bound the channel shift with one common weight.
    const float threshold=8.f+4.f*sat((travel-36.f)/108.f);
    if(!(risk<8.f/255.f && common>threshold/255.f && span<48.f/255.f && span<1.5f*y))return false;
    if(!seatTile(F,f.su,asF(a),true) || !seatTile(H,at,asF(b),true,.005f))return false;
    const float support=sat((8.f-255.f*risk)*.25f)*sat((255.f*common-threshold)*.25f)*
                        sat((48.f-255.f*span)/16.f)*sat(3.f-2.f*span/y);
    color=decisionLerp(k,color,old,support*std::min(.5f,(6.f/255.f)/span),now,prior);
    return true;
}
// A moving flag can cover the wrap even while the hand is steady.
// Require the same measured surface in both eyes, separate from the
// selected glove. When both selected depths agree only color can change.
static bool gripContact(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                        f2 t,const Cand& f,const Cand& h,bool glove=true,f3 original={},float* weight=nullptr) {
    if(!cfg.handsStill || !cfg.material || !h.ok || h.err>.20f ||
       (h.fg && (!glove || h.tz<.235f || h.tz>.30f || h.err>.02f || f.err>1.f ||
                 f.tz-h.tz>.03f || f.tz-h.tz<.012f || k.P(CD_)[10]<.42f)) ||
       !(h.tz>.11f && h.tz<.32f && k.prm2(3)>0 && k.prm3(2)>.5f) || !cfg.heldMoveBit ||
       !F.hero || !H.hero || !cfg.enabled(afw_live::TransparentFresh) ||
       !cfg.enabled(afw_live::ThinWorld) || !cfg.enabled(afw_live::WorldColorFootprint) ||
       (glove?!(f.fg && f.tz>h.tz+.006f && f.tz<h.tz+.05f):(f.fg || fabsf(f.tz-h.tz)>.0015f)))return false;
    const auto& pair=*cfg.material;const auto* j=pair.j;
    const float dx=(h.su.x-t.x)*k.sz(0),dy=(h.su.y-t.y)*k.sz(1);
    if(!(j[3].f[3]>0 && j[1].h[3]==0 && j[1].f[3]>0 && pair.tip[3]>=1 && pair.tip[3]<=3 &&
         j[0].h[3]>0 && j[0].h[3]<=50 && dx*dx+dy*dy<.25f &&
         squared(xyz(j[3].f)-xyz(j[3].h))<.00075f*.00075f && squared(xyz(j[3].q))<1.e-6f &&
         squared(xyz(j[1].f)-xyz(j[1].h))<.0005f*.0005f &&
         squared(pos(k,CB_)-pos(k,CD_))<.0005f*.0005f))return false;
    const f3 p=pos(k,CB_)+rotR(k,CB_,ray(k,CB_,h.su))*h.sz;
    const f3 axis=xyz(pair.tip)-xyz(j[3].f),off=p-xyz(j[3].f);
    const float s=dot3(off,axis)/std::max(squared(axis),1.e-8f);
    // A static elbow rim can hide the second surface from one eye.
    // Use the two exact camera correspondences already checked here.
    if(h.fg) {
        if(!(j[3].f[3]==1 && j[3].h[3]==0 && pair.tip[3]==1 && j[0].h[3]<=17 &&
             squared(pos(k,CB_)-pos(k,CD_))<1.e-10f && dx*dx+dy*dy<.0004f &&
             squared(off)>.20f*.20f && dot3(off,axis)<0.f && (sourceBits(F,f.su)&63u)==32u))return false;
        const int e=squared(p-xyz(j[4].f))<squared(p-xyz(j[5].f))?4:5;
        if(!(j[e].f[3]>0 && squared(p-xyz(j[e].f))<.09f*.09f &&
             squared(xyz(j[e].h)-xyz(j[e].f))<1.e-8f && squared(xyz(j[e].q))<9.e-8f))return false;
    } else if(squared(axis)<.09f || s<-.38f || s>=-.055f || squared(off-axis*s)>.048f*.048f ||
       squared(p-xyz(j[1].f))>.12f*.12f || (sourceBits(F,f.su)&62u)!=(glove?32u:16u))return false;
    f2 uv;float z;
    if(!mapToCam(k,p,CA_,uv,z) || !inside(uv))return false;
    const auto m=sourceBits(F,uv),n=sourceBits(H,h.su);
    if(h.fg) {
        if((m&63u)!=33u || (n&63u)!=33u || fabsf(uv.x-h.su.x)*H.dw<3.f || !(asF(m)>1.e-7f && fabsf(asF(n)*h.sz-H.nearM)<.0003f*asF(n)))return false;
        float diff=F.nearM/asF(m)-z;
        const int x=H.dx(h.su.x),y=H.dy(h.su.y),side=uv.x<h.su.x?1:-1;
        if(f.err>.20f) {
            if(!(f.err>.35f && diff>.012f && diff<.028f))return false;
            const int j=F.dx(uv.x)+2*side;
            if(j<0 || j>=F.dw || F.dy(uv.y)<0 || F.dy(uv.y)>=F.dh)return false;
            const float adj=F.s->d.load(j,F.dy(uv.y));
            if((asU(adj)&63u)!=33u || !(fabsf(adj*z-F.nearM)<.00035f*adj))return false;
            diff=F.nearM/adj-z;
        }
        const float phase=(h.su.x-H.ux(x))*H.dw*side;
        if(x<0 || x>=H.dw || x+side<0 || x+side>=H.dw || y<1 || y>=H.dh-1 ||
           diff> .00025f || diff<-.0045f || (diff<-.00035f && phase<-.25f))return false;
        const float inside=H.s->d.load(x+side,y);
        if((asU(inside)&63u)!=33u || !(inside>asF(n) && fabsf(inside*(h.sz+diff)-H.nearM)<.001f*inside))return false;
        for(int dy=-1;dy<=1;dy+=2) {
            const float nb=H.s->d.load(x,y+dy);
            if((asU(nb)&63u)==33u && fabsf(nb*h.sz-H.nearM)<.0004f*nb)return true;
        }
        return false;
    }
    if((m&62u)!=16u || (n&46u)!=0u ||
       !(fabsf(asF(m)*z-F.nearM)<.0015f*asF(m) && fabsf(asF(n)*h.sz-H.nearM)<.0015f*asF(n)))return false;
    if(!glove) {
        // Preserve the existing two-mark wrap and its old color.
        if(n&16u)return false;
        // Only replace a strong color error. Both the stationary ray and
        // the hand-tracked ray must agree independently on the old color.
        const f3 prior=decision(k,H.s->c.sample(h.su));
        const f3 y={54.f/256.f,183.f/256.f,19.f/256.f};
        const f3 now=decision(k,original);
        const float gap=dot3(prior-now,y);
        if(!(fabsf(gap)>8.f/255.f))return false;
        const f3 old=xyz(j[3].h)+qrotS(j[3].q,off);
        f2 at;float sz;
        if(!mapToCam(k,old,CB_,at,sz) || !inside(at))return false;
        const auto d=sourceBits(H,at);
        if((d&46u)!=0u || !(fabsf(asF(d)*sz-H.nearM)<.0015f*asF(d)))return false;
        const f3 other=decision(k,H.s->c.sample(at));
        const float common=std::min(fabsf(gap),(gap<0?-1.f:1.f)*dot3(other-now,y));
        if(!(common>8.f/255.f))return false;
        const f3 diff=prior-other;
        const float risk=std::max({fabsf(diff.x),fabsf(diff.y),fabsf(diff.z)})/(common+8.f/255.f);
        if(!(risk<.55f))return false;
        auto ease=[](float t){t=sat(t);return t*t*(3.f-2.f*t);};
        if(weight)*weight=(common/fabsf(gap))*ease((255.f*common-8.f)/12.f)*
                         (1.f-ease((risk-.15f)/.40f));
    }
    return seatTile(F,uv,asF(m)) && seatTile(H,h.su,asF(n));
}

// Mirror r3wrapColor. Use the held eye's own color only when both
// moving labels agree with the same quiet, measured grip.
static bool wrapColor(const K& k,const SrcCam& F,const SrcCam& H,const SCfg& cfg,
                      const Cand& f,const Cand& h,float z) {
    if(!cfg.handsStill || !cfg.material || !h.ok || h.fg || f.fg || f.err>.20f || h.err>.20f ||
       f.sz>=.42f || h.sz>=.42f || !F.hero || !H.hero || !cfg.heldMoveBit ||
       !(k.prm2(3)>0 && k.prm3(2)>.5f))return false;
    const auto* j=cfg.material->j;
    if(!j[3].f[3] || j[1].h[3]!=0 || !(j[0].h[3]>0 && j[0].h[3]<=50))return false;
    float tolerance=.004f*std::min(f.tz,h.tz)+.0006f;
    if(std::max(fabsf(f.tz-h.tz),fabsf(f.tz-z))>tolerance ||
       squared(xyz(j[3].f)-xyz(j[3].h))>1e-6f || squared(xyz(j[3].q))>1e-6f)return false;
    const f3 p=pos(k,CA_)+rotR(k,CA_,ray(k,CA_,f.su))*f.sz;
    const f3 axis=xyz(cfg.material->tip)-xyz(j[3].f),off=p-xyz(j[3].f);
    const float s=dot3(off,axis)/std::max(1e-8f,squared(axis));
    const float width=.035f-.190f*s;
    if(s<-.38f || s>=-.055f || squared(off-axis*s)>squared(axis)*width*width)return false;
    const int x=H.dx(h.su.x),y=H.dy(h.su.y);
    const float hd=asF(sourceBits(H,h.su));
    if((sourceBits(F,f.su)&62u)!=16u || (asU(hd)&62u)!=16u ||
       x<1 || y<1 || x>=H.dw-1 || y>=H.dh-1)return false;
    int support=0;
    for(int i=0;i<4;++i) {
        const int side=(i&1)?1:-1;
        const float n=H.s->d.load(x+(i<2?side:0),y+(i<2?0:side));
        support+=(asU(n)&62u)==16u && fabsf(n-hd)<.015f*hd;
    }
    return support>=3;
}
// The wrist can stay put while a moving shoulder draws the sleeve after it.
// Recover only the held eye's color, with verified depth inside both sleeves.
static bool quietSleeve(const K& k,const SrcCam& F,const SrcCam& H,const afw_surface::Pair& pair,
                        f2 t,const Cand& f,const Cand& h,f2& uv,float& weight) {
    const auto* j=pair.j;
    const float dt=j[0].h[3];
    if(!H.g || H.g->mask!=3u || j[1].h[3]!=0 || !h.ok || !h.fg ||
       f.err>.1f || h.err>.1f || !(h.tz>.15f && h.tz<.30f && dt>0 && dt<=34) ||
       !(fabsf(f.tz-h.tz)<.006f*h.tz+.0006f) || k.prm2(3)<=0 || !F.hero || !H.hero ||
       !j[0].f[3] || !j[1].f[3] || !j[4].f[3] || !j[5].f[3])return false;
    auto distance=[&](f2 u) {
        const float a=(h.su.x-u.x)*k.sz(0),b=(h.su.y-u.y)*k.sz(1);
        return a*a+b*b;
    };
    const float travel=distance(t);
    if(!(travel>1 && travel<324))return false;
    const f3 p=pos(k,CD_)+rotR(k,CD_,ray(k,CD_,t))*h.tz;
    auto arm=[&](int i) {
        const f3 a=xyz(j[i].f),r=xyz(j[i+4].f)-a,b=p-a;
        const float s=dot3(b,r)/std::max(squared(r),1e-8f);
        return f2{sqrtf(squared(b-r*sat(s))),s};
    };
    const f2 l=arm(0),r=arm(1),chosen=l.x<r.x?l:r;
    const float s=chosen.y;
    if(!(chosen.x<.12f && std::max(l.x,r.x)>.18f && s>.45f && s<.95f))return false;
    const int w=l.x<r.x?0:1,e=w+4;
    const float hand=squared(xyz(j[w].f)-xyz(j[w].h)),turn=squared(xyz(j[w].q));
    // The quiet wrist must move substantially less than the eye.
    // Comparable wrist motion can precede a change in arm direction.
    const float camera=squared(pos(k,CB_)-pos(k,CD_));
    if(!(hand<.36f*camera) || hand>5.625e-7f || turn>4.e-6f ||
       squared(xyz(j[e].f)-xyz(j[e].h))>2.25e-6f || squared(xyz(j[e].q))>2.5e-5f)return false;
    const f3 wrist=xyz(j[w].h)+qrotS(j[w].q,p-xyz(j[w].f));
    const f3 old=xyz(j[e].h)+qrotS(j[e].q,p-xyz(j[e].f));
    float z;
    if(!mapToCam(k,wrist+(old-wrist)*s,CB_,uv,z) || z<.025f)return false;
    const float movement=distance(uv);
    if(!(movement>.0225f && movement<9.f) || (sourceBits(H,h.su)&62u)!=32u)return false;
    auto inside=[](const SrcCam& a,f2 u,float depth) {
        const int x=a.dx(u.x),y=a.dy(u.y);
        if(x<1 || y<1 || x>=a.dw-1 || y>=a.dh-1)return false;
        auto check=[&](int i,int j,float limit) {
            const float d=a.s->d.load(x+i,y+j);
            return (asU(d)&62u)==32u && fabsf(d*depth-a.nearM)<d*limit;
        };
        const float limit=.016f*depth+.0016f;
        return check(0,0,.5f*limit) && check(-1,0,limit) && check(1,0,limit) &&
               check(0,-1,limit) && check(0,1,limit);
    };
    if(!inside(F,f.su,f.sz) || !inside(H,uv,z))return false;
    auto smooth=[](float lo,float hi,float v) {
        const float a=sat((v-lo)/(hi-lo));return a*a*(3.f-2.f*a);
    };
    // When the joints move together, prefer the existing grip ray.
    const float flex=squared(old-wrist);
    const float support=smooth(.16f*hand+4.e-10f,.36f*hand+3.6e-9f,flex);
    weight=support*(1.f-smooth(.25f*camera,.36f*camera,hand))*
           (1.f-smooth(2.5e-7f,5.625e-7f,hand))*(1.f-smooth(1.e-6f,4.e-6f,turn))*
           smooth(.0225f,.36f,movement)*(1.f-smooth(4.f,9.f,movement))*
           smooth(.45f,.58f,s)*(1.f-smooth(.82f,.95f,s))*(1.f-smooth(.09f,.12f,chosen.x))*
           smooth(1.f,4.f,travel)*(1.f-smooth(225.f,324.f,travel))*
           smooth(.15f,.17f,h.tz)*(1.f-smooth(.25f,.30f,h.tz));
    return weight>0;
}
// Mirror r3armorRay. A stationary grip can coexist with a moving chest.
// Recover either that tracked surface or a coherent deeper collar fold.
static bool armorRay(const K& k,const SrcCam& F,const SrcCam& H,const afw_surface::Pair& pair,
                     f2 t,const Cand& f,const Cand& h,bool quiet,f2& uv,float& weight) {
    uv={};weight=1;
    const auto* j=pair.j;
    const float dt=j[0].h[3];
    if(!f.fg || f.err>.85f || f.tz<.06f || f.tz>(quiet?.45f:.225f) || k.prm2(3)<=0 ||
       !F.hero || !H.hero || dt<=0 || dt>(quiet?50:34) ||
       !j[0].f[3] || !j[1].f[3] || !j[2].f[3] || !j[4].f[3] || !j[5].f[3])return false;
    const u32 tag=sourceBits(F,f.su)&63u;
    if((tag&47u)!=32u)return false;
    const f3 shift=xyz(j[2].h)-xyz(j[2].f),turn=xyz(j[2].q);
    if(squared(shift)>2.56e-8f*dt*dt || squared(turn)>4.e-8f*dt*dt)return false;
    const f3 dir=rotR(k,CD_,ray(k,CD_,t)),p=pos(k,CD_)+dir*f.tz,local=p-xyz(j[2].f);
    auto arm=[&](int i) {
        const f3 a=xyz(j[i].f),r=xyz(j[i+4].f)-a,b=p-a;
        return sqrtf(squared(b-r*sat(dot3(b,r)/std::max(squared(r),1e-8f))));
    };
    if(local.y<=0 || squared(local)>.36f*.36f || std::min(arm(0),arm(1))<.22f)return false;
    const InverseRay r(k,CB_,t);
    if(r.dir.z>=-1e-5f)return false;
    float z=-r.origin.z-r.dir.z*f.tz;
    if(z<.025f)return false;
    const f2 initial=r.uv(z);
    const f3 old=xyz(j[2].h)+qrotS(j[2].q,local);
    f2 tracked;float depth;
    if(!mapToCam(k,old,CB_,tracked,depth) || depth<.025f)return false;
    const float dx=tracked.x-initial.x,dy=tracked.y-initial.y;
    if(quiet) {
        const f2 direct=r.uv(h.sz);
        if(tag!=48u || j[1].h[3]!=0 || !h.ok || !h.fg ||
           squared(shift)<9.e-10f*dt*dt || dx*dx+dy*dy>.01f*.01f ||
           fabsf(h.su.x-direct.x)*k.sz(0)>.25f || fabsf(h.su.y-direct.y)*k.sz(1)>.25f)return false;
        uv=tracked;z=depth;
    } else {
        if(squared(pos(k,CD_)-pos(k,CB_))>.003f*.003f || dx*dx+dy*dy>.003f*.003f)return false;
        const u32 b=sourceBits(H,initial);
        if(!(asF(b)>1e-7f) || (b&47u)!=32u)return false;
        const float back=H.nearM/asF(b);
        if(back-z>=.070f || (f.tz>=.20f && (b&63u)!=tag))return false;
        // A shallow fold must clear two center-depth tolerances before
        // this eye can recover it. All normal ring and projection tests follow.
        if(back-z<=.005f) {
            if(tag!=32u || (H.g && H.g->mask) || j[1].h[3]!=1 || f.tz>=.20f || dt>17 ||
               squared(pos(k,CD_)-pos(k,CB_))>.001f*.001f || dx*dx+dy*dy>.001f*.001f)return false;
            const float p0=sat((back-z)/(.005f*z+.0005f)-2.f);
            const float edge=sat((squared(local)-.28f*.28f)/(.30f*.30f-.28f*.28f));
            weight=p0*p0*(3.f-2.f*p0)*(1.f-edge*edge*(3.f-2.f*edge));
            if(weight<=0)return false;
        }
        uv=r.uv(back);
        const float ox=(uv.x-initial.x)*k.sz(0),oy=(uv.y-initial.y)*k.sz(1);
        if(ox*ox+oy*oy>4)return false;
        const float dist=r.distance(back);
        f2 a;float az;
        if(dist>.30f || !mapToCam(k,pos(k,CD_)+dir*dist,CA_,a,az) ||
           a.x<=0 || a.x>=1 || a.y<=0 || a.y>=1)return false;
        const u32 d=sourceBits(F,a);
        if(!(asF(d)>1e-7f) || (d&47u)!=32u || asF(d)*(az*1.01f+.001f)<F.nearM)return false;
        z=back;
    }
    const int x=H.dx(uv.x),y=H.dy(uv.y);
    if(x<1 || y<1 || x>=H.dw-1 || y>=H.dh-1)return false;
    const float b=H.s->d.load(x,y);
    if(!(b>1e-7f) || (asU(b)&47u)!=32u || fabsf(z*b-H.nearM)>b*(.008f*z+.001f))return false;
    const float limit=z*.016f+.0016f;
    float edge=0;
    for(float d : {H.s->d.load(x-1,y),H.s->d.load(x+1,y),H.s->d.load(x,y-1),H.s->d.load(x,y+1)}) {
        const float error=fabsf(d*z-H.nearM);
        if((asU(d)&47u)!=32u || !(error<=d*limit))return false;
        edge=std::max(edge,error/d);
    }
    // Ease the UV correction at an uncertain fold and validate the adjusted tap.
    if(quiet && z<.20f) {
        auto smooth=[](float lo,float hi,float v) {
            const float t=sat((v-lo)/(hi-lo));
            return t*t*(3.f-2.f*t);
        };
        const float gap=fabsf(f.tz-h.tz)/(.01f*f.tz+.001f);
        const float ease=(1.f-smooth(.125f,.20f,z))*smooth(.5f,1.f,std::max(gap,edge/limit));
        if(ease>0) {
            const f2 adjusted={uv.x+(h.su.x-uv.x)*ease,uv.y+(h.su.y-uv.y)*ease};
            const float depth=asF(sourceBits(H,adjusted));
            if(!(depth>1e-7f) || (asU(depth)&47u)!=32u ||
               fabsf(depth*(z+(h.sz-z)*ease)-H.nearM)>depth*limit)return false;
            uv=adjusted;
        }
    }
    return true;
}

// Mirror r3stillActor. The destination view agrees with the held view.
static bool stillActor(const SrcCam& s,f2 uv,float z) {
    const int x=s.dx(uv.x),y=s.dy(uv.y);
    if(x<1 || x>=s.dw-1 || y<1 || y>=s.dh-1)return false;
    auto check=[&](int i,int j,float limit) {
        const float d=s.s->d.load(i,j);
        return (asU(d)&63u)==32u && fabsf(d*z-s.nearM)<s.nearM*limit;
    };
    return check(x,y,.003f) && check(x+1,y,.006f) && check(x-1,y,.006f) &&
           check(x,y+1,.006f) && check(x,y-1,.006f);
}
// Mirror r3leavingSheet. The old actor must have left all four
// live visibility samples while a nearby part of it is still visible.
static bool leavingSheet(const K& k,const SrcCam& F,const SrcCam& H,f2 f,f2 h,float hz,
                         f2 uv,float z,float rowsA,float rowsB) {
    const int fx=F.dx(uv.x),fy=F.dy(uv.y),hx=H.dx(h.x),hy=H.dy(h.y);
    const int reach=std::max(3,int(.0028f*std::min(F.dw,H.dw)));
    if(std::min(fx,F.dw-1-fx)<reach || std::min(fy,F.dh-1-fy)<reach+rowsA ||
       std::min(hx,H.dw-1-hx)<reach || std::min(hy,H.dh-1-hy)<reach+rowsB)return false;
    const int x=int(floorf((uv.x+F.jitter.x)*F.dw-.5f));
    const int y=int(floorf((uv.y+F.jitter.y)*F.dh-.5f));
    for(int j=0;j<4;j++) {
        const u32 d=F.s->d.bits(x+(j&1),y+(j>>1));
        if((d&56u)!=8u || asF(d)*z>=.75f*F.nearM)return false;
    }
    auto luma=[&](const SrcCam& v,f2 t) {
        const f3 col=decision(k,v.s->c.sample(t));
        return .2126f*col.x+.7152f*col.y+.0722f*col.z;
    };
    const float old=luma(H,h),now=luma(F,f),direct=luma(F,uv);
    if(now<old+.20f || direct<old+std::max(.13f,.50f*(now-old)))return false;
    for(int j=0;j<4;j++) {
        const int sign=(j&1)?reach:-reach,dx=(j&2)?0:sign,dy=(j&2)?sign:0;
        const u32 a=H.s->d.bits(hx+dx,hy+dy),b=H.s->d.bits(hx-dx,hy-dy),c=F.s->d.bits(fx+dx,fy+dy);
        if(((a|c)&56u)==0u && (b&56u)==8u && fabsf(asF(a)*hz-H.nearM)<.10f*H.nearM &&
           asF(b)*hz<.75f*H.nearM && fabsf(asF(c)*z-F.nearM)<.10f*F.nearM &&
           luma(H,{H.ux(hx+dx),H.uy(hy+dy)})<old+.16f &&
           luma(F,{F.ux(fx+dx),F.uy(fy+dy)})<old+.16f)return true;
    }
    return false;
}
static inline float sparkMargin(float red) { return std::clamp(.125f*(1.f-red),.006f,.025f); }
// Match r3sparkSignal at a measured light in PQ. Its texture has
// already been encoded, so classify after decoding the four inputs.
static inline f3 sparkSignal(const K& k,const Col& c,f2 at) {
    if(!decisionPQ(k))return c.sample(at);
    float x=sat(at.x)*c.w-.5f,y=sat(at.y)*c.h-.5f;
    int a=int(floorf(x)),b=int(floorf(y));x-=a;y-=b;
    f3 l=decision(k,c.load(a,b)),r=decision(k,c.load(a+1,b));
    f3 d=decision(k,c.load(a,b+1)),e=decision(k,c.load(a+1,b+1));
    return (l*(1.f-x)+r*x)*(1.f-y)+(d*(1.f-x)+e*x)*y;
}
// Use the actual composite if another effect already changed this pixel.
static inline f3 heldSignal(const K& k,const Col& c,f2 at,f3 color) {
    if(!decisionPQ(k))return color;
    const f3 held=c.sample(at);
    if(color.x==held.x && color.y==held.y && color.z==held.z)return sparkSignal(k,c,at);
    return decision(k,color);
}
// Mirror r3compactSpark. Zero means the opposite ray hit open sky.
static inline bool compactSpark(const K& k,const SrcCam& v,f2 at,float rows,float depth,float threshold=.60f) {
    const int x=v.dx(at.x),y=v.dy(at.y),r=std::max(5,int(v.dw*.010f));
    if(std::min(x,v.dw-1-x)<r || std::min(y,v.dh-1-y)<r+rows)return false;
    const f3 core=sparkSignal(k,v.s->c,at);
    const auto& d=v.s->d;
    if(depth>0.f) {
        // Leave a near flame over a finite backdrop on the native eye.
        if(depth<1.8f)return false;
        const float limit=v.nearM/depth;
        int far=0;
        for(float s:{d.load(x-r,y),d.load(x+r,y),d.load(x,y-r),d.load(x,y+r)}) {
            if(!(s<1.06f*limit))return false;
            far+=s<.85f*limit;
        }
        return core.x>threshold && core.y>.49f && core.x+.03f>core.z && far>=3;
    }
    const int empty=(d.load(x-r,y)<1.e-7f)+(d.load(x+r,y)<1.e-7f)+
                    (d.load(x,y-r)<1.e-7f)+(d.load(x,y+r)<1.e-7f);
    return core.x>.48f && core.y>.34f && empty>=3;
}
static void warpS(const float *kk, const Src &A, const Src &B, bool heroA, bool heroB, const SCfg &cfg, Out &o, SStats &st, const Mv *mvB = nullptr, float fB = 0.0f, const GripT *grips = nullptr, PixelProbe *probe = nullptr) {
    K k{kk}; const int W = (int)k.sz(0), H = (int)k.sz(1); o.w = W; o.h = H; const size_t n = (size_t)W * H; o.c.assign(n * 3, 0.0f); o.d.assign(n, 0.0f); o.src.assign(n, 7); o.aedge.assign(n, 0);
    SrcCam F{&A, CA_, (int)k.sz2(0), (int)k.sz2(1), k.aPw(), heroA, cfg.bandM}, Hd{&B, CB_, (int)k.sz2(2), (int)k.sz2(3), k.bPw(), heroB, cfg.bandM, mvB, fB, grips && grips->mask ? grips : nullptr};
    const bool own=cfg.ownership && !mvB && F.hero && Hd.hero && Hd.g && Hd.g->mask==3u &&
                   cfg.heldMoveBit && k.prm3(2)>.5f && cfg.enabled(afw_live::MovingWorld);
    const bool light=!mvB && F.hero && Hd.hero && cfg.heldMoveBit && k.prm3(2)>.5f &&
                     (cfg.ownership&8u) && cfg.material && afw_surface::ready(*cfg.material) &&
                     afw_surface::source(*cfg.material,Hd.g?Hd.g->mask:0) && cfg.enabled(afw_live::MovingWorld);
    afw_grip_slide::Shift motion{};
    if(light && !cfg.handsStill && cfg.ownership==12u && k.prm2(3)>0 &&
       cfg.enabled(afw_live::ThinWorld) && cfg.enabled(afw_live::TransparentFresh) &&
       cfg.enabled(afw_live::WorldColorFootprint))
        motion=afw_grip_slide::estimate(*cfg.material,kk);
    const bool actor=cfg.fixedActor && !mvB && F.hero && Hd.hero && !Hd.g && !cfg.ownership && cfg.material &&
                     !cfg.material->tip[3] && afw_surface::fixedView(kk,cfg.material->j[0].h[3]) &&
                     cfg.heldMoveBit && k.prm3(2)>.5f && k.prm2(3)>0 && cfg.enabled(afw_live::MovingWorld);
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
                // The shader keeps its gathered footprint only until
                // an alternate ridge solve changes the source texel.
                c.initialTile=true;
                float zn=INFINITY;
                for(int j=-2;j<=3;j++)for(int i=-2;i<=3;i++)zn=std::min(zn,zOf(S,cx+i,cy+j));
                if(c.sz>1.8f && std::isfinite(c.sz) && heroA && heroB && cfg.heldMoveBit && k.prm2(3)>0) {
                    uint32_t marks;float farthest;
                    const float nearest=ridgeTile(S,cx,cy,marks,&farthest);
                    c.distantTile=farthest>1.e-7f && !(marks&63u) && S.nearM/nearest>1.8f &&
                        c.sz>1.02f*(S.nearM/nearest);
                    // An atmospheric mark in this footprint can cover a sky boundary.
                    // Keep the candidate finite and honor the transparent-effect cutoff.
                    c.weakTile=!(marks&60u) && (marks&3u) && S.nearM/nearest>8.f && k.prm5(0)>.2f;
                    const bool surface=farthest>1.e-7f && nearest<=std::max(S.nearM/c.sz*1.15f,1.e-7f);
                    c.detailTile=surface && !(marks&63u);
                    // An exact distant hit may have only sky in the outer ring.
                    c.canopy=farthest<=1.e-7f && nearest<=std::max(S.nearM/c.sz*1.15f,1.e-7f) &&
                        !(marks&60u) && k.prm5(0)>.2f && S.nearM/nearest>((marks&2u)?8.f:1.8f);
                    // Keep unmarked detailTile distinct for class 2. Only class 1
                    // may use faint coverage from the original gathered ray.
                    c.moderateTile=surface && !(marks&56u) && S.nearM/nearest>8.f && k.prm5(0)>7.f/15.f;
                    c.faintDetail=surface && !(marks&60u) && k.prm5(0)>.2f &&
                        S.nearM/nearest>((marks&2u)?8.f:1.8f);
                }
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
                        c.su=c.colorUV=exact;c.sz=z;c.tz=distance;c.err=0;c.coverage=c.fineTile=c.detailTile=c.faintDetail=c.moderateTile=c.canopy=c.distantTile=c.initialTile=c.weakTile=false;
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
                c.have=c.ok=true;c.fg=false;c.su=c.colorUV=uv;c.sz=z;c.tz=tz;c.err=0;c.coverage=c.fineTile=c.detailTile=c.faintDetail=c.moderateTile=c.canopy=c.distantTile=c.initialTile=c.weakTile=false;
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
            f2 at=t;
            const bool matte=bar && std::min(t.y,1.f-t.y)*F.dh<kk[47];
            if(!matte && kk[16]==-kk[57] && kk[17]==-kk[56] && kk[16]!=kk[56]) {
                at.x+=(kk[56]-kk[16])/(kk[17]-kk[16]);
                if(!bar && (at.x<0.f || at.x>=1.f) && !badB && cH.ok) {
                    const auto own=Hd.s->c.sample(cH.colorUV);
                    o.c[i*3]=own.x;o.c[i*3+1]=own.y;o.c[i*3+2]=own.z;
                    o.d[i]=cH.tz<1e29f?sat(dPw/cH.tz):0.f;
                    o.src[i]=1;++st.cls[1];continue;
                }
                at.x=sat(at.x);
            }
            const auto c=F.s->c.sample(at);
            const float d=asF(sourceBits(F,at));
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
            return cfg.worldColorFootprint && !coverage ? worldColorFootprint(source,uv,foreground,&k,cfg.handsStill,t) : source.s->c.sample(uv);
        };
        bool exposed=false,reveal=false;
        float exposedDepth=0,revealZ=0;
        f2 revealUV{};
        bool wide=false,localFill=false;
        // the stale test (guide 7.3): the held point, static, seen from the fresh camera - the fresh eye sees past it (nearest over +-2 x, +-1 y)
        bool clipOwned=false,armColor=false;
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
                if(light && cfg.handsStill && cH.fg && !stale) {
                    if(!cF.fg)clipOwned=quietAttachment(k,F,Hd,cF,cH,*cfg.material,cfg.staleTol,zn);
                    if(!clipOwned && canKeepCoverage && k.prm2(3)>0)
                        clipOwned=torsoFold(k,F,Hd,*cfg.material,cF,cH,Pw,mz,exposedDepth,fields,t,uf,armColor);
                    if(!clipOwned && !armColor && canKeepCoverage && k.prm2(3)>0)
                        clipOwned=quietArm(F,Hd,*cfg.material,cF,cH,Pw,mz,exposedDepth,fields,uf,
                            {(cH.su.x-t.x)*W,(cH.su.y-t.y)*H},armColor);
                    if(!clipOwned && !armColor && cH.sz<.32f) {
                        const int support=stillSleeve(k,F,Hd,cfg,cF,cH,t,Pw,uf,mz,fields);
                        clipOwned=!cF.fg && support==4;
                        armColor=support>=2 && !clipOwned;
                    }
                }
                if(light && !clipOwned && !armColor && !stale && cF.ok && !cF.fg &&
                   cH.ok && cH.fg && cH.err<=.2f && cH.sz>.25f && cH.sz<.60f &&
                   // A settled glove can cover a second near surface even
                   // when A's world seed misses the glove. Require a clear
                   // depth gap and the same projected witness as a far miss.
                   (cF.tz>1.f || (cfg.handsStill && cF.tz>cH.tz+.06f && cH.sz<.32f &&
                     (fields&16u)==0u && (sourceBits(Hd,cH.su)&62u)==32u)) &&
                   exposedDepth>=mz*(1.f-cfg.staleTol)-.005f)
                    armColor=armWitness(k,F,Hd,cfg,cF,cH,t,Pw,uf,mz,fields);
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
        float skyHeld=0.f,flash=0.f;
        if (cfg.enabled(afw_live::TransparentFresh) && g_trComp && k.prm2(3)>0 && k.prm4(3)>.5f && cF.ok && cH.ok && !cF.fg && !cH.fg) {
            const bool same=(std::isinf(cF.tz) && std::isinf(cH.tz)) || std::fabs(cF.tz-cH.tz)<=cfg.staleTol*std::min(cF.tz,cH.tz)+.01f;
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
                            const float dx=decision(k,c.sample({u.x+sx,u.y})).x-decision(k,c.sample({u.x-sx,u.y})).x;
                            const float dy=decision(k,c.sample({u.x,u.y+sy})).x-decision(k,c.sample({u.x,u.y-sy})).x;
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
                    // A narrow luminous sheet can fall between all four
                    // broad probes. Confirm its displacement in both eyes.
                    // The near-plane test changes only color, never depth.
                    if(!stale && same && count<4 && pitch>3 && heroA && heroB &&
                       k.prm3(2)>.5f && cfg.heldMoveBit && !mvB && kk[47]==0 && kk[51]==0 &&
                       cF.err<=.2f && cH.err<=.2f && std::min(ca,cb)>=.25f &&
                       fabsf(cF.tz-cH.tz)<.005f*cF.tz && cF.tz<1e5f &&
                       fabsf(cH.su.x-t.x)*W<1.5f && fabsf(cH.su.y-t.y)*H<1.5f &&
                       squared(pos(k,CD_)-pos(k,CB_))<.004f*.004f) {
                        const float f=decision(k,F.s->c.sample(cF.su)).y;
                        const float h=decision(k,Hd.s->c.sample(cH.su)).y;
                        const float gap=fabsf(f-h);
                        if(std::min(f,h)>.21875f && gap>.0625f) {
                            const f2 s=InverseRay(k,CA_,t).scale;
                            // Test a luminous layer at 16 m, keeping at least
                            // one 32 m disparity step from its backing plane.
                            const float step=std::max(1.f/32.f,1.f/16.f-1.f/cF.tz);
                            const f2 u={cF.su.x+s.x*step,cF.su.y+s.y*step};
                            const f2 v={cH.su.x-s.x*step,cH.su.y-s.y*step};
                            const u32 a=sourceBits(F,u),b=sourceBits(Hd,v);
                            const u32 f0=sourceBits(F,cF.su),h0=sourceBits(Hd,cH.su);
                            const float nearInv=std::max(asF(a)/F.nearM,asF(b)/Hd.nearM);
                            const float split=nearInv-1.f/cF.tz;
                            // When the remote diagonal spacing saturates, check
                            // that the local glow extends vertically on both sides.
                            bool local=false;
                            if(count==0 && pitch==20 && nearInv*cF.tz<1.2f) {
                                int x=Hd.dx(cH.su.x),y=Hd.dy(cH.su.y);
                                u32 u0=Hd.s->d.bits(x,clampi(y-3,0,Hd.dh-1));
                                u32 v0=Hd.s->d.bits(x,clampi(y+3,0,Hd.dh-1));
                                local=std::min(u0&15u,v0&15u)>=4u && ((u0|v0)&48u)==0u;
                            }
                            const bool shape=((count>0 || local) && nearInv*cF.tz<1.2f) ||
                                             (split>1.f/64.f && split<1.f/16.f);
                            if(shape && inside(u) && inside(v) && ((a|b|f0|h0)&48u)==0u &&
                               std::min({a&15u,b&15u,f0&15u,h0&15u})>=4u) {
                                const float recent=decision(k,F.s->c.sample(u)).y;
                                const float x=fabsf(recent-h),y=fabsf(decision(k,Hd.s->c.sample(v)).y-f);
                                if(x<.5f*gap && x+y<gap) {
                                    // One diagonal on a flat backing may see a fading spark.
                                    // During motion trust less of the old peak when even
                                    // the displaced fresh tap is dimmer.
                                    float limit=.75f;
                                    if(count==1 && nearInv*cF.tz<1.2f) {
                                        const float travel=std::max(fabsf(cH.su.x-t.x)*W,fabsf(cH.su.y-t.y)*H);
                                        const float fade=std::min(h-recent,h-f-.3125f);
                                        limit-=std::clamp(3.f*fade,0.f,.25f)*sat(2.f*travel-1.f);
                                    }
                                    skyHeld=std::min(limit,fabsf(recent-f)/gap);
                                }
                            }
                        }
                    }
                    const float coreZ=std::min(cF.tz,cH.tz),backZ=std::max(cF.tz,cH.tz);
                    if(effectOwn && (stale || cF.tz<cH.tz) && coreZ>1.f && coreZ<16.f &&
                       backZ>coreZ*1.2f && k.prm3(2)>.5f && cfg.heldMoveBit &&
                       heroA && heroB && cfg.enabled(afw_live::MovingWorld)) {
                        const bool prior=cH.tz<cF.tz,backing=backZ<1e29f;
                        bool ok=true;
                        const u32 flags=sourceBits(F,cF.su)|sourceBits(Hd,cH.su);
                        if(backing) {
                            const SrcCam& v=prior?F:Hd;
                            const InverseRay other(k,prior?CA_:CB_,t);
                            const float z=-other.origin.z-other.dir.z*(prior?cH.tz:cF.tz);
                            const f2 uv=other.uv(std::max(.01f,z));
                            const int x=v.dx(uv.x),y=v.dy(uv.y);
                            ok=(flags&8u)!=0u && std::min(x,v.dw-x)>2 && std::min(y,v.dh-y)>2+(prior?kk[47]:kk[51]) &&
                               z>.9f && sparkSignal(k,v.s->c,uv).y<.49f;
                            if(ok)for(int j=0;j<4;j++) {
                                const u32 bits=v.s->d.bits(x-1+(j&1),y-1+(j>>1));
                                if(asF(bits)*z>=.85f*v.nearM || (bits&48u)!=0u)ok=false;
                            }
                            if(prior && stale && coreZ<6.f && backZ>10.f && z>.9f && cH.ok &&
                               cF.err<=.20f && cH.err<=.20f && ca>=.5f && cb>=.20f &&
                               (flags&48u)==0u && (sourceBits(F,cF.su)&8u)!=0u &&
                               leavingSheet(k,F,Hd,cF.su,cH.su,cH.sz,uv,z,kk[47],kk[51]))effectOwn=false;
                        }
                        if(ok && (flags&48u)==0u && compactSpark(k,prior?Hd:F,prior?cH.su:cF.su,
                           prior?kk[51]:kk[47],backing?(prior?cH.sz:cF.sz):0.f))effectOwn=false;
                    }
                    // Require a dark held neighbor at the measured fresh depth
                    // and a clear break to the farther illuminated layer.
                    // A new dark occluder may leave only ambient haze on A.
                    const bool entering=ca>0.f && ca<.20f && cb>=.75f && cF.err<=.20f;
                    if(effectOwn && cF.tz>1.f && cF.tz<6.f && cH.tz>.90f*cF.tz &&
                       (entering || std::min(ca,cb)>=.20f) && k.prm3(2)>.5f && cfg.heldMoveBit && heroA && heroB &&
                       cfg.enabled(afw_live::MovingWorld) && cF.err<=1.2f) {
                        const int x=Hd.dx(cH.su.x),y=Hd.dy(cH.su.y),reach=std::max(3,int(.0025f*Hd.dw));
                        const u32 liveMark=sourceBits(F,cF.su),heldMark=sourceBits(Hd,cH.su);
                        const f3 fresh=decision(k,F.s->c.sample(cF.su)),lit=decision(k,Hd.s->c.sample(cH.su));
                        bool contrast=entering ?
                            fresh.y<.22f && fresh.x<.28f && lit.x>(.40f-.5f/255.f) && lit.y>std::max(.30f,fresh.y+.17f) &&
                            (liveMark&15u)>=1u && (liveMark&15u)<=2u && (heldMark&8u)!=0u :
                            fresh.y<.30f && fresh.x<.42f && lit.x>.47f && lit.y>std::max(.37f,fresh.y+.22f);
                        if(entering && contrast) {
                            const int x0=int(floorf((cF.su.x+F.jitter.x)*F.dw-.5f));
                            const int y0=int(floorf((cF.su.y+F.jitter.y)*F.dh-.5f));
                            contrast=x0>=0 && y0>=kk[47] && x0+1<F.dw && y0+1<F.dh-kk[47];
                            for(int i=0;i<4 && contrast;++i) {
                                const u32 depth=F.s->d.bits(x0+(i&1),y0+(i>>1));
                                contrast=(depth&48u)==0 && fabsf(asF(depth)*cF.sz-F.nearM)<.03f*F.nearM;
                            }
                        }
                        if(((liveMark|heldMark)&48u)==0u && contrast && lit.x+.03f>lit.z &&
                           std::min(x,Hd.dw-1-x)>=reach && std::min(y,Hd.dh-1-y)>=reach+kk[51]) {
                            for(int j=0;j<4;j++) {
                                const int sign=(j&1)?reach:-reach,dx=(j&2)?0:sign,dy=(j&2)?sign:0;
                                const u32 a=Hd.s->d.bits(x+dx,y+dy),beyond=Hd.s->d.bits(x-dx,y-dy);
                                if(((a|beyond)&48u)==0u && std::fabs(asF(a)*cF.tz-Hd.nearM)<.10f*Hd.nearM &&
                                   asF(beyond)*cF.tz<.75f*Hd.nearM &&
                                   (!entering || ((a&15u)<4u && (beyond&8u)!=0u)) &&
                                   decision(k,Hd.s->c.sample({Hd.ux(x+dx),Hd.uy(y+dy)})).y<fresh.y+.10f) {
                                    if(entering) {
                                        const int fx=F.dx(cF.su.x),fy=F.dy(cF.su.y);
                                        if(fx<1 || fx>=F.dw-1 || fy<1+kk[47] || fy>=F.dh-1-kk[47])continue;
                                        const int sx=dx/reach,sy=dy/reach;
                                        const u32 l=F.s->d.bits(fx-sx-sy,fy-sy-sx),r=F.s->d.bits(fx-sx+sy,fy-sy+sx);
                                        if(((l|r)&48u)!=0 || !(fabsf(asF(l)*cF.sz-F.nearM)<.03f*F.nearM &&
                                                             fabsf(asF(r)*cF.sz-F.nearM)<.03f*F.nearM))continue;
                                    }
                                    effectOwn=false;
                                    break;
                                }
                            }
                        }
                    }
                    const bool haze=ca>=.25f && ca<.45f && cb-ca>.30f && same && !stale &&
                        cH.sz>8.f && std::min(cH.sz,cF.sz)<20.f && k.prm3(2)>.5f && cfg.heldMoveBit && heroA && heroB;
                    if(effectOwn && cb>=ca && (ca<.25f || haze) && cF.sz>8.0f) {
                        const int reach=std::max(12,int(Hd.dw*.021f));
                        const int px=Hd.dx(cH.su.x),py=Hd.dy(cH.su.y);
                        auto hot=[&](int x,int y){return (Hd.s->d.bits(clampi(x,0,Hd.dw-1),clampi(y,0,Hd.dh-1))&15u)>=12u;};
                        const bool wideGlow=cH.sz>1.f && (hot(px+reach,py) || hot(px-reach,py) || hot(px,py+reach) || hot(px,py-reach));
                        // Preserve the weak-cover ownership rule. Only
                        // the color weight changes for the haze case.
                        if(!haze)effectOwn=wideGlow;
                        else if(!wideGlow) {
                            // Same two unobstructed, finite ridge tiles as ps3.
                            const auto clear=[](const SrcCam& v,const Cand& hit) {
                                if(!hit.initialTile)return false;
                                u32 mask;float far;
                                const float near=ridgeTile(v,v.dx(hit.su.x),v.dy(hit.su.y),mask,&far);
                                return (mask&48u)==0u && far>1.e-7f &&
                                       near<=std::max(v.nearM/hit.sz*1.15f,1.e-7f);
                            };
                            const u32 fresh=sourceBits(F,cF.su)&15u;
                            if(fresh>=4u && fresh<=6u && clear(F,cF) && clear(Hd,cH)) {
                                const float u=sat((cb-ca-.25f)/.35f);flash=u*u*(3.f-2.f*u);
                            }
                        }
                    }
                    if(effectOwn && ca<.5f && cb-ca>1.f/3.f && std::min(cF.sz,cH.sz)>20.f &&
                       k.prm3(2)>.5f && cfg.heldMoveBit && heroA && heroB) {
                        const auto marks=sourceBits(F,cF.su)|sourceBits(Hd,cH.su);
                        const float f=sat(((cb-ca)-1.f/3.f)/.6f);
                        const float z=sat((std::min(cF.sz,cH.sz)-20.f)*.25f);
                        if((marks&48u)==0u)flash=f*f*(3.f-2.f*f)*z*z*(3.f-2.f*z);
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
        if(light && !clipOwned && !armColor && !stale && cH.sz<Hd.nearM+.0125f && cF.fg &&
           canKeepCoverage && k.prm2(3)>0 && stillStrip(k,F,Hd,cfg,cF,cH,t))clipOwned=true;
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
        f2 parkedUV{},fingerUV{},attachmentUV{};
        float parkedZ=0,fingerZ=0,attachmentZ=0;
        bool fringe=false,fromAttachment=false,firstChoice=false,noSource=false,checkSheet=false;
        bool recent=false;
        if(own && body(k,F,Hd,cfg,t,cF,gapZ,bodyUV,bodyZ,bodyFg,&fringe,&recent,
                       MH[size_t(std::min(y/2,sh-1))*sw+std::min(x/2,sw-1)])) {
            fringe=false;
            firstChoice=true;cls=bodyFg?4:(recent?2:1);col=(recent?F:Hd).s->c.sample(bodyUV);tz=bodyZ;
            if(trace){sourceMask=recent?1:2;chosen[recent?0:1]=bodyUV;}
        }
        else if(own && k.P(CD_)[10]>=.42f && parked(k,F,Hd,cfg,t,cF,parkedUV,parkedZ)){
            fringe=false;
            firstChoice=true;cls=1;col=Hd.s->c.sample(parkedUV);tz=parkedZ;
            if(trace){sourceMask=2;chosen[1]=parkedUV;}
        }
        else if(own && finger(k,F,Hd,cfg,t,cF,cH,fingerUV,fingerZ)) {
            firstChoice=true;fringe=false;cls=4;col=Hd.s->c.sample(fingerUV);tz=fingerZ;
            if(trace){sourceMask=2;chosen[1]=fingerUV;}
        }
        else if(light && stale && steelCenter(k,F,Hd,cfg,t,cF,cH,attachmentUV,attachmentZ)) {
            firstChoice=true;fringe=false;fromAttachment=true;cls=2;col=F.s->c.sample(attachmentUV);tz=attachmentZ;
            if(trace){sourceMask=1;chosen[0]=attachmentUV;}
        }
        else if(light && attachment(k,F,Hd,cfg,t,cF,cH,attachmentUV,attachmentZ,stale)) {
            fringe=false;fromAttachment=true;cls=1;col=Hd.s->c.sample(attachmentUV);tz=attachmentZ;
            if(trace){sourceMask=2;chosen[1]=attachmentUV;}
        }
        else if(own && !stale && (armColor || quietGrip(k,F,Hd,cfg,cF,cH))) {
            cls=4;col=shade(Hd,cH.su,true);tz=cF.tz;
        }
        else if(cF.ok && cF.fg && cH.ok && cH.fg && !stale && (cfg.handsStill ? clipOwned || fabsf(cH.tz-cF.tz)<=0.03f*cF.tz+0.005f : movingOwn())){cls=4;col=shade(Hd,cH.su,cH.fg);tz=cH.tz;}
        else if (!(cfg.off & 2) && cF.ok && cF.fg) { cls = 0; col = shade(F, cF.su,cF.fg); tz = cF.tz; }                                                                     // 1 hands from the fresh eye
        else if (cfg.rule2 && !(cfg.off & 4) && cH.ok && cH.fg && !stale && (edgeBand || Hd.g) && (clipOwned || freshCannotSee(cH))) { cls = 4; col = shade(Hd, light?garmentEdge(k,F,Hd,cfg,cF,cH,t):cH.su,cH.fg); tz = cH.tz; }                  // 2 hand parts the fresh eye cannot see (0.18.61: anywhere on the held hands once they are moved by grips - guide 7 rule 2 / 9.7 run 23)
        else if (reveal) { cls=5; col=shade(F,revealUV); tz=revealZ; }
        else if (cfg.freshFirst && cF.ok) { cls = 2; col = effectOwn?shade(Hd,cH.colorUV,false,cH.coverage):shade(F, cF.colorUV,cF.fg); tz = cF.tz; }   // research (AFW_S_FRESHFIRST): the fresh world before the held world
        else if (!(cfg.off & 8) && cH.ok && !cH.fg && !stale && !freshNearer) { cls = 1; col = shade(Hd, cH.colorUV,cH.fg,cH.coverage); tz = cH.tz; if (cfg.blend && cF.ok && !cF.fg && fabsf(cF.tz - cH.tz) <= 0.03f * cH.tz) col = (col + shade(F, cF.colorUV,cF.fg)) * 0.5f; }   // research AFW_S_BLEND: both agree - the mean                                      // 3 the held eye's own world
        else if (cfg.rule4 && !(cfg.off & 16) && cH.have && !cH.ok && !cH.fg && cH.err < cfg.nearMiss && !stale && cF.ok && !cF.fg && cF.tz > cH.tz * (1.0f + cfg.staleTol)) { cls = 6; col = shade(Hd, cH.su,cH.fg); tz = cH.tz; }   // 4 silhouette near-miss
        else if (!(cfg.off & 32) && cF.ok) {
            // Mirror class 2's bounded silhouette color adjustment. Do not
            // change visibility, the output rule, or the fresh depth.
            float holdWeight=0;
            bool quietSky=false,backed=false;
            if(((cF.distantTile && cH.distantTile) ||
                (cF.weakTile && cH.weakTile)) && freshNearer && !stale && !effectOwn &&
               !fringe && !cF.fg && !cH.fg && cH.err==0.f && cF.tz>8.f && cH.tz<80.f &&
               cF.tz>.32f*cH.tz && cF.sz>1.8f && cH.sz>1.8f &&
               kk[47]==0.f && kk[51]==0.f && F.dw<=W && F.dh<=H && Hd.dw<=W && Hd.dh<=H &&
               heroA && heroB && g_trComp && k.prm2(3)>0 && k.prm4(3)>.5f &&
               k.prm3(2)>.5f && cfg.heldMoveBit && cfg.worldEdges && cfg.worldColorFootprint &&
               cfg.enabled(afw_live::ThinWorld) && cfg.enabled(afw_live::MovingWorld) &&
               cfg.enabled(afw_live::TransparentFresh) && cfg.enabled(afw_live::WorldColorFootprint)) {
                const float sx=(cH.su.x-t.x)*W,sy=(cH.su.y-t.y)*H;
                const f3 delta=pos(k,CB_)-pos(k,CD_);
                const float drift=std::max((sx*sx+sy*sy)/.25f,squared(delta)/9.e-6f);
                holdWeight=.5f*sat(1.f-drift*drift);
                if(cF.weakTile && cH.weakTile && cfg.handsStill && Hd.g && Hd.g->mask==3u &&
                   k.P(CD_)[10]<.42f && cfg.ownership==12u && cfg.surfaceAgeMs>0.f && cfg.surfaceAgeMs<=24.f &&
                   cF.tz<48.f && cF.err<=.20f) {
                    u32 mf,mh;
                    const float a=ridgeTile(F,F.dx(cF.su.x),F.dy(cF.su.y),mf);
                    const float b=ridgeTile(Hd,Hd.dx(cH.su.x),Hd.dy(cH.su.y),mh);
                    if(a<=F.nearM/cF.sz*1.15f && fabsf(b*cF.tz-Hd.nearM)<.08f*Hd.nearM) {
                        backed=true;
                        const float turn=std::max((sx*sx+sy*sy)/36.f,squared(delta)/2.25e-6f);
                        holdWeight=std::max(holdWeight,.45f*sat(1.f-turn*turn));
                    }
                }
            }
            cls=2;tz=cF.tz;
            col=effectOwn?shade(Hd,cH.colorUV,false,cH.coverage):shade(F,cF.colorUV,cF.fg);
            if(freshNearer && !stale && !effectOwn && !fringe && !cF.fg &&
               heroA && heroB && g_trComp && k.prm2(3)>0 && k.prm4(3)>.5f &&
               k.prm3(2)>.5f && cfg.heldMoveBit && cfg.enabled(afw_live::TransparentFresh)) {
                const float rim=sourceRim(k,F,Hd,cF,cH,cfg.surfaceAgeMs);
                if(rim>0.f) {
                    const f3 older=Hd.s->c.sample(cH.colorUV);
                    const f3 prior=decision(k,older),current=decision(k,col);
                    const f3 diff=prior-current;
                    const float range=std::max(std::max(fabsf(diff.x),fabsf(diff.y)),std::max(fabsf(diff.z),96.f/255.f));
                    col=decisionLerp(k,col,older,std::min(rim,(96.f/255.f)/range),current,prior);
                    if(trace){sourceMask=3;chosen[1]=cH.colorUV;}
                }
            }
            // Mirror both gathered 6 by 6 footprints, including the
            // reset when an alternate ridge wins the ray.
            if(cF.initialTile && cH.initialTile && freshNearer && !stale && !effectOwn &&
               !fringe && !cF.fg && !cH.fg && cH.tz>1.e29f && cH.err==0.f &&
               cF.err<=.2f && cF.tz>12.f && cF.tz<80.f &&
               kk[47]==0.f && kk[51]==0.f && F.dw<=W && F.dh<=H && Hd.dw<=W && Hd.dh<=H &&
               heroA && heroB && g_trComp && k.prm2(3)>0 && k.prm4(3)>.5f && k.prm5(0)>.2f &&
               k.prm3(2)>.5f && cfg.heldMoveBit && cfg.worldEdges && cfg.worldColorFootprint &&
               cfg.surfaceAgeMs>0.f && cfg.surfaceAgeMs<=50.f &&
               cfg.enabled(afw_live::ThinWorld) && cfg.enabled(afw_live::MovingWorld) &&
               cfg.enabled(afw_live::TransparentFresh) && cfg.enabled(afw_live::WorldColorFootprint)) {
                float fa,fb;uint32_t ma,mb;
                const float a=ridgeTile(F,F.dx(cF.su.x),F.dy(cF.su.y),ma,&fa);
                const float b=ridgeTile(Hd,Hd.dx(cH.su.x),Hd.dy(cH.su.y),mb,&fb);
                const float za=a>1.e-7f?F.nearM/a:INFINITY;
                const float zb=b>1.e-7f?Hd.nearM/b:INFINITY;
                if(((ma|mb)&56u)==0 && za>12.f && za<80.f && zb>12.f && zb<80.f &&
                   std::max(fa,fb)<=1.e-7f && cF.sz<1.15f*za &&
                   fabsf(b*cF.tz-Hd.nearM)<.12f*Hd.nearM &&
                   sourceRim(k,F,Hd,cF,cH,cfg.surfaceAgeMs)==0.f) {
                    const float dx=(cH.su.x-t.x)*W,dy=(cH.su.y-t.y)*H;
                    const float drift=std::max((dx*dx+dy*dy)/.25f,squared(pos(k,CB_)-pos(k,CD_))/9.e-6f);
                    holdWeight=.18f*sat(1.f-drift);
                    quietSky=holdWeight>.1797f && cfg.handsStill && k.P(CD_)[10]<.42f && cfg.ownership==12u &&
                        Hd.g && Hd.g->mask==3u && cfg.surfaceAgeMs<=24.f && !((ma|mb)&60u) && (ma&3u) && (mb&3u);
                }
            }
            // Apply after the world rim, with one weight for all channels.
            if(holdWeight>0.f) {
                f3 older=Hd.s->c.sample(cH.colorUV);
                f3 prior=decision(k,older);
                const f3 current=decision(k,col);
                const f3 delta=prior-current;
                const float span=std::max(fabsf(delta.x),std::max(fabsf(delta.y),fabsf(delta.z)));
                const float u=sat(1.f-64.f*span*span);
                float weight=holdWeight*u*u;
                // If either unmarked tile has only shallow depth support,
                // compress the correction without changing its RGB direction.
                // Detail tiles are finite, unmarked and within 15% of the ray.
                if(cF.detailTile || cH.detailTile) {
                    const float q=56.f*span*weight;
                    weight*=1.f-q+q*q*(1.f/3.f);
                    // Faster angular motion at short range gives the older color less weight.
                    weight*=sat(0.125f*cF.tz-1.0f);
                }
                weight=stillDistantPair(k,backed,F,Hd,cF,cH,t,holdWeight,cfg.surfaceAgeMs,span,prior,weight);
                if(!decisionPQ(k))older=prior;
                if(cH.tz>1.e29f)weight=std::min(holdWeight*sat(((quietSky?fabsf(delta.y):delta.y)-.02f)*10.f),
                                                (9.f/255.f)/std::max(span,9.f/255.f));
                if(backed || quietSky)weight=quietDistantWeight(k,cF,cH,holdWeight,span,weight);
                weight=quietCutout(k,F,Hd,cF,cH,cfg,holdWeight,span,weight);
                col=decisionLerp(k,col,older,weight,current,prior);
                if(trace && (cH.tz>1.e29f ? weight>0.f : (u>0.f || weight>0.f))){sourceMask=3;chosen[1]=cH.colorUV;}
            }
        }                                                                           // 5 fresh world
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
                    // An exact near/far depth cycle can preserve the
                    // local effect color while leaving the fill depth alone.
                    if(!stale && cF.have && !cF.ok && !cH.have && !cF.fg && !cH.fg &&
                       cH.err<5.f && cH.tz>cfg.bandM && cF.tz<28.f && cF.tz>cH.tz*1.05f+.01f &&
                       heroA && heroB && g_trComp && cfg.enabled(afw_live::TransparentFresh) &&
                       k.prm2(3)>0 && k.prm4(3)>.5f && k.prm3(2)>.5f && cfg.heldMoveBit) {
                        const auto a=sourceBits(F,cF.su)&63u,b=sourceBits(Hd,cH.su)&63u;
                        if(squared(pos(k,CD_)-pos(k,CB_))<squared(pos(k,CD_)-pos(k,CA_)) &&
                           std::min(a,b)>=4u && std::max(a,b)<16u && std::max(a,b)>=8u &&
                           float(std::max(a,b))/15.f>=k.prm5(0)) {
                            const InverseRay r(k,CB_,t);
                            const f2 local=r.uv(cH.sz);
                            if(r.dir.z<-1e-5f && inside(local) &&
                               (kk[51]<=0 || kk[51]*2.f>=Hd.dh || std::min(local.y,1.f-local.y)*Hd.dh>kk[51]+3.f)) {
                                const auto d=sourceBits(Hd,local);
                                const auto hc=d&63u;
                                const float wall=Hd.nearM/std::max(asF(d),1e-7f);
                                const float farZ=r.distance(wall);
                                const f2 back=r.uv(wall);
                                if(hc>=4u && hc<16u && farZ>cH.tz*1.05f+.01f &&
                                   fabsf(farZ-cF.tz)<=.05f*cF.tz+.01f && inside(back) &&
                                   Hd.dx(back.x)==Hd.dx(cH.su.x) && Hd.dy(back.y)==Hd.dy(cH.su.y)) {
                                    bs=1;uv=local;
                                }
                            }
                        }
                    }
                    cls=5; col=shade(bs?Hd:F,uv); tz=bz;
                    checkSheet=!stale && !localFill && !reveal && cF.have && cH.have && !cF.ok && !cH.ok &&
                               cF.fg && cH.fg && std::max(cF.sz,cH.sz)<.30f && bz>cfg.bandM && bz<1e29f &&
                               light && cfg.enabled(afw_live::RowContinuation) && kk[47]==0 && kk[51]==0 &&
                               ((sourceBits(F,cF.su)|sourceBits(Hd,cH.su))&14u)==0u;
                    if(light && stale && !localFill && !reveal) {
                        if(canKeepCoverage && !cF.ok && cH.ok && !cH.fg && cH.err<=.2f && cH.sz<.40f &&
                           kk[47]==0 && kk[51]==0 && quietHilt(k,F,Hd,cfg,t,cH,bz>cfg.bandM,bz>cH.tz+.010f && cF.err>7.f)) {
                            firstChoice=true;cls=1;tz=cH.tz;col=Hd.s->c.sample(cH.su);
                            if(trace){sourceMask=2;chosen[1]=cH.su;}
                        } else col=bladeFill(k,F,Hd,cfg,t,cH,bz,uv,col);
                    }
                }
                else if(!lastF && !lastH && !stale && heroA && heroB && cF.have && cH.have && cF.fg && cH.fg &&
                        cfg.enabled(afw_live::RowContinuation) && bracket(k,F,Hd,MH,x,y,t,cH.tz,col,tz,chosen)) {
                    cls=5;sourceMask=3;
                }
                else if (lastF || lastH) { const bool useH = lastH && (!lastF || cH.err < cF.err); cls = 7;   /* 0.18.58 the last resort: its own class (the shader's) */ col = useH ? shade(Hd, cH.su,cH.fg) : shade(F, cF.su,cF.fg); tz = useH ? cH.tz : cF.tz; }
                else {
                    checkSheet=!cF.ok && (!cH.ok || stale) && light && cfg.enabled(afw_live::RowContinuation) &&
                               kk[47]==0 && kk[51]==0;
                    noSource=!stale && checkSheet;
                }
            }
        }
        // Mirror the color-only fix for a distant background behind
        // the opposite eye's moving close attachment.
        if(!firstChoice && cls==2 && !effectOwn && !cF.fg && !stale && freshNearer && cF.sz>16.f &&
           k.prm2(3)>0 && k.prm3(2)>.5f && cfg.heldMoveBit && heroA && heroB && cfg.worldColorFootprint &&
           cfg.worldEdges && cfg.enabled(afw_live::ThinWorld) && cfg.enabled(afw_live::MovingWorld) &&
           cfg.enabled(afw_live::WorldColorFootprint) && !(sourceBits(F,cF.su)&48u)) {
            u32 mF,mH;
            const float zF=ridgeTile(F,F.dx(cF.su.x),F.dy(cF.su.y),mF);
            const float zH=ridgeTile(Hd,Hd.dx(cH.su.x),Hd.dy(cH.su.y),mH);
            if(!((mF|mH)&44u) && !(mH&16u) && (asU(zF)&48u)==16u &&
               zF>F.nearM/.42f && zH<Hd.nearM/16.f) {
                col=Hd.s->c.sample(cH.colorUV);
                if(trace){sourceMask=2;chosen[1]=cH.colorUV;}
            }
        }
        if(!firstChoice && ((cls==1 && !stale) || (cls==2 && effectOwn)) && light)
            col=bladeTrail(k,F,Hd,cfg,t,cF,cH,col);
        // Match the off-blade world color rule. No depth change.
        if(!firstChoice && cls==2 && !effectOwn && !cF.fg && !stale && freshNearer &&
           cF.initialTile && cH.initialTile &&
           cF.tz>1.8f && cH.tz<1.035f*cF.tz+.01f && cH.err<.3f &&
           light && cfg.material->j[3].f[3]>0 && cfg.material->j[1].h[3]==0 &&
           cfg.material->j[0].h[3]>0 && cfg.material->j[0].h[3]<=50 &&
           g_trComp && k.prm2(3)>0 && k.prm4(3)>.5f && cfg.worldEdges && cfg.worldColorFootprint &&
           cfg.enabled(afw_live::TransparentFresh) && cfg.enabled(afw_live::ThinWorld) &&
           cfg.enabled(afw_live::WorldColorFootprint) && !(sourceBits(F,cF.su)&62u)) {
            u32 mf,mh;float far;
            const float nearF=ridgeTile(F,F.dx(cF.su.x),F.dy(cF.su.y),mf);
            const float nearH=ridgeTile(Hd,Hd.dx(cH.su.x),Hd.dy(cH.su.y),mh,&far);
            if(nearF*.95f>F.nearM && !(mf&46u) && !(mh&63u) && far>1.e-7f &&
               nearH<=std::max(1.e-7f,Hd.nearM/cH.sz*1.15f)) {
                const auto &pair=*cfg.material;
                const f3 p=pos(k,CA_)+rotR(k,CA_,ray(k,CA_,cF.su))*(F.nearM/nearF);
                const f3 start=xyz(pair.j[3].f),axis=xyz(pair.tip)-start;
                const float u=dot3(p-start,axis)/std::max(1.e-8f,dot3(axis,axis));
                if(u>.03f && u<1.06f && squared(p-(start+axis*sat(u)))<.038f*.038f){
                    col=Hd.s->c.sample(cH.colorUV);
                    if(trace){sourceMask=2;chosen[1]=cH.colorUV;}
                }
            }
        }
        // Mirror the color-only fallback over a missed opaque slat.
        if(!firstChoice && cls==2 && !effectOwn && !cF.fg && !stale && !cH.ok && !cH.fg &&
           cH.err<3.f && inside(cH.su) && std::min(cF.tz,cH.tz)>1.f && std::max(cF.tz,cH.tz)<28.f &&
           heroA && heroB && g_trComp && cfg.enabled(afw_live::TransparentFresh) && k.prm2(3)>0 &&
           k.prm4(3)>.5f && k.prm3(2)>.5f && cfg.heldMoveBit) {
            const auto f=sourceBits(F,cF.su)&63u,h=sourceBits(Hd,cH.su)&63u;
            if(squared(pos(k,CD_)-pos(k,CB_))<std::min(.006f*.006f,squared(pos(k,CD_)-pos(k,CA_))) &&
               std::min(f,h)>=4u && std::max(f,h)<16u && std::max(f,h)>=8u &&
               float(std::max(f,h))/15.f>=k.prm5(0)) {
                col=Hd.s->c.sample(cH.su);
                if(trace){sourceMask=2;chosen[1]=cH.su;}
            }
        }
        // Match the held 6x6 clear tile and projected 2x2 spark test.
        // A dense held effect needs at least half coverage now.
        if(!firstChoice && cls==1 && cH.initialTile && !cH.fg && cH.ok && cF.ok && !cF.fg &&
           cH.sz>=4.f && cH.sz<16.f && cH.tz*1.20f<cF.tz &&
           heroA && heroB && g_trComp && k.prm3(2)>.5f && cfg.heldMoveBit && k.prm2(3)>0.f && k.prm4(3)>.5f &&
           cfg.enabled(afw_live::TransparentFresh) && cfg.enabled(afw_live::MovingWorld)) {
            const u32 f=sourceBits(F,cF.su),h=sourceBits(Hd,cH.su),mask=f|h;
            const f3 p=pos(k,CB_)+rotR(k,CB_,ray(k,CB_,cH.su))*cH.sz;
            f2 uv;float z;
            u32 marks=0;
            const f3 glow=heldSignal(k,Hd.s->c,cH.su,col);
            if(glow.x>.58f && glow.y>.49f && (mask&48u)==0u && (mask&12u)!=0u && ((h&15u)<15u || (f&8u)!=0u) &&
               ridgeTile(Hd,Hd.dx(cH.su.x),Hd.dy(cH.su.y),marks)<Hd.nearM && (marks&48u)==0u &&
               mapToCam(k,p,CA_,uv,z) &&
               std::min(uv.x,1.f-uv.x)*F.dw>3.f && std::min(uv.y,1.f-uv.y)*F.dh>3.f+kk[47] &&
               compactSpark(k,Hd,cH.su,kk[51],cH.sz,.58f)) {
                const int x=F.dx(uv.x),y=F.dy(uv.y);
                bool ok=true;
                float front=0.f;
                u32 flags=0;
                for(int j=0;j<4;j++) {
                    const u32 bits=F.s->d.bits(x-1+(j&1),y-1+(j>>1));
                    front=std::max(front,asF(bits));flags|=bits;
                    if(asF(bits)*z>=.85f*F.nearM || (bits&48u)!=0u)ok=false;
                }
                const f3 live=F.s->c.sample(cF.su);
                const f3 level=sparkSignal(k,F.s->c,cF.su);
                // A neighbor at the old range can veto a visibly empty ray.
                // Only retry a dark, clean footprint centered on the actual
                // projection. Never look through a nearer or marked blocker.
                // An adjacent stationary lamp has the same range. Require a
                // measurable change beyond quantization in the retained tap.
                const float change=fabsf(front*z-F.nearM);
                // Sky has no backing range. With an old or undated pair,
                // keep the original gather instead of trusting one corner.
                // Keep the old visibility test. Fade the decision across
                // the soft color boundary, including a partially lit retry.
                auto ramp=[](float v){v=sat(v);return v*v*(3.f-2.f*v);};
                float confidence=ramp((glow.x-.58f)/.04f);
                if(!ok && level.y<.27f && (flags&48u)==0u &&
                   (cF.tz<1.e29f || ((cfg.ownership&8u) && cfg.surfaceAgeMs>0 && cfg.surfaceAgeMs<=34.f)) &&
                   change>.0005f*F.nearM && change<.01f*F.nearM && cF.err<=.2f && cH.err<=.2f &&
                   fabsf(cH.su.x-t.x)*Hd.dw<.5f && fabsf(cH.su.y-t.y)*Hd.dh<.5f &&
                   sparkSignal(k,F.s->c,uv).y<.27f) {
                    const float lit=std::max(level.y,sparkSignal(k,F.s->c,uv).y);
                    confidence*=1.f-ramp((lit-.23f)/.04f);
                    const int ix=int(floorf((uv.x+F.jitter.x)*F.dw+.5f));
                    const int iy=int(floorf((uv.y+F.jitter.y)*F.dh+.5f));
                    ok=true;
                    for(int j=0;j<4;j++) {
                        const u32 bits=F.s->d.bits(ix-1+(j&1),iy-1+(j>>1));
                        if(asF(bits)*z>=.80f*F.nearM || (bits&48u)!=0u)ok=false;
                    }
                }
                if(ok && level.y<.50f) {
                    bool replace=sparkSignal(k,F.s->c,uv).y<.49f;
                    if(!replace && cF.err<=.2f && cH.err<=.2f &&
                       (f&12u)!=0u && (h&12u)!=0u && cF.sz>2.f*cH.sz && cF.sz<500.f) {
                        const int jx=F.dx(cF.su.x),jy=F.dy(cF.su.y);
                        const int hx=Hd.dx(cH.su.x),hy=Hd.dy(cH.su.y);
                        if(jx>0 && jy>0 && jx<F.dw-1 && jy<F.dh-1 &&
                           (std::abs(jx-x)>=2 || std::abs(jy-y)>=2) &&
                           fabsf(cH.su.x-t.x)*Hd.dw<.5f && fabsf(cH.su.y-t.y)*Hd.dh<.5f) {
                            int same=0;
                            float lo=1.e30f,hi=0.f;
                            bool good=true;
                            for(int j=0;j<4;j++){
                                const int dx=j&1,dy=j>>1;
                                const u32 b=F.s->d.bits(x-1+dx,y-1+dy);
                                lo=std::min(lo,asF(b));hi=std::max(hi,asF(b));
                                const u32 a=F.s->d.bits(jx-1+dx,jy-1+dy);
                                if(!(b&12u) || (a&48u) ||
                                   !(fabsf(asF(a)*cF.sz-F.nearM)<.015f*F.nearM))good=false;
                                const u32 d=Hd.s->d.bits(hx+2*dx-1,hy+2*dy-1);
                                if(!(d&48u) && fabsf(asF(d)*cF.tz-Hd.nearM)<.015f*Hd.nearM)++same;
                            }
                            replace=good && same>=2 && lo*cF.sz>1.25f*F.nearM && hi<lo*1.03f;
                        }
                    }
                    if(replace) {
                        const float u=sat((glow.y-level.y-.13f)/.27f),w=.84f*confidence*u*u*(3.f-2.f*u);
                        col=decisionLerp(k,col,live,w,glow,level);
                        if(trace && w>0.f){sourceMask=3;chosen[0]=cF.su;}
                    }
                }
            }
        }
        if(!firstChoice && cls==2 && skyHeld>0.f) {
            col=decisionLerp(k,col,Hd.s->c.sample(cH.colorUV),skyHeld);
            if(trace){sourceMask|=2;chosen[1]=cH.colorUV;}
        }
        if(!firstChoice && (cls==1 || (cls==2 && (skyHeld>0.f || effectOwn))) && cF.ok && cH.ok && !cF.fg && !cH.fg &&
           ((cF.sz>16.f && cH.sz>16.f) || (cH.sz>4.f && cH.sz<=16.f && cls==2 && effectOwn &&
              fabsf(cH.tz-cF.tz)<.015f*cH.tz && cfg.enabled(afw_live::MovingWorld))) &&
           heroA && heroB && g_trComp &&
           cfg.enabled(afw_live::TransparentFresh) && cfg.enabled(afw_live::ThinWorld) &&
           k.prm2(3)>0.f && k.prm4(3)>.5f && k.prm3(2)>.5f && cfg.heldMoveBit &&
           (kk[51]<=0 || kk[51]*2.f>=Hd.dh || std::min(cH.su.y,1.f-cH.su.y)*Hd.dh>kk[51]+3.f)) {
            const int x=Hd.dx(cH.su.x),y=Hd.dy(cH.su.y);
            const u32 f=sourceBits(F,cF.su)&63u,h=sourceBits(Hd,cH.su)&63u;
            const f3 raw=F.s->c.sample(cF.su),fresh=sparkSignal(k,F.s->c,cF.su),glow=heldSignal(k,Hd.s->c,cH.su,col);
            // A nearer rim must show a compact, vacated bright core
            // over the same marked backing in both eyes.
            const bool rim=cH.sz<=16.f;
            if((rim?(glow.x>.38f && h>=8u && f>=2u && std::max(f,h)<16u):(glow.x>=.08f && std::min(f,h)>0u && std::max(f,h)<=12u)) &&
               glow.x>fresh.x+.03f &&
               x>0 && y>0 && x<Hd.dw-1 && y<Hd.dh-1) {
                u32 mf=0,mh=0;
                float far;
                const float df=ridgeTile(F,F.dx(cF.su.x),F.dy(cF.su.y),mf,&far),dh=ridgeTile(Hd,x,y,mh);
                if((!rim || ((mf&16u)==0u && far>1.e-7f && cF.initialTile && cH.initialTile)) &&
                   df<=std::max(1e-7f,F.nearM/cF.sz*1.15f) && (mf&32u)==0u && (mh&48u)==0u &&
                   dh>std::max(Hd.nearM/16.f,Hd.nearM/cH.sz*1.15f) && dh<Hd.nearM) {
                    float threshold=std::max(.30f,glow.x+sparkMargin(glow.x)),peak=0.f;
                    f2 at{};
                    for(int j=0;j<12;++j) {
                        const int sx=(j&1)?1:-1,sy=(j&2)?1:-1;
                        const int ax=x+(j<4?sx:j<8?((j&2)?0:sx):2*sx);
                        const int ay=y+(j<4?sy:j<8?((j&2)?sx:0):2*sy);
                        if(ax<0 || ay<0 || ax>=Hd.dw || ay>=Hd.dh)continue;
                        const float d=Hd.s->d.load(ax,ay);
                        if(d>Hd.nearM/16.f && d<Hd.nearM && (!rim || d*cH.sz>1.20f*Hd.nearM)) {
                            const f2 q={Hd.ux(ax),Hd.uy(ay)};
                            const float v=sparkSignal(k,Hd.s->c,q).x;
                            if(v>threshold) {
                                threshold=v;peak=d;at=q;
                                if(v>glow.x+.03f)break;
                            }
                        }
                    }
                    if(peak>0.f) {
                        const float d=peak;
                        const f3 held=pos(k,CB_)+rotR(k,CB_,ray(k,CB_,at))*(Hd.nearM/d);
                        const f3 rayF=rotT(k,CA_,held-pos(k,CA_));
                        if(-rayF.z>1e-5f) {
                            const f2 u=proj(k,CA_,rayF);
                            if(std::min(u.x,1.f-u.x)*F.dw>3.f && std::min(u.y,1.f-u.y)*F.dh>3.f &&
                               (kk[47]<=0 || kk[47]*2.f>=F.dh || std::min(u.y,1.f-u.y)*F.dh>kk[47]+3.f)) {
                                const int px=F.dx(u.x),py=F.dy(u.y);
                                const bool inside=px>0 && py>0 && px<F.dw-1 && py<F.dh-1;
                                float nearest=0.f;
                                for(int iy=-1;inside && iy<=1;++iy) for(int ix=-1;ix<=1;++ix)
                                    nearest=std::max(nearest,F.s->d.load(px+ix,py+iy));
                                const bool sky=cF.sz>=1e29f && cH.sz>=1e29f && nearest<=1e-7f;
                                const bool distant=nearest*std::max(16.f,-1.25f*rayF.z)<F.nearM &&
                                    fresh.x<.30f;
                                const bool vacated=rim && nearest*(-1.2f*rayF.z)<F.nearM && fresh.x<.56f &&
                                    compactSpark(k,Hd,at,kk[51],Hd.nearM/d);
                                if(inside && (rim?vacated:(sky || distant)) && sparkSignal(k,F.s->c,u).x<(rim?.56f:.30f)) {
                                    const float f=sat((glow.x-fresh.x-.03f)/.07f);
                                    const float w=sky?1.f:f*f*(3.f-2.f*f);
                                    col=decisionLerp(k,col,raw,w,glow,fresh);
                                    if(trace){sourceMask=w>=1.f?1:3;chosen[0]=cF.su;}
                                }
                            }
                        }
                    }
                }
            }
        }
        if(!firstChoice && cls==2 && flash>0.f) {
            const f3 raw=F.s->c.sample(cF.colorUV),recent=decision(k,raw),glow=decision(k,col);
            auto luma=[](f3 v){return (54.f*v.x+183.f*v.y+19.f*v.z)/256.f;};
            auto curve=[](float x){const float f=sat(x);return f*f*(3.f-2.f*f);};
            const float dark=luma(recent),lit=luma(glow);
            float w=flash*(1.f-curve((dark-.125f)*16.f))*(1.f-curve((lit-.375f)*4.f))*curve((lit-dark)/.075f);
            // Leave the existing distant flash response intact.
            if(std::min(cH.sz,cF.sz)<20.f) {
                const f3 gap=glow-recent;
                const float strength=flash*(1.f-curve((dark-.22f)/.13f))*(1.f-curve((lit-.55f)*5.f))*curve((lit-dark-.07f)/.17f);
                w=std::min(strength,.125f/std::max({.125f,fabsf(gap.x),fabsf(gap.y),fabsf(gap.z)}));
            }
            col=decisionLerp(k,col,raw,w,glow,recent);
            if(trace && w>0.f){sourceMask|=1;chosen[0]=cF.colorUV;}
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
            } else if(own && cls==0 && !stale && k.P(CD_)[10]>=.42f) {
                const int cover=torsoCover(k,F,Hd,cfg,t,cF,cH);
                if(cover) {
                    fringe=false;firstChoice=true;cls=1;col=Hd.s->c.sample(cH.su);
                    if(cover==2)tz=cH.tz;
                    if(trace){sourceMask=2;chosen[1]=cH.su;}
                }
            } else if(own && cls==0 && k.P(CD_)[10]<.42f && cF.fg &&
                      parked(k,F,Hd,cfg,t,cF,parkedUV,parkedZ)) {
                fringe=false;firstChoice=true;cls=1;col=Hd.s->c.sample(parkedUV);tz=parkedZ;
                if(trace){sourceMask=2;chosen[1]=parkedUV;}
            }
        }
        if(cls==1 && !stale && !firstChoice && !fromAttachment && !fringe && light) {
            f2 uv{};
            const float amount=exposedTip(k,F,Hd,cfg,cF,cH,t,uv,col);
            if(trace && amount>0){sourceMask=amount<1?3:1;chosen[0]=uv;}
        }
        const bool ordinary=(cH.detailTile || cH.faintDetail) && (cF.detailTile || cF.faintDetail);
        const bool moderate=!ordinary && cF.moderateTile && cH.moderateTile && cF.err==0.f && cH.err==0.f &&
            cH.ok && !cH.fg && std::min(cH.sz,cF.sz)>8.f;
        if(cls==1 && !firstChoice && !fromAttachment && !fringe &&
           (ordinary || moderate ||
            (cH.canopy && cF.canopy && std::min(cF.sz,cH.sz)>8.f && cF.err==0.f && cH.err==0.f)) &&
           cF.ok && !cF.fg && fabsf(cH.tz-cF.tz)<.015f*cH.tz &&
           Hd.s->c.w>=Hd.dw && Hd.s->c.h>=Hd.dh) {
            const f3 p=ray(k,CD_,t);
            const float r2=p.x*p.x+p.y*p.y;
            if(r2<(moderate ? .25f : 1.f)) {
                const float a=std::min(1.f,(1.f-r2)*(1.f/.30f));
                const float weight=moderate ? sat((.25f-r2)*8.f) : a*a*(3.f-2.f*a);
                const float x=(cH.colorUV.x-t.x)*Hd.s->c.w,y=(cH.colorUV.y-t.y)*Hd.s->c.h;
                col=surfaceDetail(Hd.s->c,cH.colorUV,col,weight,cF.detailTile && cH.detailTile,
                    x*x+y*y,k.k[7],cF.canopy && cH.canopy ? &F.s->c : nullptr,cF.su,
                    !cF.canopy && !cH.canopy && cF.err==0.f && cH.err==0.f ? &F.s->c : nullptr,moderate,std::min(cH.sz,cF.sz));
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
                const f3 now=F.s->c.sample(cF.colorUV);
                const f3 prior=decision(k,col),current=decision(k,now),gap=current-prior;
                const bool both=k.prm3(2)==2.f && heroA && heroB && (held&64u) &&
                    asF(held)*1.8f>Hd.nearM && asF(held)*.6f<Hd.nearM;
                const float contrast=sat((fabsf(gap.x)+fabsf(gap.y)+fabsf(gap.z)-.072f)*(32.f/3.f));
                col=decisionLerp(k,col,now,.46f+(both ? .20f*contrast : 0.f),prior,current);
                if(trace){sourceMask=3;chosen[0]=cF.colorUV;}
            }
        }
        bool steelDone=false;
        if(light && !fromAttachment && cF.ok && cF.sz<=1.65f && cls<=2) {
            const bool trackedStill=cls==1 && !cF.fg && cH.ok &&
                fabsf(cF.tz-cH.tz)<.006f*std::min(cF.tz,cH.tz)+.0006f;
            f2 uv{};float strength,sleeveTurn;int wristHand;bool coat,fold;
            if(((cls==0 && !stale) || (cls==2 && stale)) && gripContact(k,F,Hd,cfg,t,cF,cH,cls==0,col,&strength)) {
                f3 own=Hd.s->c.sample(cH.su);
                col=cls==0?own:decisionLerp(k,col,own,strength,decision(k,col),decision(k,own));
                if(cls==0)tz=cH.tz;
                ++st.relit;
                if(trace){sourceMask=cls==0||strength>=1.f?2:3;chosen[1]=cH.su;}
            }
            else if((cls!=1 || trackedStill) && lighting(k,F,Hd,cF,*cfg.material,cfg.handsStill,trackedStill,uv,strength,
                cls==0 && !stale && cH.ok && cH.fg && cH.err<=.35f &&
                fabsf(cH.tz-cF.tz)<.0035f*cF.tz+.00035f,&sleeveTurn,&wristHand,&coat,cls==0 && !stale,
                cfg.enabled(afw_live::ThinWorld) && cfg.enabled(afw_live::TransparentFresh) &&
                cfg.enabled(afw_live::WorldColorFootprint) ? &cH:nullptr,&fold,
                cfg.ownership==12 && cfg.enabled(afw_live::ThinWorld) &&
                cfg.enabled(afw_live::TransparentFresh) && cfg.enabled(afw_live::WorldColorFootprint),t)) {
                const bool filter=!cF.fg && heroA && heroB && k.prm2(3)>0 && cfg.worldColorFootprint &&
                    cfg.enabled(afw_live::WorldColorFootprint) && !(sourceBits(F,cF.su)&15u);
                const f3 carried=filter ? steelColor(Hd,uv,col):Hd.s->c.sample(uv);
                if(cls==0 && (sleeveTurn!=0 || coat || fold)) {
                    const f3 now=decision(k,col),prior=decision(k,carried);
                    if(fold) {
                        const f3 w={54.f/256,183.f/256,19.f/256};
                        const float v=sat((255.f*(dot3(now,w)-dot3(prior,w))-10.f)/16.f);
                        strength*=v*v*(3.f-2.f*v);
                    }
                    if(sleeveTurn==-2.f) {
                        const f3 w={54.f/256,183.f/256,19.f/256};
                        const float a=dot3(now,w),b=dot3(prior,w);
                        const float r=sat((255.f*fabsf(a-b)-8.f)/16.f);
                        // A dim fresh sample can be a new shadow.
                        if(cF.err>1.45f) {
                            const float glint=sat((255.f*a-64.f)/32.f);
                            strength*=glint*glint*(3.f-2.f*glint);
                        }
                        strength*=r*r*(3.f-2.f*r);
                    }
                    if(coat)strength*=coatGain(k,Hd,cF,now,prior);
                    if(sleeveTurn>0) {
                        strength*=sleeveContrast(now,prior,sleeveTurn);
                        strength*=1.f-sleeveTurn*sleeveSlip(k,F,Hd,*cfg.material,cF,uv,now,prior,wristHand);
                    }
                    col=decisionLerp(k,col,carried,strength,now,prior);
                } else col=lerp3(col,carried,strength);
                steelDone=true;
                ++st.relit;
                if(trace && strength>0){sourceMask=strength<1?3:2;chosen[1]=uv;}
            }
            else if(cls==0 && !stale && stillPlate(k,F,Hd,cfg,cF,cH,t)) {
                col=Hd.s->c.sample(cH.su);
                ++st.relit;
                if(trace){sourceMask=2;chosen[1]=cH.su;}
            }
            else if(cls==2 && stale && wrapColor(k,F,Hd,cfg,cF,cH,tz)) {
                col=Hd.s->c.sample(cH.su);
                ++st.relit;
                if(trace){sourceMask=2;chosen[1]=cH.su;}
            }
            else if(cls==2 && stale && !fringe && !effectOwn && seatedColor(k,F,Hd,cfg,cF,cH,tz,uv,col)) {
                ++st.relit;
                if(trace){sourceMask=3;chosen[1]=uv;}
            }
            else if(cls==2 && !stale && heldSteelRim(k,F,Hd,cfg,cF,cH,t,
                                                       freshNearer && !effectOwn && !fringe,col,strength)) {
                if(trace){sourceMask=strength<1?3:2;chosen[1]=cH.su;}
            }
            else if(cls==0 && armorRay(k,F,Hd,*cfg.material,t,cF,cH,false,uv,strength)) {
                col=lerp3(col,Hd.s->c.sample(uv),strength);
                ++st.relit;
                if(trace){sourceMask=strength<1?3:2;chosen[1]=uv;}
            }
            else if(cls==0 && sleeveRim(k,F,Hd,cfg,cF,cH,t,col,strength)) {
                if(trace){sourceMask=3;chosen[1]=cH.su;}
            }
        }
        if(cls==2 && light && cfg.handsStill && cF.ok && !cF.fg && cH.ok && !cH.fg &&
           cF.tz>.30f && cF.tz<1.15f && cF.err<=1.45f && cH.err<=.20f &&
           ((!stale && cH.tz>1.8f) || fabsf(cF.tz-cH.tz)<.05f*cF.tz+.005f)) {
            float weight=0.f;
            if(steelRange(k,F,Hd,cfg,cF,cH,t,col,weight) && trace){sourceMask=weight<1?3:2;chosen[1]=cH.su;}
        }
        if(light && !cfg.handsStill && !fromAttachment && !cF.fg && !steelDone && (cls==1 || cls==2 || cls==5)) {
            const bool bars=(kk[47]>0 && kk[47]*2<F.dh) || (kk[51]>0 && kk[51]*2<Hd.dh);
            const auto& blade=cfg.material->j[3];
            const bool search=squared(xyz(blade.f)-xyz(blade.h))>.005f*.005f && !cH.fg && !bars &&
                              tz>1.8f && (!cH.ok || cH.tz>1.8f) && (!cF.ok || cF.tz>1.8f);
            const bool missing=search || (stale && cH.ok && !cH.fg && cH.err<=.35f && cH.tz>.20f && cH.tz<1.2f &&
                               tz>1.8f && !bars && (cls==5 || (cF.ok && cF.tz>1.8f)));
            const bool colorOnly=cls==2 && cF.ok && cF.sz<=1.65f && cF.err<2.1f && cF.tz>.20f && cF.tz<1.2f;
            f2 coord;float depth,weight;
            if((missing || colorOnly) && slideSteel(k,F,Hd,cfg,cF,cH,t,missing,coord,depth,weight,search,cls==5 && !localFill && !reveal)) {
                const f3 ownColor=Hd.s->c.sample(coord);
                col=missing?ownColor:lerp3(col,ownColor,weight);
                if(missing)tz=depth;
                ++st.relit;
                if(trace){sourceMask=missing?2:3;chosen[1]=coord;}
            }
        }
        // A displaced world hit can leave a one-pixel break on a moving
        // facet even when the old ray is classed as valid. Retry when its
        // error exceeds the minimum blade displacement and the current
        // ray is exact. Keep measured near depth on either side.
        if(light && !cfg.handsStill && !fromAttachment && !cF.fg && !steelDone && !cH.fg &&
           !((kk[47]>0 && kk[47]*2<F.dh) || (kk[51]>0 && kk[51]*2<Hd.dh))) {
            const bool primary=((cls==1 || cls==2) && !stale && cF.ok && cF.err<=.2f && cH.ok && cH.tz>1.8f && cH.err>1.5f) ||
                (cls==2 && cF.ok && ((!cH.ok && cH.err>1.f) || (stale && cH.ok && cH.tz>.31f))) ||
                (!cF.ok && cF.err>3.f && cF.tz>1.8f &&
                 ((cls==6 && !cH.ok && cH.err>1.f && cH.tz>1.8f && tz>1.8f) ||
                  (cls==1 && cH.ok && cH.err<=.2f && tz>.35f && tz<1.2f)));
            bool extended=!primary && ((!cF.ok && cF.err>.75f && (cls==5 || cls==6 || cls==1)) ||
                    (cls==6 && !cH.ok && cH.err>1.f && cF.tz>1.8f && tz>1.8f));
            const bool far=(extended || cF.tz>1.8f) && tz>1.8f;
            const bool blind=far && !cH.ok;
            const float limit=far?(cH.ok?cH.tz:tz):((extended || cls==1)?tz:cF.tz);
            bool measured=primary && (far || (cls==1 && (sourceBits(Hd,cH.su)&48u)==16u));
            if(primary && !measured && cF.tz>.35f && cF.tz<1.2f && cF.err<2.5f) {
                const u32 mark=sourceBits(F,cF.su);
                measured=(mark&(cH.ok?48u:56u))==16u;
                extended=!measured && (mark&48u)==16u;
            }
            f2 coord;float depth;f3 ownColor;
            if((measured || extended) && sweepSteel(k,F,Hd,cfg,t,col,far,blind,cF.tz>=1.e5f,limit,coord,depth,ownColor,extended)) {
                col=ownColor;
                if(far)tz=depth;
                ++st.relit;
                if(trace){sourceMask=2;chosen[1]=coord;}
            }
        }
        if(actor && cls==0 && cF.ok && cF.fg && cF.err<=.35f && cF.tz>4.f && cF.tz<16.f &&
           !(k.k[51]>0 && k.k[51]*2<Hd.dh && std::min(t.y,1.f-t.y)*Hd.dh<
             k.k[51]+(k.k[51]*F.dh>k.k[47]*Hd.dh?3.f:1.f)) &&
           stillActor(F,cF.su,cF.sz) && stillActor(Hd,t,cF.tz)) {
            col=Hd.s->c.sample(t);++st.relit;
            if(trace){sourceMask=2;chosen[1]=t;}
        }
        if(light && cls==4 && cfg.handsStill && cF.ok && cF.fg) {
            f2 corrected;float weight;
            if(armorRay(k,F,Hd,*cfg.material,t,cF,cH,true,corrected,weight)) {
                col=armorColor(k,F,Hd,cF.su,cH.su,corrected,col,Hd.s->c.sample(corrected));
                ++st.relit;
                if(trace){sourceMask=2;chosen[1]=corrected;}
            } else if(!stale && quietSleeve(k,F,Hd,*cfg.material,t,cF,cH,corrected,weight)) {
                const f3 change=Hd.s->c.sample(corrected)-col;
                const float peak=std::max({fabsf(change.x),fabsf(change.y),fabsf(change.z)});
                const f3 shift=change*(weight*((4.f/255.f)/std::max(4.f/255.f,peak)));
                const f3 y={54,183,19};
                const float a=dot3(col-F.s->c.sample(cF.su),y)*(255.f/256.f);
                const float b=a+dot3(shift,y)*(255.f/256.f);
                const float v=sat(.5f+(fabsf(a)-fabsf(b))*.625f);
                col=col+shift*(v*v*(3.f-2.f*v));
                ++st.relit;
                if(trace){sourceMask=2;chosen[1]=corrected;}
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
        // Only an empty ray or a distant donor behind two failed foreground hits.
        if(checkSheet && ((cls==7 && tz>=1e29f) || cls==5)) {
            f2 uv{};float z;int used=0;
            if(noSource && nearGap(k,F,Hd,cfg,t,uv,z)) {
                col=Hd.s->c.sample(uv);tz=z;cls=4;
                if(trace){sourceMask=2;chosen[1]=uv;}
            } else if(clippedSheet(k,F,Hd,cfg,t,col,z,chosen[0],chosen[1],used,cH.ok,cls==5)) {
                tz=z;cls=4;
                if(trace)sourceMask=used;
            }
        }
        if(motion.valid>0 && tz>.35f && (cls==1 || cls==2 || cls==5 || cls==6)) {
            f2 uv{};float z=0;
            if(carriedGrip(k,F,Hd,motion,t,cF,cH,stale,cls,tz,uv,z)) {
                col=Hd.s->c.sample(uv);tz=z;cls=1;
                if(trace){sourceMask=2;chosen[1]=uv;}
            }
        }
        if((cls==5 || cls==6) && !stale && !localFill && !reveal && !fringe && !noSource &&
           light && !cfg.handsStill && cfg.ownership==12u && k.prm2(3)>0 &&
           !(kk[47]>0 && kk[47]*2<F.dh) && !(kk[51]>0 && kk[51]*2<Hd.dh)) {
            f2 uv;
            if(movingCuff(k,F,Hd,*cfg.material,cF,cH,t,tz,uv,col)) {
                ++st.relit;
                if(trace){sourceMask=3;chosen[1]=uv;}
            }
        }
        if(cls==2 && own && stale && cH.ok && !cH.fg && cH.tz>.13f && cH.tz<.70f &&
           tz>cH.tz+.247f && tz<1.e29f) {
            f2 uv;float measured;
            if(lowHilt(k,F,Hd,cfg,t,cF,cH,true,uv,measured)) {
                const f3 old=Hd.s->c.sample(uv);
                const f3 now=decision(k,col),prior=decision(k,old);
                const float weight=lowCoverage(tz,measured,cH.tz,prior-now);
                if(tz>measured+.25f && solidHilt(k,F,Hd,cfg,t,uv,measured)) {
                    col=old;tz=measured;cls=1;
                    if(trace){sourceMask=2;chosen[1]=uv;}
                } else if(weight>0 && squared(xyz(cfg.material->j[3].h)-xyz(cfg.material->j[3].f))>=2.25e-6f) {
                    col=decisionLerp(k,col,old,weight,now,prior);
                    if(trace){sourceMask|=2;chosen[1]=uv;}
                }
            }
        }
        if(cls==2 && stale && !mvB && !fringe && !effectOwn &&
           actorLuma(k,F,Hd,cF,cH,col))++st.relit;
        o.c[3 * i] = col.x; o.c[3 * i + 1] = col.y; o.c[3 * i + 2] = col.z; o.d[i] = tz < 1e29f ? sat(dPw / tz) : 0.0f; o.src[i] = (uint8_t)cls; st.cls[cls]++;
        if (trace) probe->samples.push_back({x, y, cls, sourceMask, cF, cH, {chosen[0], chosen[1]}, stale, freshNearer, visibility});
    }
}
}   // namespace afwseed

// mvfix.h - 0.22.61 AFW: DLSS motion vectors of moving things made two renders long (dlss_afw_motion_fix).
//
// Owner (u0260 videos): "AFW still has heavy object wobbling ... awful ghosting that REALLY needs to be fixed, especially around the hands.
// in general it feels like some objects have a double image" / "ghosting might not be limited to the hands" / "the body jittering wasnt
// totally fixed".
//
// Why: each eye has its own DLSS history, and under AFW an eye renders every SECOND tick, so its history is two ticks old. The engine is
// given this eye's own camera of two ticks ago (dlss_eye_chain), so the camera part of every motion vector spans two ticks. But under AFW every
// tick is simulated (0.22.54), so anything that moves in the world - Jin's body and arms while he walks or runs, your hands, the katana, a kunai,
// the enemies - gets its "previous" pose from ONE tick ago (the skin palette is rebuilt every tick, docs/RENDER_PLAN.md). Its vectors point
// half way back: DLSS takes its history from the wrong place - a trailing second copy (the double image), smear, and objects that seem to
// wobble against the still world. Alternate-eye without AFW never had this: its right tick is a frozen copy, so the object motion spans the
// same two ticks as the camera's.
//
// The fix is UEVR's (PureDark's AFW plugin, CorrectMotionVectors / FixUEObjectMotion, ObjectMotionScale 2, FixUEObjMotionRange 3 m;
// docs/research/afw-research.md 3): the camera part of each vector is computed from the depth exactly as the game's velocity pass does
// (AA_Velocity 0x614720: the camera's +0x400..+0x42C, three float4 applied to (u, v, depth, 1) - Cam_TemporalUpdate 0x808EF0 builds them from
// the +0x2C0 reprojection), the rest is the object's own motion, and that part is doubled - only nearer than dlss_afw_motion_range_m and when
// longer than dlss_afw_motion_min_px. Run on the game's command list right after the velocity pass (where the depth layer copies the depth),
// into the mod's own vector image, which DLSS is given instead of the game's when it evaluates this eye (the game's is untouched). The depth is
// copied first into the mod's own R32 image: the game's is a typed D32_FLOAT_S8X24 resource no shader view can be made of (0.22.61a sim run).
//
// Fail closed: it is used only after the static world checks out - away from you (beyond the range) the game's vectors must equal the camera
// motion computed here (within 0.25 px) for at least half of the sampled pixels; until then (and if that fails later) DLSS gets the game's own.
namespace mvfix {
// ---------------- the math (the shader below does the same per pixel; tested in stMvFix) ----------------
// c = the velocity pass's 12 floats: prev u x w, prev v x w and w, each dot((u, v, depth, 1), c[4k .. 4k+3]). (u, v) = the pixel centre in
// [0, 1], v down; depth reversed-Z (0 = infinitely far). Gives this - previous in u / v (the game's sign: DLSS is told MV.Scale = -size)
static inline bool camMotion(const float *c, float u, float v, float d, float &mx, float &my) {
    const float w = c[8] * u + c[9] * v + c[10] * d + c[11];
    if (!(fabsf(w) > 1e-6f)) { mx = my = 0.0f; return false; }
    mx = u - (c[0] * u + c[1] * v + c[2] * d + c[3]) / w; my = v - (c[4] * u + c[5] * v + c[6] * d + c[7]) / w; return true; }
enum { C_FAR = 0, C_SMALL = 1, C_FIXED = 2, C_BAD = 3 };
// one pixel: mv = the engine's vector; object part = mv - camera motion; nearer than the range (depth > dNear) and longer than minPx render
// pixels -> mv + extra x object part (extra 1: the object's one tick made two)
static inline int fixPixel(const float *c, float W, float H, float u, float v, float d, float mvx, float mvy, float dNear, float minPx, float extra, float &ox, float &oy) {
    ox = mvx; oy = mvy; float cx, cy; if (!camMotion(c, u, v, d, cx, cy)) return C_BAD;
    if (!(d > dNear)) return C_FAR;
    const float jx = mvx - cx, jy = mvy - cy, px = sqrtf(jx * W * jx * W + jy * H * jy * H);
    if (!(px > minPx)) return C_SMALL;
    ox = mvx + extra * jx; oy = mvy + extra * jy; return C_FIXED; }
// Cam_TemporalUpdate's last step (0x808EF0, the tail): the 4 x 4 reprojection r (+0x2C0, rows) taken from (u, v, depth, 1) through the
// uv -> clip map in front and the clip -> uv map behind, as the three float4 of +0x400 (only the self-test builds them; the game does)
static inline void rep400From2C0(const float *r, float *c) {
    float m[4][4]; for (int k = 0; k < 4; k++) { m[0][k] = 2.0f * r[k]; m[1][k] = -2.0f * r[4 + k]; m[2][k] = r[8 + k]; m[3][k] = -r[k] + r[4 + k] + r[12 + k]; }
    for (int i = 0; i < 4; i++) { c[i] = 0.5f * m[i][0] + 0.5f * m[i][3]; c[4 + i] = -0.5f * m[i][1] + 0.5f * m[i][3]; c[8 + i] = m[i][3]; } }
// the self-check: far samples (beyond the range) whose vector is the camera motion within 0.25 px, read back from the GPU
struct Gate { int state = 0; u32 reads = 0; u64 nFar = 0, nOk = 0; u64 wFar = 0, wOk = 0; u32 wReads = 0, offReads = 0; };   // 0 measuring, 1 on, -1 refused (measured again after 1800 passes)
static inline int gateStep(Gate &g, u32 fa, u32 ok) {   // one readback -> 0 no change, 1 switched on, 2 suspended, 3 refused, 4 measuring again
    // 0.22.65 (review: a refusal was for the whole session - a few seconds of wind-blown grass or a cutscene switched the fix off until a restart): refused,
    // it measures again after 1800 passes (about half a minute)
    if (g.state < 0) { if (++g.offReads >= 1800) { g.state = 0; g.reads = 0; g.nFar = g.nOk = 0; g.offReads = 0; return 4; } return 0; }
    if (g.state == 0) { g.reads++; g.nFar += fa; g.nOk += ok;
        if (g.reads >= 30 && g.nFar >= 3000 && g.nOk * 2 >= g.nFar) { g.state = 1; g.wFar = g.wOk = 0; g.wReads = 0; return 1; }
        if (g.reads >= 600) { g.state = -1; return 3; }
        return 0; }
    g.wReads++; g.wFar += fa; g.wOk += ok;
    if (g.wReads >= 90) { const bool bad = g.wFar >= 3000 && g.wOk * 10 < g.wFar * 3; g.wReads = 0; g.wFar = g.wOk = 0;
        if (bad) { g.state = 0; g.reads = 0; g.nFar = g.nOk = 0; return 2; } }
    return 0; }

// 0.22.74 AER (docs/DLSS_AER_WARNINGS.md W1, measured on the simulator: alternate-eye, head and hands still, the right (frozen) tick's vectors on Jin's
// hands / body are ~186 render px off this eye's camera motion - about the eye offset at arm's length; the left tick's are right): what the frozen tick
// writes for moving things is not this eye's motion. Each vector = the camera part from THIS eye's own previous camera (kOwn) + the object part:
//  left (simulated) tick: the engine's own object part (its vector - its own camera part kEng) - with dlss_eye_chain 1 kOwn == kEng, nothing changes;
//  right (frozen) tick: the LEFT tick's object part at the same point (one sim step - what the right eye's history spans; never doubled), found through
//  kLR (this eye now -> the left eye at the same moment, the engine's reprojection run with the left camera as "previous") and checked by depth;
//  no match (disoccluded, off screen) -> no object part (the camera part alone).
static inline bool mapUv(const float *k, float u, float v, float d, float &mu, float &mv) { float cx, cy; if (!camMotion(k, u, v, d, cx, cy)) return false; mu = u - cx; mv = v - cy; return true; }
static inline bool aerLeft(const float *kEng, const float *kOwn, float u, float v, float d, float mvx, float mvy, float &ox, float &oy) {
    float ex, ey, wx, wy; ox = mvx; oy = mvy; if (!camMotion(kEng, u, v, d, ex, ey) || !camMotion(kOwn, u, v, d, wx, wy)) return false; ox = wx + (mvx - ex); oy = wy + (mvy - ey); return true; }
// sample(px, py, mvx, mvy, dz): the left tick's vector and depth at that pixel; returns 1 = its object part used, 0 = no match (camera part only), -1 = no camera
template <class S> static inline int aerRight(const float *kOwn, const float *kLR, const float *kPrevEng, float W, float H, float u, float v, float d, S sample, float &ox, float &oy, float leftOverRightNear=1.f) {
    float wx, wy; ox = oy = 0.0f; if (!camMotion(kOwn, u, v, d, wx, wy)) return -1; ox = wx; oy = wy;
    float lu, lv; if (!mapUv(kLR, u, v, d, lu, lv) || !(lu >= 0.0f && lu < 1.0f && lv >= 0.0f && lv < 1.0f)) return 0;
    const float sampleX=lu*W-.5f, sampleY=lv*H-.5f;
    const int x0=(int)floorf(sampleX),y0=(int)floorf(sampleY),nearestX=(int)(lu*W),nearestY=(int)(lv*H);
    const float fx=sampleX-float(x0), fy=sampleY-float(y0);
    // The stored depth is near / view-space Z. The cross-eye projection's W
    // is left Z / right Z. Compare both surfaces in the sampled eye's space.
    const float leftW=kLR[8]*u+kLR[9]*v+kLR[10]*d+kLR[11];
    if(!(leftW>1e-6f) || !(leftOverRightNear>0.f))return 0;
    const float target=d*leftOverRightNear/leftW;
    const float tolerance=.05f*fmaxf(target,1e-6f);
    const float roundoff=8.f*1.1920929e-7f*fmaxf(target,1e-6f);
    auto residual=[&](int x,int y,float &rx,float &ry,float &delta) {
        if(x<0||y<0||x>=(int)W||y>=(int)H)return false;
        float mx,my,z,cx,cy;sample(x,y,mx,my,z);
        delta=z-target;
        if(!(fabsf(delta)<=tolerance) || !camMotion(kPrevEng,(float(x)+.5f)/W,(float(y)+.5f)/H,z,cx,cy))return false;
        rx=mx-cx;ry=my-cy;return std::isfinite(rx)&&std::isfinite(ry);
    };
    float rx=0,ry=0,centerDelta=0;
    const bool center=residual(nearestX,nearestY,rx,ry,centerDelta);
    if(center && fabsf(centerDelta)<=roundoff && fabsf(rx)*W+fabsf(ry)*H<.0625f)return 1;
    struct Tap {float x,y,delta,weight;}; Tap taps[4]{};
    float total=0,sumX=0,sumY=0,sumDepth=0,closest=tolerance;
    float low=tolerance,high=-tolerance;
    for(int j=0;j<2;++j)for(int i=0;i<2;++i){
        const int x=x0+i,y=y0+j;
        const float weight=(i?fx:1.f-fx)*(j?fy:1.f-fy);
        if(weight<=0)continue;
        float dx=rx,dy=ry,delta=centerDelta;
        if(x==nearestX&&y==nearestY){if(!center)continue;}
        else if(!residual(x,y,dx,dy,delta))continue;
        taps[j*2+i]={dx,dy,delta,weight};closest=fminf(closest,fabsf(delta));
        low=fminf(low,delta);high=fmaxf(high,delta);
        sumX+=weight*dx;sumY+=weight*dy;sumDepth+=weight*delta;total+=weight;
    }
    if(total<.25f)return 0;
    // The full footprint can fall on one nearby but different surface where
    // the two views disocclude. Leave the independently valid camera motion.
    if(total>=1.f-1e-6f && (low>roundoff || high<-roundoff) && closest>high-low+roundoff){
        // Smooth curved skin can peak between four source texels. Call this
        // an occlusion only if the depth disagreement measurably shifts the
        // stereo correspondence (the same 1/16-pixel motion precision above).
        const float donorDepth=target+(low>0?low:high);
        const float denom=leftOverRightNear-donorDepth*kLR[10];
        const float w0=kLR[8]*u+kLR[9]*v+kLR[11];
        float du,dv;
        if(denom>1e-6f && mapUv(kLR,u,v,donorDepth*w0/denom,du,dv) &&
            fabsf(du-lu)*W+fabsf(dv-lv)*H>.0625f)return 0;
    }
    // Reversed Z is affine across an opaque triangle in screen space. Preserve
    // its bilinear motion. At a depth break the interpolated Z can land in air
    // while a subset of texels agrees closely with the actual right-eye surface.
    const float error=fabsf(sumDepth/total);
    if(error>4.f*closest+roundoff){
        const float limit=.5f*(error+closest)+roundoff;
        float x=0,y=0,coverage=0;
        for(const Tap &tap:taps)if(fabsf(tap.delta)<=limit){
            x+=tap.weight*tap.x;y+=tap.weight*tap.y;coverage+=tap.weight;
        }
        if(coverage>=.25f){sumX=x;sumY=y;total=coverage;}
    }
    ox=wx+sumX/total;oy=wy+sumY/total;return 1; }

// 0.22.75 AFW (docs/AFW_MASTER_PLAN.md Phase 2, DLSS_STEREO_PLAN 3.3; PureDark's FixUEObjectMotion takes the intermediate frame's velocity): the two ticks of
// object motion this eye's history spans are this tick's (mv - its camera part) + the OTHER eye's previous tick's at the same point - found through kX (this eye
// now -> the other eye one tick ago, the engine's reprojection run with that camera as "previous"), less this tick's object motion, checked by depth (10 %);
// not found -> this tick's doubled (as 0.22.61). Weighted by distance: full to rangeM, none at twice it (afwFade)
static inline float afwFade(float z, float rangeM) { if (!(z > 0.0f) || !(rangeM > 0.0f)) return 0.0f; const float t = (2.0f * rangeM - z) / rangeM; return t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t; }
template <class S> static inline int afwSum(const float *kEng, const float *kX, const float *kPrevEng, float W, float H, float u, float v, float d, float mvx, float mvy, S sample, float &tx, float &ty) {
    float cx, cy; tx = mvx; ty = mvy; if (!camMotion(kEng, u, v, d, cx, cy)) return -1; const float ox = mvx - cx, oy = mvy - cy; tx = 2.0f * ox; ty = 2.0f * oy;   // fallback: doubled
    float lu, lv; if (!mapUv(kX, u, v, d, lu, lv)) return 0; lu -= ox; lv -= oy; if (!(lu >= 0.0f && lu < 1.0f && lv >= 0.0f && lv < 1.0f)) return 0;
    const int px = (int)(lu * W), py = (int)(lv * H); float mx, my, dl; sample(px, py, mx, my, dl); if (!(fabsf(dl - d) <= 0.1f * fmaxf(d, 1e-6f))) return 0;
    float qx, qy; if (!camMotion(kPrevEng, ((float)px + 0.5f) / W, ((float)py + 0.5f) / H, dl, qx, qy)) return 0;
    tx = ox + (mx - qx); ty = oy + (my - qy); return 1; }   // tx / ty: the object motion over the two ticks

#if !defined(GOTVR_MVFIX_MATH_ONLY) || defined(GOTVR_MVFIX_SHADER_SOURCE)
// ---------------- the GPU pass ----------------
static const char kCs[] =
    "cbuffer K : register(b0) { float4 cu, cv, cw, sz, prm, prm2, ou, ov, ow, su, sv, sw, pu, pv, pw; };\n"   // sz = W, H, 1/W, 1/H; prm = minPx, dNear, extra, apply; prm2.x = stats, .y = mode (0 AFW, 1 AER left, 2 AER right)
    "cbuffer R : register(b1) { float4 iv0, iv1, iv2, iv3, rg; float4 sa[14], sb[14], c0[14], c1[14], c2[14]; };\n"   // 0.22.77 rigidmv.h: inverse VP rows, (n, dMin, on, -), segments, their reprojections
    "Texture2D<float2> MV : register(t0); Texture2D<float> DZ : register(t1); Texture2D<float2> MVP : register(t2); Texture2D<float> DZP : register(t3);\n"
    "RWTexture2D<float2> O : register(u0); RWBuffer<uint> ST : register(u1); RWTexture2D<uint> Z : register(u2); RWTexture2D<unorm float> B : register(u3);\n"
    "float2 camK(float4 a, float4 b, float4 c, float2 uv, float d, out bool ok) { float4 p = float4(uv, d, 1.0); float w = dot(p, c); ok = abs(w) > 1e-6;\n"
    "  return ok ? uv - float2(dot(p, a), dot(p, b)) / w : float2(0, 0); }\n"
    "float2 camAt(float2 uv, float d, out bool ok) { return camK(cu, cv, cw, uv, d, ok); }\n"
    "bool aerResidual(int2 p,float depth,float tol,out float2 residual,out float delta){residual=0;delta=0;if(any(p<0)||any(p>=int2(sz.xy))||(rg.w>0 && (p.y<rg.w || p.y>=sz.y-rg.w)))return false;\n"
    "  float z=DZP.Load(int3(p,0));delta=z-depth;if(!(abs(delta)<=tol))return false;bool ok;float2 cam=camK(pu,pv,pw,(float2(p)+.5)*sz.zw,z,ok);\n"
    "  if(!ok)return false;residual=MVP.Load(int3(p,0))-cam;return all(isfinite(residual));}\n"
    "[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {\n"
    "  if (id.x >= (uint)sz.x || id.y >= (uint)sz.y) return;\n"
    "  float2 mv = MV.Load(int3(id.xy, 0)); float d = DZ.Load(int3(id.xy, 0)); float2 uv = (float2(id.xy) + 0.5) * sz.zw;\n"
    "  if(rg.w>0 && (id.y<rg.w || id.y>=sz.y-rg.w)){O[id.xy]=mv;return;}\n"
    "  bool ok; float2 cam = camAt(uv, d, ok);\n"
    "  float2 obj = mv - cam; float px = length(obj * sz.xy); bool inR = d > prm.y;\n"
    "  bool fx = ok && inR && px > prm.x; float2 outv = (fx && prm.w > 0.5) ? mv + obj * prm.z : mv; int match = -1; float opx = px; bool ofx = fx;\n"
    "  if (prm2.y > 2.5) { float zz = d > 1e-9 ? prm2.z / d : 1e30; float wf = saturate((2.0 * prm2.w - zz) / max(prm2.w, 1e-3)); float2 ob2 = obj * 2.0; match = 0; bool ok3;\n"
    "    float2 lx = uv - camK(su, sv, sw, uv, d, ok3) - obj;\n"
    "    if (ok3 && lx.x >= 0.0 && lx.x < 1.0 && lx.y >= 0.0 && lx.y < 1.0) { int2 pl = int2(lx * sz.xy); float dl = DZP.Load(int3(pl, 0));\n"
    "      if (abs(dl - d) <= 0.1 * max(d, 1e-6)) { bool ok4; float2 cl = camK(pu, pv, pw, (float2(pl) + 0.5) * sz.zw, dl, ok4); if (ok4) { ob2 = obj + (MVP.Load(int3(pl, 0)) - cl); match = 1; } } }\n"
    "    opx = length(ob2 * sz.xy); ofx = ok && wf > 0.0 && opx > prm.x; outv = (ofx && prm.w > 0.5) ? mv + (ob2 - obj) * wf : mv; }\n"
    "  else if (prm2.y > 0.5) { bool ok2; float2 own = camK(ou, ov, ow, uv, d, ok2); float2 ob = obj;\n"
    "    if (prm2.y > 1.5) { ob = 0; match = 0; bool ok3; float2 lu = uv - camK(su, sv, sw, uv, d, ok3);\n"
    "      float leftW=dot(float4(uv,d,1),sw);\n"
    "      if(ok3 && leftW>1e-6 && all(lu>=0) && all(lu<1)){float2 at=lu*sz.xy;int2 n=int2(at);float2 nc;float nd;\n"
    "        float target=d*(prm.z>0?prm.z:1)/leftW,tol=.05*max(target,1e-6),roundoff=9.5367432e-7*max(target,1e-6);\n"
    "        bool center=aerResidual(n,target,tol,nc,nd);\n"
    "        [branch] if(center && abs(nd)<=roundoff && dot(abs(nc)*sz.xy,float2(1,1))<.0625)match=1;\n"
    "        else {float2 atCenter=at-.5;int2 first=int2(floor(atCenter));float2 fracAt=frac(atCenter),sum=0;\n"
    "          float4 taps[4];float total=0,sumDepth=0,closest=tol,low=tol,high=-tol;\n"
    "          [unroll] for(int j=0;j<2;++j){[unroll] for(int i=0;i<2;++i){int2 p=first+int2(i,j);float wt=(i?fracAt.x:1-fracAt.x)*(j?fracAt.y:1-fracAt.y);\n"
    "            int tap=j*2+i;taps[tap]=0;if(wt<=0)continue;float2 residual=nc;float delta=nd;\n"
    "            if(all(p==n)){if(!center)continue;}else if(!aerResidual(p,target,tol,residual,delta))continue;\n"
    "            taps[tap]=float4(residual,delta,wt);sum+=residual*wt;sumDepth+=delta*wt;closest=min(closest,abs(delta));\n"
    "            low=min(low,delta);high=max(high,delta);total+=wt;}}\n"
    "          bool hidden=false;\n"
    "          [branch] if(total>=1-1e-6 && (low>roundoff || high<-roundoff) && closest>high-low+roundoff){\n"
    "            float zd=target+(low>0?low:high),den=(prm.z>0?prm.z:1)-zd*sw.z;\n"
    "            if(den>1e-6){float rd=zd*(dot(uv,sw.xy)+sw.w)/den;bool valid;\n"
    "              float2 donor=uv-camK(su,sv,sw,uv,rd,valid);hidden=valid&&dot(abs(donor-lu)*sz.xy,float2(1,1))>.0625;}}\n"
    "          if(total>=.25 && !hidden){float err=abs(sumDepth/total);\n"
    "            [branch] if(err>4*closest+roundoff){float lim=.5*(err+closest)+roundoff;float2 s=0;float coverage=0;\n"
    "              [unroll] for(int tap=0;tap<4;++tap){float4 t=taps[tap];if(abs(t.z)<=lim){s+=t.xy*t.w;coverage+=t.w;}}\n"
    "              if(coverage>=.25){sum=s;total=coverage;}}\n"
    "            ob=sum/total;match=1;}} }}\n"
    "    outv = (ok2 && prm.w > 0.5) ? own + ob : mv; opx = length(ob * sz.xy); ofx = ok && inR && opx > prm.x; }\n"
    // 0.22.77 (docs/AFW_REVIEW_0_22_76.md 1, rigidmv.h): a pixel nearer than rg.y inside an arm / hand capsule moves with its joint - this eye's own
    // previous camera, the joint's previous world matrix: the exact vector, whatever the game wrote (its hands moved as if fixed in the world while walking)
    "  bool rig = false; if (rg.z > 0.5 && d > rg.y) { float4 q4 = (2.0 * uv.x - 1.0) * iv0 + (1.0 - 2.0 * uv.y) * iv1 + d * iv2 + iv3;\n"
    "    if (abs(q4.w) > 1e-12) { float3 q = q4.xyz / q4.w; int bi = -1; float bk = 1.0;\n"
    "      [loop] for (int s = 0; s < (int)rg.x; s++) { float3 a = sa[s].xyz, ab = sb[s].xyz - a, ap = q - a; float L = dot(ab, ab); float t = L > 1e-12 ? saturate(dot(ap, ab) / L) : 0.0; float k = length(ap - ab * t) / max(sa[s].w, 1e-6); if (k < bk) { bk = k; bi = s; } }\n"
    "      if (bi >= 0) { bool okr; float2 rm = camK(c0[bi], c1[bi], c2[bi], uv, d, okr); if (okr) { rig = true; if (prm.w > 0.5) outv = rm; obj = rm - cam; } } } }\n"
    "  O[id.xy] = outv;\n"
    // 0.22.75 (docs/AFW_MASTER_PLAN.md Phase 3.1): the published depth's bit 4 = this texel moves on its own (this tick's object part over the dead-band) - the
    // host's warp never takes this eye's older image for it (prm2.x 3 = write it; bits 0-3 are the transparency cover)
    "  if (prm2.x > 2.5) { uint zb = Z[id.xy]; Z[id.xy] = (zb & ~16u) | ((ok && length(obj * sz.xy) > prm.x) ? 16u : 0u); }\n"
    // statistics on one pixel in 16 x 16: the far ones (static world, mostly): how many match the camera motion; the near ones: how many move (the object part
    // DLSS is given: AFW the game's, AER the one used); AER right: how many found their point in the left tick
    "  if (prm2.x > 0.5 && ((id.x | id.y) & 15u) == 0u) { uint o;\n"
    // 0.22.76 (sim: the near |mv| rose 4 -> 70 px walking only because the range went 3 -> 10 m): the Phase 1 gate's hands - within 1 m (prm2.z = the near plane:
    // reversed-Z d > near / 1 m) - their raw |mv| and the |mv| DLSS is given
    "    if (d > prm2.z) { InterlockedAdd(ST[16], 1u, o); InterlockedAdd(ST[17], (uint)min(length(mv * sz.xy) * 16.0, 4096.0), o); InterlockedAdd(ST[18], (uint)min(length(outv * sz.xy) * 16.0, 4096.0), o); }\n"
    "    if (match == 1) InterlockedAdd(ST[11], 1u, o); else if (match == 0) InterlockedAdd(ST[12], 1u, o);\n"
    "    if (rig) { InterlockedAdd(ST[19], 1u, o); InterlockedAdd(ST[20], (uint)min(length(outv * sz.xy) * 16.0, 4096.0), o); } else if (d > prm2.z) { InterlockedAdd(ST[21], 1u, o); InterlockedAdd(ST[22], (uint)min(length(outv * sz.xy) * 16.0, 4096.0), o); }\n"
    "    if (!ok) InterlockedAdd(ST[7], 1u, o);\n"
    "    else if (!inR) { InterlockedAdd(ST[0], 1u, o); if (px < 0.05) InterlockedAdd(ST[1], 1u, o); if (px < 0.25) InterlockedAdd(ST[2], 1u, o);\n"
    "      if (px < 0.15) InterlockedAdd(ST[8], 1u, o); if (px < 0.6) InterlockedAdd(ST[9], 1u, o); if (px < 1.5) InterlockedAdd(ST[10], 1u, o);\n"
    "      bool okB; float2 camB = camAt(float2(id.xy) * sz.zw, d, okB); if (okB && length((mv - camB) * sz.xy) < 0.25) InterlockedAdd(ST[3], 1u, o); }\n"   // the other pixel-centre convention, for the log
    "    else { InterlockedAdd(ST[4], 1u, o); InterlockedAdd(ST[15], (uint)min(length(mv * sz.xy) * 16.0, 4096.0), o); if (ofx) { InterlockedAdd(ST[5], 1u, o); InterlockedAdd(ST[6], (uint)min(opx * 16.0, 4096.0), o); }\n"
    "      if (fx) { InterlockedAdd(ST[13], 1u, o); InterlockedAdd(ST[14], (uint)min(px * 16.0, 4096.0), o); } } } }\n"
R"HLSL(
// The marker is always computed on native motion. Calibration reads only
// one pixel per 16x16 tile. A verified alternating pair may also produce
// private motion for this DLSS call. Keep engine and host velocity intact.
// A hard turn can place the previous camera plane through the frame.
// The old UV then diverges or flips behind the eye, and fp16 error alone
// can mark half the sky as independently animated. Keep ordinary motion
// entering or leaving the edge even if its previous UV is just outside.
bool markerSurface(float2 uv,float depth,float2 mv) {
  return depth>1e-7 && dot(float4(uv,depth,1),cw)>1e-6 && all(abs(mv)<=1);
}
bool markSupport(int2 at,float center,float2 delta) {
  if(any(at<0) || any(at>=int2(sz.xy)) || at.y<ou.y || at.y>=sz.y-ou.y)return false;
  float z=DZ.Load(int3(at,0));
  if(abs(center-z)>.08*max(center,1e-7))return false;
  float2 uv=(float2(at)+.5)*sz.zw;
  bool ok;float2 cam=camAt(uv,z,ok),mv=MV.Load(int3(at,0));
  float2 other=(mv-cam)*sz.xy;
  return ok && markerSurface(uv,z,mv) && dot(other,delta)>.5*dot(delta,delta);
}
// The camera already refers to the same eye two renders back. Reconstruct
// only the missing object step, using the intervening render as a donor.
// A disocclusion, an invalid view or disagreed motion leaves the native
// vector alone. In particular, never double a vector on a failed lookup.
float2 afwHistory(float2 uv,float z,float2 mv,float2 delta,float motion2,out float coherent) {
    coherent=0;
    float4 pos=float4(uv,z,1);
    float w=dot(pos,sw);
    if(!(w>1e-6 && dot(pos,cw)>1e-6))return mv;
    // The first eye after a pair boundary looks into the preceding
    // pair's raster. Move only the donor lookup, never the returned
    // unjittered motion or the projection used to subtract the camera.
    float2 at=float2(dot(pos,su),dot(pos,sv))/w-delta*sz.zw+ov.xy;
    if(!(all(at>=0) && all(at<1)))return mv;
    float2 atPx=at*sz.xy;
    int2 p=int2(atPx);
    // Screen-space bars can animate every render. Do not import a
    // donor from either border or publish over a newly revealed row.
    if(p.y<ov.z || p.y>=sz.y-ov.z)return mv;
    float target=z*prm2.w/w;
    float tol=.025*target;
    float donor=DZP.Load(int3(p,0));
    bool stepped=false;
    // A moving foreground edge may project between the last covered
    // texel and the sky. Only when the nearest tap is farther away, try
    // the next tap of this footprint. Never step through an occluder.
    [branch] if(donor>=0 && donor<target-tol && motion2>1) {
        float2 off=atPx-(float2(p)+.5);
        float2 mag=abs(off);
        if(max(mag.x,mag.y)<=.25)return mv;
        p+=mag.x>mag.y ? int2(sign(off.x),0) : int2(0,sign(off.y));
        if(p.x<0 || p.x>=int(sz.x) || p.y<ov.z || p.y>=sz.y-ov.z)return mv;
        donor=DZP.Load(int3(p,0));
        stepped=true;
    }
    if(!(abs(donor-target)<=tol))return mv;
    float2 center=(float2(p)+.5)*sz.zw;
    if(!(dot(float4(center,donor,1),pw)>1e-6))return mv;
    bool ok;float2 prev=MVP.Load(int3(p,0))-camK(pu,pv,pw,center,donor,ok);
    float2 error=prev*sz.xy-delta;
    float error2=dot(error,error);
    // The displacements need not be identical (acceleration). Reject
    // unrelated surfaces and fade toward the native vector before cutoff.
    if(!ok || !(error2<.36*motion2))return mv;
    // Occluder-safe 2x2 bilinear blend when the nearest tap is on the surface,
    // avoiding nearest-texel stepping on thin/curved moving geometry.
    [branch] if(!stepped) {
        float2 atCenter=atPx-.5;
        int2 first=int2(floor(atCenter));
        float2 fracAt=frac(atCenter);
        float2 sumPrev=0;float totalW=0;
        [unroll] for(int j=0;j<2;++j) {
            [unroll] for(int i=0;i<2;++i) {
                float wt=(i?fracAt.x:1.0-fracAt.x)*(j?fracAt.y:1.0-fracAt.y);
                if(wt<=0)continue;
                int2 q=first+int2(i,j);
                if(q.x<0 || q.x>=int(sz.x) || q.y<ov.z || q.y>=sz.y-ov.z)continue;
                if(all(q==p)) { sumPrev+=prev*wt; totalW+=wt; continue; }
                float zd=DZP.Load(int3(q,0));
                if(!(abs(zd-target)<=tol))continue;
                float2 qc=(float2(q)+.5)*sz.zw;
                if(!(dot(float4(qc,zd,1),pw)>1e-6))continue;
                bool qok;float2 qprev=MVP.Load(int3(q,0))-camK(pu,pv,pw,qc,zd,qok);
                if(!qok)continue;
                float2 qerr=qprev*sz.xy-delta;
                if(!(dot(qerr,qerr)<.36*motion2))continue;
                sumPrev+=qprev*wt;totalW+=wt;
            }
        }
        if(totalW>1e-4) {
            prev=sumPrev/totalW;
            error=prev*sz.xy-delta;
            error2=dot(error,error);
        }
    }
    float2 full=uv-mv-prev;
    if(!(all(full>=0) && all(full<1) &&
         min(full.y,uv.y)*sz.y>=ov.z && max(full.y,uv.y)*sz.y<sz.y-ov.z))return mv;
    float confidence=saturate((.36-error2/motion2)*5.0);
    coherent=confidence;
    float strength=saturate((sqrt(motion2)-.4)*1.65);
    // A slow actor can move less than a pixel per game tick. Accept
    // the full second step earlier only for strongly agreeing velocities.
    // Blend in between .50 and .75 m to preserve close VR equipment,
    // then fade out over the last quarter of the active range.
    float fraction=2.0*prm2.z/z;
    float weight=saturate(3.0-z*ov.w)*saturate(4.0-4.0*fraction);
    float coherentStep=saturate((.0144-error2/motion2)*125.0);
    strength=lerp(strength,saturate((sqrt(motion2)-.4)*3.4),weight*coherentStep);
    float distance=saturate(2.0-fraction);
    return mv+prev*(confidence*strength*distance);
}
[numthreads(8,8,1)] void mark(uint3 id : SV_DispatchThreadID) {
  bool write=prm2.x>.5;
  int2 p=id.xy*(write?1:16);
  if(any(p>=int2(sz.xy)))return;
  // Readback ticket for this dispatch, including the blank-bar case.
  if(!any(id.xy))ST[2]=(uint)ou.z;
  if(p.y<ou.y || p.y>=sz.y-ou.y) {
    if(write) {
      Z[p]=Z[p] & ~(ou.w>0 ? 48u:16u);
      if(prm.w>.5)O[p]=MV.Load(int3(p,0));
      if(prm.w>1.5)B[p]=0.0;
    }
    return;
  }
  float z=DZ.Load(int3(p,0));
  bool ok;float2 cam=camAt((float2(p)+.5)*sz.zw,z,ok);
  float2 mv=MV.Load(int3(p,0));
  float2 delta=(mv-cam)*sz.xy;
  float d2=dot(delta,delta);
  bool valid=ok && isfinite(d2);
  if(!write || ((p.x|p.y)&15)==0) {
    if(z<=prm.y && valid) {
      InterlockedAdd(ST[0],1u);
      if(d2<.0625)InterlockedAdd(ST[1],1u);
    }
    if(!write)return;
  }
  // Sky remains a valid rotation sample for the separate basis check.
  valid=valid && markerSurface((float2(p)+.5)*sz.zw,z,mv);
  bool moved=valid && d2>prm.x*prm.x;
  // The usual dead band is for two ticks of motion. A one-tick
  // residual above half of that needs a coherent neighboring vector.
  [branch]if(!moved && valid && d2>prm.z*prm.z) {
    moved=markSupport(p+int2(0,-1),z,delta) || markSupport(p+int2(0,1),z,delta) ||
          markSupport(p+int2(-1,0),z,delta) || markSupport(p+int2(1,0),z,delta);
  }
  uint bits=Z[p];
  float coherent=0;
  [branch] if(prm.w>.5) {
    float2 uv=(float2(p)+.5)*sz.zw;
    float2 result=mv;
    bool noTrans=(ou.x<.5 || (bits&15u)==0);
    // Low four depth bits are meaningful only when this render measured
    // transparency. Leave those pixels with the engine's velocity.
    [branch] if(valid && z>prm2.z && d2>prm2.y && noTrans)
      result=afwHistory(uv,z,mv,delta,d2,coherent);
    // Analytical 2-tick rigid vectors for VR arms, hands, torso, legs and held weapons.
    bool rig=false;
    [branch] if(valid && noTrans && rg.z>.5 && z>rg.y) {
      float4 q4=(2.0*uv.x-1.0)*iv0+(1.0-2.0*uv.y)*iv1+z*iv2+iv3;
      if(abs(q4.w)>1e-12) {
        float3 q=q4.xyz/q4.w; int bi=-1; float bk=1.0;
        [loop] for(int s=0;s<(int)rg.x;++s) {
          float3 a=sa[s].xyz, ab=sb[s].xyz-a, ap=q-a;
          float L=dot(ab,ab); float t=L>1e-12 ? saturate(dot(ap,ab)/L) : 0.0;
          float k=length(ap-ab*t)/max(sa[s].w,1e-6);
          if(k<bk) { bk=k; bi=s; }
        }
        if(bi>=0) {
          bool okr; float2 rm=camK(c0[bi],c1[bi],c2[bi],uv,z,okr);
          float2 dest=uv-rm;
          if(okr && all(isfinite(rm)) && all(dest>=0) && all(dest<1) &&
             min(dest.y,uv.y)*sz.y>=ov.z && max(dest.y,uv.y)*sz.y<sz.y-ov.z) {
            result=rm; rig=true;
            float2 rdelta=(rm-cam)*sz.xy;
            if(dot(rdelta,rdelta)>prm.x*prm.x)moved=true;
          }
        }
      }
    }
    O[p]=result;
    [branch] if(prm.w>1.5) {
      float bias=0.0;
      if(valid && !rig && z>prm2.z && d2>prm2.y && noTrans && coherent<.85) {
        float dist=saturate(2.0-2.0*prm2.z/z);
        float speed=saturate((sqrt(d2)-.75)*.4);
        bias=max(bias,speed*(1.0-coherent)*dist*.85);
      }
      if(ou.x>.5 && (bits&15u)!=0) {
        float cov=float(bits&15u)/15.0;
        float moveBoost=saturate((sqrt(d2)-.35)*.65);
        float transWeight=max(moveBoost*.75,saturate((cov-.33)*1.5)*.55);
        bias=max(bias,cov*transWeight);
      }
      B[p]=saturate(bias);
    }
  }
  // Between-eye head and fabric detail can advance an output pixel
  // before motion merits a full visibility rejection. Carry a weaker
  // confidence for color only. It never promotes the full moving bit.
  // Until the hero depth pass, bit 5 has no meaning. Carry the
  // confidence there without changing any geometric depth bit.
  bool fine=ou.w>0 && !moved && d2<=prm.z*prm.z && coherent>.8 &&
      z*1.65>ou.w && z*.68<ou.w && z>prm.y;
  Z[p]=(bits&~(ou.w>0?48u:16u)) | (moved?16u:0u) | (fine?32u:0u);
}
)HLSL";   // ST[13/14]: the game's own object part (AER: before)
#endif
#ifndef GOTVR_MVFIX_MATH_ONLY
typedef HRESULT (WINAPI *FnCompile)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO *, ID3DInclude *, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob **, ID3DBlob **);
typedef HRESULT (WINAPI *FnSerialize)(const D3D12_ROOT_SIGNATURE_DESC *, D3D_ROOT_SIGNATURE_VERSION, ID3DBlob **, ID3DBlob **);
static CRITICAL_SECTION cs; static std::atomic<int> csInit{0}, csReady{0};   // 0.22.65 csReady: set only once the section is initialised (review: a second thread could enter it half-made)
static ID3D12Device *dev = nullptr; static ID3D12RootSignature *rs = nullptr; static ID3D12PipelineState *pso = nullptr; static ID3D12DescriptorHeap *heap = nullptr; static u32 step = 0;
// two vector images (a pass's result waits in one for this eye's evaluate while the next pass may already write the other); their states as recorded
static ID3D12Resource *outT[2] = {}; static D3D12_RESOURCE_STATES outSt[2] = {D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COMMON}; static u32 oW = 0, oH = 0; static DXGI_FORMAT oFmt = DXGI_FORMAT_UNKNOWN;
static ID3D12Resource *biasT[2] = {}; static D3D12_RESOURCE_STATES biasSt[2] = {D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COMMON};
static std::atomic<int> &biasOn = g_mvBias;   // dlss_afw_bias_mask (gotvr.ini)
static ID3D12Resource *zTs[2] = {}; static u32 zW = 0, zH = 0;   // the depth plane, copied (R32, COPY_DEST between passes); 0.22.74 two: this tick's and the one before (AER)
static ID3D12Resource *stB = nullptr, *zeroB = nullptr, *rbB = nullptr, *cbR = nullptr; static u32 *rbP = nullptr; static u8 *cbRP = nullptr;   /* 0.22.77 cbR: the rigid segments per set (1 KB each) */
static bool tried = false, ready = false; static u32 setIdx = 0; static u64 nDisp = 0;
static const u32 kSets = 16, kSlots = 16, kSlotBytes = 128, kPerSet = 8, kNK = 60;
static Gate gate;
static std::atomic<int> &enabled = g_mvFix; static float &rangeM = g_mvRangeM, &minPx = g_mvMinPx;   // gotvr.ini (read at start)
// per second (the DLSSMV/s line)
static std::atomic<u64> nRun{0}, nSwap{0}, nSkipStash{0}, nSkipFmt{0}, nSkipSub{0}, sFar{0}, sOk05{0}, sOk25{0}, sOkB25{0}, sNear{0}, sFixed{0}, sPx16{0}, sBad{0};
// 0.22.74 (docs/DLSS_STEREO_PLAN.md 4.1 / 4.2): measure-only (near.txt "mvmeas 1"): the pass and its statistics run in alternate-eye too and DLSS is
// never given the result there; per eye (which eye each read-back slot came from) and the far pixels' residual in bins (cumulative: < 0.05 / 0.15 /
// 0.25 / 0.6 / 1.5 px) - a median instead of a share
static std::atomic<int> meas{0}; static int slotEye[16];
static std::atomic<u64> eFar[2], eOk25[2], eNear[2], eFixed[2], ePx16[2], eRaw16[2], eHand[2], eHandRaw16[2], eHandOut16[2], eRigid[2], eRigid16[2], eNear1[2], eNear116[2], nRigid{0}, sB15{0}, sB60{0}, sB150{0};   /* 0.22.75 eRaw16: near pixels' |mv| (Phase 1 gate) */
static std::atomic<int> &rigidOn = g_mvRigid;   /* 0.22.77 dlss_rigid_hands */ static std::atomic<int> &sumOn = g_mvSum; static std::atomic<int> &moveBit = g_mvMoveBit;   /* 0.22.75 afw_moving_bit */ static std::atomic<u64> nSum{0}, nSumNoPrev{0};   /* 0.22.75 dlss_afw_motion_sum */
static std::atomic<u64> nAerL{0}, nAerR{0}, nAerNoPrev{0}, nAerNoLR{0}, sMatch{0}, sNoMatch{0}, sGameFixed{0}, sGamePx16{0};
static void barrier(ID3D12GraphicsCommandList *gl, ID3D12Resource *r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b) {
    if (a == b) return; D3D12_RESOURCE_BARRIER br{}; br.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; br.Transition.pResource = r; br.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES; br.Transition.StateBefore = a; br.Transition.StateAfter = b; gl->ResourceBarrier(1, &br); }
static ID3D12Resource *buf(D3D12_HEAP_TYPE ht, UINT64 n, D3D12_RESOURCE_STATES st, D3D12_RESOURCE_FLAGS fl) {
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = ht; D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; d.Width = n; d.Height = 1; d.DepthOrArraySize = 1; d.MipLevels = 1; d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR; d.Flags = fl;
    ID3D12Resource *r = nullptr; return SUCCEEDED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, st, nullptr, IID_PPV_ARGS(&r))) ? r : nullptr; }
static bool init(ID3D12Device *d) {
    if (ready) return true; if (tried) return false; tried = true; dev = d;
    HMODULE dc = LoadLibraryW(L"d3dcompiler_47.dll"); FnCompile comp = dc ? (FnCompile)(void *)GetProcAddress(dc, "D3DCompile") : nullptr;
    HMODULE d12 = GetModuleHandleW(L"d3d12.dll"); FnSerialize ser = d12 ? (FnSerialize)(void *)GetProcAddress(d12, "D3D12SerializeRootSignature") : nullptr;
    if (!comp || !ser) { logf("DLSS AFW motion fix: d3dcompiler_47 / D3D12SerializeRootSignature not found -> off"); return false; }
    ID3DBlob *bl = nullptr, *err = nullptr;
    if (FAILED(comp(kCs, sizeof kCs - 1, "mvfix", nullptr, nullptr, "main", "cs_5_0", 0, 0, &bl, &err))) { logf("DLSS AFW motion fix: shader compile failed (%s) -> off", err ? (const char *)err->GetBufferPointer() : "?"); if (err) err->Release(); return false; }
    if (err) err->Release();
    D3D12_DESCRIPTOR_RANGE rg[2]{}; rg[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; rg[0].NumDescriptors = 4; rg[0].BaseShaderRegister = 0; rg[0].OffsetInDescriptorsFromTableStart = 0;
    rg[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV; rg[1].NumDescriptors = 4; rg[1].BaseShaderRegister = 0; rg[1].OffsetInDescriptorsFromTableStart = 4;
    D3D12_ROOT_PARAMETER rp[3]{}; rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; rp[0].Constants.ShaderRegister = 0; rp[0].Constants.Num32BitValues = kNK; rp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; rp[1].DescriptorTable.NumDescriptorRanges = 2; rp[1].DescriptorTable.pDescriptorRanges = rg; rp[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    rp[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; rp[2].Descriptor.ShaderRegister = 1; rp[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;   /* 0.22.77 rigidmv.h */
    D3D12_ROOT_SIGNATURE_DESC rd{}; rd.NumParameters = 3; rd.pParameters = rp; ID3DBlob *sig = nullptr, *e2 = nullptr;
    if (FAILED(ser(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &e2)) || FAILED(dev->CreateRootSignature(0, sig->GetBufferPointer(), sig->GetBufferSize(), IID_PPV_ARGS(&rs)))) {
        logf("DLSS AFW motion fix: root signature failed (%s) -> off", e2 ? (const char *)e2->GetBufferPointer() : "?"); if (sig) sig->Release(); if (e2) e2->Release(); bl->Release(); rs = nullptr; return false; }
    sig->Release();
    D3D12_COMPUTE_PIPELINE_STATE_DESC cd{}; cd.pRootSignature = rs; cd.CS = {bl->GetBufferPointer(), bl->GetBufferSize()}; const HRESULT hr = dev->CreateComputePipelineState(&cd, IID_PPV_ARGS(&pso)); bl->Release();
    if (FAILED(hr)) { logf("DLSS AFW motion fix: pipeline failed 0x%08lx -> off", (unsigned long)hr); pso = nullptr; return false; }
    D3D12_DESCRIPTOR_HEAP_DESC hd{}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV; hd.NumDescriptors = kSets * kPerSet; hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap)))) { logf("DLSS AFW motion fix: descriptor heap failed -> off"); heap = nullptr; return false; }
    step = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    stB = buf(D3D12_HEAP_TYPE_DEFAULT, 256, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    zeroB = buf(D3D12_HEAP_TYPE_UPLOAD, 256, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_FLAG_NONE);
    rbB = buf(D3D12_HEAP_TYPE_READBACK, kSlots * kSlotBytes, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_FLAG_NONE);
    void *p = nullptr; if (zeroB && SUCCEEDED(zeroB->Map(0, nullptr, &p)) && p) memset(p, 0, 256);
    void *q = nullptr; if (rbB && SUCCEEDED(rbB->Map(0, nullptr, &q)) && q) { rbP = (u32 *)q; memset(rbP, 0, kSlots * kSlotBytes); }
    cbR = buf(D3D12_HEAP_TYPE_UPLOAD, (UINT64)kSets * 2048, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_FLAG_NONE); void *pr = nullptr; if (cbR && SUCCEEDED(cbR->Map(0, nullptr, &pr)) && pr) { cbRP = (u8 *)pr; memset(cbRP, 0, (size_t)kSets * 2048); }
    if (!stB || !zeroB || !p || !rbP || !cbRP) { logf("DLSS AFW motion fix: buffers failed -> off"); return false; }
    ready = true; logf("DLSS AFW motion fix: ready (range %.1f m, min %.2f px; dlss_afw_motion_fix %d)", rangeM, minPx, enabled.load()); return true; }
static DXGI_FORMAT srvOfMv(DXGI_FORMAT f) { return (f == DXGI_FORMAT_R16G16_FLOAT || f == DXGI_FORMAT_R16G16_TYPELESS) ? DXGI_FORMAT_R16G16_FLOAT : (f == DXGI_FORMAT_R32G32_FLOAT || f == DXGI_FORMAT_R32G32_TYPELESS) ? DXGI_FORMAT_R32G32_FLOAT : DXGI_FORMAT_UNKNOWN; }
static bool tex(ID3D12Resource *&t, u32 w, u32 h, DXGI_FORMAT f, D3D12_RESOURCE_FLAGS fl, D3D12_RESOURCE_STATES st) {
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = f; d.SampleDesc.Count = 1; d.Flags = fl;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, st, nullptr, IID_PPV_ARGS(&t)))) { t = nullptr; return false; } return true; }
// A fixed output may receive a new input grid without an options epoch.
// Metadata and calibration can only describe the exact private allocations.
static u64 afwInputGeneration=0;
static bool targets(u32 w, u32 h, DXGI_FORMAT f) {
    if (outT[0] && outT[1] && biasT[0] && biasT[1] && zTs[0] && zTs[1] && oW == w && oH == h && oFmt == f) return true;
    ++afwInputGeneration;
    for (auto &t : outT) if (t) { taa::bury(t); t = nullptr; } for (auto &t : biasT) if (t) { taa::bury(t); t = nullptr; } for (auto &t : zTs) if (t) { taa::bury(t); t = nullptr; }   // never freed while a frame in flight may use it
    outSt[0] = outSt[1] = D3D12_RESOURCE_STATE_COMMON;
    biasSt[0] = biasSt[1] = D3D12_RESOURCE_STATE_COMMON;
    bool ok = tex(outT[0], w, h, f, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COMMON) && tex(outT[1], w, h, f, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COMMON)
           && tex(biasT[0], w, h, DXGI_FORMAT_R8_UNORM, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COMMON) && tex(biasT[1], w, h, DXGI_FORMAT_R8_UNORM, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COMMON)
           && tex(zTs[0], w, h, DXGI_FORMAT_R32_TYPELESS, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST) && tex(zTs[1], w, h, DXGI_FORMAT_R32_TYPELESS, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST);
    if (!ok) { logf("DLSS AFW motion fix: images %ux%u failed -> off", w, h); return false; }
    oW = w; oH = h; oFmt = f; zW = w; zH = h; warmFor(90); logf("DLSS AFW motion fix: vector images %ux%u format %d, depth copy R32", w, h, (int)f); return true; }
static bool gateLive = true;
// 0.22.74 (docs/DLSS_STEREO_PLAN.md 3.5; PureDark's AFW: 30 frames after a pause, a resolution change skips frames): warm-up - after a camera cut / pause /
// flat context (30 evaluates) or a mode / render-size change (90) DLSS gets the game's own vectors and the self-check does not count
static std::atomic<int> warm{0}; static std::atomic<u64> nWarm{0}; static u64 lastBefore = 0;
static std::atomic<int> remeasure{0};   // 0.22.74 the motion vectors' basis changed: a refused self-check measures again
static void warmFor(int f) { int c = warm.load(); while (f > c && !warm.compare_exchange_weak(c, f)) {} }   // 0.22.74 this pass may feed DLSS (AFW + the eye chain); false = measure only
static void readStats() {   // the slot written 8 passes ago (long finished): into the per-second sums and the self-check
    if (nDisp < 8) return; const u32 *s = rbP + ((nDisp - 8) % kSlots) * (kSlotBytes / 4);
    const u32 fa = s[0], ok25 = s[2]; sFar += fa; sOk05 += s[1]; sOk25 += ok25; sOkB25 += s[3]; sNear += s[4]; sFixed += s[5]; sPx16 += s[6]; sBad += s[7];
    sB15 += s[8]; sB60 += s[9]; sB150 += s[10]; sMatch += s[11]; sNoMatch += s[12]; sGameFixed += s[13]; sGamePx16 += s[14]; { const int e = slotEye[(nDisp - 8) % kSlots]; if (e == 0 || e == 1) { eFar[e] += fa; eOk25[e] += ok25; eNear[e] += s[4]; eFixed[e] += s[5]; ePx16[e] += s[6]; eRaw16[e] += s[15]; eHand[e] += s[16]; eHandRaw16[e] += s[17]; eHandOut16[e] += s[18]; eRigid[e] += s[19]; eRigid16[e] += s[20]; eNear1[e] += s[21]; eNear116[e] += s[22]; } }
    if (!gateLive) return;   // 0.22.74 measure-only (alternate-eye): the self-check is the AFW fix's, not stepped here
    if (remeasure.exchange(0) && gate.state < 0) { gate.state = 0; gate.reads = 0; gate.nFar = gate.nOk = 0; gate.offReads = 0; logf("DLSS AFW motion fix: measuring again (the motion vectors' basis changed)"); }
    const int g = gateStep(gate, fa, ok25);
    if (g == 1) logf("DLSS AFW motion fix: ON - away from you the game's vectors are the camera motion computed here (%llu of %llu sampled pixels within 0.25 px over %u passes): DLSS now gets moving things' motion over the two ticks its history spans", (unsigned long long)gate.nOk, (unsigned long long)gate.nFar, gate.reads);
    else if (g == 2) logf("DLSS AFW motion fix: SUSPENDED - the far pixels stopped matching the camera motion (under 30 %% for 90 passes) -> DLSS gets the game's own vectors while it measures again");
    else if (g == 4) logf("DLSS AFW motion fix: measuring again after a refusal");
    else if (g == 3) logf("DLSS AFW motion fix: REFUSED - after 600 passes under half of the far pixels matched the camera motion computed here (%llu of %llu) -> off; DLSS keeps the game's own vectors", (unsigned long long)gate.nOk, (unsigned long long)gate.nFar); }
// right after the game's velocity pass (dep::onVel, render thread, the game's command list): only COPIES there - the depth plane (its record just put
// in COPY_SOURCE by the engine's own transition) into zT and the vectors (put in COPY_SOURCE by the engine's own transition, mvTrans) into mvC. No
// shader work on the game's list there: binding a pipeline, root signature or descriptor heap mid-frame broke the game's own bindings (0.22.61b on
// the simulator: a driver crash 15 ms after the first pass). The pass runs at the evaluate, just before DLSS - which binds its own anyway.
static ID3D12Resource *mvCs[2] = {};
// 0.22.74 one record per copy slot: what the pass needs about the tick that made it (AER uses the slot before this one: the left tick)
struct Slot { float kEng[12], kOwn[12], kLR[12]; bool own = false, lr = false; int eye = -1; int cnt = 0; ID3D12Resource *aerSource = nullptr, *aerDepth = nullptr, *afwSource=nullptr; u32 slEpoch = 0; float rasterUV[2]{}; bool haveRaster=false; unsigned letterboxRows = 0; bool letterboxVerified = false; u64 aerCamera = 0; u32 aerEpoch = 0; u64 aerCut = 0; float nearM = 0.1f; u32 seq = 0; rigid::Set rg; };   /* 0.22.77 rg: the arms' segments (rigidmv.h) */   /* 0.22.75 seq: the depth copy it goes with */
static Slot slot[2]; static int cur = 0; static bool pendCopy = false;
static std::atomic<int> &aerFix = g_mvAer;   // dlss_aer_object_fix
// which pass: 0 AFW / as before, 1 AER left tick whose camera part is not this eye's own, 2 AER right (frozen) tick with the left tick's copy right before it
static int aerMode(bool aerOk, int eye, const Slot &S, const Slot &P) {
    if (!aerOk || !aerFix.load() || S.eye != eye || !S.own) return 0;
    if (eye == 0) return memcmp(S.kOwn, S.kEng, 48) ? 1 : 0;
    if (eye != 1) return 0; if (!S.lr) { nAerNoLR++; return 0; } if (P.eye != 0 || (u32)P.cnt + 1u != (u32)S.cnt) { nAerNoPrev++; return 0; } return 2; }
static_assert(rigid::kSeg == 14 && (5 + 5 * rigid::kSeg) * 16 <= 2048, "0.22.115 the shader's cbuffer R holds 14 segments in a 2 KB set");
// cbuffer R as the shader declares it: iv0..iv3, rg (n, dMin, on), then sa[], sb[], c0[], c1[], c2[] - kSeg float4 each (0.22.115 laid out from kSeg)
static inline void packRigid(const rigid::Set &G, float *R) { memcpy(R, G.iv, 64); R[16] = (float)G.n; R[17] = G.dMin; R[18] = 1.0f; const int K4 = 4 * rigid::kSeg;
    for (int i = 0; i < G.n && i < rigid::kSeg; i++) { memcpy(R + 20 + 4 * i, G.a[i], 16); memcpy(R + 20 + K4 + 4 * i, G.b[i], 16); memcpy(R + 20 + 2 * K4 + 4 * i, G.c[i], 16); memcpy(R + 20 + 3 * K4 + 4 * i, G.c[i] + 4, 16); memcpy(R + 20 + 4 * K4 + 4 * i, G.c[i] + 8, 16); } }
// The native AA velocity dispatch keeps its full texture coordinates. A camera letterbox
// restricts which rows contain motion. The four NDC edges are also used by other projections.
static unsigned aerLetterboxRows(const float *rect, unsigned w, unsigned h, const unsigned *nativeSize, bool afw=false) {
    if (!rect || !nativeSize || nativeSize[0] != w || nativeSize[1] != h || h < 8 ||
        rect[0] != -1.f || rect[2] != 1.f || !(rect[3] > 0.f && rect[3] < 1.f) ||
        !(rect[1] < 0.f && rect[1] > -1.f)) return 0;
    // The native writer normalizes the two pixel edges independently. Compare their
    // integer coverage; centered edges can differ by an ULP after the camera's scaling.
    // Cam's native pixel-rectangle helper rounds the top and bottom separately.
    // Exclude one further row at both boundaries for its texture neighbourhood.
    const unsigned first = (unsigned)((.5f-.5f*rect[3])*h+.5f);
    const unsigned past = (unsigned)((.5f-.5f*rect[1])*h+.5f);
    // A centered animated AFW rectangle can land on an exact half-pixel.
    // The two edges then round in opposite directions. Protect the larger
    // margin on both sides, only for equal NDC extents within roundoff.
    const unsigned last=h-past;
    if(first!=last && (!afw || fabsf(rect[1]+rect[3])>2e-7f ||
                       first+1u<last || last+1u<first))return 0;
    const unsigned rows=1u+(first>last ? first:last);
    return rows * 2u < h ? rows : 0u;
}
static void atVel(ID3D12GraphicsCommandList *gl, ID3D12Resource *mv, ID3D12Resource *dz, const u8 *cam, float nearM, void (*mvTrans)(void *), void *mvTransArg, int eye, int cnt, const float *kOwn, const float *kLR, u32 seqNext = 0, const rigid::Set *rg = nullptr, bool afwSl=false, const float *rasterUV=nullptr) {
    const bool afwCapture=g_afw.load() && g_zPhase.load()<0 && moveBit.load();
    const bool aerCapture = !g_afw.load() && g_zPhase.load() < 0 && aerFix.load() != 0;
    const bool afwScene=afwCapture && afwSl;
    if ((aerCapture || afwScene) && cam && (u64)cam != camA()) return;
    const bool haveInputs = gl && mv && dz && cam && enabled.load();
    if (!haveInputs && (!(aerCapture || afwScene) || !csReady.load())) return;
    if (!csInit.exchange(1)) { InitializeCriticalSection(&cs); csReady = 1; } else while (!csReady.load()) Sleep(0);
    EnterCriticalSection(&cs);
    const u32 captureEpoch = (aerCapture||afwCapture) ? g_renderEpoch.load() : 0;
    const u64 captureCut = (aerCapture||afwCapture) ? c_engineCuts.load() : 0;
    if (aerCapture || afwScene) {
        // A failed replacement for the same capture must not revive the earlier image.
        pendCopy = false;
        if (slot[cur].cnt == cnt && slot[cur].eye == eye) {
            if(afwScene)slot[cur].afwSource=nullptr;
            else slot[cur].aerSource=nullptr;
        }
    }
    do {
        if (!haveInputs) break;
        if (!ready) { ID3D12Device *d = nullptr; if (FAILED(gl->GetDevice(IID_PPV_ARGS(&d))) || !d) break; if (!init(d)) { d->Release(); break; } }
        const D3D12_RESOURCE_DESC md = mv->GetDesc(), zd = dz->GetDesc(); const DXGI_FORMAT mf = srvOfMv(md.Format);
        if (mf == DXGI_FORMAT_UNKNOWN || md.Width != zd.Width || md.Height != zd.Height || md.SampleDesc.Count != 1) {
            nSkipFmt++; static int told = 0; if (told++ < 3) logf("DLSS AFW motion fix: skipped - vectors %llux%u format %d, depth %llux%u format %d", (unsigned long long)md.Width, md.Height, (int)md.Format, (unsigned long long)zd.Width, zd.Height, (int)zd.Format); break; }
        unsigned letterboxRows = 0;
        if (cam[0x6B7]) {
            const auto *rect = (const float *)(cam+0x6A4);
            const auto *nativeSize = (const unsigned *)(g_base+GV_RVA(0x1CC105C));
            // Camera +0x6B7 is also set on every frame of a scripted
            // letterbox. The allocation remains full-sized and the effects
            // do not rebase the eye projection. Restrict the exception to
            // a validated, centered, full-width native color/depth grid.
            letterboxRows = (aerCapture || afwScene) ? aerLetterboxRows(rect,(u32)md.Width,md.Height,nativeSize,afwScene) : 0;
            if (!letterboxRows) { nSkipSub++; break; }
        }
        if (!targets((u32)md.Width, md.Height, mf)) break;
        bool okC = true; for (auto &c : mvCs) if (!c || c->GetDesc().Width != md.Width || c->GetDesc().Height != md.Height || c->GetDesc().Format != md.Format) {
            ++afwInputGeneration;
            if (c) { taa::bury(c); c = nullptr; } slot[0].eye = slot[1].eye = -1; if (!tex(c, (u32)md.Width, md.Height, md.Format, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST)) { logf("DLSS AFW motion fix: vector copy image failed -> off"); okC = false; break; } }
        if (!okC) break;
        cur ^= 1;   // the next slot (the other keeps the tick before)
        { D3D12_TEXTURE_COPY_LOCATION dst{zTs[cur], D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}, src{dz, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}; gl->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr); }   // subresource 0 = the depth plane
        mvTrans(mvTransArg); gl->CopyResource(mvCs[cur], mv);   // the engine's own transition to COPY_SOURCE first (its state tracking stays right)
        Slot &S = slot[cur]; memcpy(S.kEng, cam + 0x400, 48); S.own = kOwn != nullptr; if (kOwn) memcpy(S.kOwn, kOwn, 48); S.lr = kLR != nullptr; if (kLR) memcpy(S.kLR, kLR, 48);
        // Compare the native resource as an identity only. The engine owns its lifetime.
        S.aerSource = aerCapture && readable(cam + 0x7D8, sizeof(int)) && !*(const int *)(cam + 0x7D8) ? mv : nullptr;
        S.letterboxRows = letterboxRows; S.letterboxVerified = false;
        S.haveRaster=afwScene && rasterUV && fabsf(rasterUV[0]*md.Width)<=.51f &&
            fabsf(rasterUV[1]*md.Height)<=.51f;
        if(S.haveRaster)memcpy(S.rasterUV,rasterUV,sizeof S.rasterUV);
        S.afwSource=afwCapture && readable(cam+0x7D8,sizeof(int)) && !*(const int*)(cam+0x7D8) ? mv : nullptr;
        S.aerDepth = (aerCapture||afwCapture) ? dz : nullptr; S.slEpoch=0;
        S.aerCamera = (u64)cam; S.aerEpoch = captureEpoch; S.aerCut = captureCut;
        S.eye = eye; S.cnt = cnt; S.nearM = nearM; S.seq = seqNext; S.rg = rg ? *rg : rigid::Set{}; pendCopy = true;
    } while (0);
    LeaveCriticalSection(&cs); }
// the parameter interface (NVSDK_NGX_Parameter, vtable in reverse overload order): Get(ID3D12Resource**) slot 9, Set(ID3D12Resource*) slot 1
typedef int (*FnGetR)(void *, const char *, ID3D12Resource **); typedef void (*FnSetR)(void *, const char *, ID3D12Resource *);
// Streamline binds D3D12 surfaces via NGX's void* overload, not the typed
// overload used by the game. Always restore through the matching overload.
static bool getImage(void *params, void **vt, const char *key, ID3D12Resource *&image, bool sl) {
    if (!sl) return vt[9] && ((FnGetR)vt[9])(params,key,&image)==1;
    using Get = int (*)(void *,const char *,void **);
    void *p=nullptr;
    if (!vt[8] || ((Get)vt[8])(params,key,&p)!=1) return false;
    image=static_cast<ID3D12Resource *>(p);
    return true;
}
static void setImage(void *params, void **vt, const char *key, ID3D12Resource *image, bool sl) {
    if (!sl) ((FnSetR)vt[1])(params,key,image);
    else {
        using Set = void (*)(void *,const char *,void *);
        ((Set)vt[0])(params,key,static_cast<void *>(image));
    }
}
static void setMotion(void *params, void **vt, ID3D12Resource *image, bool sl) {
    setImage(params,vt,"MotionVectors",image,sl);
}
// Only the main full-grid evaluation can use the cinematic exception.
static bool fullEvaluation(void *params, void **vt, ID3D12Resource *capturedDepth, unsigned w, unsigned h, bool sl, bool afw=false) {
    using GetU = int (*)(void *,const char *,unsigned *);
    auto number = [&](const char *name,unsigned expected) {
        unsigned value=~0u;
        const bool present=((GetU)vt[12])(params,name,&value)==1;
        // Streamline may omit full-view defaults. For AFW the measured
        // depth and color resources must still match the entire grid.
        return afw && !present ? true : present && value==expected;
    };
    ID3D12Resource *depth=nullptr, *color=nullptr;
    if (!vt[12] || !getImage(params,vt,"Depth",depth,sl) || !depth || depth!=capturedDepth ||
        !getImage(params,vt,"Color",color,sl) || !color) return false;
    const auto grid=color->GetDesc();
    return grid.Width==w && grid.Height==h &&
        number("DLSS.Render.Subrect.Dimensions.Width",w) && number("DLSS.Render.Subrect.Dimensions.Height",h) &&
        number("DLSS.Input.Color.Subrect.Base.X",0) && number("DLSS.Input.Color.Subrect.Base.Y",0) &&
        number("DLSS.Input.MV.Subrect.Base.X",0) && number("DLSS.Input.MV.Subrect.Base.Y",0) &&
        number("DLSS.Input.Depth.Subrect.Base.X",0) && number("DLSS.Input.Depth.Subrect.Base.Y",0);
}
// just before DLSS evaluates this eye (its command list): the pass over this frame's copies; DLSS pointed at the result when on. Returns the game's
// vectors to put back after the evaluate (null = nothing changed)
// mode: 0 AFW (applyOk = AFW with the eye chain), 1 AER left, 2 AER right (aerOk: alternate-eye without AFW, dlss_aer_object_fix), 3 AFW summed (0.22.75)
static std::atomic<u64> moveSeq{UINT64_MAX}; static std::atomic<u64> nMoveBit{0}; static std::atomic<u64> fineSeq{UINT64_MAX}; static ID3D12Resource *dummyZ = nullptr;   // 0.22.75 the depth copy (dep::seq) whose bit 4 was written
// Only the AFW Streamline path uses this pipeline. It consumes private copies
// already made at AA_Velocity. No engine or NGX surface is ever written.
static ID3D12PipelineState *markerPso=nullptr;
static bool markerInit() {
    if(markerPso)return true;
    static bool attempted=false;
    if(attempted)return false;
    attempted=true;
    HMODULE dc=GetModuleHandleW(L"d3dcompiler_47.dll");
    auto compile=dc?(FnCompile)(void*)GetProcAddress(dc,"D3DCompile"):nullptr;
    if(!compile)return false;
    ID3DBlob *bl=nullptr,*err=nullptr;
    if(FAILED(compile(kCs,sizeof kCs-1,"afw_marker",nullptr,nullptr,"mark","cs_5_0",0,0,&bl,&err))) {
        logf("AFW marker: shader refused (%s)",err?(const char*)err->GetBufferPointer():"unknown");
        if(err)err->Release();
        return false;
    }
    if(err)err->Release();
    D3D12_COMPUTE_PIPELINE_STATE_DESC desc{};desc.pRootSignature=rs;
    desc.CS={bl->GetBufferPointer(),bl->GetBufferSize()};
    auto hr=dev->CreateComputePipelineState(&desc,IID_PPV_ARGS(&markerPso));
    bl->Release();
    if(FAILED(hr)){logf("AFW marker: pipeline unavailable (0x%08lx)",(unsigned long)hr);return false;}
    return true;
}
static Gate markerGate;
static u64 markerPasses=0,markerWrites=0,markerCut=0,markerBegin=0;
static u32 markerEpoch=0,markerSL=0;
static u64 markerGrid=0;
// Calibration usually takes 30 passes plus the readback delay. On a
// single camera cut, recalibrate in four strong new passes if the device,
// camera, eye chain and grid are unchanged. Never reuse old samples or
// old motion. A mismatch falls through to the normal validation.
struct AfwCutCheck {
    u64 camera=0;
    u32 width=0,height=0,frame=0;
    int eye=-1;
    bool pending=false;
    void begin(bool eligible,const Slot& s,u32 w,u32 h) {
        pending=eligible && s.aerCamera && camera==s.aerCamera && width==w && height==h;
        camera=s.aerCamera;width=w;height=h;eye=-1;
    }
    void tick(const Slot& s,u32 w,u32 h) {
        if(!pending)return;
        if(s.aerCamera!=camera || width!=w || height!=h || !s.lr ||
           memcmp(s.kEng,s.kOwn,sizeof s.kOwn) ||
           (eye>=0 && (eye==s.eye || frame+1u!=(u32)s.cnt)))pending=false;
        eye=s.eye;frame=(u32)s.cnt;
    }
    int sample(Gate& gate,u32 fa,u32 ok,bool fresh) {
        if(!fresh){pending=false;return 0;}
        int change=gateStep(gate,fa,ok);
        if(!pending)return change;
        if(change || fa<1000 || ok>fa || u64(ok)*5<u64(fa)*4)pending=false;
        if(!pending || gate.reads<4)return change;
        pending=false;
        gate.state=1;gate.wFar=gate.wOk=0;gate.wReads=0;
        return 1;
    }
};
static AfwCutCheck cutCheck;
static u32 markerTicket(u64 pass){return 1u+(u32)(pass&0x7fffffu);}
// The API receives non-jittered current-minus-previous UV, converted by
// Streamline to a pixel scale of -width, -height for NGX. A converted,
// packed or otherwise different input cannot be safely reconstructed here.
static bool afwNativeBasis(void *params,void **vt,u32 w,u32 h) {
    if(!vt[0] || !readable(vt,15*sizeof(void*)) || !vt[14])return false;
    using GetF=int(*)(void*,const char*,float*);
    const auto get=(GetF)vt[14];
    float x=0,y=0;
    return get(params,"MV.Scale.X",&x)==1 && get(params,"MV.Scale.Y",&y)==1 &&
           x==-float(w) && y==-float(h);
}
// Record successes separately from the marker gate. The two most recent
// previous NGX evaluations must both describe this alternating history.
struct AfwEvalTick {
    u32 sequence=0,generation=0;
    unsigned rows=0;
    int eye=-1;
    bool follows(u32 seq,u32 epoch,int e)const {
        return generation==epoch && sequence+1u==seq && eye==1-e;
    }
};
static thread_local AfwEvalTick afwLast[2]{};
static thread_local unsigned afwActiveRows=0;
static void afwEvaluated(u32 sequence,u32 generation,int eye,bool ok) {
    afwLast[1]=afwLast[0];
    afwLast[0]=ok ? AfwEvalTick{sequence,generation,afwActiveRows,eye} : AfwEvalTick{};
}
static void markStreamline(void *cmd,void *params,int eye,ID3D12Resource *z,u32 w,u32 h,u32 sequence,u32 generation,
                           ID3D12Resource **saved=nullptr,bool cover=false,ID3D12Resource **biasSaved=nullptr,bool *biasBound=nullptr) {
    if(!cmd || !z || !generation || (unsigned)eye>1 || !enabled.load() || !moveBit.load() || !g_afw.load() ||
       !params || !readable(params,sizeof(void*)) || !csReady.load()) return;
    void **vt=*(void***)params;
    if(!vt || !readable(vt,13*sizeof(void*)) || !vt[8] || !vt[12])return;
    EnterCriticalSection(&cs);
    do {
        const Slot& s=slot[cur];
        if(!ready || !pendCopy || !s.afwSource || !s.own || s.eye!=eye || s.seq!=sequence ||
           (u32)s.cnt!=frameCtr() || s.aerEpoch!=g_renderEpoch.load() || s.aerCut!=c_engineCuts.load() ||
           s.aerCamera!=camA() || w!=oW || h!=oH || !w || !h)break;
        ID3D12Resource *motion=nullptr;
        if(!getImage(params,vt,"MotionVectors",motion,true) || motion!=s.afwSource) {
            static int noted=0;
            if(noted++<2)logf("AFW marker: different motion input, skipping this evaluation");
            break;
        }
        auto desc=z->GetDesc();
        if(desc.Format!=DXGI_FORMAT_R32_TYPELESS || desc.Width!=w || desc.Height!=h ||
           !(desc.Flags&D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS) || !markerInit())break;
        pendCopy=false;
        const bool newGrid=markerGrid!=afwInputGeneration || cutCheck.camera!=s.aerCamera;
        if(newGrid || generation!=markerSL || markerEpoch!=s.aerEpoch || markerCut!=s.aerCut) {
            markerGrid=afwInputGeneration;
            cutCheck.begin(!newGrid && generation==markerSL && markerEpoch==s.aerEpoch &&
                markerGate.state==1 && markerCut+1==s.aerCut,s,w,h);
            markerSL=generation; markerEpoch=s.aerEpoch; markerCut=s.aerCut;
            markerBegin=markerPasses; markerGate={};
        }
        // The first 96 bytes of each readback slot belong to the original
        // vector pass. Use independent indices in the unused tail so these
        // samples can never be read by the original vector pass.
        cutCheck.tick(s,w,h);
        static_assert(kSlotBytes>=108,"independent AFW marker samples");
        if(markerPasses-markerBegin>=8) {
            const u32* sample=rbP+((markerPasses-8)%kSlots)*(kSlotBytes/4)+24;
            const bool fresh=sample[2]==markerTicket(markerPasses-8);
            int changed=cutCheck.sample(markerGate,sample[0],sample[1],fresh);
            if(changed)logf("AFW marker: validation %d after %u passes, %llu/%llu background samples",
                changed,markerGate.reads,(unsigned long long)markerGate.nOk,(unsigned long long)markerGate.nFar);
        }
        const bool write=markerGate.state==1;
        const Slot& p=slot[cur^1];
        afwActiveRows=s.letterboxRows;
        bool basis=saved && enabled.load()==1 && sumOn.load() && s.lr &&
            !memcmp(s.kEng,s.kOwn,48) && s.nearM>.0001f && s.nearM<10.f && afwNativeBasis(params,vt,w,h);
        slot[cur].slEpoch=basis ? generation : 0;
        const bool sum=basis && write && p.afwSource && p.slEpoch==generation && p.eye==1-eye &&
            (u32)p.cnt+1u==(u32)s.cnt && p.seq+1u==sequence && p.aerCamera==s.aerCamera &&
            p.aerEpoch==s.aerEpoch && p.aerCut==s.aerCut && p.letterboxRows==afwLast[0].rows &&
            afwLast[0].follows(sequence,generation,eye) && afwLast[1].follows(sequence-1u,generation,1-eye);
        ID3D12Resource *existingBias=nullptr;
        const bool hasBias=sum && biasSaved && biasBound &&
            getImage(params,vt,"DLSS.Input.Bias.Current.Color.Mask",existingBias,true) && existingBias;
        const bool wantBias=sum && biasOn.load() && biasSaved && biasBound && biasT[eye] && !hasBias;
        auto *gl=static_cast<ID3D12GraphicsCommandList*>(cmd);
        const u32 set=(setIdx++%kSets)*kPerSet;
        auto at=[&](u32 i){auto handle=heap->GetCPUDescriptorHandleForHeapStart();handle.ptr+=(SIZE_T)(set+i)*step;return handle;};
        D3D12_SHADER_RESOURCE_VIEW_DESC sv{};sv.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;
        sv.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;sv.Texture2D.MipLevels=1;
        sv.Format=oFmt;dev->CreateShaderResourceView(mvCs[cur],&sv,at(0));dev->CreateShaderResourceView(sum?mvCs[cur^1]:nullptr,&sv,at(2));
        sv.Format=DXGI_FORMAT_R32_FLOAT;dev->CreateShaderResourceView(zTs[cur],&sv,at(1));dev->CreateShaderResourceView(sum?zTs[cur^1]:nullptr,&sv,at(3));
        D3D12_UNORDERED_ACCESS_VIEW_DESC uv{};uv.ViewDimension=D3D12_UAV_DIMENSION_TEXTURE2D;
        ID3D12Resource* output=sum ? outT[eye] : nullptr;
        uv.Format=oFmt;dev->CreateUnorderedAccessView(output,nullptr,&uv,at(4));
        uv.Format=DXGI_FORMAT_R8_UNORM;dev->CreateUnorderedAccessView(wantBias?biasT[eye]:nullptr,nullptr,&uv,at(7));
        uv.Format=DXGI_FORMAT_R32_UINT;dev->CreateUnorderedAccessView(write?z:nullptr,nullptr,&uv,at(6));
        uv.ViewDimension=D3D12_UAV_DIMENSION_BUFFER;uv.Buffer.NumElements=3;
        dev->CreateUnorderedAccessView(stB,nullptr,&uv,at(5));
        float k[kNK]{};
        memcpy(k,s.kEng,sizeof s.kEng);
        k[12]=(float)w;k[13]=(float)h;k[14]=1.f/w;k[15]=1.f/h;
        k[16]=minPx>0.f?minPx:2.5f*h/2160.f;
        k[17]=rangeM>.01f?s.nearM/rangeM:1e30f;
        k[18]=minPx>0.f?minPx:.5f*k[16];k[20]=write?1.f:0.f;
        k[25]=(float)s.letterboxRows;
        k[26]=(float)markerTicket(markerPasses);
        // ou.w is local to the marker shader. Require the validated
        // alternating history and never override an explicit threshold.
        k[27]=sum && cover && minPx<=0.f ? s.nearM : 0.f;
        {
            float *R=(float*)(cbRP+(size_t)(set/kPerSet)*2048);
            memset(R,0,(5+5*rigid::kSeg)*16);
            if(sum && rigidOn.load() && s.rg.ok && s.rg.n>0 && s.rg.n<=rigid::kSeg) {
                packRigid(s.rg,R);
                nRigid++;
            }
            R[19]=(float)s.letterboxRows;
        }
        if(sum) {
            k[19]=wantBias?2.f:1.f;k[21]=fmaxf(.16f,minPx*minPx);k[22]=.5f*k[17];
            k[23]=p.nearM/s.nearM;k[24]=cover?1.f:0.f;
            // Intersection of this eye's current and previous picture
            // with the intervening eye. All three are validated full grids.
            k[30]=fmaxf(k[25],fmaxf((float)p.letterboxRows,(float)afwLast[1].rows));
            if(s.haveRaster && p.haveRaster) {
                k[28]=p.rasterUV[0]-s.rasterUV[0];
                k[29]=p.rasterUV[1]-s.rasterUV[1];
            }
            k[31]=1.5f/s.nearM; // z * ov.w = 1.5 m / view-space distance
            memcpy(k+36,s.kLR,48);memcpy(k+48,p.kEng,48);
            barrier(gl,mvCs[cur^1],D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            barrier(gl,zTs[cur^1],D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            barrier(gl,output,outSt[eye],D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            if(wantBias)barrier(gl,biasT[eye],biasSt[eye],D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        }
        barrier(gl,mvCs[cur],D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        barrier(gl,zTs[cur],D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        barrier(gl,stB,D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_COPY_DEST);
        gl->CopyBufferRegion(stB,0,zeroB,0,8);
        barrier(gl,stB,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        if(write)barrier(gl,z,D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        ID3D12DescriptorHeap* hs[]{heap};
        gl->SetDescriptorHeaps(1,hs);gl->SetComputeRootSignature(rs);gl->SetPipelineState(markerPso);
        auto gpu=heap->GetGPUDescriptorHandleForHeapStart();gpu.ptr+=(UINT64)set*step;
        gl->SetComputeRoot32BitConstants(0,sum?kNK:28,k,0);gl->SetComputeRootDescriptorTable(1,gpu);
        gl->SetComputeRootConstantBufferView(2,cbR->GetGPUVirtualAddress()+(UINT64)(set/kPerSet)*2048);
        const u32 tile=write?8:128;
        gl->Dispatch((w+tile-1)/tile,(h+tile-1)/tile,1);
        if(write) {
            barrier(gl,z,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COMMON);
            fineSeq=k[27]>0.f ? u64(sequence) : UINT64_MAX;
            moveSeq=sequence;
            if(s.letterboxRows) {
                static unsigned noted[2]{};
                if(noted[eye]<2 && (sum || !noted[eye])) {
                    ++noted[eye];
                    logf("AFW cinematic guides: eye %d frame %u protected rows %u/%u history %d",
                         eye,(u32)s.cnt,s.letterboxRows,h,sum);
                }
            }
            if(++markerWrites==1)logf("AFW marker: writing native motion at %ux%u",w,h);
        }
        if(sum) {
            barrier(gl,mvCs[cur^1],D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_DEST);
            barrier(gl,zTs[cur^1],D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_DEST);
            barrier(gl,output,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            outSt[eye]=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
            setMotion(params,vt,output,true);
            ID3D12Resource* check=nullptr;
            if(getImage(params,vt,"MotionVectors",check,true) && check==output) {
                *saved=motion;
                static unsigned announced[2]{};
                if(!announced[eye]++)
                    logf("AFW SL motion: validated two-tick object history %ux%u eye %d, frame %u",w,h,eye,(u32)s.cnt);
            } else setMotion(params,vt,motion,true);
            if(wantBias) {
                const D3D12_RESOURCE_STATES biasRead=gl->GetType()==D3D12_COMMAND_LIST_TYPE_DIRECT
                    ? (D3D12_RESOURCE_STATES)(D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE|D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE)
                    : D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
                barrier(gl,biasT[eye],D3D12_RESOURCE_STATE_UNORDERED_ACCESS,biasRead);
                biasSt[eye]=biasRead;
                setImage(params,vt,"DLSS.Input.Bias.Current.Color.Mask",biasT[eye],true);
                ID3D12Resource* checkBias=nullptr;
                if(getImage(params,vt,"DLSS.Input.Bias.Current.Color.Mask",checkBias,true) && checkBias==biasT[eye]) {
                    *biasSaved=existingBias;
                    *biasBound=true;
                    static unsigned announcedBias[2]{};
                    if(!announcedBias[eye]++)
                        logf("AFW SL bias: disocclusion/transparency current-color mask %ux%u eye %d",w,h,eye);
                } else setImage(params,vt,"DLSS.Input.Bias.Current.Color.Mask",existingBias,true);
            }
        }
        barrier(gl,mvCs[cur],D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_DEST);
        barrier(gl,zTs[cur],D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_DEST);
        barrier(gl,stB,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COPY_SOURCE);
        gl->CopyBufferRegion(rbB,(markerPasses%kSlots)*kSlotBytes+96,stB,0,12);
        barrier(gl,stB,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_COMMON);
        ++markerPasses;
    }while(false);
    LeaveCriticalSection(&cs);
}
static ID3D12Resource *before(void *cmd, void *params, int eye, bool applyOk, bool aerOk, ID3D12Resource *zPub = nullptr, u32 zW2 = 0, u32 zH2 = 0, u32 slEpoch = 0) {
    const bool sl = slEpoch!=0;
    if (!cmd || !params || !csReady.load() || !readable(params, 8)) return nullptr; void **vt = *(void ***)params; if (!vt || !readable(vt, 16 * 8)) return nullptr;
    if (sl && (applyOk || !aerOk || (eye!=0 && eye!=1) || !vt[0] || !vt[8] || !vt[12])) return nullptr;
    ID3D12GraphicsCommandList *gl = (ID3D12GraphicsCommandList *)cmd; EnterCriticalSection(&cs); ID3D12Resource *ret = nullptr;
    do {
        if (!ready || !pendCopy || !mvCs[cur] || !zTs[cur]) { nSkipStash++; break; }
        Slot &S = slot[cur]; const Slot &P = slot[cur ^ 1];
        if (!aerOk && S.letterboxRows) {pendCopy=false;break;} // no alternate direct NGX subrect
        if (aerOk) {
            if (!S.aerSource || (u32)S.cnt != frameCtr() || S.aerCamera != camA() ||
                S.aerEpoch != g_renderEpoch.load() || S.aerCut != c_engineCuts.load()) {
                pendCopy = false; nSkipStash++; break;
            }
            if (S.eye != eye) { nSkipStash++; break; }
        } else pendCopy = false;
        ID3D12Resource *mv = nullptr; if (!getImage(params,vt,"MotionVectors",mv,sl) || !mv) { nSkipFmt++; break; }
        if (aerOk) {
            // An unrelated evaluation may arrive first. Keep this copy for its owner.
            if (mv != S.aerSource) { nSkipStash++; break; }
            const bool grid = (!sl && !S.letterboxRows) || fullEvaluation(params,vt,S.aerDepth,oW,oH,sl);
            if (sl) {
                // Only an evaluated, matching left can donate to Streamline.
                // A switch of preset/resolution or a reset invalidates this pair.
                unsigned reset=0;
                using GetU = int (*)(void *,const char *,unsigned *);
                if (!grid || (((GetU)vt[12])(params,"Reset",&reset)==1 && reset)) {
                    nSkipStash++; break;
                }
                if (eye==1 && P.slEpoch!=slEpoch) { nAerNoPrev++; pendCopy=false; break; }
                S.slEpoch=slEpoch;
                // Keep the known-good left (including the engine's current
                // per-eye velocity swap) untouched. Its native copy is the donor.
                if (eye==0 && !S.letterboxRows) { pendCopy=false; break; }
            }
            if (S.letterboxRows) {
                const bool pair = eye==0 || (P.letterboxVerified && P.letterboxRows==S.letterboxRows &&
                    P.eye==0 && (u32)P.cnt+1u==(u32)S.cnt && S.own && S.lr);
                static unsigned seen[2][3]{};
                const unsigned status=!grid ? 0u : !pair ? 1u : 2u;
                if (seen[eye][status]++<2)
                    logf("DLSS AER cinematic grid: eye %d frame %u edge rows %u/%u native inputs %d matching preceding left %d",
                        eye,(u32)S.cnt,S.letterboxRows,oH,grid,pair);
                if (!grid) break;   // a different NGX evaluation may run on the same command list
                S.letterboxVerified=true;
                if (eye==0 || !pair) { pendCopy=false; break; }   // the native left eye supplies the donor unchanged
            } else if (eye==1 && P.letterboxRows) { pendCopy=false; break; }
            pendCopy = false;
            if (eye == 1 && (!P.aerSource || !P.own || P.aerCamera != S.aerCamera ||
                            P.aerEpoch != S.aerEpoch || P.aerCut != S.aerCut)) {
                nAerNoPrev++; break;
            }
        }
        const D3D12_RESOURCE_DESC md = mv->GetDesc(); if (md.Width != oW || md.Height != oH || srvOfMv(md.Format) != oFmt) { nSkipFmt++; break; }
        const int oi = (int)(nDisp & 1); ID3D12Resource *ot = outT[oi];   // alternate: the GPU runs this after the previous evaluate (recorded before it)
        const u32 set = (setIdx++ % kSets) * kPerSet;
        D3D12_CPU_DESCRIPTOR_HANDLE h0 = heap->GetCPUDescriptorHandleForHeapStart(); h0.ptr += (SIZE_T)set * step; auto at = [&](u32 i) { D3D12_CPU_DESCRIPTOR_HANDLE h = h0; h.ptr += (SIZE_T)i * step; return h; };
        D3D12_SHADER_RESOURCE_VIEW_DESC sv{}; sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; sv.Texture2D.MipLevels = 1;
        sv.Format = oFmt; dev->CreateShaderResourceView(mvCs[cur], &sv, at(0)); dev->CreateShaderResourceView(mvCs[cur ^ 1], &sv, at(2)); sv.Format = DXGI_FORMAT_R32_FLOAT; dev->CreateShaderResourceView(zTs[cur], &sv, at(1)); dev->CreateShaderResourceView(zTs[cur ^ 1], &sv, at(3));
        D3D12_UNORDERED_ACCESS_VIEW_DESC uv{}; uv.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D; uv.Format = oFmt; dev->CreateUnorderedAccessView(ot, nullptr, &uv, at(4));
        D3D12_UNORDERED_ACCESS_VIEW_DESC ub{}; ub.ViewDimension = D3D12_UAV_DIMENSION_BUFFER; ub.Format = DXGI_FORMAT_R32_UINT; ub.Buffer.NumElements = 24; dev->CreateUnorderedAccessView(stB, nullptr, &ub, at(5));
        if (!dummyZ) tex(dummyZ, 1, 1, DXGI_FORMAT_R32_UINT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        const bool zOk = zPub && zW2 == oW && zH2 == oH; { D3D12_UNORDERED_ACCESS_VIEW_DESC uz{}; uz.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D; uz.Format = DXGI_FORMAT_R32_UINT; if (zOk || dummyZ) dev->CreateUnorderedAccessView(zOk ? zPub : dummyZ, nullptr, &uz, at(6)); }
        { D3D12_UNORDERED_ACCESS_VIEW_DESC ubias{}; ubias.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D; ubias.Format = DXGI_FORMAT_R8_UNORM; dev->CreateUnorderedAccessView(nullptr, nullptr, &ubias, at(7)); }
        { const u64 t = GetTickCount64(); if (lastBefore && t - lastBefore > 500) warmFor(30); lastBefore = t; }   // a pause / loading / menu
        const bool warming = warm.load() > 0; if (warming) { warm--; nWarm++; }
        // 0.22.74 AER: the left tick only where its camera part differs from this eye's own (dlss_eye_chain 0); the right tick needs the left tick's copy (the
        // slot before, the counter one back) and this tick's left-eye reprojection
        int mode = aerMode(aerOk, eye, S, P);
        if (!mode && applyOk && sumOn.load() && S.eye == eye && S.lr && (eye == 0 || eye == 1)) { if (P.eye == 1 - eye && P.cnt == S.cnt - 1) mode = 3; else nSumNoPrev++; }
        if (mode == 3) nSum++;
        const bool apply = mode ? (!warming && aerFix.load() == 1 && gate.state == 1) : (applyOk && !warming && enabled.load() == 1 && gate.state == 1);
        if (mode == 1) nAerL++; else if (mode == 2) nAerR++;
        float k[kNK]; memset(k, 0, sizeof k); memcpy(k, S.kEng, 48); memcpy(k + 24, S.kOwn, 48); memcpy(k + 36, S.kLR, 48); memcpy(k + 48, P.kEng, 48); const float pendNear = S.nearM;
        k[12] = (float)oW; k[13] = (float)oH; k[14] = 1.0f / (float)oW; k[15] = 1.0f / (float)oH;
        const float nm = pendNear > 0.001f ? pendNear : 0.1f; k[16] = minPx; k[17] = rangeM > 0.01f ? nm / rangeM : 1e30f; k[18] = 1.0f; k[19] = apply ? 1.0f : 0.0f; k[20] = 1.0f; k[21] = (float)mode;
        if(mode==2 && P.nearM>0.f && S.nearM>0.f)k[18]=P.nearM/S.nearM;
        const bool mb = zOk && applyOk && moveBit.load() && (mode == 0 || mode == 3) && !warming && gate.state == 1; if (mb) { k[20] = 3.0f; nMoveBit++; }   // 0.22.75 AFW: the moving bit for the warp
        k[22] = nm; k[23] = rangeM;   // 0.22.75 the distance fade (mode 3): full to rangeM, none at twice it
        if (!(minPx > 0.0f)) k[16] = 2.5f * (float)oH / 2160.0f;   // 0.22.75 dlss_afw_motion_min_px 0 = the plan's dead-band, 2.5 px at 2160
        for (int q = 0; q < 2; q++) { barrier(gl, zTs[q], D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE); barrier(gl, mvCs[q], D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE); }
        barrier(gl, stB, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_DEST); gl->CopyBufferRegion(stB, 0, zeroB, 0, 96);
        barrier(gl, stB, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_UNORDERED_ACCESS); barrier(gl, ot, outSt[oi], D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        ID3D12DescriptorHeap *hs[1] = {heap}; gl->SetDescriptorHeaps(1, hs); gl->SetComputeRootSignature(rs); gl->SetPipelineState(pso);
        { float *R = (float *)(cbRP + (size_t)(set / kPerSet) * 2048); memset(R, 0, (5 + 5 * rigid::kSeg) * 16); const rigid::Set &G = S.rg; const bool ron = rigidOn.load() && G.ok && S.eye == eye && G.n > 0 && G.n <= rigid::kSeg;   // 0.22.77 rigidmv.h
          if (ron) { packRigid(G, R); nRigid++; } R[19]=(float)S.letterboxRows; }
        gl->SetComputeRoot32BitConstants(0, kNK, k, 0); gl->SetComputeRootConstantBufferView(2, cbR->GetGPUVirtualAddress() + (UINT64)(set / kPerSet) * 2048); D3D12_GPU_DESCRIPTOR_HANDLE g0 = heap->GetGPUDescriptorHandleForHeapStart(); g0.ptr += (UINT64)set * step; gl->SetComputeRootDescriptorTable(1, g0);
        if (mb) barrier(gl, zPub, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        gl->Dispatch(((u32)oW + 7) / 8, (oH + 7) / 8, 1);
        if (mb) { barrier(gl, zPub, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COMMON); moveSeq = S.seq; }
        barrier(gl, stB, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE); barrier(gl, ot, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE); outSt[oi] = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
        for (int q = 0; q < 2; q++) { barrier(gl, zTs[q], D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST); barrier(gl, mvCs[q], D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST); }
        gl->CopyBufferRegion(rbB, (nDisp % kSlots) * kSlotBytes, stB, 0, 96); barrier(gl, stB, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_COMMON);
        slotEye[nDisp % kSlots] = eye; nDisp++; nRun++; gateLive = (applyOk || (aerOk && aerFix.load())) && !warming; readStats();
        if (apply) { setMotion(params,vt,ot,sl); ID3D12Resource *chk = nullptr;
            if (getImage(params,vt,"MotionVectors",chk,sl) && chk == ot) { ret = mv; nSwap++; } else setMotion(params,vt,mv,sl); }
    } while (0);
    LeaveCriticalSection(&cs); return ret; }
// after the evaluate: the game's vectors back on its parameters
static void after(void *params, ID3D12Resource *orig, bool sl=false) {
    if (orig && params) setMotion(params,*(void ***)params,orig,sl);
}
static void afterBias(void *params, ID3D12Resource *orig, bool sl=false) {
    if (params) setImage(params,*(void ***)params,"DLSS.Input.Bias.Current.Color.Mask",orig,sl);
}
#endif
} // namespace mvfix

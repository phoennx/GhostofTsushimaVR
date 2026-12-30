// N-AFW-2 resolve 3 (afw_resolve 3): the guide's seed maps + decision ladder - HLSL, appended to xrafw.h kSrc. CPU mirror: afwseed.h (keep in step).
// Seed pass (seedvs / seedps): one source's depth as a mesh (a vertex every 2 depth texels, two triangles per cell, one row per instance) forward into a
// half-size map; the depth test (LESS) on the key (fg in the near half); out: source uv, target distance, flags (1 ok, 2 sheet, 4 fg).
// which bit 13: the source (0 = A, DA / a camera; 1 = B, DS / b camera); bits 11 / 12: A / B carry the drawn hero mask (bit 5), else the 0.6 m band.
// Compose (ps3): per pixel the two seeds refined, the edge rescue, the ladder; a pixel where the splat map holds the hero layer is resolve 1's.
R"HLSL(
// Use the same display signal for decision thresholds on either HDR
// route. The sign only chooses the final target. Raw texture values
// and any unmixed selections remain native.
bool afwPQ() {
#ifdef AFW_R3_SDR
  return false;
#else
  return abs(aR0.w)>=40.;
#endif
}
float3 afwDecision(float3 raw) {
  [branch] if(!afwPQ())return raw;
  float3 v=eyeHDR(float4(raw,1.),abs(aR0.w)).rgb;
  return v<=.0031308 ? 12.92*v : 1.055*pow(v,1./2.4)-.055;
}
float3 afwDecisionPack(float3 color) {
  [branch] if(!afwPQ())return color;
  float3 v=lin(saturate(color));
  float3 a=v<=.8?v:.8-.2*log(max((1.-v)*5.,1.e-6));
  float3 n=float3(dot(a,float3(.62740944,.32926025,.04327189)),
                  dot(a,float3(.06912484,.91954861,.01132077)),
                  dot(a,float3(.01642336,.08804785,.89561671)));
  float3 x=pow(saturate(n*(abs(aR0.w)/10000.)),.1593017578125);
  return pow((.8359375+18.8515625*x)/(1.+18.6875*x),78.84375);
}
float3 afwDecisionLerp(float3 a,float3 b,float w,float3 codeA,float3 codeB) {
  [branch] if(!afwPQ())return lerp(a,b,w);
  [branch] if(w<=0. || all(a==b))return a;
  [branch] if(w>=1.)return b;
  float3 base=lerp(a,b,w);
  float3 correction=afwDecisionPack(lerp(codeA,codeB,w))-base;
  // Rec.709 clips saturated highlights and wide-gamut colors. Keep
  // native PQ continuous at both endpoints, even for clipped channels.
  float3 d=abs(a-b),v=abs(correction);
  float bound=max(max(d.x,d.y),d.z);
  float3 lo=min(codeA,codeB),hi=max(codeA,codeB);
  float clipped=min(min(lo.r,lo.g),lo.b)<=0. || max(max(hi.r,hi.g),hi.b)>=.999 ? 1. : 0.;
  float limit=min(w,1.-w)*lerp(min(1.5,3.5*bound),min(.8,2.*bound),clipped);
  return base+correction*saturate(limit/max(max(v.x,v.y),max(v.z,1.e-8)));
}
float3 afwDecisionLerp(float3 a,float3 b,float w) {
  return afwDecisionLerp(a,b,w,afwDecision(a),afwDecision(b));
}

// Only ps3 for the default two-mask, no-native-layer policy is compiled
// with this define. Seed shaders and live alternatives keep dynamic flags.
#ifdef AFW_R3_DEFAULT
#define which ((which & 2047u) | 0x083c1800u)
#define R3_LAYER false
#else
#define R3_LAYER (hprm.x > 0.5)
#endif
static const float R3_BAND = 0.6, R3_TOLMUL = 1.5, R3_STALE = 0.015, R3_NEARMISS = 6.0, R3_SHEET = 9.0; static const int R3_GRID = 2, R3_REFINE = 3;
Texture2D<float4> SA3 : register(t9); Texture2D<float4> SB3 : register(t10);
bool r3enabled(uint bit) { return (which & bit)==0u; }
bool r3src() { return (which & 8192u) != 0u; }
int r3g() { return (which & 65536u) != 0u ? 2 : (which & 16384u) != 0u ? 4 : 2; }   // 0.18.69 R3-8 step 4: the seed grid (afw_r3_grid 2 = the guide's, 4); 0.18.74 owner B: 3 = mixed (the fine pass 2)
int2 r3dsz(bool b) { return b ? int2(sz2.zw) : int2(sz2.xy); }
// Depth and its bit fields are on the jittered raster. Seeds, rays and
// resolved color use the unjittered projection. Each source carries its own
// signed offset in UV with Y down. Missing calibration is exactly zero.
float2 r3J(bool b) { return b ? float2(bR1.w,bR2.w) : float2(aR1.w,aR2.w); }
float2 r3gridUV(bool b,float2 uv) { return (uv+r3J(b))*float2(r3dsz(b)); }
int2 r3texel(bool b,float2 uv) { return int2(floor(r3gridUV(b,uv))); }
float2 r3center(bool b,int2 p) { return (float2(p)+0.5)/float2(r3dsz(b))-r3J(b); }
float r3d(bool b, int2 t) { int2 m = r3dsz(b) - 1; t = clamp(t, int2(0, 0), m); return b ? DS.Load(int3(t, 0)) : DA.Load(int3(t, 0)); }
// These gathers only contribute extrema and a bitwise OR over a block
// that includes its center. Slide a 2x2 group in from the edge: repeated
// valid texels leave the reductions unchanged. Never sample allocation padding.
float2 r3inverseExtent(bool b) {
  uint w,h;if(b)DS.GetDimensions(w,h);else DA.GetDimensions(w,h);
  return 1.0/float2(w,h);
}
float4 r3depthGather(bool b,int2 p,float2 inverseExtent) {
  int2 dsz=r3dsz(b);
  float2 uv=float2(clamp(p,int2(0,0),dsz-1))*inverseExtent;
  return b?DS.Gather(S0,uv):DA.Gather(S0,uv);
}
float r3max4(float4 v) { return max(max(v.x,v.y),max(v.z,v.w)); }
float r3min4(float4 v) { return min(min(v.x,v.y),min(v.z,v.w)); }
float r3z(bool b, int2 t) { float d = r3d(b, t); return d > 1e-7 ? (b ? bP.w : aP.w) / d : 1e30; }
bool r3fg(bool b, int2 t) { bool hero = b ? (which & 4096u) != 0u : (which & 2048u) != 0u; float d = r3d(b, t); if (hero) return (asuint(d) & 32u) != 0u; return r3z(b, t) < R3_BAND; }
// 0.18.61 R3-3 (guide 4.7 / 9.7 run 25): the held eye's foreground moved rigidly with the nearer grip within reach (layer absent: tp[12..31] / hprm2.xyz -
// q0 hP, a0 hR0.xyz, reach hR0.w, b0 hR1.xyz, mask hR1.w, q1 hR2, a1 hT.xyz, b1 hprm2.xyz). Mirror: afwseed.h gripMove
// Only the measured SDR SM6 resolve variants use the additional
// branch hints. Keep SM5, HDR and diagnostic programs unchanged.
#if defined(AFW_R3_SDR) && defined(__SHADER_TARGET_MAJOR) && defined(AFW_R3_NO_QUIET) && !defined(AFW_R3_UNGRIPPED)
#define AFW_R3_SDR_COMMON 1
#endif
// Ownership bit 8 requires both motion guides. The separate full
// motion class remains available for the fine-motion tests.
#if (defined(AFW_R3_SDR_COMMON) && (defined(AFW_R3_NO_BLADE) || (defined(AFW_R3_UPRIGHT) && !defined(AFW_R3_STILL)))) || defined(AFW_R3_LOW)
#define R3_FRESH_MOTION 1.0
#define R3_HELD_MOTION 1.0
#else
#define R3_FRESH_MOTION prm3.z
#define R3_HELD_MOTION tprm2.w
#endif
// The no-blade variant is used only for an exact pair of tracked
// grips with the ordinary tracked pose and no drawn steel.
#if defined(AFW_R3_UP_DRAWN)
#define R3_HILT_MARK 0.0
#else
#define R3_HILT_MARK skin[11].w
#endif
#if defined(AFW_R3_NO_BLADE)
float r3bladeMark() { return 0; }
#elif defined(AFW_R3_LOW) || defined(AFW_R3_UP_DRAWN)
float r3bladeMark() { return 1; }
#else
float r3bladeMark() { return skin[10].w; }
#endif
// Upright PSOs require both tracked grips and material ownership.
// afw_surface::source admits only a zero native-pose lane for that pair.
#if defined(AFW_R3_NO_BLADE) || (defined(AFW_R3_UPRIGHT) && (defined(AFW_R3_STILL) || defined(AFW_R3_SDR_COMMON))) || defined(AFW_R3_LOW)
float r3nativePose() { return 0; }
#else
float r3nativePose() { return skin[5].w; }
#endif
// With both proofs, retain the upright motion/still state below
// and fold the two blade markers above.
#if defined(AFW_R3_LOW)
// Tracked, downward, with a drawn blade. The host checked the actual
// packed constants, including both motion markers. Pitch > .42 is
// sufficient with a drawn blade. The .70 garment tests require no
// blade. Keep equality on the common path.
uint r3gm() { return 3u; }
#if defined(AFW_R3_LOW_MOVE)
float r3state() { return 0; }
#else
float r3state() { return hprm.w; }
#endif
uint r3owners() { return 12u; }
float r3down() { return 1; }
#elif defined(AFW_R3_NO_BLADE) && !defined(AFW_R3_UPRIGHT)
uint r3gm() { return 3u; }
#if defined(AFW_R3_LOW_EMPTY_MOVE)
float r3state() { return 0; }
#elif defined(AFW_R3_LOW_EMPTY)
float r3state() { return -1; }
#else
float r3state() { return hprm.w; }
#endif
uint r3owners() { return 12u; }
float r3down() { return dR1.z; }
#elif defined(AFW_R3_UPRIGHT)
uint r3gm() { return 3u; }
#if defined(AFW_R3_STILL)
// Keep this uniform comparison. A literal -1 changed RGB values in
// some recorded views on the tested GPU.
float r3state() { return hprm.w==-1 ? -1 : 0; }
#else
float r3state() { return 0; }
#endif
uint r3owners() { return 12u; }
float r3down() { return 0; }
#elif defined(AFW_R3_UNGRIPPED)
uint r3gm() { return 0u; }
float r3state() { return 0; }
uint r3owners() { return (uint)hprm2.w; }
float r3down() { return dR1.z; }
#else
uint r3gm() { return R3_LAYER ? 0u : (uint)(hR1.w + 0.5); }
float r3state() { return hprm.w; }
uint r3owners() { return (uint)hprm2.w; }
float r3down() { return dR1.z; }
#endif
// Optional SDR no-blade programs check the exact pitch on the CPU.
// Only .42 decisions fold. Keep the two .70 garment tests dynamic.
#if defined(AFW_R3_LOW_EMPTY)
#define R3_DOWN_42 1.0
#else
#define R3_DOWN_42 r3down()
#endif
float3 r3qrot(float4 q, float3 v) { float3 t = 2.0 * cross(q.xyz, v); return v + q.w * t + cross(q.xyz, t); }
float3 r3grip(float3 w) { uint m = r3gm(); if (m == 0u) return w; float d0 = (m & 1u) != 0u ? length(w - hR0.xyz) : 1e30; float d1 = (m & 2u) != 0u ? length(w - hT.xyz) : 1e30;
#if defined(AFW_R3_SDR_COMMON) && defined(AFW_R3_UPRIGHT) && defined(AFW_R3_NO_BLADE)
  bool left=d0<=d1;
  [branch] if((left?d0:d1)<=hR0.w)
    return (left?hR1.xyz:hprm2.xyz)+r3qrot(left?hP:hR2,w-(left?hR0.xyz:hT.xyz));
  return w; }
#else
  if (d0 <= d1) return d0 <= hR0.w ? hR1.xyz + r3qrot(hP, w - hR0.xyz) : w; return d1 <= hR0.w ? hprm2.xyz + r3qrot(hR2, w - hT.xyz) : w; }
#endif
// a source point (uv, distance z; >= 1e29 = direction only) -> target uv and distance (1e30 = infinity); false = behind the target / not finite
bool r3map(bool b, float2 uv, float z, bool fg, out float2 t, out float tz) {
  bool inf = !(z < 1e29); float3 w = b ? rotR(bR0, bR1, bR2, ray(bT, uv)) : rotR(aR0, aR1, aR2, ray(aT, uv)); float3 o = b ? bP.xyz : aP.xyz;
  float3 Pw = o + w * z; if (b && fg && !inf) Pw = r3grip(Pw);
  float3 q = inf ? rotT(dR0, dR1, dR2, w) : rotT(dR0, dR1, dR2, Pw - dP.xyz); t = float2(0, 0); tz = 1e30; if (!(-q.z > 1e-5)) return false;
  t = proj(dT, q); if (any(isnan(t)) || any(isinf(t))) return false; tz = inf ? 1e30 : -q.z; return true; }
struct SV3 { float4 pos : SV_Position; noperspective float2 uv : TEXCOORD0; noperspective float tz : TEXCOORD1; noperspective float key : TEXCOORD2; nointerpolation uint fl : TEXCOORD3; };
// 0.18.74 owner B (mixed-mesh finding 3): afw_r3_grid 3 - grid 2 where the foreground is, 4 elsewhere, in two draws: which bit 15 the coarse
// pass (4) skips a 4-cell with a foreground point among its nine grid-2 points; bit 16 the fine pass (2) draws only inside such cells. Mirror: afwseed.h
// Foreground cells (1) replace coarse triangles. At a world depth break
// (2), keep coarse coverage and add only validated fine samples. A corner
// seeing the near surface does not guarantee the full silhouette is present.
uint r3fgCell(bool b, int2 pc) {
  const int2 dm=r3dsz(b)-1;
  float nearest=0.0,farthest=1e30;
  uint flags=0;
  [unroll] for(int y=0;y<3;y++) [unroll] for(int x=0;x<3;x++) {
    int2 p=min(pc*4+int2(x,y)*2,dm);
    float d=b ? DS.Load(int3(p,0)) : DA.Load(int3(p,0));
    nearest=max(nearest,d);farthest=min(farthest,d);flags|=asuint(d);
  }
  const float nearZ=b?bP.w:aP.w;
  bool hero=b?(which&4096u)!=0u:(which&2048u)!=0u;
  bool detail=hero?(flags&32u)!=0u:nearest>nearZ/R3_BAND;
  bool edge=nearest>1e-7 && (farthest<=1e-7 || nearZ/farthest>(nearZ/nearest)*1.05+.01);
  return detail?1u:(r3enabled(8388608u)&&edge)?2u:0u;
}
// Each draw instance is one grid row. Keep row-major primitive order,
// including ties in the depth test, without dividing by a runtime width.
struct Node3 {
  float2 uv, pixel;
  float z, key;
  uint flags;
};
Node3 r3node(bool b,int2 st,float2 sw) {
  Node3 p;
  p.uv=r3center(b,st);
  float z = r3z(b, st);
  float2 t;float tz;
  bool fg=r3fg(b,st);
  bool ok=r3map(b,p.uv,z,fg,t,tz);
  bool inf=!(z<1e29);
  p.pixel=round(t*sw*256.0)/256.0;
  p.z=inf ? 0.0 : tz;
  float dz=inf ? 0.9999 : min(tz/(tz+1.0),0.9998);
  bool nn=(r3owners()&8u)!=0u && !R3_LAYER && r3nativePose()==1 && r3bladeMark()>0 && !b && z<.42;
  p.key=(fg||nn) ? 0.5*dz : 0.5+0.5*dz;
  p.flags=(ok?0u:64u)|(inf?8u:0u)|(fg?4u:0u)|(nn&&!fg?32u:0u);
  return p;
}
uint r3face(Node3 a,Node3 b,Node3 c,float2 sw,float nomA,bool worldDetail) {
  float2 p=a.pixel,q=b.pixel,t=c.pixel;
  float area=(q.x-p.x)*(t.y-p.y)-(t.x-p.x)*(q.y-p.y);
  float2 lo=min(p,min(q,t)),hi=max(p,max(q,t));
  float2 bb=clamp(ceil(hi),0,sw-1)-clamp(floor(lo),0,sw-1)+1;
  uint either=a.flags|b.flags|c.flags;
  bool valid=(either&64u)==0u && abs(area)>=1e-9 && bb.x*bb.y<=sw.x*sw.y*0.25;
  bool sheet=abs(area)>R3_SHEET*nomA || ((either&8u)!=0u && (a.flags&b.flags&c.flags&8u)==0u);
  uint fg=((a.flags&b.flags)|(a.flags&c.flags)|(b.flags&c.flags))&36u;
  uint flags=1u|(sheet?2u:0u)|(either&8u)|fg|(worldDetail?16u:0u);
  return valid?flags:0u;
}
// R3_ROW_PAIR. A and C are the upper and lower nodes in a column.
// ABD and CAD give each triangle an independent leading vertex without
// duplicating corners. Both faces classify the cell at the top of the row.
SV3 seedvs(uint vid:SV_VertexID,uint row:SV_InstanceID,out float4 clip:SV_CullDistance) {
  bool b=r3src();int2 dsz=r3dsz(b);int G3=r3g();
  // Each instance covers exactly two source rows. Skip entire triangles
  // touching a validated bar before loading, projecting or sorting depth.
  int barRows=int(b?dR1.w:dR0.w);
  [branch] if (barRows>0 && 2*barRows<dsz.y &&
      (int(row)*G3<barRows || (int(row)+1)*G3>=dsz.y-barRows)) {
    SV3 empty=(SV3)0; empty.pos.w=1; clip=-1; return empty;
  }
  // If the small index buffer is unavailable, expand the exact same
  // triangle list from a non-indexed draw, preserving the full seed pass.
  [branch] if((which&1u)!=0u) {
    uint i=vid%6u;
    vid=2u*(vid/6u)+(i==0u?0u:i==1u?2u:i==2u?3u:i==3u?1u:i==4u?0u:3u);
  }
  int ci=(int)(vid/2u);uint role=vid%2u;
  int2 g=int2(ci,(int)row+(int)role);
  float2 sw=sz.xy*0.5;
  Node3 a=r3node(b,min(g*G3,dsz-1),sw);
  SV3 o;
  o.pos=float4(a.pixel.x/sw.x*2.0-1.0,1.0-a.pixel.y/sw.y*2.0,0.5,1.0);
  o.uv=a.uv;o.tz=a.z;o.key=a.key;o.fl=0u;
  bool odd=(ci&1)!=0;
  uint fc=0;
  bool work=ci*G3<dsz.x;
  uint mix=which&(32768u|65536u);bool fine=(mix&65536u)!=0u;
  [branch] if(work && mix!=0u) {
    int2 origin=int2(ci,(int)row)>>(fine?1:0);
    [branch] if(b) fc=r3fgCell(true,origin); else fc=r3fgCell(false,origin);
    work=fine ? fc!=0u : fc!=1u;
  }
  uint first=0;
  [branch] if(work) {
    bool worldDetail=fine && fc==2u;
    float nomA=(sw.x/dsz.x)*(sw.y/dsz.y)*G3*G3*0.5;
    bool bottom=role==1u;
    int2 base=int2(ci,(int)row);
    Node3 v=r3node(b,min((base+int2(bottom?0:1,0))*G3,dsz-1),sw);
    Node3 w=r3node(b,min((base+int2(1,1))*G3,dsz-1),sw);
    // Preserve the original arithmetic order even for the rotated face.
    Node3 p=a,q=v,r=w;
    if(bottom){p=v;q=w;r=a;}
    first=r3face(p,q,r,sw,nomA,worldDetail);
  }
  o.fl=first;
  // Upper/lower leaders control X/Y on even columns and Z/W on odd
  // columns. The other two vertices are negative on that plane. No
  // adjacent cell can cull this face when the leader keeps it.
  float keep=first!=0u?1:-1;
  float4 upper=odd ? float4(-1,1,keep,-1):float4(keep,-1,-1,1);
  float4 bottom=odd ? float4(-1,-1,1,keep):float4(1,keep,-1,-1);
  clip=role==0u ? upper:bottom;
  return o;
}
struct SO3 { float4 c : SV_Target0; float d : SV_Depth; };
SO3 seedps(SV3 i) { SO3 o;
  if((i.fl&16u)!=0u){bool b=r3src();float2 t;float tz;float z=r3z(b,r3texel(b,i.uv));
    if(!r3map(b,i.uv,z,false,t,tz)) discard;
    float2 e=t*sz.xy*0.5-i.pos.xy;if(dot(e,e)>0.5625) discard;}
  bool fgT = (i.fl & 36u) != 0u; o.d = fgT ? min(0.5, i.key) : max(0.5, i.key); o.c = float4(i.uv, (i.fl & 8u) != 0u ? 1e30 : i.tz, (float)(i.fl & 7u) + o.d * 0.999); return o; }
// In source coordinates the destination ray is O + t*D. Intersecting
// a constant source-view depth z gives t=(-z-O.z)/D.z. Perspective
// projection reduces to u(z) = u(infinity) + k/z. This lets us check
// a seed exactly using one depth read and no iterative forward projection.
struct R3Ray {float3 o,dir;float2 inf,scale;};
R3Ray r3ray(bool b,float2 t) {
  R3Ray r;
  r.o=b?rotT(bR0,bR1,bR2,dP.xyz-bP.xyz):rotT(aR0,aR1,aR2,dP.xyz-aP.xyz);
  float3 w=rotR(dR0,dR1,dR2,ray(dT,t));
  r.dir=b?rotT(bR0,bR1,bR2,w):rotT(aR0,aR1,aR2,w);
  float4 T=b?bT:aT;
  // The general projective path below handles a ray behind the source.
  float3 safeDir=float3(r.dir.xy,min(r.dir.z,-1e-5));
  r.inf=proj(T,safeDir);
  r.scale=(r.o.xy-safeDir.xy*(r.o.z/safeDir.z))/float2(T.y-T.x,T.w-T.z);
  return r;
}
// Refinement needs distance and foreground ownership from the same depth texel.
float r3refineSample(bool b, int2 st, out bool fg) {
  const float raw = r3d(b, st);
  const float z = raw > 1e-7 ? (b ? bP.w : aP.w) / raw : 1e30;
  const bool hero = b ? (which & 4096u) != 0u : (which & 2048u) != 0u;
  fg = hero ? (asuint(raw) & 32u) != 0u : z < R3_BAND;
  return z;
}
struct C3 { bool have, ok, fg, rimMotion; uint clearMask; float2 su; float tz, err, sz, bladeEdge; };
C3 r3refine(bool b, float2 t, float2 s0, float tol, R3Ray r) {
  C3 c; c.rimMotion=false;c.clearMask=0u;c.bladeEdge=0; c.have=false; c.ok=false; c.fg=false;
  c.su=float2(0,0); c.tz=1e30; c.err=1e9; c.sz=1e30;
  float2 s=s0;
  [loop] for(int i=0;i<=R3_REFINE;i++) {
    int2 st=r3texel(b,s);
    bool fg; float z=r3refineSample(b,st,fg);
    // A matching texel proves convergence even on a depth break. A grip
    // changes the transform, so it still uses the forward model below.
    if(r.dir.z<-1e-5 && !(b && fg && r3gm()!=0u) && tprm3.w>0.0 && r3enabled(4194304u)) {
      float2 uv=r.inf+r.scale*(1.0/z);
      float dist=(-z-r.o.z)/r.dir.z;
      if(dist>1e-5 && all(r3texel(b,uv)==st) && all(uv>=0.0) && all(uv<1.0)) {
        c.have=true;c.ok=true;c.fg=fg;c.su=uv;
        c.tz=z<1e29?dist:1e30;c.sz=z;c.err=0;
        return c;
      }
      if(i<R3_REFINE) {s=saturate(uv);continue;}
    }
    float2 m;float tz;if(!r3map(b,s,z,fg,m,tz))return c;
    float2 e=(t-m)*sz.xy;c.have=true;c.fg=fg;c.tz=tz;c.sz=z;
    c.su=s;c.err=length(e);c.ok=c.err<=tol;
    if(i==R3_REFINE || (tprm3.w>0.0 && c.err<=tprm3.w))break;
    s=saturate(s+(t-m));
  }
  return c;
}
float4 r3seed(bool b, int2 q) { int2 sw = int2(sz.xy) / 2; q = clamp(q, int2(0, 0), sw - 1); return b ? SB3.Load(int3(q, 0)) : SA3.Load(int3(q, 0)); }
bool r3thinWorld(bool b,int2 p,float z) {
#if defined(AFW_R3_SDR_COMMON) && defined(AFW_R3_DEFAULT) && !defined(AFW_R3_UPRIGHT) && !defined(AFW_R3_NO_BLADE)
  // The closer endpoint of each unmarked pair must clear the
  // distance test. Either axis can qualify. Keep the raw depth tags.
  float l=r3d(b,p+int2(-1,0)),r=r3d(b,p+int2(1,0));
  float t=r3d(b,p+int2(0,-1)),u=r3d(b,p+int2(0,1));
  bool row=((asuint(l)|asuint(r))&32u)==0u;
  bool col=((asuint(t)|asuint(u))&32u)==0u;
  float dx=max(l,r),dy=max(t,u);
  float raw=row ? (col ? min(dx,dy) : dx) : dy;
  float nearZ=raw>1e-7?(b?bP.w:aP.w)/raw:1e30;
  return (row||col) && nearZ>z*1.05+0.01;
#else
  int2 offsets[4]={int2(-1,0),int2(1,0),int2(0,-1),int2(0,1)};
  bool far[4];
  bool hero=b?(which&4096u)!=0u:(which&2048u)!=0u;
  [unroll]for(int i=0;i<4;i++) {
    float d=r3d(b,p+offsets[i]);float nz=d>1e-7?(b?bP.w:aP.w)/d:1e30;
    bool fg=hero?(asuint(d)&32u)!=0u:nz<R3_BAND;
    far[i]=!fg && nz>z*1.05+0.01;
  }
  return (far[0]&&far[1])||(far[2]&&far[3]);
#endif
}
// Intersect the ridge search with the valid raster before entering
// the loops. Keep the existing in-loop test on the other paths.
#if (defined(AFW_R3_UPRIGHT) && defined(AFW_R3_NO_BLADE) && !defined(AFW_R3_STILL)) || \
    defined(AFW_R3_SDR_COMMON)
#define AFW_R3_CLIP_SEARCH 1
#endif
C3 r3cand(bool b, int2 px, float2 t, float tol) {
  int2 sw = int2(sz.xy) / 2; int2 q = clamp(px / 2, int2(0, 0), sw - 1); float4 sd = r3seed(b, q); uint sf = (uint)floor(sd.w); bool sok = (sf & 1u) != 0u;
  R3Ray r = r3ray(b,t);
  C3 c = r3refine(b, t, sok ? sd.xy : t, tol, r);
  // Guide pass 3: a consistent background hit may still have slid off a nearer
  // surface. The miss-only optimization is separately reversible for A/B cost.
  // At large disparity the coarse background can be valid while a
  // neighboring seed projects a nearer surface onto this same pixel.
  // Use the baseline only to request a retry. The actual depth and
  // ownership still have to pass the normal refinement from that seed.
  bool adjacent=false;
  if(!b && c.ok && !r3enabled(134217728u)) {
    int2 axis=abs(r.scale.x)*sz.x>=abs(r.scale.y)*sz.y?int2(1,0):int2(0,1);
    float left=r3seed(false,q-axis).z, right=r3seed(false,q+axis).z;
    float zn=min(left>0?left:1e30,right>0?right:1e30);
    adjacent=zn*1.05+.01<c.tz;
  }
  if ((sok||adjacent) && (!c.ok || !r3enabled(134217728u)) && (adjacent || ((sf & 2u) != 0u) || (c.have && sd.z < 1e29 && c.tz > sd.z * 1.05 + 0.01))) {
    int2 nb[4] = { int2(-1, 0), int2(1, 0), int2(0, -1), int2(0, 1) }; int bi = -1; float bk = 2.0; float4 bs = float4(0, 0, 0, 0);
    [unroll] for (int j = 0; j < 4; j++) {
      int2 a2=q+nb[j]; float4 s2=r3seed(b, a2); uint f2=(uint)floor(s2.w);
      float k2=frac(s2.w)/0.999;
      if(all(uint2(a2)<uint2(sw)) && (f2&3u)==1u && k2<bk) { bk=k2;bi=j;bs=s2; }
    }
    // Repeating the inverse ray from the same converged depth texel
    // cannot return a different, nearer surface.
    bool solved=c.ok && c.err==0.0 && r.dir.z<-1e-5 && !(b && c.fg && r3gm()!=0u) &&
          tprm3.w>0.0 && r3enabled(4194304u) && all(r3texel(b,bs.xy)==r3texel(b,c.su));
    if (bi >= 0 && !solved) { C3 c2 = r3refine(b, t, bs.xy, tol,r); if (c2.ok && (!c.ok || c2.tz < c.tz)) c = c2; } }
  if(r3enabled(131072u) && c.have && !c.fg) {
    int2 dsz=r3dsz(b), center=r3texel(b,c.su);
    float3 origin=r.o,direction=r.dir;
    // A near-miss which converged at the old edge instead of this ray
    // cannot cover it if this same source sees farther at that depth.
    // Leave the central half-pixel diagonal alone.
    if(c.err>0.70710678 && c.sz<1e29 && direction.z < -0.00001) {
      float distance=(-c.sz-origin.z)/direction.z;
      float2 uv=r.inf+r.scale*(1.0/c.sz);
      if(distance>0.0 && all(uv>=0.0) && all(uv<1.0) &&
         r3z(b,r3texel(b,uv))>c.sz*1.05+0.01) { c.have=false; c.ok=false; }
    }
    bool search=true;
    float ridgeZ=0;
    if(c.ok) {
      float nearest=0, farthest=1e30;uint4 marks=0;
      float2 inverseExtent=r3inverseExtent(b);
      {
        float4 v0=r3depthGather(b,center+int2(-1,-1),inverseExtent);
        float4 v1=r3depthGather(b,center+int2(-1,1),inverseExtent);
        float4 v2=r3depthGather(b,center+int2(-1,3),inverseExtent);
        marks|=asuint(v0)|asuint(v1)|asuint(v2);
        nearest=max(nearest,r3max4(max(max(v0,v1),v2)));
        farthest=min(farthest,r3min4(min(min(v0,v1),v2)));
      }
      {
        float4 v0=r3depthGather(b,center+int2(1,-1),inverseExtent);
        float4 v1=r3depthGather(b,center+int2(1,1),inverseExtent);
        float4 v2=r3depthGather(b,center+int2(1,3),inverseExtent);
        marks|=asuint(v0)|asuint(v1)|asuint(v2);
        nearest=max(nearest,r3max4(max(max(v0,v1),v2)));
        farthest=min(farthest,r3min4(min(min(v0,v1),v2)));
      }
      {
        float4 v0=r3depthGather(b,center+int2(3,-1),inverseExtent);
        float4 v1=r3depthGather(b,center+int2(3,1),inverseExtent);
        float4 v2=r3depthGather(b,center+int2(3,3),inverseExtent);
        marks|=asuint(v0)|asuint(v1)|asuint(v2);
        nearest=max(nearest,r3max4(max(max(v0,v1),v2)));
        farthest=min(farthest,r3min4(min(min(v0,v1),v2)));
      }
      c.rimMotion=b && (asuint(nearest)&48u)==16u && nearest>bP.w*.25 &&
         ((marks.x|marks.y|marks.z|marks.w)&(prm2.w>0?47u:32u))==0;
      uint bits=marks.x|marks.y|marks.z|marks.w;
      // Both blade tests use the existing nearest depth. A new
      // solve resets it so the evidence belongs to this ray only.
      // Retain the nearest held steel behind haze. Mark these tiles
      // for stricter movement and color validation in the trail test.
      if((bits&(b?32u:46u))==0u)c.bladeEdge=nearest;
      // The sky can clear the finite-depth test while leaving the
      // ownership bits intact. Record that independent evidence.
      c.clearMask=((bits&32u)==0u && nearest<=max((b?bP.w:aP.w)/c.sz*1.15,1e-7)?1u:0u) |
         (farthest>1e-7 && (bits&15u)==0u?2u:0u) | (farthest>1e-7 && (bits&16u)==0u?4u:0u) |
         (b && (bits&12u)!=0u?1024u:0u) | ((bits&48u)==0u?2048u:0u);
#ifndef AFW_R3_DEFAULT
      // If neither eye supplied a drawn mask, reserve a distinct tile
      // test. Near foreground still uses the standard 0.6 m band.
      if(prm3.z==3 && nearest*.6<(b?bP.w:aP.w) &&
         nearest<=max((b?bP.w:aP.w)/c.sz*1.15,1e-7)) c.clearMask|=16u;
#endif
      // A ridge needs an opposite farther neighbor. At least one of those
      // neighbors is inside this 6x6 gather footprint for every searched 5x5
      // texel. A smooth depth range therefore cannot contain an accepted ridge.
      // The slightly looser bound preserves the later 5% + 1cm exact test.
      float zn=nearest>1e-7?(b?bP.w:aP.w)/nearest:1e30;
      float zf=farthest>1e-7?(b?bP.w:aP.w)/farthest:1e30;
      ridgeZ=zn;
      // Reuse the existing 6x6 footprint. A replacement candidate
      // resets clearMask, so the evidence belongs to this ray only.
      // A substantial nearer layer in each unmarked tile helps
      // distinguish a cutout from two flat depth samples.
      if(farthest>1e-7 && (bits&63u)==0u && zn>1.8 && c.sz>1.02*zn)c.clearMask|=128u;
      // Weak atmosphere can surround distant cutouts against sky.
      // Keep separate evidence for a nonempty mask of at most 3/15.
      if((bits&60u)==0u && (bits&3u)!=0u && zn>8. && prm5.x>.2)c.clearMask|=256u;
      // Match a distant cutout against the sky in both 6 by 6
      // footprints. Refuse moving geometry, heroes and strong effects.
      if((bits&56u)==0u && zn>12. && zn<80. && farthest<=1e-7 &&
         (b || c.sz<1.15*zn)) c.clearMask|=4096u;
      // Sparse atmosphere can mark the whole landscape. Reserve a separate
      // class 1 color flag for coverage up to 1/15 beyond 1.8 m and 3/15
      // beyond 8 m. Denser coverage, movement and foreground stay excluded.
      if((bits&60u)==0u && zn>((bits&2u)!=0u?8.:1.8) && prm5.x>.2)c.clearMask|=512u;
      // Moderate coverage is usable only for class 1 detail on two
      // exact, fully finite distant surfaces. Keep sky, movement,
      // heroes and the user's transparency cutoff independent.
      if((bits&56u)==0u && zn>8. && farthest>1e-7 && prm5.x>7./15.)c.clearMask|=8192u;
#if defined(AFW_R3_SDR_COMMON) && defined(AFW_R3_UPRIGHT) && (defined(AFW_R3_STILL) == defined(AFW_R3_NO_BLADE))
      // Measured on upright moving blade and still no-blade paths.
      // This finite block contains all four coverage taps. With no
      // bit 3, even the strongest tap is only 7/15. Leave rounding
      // room below the cutoff. Lower cutoffs still require zero.
      if(farthest>1e-7 && (bits&(prm5.x>.47?8u:15u))==0u)c.clearMask|=16384u;
#endif
      // Keep exact held ownership for the rare bright sky edge
      // check. Its central sky and 1..16 m neighbor tests follow
      // only when this tile also contains a finite surface.
      if(b && (bits&48u)==0u && nearest<bP.w)c.clearMask|=64u;
      // An upscaled moving blade can darken the background just outside
      // its depth silhouette. Reuse the 6x6 ridge footprint. Require a
      // clean distant world tile in this eye and a close moving attachment
      // in the opposite eye. Reject hands, fire and dense coverage.
      if((bits&44u)==0u && (b?(zn>16. && (bits&16u)==0u):
         (zn<.42 && (asuint(nearest)&48u)==16u))) c.clearMask|=32u;
      // Keep coverage when both settled grips agree, or outside all
      // held-item range with no grips. In either case require even
      // the nearest sample of this 6x6 footprint shifts < half a pixel
      // relative to this ray. No extra texture reads or visibility changes.
      [branch] if(b && !R3_LAYER && (which&6144u)==6144u &&
                  R3_HELD_MOTION>.5 && R3_FRESH_MOTION>.5 && (bits&48u)==32u && c.err==0 && direction.z<-1.e-5) {
        float3 l=hR1.xyz-hR0.xyz, rgt=hprm2.xyz-hT.xyz;
        float2 shift=r.scale*sz.xy*(nearest/bP.w-1.0/c.sz);
        bool own=r3state()==-1 && r3gm()==3u && max(dot(l,l),dot(rgt,rgt))<.0005*.0005 &&
           max(dot(hP.xyz,hP.xyz),dot(hR2.xyz,hR2.xyz))<.000001;
        // A held hero edge retains same-eye AA. Do not treat it as an
        // unmarked world tile when resolving low-speed actor motion.
        if(dot(shift,shift)<0.25 && (own || (r3gm()==0u && zn>1.65)))c.clearMask|=9u;
      }
      search=nearest>(b?bP.w:aP.w)/c.sz*1.000001 && zf>zn*1.049+0.009;
      // Every closer candidate in the searched block lies on the same
      // projected ray segment. If its nearest possible endpoint still
      // addresses the converged pixel, no other texel can cover this ray.
      if(c.err==0.0 && all(r3texel(b,r.inf+r.scale*(1.0/zn))==center) &&
         all(r3texel(b,r.inf+r.scale*(1.0/c.sz))==center))search=false;
      // A surface can span more than one texel. Verify the nearest
      // hypothesis against the exact inverse ray first.
      [branch] if(search && direction.z < -0.00001 && c.sz>zn*1.05+0.01) {
        float2 uv=r.inf+r.scale*(1.0/zn);
        int2 q=r3texel(b,uv);
        bool fg;float z=r3refineSample(b,q,fg);
        uv=r.inf+r.scale*(1.0/z);float distance=(-z-origin.z)/direction.z;
        if(!fg && abs(z-zn)<=zn*.001 && distance>0.0 && distance<c.tz &&
           all(r3texel(b,uv)==q) && all(uv>=0.0) && all(uv<1.0)) {
          c.have=true;c.ok=true;c.fg=false;c.rimMotion=false;c.clearMask=0u;c.bladeEdge=0;c.su=uv;c.sz=z;c.tz=distance;c.err=0;
          return c;
        }
      }
    }
    if(search && direction.z < -0.00001) {
      float z0=r3z(b,center);
      if(!c.ok && r3thinWorld(b,center,z0)) {
        float distance=(-z0-origin.z)/direction.z;
        float2 uv=r.inf+r.scale*(1.0/z0);
        if(!(distance>0) || any(r3texel(b,uv)!=center))c.have=false;
      }
#if defined(AFW_R3_UPRIGHT)
      // All valid depth samples use a positive z and the same ray.
      // A horizontal projection outside the guide that only moves
      // farther out cannot match an in-range texel in the loop below.
      float edgeU=r.inf.x+r3J(false).x;
      [branch] if(!b && ((edgeU<-.0001 && r.scale.x<=0) ||
                         (edgeU>1.0001 && r.scale.x>=0)))return c;
#endif
      // Adapted from phoennx's AFW thin-line search. The source camera and
      // this ray span a plane. Only texels touched by its image can pass the
      // exact projection test below. Keep the full block near an epipole,
      // where cancellation makes the plane normal unreliable.
      float4 bounds=b?bT:aT;
      float3 normal=cross(origin,direction);
      float2 slope=normal.xy*float2(bounds.y-bounds.x,bounds.w-bounds.z)/float2(dsz);
      // The line is in ideal UV. The candidate cells live on the raster.
      float intercept=dot(normal,float3(bounds.x,bounds.z,-1))-dot(slope,r3J(b)*float2(dsz));
      bool scanX=abs(slope.y)>=abs(slope.x);
      float2 axis=scanX?slope:slope.yx;
      int2 mid=scanX?center:center.yx;
      bool clipped=abs(axis.y)>1e-30 &&
        dot(normal,normal)>1e-4*dot(origin,origin)*dot(direction,direction);
      // A valid candidate must be closer, on the segment between the
      // current depth and the nearest depth from this same footprint.
      // Keep a fractional pixel margin for arithmetic at the boundary.
#ifdef AFW_R3_CLIP_SEARCH
      int2 size=scanX?dsz:dsz.yx;
      int2 start=max(mid-2,0),end=min(mid+2,size-1);
      int lo=start.x, hi=end.x;
#else
      int lo=mid.x-2, hi=mid.x+2;
#endif
      if(c.ok && ridgeZ>0) {
        float2 a=r3gridUV(b,r.inf+r.scale*(1.0/ridgeZ));
        float2 z=r3gridUV(b,r.inf+r.scale*(1.0/c.sz));
        float2 seg=scanX?float2(a.x,z.x):float2(a.y,z.y);
        lo=max(lo,(int)floor(clamp(min(seg.x,seg.y)-.125,mid.x-3,mid.x+3)));
        hi=min(hi,(int)floor(clamp(max(seg.x,seg.y)+.125,mid.x-3,mid.x+3)));
      }
      [loop]for(int u=lo;u<=hi;u++) {
#ifdef AFW_R3_CLIP_SEARCH
        int first=start.y,last=end.y;
#else
        int first=mid.y-2,last=mid.y+2;
#endif
        [branch]if(clipped) {
          float2 ends=-(axis.x*float2(u,u+1)+intercept)/axis.y;
          // Leave margin at pixel boundaries and clamp before float-to-int.
          first=max(first,(int)floor(clamp(min(ends.x,ends.y)-0.1,mid.y-3,mid.y+3)));
          last=min(last,(int)floor(clamp(max(ends.x,ends.y)+0.1,mid.y-3,mid.y+3)));
        }
        [loop]for(int v=first;v<=last;v++) {
#ifdef AFW_R3_CLIP_SEARCH
        int2 p=scanX?int2(u,v):int2(v,u);
        float dep=b?DS.Load(int3(p,0)):DA.Load(int3(p,0));float z=dep>1e-7?(b?bP.w:aP.w)/dep:1e30;
#else
        int2 p=scanX?int2(u,v):int2(v,u);if(any(p<0)||any(p>=dsz))continue;
        float dep=r3d(b,p);float z=dep>1e-7?(b?bP.w:aP.w)/dep:1e30;
#endif
        bool hero=b?(which&4096u)!=0u:(which&2048u)!=0u;
        bool fg=hero?(asuint(dep)&32u)!=0u:z<R3_BAND;
        if(fg || z>=1e29 || (c.ok && z>=c.sz))continue;
        float distance=(-z-origin.z)/direction.z;if(!(distance>0))continue;
        float2 uv=r.inf+r.scale*(1.0/z);
        if(any(r3texel(b,uv)!=p))continue;
        // Most neighboring depth planes do not cover this ray. Reject those
        // before the four extra ridge reads (same acceptance, less edge cost).
        if(!r3thinWorld(b,p,z))continue;
        float2 mapped;float tz;if(!r3map(b,uv,z,false,mapped,tz)||(c.ok && !(tz<c.tz)))continue;
        c.have=true;c.ok=true;c.fg=false;c.rimMotion=false;c.clearMask=0u;c.bladeEdge=0;c.su=uv;c.sz=z;c.tz=tz;c.err=0;
        }
      }
    }
  }
  return c; }
// Decode flags before filtering; interpolating the packed float destroys bits.
float r3cover(bool b,float2 uv) {
  float2 p=r3gridUV(b,uv)-0.5;int2 q=int2(floor(p));float2 f=frac(p);
  float a=cover(r3d(b,q)),c=cover(r3d(b,q+int2(1,0)));
  float d=cover(r3d(b,q+int2(0,1))),e=cover(r3d(b,q+int2(1,1)));
  return lerp(lerp(a,c,f.x),lerp(d,e,f.x),f.y);
}
#ifdef AFW_R3_CLIP_SEARCH
#undef AFW_R3_CLIP_SEARCH
#endif
// The other eye can end inside this image. A finite world edge that
// runs out of fresh color then switches abruptly to the registered
// same-eye image. Only fade the last four fresh samples at that border.
float r3sourceRim(C3 f,C3 h) {
  float x=f.su.x, px=min(x,1.-x)*sz.x;
  float gap=x<.5?aT.x-dT.x:dT.y-aT.y;
  // The 96-code bound is evaluated in display space below.
  [branch] if(px<4. && gap*sz.x>8.*(aT.y-aT.x) && h.ok && !h.fg &&
      f.tz>3. && f.tz<80. && h.tz>3. && h.err<.30 &&
      skin[2].w>0. && skin[2].w<=50.) {
    uint a=asuint(r3d(false,r3texel(false,f.su)));
    uint b=asuint(r3d(true,r3texel(true,h.su)));
    if(((a|b)&48u)==0u) {
      float t=saturate((4.-px)/3.);
      return t*t*(3.-2.*t);
    }
  }
  return 0.;
}
float3 r3plain(bool b, float2 su) { return b ? CB.SampleLevel(S0, su, 0).rgb : CA.SampleLevel(S0, su, 0).rgb; }
// Native AA can mix near color into a background pixel before this pass.
// Reproject both depths and test separation across the edge, preserving AA
// during pure rotation and motion along it. An independently moving hand
// is identified by the drawn mask. Never change depth or ownership here.
float3 r3sparkSignal(bool b,float2 uv);
float3 r3worldRim(bool b,float2 uv,float2 cs,float2 ds,float3 color,bool fg,float2 aim) {
  int2 p=clamp(r3texel(b,uv),int2(0,0),int2(ds)-1);
  float d=r3d(b,p);
  float4 edgeD=float4(r3d(b,p-int2(1,0)),r3d(b,p+int2(1,0)),
                      r3d(b,p-int2(0,1)),r3d(b,p+int2(0,1)));
#if defined(AFW_R3_SDR_COMMON) && defined(AFW_R3_UPRIGHT) && defined(AFW_R3_STILL) && defined(AFW_R3_NO_BLADE)
  // The later spill test requires a direct neighbor above
  // this threshold even when a mask selected the direction.
  [branch] if(r3max4(edgeD)<=max(1e-7,d*1.15))return color;
#endif
  bool hero=b?(which&4096u)!=0u:(which&2048u)!=0u;
  uint4 marks=hero?(asuint(edgeD)&32u):0u;
  int2 v=int2(marks.x!=0u,marks.z!=0u)-int2(marks.y!=0u,marks.w!=0u);
  bool marked=!fg && any(v!=0);
  if(!marked) {
    bool4 nearer=edgeD>max(1e-7,d*1.15); if(fg) nearer=nearer && marks!=0u;
    v=int2(nearer.xz)-int2(nearer.yw);
  }
  [branch] if(all(v==0) || any(cs<ds))return color;
  int2 normal=v;
  if(v.x!=0)v.y=0;
  int2 at=p-v,one=p+v,two=p+2*v;
  if(any(two<0)||any(two>=int2(ds)))return color;
#if defined(AFW_R3_SDR_COMMON) && defined(AFW_R3_UPRIGHT) && defined(AFW_R3_STILL) && defined(AFW_R3_NO_BLADE)
  // v is now a unit axial step. The previous four loads already
  // include the exact clamped values at p - v and p + v.
  float2 ends=v.x!=0?edgeD.xy:edgeD.zw;
  bool forward=v.x+v.y>0;
  float dn=forward?ends.x:ends.y,d1=forward?ends.y:ends.x,d2=r3d(b,two);
#else
  float dn=r3d(b,at),d1=r3d(b,one),d2=r3d(b,two);
#endif
  uint deltaBits=fg?32u:0u;
  if((hero && (((asuint(d)^deltaBits)|(asuint(d1)^deltaBits)|(asuint(d2)^deltaBits))&32u)!=0u) ||
      dn<=max(d*1.15,1e-7) ||
      max(abs(d1-d),abs(d2-d))>max(d*0.04,1e-7))return color;
  float blend=1,toward=0;float2 miss=1.;
  if(!marked) {
    float3 r=b?rotR(bR0,bR1,bR2,ray(bT,uv)):rotR(aR0,aR1,aR2,ray(aT,uv));
    float3 w=rotT(dR0,dR1,dR2,r);
    float4 cam=b?bP:aP;
    float3 delta=rotT(dR0,dR1,dR2,cam.xyz-dP.xyz)/cam.w;
    float3 q=w+delta*d,qn=w+delta*dn;
    if(max(q.z,qn.z)>=-1e-5)return color;
    float2 nearUV=proj(dT,qn);
    float2 separation=(nearUV-proj(dT,q))*sz.xy;
    miss=(nearUV-aim)*sz.xy;
    toward=dot(separation,float2(normal));
    float shift=abs(toward)/length(float2(normal));
    if(shift<=.6)return color;
    blend=smoothstep(.6,1.4,shift);
  }
  int2 cm=int2(cs)-1;
  int2 qt=clamp(int2(r3center(b,at)*cs),0,cm), q1=clamp(int2(r3center(b,one)*cs),0,cm);
  int2 q2=clamp(int2(r3center(b,two)*cs),0,cm);
  float3 nearColor=b?CB.Load(int3(qt,0)).rgb:CA.Load(int3(qt,0)).rgb;
  float3 inner=b?CB.Load(int3(q1,0)).rgb:CA.Load(int3(q1,0)).rgb;
  float3 outer=b?CB.Load(int3(q2,0)).rgb:CA.Load(int3(q2,0)).rgb;
  // Depth agreement alone cannot distinguish thin emissive detail from
  // a displaced rim. Compare the spill and gradient in display space
  // while preserving the original source signal for both outputs.
  float3 outerCode=afwDecision(outer),innerCode=afwDecision(inner);
  float3 nearCode=afwDecision(nearColor);
  float3 edge=nearCode-outerCode,gradient=innerCode-outerCode;
  float energy=dot(edge,edge);
  if(energy<0.0064)return color;
  float3 level=afwDecision(color);
  [branch] if(afwPQ()){
        if(energy>.06 && all(color==r3plain(b,uv))) level=r3sparkSignal(b,uv);
  }
  // An advancing edge can hide a much brighter translucent
  // layer. Fade its rim correction before it pulls light across.
  if(toward>0 && !b && hero && !fg &&
     (asuint(d)&63u)-4u<12u && (asuint(d1)&60u)==12u) {
    float light=min(innerCode.y,outerCode.y);
    // Raise the limit only when the foreground is also lit
    // and both background samples remain distinctly brighter.
    float lift=d>1e-7 && dn<.25*aP.w?clamp(min(nearCode.y-.25,light-.75),0.,.125):0.;
    float gap=min(min(.625+lift-level.y,.5625-nearCode.y),light-.5);
    blend*=1.-saturate(8.*gap);
  }
  // A texel chosen from the background can carry an exact
  // foreground ray. Avoid extrapolating across that silhouette.
  uint tags=asuint(d)|asuint(dn)|asuint(d1)|asuint(d2);
  if(toward<0 && !b && hero && !fg && d>1e-7 && dn<.25*aP.w && (tags&48u)==0u) {
    float aligned=saturate(1.25-32.*dot(miss,miss));
    float gap=min(innerCode.y,outerCode.y)-max(level.y,nearCode.y);
    float weight=(tags&12u)==0u?1.:saturate(8.*(gap-.125));
    blend*=1.-.75*weight*aligned;
  }
  float3 delta=level-outerCode;
  float mix=dot(delta,edge)/energy;
  float3 residual=delta-mix*edge;
  if(dot(gradient,gradient)<=min(0.0064,energy*0.08) && mix>=0.07 && mix<=1.12 && dot(residual,residual)<=min(energy*0.055,0.007))
    return lerp(color,.5*(inner+outer),blend);
  // Keep still own-eye hand edges on their original strict test. With a
  // textured background, constrain only a confirmed spill toward the nearer
  // color to the range of the two outward background samples.
  if(marked && b && r3state()<-.5)return color;
  float3 lo=min(innerCode,outerCode),hi=max(innerCode,outerCode);
  float3 clipped=clamp(level,lo,hi);
  float3 spill=level-clipped;
  if(dot(spill,spill)>0.0025 && dot(spill,nearCode-clipped)>0.02 && dot(residual,residual)<energy*.13 && mix<=1.08 && mix>.06)
    return lerp(color,clamp(color,min(inner,outer),max(inner,outer)),blend);
  return color;
}
// First remove directly hand-marked taps from the world footprint, then
// test for residual native AA blending. Both share the footprint A/B switch.
float3 r3footprint(bool b, float2 su, float3 plain, bool fg, float2 aim) {
  float cw, ch; if (b) CB.GetDimensions(cw, ch); else CA.GetDimensions(cw, ch);
  float2 cs = float2(cw, ch), p = su * cs - 0.5, p0 = floor(p), f = p - p0; float2 ds = float2(r3dsz(b)); int2 cm = int2(cs) - 1;
  if(!fg && (b?(which&4096u)!=0u:(which&2048u)!=0u)) {
    int2 t[4]; float w[4]; bool hand[4]; bool rejected = false;
    [unroll] for (int i = 0; i < 4; i++) { int2 o = int2(i & 1, i >> 1); w[i] = (o.x != 0 ? f.x : 1.0 - f.x) * (o.y != 0 ? f.y : 1.0 - f.y);
      t[i] = clamp(int2(p0) + o, int2(0, 0), cm); hand[i] = w[i] > 0.0 && r3fg(b, r3texel(b,(float2(t[i])+0.5)/cs)); rejected = rejected || hand[i]; }
    [branch] if (rejected) {
    float3 sum = float3(0, 0, 0); float wt = 0.0;
    [unroll] for (int j = 0; j < 4; j++) if (w[j] > 0.0 && !hand[j]) { sum += (b ? CB.Load(int3(t[j], 0)).rgb : CA.Load(int3(t[j], 0)).rgb) * w[j]; wt += w[j]; }
      if (wt>1e-6) plain=sum/wt;
    }
  }
  return r3worldRim(b,su,cs,ds,plain,fg,aim); }
// Row/column/diagonal fill checks the interpolated world seed, but snapping
// it to a color center can cross into the hand at unequal depth/color sizes.
// Preserve the original UV for r3footprint in that case. Snapping first
// would discard the world taps and leave only the rejected hand as fallback.
float2 r3worldFillUV(bool b, float2 uv) {
  float cw, ch; if (b) CB.GetDimensions(cw, ch); else CA.GetDimensions(cw, ch);
  float2 cs=float2(cw,ch), center=floor(uv*cs)+0.5;
  [branch] if(r3enabled(1073741824u) && (b ? (which&4096u)!=0u : (which&2048u)!=0u))
    if(r3fg(b,r3texel(b,center/cs)))return uv;
  return center/cs;
}
float3 r3heldW(float2 su, float z, bool fg) {
  float3 P = bP.xyz + rotR(bR0, bR1, bR2, ray(bT, su)) * z;
#if (defined(AFW_R3_UPRIGHT) && defined(AFW_R3_NO_BLADE)) || (defined(AFW_R3_SDR_COMMON) && defined(AFW_R3_UPRIGHT) && defined(AFW_R3_STILL) && !defined(AFW_R3_NO_BLADE)) || (defined(AFW_R3_SDR_COMMON) && !defined(AFW_R3_UPRIGHT) && !defined(AFW_R3_NO_BLADE))
  // Reproject tracked grips only for marked foreground. The world
  // point is already in tracking space.
  [branch] if(fg) return r3grip(P);
  return P;
#else
  return fg ? r3grip(P) : P;
#endif
}
bool r3toA(float3 Pw, out float2 u, out float z) { float3 q = rotT(aR0, aR1, aR2, Pw - aP.xyz); u = float2(-1, -1); z = 0; if (!(-q.z > 1e-5)) return false; u = proj(aT, q); z = -q.z; return true; }
// hprm2.w low pair: the host observed exactly one quiet grip across
// both poses. Keep the fresh surface unless both marked images agree
// on unmoving geometry, well away from the other controller.
bool r3gripQuiet(C3 f) {
  if(r3state()<-.5 || r3gm()!=3u || R3_HELD_MOTION<=.5 || R3_FRESH_MOTION<=.5 || (which&6144u)!=6144u ||
     !r3enabled(16777216u) || !f.ok || !f.fg || f.err>.2 || R3_LAYER) return false;
  uint bit=r3owners()&3u;
  if(bit!=1u && bit!=2u)return false;
  bool l=bit==1u;
  float3 p=aP.xyz+rotR(aR0,aR1,aR2,ray(aT,f.su))*f.sz;
  float3 pl=p-hR1.xyz,pr=p-hprm2.xyz;
  float ll=dot(pl,pl),rr=dot(pr,pr);
  if(min(ll,rr)>.1225 || (l?ll+.0025>=rr:rr+.0025>=ll))return false;
  return (asuint(r3d(false,r3texel(false,f.su)))&(prm2.w>0?63u:48u))==32u;
}
// Reject ineligible fresh surfaces before paying for held refinement. These are
// necessary conditions of r3movingOwn, not a second surface ownership rule.
bool r3movingPossible(C3 f) {
  if(!r3enabled(1048576u) || (which&6144u)!=6144u || f.err>0.2)return false;
  float3 fresh=aP.xyz+rotR(aR0,aR1,aR2,ray(aT,f.su))*f.sz;
  uint mask=r3gm();
  return ((mask&1u)!=0u && abs(hP.w)>=.99984688 && length(hR1.xyz-hR0.xyz)<=.03 && length(fresh-hR1.xyz)<=.20)
      || ((mask&2u)!=0u && abs(hR2.w)>=.99984688 && length(hprm2.xyz-hT.xyz)<=.03 && length(fresh-hprm2.xyz)<=.20);
}
bool r3movingOwn(C3 f,C3 h) {
  if(!r3enabled(1048576u) || (which&6144u)!=6144u || r3gm()==0u || f.err>0.2 || h.err>0.2 || abs(f.tz-h.tz)>0.01*f.tz+0.001)return false;
  float3 old=bP.xyz+rotR(bR0,bR1,bR2,ray(bT,h.su))*h.sz;
  float3 fresh=aP.xyz+rotR(aR0,aR1,aR2,ray(aT,f.su))*f.sz;
  float d0=(r3gm()&1u)!=0u?length(old-hR0.xyz):1e30;
  float d1=(r3gm()&2u)!=0u?length(old-hT.xyz):1e30;
  bool left=d0<=d1;
  if(min(d0,d1)>0.20 || length(fresh-(left?hR1.xyz:hprm2.xyz))>0.20)return false;
  if(length(r3grip(old)-fresh)>0.005)return false;
  float4 delta=left?hP:hR2;
  if(abs(delta.w)<.99984688)return false;
  float3 from=left?hR0.xyz:hT.xyz,to=left?hR1.xyz:hprm2.xyz;
  if(length(to-from)>.03)return false;
  uint other=left?2u:1u;
  if((r3gm()&other)!=0u && length(fresh-(left?hprm2.xyz:hR1.xyz))<length(fresh-to))return false;
  int2 p[2]={r3texel(false,f.su),r3texel(true,h.su)};
  int2 offsets[4]={int2(-1,0),int2(1,0),int2(0,-1),int2(0,1)};
  [unroll]for(int b=0;b<2;b++)[unroll]for(int i=0;i<4;i++){
    float z=r3z(b!=0,p[b]+offsets[i]);float center=b!=0?h.sz:f.sz;
    if(!r3fg(b!=0,p[b]+offsets[i]) || abs(z-center)>0.01*center+0.001)return false;
  }
  return true;
}
// Very close foreground sheets may hide every projected seed along
// a row. Inspect compact patches of unmarked held-world depth directly,
// and only along the parallax axis. The returned point lies between
// four measured samples of the same surface.
bool r3rawWorld(float2 t,out float2 uv,out float depth) {
  uv=0;depth=1e30;
  R3Ray r=r3ray(true,t);
  if(r.dir.z>=-1e-5 || any(r.inf<0) || any(r.inf>=1))return false;
  int2 ds=r3dsz(true),center=int2(floor(r3gridUV(true,r.inf)+.5));
  int2 axis=abs(r.scale.x)*sz.x>=abs(r.scale.y)*sz.y?int2(1,0):int2(0,1);
  // Until the producer publishes a mask its low bits are depth
  // mantissa, even when the hand bit in this same texel is valid.
  uint fields=32u | (R3_HELD_MOTION>.5?16u:0u) | (prm2.w>0.0?15u:0u);
  float2 inv=r3inverseExtent(true);
  [loop]for(int j=0;j<5;j++) {
    int offset=(j==0?0:j<=2?8:20)*((j&1)?1:-1);
    int2 p=center+offset*axis;
    if(any(p<1)||any(p>=ds))continue;
    float4 patch=r3depthGather(true,p,inv);
    uint4 flags=asuint(patch);
    float d=r3max4(patch);
    if(((flags.x|flags.y|flags.z|flags.w)&fields)!=0u || r3min4(patch)<d*.97 || d>bP.w/R3_BAND)continue;
    float z=d>1e-7?bP.w/d:1e30;
    float2 aim=r.inf+r.scale*(1.0/z);
    float tz=(-z-r.o.z)/r.dir.z;
    if(tz<=1e-5 || any(aim<0)||any(aim>=1))continue;
    float2 delta=float2(p)-r3gridUV(true,aim);
    if(dot(delta,delta)>24*24)continue;
    float block=r3d(true,r3texel(true,aim));
    // Keep the angular sample stationary through depth jitter. The
    // measured support above surrounds this ideal color coordinate.
    if((asuint(block)&fields)==0u && abs(block-d)<=max(d*.03,1e-7))uv=aim;
    else if((asuint(block)&32u)!=0u && block>d*1.05)uv=r.inf+float2(offset*axis)/float2(ds);
    else continue;
    depth=tz;return true;
  }
  return false;
}
// A narrow gap between overlapping foreground surfaces may be hidden in
// both sources. Interpolate only a farther segment bracketed by independent
// visible samples, one per eye. Never extend a single unbounded foreground.
bool r3bracket(int2 px, float2 uv, float nearDepth, out float3 c, out float z) {
  c=0; z=1e30;
  [loop] for(int sg=-1;sg<=1;sg+=2) {
    float4 h=r3seed(true,px/2+int2(sg*2,0));
    if(((uint)floor(h.w)&7u)!=5u || h.z<=nearDepth*1.05+.01 || h.z>=1e29 ||
       any(h.xy<0) || any(h.xy>=1))continue;
    // Reproject a non-sheet held sample using its measured depth and grip.
    int2 st=r3texel(true,h.xy);
    if(st.x+sg<0 || st.x+sg>=r3dsz(true).x)continue;
    bool fg,fg2;
    float d=r3refineSample(true,st,fg),d2=r3refineSample(true,st+int2(sg,0),fg2);
    float2 projected;float tz;
    if(!fg || !fg2 || abs(d2-d)>d*.015+.002 || !r3map(true,h.xy,d,true,projected,tz) ||
       abs(tz-h.z)>tz*.015+.002)continue;
    float2 delta=(projected-uv)*sz.xy;
    if(delta.x*sg<1 || delta.x*sg>5 || abs(delta.y)>1)continue;
    // The center is occluded in the fresh eye, but the same segment must
    // be visible on the opposite side there at the predicted depth.
    float2 q;float mz;
    if(!r3toA(dP.xyz+rotR(dR0,dR1,dR2,ray(dT,uv))*tz,q,mz) || any(q<0)||any(q>=1))continue;
    if(r3refineSample(false,r3texel(false,q),fg)*1.05+.01>=mz || !fg)continue;
    float2 opposite=uv-float2(sg*4.0/sz.x,0);
    if(opposite.x<0 || opposite.x>=1 || !r3toA(dP.xyz+rotR(dR0,dR1,dR2,ray(dT,opposite))*tz,q,mz) || any(q<0)||any(q>=1))continue;
    st=r3texel(false,q);
    if(st.x-sg<0 || st.x-sg>=r3dsz(false).x)continue;
    d=r3refineSample(false,st,fg);d2=r3refineSample(false,st-int2(sg,0),fg2);
    if(!fg || !fg2 || max(abs(d2-mz),abs(d-mz))>mz*.015+.002)continue;
    float3 a=r3plain(false,q),b=r3plain(true,h.xy);
    // Decode each tap before bilinear filtering to keep the same edge.
    // The 0.4 limit is in display space. PQ codes compress contrast and
    // would bridge unrelated colors across a thin occluder.
    float3 va=r3sparkSignal(false,q),vb=r3sparkSignal(true,h.xy);
    if(dot(va-vb,va-vb)>.16)continue;
    c=afwDecisionLerp(a,b,4.0/(4.0+abs(delta.x)),va,vb);z=tz;
    return true;
  }
  return false;
}
// A different nearer sheet can be a real moving occluder.
// Check the held image for nearby traces of that nearer surface.
// Distances are physical, so depth scaling and FOV do not weaken
// the motion veto. Only an otherwise accepted alternate enters here.
bool r3movingCrossing(float3 front) {
  float3 p=rotT(bR0,bR1,bR2,front-bP.xyz);
  float z=-p.z;
  if(z<=1e-5)return true;
  float2 uv=proj(bT,p);
  if(any(uv<=0) || any(uv>=1))return true;
  int2 pc=r3texel(true,uv);
  float2 density=float2(r3dsz(true))/(float2(bT.y-bT.x,bT.z-bT.w)*z);
  // Search the plane through the nearer hit at a fixed metric spacing.
  // A sleeve can cross more of this plane if source ticks are uneven.
  float age=skin[2].w;
  // New outer taps start at the previous border. Clamping only those
  // taps to the travel envelope avoids a 4 mm jump when a tick is late.
  // Depth movement also shifts an off-center ray across the search
  // plane. Include that projection and a subpixel raster allowance.
  float2 reach=max(4.0,(.274+.04*abs(p.xy/z))*age+187.5/density);
  if(any(reach>13.0))return true;
  int2 radius=int2(ceil(reach));
  float2 stride=density*0.004;
  float onset=.00018*age+.0008;
  // Include one diagonal of the 4 mm grid and one depth texel in
  // the allowed lateral travel. The two raster phases can differ.
  float travel=.00105*age+.005657+length(1.0/density);
  [loop]for(int j=-radius.y;j<=radius.y;++j) {
    [loop]for(int i=-radius.x;i<=radius.x;++i) {
      int2 st=pc+int2(round(clamp(float2(i,j),-reach,reach)*stride));
      float h=r3d(true,st);
      uint flags=asuint(h)&48u;
      if((flags&32u)!=0u && abs(h*z-bP.w)<(flags==48u ? .075*bP.w+.0015*h : .002*bP.w+onset*h)){
        // Always protect the inner square. Distant taps can catch
        // unrelated surfaces on the sides of the chest. Outside that
        // square require a physically plausible lateral trajectory.
        if(flags==48u || max(abs(i),abs(j))<=4)return true;
        float2 uvH=r3center(true,clamp(st,int2(0,0),r3dsz(true)-1));
        float2 dxy=ray(bT,uvH).xy*bP.w-p.xy*h;
        float range=travel*h;
        if(dot(dxy,dxy)<=range*range)return true;
      }
    }
  }
  return false;
}
// A near fold can project over a second piece of armor at the edge of
// the opposite frustum. The held surface must be continuous, including
// eight distant samples, and independently observed in the fresh view.
bool r3plate(float3 P,int2 p,float held,bool turning,float2 heldUV,bool smallTurn,out bool textureOnly) {
  textureOnly=false;
  float2 uv;float z;
  if(!r3toA(P,uv,z) || any(uv<=0) || any(uv>=1))return false;
  int2 a=r3texel(false,uv);
  if(any(a<1) || any(a>=r3dsz(false)-1) || any(p<4) || any(p>=r3dsz(true)-4))return false;
  float ref=r3d(false,a);
  uint keep=prm2.w>0?63u:48u;
  if(turning) {
    textureOnly=((asuint(ref)^asuint(held))&16u)!=0;
    keep&=~16u;
  }
  if((asuint(ref)&keep)!=32u || abs(ref*z-aP.w)>.015*aP.w+.002*ref)return false;
  [loop] for(int i=0;i<9;++i) {
    int2 v=int2(i%3-1,i/3-1);
    float x=r3d(true,p+v),y=r3d(true,p+4*v),z0=r3d(false,a+v);
    uint flags=(asuint(x)^32u)|(asuint(y)^32u)|(asuint(z0)^32u);
    if((flags&keep)!=0u || max(abs(x-held),abs(y-held))>.03*held || abs(z0-ref)>.03*ref)return false;
  }
  // Under a small common rotation the fresh marker can change on a
  // stationary surface. Accept its depth only if the measured fresh
  // point projects back to within one depth pixel of our held ray.
  [branch] if(textureOnly && smallTurn) {
    float3 seen=aP.xyz+(P-aP.xyz)*(aP.w/(ref*z));
    float3 prior=rotT(bR0,bR1,bR2,seen-bP.xyz);
    if(prior.z< -1e-5) {
      float2 err=(proj(bT,prior)-heldUV)*float2(r3dsz(true));
      if(dot(err,err)<=1.0)textureOnly=false;
    }
  }
  return true;
}
// The near sheet must have attached, measurable support in the same
// chest frame on a second ray. A separately crossing patch cannot be
// identified as that attachment by a moving flag or by its color.
bool r3foldSupport(C3 f) {
  float2 meters=float2((f.su.x<.5 ? 1:-1)/(aT.y-aT.x),1/(aT.z-aT.w))/f.sz;
  int need=2;
  float2 taps[5]={float2(0,.024),float2(.016,.036),float2(.008,.024),float2(0,.036),float2(.024,.024)};
  [loop]for(int i=0;i<5;++i) {
    float2 u=f.su+taps[i]*meters;
    if(any(u<=0) || any(u>=1))continue;
    float d=r3d(false,r3texel(false,u));
    uint mask=prm2.w>0?47u:32u;
    if((asuint(d)&mask)!=32u || abs(f.sz*d-aP.w)>.006*d)continue;
    float3 p=aP.xyz+rotR(aR0,aR1,aR2,ray(aT,u))*(aP.w/d);
    float3 before=skin[8].xyz+r3qrot(skin[6],p-skin[7].xyz);
    float3 v=rotT(bR0,bR1,bR2,before-bP.xyz);
    if(-v.z<bP.w)continue;
    float2 h=proj(bT,v);
    if(any(h<=0) || any(h>=1))continue;
    float old=r3d(true,r3texel(true,h));
    if((asuint(old)&mask)==32u && abs(old*v.z+bP.w)<old*.00030){
      --need;if(need==0)return true;
    }
  }
  return false;
}
// The unmarked grip may be in front of the marked torso. Only the
// measured intersection can win. The mounted socket bounds the search
// and maps the ray to the previous camera, without supplying any depth.
bool r3hiltRing(bool old,int2 p,float d,int exposed) {
  if(any(p<1) || any(p>=r3dsz(old)-1))return false;
  float4 ring=float4(r3d(old,p-int2(1,0)),r3d(old,p+int2(1,0)),
                     r3d(old,p-int2(0,1)),r3d(old,p+int2(0,1)));
  bool4 same=(abs(ring-d)<.015*d)&&((asuint(ring)&62u)==16u);
  if(all(same))return true;
  // Require a fully measured background only on the far side of
  // the horizontal disparity. No missing, nearer or effect samples.
  if(exposed==0 || !all(same.zw) || !(exposed<0?same.y:same.x))return false;
  float farDepth=exposed<0?ring.x:ring.y;
  return (asuint(farDepth)&62u)==0u && farDepth>1e-7 &&
         farDepth*(aP.w+.25*d)<aP.w*d;
}
// A low ray can cross the seated weapon with the head level.
// A distant sleeve can only yield to a continuous measured contact
// in both eyes. Keep the motion bit independent of the actor mask.
bool r3seatTile(bool old,int2 at,float d,bool requireMoving,float tolerance) {
  if(any(at<1) || any(at>=r3dsz(old)-1))return false;
  float2 inv=r3inverseExtent(old);
  [loop] for(int i=0;i<4;++i) {
    float4 n=r3depthGather(old,at+int2(i&1,i>>1),inv);
    if(!all((asuint(n)&(requireMoving?62u:46u))==(requireMoving?16u:0u) && abs(n-d)<tolerance*d))return false;
  }
  return true;
}

bool r3seatTile(bool old,int2 at,float d,bool requireMoving) {
  return r3seatTile(old,at,d,requireMoving,.015);
}

bool r3seatTile(bool old,int2 at,float d) {
  return r3seatTile(old,at,d,false);
}

// Preserve fractional coverage at the moving edge. Require both
// complete source footprints before using the measured depth.
bool r3solidHilt(float2 t,float2 uv,float z) {
  if(!(z>.13 && z<.42 && skin[18].w==1 && skin[2].w<=24))return false;
  R3Ray a=r3ray(false,t);
  float az=-a.o.z-a.dir.z*z;
  if(!(az>aP.w && a.dir.z<-.001))return false;
  float2 fs=a.inf+a.scale/az;
  if(any(fs<0) || any(fs>=1))return false;
  int2 p=r3texel(false,fs),q=r3texel(true,uv);
  float3 drift=skin[11].xyz-skin[10].xyz;
  bool small=dot(drift,drift)<2.25e-6;
  return r3seatTile(false,p,r3d(false,p),small) && r3seatTile(true,q,r3d(true,q),small);
}

// A foreground garment and a second fold or a seated attachment
// can both land on this ray. Verify the nearer guide in both eyes.
bool r3torsoFold(C3 f,C3 h,float3 torsoPoint,float z,float measured,float raw,float2 t) {
  float3 l=hR1.xyz-hR0.xyz,r=hprm2.xyz-hT.xyz;
  if(!(r3gm()==3u && (which&6144u)==6144u && prm2.w>0 && R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5 &&
       r3enabled(16777216u) && skin[5].w==0 && skin[7].w>0 && skin[18].w==1 &&
       skin[2].w>0 && skin[2].w<=24 && h.err<=.20 &&
       max(dot(l,l),dot(r,r))<.0005*.0005 && max(dot(hP.xyz,hP.xyz),dot(hR2.xyz,hR2.xyz))<.000001 &&
       (asuint(raw)&62u)==32u && measured>z-(.006*z+.0006) && measured<z+.20 &&
       (asuint(r3d(true,r3texel(true,h.su)))&62u)==32u &&
       (asuint(r3d(false,r3texel(false,f.su)))&30u)==0u))return false;
  float3 local=torsoPoint-skin[7].xyz,shift=skin[8].xyz-skin[7].xyz;
  float3 residual=shift+r3qrot(skin[6],local)-local;
  float2 offset=(h.su-t)*sz.xy;
  return dot(local,local)<.26*.26 && dot(shift,shift)<.001*.001 &&
         dot(skin[6].xyz,skin[6].xyz)<.000001 && dot(residual,residual)<4.9e-7*h.tz*h.tz &&
         dot(offset,offset)<9;
}

bool r3parked(float2 t,C3 f,out float2 uv,out float z,bool retry) {
  uv=0;z=1e30;
  if(R3_LAYER || R3_HILT_MARK!=1 || !f.ok || skin[10].w!=0 || skin[5].w!=0 ||
     (r3owners()&8u)==0u || r3gm()!=3u || (which&6160u)!=6160u || R3_HELD_MOTION<=.5 ||
     R3_FRESH_MOTION<=.5 || prm2.w<=0 || prm4.w<=.5 || !r3enabled(16777216u) ||
     !r3enabled(33554432u) || dR0.w!=0 || dR1.w!=0 ||
     !(skin[2].w>0 && skin[2].w<=50 && skin[18].w>=1 && skin[18].w<=3))return false;
  // When the foreground seed misses, trust a moving hilt only if
  // both raw depth neighborhoods track the grip through the pose.
  float3 drift=skin[11].xyz-skin[10].xyz;
  bool low=!retry && R3_DOWN_42<.42;
  float movement=dot(drift,drift),limit=min(.04,.0015*skin[2].w);
  if(low && !(f.fg && f.tz>.18 && f.tz<.85 && skin[18].w==1 && skin[2].w<=24 &&
             movement<.008*.008 && dot(skin[9].xyz,skin[9].xyz)<.0001))return false;
  if(!f.fg && (!(movement>=(retry?.00075*.00075:2.25e-6) && movement<limit*limit) ||
      dot(skin[9].xyz,skin[9].xyz)>.0003 || !(f.tz<1e29)))return false;
  float3 dir=rotR(dR0,dR1,dR2,ray(dT,t));
  if(dir.y>=-.28)return false;
  float3 r=skin[18].xyz-skin[10].xyz,o=dP.xyz-skin[10].xyz;
  float l=dot(r,r),dd=dot(dir,dir);
  if(!(l>.11*.11 && l<.60*.60))return false;
  float a=dot(r*.45-o,dir)/dd;
  float3 offset=o+dir*a-r*.45;
  [branch] if(a<.02 || dot(offset,offset)>.58*l || f.tz<a-.72*sqrt(l))return false;
  if((asuint(r3d(false,r3texel(false,f.su)))&((retry && movement<2.25e-6)?62u:14u))!=0u)return false;
  float3 u=rotT(bR0,bR1,bR2,skin[11].xyz+r3qrot(skin[9],o)-bP.xyz);
  float3 v=rotT(bR0,bR1,bR2,r3qrot(skin[9],dir));
  if(u.z+v.z*a>=-bP.w || v.z>=-.001)return false;
  float2 s0=proj(bT,u+v*a);
  if(any(s0<0) || any(s0>=1))return false;
  float b0=r3d(true,r3texel(true,s0));
  [branch] if((asuint(b0)&46u)!=0u || !(b0>1e-7))return false;
  float t0=(-bP.w/b0-u.z)/v.z;
  float2 s=proj(bT,u+v*t0);
  if(any(s<0) || any(s>=1))return false;
  float b=r3d(true,r3texel(true,s));
  if((asuint(b)&46u)!=0u || !(b>1e-7))return false;
  z=(-bP.w/b-u.z)/v.z;
  if(z<=.04)return false;
  bool aligned=!f.fg && abs(f.tz-z)<.0025;
  if(f.fg ? f.tz<=z*1.018+.004 : (!aligned && f.tz<z+.25))return false;
  uv=proj(bT,u+v*z);
  if(any(uv<0) || any(uv>=1) || any(r3texel(true,uv)!=r3texel(true,s)))return false;
  float3 p=o+dir*z;
  float along=dot(p,r)/l;
  float3 radial=p-r*along;
  float radius=dot(radial,radial);
  bool fits=(along>=-.014 && along<=1.06 && radius<.090*.090*l) ||
            (along>=-.09 && along<-.014 && radius<.20*.20*l);
  if((low || (retry && movement<2.25e-6)) && !(fits && along>=0 && along<=1.03 && z>=max(dP.w,.13) &&
              z<.42 && f.tz>z+.05))return false;
  if(!fits) {
    // The companion grip sits beside the measured one. Treat its
    // position as a candidate only, subject to the same two-view test.
    float horizontal=dot(r.xz,r.xz);
    if(horizontal<.1*l)return false;
    float3 x=float3(-r.z,0,r.x)*sqrt(l/horizontal);
    float3 y=cross(x,r)*rsqrt(l);
    float3 j=p-(x*.240-y*.225-r*.040),w=x*.288-y*.091+r*.533;
    float3 off=j-w*saturate(dot(j,w)/dot(w,w));
    if(!(dot(off,off)<.08*.08*l))return false;
  }
  R3Ray ra=r3ray(false,t);
  float az=-ra.o.z-ra.dir.z*z;
  if(az<=aP.w || ra.dir.z>=-.001)return false;
  float2 fs=ra.inf+ra.scale/az;
  if(any(fs<0) || any(fs>=1))return false;
  float m=r3d(false,r3texel(false,fs));
  [branch] if(low) {
    if((asuint(m)&46u)!=0u || !(abs(m*az-aP.w)<.003*m) ||
       (movement>=.00075*.00075 && (asuint(m)&asuint(b)&16u)==0u))return false;
    return r3seatTile(false,r3texel(false,fs),m) && r3seatTile(true,r3texel(true,uv),b);
  }
  if(f.fg)return (asuint(m)&46u)==0u && abs(m*az-aP.w)<m*.004+.018*aP.w;
  int2 fc=r3texel(false,fs),hc=r3texel(true,uv);
  if((asuint(b)&62u)!=16u || (asuint(m)&62u)!=16u || abs(m*az-aP.w)>=m*.003)return false;
  if(aligned && (f.err>.25 || any(r3texel(false,f.su)!=fc)))return false;
  float2 delta=(f.su-fs)*r3dsz(false);
  int exposed=retry && abs(delta.x)>max(2.,4.*abs(delta.y)) ? (delta.x>0?-1:1) : 0;
  if(!r3hiltRing(false,fc,m,exposed) || !r3hiltRing(true,hc,b,0))return false;
  if(retry) {
    // A missing corner of either unjittered footprint is a cutout,
    // even when both jittered centers and rings agree.
    float fd=r3d(false,int2(fs*r3dsz(false))),hd=r3d(true,int2(uv*r3dsz(true)));
    if((asuint(fd)&62u)!=16u || (asuint(hd)&62u)!=16u ||
       !(abs(fd-m)<.015*m && abs(hd-b)<.015*b))return false;
  }
  if(aligned)z=f.tz;
  return true;
}
// At a shallow head angle a low ray can still hit the mounted
// hilt. A rejected moving texel may nominate that same surface,
// never an adjacent one. Verify both measured rings, then make
// sure both unjittered centers still belong to the same fold.
bool r3lowHilt(float2 t,C3 f,C3 h,out float2 uv,out float z) {
  uv=0;z=0;
  if(!(aR0.w<40) || R3_DOWN_42>=.42 || (r3owners()&4u)==0u || !h.ok || h.fg ||
     !f.ok || f.fg || h.err>.20 || !(h.tz>.13 && h.tz<.70 && f.tz>h.tz+.25))return false;
  if((asuint(r3d(true,r3texel(true,h.su)))&62u)!=16u)return false;
  [branch] if(!(r3parked(t,f,uv,z,true) && abs(z-h.tz)<=.003 && z>=dP.w))return false;
  float3 drift=skin[11].xyz-skin[10].xyz;
  [branch] if(dot(drift,drift)>=2.25e-6)return true;
  // A small socket displacement may still move the image several
  // guide cells. Check the original ray as well as the tracked hit.
  float2 delta=(uv-h.su)*r3dsz(true),check;float expected;
  if(!(skin[18].w==1 && skin[2].w<=24 && dot(delta,delta)>4. &&
       r3toA(r3heldW(h.su,h.sz,false),check,expected) && all(check>=0) && all(check<1)))return false;
  float d=r3d(false,r3texel(false,check));
  return (asuint(d)&62u)==16u && abs(d*expected-aP.w)<.003*d;
}
// A measured upper garment beyond the fresh horizontal field
// follows the chest. Keep the held geometry and validate the new
// color footprint on a continuous sheet of the same moving actor.
float2 r3garmentEdge(float2 t,C3 f,C3 h) {
  [branch] if((r3owners()&8u)==0u || r3state()==-1 || r3gm()!=3u || (which&6144u)!=6144u ||
     prm2.w<=0 || r3down()<=.70 || f.ok || !f.have || !f.fg || h.err>.20 ||
     h.tz<=.16 || h.tz>=.225 || abs(f.tz-h.tz)>.008)return h.su;
  if(r3bladeMark()!=0 || R3_HILT_MARK!=1 || r3nativePose()!=0 || skin[18].w!=1 ||
     skin[2].w<=0 || skin[2].w>17 || skin[1].w*skin[4].w*skin[7].w*skin[13].w*skin[16].w<=0)return h.su;
  float3 p=dP.xyz+rotR(dR0,dR1,dR2,ray(dT,t))*h.tz;
  float3 rel=p-skin[7].xyz,shift=skin[8].xyz-skin[7].xyz,camera=bP.xyz-dP.xyz;
  float dt2=skin[2].w*skin[2].w,motion=dot(shift,shift);
  float3 l=p-skin[1].xyz,r=p-skin[4].xyz;
  if(rel.y<=.14 || rel.y>=.22 || dot(rel,rel)<.28*.28 || dot(rel,rel)>.36*.36 ||
     min(dot(l,l),dot(r,r))<.32*.32 ||
     motion<=1.6e-9*dt2 || motion>=2.5e-7*dt2 || motion>=.006*.006 ||
     dot(skin[6].xyz,skin[6].xyz)>=1.e-7 || dot(camera-shift,camera-shift)>=.00075*.00075 ||
     dot(bR2.xyz-dR2.xyz,bR2.xyz-dR2.xyz)+dot(bR0.xyz-dR0.xyz,bR0.xyz-dR0.xyz)>=.0005*.0005)return h.su;
  float2 u;float z;
  if(!r3toA(p,u,z) || u.y<0 || u.y>=1 || (u.x>=0 && u.x<1))return h.su;
  float3 old=skin[8].xyz+r3qrot(skin[6],rel);
  float3 v=rotT(bR0,bR1,bR2,old+(camera-(old-p))*.25-bP.xyz);
  if(!(-v.z>1.e-5))return h.su;
  u=proj(bT,v);z=-v.z;
  int2 at=r3texel(true,u);
  if(any(u<0) || any(u>=1) || any(at<1) || any(at>=r3dsz(true)-1))return h.su;
  float2 inv=r3inverseExtent(true);
  [loop] for(int i=0;i<4;++i) {
    float4 d=r3depthGather(true,at+int2(i&1,i>>1),inv);
    if(!all((asuint(d)&62u)==48u && abs(d*z-bP.w)<d*(.0035*z+.00035)))return h.su;
  }
  // Preserve the proven outer footprint. Follow the torso closer
  // only while the color remains in the same measured guide cell.
  float3 c=rotT(bR0,bR1,bR2,old+(camera-(old-p))*.125-bP.xyz);
  float2 adjusted=proj(bT,c);
  return all(r3texel(true,adjusted)==at) ? adjusted : u;
}
// The hero image contains armor, ties and fur as well as hands. At
// chest distance, more than one marked depth sheet can intersect the
// fresh ray. Test the held eye's own surface without a grip transform.
// Regular hits must round trip to the held depth texel including jitter.
// Keep the packed state in the moving body solve. A literal
// zero changed close-sheet depth after optimization.
#if defined(AFW_R3_LOW_EMPTY_MOVE)
#define R3_BODY_STATE hprm.w
#else
#define R3_BODY_STATE r3state()
#endif
#if defined(AFW_R3_LOW_EMPTY) && !defined(AFW_R3_LOW_EMPTY_MOVE)
#define R3_BODY_PAIR_STATE r3state()
#else
#define R3_BODY_PAIR_STATE hprm.w
#endif
bool r3body(float2 t,C3 f,out float delayed,out float2 uv,out float z,out bool fg,out bool fringe,out bool recent) {
  recent=false;delayed=0;uv=0;z=1e30;fg=false;fringe=false;
  if(R3_LAYER || (which&6144u)!=6144u || R3_HELD_MOTION<=.5 || R3_FRESH_MOTION<=.5 || r3gm()!=3u ||
     !r3enabled(16777216u) || dot(bP.xyz-dP.xyz,bP.xyz-dP.xyz)>.004*.004)return false;
  float3 dir=rotR(dR0,dR1,dR2,ray(dT,t));
  if(dir.y>=-.28)return false;
  R3Ray r=r3ray(true,t);
  if(r.dir.z>=-1e-5)return false;
#if defined(AFW_R3_SDR_COMMON) && !defined(AFW_R3_UPRIGHT)
  // The same jittered integer texel always yields the same packed word.
  int2 start=r3texel(true,r.inf);
  float d=r3d(true,start);
  float2 q=r.inf+r.scale*(d/bP.w);
  int2 p=r3texel(true,q);
  [branch] if(any(start!=p))d=r3d(true,p);
#else
  float d=r3d(true,r3texel(true,r.inf));
  float2 q=r.inf+r.scale*(d/bP.w);
  int2 p=r3texel(true,q);
  d=r3d(true,p);
#endif
  if(!(d>1e-7))return false;
#if defined(AFW_R3_LOW_EMPTY) && !defined(AFW_R3_LOW_EMPTY_MOVE)
  // Two world samples without held motion fail all body entries.
  [branch] if(f.ok && !f.fg && (asuint(d)&48u)==0u)return false;
#endif
  uv=r.inf+r.scale*(d/bP.w);
  bool exact=all(r.inf>0) && all(r.inf<1) && all(uv>0) && all(uv<1) && all(r3texel(true,uv)==p);
  z=(-bP.w/d-r.o.z)/r.dir.z;
  if(z<=1e-5)return false;
  fg=(asuint(d)&32u)!=0u;
  if(f.ok && !f.fg && f.tz*1.05+.01<z)return false;
  uint held=asuint(d);
  // Skip the fresh depth read only when the exact body, a small gap
  // and the marked sheath are all excluded, including deferred color.
  [branch] if(!(exact && (fg || (f.ok && f.fg))) &&
      !(!f.ok && fg!=exact && z>.06 && z<.58) &&
      !(exact && f.ok && (held&16u)!=0u && z>.38 && z<.80)) {
    // The measured moving fold can start a texel off the static ray.
    [branch] if(r3bladeMark()!=0 || R3_HILT_MARK!=1 || skin[18].w!=1)return false;
    if((held&63u)!=48u || !f.ok || !f.fg || z<=.110 || z>=.145 || f.tz<=.18 || f.tz>=.245) {
      if(!fg || !f.ok || !f.fg || z<=.110 || z>=.32 || f.tz<=.20 || f.tz>=.245 ||
         (z<.145 && (held&47u)==32u) || R3_BODY_STATE==-1 || prm2.w<=0)return false;
    }
  }
  uint fresh=f.have?asuint(r3d(false,r3texel(false,f.su))):0u;
  // A sheath can lie between the eye and a marked armor seed.
  // The previous ray can propose an unmarked surface, but it must
  // resolve to the current depth at this exact destination pixel.
  [branch] if(exact && !fg && f.ok && (f.fg || (held&16u)!=0u) &&
     z>.38 && z<.80 && f.tz>1.03*z+.01 &&
     (r3owners()&8u)!=0u && skin[2].w>0 && skin[2].w<=50 &&
     ((held|fresh)&14u)==0u && (which&16u)!=0u && prm2.w>0 &&
     prm4.w>.5 && r3enabled(33554432u) && dR0.w==0 && dR1.w==0) {
    R3Ray a=r3ray(false,t);
    float expected=-a.o.z-a.dir.z*z;
    float2 first=a.inf+a.scale/max(.001,expected);
    [branch] if(a.dir.z<-.001 && expected>.1 && all(first>0) && all(first<1)) {
      float d0=r3d(false,r3texel(false,first));
      int2 where=r3texel(false,a.inf+a.scale*(d0/aP.w));
      float d1=r3d(false,where);
      float2 hit=a.inf+a.scale*(d1/aP.w);
      [branch] if(((asuint(d0)|asuint(d1))&46u)==0u &&
          all(abs(float2(d0,d1)*expected-aP.w)<.02*aP.w+.002*float2(d0,d1)) &&
          all(hit>0) && all(hit<1)) {
        bool solved=all(r3texel(false,hit)==where);
#if defined(AFW_R3_SDR_COMMON) && !defined(AFW_R3_UPRIGHT) && !defined(AFW_R3_LOW) && !defined(AFW_R3_NO_BLADE)
#define AFW_R3_BODY_COMPACT 1
#define AFW_BODY_ROWS [loop]
#else
#define AFW_BODY_ROWS [unroll]
#endif
        // Keep the three rows independent in the common SDR resolve.
        // Extrema and marker union still include every sample in order.
        // The ordinary moving case still needs both exact rays.
        float2 inv=r3inverseExtent(true);
        uint4 marks=0;float lo=1e30,hi=0;
        AFW_BODY_ROWS for(int y=-1;y<=3;y+=2)[unroll]for(int x=-1;x<=3;x+=2) {
          float4 nb=r3depthGather(true,p+int2(x,y),inv);
          marks|=asuint(nb);lo=min(lo,r3min4(nb));hi=max(hi,r3max4(nb));
        }
        uint tile=marks.x|marks.y|marks.z|marks.w;
        bool full=(tile&46u)==0u && lo*1.035>d && hi<1.035*d;
        if(solved && full) {
          recent=((held|asuint(d1))&16u)!=0u;
          if(recent)uv=hit;
          z=(-aP.w/d1-a.o.z)/a.dir.z;
          return true;
        }
        // Keep the previous ray only on a stationary sheet. For mild
        // motion both inverse rays must agree exactly, and only the fresh
        // sheet can supply color and depth. Never extend across a deep gap.
        float3 l0=hR1.xyz-hR0.xyz,r0=hprm2.xyz-hT.xyz,body=skin[7].xyz-skin[8].xyz;
        float hand=max(dot(l0,l0),dot(r0,r0)),chest=dot(body,body);
        bool quiet=R3_BODY_PAIR_STATE==-1 && hand<.0005*.0005 && chest<.003*.003 && hi<1.01*d &&
           ((tile|fresh|asuint(d0)|asuint(d1))&30u)==0u &&
           (solved || (full && abs(d1-d0)<.01*d1 &&
             all(abs(r3gridUV(false,hit)-(float2(where)+.5))<=.6)));
        bool moving=R3_BODY_PAIR_STATE!=-1 && solved && hand<.004*.004 && chest<.004*.004 &&
           ((held|asuint(d1))&16u)!=0u && (tile&14u)==0u && lo*2>d && hi<1.035*d;
        [branch] if(f.fg && (quiet || moving) && r3bladeMark()==0 && skin[7].w>0 && r3nativePose()==0 &&
           dot(hP.xyz,hP.xyz)<.000001 && dot(hR2.xyz,hR2.xyz)<.000001 &&
           dot(skin[6].xyz,skin[6].xyz)<.000001) {
          uint4 aMarks=0;float lowA=1e30,highA=0;
          float2 invA=r3inverseExtent(false);
          AFW_BODY_ROWS for(int y=-1;y<=3;y+=2)[unroll]for(int x=-1;x<=3;x+=2) {
            float4 nb=r3depthGather(false,where+int2(x,y),invA);
            aMarks|=asuint(nb);lowA=min(lowA,r3min4(nb));highA=max(highA,r3max4(nb));
          }
          uint bits=aMarks.x|aMarks.y|aMarks.z|aMarks.w;
          // If the fresh solve alternates across a texel boundary,
          // allow just a tenth of a pixel beyond the sampled footprint.
          [branch] if((bits&(moving?14u:30u))==0u && highA*expected<1.035*aP.w &&
              (full || ((bits&32u)==0u && lowA*expected*1.035>aP.w))) {
            uint4 inner=0;float lowB=1e30;
            [unroll]for(int y=0;y<=1;++y)[unroll]for(int x=0;x<=1;++x) {
              float4 nb=r3depthGather(true,p+int2(x,y),inv);
              inner|=asuint(nb);lowB=min(lowB,r3min4(nb));
            }
            if(((inner.x|inner.y|inner.z|inner.w)&32u)==0u && lowB*(moving?1.035:1.01)>d) {
              if(moving) {
                recent=true;
                uv=hit;
                z=(-aP.w/d1-a.o.z)/a.dir.z;
              }
              return true;
            }
          }
        }
      }
    }
  }
#undef AFW_BODY_ROWS
#if defined(__SHADER_TARGET_MAJOR)
  // A static retry can land on backing cloth. The earlier angular
  // sample can propose the moving fold, subject to full tracking below.
  [branch] if(r3bladeMark()==0 && R3_HILT_MARK==1 && skin[18].w==1 && R3_BODY_STATE!=-1) {
    [branch] if(fg && f.ok && f.fg && (fresh&63u)==49u && f.tz>.20 && f.tz<.245 &&
                prm2.w>0 && z>.110 && z<.32 && (z>=.145 || (held&47u)!=32u)) {
      // Keep the address local to this rare path. The tracked starter
      // still requires the original (unclamped) ray inside both axes.
      float angular=r3d(true,r3texel(true,saturate(r.inf)));
      if((asuint(angular)&63u)==48u && angular>1e-7) {
        float nearZ=(-bP.w/angular-r.o.z)/r.dir.z;
        if(nearZ>.110 && nearZ<.145 && f.tz>nearZ+.048) {
          d=angular;held=asuint(d);z=nearZ;uv=q;exact=false;
        }
      }
    }
  }
#else
  // FXC fails when the four ray results merge at once in this branch.
  // Merge the selected word instead and derive the ray from it. The
  // eligible replacement has a different tag or depth by construction.
  // Keep a separate candidate word until the static retry and the
  // original angular hit have both passed the proposal tests.
  float choice=d;
  [branch] if(r3bladeMark()==0 && R3_HILT_MARK==1 && skin[18].w==1 && R3_BODY_STATE!=-1 &&
     fg && f.ok && f.fg && (fresh&63u)==49u && f.tz>.20 && f.tz<.245 &&
     prm2.w>0 && z>.110 && z<.32 && (z>=.145 || (held&47u)!=32u)) {
    float angular=r3d(true,r3texel(true,saturate(r.inf)));
    float nearZ=(-bP.w/max(angular,1e-7)-r.o.z)/r.dir.z;
    choice=(asuint(angular)&63u)==48u && angular>1e-7 &&
           nearZ>.110 && nearZ<.145 && f.tz>nearZ+.048?angular:d;
  }
  bool changed=asuint(choice)!=held;
  d=choice;held=asuint(d);z=(-bP.w/d-r.o.z)/r.dir.z;
  uv=changed?q:uv;exact=exact && !changed;
#endif
  // A translating torso can expose a larger near fold even when
  // both guides are opaque. Both movers must be marked independently.
  bool lateral=R3_BODY_STATE==0 && prm2.w>0 && f.ok && f.fg &&
               (held&62u)==48u && (fresh&62u)==48u && z<.12 &&
               f.tz<.20 && f.tz>z+.02 && dot(skin[6].xyz,skin[6].xyz)<1.e-8;
  // A sheathed chest can move less than one guide texel while
  // revealing a much farther layer in the opposite eye.
  bool chest=!lateral && z>.110 && (held&47u)==32u && (fresh&47u)==33u &&
             ((held|fresh)&16u)!=0u && z<.145 && f.tz>.18 && f.tz<.245 && f.tz>z+.048;
  bool partial=lateral || (prm2.w>0 && ((held|fresh)&15u)!=0u);
  // The lower chest can cross the near plane on a vertical nod.
  // Require an opaque mover in B and the separate torso proof below.
  bool nod=R3_BODY_STATE==0 && (held&63u)==48u && (fresh&63u)==49u &&
           z<.12 && f.tz<.16 && f.tz>z+.02;
  // The untracked ray can step to a neighboring texel on a near
  // fold. Permit that start only when the tracked ray below locks
  // to one texel, with the whole moving footprint supporting it.
  bool adjacent=chest && (held&63u)==48u && (fresh&63u)==49u &&
      all(uv>0) && all(uv<1) && all(r.inf>0) && all(r.inf<1) && all(q>0) && all(q<1) &&
      all(abs(r3texel(true,uv)-p)<=1);
  // With both grips parked, static chest cloth can be absent from
  // the other eye. Keep one continuous surface behind the sword.
  bool parkedFold=r3state()==-1 && r3bladeMark()==1 && R3_HILT_MARK==0 &&
      (held&63u)==32u && (fresh&63u)==33u && z>.12 && z<.15 &&
      f.tz>.15 && f.tz<.2 && f.tz>z+.03;
  // At the last garment column the usual held candidate may land on
  // the distant scene. Track one column inward and verify both sides.
#ifdef AFW_R3_BODY_COMPACT
  // A nonzero marked fresh word already requires f.have.
  bool hem=r3state()==-1 && !f.ok && f.fg && f.err>8. &&
#else
  bool hem=r3state()==-1 && !f.ok && f.have && f.fg && f.err>8. &&
#endif
      (held&62u)==48u && (fresh&62u)==48u && z>.175 && z<.225 &&
      f.tz>.15 && f.tz<.215 && abs(f.tz-z)<.035;
  [branch] if(partial && !((exact || adjacent) && fg && (f.ok || hem) && f.fg && (fresh&32u)!=0u && ((held|fresh)&46u)==32u &&
     z>dP.w && z<.25 && (hem || f.tz-z>.03*f.tz+.005) && f.tz<.60 &&
     (R3_BODY_STATE==-1 || nod || lateral || chest) && (r3owners()&8u)!=0u && (which&16u)!=0u &&
     (parkedFold || (r3bladeMark()==0 && (R3_HILT_MARK==1 || (lateral && R3_HILT_MARK==0)))) &&
     prm4.w>.5 && r3enabled(33554432u) && dR0.w==0 && dR1.w==0))return false;
  fringe=exact && z>.8 && (r3owners()&8u)!=0u && skin[2].w>0 && skin[2].w<=34 &&
         (!f.ok || f.tz>.8) && (fg || (f.ok && f.fg)) && ((held|fresh)&16u)==0u;
  [branch]if(fringe) {
    float3 l0=hR1.xyz-dP.xyz,r0=hprm2.xyz-dP.xyz;
    float d2=dot(dir,dir);
    float3 la=l0-dir*clamp(dot(l0,dir)/d2,.06,.46);
    float3 ra=r0-dir*clamp(dot(r0,dir)/d2,.06,.46);
    fringe=min(dot(la,la),dot(ra,ra))>.14*.14;
    float3 p0=dP.xyz+dir*.22;
    if(skin[7].w && length(p0-skin[7].xyz)>.41)fringe=false;
  }
  bool motion=((held|fresh)&16u)!=0u;
  float3 P=dP.xyz+dir*z;
  float3 l=P-hR1.xyz,rh=P-hprm2.xyz;
  float3 local=P-.5*(aP.xyz+dP.xyz);
  float3 dl=hR1.xyz-hR0.xyz,dr=hprm2.xyz-hT.xyz;
  float3 pair=r3qrot(hP,hT.xyz-hR0.xyz)-(hprm2.xyz-hR1.xyz);
  float distance2=max(dot(dl,dl),dot(dr,dr));
  bool together=dot(pair,pair)<.0005*.0005 && abs(dot(hP,hR2))>.999999 && distance2<.012*.012;
  bool settled=together && R3_BODY_STATE<-.5 && R3_BODY_STATE>-1.5 && distance2<.0005*.0005 &&
                dot(bP.xyz-dP.xyz,bP.xyz-dP.xyz)<.001*.001;
  bool close=local.y<-.055 && local.y>-.55 && dot(local.xz,local.xz)<.31*.31 &&
             min(dot(l,l),dot(rh,rh))>.26*.26;
  // At rest even a motion mark can alternate on a stationary surface.
  // A low coverage bit can still describe continuous armor close to
  // the wearer. A closer fold in A may hide it only if the blocker
  // is independently visible on another ray in B.
  [branch] if(partial) {
    float2 travel=(uv-t)*sz.xy;
    float3 rel=P-skin[7].xyz,shift=skin[8].xyz-skin[7].xyz+r3qrot(skin[6],rel)-rel;
    // A close, moving garment can remain visible through the near
    // clip interval while the other eye sees only its backing.
    bool rim=R3_BODY_STATE==-1 && (held&62u)==48u && (fresh&62u)==48u && ((fresh|held)&1u)!=0u &&
             f.tz>.145 && f.tz<.185 && f.tz>z+.048 &&
             z>dP.w+.0002 && z<dP.w+.005 &&
             dot(shift,shift)>.00015*.00015 && dot(rel,rel)>.315*.315 &&
             min(dot(l,l),dot(rh,rh))>.44*.44;
    [branch] if(parkedFold) {
      float3 grip=P-skin[10].xyz,blade=skin[18].xyz-skin[10].xyz;
      if(!(settled && exact && skin[2].w<=17 && dot(pair,pair)<.0001*.0001 &&
           distance2<.0001*.0001 && dot(bP.xyz-dP.xyz,bP.xyz-dP.xyz)<.0001*.0001 &&
           dot(shift,shift)<.0006*.0006 && dot(skin[6].xyz,skin[6].xyz)<.00018*.00018 &&
           dot(rel,rel)>.25*.25 && dot(rel,rel)<.31*.31 &&
           min(dot(l,l),dot(rh,rh))>.30*.30 && dot(grip,grip)>.25*.25 &&
           dot(grip,blade)<0.))return false;
    }
    // A parked camera can see an outer garment fold that lies past
    // the other eye. Resolve its small displacement through the torso
    // over the same 25 measured samples as the moving fold.
    bool rest=!motion && z>dP.w+.0002 && z<.115 && f.tz>.24 &&
        dot(bP.xyz-dP.xyz,bP.xyz-dP.xyz)<1.e-10 &&
        distance2<1.e-8 && dot(shift,shift)<.00025*.00025 && dot(skin[6].xyz,skin[6].xyz)<.00018*.00018 &&
        dot(rel,rel)>.315*.315 && min(dot(l,l),dot(rh,rh))>.40*.40 &&
        (dot(skin[8].xyz-skin[7].xyz,skin[8].xyz-skin[7].xyz)>=1.e-8 || z<=dP.w+.002);
    bool travelProof=nod || lateral,track=hem || rim || (chest && dot(shift,shift)>.00015*.00015) || travelProof || rest || z<=dP.w+.002;
    if(!((exact || track) && together && close && skin[18].w==1 && skin[5].w==0 &&
         skin[2].w>0 && skin[2].w<=24 && skin[7].w>0 &&
         dot(skin[6].xyz,skin[6].xyz)<(nod?.000004:.000001) && dot(rel,rel)<.45*.45 &&
         max(dot(hP.xyz,hP.xyz),dot(hR2.xyz,hR2.xyz))<.000001))return false;
    // A shallow motion right at the near plane needs a tracked hit
    // on the same guide texel and a wider marked neighborhood.
    float2 hit=uv;float depthHit=z;
    float heldZ=bP.w/d;
    [branch] if(track) {
      float eye=dot(bP.xyz-dP.xyz,bP.xyz-dP.xyz);
      if(!(skin[2].w<=17 && dot(pair,pair)<.0001*.0001 &&
           (rest || ((chest || eye>.0001*.0001) && dot(shift,shift)>.00015*.00015))))return false;
      if(chest) {
        float3 residual=shift+dl;
        if(!(min(dot(l,l),dot(rh,rh))>.41*.41 &&
             dot(rel,rel)>.29*.29 && dot(rel,rel)<.35*.35 && distance2<.002*.002 &&
             dot(shift,shift)<.002*.002 && dot(skin[6].xyz,skin[6].xyz)<.00018*.00018 &&
             dot(residual,residual)<.0009*.0009 && eye<.002*.002))return false;
      } else if(lateral) {
        // Both measured wrists must share the torso translation.
        float3 residual=shift+dl;
        if(!(min(dot(l,l),dot(rh,rh))>.44*.44 && dot(rel,rel)<.35*.35 &&
             distance2<.004*.004 && dot(shift,shift)<.004*.004 &&
             dot(residual,residual)<.0005*.0005 && dot(shift,bP.xyz-dP.xyz)>0.))return false;
      } else if(nod) {
        if(!(min(dot(l,l),dot(rh,rh))>.44*.44 && dot(rel,rel)<.315*.315 &&
             distance2<.002*.002 && dot(shift,shift)<.002*.002))return false;
      } else if(hem) {
        if(!(dot(rel,rel)>.29*.29 && dot(rel,rel)<.36*.36 &&
             min(dot(l,l),dot(rh,rh))>.40*.40 &&
             distance2<.001*.001 && dot(shift,shift)<.0007*.0007 &&
             dot(skin[6].xyz,skin[6].xyz)<.00018*.00018 && eye<.001*.001))return false;
      } else if(!((rest || rim || ((held&63u)==49u && (fresh&63u)==48u)) &&
             dot(rel,rel)<.36*.36 && distance2<.001*.001 &&
             eye<.0006*.0006 && dot(shift,shift)<.0006*.0006))return false;
      float3 probe=rotT(bR0,bR1,bR2,P+shift-bP.xyz),v=rotT(bR0,bR1,bR2,r3qrot(skin[6],dir));
      if(!(probe.z<-.05 && v.z<-.5))return false;
      float2 aim=proj(bT,probe);
      if(any(aim<0) || any(aim>=1))return false;
      float measured=r3d(true,r3texel(true,aim));
      // A partially covered moving edge can resolve to a solid texel
      // just behind it. Require both initial coverage marks and ignore
      // the tag bits when comparing reverse depth. Lateral translation
      // still allows both transitions. All 25 taps must retain motion.
      bool clears=rim && (fresh&held&1u)!=0u && (asuint(measured)>>6)<(held>>6);
      if(((asuint(measured)^held) & ((lateral || clears)?62u:63u))!=0u || !(measured>1.e-7))return false;
      heldZ=bP.w/measured;
      float adjust=(-heldZ-probe.z)/v.z;
      depthHit=z+adjust;
      if(!(depthHit>dP.w+.0002 && depthHit<=(hem?.225:chest?.145:(travelProof || rest)?.12:rim?dP.w+.005:dP.w*(1.+R3_STALE)) &&
           heldZ>bP.w+.0002 && heldZ<=(hem?.225:chest?.145:(travelProof || rest)?.12:rim?bP.w+.005:bP.w*(1.+R3_STALE)) && abs(adjust)<(hem?.002:chest?.060*depthHit:lateral?R3_STALE*depthHit:.0007)))return false;
      hit=proj(bT,probe+v*adjust);
      // At most one more measured step across a guide boundary.
      // The new sample must have the same owner and lock exactly.
      [branch] if(any(r3texel(true,hit)!=r3texel(true,aim))) {
        if(!chest || (held&63u)!=48u || (fresh&63u)!=49u || any(hit<0) || any(hit>=1) ||
           any(abs(r3texel(true,hit)-r3texel(true,aim))>1))return false;
        int2 next=r3texel(true,hit);
        float m=r3d(true,next);
        if((asuint(m)&63u)!=48u || !(m>1e-7))return false;
        float z2=bP.w/m;
        if(!(abs(z2-heldZ)<.0015 && z2>bP.w+.0002 && z2<=.145))return false;
        heldZ=z2;adjust=(-heldZ-probe.z)/v.z;depthHit=z+adjust;
        if(!(depthHit>dP.w+.0002 && depthHit<=.145 && abs(adjust)<.060*depthHit))return false;
        hit=proj(bT,probe+v*adjust);
        if(any(r3texel(true,hit)!=next))return false;
      }
      float2 drift=(hit-t)*sz.xy;
      if(chest ? dot(drift,drift)>36. : travelProof ? (drift.y<6. || abs(drift.x)>(lateral?.60:.4)*drift.y || dot(drift,drift)>(lateral?1024.:4096.)) : dot(drift,drift)>36.)return false;
    } else if(!parkedFold && !(settled && dot(shift,shift)<.001*.001*z*z &&
        dot(travel,travel)<.04 && dot(skin[8].xyz-skin[7].xyz,skin[8].xyz-skin[7].xyz)<.0001*.0001))return false;
    float2 a;float expected;
    if(!r3toA(dP.xyz+dir*depthHit,a,expected) || a.y<0 || a.y>=1)return false;
    [branch] if(a.x>=0 && a.x<1) {
      if(((held|fresh)&16u)!=0u || parkedFold || rest)return false;
      float raw=r3d(false,r3texel(false,a));
      if(!((asuint(raw)&62u)==32u && raw*(expected*.985-.005)>aP.w))return false;
      float3 cover=aP.xyz+(P-aP.xyz)*(aP.w/(raw*expected));
      float3 v=rotT(bR0,bR1,bR2,cover-bP.xyz);
      if(!(-v.z>1e-5))return false;
      float2 other=proj(bT,v);
      if(any(other<0) || any(other>=1) || abs(other.x-uv.x)*sz2.z<=2.)return false;
      float occluder=r3d(true,r3texel(true,other));
      if(!((asuint(occluder)&62u)==32u && abs(occluder*v.z+bP.w)<.001*occluder))return false;
    }
    int2 at=r3texel(true,hit);int width=(track || parkedFold) && !hem?3:1;
    if(any(at<width) || any(at>=r3dsz(true)-width))return false;
    [branch] if(hem) {
      int dx=a.x<0.?-2:2;
#ifdef AFW_R3_BODY_COMPACT
      // Hem depth excludes the adjacent-fold case. Its exact ray
      // is inside both axes. Form the integer address only here.
      int2 anchor=r3texel(true,saturate(r.inf));
#else
      int2 anchor=r3texel(true,r.inf);
#endif
      if(at.x+dx<0 || at.x+dx>=r3dsz(true).x || (hit.x-t.x)*dx>=0.)return false;
      if((at.x-anchor.x)*dx!=-2 || abs(at.y-anchor.y)>1)return false;
      [unroll]for(int off=-1;off<=1;++off) {
        float raw=r3d(true,at+int2(dx,off));
        if(!((asuint(raw)&62u)==0u && raw>1.e-7 && raw*.8<bP.w))return false;
      }
    }
#ifndef AFW_R3_LOW
    // The low profile always has a drawn blade, which excludes this case.
    // Steep slopes on a moving chest may bring the outer taps a little
    // closer. Require the held mesh depth to support the tracked center.
    bool steep=false;
    [branch] if(track && chest && r3state()==0 && (held&fresh&16u)!=0u && f.tz>.20 && f.err<.25) {
      float4 anchor=r3seed(true,int2(t*sz.xy)/2);
      steep=(uint)floor(anchor.w)==5u && abs(anchor.z-depthHit)<.0005;
    }
#endif
    float2 inv=r3inverseExtent(true);
    [loop]for(int i=0;i<((track || parkedFold) && !hem?8:4);++i) {
      int2 tap=int2(i&1,(i>>1)&1);
      float4 n=r3depthGather(true,at+(i<4?tap:tap*5-2),inv);
#ifdef AFW_R3_LOW
      if(!all((asuint(n)&((track || parkedFold)?62u:46u))==((track || parkedFold)?(held&62u):32u) &&
              abs(n*heldZ-bP.w)<n*((track && chest)?.014*(heldZ+.1):.006*heldZ+.0006)))return false;
#else
      float margin=(track && chest)?.014*(heldZ+.1):.006*heldZ+.0006;
      float4 dz=n*heldZ-bP.w;
      float nearMargin=steep && i>=4?.022*(heldZ+.1):margin;
      if(!all((asuint(n)&((track || parkedFold)?62u:46u))==((track || parkedFold)?(held&62u):32u) &&
              dz>-n*margin && dz<n*nearMargin))return false;
#endif
    }
    uv=hit;z=depthHit;
    return true;
  }
  // When leaning, both grips can stay still while a tracked collar moves.
  // A motion bit alone cannot distinguish this from a hand crossing.
  // Limit the exception to a short, coherent change of chest pose below
  // the eyes and away from the grips. Verify the transformed held depth.
  [branch] if((fresh&held&16u)!=0u && exact && fg && close && z<.26 && together && (R3_BODY_STATE==-1 || dot(pair,pair)<.0001*.0001) &&
              dot(hP.xyz,hP.xyz)<.000001 && distance2<.004*.004 &&
              dot(bP.xyz-dP.xyz,bP.xyz-dP.xyz)>.0001*.0001 &&
              (r3owners()&8u)!=0u && skin[2].w>0 && skin[2].w<=34 && skin[7].w!=0 &&
              length(P-skin[7].xyz)<.36 &&
              f.ok && f.fg && f.tz>z-.036 && f.tz<z-.010 && f.tz<dP.w+.055 && abs(lerp(aT.x,aT.y,f.su.x))>.86) {
    float3 old=skin[8].xyz+r3qrot(skin[6],P-skin[7].xyz);
    float3 v=rotT(bR0,bR1,bR2,old-bP.xyz);
    float2 aim=proj(bT,v);
    int2 at=r3texel(true,aim),dims=r3dsz(true);
    float sampleD=r3d(true,at);
    float2 travel=(aim-uv)*float2(dims);
    float3 fp=dP.xyz+dir*f.tz,fl=fp-hR1.xyz,fr=fp-hprm2.xyz;
    float travel2=dot(old-P,old-P);
    [branch] if(-v.z>.05 && all(at>=1) && all(at<dims-1) &&
       travel2<.004*.004 && travel2>.0004*.0004 && dot(travel,travel)>.25 &&
       min(dot(fl,fl),dot(fr,fr))>.26*.26 &&
       abs(v.z*sampleD+bP.w)<sampleD*(.005*z+.0005) &&
       (asuint(sampleD)&(prm2.w>0?47u:32u))==32u) {
      float dx=(f.su.x<.5?1:-1)/((aT.y-aT.x)*f.sz);
      float a0=r3d(false,r3texel(false,f.su+float2(.009*dx,0)));
      float a1=r3d(false,r3texel(false,f.su+float2(.018*dx,0)));
      float a2=r3d(false,r3texel(false,f.su+float2(.027*dx,0)));
      if(((asuint(a0)&asuint(a1)&asuint(a2))&32u)!=0u &&
         min(a0,min(a1,a2))*(z-.004)>aP.w &&
         max(a0,max(a1,a2))-min(a0,min(a1,a2))>.004*a0 &&
         abs(a0*f.sz-aP.w)<a0*.005 && abs(a1*f.sz-aP.w)<a1*.009 &&
         abs(a2*f.sz-aP.w)<a2*.012) {
        float3 center=skin[8].xyz+r3qrot(skin[6],fp-skin[7].xyz);
        float3 b=rotT(bR0,bR1,bR2,center-bP.xyz);
        float2 mid=proj(bT,b);
        float x=(f.su.x<.5?1:-1)/((bT.y-bT.x)*-b.z);
        float c0=r3d(true,r3texel(true,mid-float2(.013*x,0)));
        float c1=r3d(true,r3texel(true,mid+float2(.013*x,0)));
        float c2=r3d(true,r3texel(true,mid+float2(.026*x,0)));
        float c3=r3d(true,r3texel(true,mid+float2(.040*x,0)));
        if((((asuint(c0)&asuint(c1)&asuint(c2))&32u)!=0u) &&
           max(c0,max(c1,c2))*(-b.z+.006)<bP.w && c3*(-b.z+.004)<bP.w &&
           (fp.y-skin[7].y)>.20 && (fp.y-skin[7].y)<.36 && f.su.y>.69 && r3foldSupport(f)){
          fringe=true;uv=aim;
        }
      }
    }
  }
  [branch] if(motion && f.ok && f.fg) {
    // The old slot format has no elapsed time. A long hitch makes
    // absence in the earlier eye unreliable as a visibility test.
    if((r3owners()&8u)==0u || !(skin[2].w>0 && skin[2].w<=34))return false;
    if(abs(lerp(aT.x,aT.y,f.su.x))<1.0 || f.err>.25)return false;
    bool turning=together && dot(hP.xyz,hP.xyz)>=.000001 && dot(bR2.xyz-dR2.xyz,bR2.xyz-dR2.xyz)>=.000004;
    if(turning && (z>.24 || min(dot(l,l),dot(rh,rh))<.35*.35))return false;
    if((!settled && !turning) || !fg || !exact || !close || (!turning && (held&16u)!=0u) || f.tz*1.05+.01>=z)return false;
    float3 fp=dP.xyz+dir*f.tz,fl=fp-hR1.xyz,fr=fp-hprm2.xyz;
    if(min(dot(fl,fl),dot(fr,fr))<(turning?.35*.35:.26*.26))return false;
    bool textureOnly;
    bool smallTurn=(held&16u)==0u && distance2<=.004*.004 && skin[2].w<=17;
    bool ok=r3plate(P,p,d,turning,uv,smallTurn,textureOnly);
    [branch] if(ok) {
      if(r3movingCrossing(fp))return false;
    }
    // Without a verified short round trip, a movement disagreement
    // retains the fresh depth even if the held eye's color is valid.
    if(textureOnly)z=f.tz;
    return ok;
  }
  // Allow a marked gap on a coherent camera turn only. If the fresh
  // eye sees a moving hand or garment, it retains ownership.
  if(motion && (!together || dot(hP.xyz,hP.xyz)<.000001 || dot(bR2.xyz-dR2.xyz,bR2.xyz-dR2.xyz)<.000004))return false;
  // A turn sometimes exposes the side of a sleeve beyond the
  // opposite view. Only extend the torso when A has no hit and
  // cannot see this position. B must match exactly.
  [branch] if((r3owners()&8u)!=0u && skin[2].w>0 && skin[2].w<=34 &&
              !f.ok && !close && fg && exact && together && local.y<-.055 && local.y>-.55 &&
              dot(local.xz,local.xz)<.33*.33 && min(dot(l,l),dot(rh,rh))>.26*.26 &&
              dot(bR2.xyz-dR2.xyz,bR2.xyz-dR2.xyz)>=.000004) {
    float2 af;float az;
    if(r3toA(P,af,az) && (any(af<0) || any(af>=1)))delayed=z;
  }
  // The last texel of a knot can lose its body flag between depth
  // phases. Repair it only with independent marker evidence, below
  // the head and away from both controllers. A short turn can also
  // expose a thin strip beyond both source frusta.
  [branch] if(!f.ok && (fg!=exact) && together && close && z>.06 && z<.58 && all(abs((q-uv)*sz.xy)<=2) &&
              all(abs((uv-saturate(uv))*sz.xy)<=min(40.0,sz.xy*.017))) {
    int2 pc=clamp(p,int2(0,0),r3dsz(true)-1);
    bool marker=fg;
    if(!marker) {
      uint adjacent=asuint(r3d(true,pc+int2(1,0))) | asuint(r3d(true,pc+int2(-1,0))) |
                    asuint(r3d(true,pc+int2(0,1))) | asuint(r3d(true,pc+int2(0,-1)));
      marker=(adjacent&32u)!=0u;
    }
    float2 af;float az;
    if(marker && r3toA(P,af,az)) {
      bool inA=all(af>0) && all(af<1);
      float ad=r3d(false,r3texel(false,af));
      bool clipped=any(uv<0) || any(uv>=1);
      bool valid=inA ? ad>1e-7 && (asuint(ad)&(prm2.w>0?47u:32u))==32u : fg;
      if(inA && valid) {
        // Test the actual visible surface in A. A nearer hand can
        // occlude even a good held sample at this projected location.
        float3 freshP=aP.xyz+(P-aP.xyz)*(aP.w/(ad*az));
        float3 lf=freshP-hR1.xyz,rf=freshP-hprm2.xyz;
        if(min(dot(lf,lf),dot(rf,rf))<.22*.22 || az*ad>1.05*aP.w+.01*ad)valid=false;
      }
      if(valid && !clipped && !exact) {
        float center=r3d(true,r3texel(true,uv));
        valid=(asuint(center)&(prm2.w>0?47u:32u))==32u && abs(center-d)<d*.08;
      }
      if(valid && clipped) {
        // Require a second sample at this depth inward from the
        // boundary. Never extend a single marked silhouette texel.
        int2 inward=int2(uv.x<0?2:uv.x>=1?-2:0,uv.y<0?2:uv.y>=1?-2:0);
        float other=r3d(true,pc+inward);
        valid=(asuint(other)&(prm2.w>0?47u:32u))==32u && abs(other-d)<d*.08;
      }
      if(valid) {uv=saturate(uv);return true;}
    }
  }
  if(!exact || (!fg && !(f.ok && f.fg)))return false;
  // With a settled rig the marked fur can carry the underlying
  // floor depth. Keep that eye's actual contour instead of dilating it.
  if(settled && !motion)return true;
  if(f.ok && f.fg) {
    float3 freshP=dP.xyz+dir*f.tz,lf=freshP-hR1.xyz,rf=freshP-hprm2.xyz;
    if(min(dot(lf,lf),dot(rf,rf))<.22*.22)return false;
  }
  // In motion restrict the exception to the chest below the eye
  // midpoint or a stationary depth-matched mask seam.
  bool torso=fg && close;
  bool seam=f.ok && (f.fg!=fg) && abs(f.tz-z)<.03*min(f.tz,z)+.01;
  if(!torso && !(seam && !motion))return false;
  return true;
}
#undef R3_BODY_STATE
#undef R3_BODY_PAIR_STATE
// Fresh visibility is authoritative. A highlight can be bright in one
// eye and absent from the other even on completely stationary material.
// Map the fresh hit to its location in this eye's previous image instead
// of borrowing the opposite eye's lighting for a frame. Never move Z.
float2 r3link(float3 p,float3 start,float3 end) {
  float3 r=end-start;float s=dot(p-start,r)/max(dot(r,r),1e-8);
  return float2(length(p-(start+ saturate(s)*r)),s);
}
// The old ray can cross haze while the displaced texel is clear.
// Use fractional coverage from both guides and taper toward the ray's
// maximum travel. Only the displaced contribution can change. Both colors
// come from the same eye, whose original visibility and depth stay intact.
float3 r3armorColor(float2 fresh,float2 prev,float2 uv,float3 original,float3 lit) {
  float2 shift=uv-prev;
  float d=dot(shift,shift);
  [branch] if(d>2.25e-6) {
    [branch] if(d>=1.e-4)return original;
    float support=1.-smoothstep(4.e-6,1.e-4,d);
    float coverRisk=saturate(15.*max(r3cover(false,fresh),r3cover(true,prev)));
    float3 prevCode=afwDecision(original),litCode=afwDecision(lit);
    float change=dot(abs(litCode-prevCode),float3(.2126,.7152,.0722));
    float weight=rsqrt(1.+256.*change*change);
    support*=lerp(1.,weight,coverRisk*smoothstep(2.25e-6,1.6e-5,d));
    return afwDecisionLerp(original,lit,support,prevCode,litCode);
  }
  return lit;
}
// The shaded side of a sheathed hilt can differ between eyes even
// when both depth solutions are correct. Preserve the current surface.
// Require the stationary and socket-tracked rays to agree on color.
bool r3seatedColor(C3 f,C3 h,float z,inout float3 color) {
  if(!h.ok || h.fg || f.fg || f.err>.20 || h.err>.20 || !(z>.13 && z<.30 && z==f.tz) ||
     R3_LAYER || r3gm()!=3u || (which&6160u)!=6160u || prm2.w<=0 || prm3.z<=.5 || tprm2.w<=.5 ||
     !r3enabled(16777216u) || !r3enabled(33554432u))return false;
  float3 shift=skin[10].xyz-skin[11].xyz;
  if(!(r3bladeMark()==0 && R3_HILT_MARK==1 && r3nativePose()==0 && skin[18].w==1 &&
       skin[2].w>0 && skin[2].w<=24 && dot(shift,shift)<.0025*.0025 && dot(skin[9].xyz,skin[9].xyz)<.0001 &&
       abs(f.tz-h.tz)<.0025))return false;
  float3 axis=skin[18].xyz-skin[10].xyz;
  float3 off=aP.xyz+rotR(aR0,aR1,aR2,ray(aT,f.su))*f.sz-skin[10].xyz;
  float l=dot(axis,axis),s=dot(off,axis)/max(l,1.e-8);
  if(!(l>.11*.11 && l<.60*.60 && s>=0 && s<=1.03 && dot(off-axis*s,off-axis*s)<.090*.090*l))return false;
  int2 a=r3texel(false,f.su);
  float m=r3d(false,a);
  if((asuint(m)&63u)!=17u || (asuint(r3d(true,r3texel(true,h.su)))&63u)!=17u)return false;
  float3 v=rotT(bR0,bR1,bR2,skin[11].xyz+r3qrot(skin[9],off)-bP.xyz);
  if(!(v.z<-bP.w))return false;
  float2 at=proj(bT,v);
  if(any(at<0) || any(at>=1))return false;
  float2 step=(at-h.su)*sz.xy;
  float travel=dot(step,step);
  if(travel>=24.*24.)return false;
  int2 b=r3texel(true,at);
  float n=r3d(true,b);
  if((asuint(n)&63u)!=17u || !(abs(-n*v.z-bP.w)<.001*n))return false;
  float3 old=r3plain(true,at),prior=afwDecision(old),now=afwDecision(color);
  float3 nominal=afwDecision(r3plain(true,h.su)),gap=prior-now,err=abs(nominal-prior);
  float span=max(abs(gap.x),max(abs(gap.y),abs(gap.z)));
  float risk=max(err.x,max(err.y,err.z));
  float3 lum=float3(54,183,19)/256.;
  float y=abs(dot(gap,lum)),common=min(y,abs(dot(nominal-now,lum)));
  // As the tracked point crosses more texels require a stronger
  // shared contrast. Bound the channel shift with one common weight.
  float threshold=8.+4.*saturate((travel-36.)/108.);
  if(!(risk<8./255. && common>threshold/255. && span<48./255. && span<1.5*y))return false;
  if(!r3seatTile(false,a,m,true) || !r3seatTile(true,b,n,true,.005))return false;
  float support=saturate((8.-255.*risk)*.25)*saturate((255.*common-threshold)*.25)*
                saturate((48.-255.*span)/16.)*saturate(3.-2.*span/y);
  color=afwDecisionLerp(color,old,support*min(.5,(6./255.)/span),now,prior);
  return true;
}
// A moving flag can cover the wrap even while the hand is steady.
// Require the same measured surface in both eyes, separate from the
// selected glove. When both selected depths agree only color can change.
bool r3gripContact(C3 f,C3 h,float2 t,bool glove,float3 original,out float weight) {
  weight=1;
#if !defined(AFW_R3_UPRIGHT)
  if(r3state()!=-1 || r3bladeMark()==0 || r3nativePose()!=0 || !h.ok || h.err>.20 ||
     (h.fg && (!glove || h.tz<.235 || h.tz>.30 || h.err>.02 || f.err>1. ||
               f.tz-h.tz>.03 || f.tz-h.tz<.012 || r3down()<.42)) ||
#else
  if(r3state()!=-1 || r3bladeMark()==0 || r3nativePose()!=0 || !h.ok || h.fg || h.err>.20 ||
#endif
     !(h.tz>.11 && h.tz<.32 && prm2.w>0 && R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5) ||
     (which&6144u)!=6144u || !r3enabled(33554432u) ||
     (glove?!(f.fg && f.tz>h.tz+.006 && f.tz<h.tz+.05):(f.fg || abs(f.tz-h.tz)>.0015)))return false;
  float3 tool=skin[10].xyz-skin[11].xyz,arm=skin[4].xyz-skin[5].xyz;
  float2 delta=(h.su-t)*sz.xy;
  if(!(skin[4].w>0 && skin[18].w>=1 && skin[18].w<=3 && skin[2].w>0 && skin[2].w<=50 &&
       dot(delta,delta)<.25 && dot(tool,tool)<.00075*.00075 && dot(skin[9].xyz,skin[9].xyz)<1.e-6 &&
       dot(arm,arm)<.0005*.0005 && dot(bP.xyz-dP.xyz,bP.xyz-dP.xyz)<.0005*.0005))return false;
  float3 p=r3heldW(h.su,h.sz,false);
  float3 axis=skin[18].xyz-skin[10].xyz,off=p-skin[10].xyz;
  float s=dot(off,axis)/max(dot(axis,axis),1.e-8);
#if !defined(AFW_R3_UPRIGHT)
  // A static elbow rim can hide the second surface from one eye.
  // Verify the arm pose away from the grip before using its depth.
  [branch] if(h.fg) {
    if(!(r3bladeMark()==1 && R3_HILT_MARK==0 && skin[18].w==1 && skin[2].w<=17 &&
         dot(bP.xyz-dP.xyz,bP.xyz-dP.xyz)<1.e-10 && dot(delta,delta)<.0004 &&
         dot(off,off)>.20*.20 && dot(off,axis)<0 &&
         (asuint(r3d(false,r3texel(false,f.su)))&63u)==32u))return false;
    float3 l=p-skin[13].xyz,r=p-skin[16].xyz;
    int e=dot(l,l)<dot(r,r)?13:16;
    float3 armDelta=skin[e+1].xyz-skin[e].xyz;
    if(!(skin[e].w>0 && min(dot(l,l),dot(r,r))<.09*.09 &&
         dot(armDelta,armDelta)<1.e-8 && dot(skin[e-1].xyz,skin[e-1].xyz)<9.e-8))return false;
  } else if(dot(axis,axis)<.09 || s<-.38 || s>=-.055 || dot(off-axis*s,off-axis*s)>.048*.048 ||
#else
  if(dot(axis,axis)<.09 || s<-.38 || s>=-.055 || dot(off-axis*s,off-axis*s)>.048*.048 ||
#endif
     dot(p-skin[4].xyz,p-skin[4].xyz)>.12*.12 ||
     (asuint(r3d(false,r3texel(false,f.su)))&62u)!=(glove?32u:16u))return false;
  float2 uv;float z;
  if(!r3toA(p,uv,z) || any(uv<0) || any(uv>=1))return false;
  int2 a=r3texel(false,uv),b=r3texel(true,h.su);
  float m=r3d(false,a),n=r3d(true,b);
#if !defined(AFW_R3_UPRIGHT)
  [branch] if(h.fg) {
    if((asuint(m)&63u)!=33u || (asuint(n)&63u)!=33u || abs(uv.x-h.su.x)*sz2.z<3. ||
       !(m>1.e-7 && abs(n*h.sz-bP.w)<.0003*n))return false;
    float diff=aP.w/m-z;
    int side=uv.x<h.su.x?1:-1;
    // A failed fresh refinement can stop on the backing. Require
    // the next interior fold to agree with the held depth.
    [branch] if(f.err>.20) {
      if(!(f.err>.35 && diff>.012 && diff<.028))return false;
      int x=a.x+2*side;
      if(x<0 || x>=r3dsz(false).x || a.y<0 || a.y>=r3dsz(false).y)return false;
      float adj=r3d(false,int2(x,a.y));
      if((asuint(adj)&63u)!=33u || !(abs(adj*z-aP.w)<.00035*adj))return false;
      diff=aP.w/adj-z;
    }
    float phase=(h.su.x-r3center(true,b).x)*sz2.z*side;
    if(b.x<0 || b.x>=r3dsz(true).x || b.x+side<0 || b.x+side>=r3dsz(true).x || b.y<1 || b.y>=r3dsz(true).y-1 ||
       diff>.00025 || diff<-.0045 || (diff<-.00035 && phase<-.25))return false;
    float inner=r3d(true,b+int2(side,0));
    if((asuint(inner)&63u)!=33u || !(inner>n && abs(inner*(h.sz+diff)-bP.w)<.001*inner))return false;
    [loop]for(int dy=-1;dy<=1;dy+=2) {
      float nb=r3d(true,b+int2(0,dy));
      if((asuint(nb)&63u)==33u && abs(nb*h.sz-bP.w)<.0004*nb)return true;
    }
    return false;
  }
#endif
  if((asuint(m)&62u)!=16u || (asuint(n)&46u)!=0u ||
     !(abs(m*z-aP.w)<.0015*m && abs(n*h.sz-bP.w)<.0015*n))return false;
  [branch] if(!glove) {
    // Preserve the existing two-mark wrap and its old color.
    if((asuint(n)&16u)!=0u)return false;
    // Only replace a strong color error. Both the stationary ray and
    // the hand-tracked ray must agree independently on the old color.
    float3 prior=afwDecision(r3plain(true,h.su));
    float3 y=float3(54,183,19)/256.;
    float3 now=afwDecision(original);
    float gap=dot(prior-now,y);
    if(!(abs(gap)>8./255.))return false;
    float3 old=skin[11].xyz+r3qrot(skin[9],off);
    float3 v=rotT(bR0,bR1,bR2,old-bP.xyz);
    if(!(v.z<-.055))return false;
    float2 at=proj(bT,v);
    if(any(at<0) || any(at>=1))return false;
    float d=r3d(true,r3texel(true,at));
    if((asuint(d)&46u)!=0u || !(abs(-d*v.z-bP.w)<.0015*d))return false;
    float3 other=afwDecision(r3plain(true,at));
    float common=min(abs(gap),sign(gap)*dot(other-now,y));
    if(!(common>8./255.))return false;
    float3 diff=abs(prior-other);
    float risk=max(max(diff.x,diff.y),diff.z)/(common+8./255.);
    if(!(risk<.55))return false;
    weight=(common/abs(gap))*smoothstep(8./255.,20./255.,common)*(1.-smoothstep(.15,.55,risk));
  }
  return r3seatTile(false,a,m) && r3seatTile(true,b,n);
}

#if !defined(AFW_R3_UNGRIPPED) && (!defined(AFW_R3_UPRIGHT) || defined(AFW_R3_STILL))
// Keep the measured wrist and elbow linked through the sleeve interior.
// The wrist can remain still while the shoulder moves during a turn.
bool r3sleeveInside(bool held,float2 uv,float z,float n) {
  int2 p=r3texel(held,uv);
  if(any(p<1) || any(p>=r3dsz(held)-1))return false;
  // The center is southeast of the first corner and northwest of the
  // second. Keep the exact four cardinal samples and skip the diagonals.
  float2 sizeInv=r3inverseExtent(held);
  float4 nw=r3depthGather(held,p,sizeInv),se=r3depthGather(held,p+1,sizeInv);
  float d=nw.y,limit=.016*z+.0016;
  if((asuint(d)&62u)!=32u || !(abs(d*z-n)<d*(.5*limit)))return false;
  float4 ring=float4(nw.x,se.z,nw.z,se.x);
  return all((asuint(ring)&62u)==32u) && all(abs(ring*z-n)<ring*limit);
}
bool r3quietSleeve(float2 t,C3 f,C3 h,out float2 uv,out float weight) {
  uv=0;weight=0;
  float dt=skin[2].w;
  if(r3gm()!=3u || r3nativePose()!=0 || !h.ok || !h.fg || R3_LAYER ||
     f.err>.1 || h.err>.1 || !(h.tz>.15 && h.tz<.30 && dt>0 && dt<=34) ||
     !(abs(f.tz-h.tz)<.006*h.tz+.0006) || prm2.w<=0 || (which&6144u)!=6144u ||
     prm3.z<=.5 || tprm2.w<=.5 || !r3enabled(16777216u) ||
     skin[1].w*skin[4].w*skin[13].w*skin[16].w==0)return false;
  float2 span=(h.su-t)*sz.xy;
  float travel=dot(span,span);
  [branch] if(!(travel>1 && travel<324))return false;
  float3 p=dP.xyz+rotR(dR0,dR1,dR2,ray(dT,t))*h.tz;
  float2 l=r3link(p,skin[1].xyz,skin[13].xyz),r=r3link(p,skin[4].xyz,skin[16].xyz);
  float2 chosen=l.x<r.x?l:r;
  float s=chosen.y;
  if(!(chosen.x<.12 && max(l.x,r.x)>.18 && s>.45 && s<.95))return false;
  int w=l.x<r.x?0:3,e=w+12;
  float3 a=skin[w+1].xyz-skin[w+2].xyz,b=skin[e+1].xyz-skin[e+2].xyz;
  float hand=dot(a,a),turn=dot(skin[w].xyz,skin[w].xyz);
  // The quiet wrist must move substantially less than the eye.
  // Comparable wrist motion can precede a change in arm direction.
  float3 eye=bP.xyz-dP.xyz;
  float camera=dot(eye,eye);
  [branch] if(!(hand<.36*camera) || hand>5.625e-7 || turn>4.e-6 ||
     dot(b,b)>2.25e-6 || dot(skin[e].xyz,skin[e].xyz)>2.5e-5)return false;
  float3 wrist=skin[w+2].xyz+r3qrot(skin[w],p-skin[w+1].xyz);
  float3 old=skin[e+2].xyz+r3qrot(skin[e],p-skin[e+1].xyz);
  float3 v=rotT(bR0,bR1,bR2,lerp(wrist,old,s)-bP.xyz);
  if(-v.z<.025)return false;
  uv=proj(bT,v);
  float2 move=(h.su-uv)*sz.xy;
  float movement=dot(move,move);
  // When the joints move together, prefer the existing grip ray.
  float flex=dot(old-wrist,old-wrist);
  float support=smoothstep(.16*hand+4.e-10,.36*hand+3.6e-9,flex);
  [branch] if(!(support>0 && movement>.0225 && movement<9.))return false;
  if((asuint(r3d(true,r3texel(true,h.su)))&62u)!=32u ||
     !r3sleeveInside(false,f.su,f.sz,aP.w) || !r3sleeveInside(true,uv,-v.z,bP.w))return false;
  weight=support*(1.-smoothstep(.25*camera,.36*camera,hand))*
         (1.-smoothstep(2.5e-7,5.625e-7,hand))*(1.-smoothstep(1.e-6,4.e-6,turn))*
         smoothstep(.0225,.36,movement)*(1.-smoothstep(4.,9.,movement))*
         smoothstep(.45,.58,s)*(1.-smoothstep(.82,.95,s))*(1.-smoothstep(.09,.12,chosen.x))*
         smoothstep(1.,4.,travel)*(1.-smoothstep(225.,324.,travel))*
         smoothstep(.15,.17,h.tz)*(1.-smoothstep(.25,.30,h.tz));
  return weight>0;
}
#endif

// On a still wrapped grip the mover flags can reject the same surface
// even though both rays agree. Use this eye's measured color only on
// the covered interior. No change to depth, mask or selected geometry.
bool r3wrapColor(C3 f,C3 h,float z) {
  if(r3state()!=-1 || r3bladeMark()==0 || r3nativePose()!=0 || !h.ok || h.fg || f.fg ||
     f.err>.20 || h.err>.20 || f.sz>=.42 || h.sz>=.42 || skin[2].w<=0 || skin[2].w>50 ||
     (which&6144u)!=6144u || !(prm2.w>0 && R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5))return false;
  float tolerance=.004*min(f.tz,h.tz)+.0006;
  float3 drift=skin[10].xyz-skin[11].xyz;
  if(max(abs(f.tz-h.tz),abs(f.tz-z))>tolerance ||
     dot(drift,drift)>1e-6 || dot(skin[9].xyz,skin[9].xyz)>1e-6)return false;
  float3 p=aP.xyz+rotR(aR0,aR1,aR2,ray(aT,f.su))*f.sz;
  float3 axis=skin[18].xyz-skin[10].xyz,off=p-skin[10].xyz;
  float s=dot(off,axis)/max(1e-8,dot(axis,axis));
  float width=.035-.190*s;
  float3 radial=off-s*axis;
  if(s<-.38 || s>=-.055 || dot(radial,radial)>dot(axis,axis)*width*width)return false;
  int2 a=r3texel(false,f.su),b=r3texel(true,h.su);
  float hd=r3d(true,b);
  if((asuint(r3d(false,a))&62u)!=16u || (asuint(hd)&62u)!=16u ||
     any(b<1) || any(b>=r3dsz(true)-1))return false;
  float4 ring=float4(r3d(true,b-int2(1,0)),r3d(true,b+int2(1,0)),
                     r3d(true,b-int2(0,1)),r3d(true,b+int2(0,1)));
  return dot(float4((abs(ring-hd)<.015*hd)&&((asuint(ring)&62u)==16u)),1)>=3;
}
// A quiet controller pair does not guarantee a quiet chest. Reuse the
// measured chest pose if the held sample has no grip correction of its
// own. At overlapping collar folds a single fresh depth can also select
// the other eye's nearer sheet. Recover the deeper fold only if it is
// stable along this eye's ray and still covered by armor from the other.
bool r3armorRay(float2 t,C3 f,C3 h,bool quiet,out float2 uv,out float weight) {
  uv=0;weight=1;
  float dt=skin[2].w;
  if(!f.fg || f.err>.85 || f.tz<.06 || f.tz>(quiet?.45:.225) || prm2.w<=0 ||
     R3_LAYER || (which&6144u)!=6144u || dt<=0 || dt>(quiet?50:34) ||
     skin[1].w*skin[4].w*skin[7].w*skin[13].w*skin[16].w==0)return false;
  uint tag=asuint(r3d(false,r3texel(false,f.su)))&63u;
  if((tag&47u)!=32u)return false;
  float3 shift=skin[8].xyz-skin[7].xyz, turn=skin[6].xyz;
  if(dot(shift,shift)>2.56e-8*dt*dt || dot(turn,turn)>4e-8*dt*dt)return false;
  float3 dir=rotR(dR0,dR1,dR2,ray(dT,t)),p=dP.xyz+dir*f.tz;
  float3 local=p-skin[7].xyz;
  if(local.y<=0 || dot(local,local)>.36*.36 ||
     min(r3link(p,skin[1].xyz,skin[13].xyz).x,r3link(p,skin[4].xyz,skin[16].xyz).x)<.22)return false;
  R3Ray r=r3ray(true,t);
  if(r.dir.z>=-1e-5)return false;
  float z=-r.o.z-r.dir.z*f.tz;
  if(z<.025)return false;
  float2 initial=r.inf+r.scale*(1/z);
  float3 old=skin[8].xyz+r3qrot(skin[6],local);
  float3 v=rotT(bR0,bR1,bR2,old-bP.xyz);
  if(-v.z<.025)return false;
  float2 tracked=proj(bT,v),delta=tracked-initial;
  [branch] if(quiet) {
    if(tag!=48u || r3state()!=-1 || r3nativePose()!=0 || !h.ok || !h.fg ||
       dot(shift,shift)<9.e-10*dt*dt || dot(delta,delta)>.010*.010 ||
       any(abs((h.su-(r.inf+r.scale*(1/h.sz)))*sz.xy)>.25))return false;
    uv=tracked; z=-v.z;
  } else {
    float3 travel=dP.xyz-bP.xyz;
    if(dot(travel,travel)>.003*.003 || dot(delta,delta)>.003*.003)return false;
    float b=r3d(true,r3texel(true,initial));
    if(!(b>1e-7) || (asuint(b)&47u)!=32u)return false;
    float back=bP.w/b;
    if(back-z>=.070 || (f.tz>=.20 && (asuint(b)&63u)!=tag))return false;
    // At close range two depth sheets can be distinct even within 5 mm.
    // Require an opaque stationary front, native pose and small travel.
    // Fade in over two to three times the normal center-depth tolerance.
    if(back-z<=.005) {
      if(tag!=32u || r3gm()!=0u || r3nativePose()!=1 || f.tz>=.20 || dt>17 ||
         dot(travel,travel)>.001*.001 || dot(delta,delta)>.001*.001)return false;
      // Avoid outer shoulder pieces that move independently.
      weight=smoothstep(2.,3.,(back-z)/(.005*z+.0005))*
             (1.-smoothstep(.28*.28,.30*.30,dot(local,local)));
      if(weight<=0)return false;
    }
    uv=r.inf+r.scale*(b/bP.w);
    float2 offset=(uv-initial)*sz.xy;
    if(dot(offset,offset)>4)return false;
    float dist=(-back-r.o.z)/r.dir.z;
    float2 a;float az;
    if(dist>.30 || !r3toA(dP.xyz+dir*dist,a,az) || any(a<=0) || any(a>=1))return false;
    float d=r3d(false,r3texel(false,a));
    if(!(d>1e-7) || (asuint(d)&47u)!=32u || d*(az*1.01+.001)<aP.w)return false;
    z=back;
  }
  int2 at=r3texel(true,uv);
  if(any(at<1) || any(at>=r3dsz(true)-1))return false;
  float b=r3d(true,at);
  if(!(b>1e-7) || (asuint(b)&47u)!=32u || abs(z*b-bP.w)>b*(.008*z+.001))return false;
  float4 around=float4(r3d(true,at-int2(1,0)),r3d(true,at+int2(1,0)),
                       r3d(true,at-int2(0,1)),r3d(true,at+int2(0,1)));
  float limit=z*.016+.0016;
  float4 error=abs(around*z-bP.w);
  if(any((asuint(around)&47u)!=32u) || any(error>around*limit))return false;
  // Within 20 cm, two adjacent folds can be only millimeters apart.
  // Reduce the UV correction continuously at a depth disagreement and
  // recheck the moved coordinate. Keep the color of this eye alone.
  [branch] if(quiet && z<.20) {
    float4 relative=error/around;
    float edge=max(max(relative.x,relative.y),max(relative.z,relative.w))/limit;
    float gap=abs(f.tz-h.tz)/(.01*f.tz+.001);
    float ease=(1.-smoothstep(.125,.20,z))*smoothstep(.5,1.,max(gap,edge));
    [branch] if(ease>0) {
      float2 adjusted=lerp(uv,h.su,ease);
      float depth=r3d(true,r3texel(true,adjusted));
      if(!(depth>1e-7) || (asuint(depth)&47u)!=32u ||
         abs(depth*lerp(z,h.sz,ease)-bP.w)>depth*limit)return false;
      uv=adjusted;
    }
  }
  return true;
}

#ifndef AFW_R3_DEFAULT
// A distant, explicitly marked stationary actor can keep the previous
// eye's light in a fixed shot. Any motion, visibility change or edge vetoes.
bool r3stillActor(bool held,float2 uv,float z) {
  int2 t=r3texel(held,uv);
  if(any(t<1) || any(t>=r3dsz(held)-1))return false;
  float n=held?bP.w:aP.w;
  float d=r3d(held,t);
  if((asuint(d)&63u)!=32u || !(abs(d*z-n)<n*.003))return false;
  float4 ring=float4(r3d(held,t+int2(1,0)),r3d(held,t-int2(1,0)),
                     r3d(held,t+int2(0,1)),r3d(held,t-int2(0,1)));
  return all((asuint(ring)&63u)==32u) && all(abs(ring*z-n)<n*.006);
}
#endif

// A single elbow transform can leave bright ridges on a turning sleeve
// behind the current material. The sign of the depth-plane residual and
// a matching color displacement in both directions distinguish a slip
// from a genuine change of lighting. Keep the original sample positions.
float3 r3plane(bool b,float2 uv,int2 at,float d) {
  float4 ring=float4(r3d(b,at-int2(1,0)),r3d(b,at+int2(1,0)),
                     r3d(b,at-int2(0,1)),r3d(b,at+int2(0,1)));
  if(any((asuint(ring)&63u)!=48u) || any(abs(ring-d)>.025*d))return 0;
  float2 g=ring.yw-ring.xz;
  float4 fr=b?bT:aT;
  g*=.5*float2(r3dsz(b))/(fr.yw-fr.xz);
  float3 n=normalize(float3(g,dot(g,ray(fr,uv).xy)-d));
  return b?rotR(bR0,bR1,bR2,n):rotR(aR0,aR1,aR2,n);
}
float r3sleeveSlip(C3 f,float2 uv,float3 now,float3 held,int w) {
  float dt=skin[2].w;
  float3 diff=abs(held-now);
  float contrast=length(diff);
  if(contrast<=10./255. || !(dt>0 && dt<=34.) || skin[18].w!=1.)return 0;
  float3 p=aP.xyz+rotR(aR0,aR1,aR2,ray(aT,f.su))*f.sz;
  int e=w+12;
  // Quaternion vector length is sin(half angle). With dt in ms,
  // taper from 300 to 360 degrees/s before the arm can outrun its guide.
  float speed=dot(skin[w].xyz,skin[w].xyz)/(dt*dt);
  if(speed>=9.87e-6)return 0;
  // The elbow roll around the forearm gives a signed tangential step.
  float4 q=skin[e];
  float3 axis=skin[w+2].xyz-skin[e+2].xyz;
  float3 local=r3qrot(q,p-skin[e+1].xyz);
  float3 old=skin[e+2].xyz+local;
  float3 move=cross(axis,local)*((q.w>=0?2.:-2.)*dot(q.xyz,axis)/max(dot(axis,axis),1.e-8));
  float2 u,v;
  float za;
  if(!r3toA(p-r3qrot(float4(-q.xyz,q.w),move),u,za) || any(abs(u-.5)>.495))return 0;
  float3 inH=rotT(bR0,bR1,bR2,old+move-bP.xyz);
  float zh=-inH.z;
  if(zh<=.08 || zh>=.55)return 0;
  v=proj(bT,inH);
  float shift=length((v-uv)*sz.xy);
  if(any(abs(v-.5)>.495) || shift<=.5 || shift>=18.)return 0;
  float a=r3d(false,r3texel(false,u)),b=r3d(true,r3texel(true,v));
  if((asuint(a)&63u)!=48u || (asuint(b)&63u)!=48u)return 0;
  float errA=abs(aP.w/a-za)/(.001*za+.0001);
  float errH=abs(bP.w/b-zh)/(.001*zh+.0001);
  if(max(errA,errH)>=2.5)return 0;
  // Neither of these displaced colors is written to the eye.
  float err=max(length(afwDecision(r3plain(true,v))-now),length(afwDecision(r3plain(false,u))-held));
  float ratio=err/(contrast+4./255.);
  if(ratio>=.76)return 0;
  int2 A=r3texel(false,f.su),H=r3texel(true,uv);
  float da=r3d(false,A),dh=r3d(true,H);
  float3 nh=r3plane(true,uv,H,dh);
  float3 na=r3plane(false,f.su,A,da);
  if(dot(nh,nh)<.5 || dot(na,na)<.5)return 0;
  float3 pb=bP.xyz+rotR(bR0,bR1,bR2,ray(bT,r3center(true,H)))*(bP.w/dh);
  float3 pa=aP.xyz+rotR(aR0,aR1,aR2,ray(aT,r3center(false,A)))*(aP.w/da);
  float residual=dot(nh,pb-old)-dot(nh,r3qrot(q,na))*dot(na,pa-p);
  float gain=1.-smoothstep(.70,1.15,(abs(residual-dot(move,nh))+.00001)/(abs(residual)+.00001));
  float support=smoothstep(.50,2.5,shift)*(1.-smoothstep(10.,18.,shift))*
      (1.-smoothstep(.65,2.5,errA))*(1.-smoothstep(.65,2.5,errH))*(1.-smoothstep(6.85e-6,9.87e-6,speed));
  float cap=min(.70,(12./255.)/max(max(diff.x,diff.y),diff.z));
  return cap*gain*support*smoothstep(10./255.,35./255.,contrast)*(1.-smoothstep(.25,.76,ratio));
}

// A missed arm can also move across the raster. Confirm the same
// tracked hand, its forearm, the current depth and the current color.
bool r3armWitness(C3 f,C3 h,float2 t,float3 heldPoint,float2 uf,float mz,float raw) {
  float2 turn=(h.su-t)*(bT.yw-bT.xz);
  if(!(r3gm()==3u && (r3owners()&8u)!=0u && (which&6144u)==6144u &&
       prm2.w>0 && R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5 && r3enabled(16777216u) &&
       skin[18].w==1 && skin[2].w>0 && skin[2].w<=34 && skin[5].w==0 &&
       skin[1].w*skin[4].w*skin[13].w*skin[16].w>0 &&
       dot(turn,turn)<.020*.020 &&
       dot(bP.xyz-dP.xyz,bP.xyz-dP.xyz)<.007*.007))return false;
  float dl=length(heldPoint-skin[1].xyz),dr=length(heldPoint-skin[4].xyz);
  if(min(dl,dr)>.19 || abs(dl-dr)<.04)return false;
  bool left=dl<dr;
  float3 grip=left?hR1.xyz-hR0.xyz:hprm2.xyz-hT.xyz;
  float3 wrist=left?skin[1].xyz-skin[2].xyz:skin[4].xyz-skin[5].xyz;
  float3 elbow=left?skin[13].xyz-skin[14].xyz:skin[16].xyz-skin[17].xyz;
  float3 q=left?hP.xyz:hR2.xyz;
  float3 qw=left?skin[0].xyz:skin[3].xyz,qe=left?skin[12].xyz:skin[15].xyz;
  if(dot(grip,grip)>.006*.006 || dot(q,q)>.001*.001 ||
     dot(wrist-grip,wrist-grip)>.0005*.0005 || dot(elbow-wrist,elbow-wrist)>.00075*.00075 ||
     dot(qw,qw)>.001*.001 || dot(qe,qe)>.003*.003)return false;
  int2 p=r3texel(false,uf);
  uint old=asuint(r3d(true,r3texel(true,h.su)))&62u;
#if defined(AFW_R3_SDR_COMMON) && (!defined(AFW_R3_UPRIGHT) || defined(AFW_R3_STILL))
  // A settled miss also needs the exact held marker. Reuse the same raw sample.
  if(!(f.tz>1.) && old!=32u)return false;
#endif
  if((old&46u)!=32u || (asuint(r3d(false,r3texel(false,f.su)))&62u)!=0u)return false;
  float tol=.006*mz+.0006;
  [branch] if(!((asuint(raw)&62u)==old && abs(raw*mz-aP.w)<raw*tol)) {
    if(!((asuint(raw)&62u)==0u && raw>1.e-7 && raw<aP.w &&
         all(p>0) && all(p<r3dsz(false)-1)))return false;
    float4 side=float4(r3d(false,p-int2(1,0)),r3d(false,p+int2(1,0)),
                       r3d(false,p-int2(0,1)),r3d(false,p+int2(0,1)));
    if(!any(((asuint(side)&62u)==old) && (abs(side*mz-aP.w)<side*tol)))return false;
  }
  float3 current=afwDecision(r3plain(false,uf));
  float3 prior=afwDecision(r3plain(true,h.su));
  float3 backdrop=afwDecision(r3plain(false,f.su));
  return dot(current-prior,current-prior)<dot(current-backdrop,current-backdrop);
}



// At rest the two views of a curved blade can straddle the depth
// cutoff by a fraction of a texel. A clean interior at matching
// blade depth can retain its own eye's reflection. Near the rim,
// keep the existing test for background behind a thin bright facet.
float3 r3heldSteelRim(C3 f,C3 h,float2 t,float3 fresh) {
  bool face=h.tz<1.25;
  float3 shift=bP.xyz-dP.xyz;
  float drift=length(skin[10].xyz-skin[11].xyz)+1.55*length(skin[9].xyz);
  bool valid=(f.clearMask&5u)==5u && (h.clearMask&4u)!=0u;
  bool sky=!face && (f.clearMask&h.clearMask&2048u)!=0u && (f.clearMask&1u)!=0u;
  if((!valid && !sky) || h.bladeEdge<=0.)return fresh;
  float3 hit=aP.xyz+rotR(aR0,aR1,aR2,ray(aT,f.su))*f.sz;
  float2 link=r3link(hit,skin[10].xyz,skin[18].xyz);
  // Keep the face test narrow. A stationary rim can lie outside
  // the chord joining the tracked grip and tip on a curved blade.
  if(link.x>=(face?.032:.042) || link.y<=.08 || link.y>=1.02)return fresh;
  [branch] if(face) {
    // A steeply foreshortened blade can cover both centers while its
    // edge crosses 4 percent in depth. Use only stable, unmarked rays
    // and the exact held pixel. A moving edge keeps its normal response.
    [branch] if((f.clearMask&h.clearMask&2049u)==2049u && (h.clearMask&1024u)==0u &&
       f.tz>.40 && f.err<=.2 && h.err<=.2 && h.tz>f.tz &&
       dot(shift,shift)<=1.e-10 && drift<.001*f.tz && all(abs(h.su-t)*sz.xy<=.02) &&
       abs(bP.w-h.bladeEdge*f.tz)<=h.bladeEdge*(.05*f.tz+.005)) {
      float3 old=r3plain(true,h.su);
      float3 current=afwDecision(fresh),prior=afwDecision(old);
      float gap=dot(current-prior,float3(54,183,19)/256.);
      float fade=1.-smoothstep(.03,.04,(h.tz-f.tz)/f.tz);
      fresh=afwDecisionLerp(fresh,old,fade*smoothstep(16./255.,48./255.,gap),current,prior);
    }
    // Require two motion-free, unmarked 6x6 supports. Test the nearest
    // depth on each tile to avoid crossing a hand or a second surface.
    if((h.clearMask&1025u)!=1u || f.bladeEdge<=0. ||
        abs(aP.w-f.bladeEdge*f.sz)>.020*aP.w ||
        abs(bP.w-h.bladeEdge*h.sz)>.020*bP.w ||
        dot(shift,shift)>6.25e-6 || drift>.004 || any(abs(h.su-t)*sz.xy>8.))return fresh;
    float support=(1.-smoothstep(.018,.025,(h.tz-f.tz)/f.tz))*
                  (1.-smoothstep(.002,.004,drift));
    return lerp(fresh,r3plain(true,h.su),support);
  }
  if(dot(shift,shift)>1e-10 || drift>=.001*f.tz || any(abs(h.su-t)*sz.xy>.02) ||
     abs(bP.w-h.bladeEdge*f.tz)>h.bladeEdge*(.05*f.tz+.005))return fresh;
  float3 own=r3plain(true,h.su);
  float3 now=afwDecision(fresh),prior=afwDecision(own);
  float excess=dot(now-prior,float3(54,183,19)/256.);
  // A small tracked shift can change the coverage of a bright rim.
  // Keep the normal response there. Suppress stronger glints only
  // where the held sample remains dark relative to the new one.
  float relative=excess/(dot(now,float3(54,183,19)/256.)+8./255.);
  float amount=.6875+.265625*smoothstep(.55,.8125,relative);
  // A static blade can leave a bright or dark notch outside the range
  // of this eye's rim. Neighbors can only veto extra correction. A
  // strong dark transition signals a moving edge even at small drift.
  float weight=amount*smoothstep(32./255.,96./255.,excess);
  [branch] if((excess>32./255. && excess*(1.-weight)>8./255.) || excess< -16./255.) {
    float2 step=1./sz.xy;
    float direction=(excess<0.?-1.:1.);
    float3 y=direction*float3(54,183,19)/256.;
    float peak=dot(prior,y);
    peak=max(peak,dot(afwDecision(r3plain(true,h.su+float2(step.x,0))),y));
    peak=max(peak,dot(afwDecision(r3plain(true,h.su-float2(step.x,0))),y));
    peak=max(peak,dot(afwDecision(r3plain(true,h.su+float2(0,step.y))),y));
    peak=max(peak,dot(afwDecision(r3plain(true,h.su-float2(0,step.y))),y));
    float extra=.9375*smoothstep(16./255.,28./255.,dot(now,y)-peak);
    extra*=excess<0.?(1.-smoothstep(24./255.,56./255.,peak-dot(prior,y))):
      smoothstep(32./255.,48./255.,excess)*smoothstep(8./255.,24./255.,excess*(1.-weight))*
      (1.-smoothstep(.35,.50,dot(prior,y)));
    weight=lerp(weight,1.,extra);
  }
  return afwDecisionLerp(fresh,own,weight,now,prior);
}

// The projected lighting tap is bilinear while the guides are point
// sampled. Four axial neighbors can agree yet the corner can belong to a
// hand crossing the blade. Carry only colors registered to the same sheet.
// A partial depth pixel can bring the other eye's blade highlight
// onto the shadow side. Limit only excursions beyond the held range
// with a nearby measured edge on the same tracked strip of steel.
float3 r3steelRange(C3 f,C3 h,float2 t,float3 color) {
  if((f.clearMask&h.clearMask&2048u)==0u || (f.clearMask&1u)==0u ||
     h.bladeEdge<=0 || abs(h.bladeEdge*f.tz-bP.w)>h.bladeEdge*(.07*f.tz+.005))return color;
  float2 travel=(h.su-t)*(bT.yw-bT.xz);
  float shift=dot(bP.xyz-dP.xyz,bP.xyz-dP.xyz);
  float drift=length(skin[10].xyz-skin[11].xyz)+1.55*length(skin[9].xyz);
  if(dot(travel,travel)>.001*.001 || shift>.0004*.0004 || drift>=.0018*f.tz)return color;
  float3 hit=aP.xyz+rotR(aR0,aR1,aR2,ray(aT,f.su))*f.sz;
  float2 link=r3link(hit,skin[10].xyz,skin[18].xyz);
  if(link.x>=.042 || link.y<=.08 || link.y>=1.02)return color;
  int2 p=r3texel(true,h.su);
  float4 d=float4(r3d(true,p-int2(1,0)),r3d(true,p+int2(1,0)),
                  r3d(true,p-int2(0,1)),r3d(true,p+int2(0,1)));
  if(!any(abs(d*f.tz-bP.w)<d*(.05*f.tz+.005)) ||
     all(abs(d*h.sz-bP.w)<.007*bP.w))return color;
  float3 own=r3plain(true,h.su);
  float3 now=afwDecision(color),before=afwDecision(own);
  float3 y=float3(54,183,19)/256.;
  float gap=dot(now-before,y);
  [branch] if(abs(gap)>8./255.) {
    float2 step=1./sz.xy;
    float4 ring=float4(dot(afwDecision(r3plain(true,h.su+float2(step.x,0))),y),
                       dot(afwDecision(r3plain(true,h.su-float2(step.x,0))),y),
                       dot(afwDecision(r3plain(true,h.su+float2(0,step.y))),y),
                       dot(afwDecision(r3plain(true,h.su-float2(0,step.y))),y));
    float4 rel=ring-dot(before,y);
    float extreme=max(0.,r3max4(rel*(gap<0?-1.:1.)));
    float weight=saturate((abs(gap)-extreme)*(255./10.)-.8)*
       (1.-smoothstep(30./255.,48./255.,r3max4(abs(rel))))*
       (1.-smoothstep(.001,.0018,drift/f.tz))*smoothstep(.30,.40,f.tz);
    bool close=abs(h.bladeEdge*f.tz-bP.w)<=h.bladeEdge*(.05*f.tz+.005);
    if(!close)weight=0.;
    // A mirror-bright edge can have a single bright neighbor on the
    // steel side. Only use the dark side if at least two neighboring
    // background samples agree, away from a near hand or hilt.
    [branch] if(h.tz>1.8 && gap>42./255. && f.tz>.40 && extreme>24./255.) {
      float4 edge=(float4)(abs(d.yxwz*f.tz-bP.w)<d.yxwz*(.05*f.tz+.005));
      float4 back=(1.-edge)*abs(rel);
      if(dot(edge,1.)<=2.) {
        float amount=(1.-smoothstep(8./255.,16./255.,r3max4(back)))*
            smoothstep(42./255.,64./255.,gap)*smoothstep(.40,.48,f.tz)*
            smoothstep(2./255.,14./255.,gap-extreme);
        weight=max(weight,amount*(1.-smoothstep(.001,.0018,drift/f.tz)));
      }
    }
    return afwDecisionLerp(color,own,weight,now,before);
  }
  return color;
}

float3 r3steelColor(float2 uv,float3 fresh,C3 f) {
  float3 plain=r3plain(true,uv);
  [branch] if(!f.fg && r3bladeMark()>0 && (which&6144u)==6144u && prm2.w>0 && r3enabled(1073741824u)) {
    float center=r3d(true,r3texel(true,uv));
    // Keep fractional coverage and distant antialiasing intact. A
    // second near surface can lack the hero marker, like the blade.
    if(((asuint(center)|asuint(r3d(false,r3texel(false,f.su))))&15u)!=0u)return plain;
    float cw,ch;CB.GetDimensions(cw,ch);
    float2 cs=float2(cw,ch),p=uv*cs-.5;
    int2 base=int2(floor(p)),last=int2(cs)-1;
    float2 t=frac(p);
    float4 w=float4(1.-t.x,t.x,1.-t.x,t.x)*float4(1.-t.y,1.-t.y,t.y,t.y);
    int2 taps[4];
    [unroll] for(int i=0;i<4;i++) {
      taps[i]=clamp(base+int2(i&1,i>>1),int2(0,0),last);
      float d=r3d(true,r3texel(true,(float2(taps[i])+.5)/cs));
      if((asuint(d)&32u)!=0u || (d>bP.w/1.65 && abs(d-center)>.02*center))w[i]=0;
    }
    float total=dot(w,1.);
    [branch] if(total<.99999) {
      float3 sum=0;
      [unroll] for(int j=0;j<4;j++)sum+=w[j]*CB.Load(int3(taps[j],0)).rgb;
      return total>.00001?sum/total:fresh;
    }
  }
  return plain;
}

// On a stationary sleeve edge, the opposite eye may see an extra
// bright or dark strip of marked fabric. The same eye can supply the
// edge color if a neighbor confirms the fabric at the current depth.
// Keep the original foreground owner and Z.
float3 r3sleeveRim(C3 f,C3 h,float2 t,float3 fresh) {
  if(r3state()!=-1 || r3gm()!=3u || r3nativePose()!=0 || R3_LAYER ||
     !h.ok || (!h.fg && h.tz<=1.8) || h.err>.2 || f.tz<.15 || f.tz>.6 ||
     f.err>2.2 || skin[2].w<=0 || skin[2].w>50 || (which&6144u)!=6144u ||
     prm2.w<=0 || any(abs(h.su-t)*sz.xy>.02))return fresh;
  float3 shift=bP.xyz-dP.xyz;
  if(dot(shift,shift)>1.e-10 || skin[1].w*skin[4].w*skin[13].w*skin[16].w==0 ||
     (asuint(r3d(false,r3texel(false,f.su)))&63u)!=33u)return fresh;
  float3 p=aP.xyz+rotR(aR0,aR1,aR2,ray(aT,f.su))*f.sz;
  float d0=r3link(p,skin[1].xyz,skin[13].xyz).x,d1=r3link(p,skin[4].xyz,skin[16].xyz).x;
  int w=d0<d1?0:3;
  float3 a=skin[w+1].xyz-skin[w+2].xyz,b=skin[w+13].xyz-skin[w+14].xyz;
  if(min(d0,d1)>.18 || max(dot(a,a),dot(b,b))>2.5e-7*f.tz*f.tz ||
     max(dot(skin[w].xyz,skin[w].xyz),dot(skin[w+12].xyz,skin[w+12].xyz))>2.5e-7)return fresh;
  int2 m=r3texel(true,h.su);
  if(any(m<1)||any(m>=r3dsz(true)-1))return fresh;
  uint mask=asuint(r3d(true,m))&63u;
  if(h.fg?mask!=33u:(mask&48u)!=0u)return fresh;
  float4 ring=float4(r3d(true,m-int2(1,0)),r3d(true,m+int2(1,0)),
                     r3d(true,m-int2(0,1)),r3d(true,m+int2(0,1)));
  bool4 match=(asuint(ring)&62u)==32u && abs(ring*f.tz-bP.w)<.035*bP.w;
  // A displaced sleeve needs both the measured inside edge and
  // a continuous far surface across the silhouette.
  [branch] if(h.fg || f.err>1.5) {
    if(!h.fg && mask!=1u)return fresh;
    bool inside=(asuint(ring.x)&63u)==33u;
    float edge=inside?ring.x:ring.y,far=inside?ring.y:ring.x;
    if((asuint(edge)&63u)!=33u || (asuint(far)&63u)!=1u ||
       !(far>1e-7 && far*1.8<bP.w && abs(edge*f.tz-bP.w)<(h.fg?.003:.018)*edge)){
      // A closed fold has no distant opening. Require both depths
      // within a contiguous, stationary patch of the same sleeve.
      if(!(h.fg && r3bladeMark()==1 && skin[11].w==0 && skin[18].w==1 &&
           skin[2].w<=17 && f.tz>.20 && h.tz<.32 && min(d0,d1)<.09 && abs(d0-d1)>.04 &&
           all((asuint(ring)&62u)==32u && ring*(f.tz-.004)<=bP.w && ring*(h.tz+.004)>=bP.w) &&
           any(abs(ring*f.tz-bP.w)<.007*ring) && any(abs(ring*h.tz-bP.w)<.003*ring) &&
           r3link(p,skin[10].xyz,skin[18].xyz).x>=.08))return fresh;
    }
    [branch] if(!h.fg) {
      if(!(abs(far*h.tz-bP.w)<.02*bP.w && f.sz>aP.w))return fresh;
      R3Ray rayA=r3ray(false,t);
      float2 projected=rayA.inf+rayA.scale/f.sz;
      float2 miss=(f.su-projected)*r3dsz(false);
      if(!((inside?-miss.x:miss.x)>.60 && abs(miss.y)<.1 &&
           all(projected>0) && all(projected<1)))return fresh;
      float proof=r3d(false,r3texel(false,projected));
      if((asuint(proof)&63u)!=33u || !(abs(proof*f.sz-aP.w)<.005*proof))return fresh;
    }
  } else if(!any(match))return fresh;
  float3 own=r3plain(true,h.su);
  float3 now=afwDecision(fresh),prior=afwDecision(own);
  float excess=dot(now-prior,float3(54,183,19)/256.);
  return afwDecisionLerp(fresh,own,.9375*smoothstep(8./255.,32./255.,abs(excess)),now,prior);
}

// A shallow haze mark on both armor folds can leave the deeper fresh
// plate in front of a stationary raised rim. The measured same-eye ray
// covers the rim. Require two neighbors and subpixel registration before
// using its lighting. A moving surface or an uncertain pose stays fresh.
bool r3stillPlate(C3 f,C3 h,float2 target) {
  if(r3state()!=-1 || r3gm()!=3u || r3nativePose()!=0 || R3_LAYER ||
     !h.ok || !h.fg || h.err>.35 || f.tz>.65 || h.tz<.08 ||
     f.tz-h.tz<=.03*f.tz+.005 || f.tz-h.tz>.13 ||
     (which&6144u)!=6144u || prm2.w<=0 || skin[2].w<=0 || skin[2].w>34 ||
     skin[18].w!=1 || !r3enabled(16777216u))return false;
  float2 drift=(h.su-target)*sz.xy;
  float3 travel=bP.xyz-dP.xyz;
  if(dot(drift,drift)>.04 || dot(travel,travel)>.0005*.0005)return false;
  int2 p=r3texel(true,h.su);
  if(any(p<1) || any(p>=r3dsz(true)-1))return false;
  float a=r3d(false,r3texel(false,f.su)),b=r3d(true,p);
  uint ta=asuint(a)&63u,tb=asuint(b)&63u;
  if(abs(b*h.sz-bP.w)>b*(.006*h.sz+.0006))return false;
  bool fold=ta==33u && tb==33u && f.tz-h.tz<=.10;
  // Near the side of the eye, a raised shoulder can be completely
  // outside the other camera. Check the tracked torso and exclude
  // both forearms before using a shoulder sample marked as moving.
  [branch] if(!fold) {
    if((ta&62u)!=32u || ((tb&62u)!=32u && tb!=48u) || h.sz>.24 || f.tz>.40 ||
       skin[1].w*skin[4].w*skin[7].w*skin[13].w*skin[16].w==0)return false;
    float3 pt=bP.xyz+rotR(bR0,bR1,bR2,ray(bT,h.su))*h.sz;
    float2 u;float z;
    if(!r3toA(pt,u,z))return false;
    if(abs(u.x-.5)<.5+1.5/r3dsz(false).x) {
      if(tb==48u || any(abs(u-.5)>.498))return false;
      float d=r3d(false,r3texel(false,u));
      if((asuint(d)&62u)!=32u || abs(d*z-aP.w)>d*(.012*z+.0012))return false;
    }
    float3 local=pt-skin[7].xyz;
    if(local.y<=0 || dot(local,local)>.38*.38 ||
       min(r3link(pt,skin[1].xyz,skin[13].xyz).x,r3link(pt,skin[4].xyz,skin[16].xyz).x)<.20)return false;
    float3 shift=skin[8].xyz-skin[7].xyz;
    float3 residual=skin[8].xyz+r3qrot(skin[6],local)-pt;
    if(dot(shift,shift)>.00025*.00025 || dot(skin[6].xyz,skin[6].xyz)>.00055*.00055 ||
       dot(residual,residual)>.00030*.00030)return false;
  }
  float4 ring=float4(r3d(true,p-int2(1,0)),r3d(true,p+int2(1,0)),
                     r3d(true,p-int2(0,1)),r3d(true,p+int2(0,1)));
  bool4 ok=((asuint(ring)&62u)==(tb&62u)) && abs(ring*h.sz-bP.w)<=ring*(.012*h.sz+.0012);
  return dot(float4(ok),1.)>=(fold?2.:3.);
}

// The four side taps can all miss a diagonal edge on the moving
// blade. Only the geometric search may use this last check. The old
// center and its four side taps already agree. Confirm all four old
// corners and require a separate live hit. Keep the existing 25 mm
// foreground veto at center and on all non-steel neighbors. Beside
// the center the sloping blade itself may be another 16 mm nearer.
// This tolerance cannot make a neighbor qualify as the live hit.
bool r3diagonalSteel(int2 p,int2 g,float oldZ,float z,float center,float4 sides) {
  if(any(g<1) || any(g>=r3dsz(false)-1) || any(sides*(z-.025-.016*float4((asuint(sides)&60u)==16u))>aP.w))return false;
  float4 d=float4(r3d(false,g+int2(-1,-1)),r3d(false,g+int2(-1,1)),
                  r3d(false,g+int2(1,-1)),r3d(false,g+int2(1,1)));
  if(any((asuint(d)&32u)!=0u) || any(d*(z-.025-.016*float4((asuint(d)&60u)==16u))>aP.w))return false;
  bool live=(asuint(center)&60u)==16u && abs(center*z-aP.w)<=center*(.020*z+.002);
  if(!live && !any(((asuint(d)&60u)==16u) && abs(d*z-aP.w)<=d*(.020*z+.002)))return false;
  float4 h=float4(r3d(true,p+int2(-1,-1)),r3d(true,p+int2(-1,1)),
                  r3d(true,p+int2(1,-1)),r3d(true,p+int2(1,1)));
  return all(((asuint(h)&60u)==16u) && abs(h*oldZ-bP.w)<=h*(.020*oldZ+.002));
}
// At a grazing blade edge, keep the normal 32 mm envelope and
// four-side coverage tests unless both images independently show the
// same measured steel. Reject a nearer surface on either footprint.
bool r3steelBoundary(int2 p,float2 uv,float3 hit,float oldZ,float4 oldSide,bool outer) {
  float2 live;float z;
  if(!r3toA(hit,live,z) || any(abs(live-.5)>.495))return false;
  int2 g=r3texel(false,live);
  if(any(g<1) || any(g>=r3dsz(false)-1))return false;
  float d=r3d(false,g);
  if((asuint(d)&62u)!=16u || abs(d*z-aP.w)>d*.006)return false;
  float4 side=float4(r3d(false,g-int2(1,0)),r3d(false,g+int2(1,0)),
                     r3d(false,g-int2(0,1)),r3d(false,g+int2(0,1)));
  if(any(((asuint(side)|asuint(oldSide))&32u)!=0u))return false;
  float extent=outer?.022:.006;
  bool4 f=((asuint(side)&60u)==16u) && abs(side*z-aP.w)<=side*extent;
  bool4 h=((asuint(oldSide)&60u)==16u) && abs(oldSide*oldZ-bP.w)<=oldSide*extent;
  if(any(!f && side*z>.75*aP.w) || any(!h && oldSide*oldZ>.75*bP.w) ||
     dot(float4(f),1.)<3.)return false;
  if(outer) {
    if(!all(h))return false;
  } else {
    // Two adjacent side taps must be shared.
    bool4 pair=f && h;
    if(!any(pair.xy) || !any(pair.zw))return false;
  }
  float4 corner=float4(r3d(true,p-int2(1,1)),r3d(true,p+int2(-1,1)),
                       r3d(true,p+int2(1,-1)),r3d(true,p+int2(1,1)));
  float4 recent=float4(r3d(false,g-int2(1,1)),r3d(false,g+int2(-1,1)),
                       r3d(false,g+int2(1,-1)),r3d(false,g+int2(1,1)));
  bool4 heldCorner=((asuint(corner)&60u)==16u) && abs(corner*oldZ-bP.w)<=corner*extent;
  bool4 liveCorner=((asuint(recent)&60u)==16u) && abs(recent*z-aP.w)<=recent*extent;
  if(any(((asuint(corner)|asuint(recent))&32u)!=0u) ||
     any(!heldCorner && corner*oldZ>.75*bP.w) || any(!liveCorner && recent*z>.75*aP.w) ||
     min(dot(float4(heldCorner),1.),dot(float4(liveCorner),1.))<2.)return false;
  float3 gap=abs(afwDecision(r3plain(true,uv))-afwDecision(r3plain(false,live)));
  return all(gap<=.125);
}
// The moving grip can disappear behind the current glove in A.
// Only a rejected inverse and an otherwise distant row may retry.
// The earlier eye is sampled at the reprojected handle, never at
// the stale angular position that signaled the miss.
bool r3movingWrap(float3 dir,float3 hit,float2 uv,float z,float oldZ,float along) {
  // An absent wrist is encoded as zero. Very small handle motion
  // can fall inside the motion tolerance of that invalid measurement.
  if(!(skin[4].w>0. && abs(abs(skin[3].w)-1.)<.0001))return false;
  float3 arm=skin[4].xyz-skin[5].xyz,move=skin[10].xyz-skin[11].xyz;
  float3 miss=arm-move;
  if(dot(move,move)<.001*.001 || dot(move,move)>.012*.012 ||
     dot(miss,miss)>.0015*.0015 || dot(skin[3].xyz,skin[3].xyz)>1e-6)return false;
  float3 axis=skin[18].xyz-skin[10].xyz,rad=hit-skin[10].xyz-axis*along;
  if(dot(axis,axis)<.09 || dot(rad,rad)>.060*.060)return false;
  int2 p=r3texel(true,uv);
  if(any(p<1) || any(p>=r3dsz(true)-1))return false;
  float b=r3d(true,p);
  if((asuint(b)&62u)!=16u || !(abs(b*oldZ-bP.w)<.0008*b))return false;
  float4 aroundH=float4(r3d(true,p-int2(1,0)),r3d(true,p+int2(1,0)),
                        r3d(true,p-int2(0,1)),r3d(true,p+int2(0,1)));
  bool4 held=((asuint(aroundH)&62u)==16u) && abs(aroundH*oldZ-bP.w)<.004*aroundH;
  if(dot(float4(held),1.)<3. || any((asuint(aroundH)&32u)!=0u || aroundH*(oldZ-.004)>bP.w))return false;
  float2 u;float za;
  if(!r3toA(hit,u,za))return false;
  int2 q=r3texel(false,u);
  if(any(q<1) || any(q>=r3dsz(false)-1))return false;
  float a=r3d(false,q);
  if(!(a>1e-7 && a<=1))return false;
  float4 aroundF=float4(r3d(false,q-int2(1,0)),r3d(false,q+int2(1,0)),
                        r3d(false,q-int2(0,1)),r3d(false,q+int2(0,1)));
  uint tag=asuint(a)&62u;
  [branch] if(tag!=48u) {
    // Two current samples agree at this depth and none show a nearer layer.
    bool exact=tag==16u && abs(a*za-aP.w)<.003*a;
    if(!exact && !(tag==0u && 4.*za*a<aP.w))return false;
    bool4 same=((asuint(aroundF)&62u)==16u) && abs(aroundF*za-aP.w)<.003*aroundF;
    bool4 rear=((asuint(aroundF)&62u)==0u) && aroundF>1e-7 && aroundF*(4.*za)<aP.w;
    return all(same || rear) && dot(float4(same),1.)>=(exact?1.:2.);
  }
  // Both eyes must observe the nearer glove in its own pose. At
  // its depth the target ray must clear it and expose the wrap in A.
  if(!all(held) || !(a*(za-.006)>aP.w && a*(za-.035)<aP.w))return false;
  float front=aP.w/a;
  bool4 glove=((asuint(aroundF)&62u)==48u) && abs(aroundF*front-aP.w)<.003*aroundF;
  if(dot(float4(glove),1.)<3.)return false;
  float3 cover=aP.xyz+(hit-aP.xyz)*(front/za);
  float3 prior=skin[5].xyz+r3qrot(skin[3],cover-skin[4].xyz);
  float3 v=rotT(bR0,bR1,bR2,prior-bP.xyz);
  if(v.z>=-bP.w)return false;
  float2 hb=proj(bT,v);
  if(any(abs(hb-.5)>.495))return false;
  // Require the grip to have moved away from the glove by at
  // least their projected separation. Compare both motions in
  // the old camera so that a head turn cannot create clearance.
  float3 rest=rotT(bR0,bR1,bR2,hit-bP.xyz);
  if(rest.z>=-bP.w)return false;
  float sweep=proj(bT,rest).x-uv.x,gap=hb.x-uv.x;
  if(sweep*gap>=-gap*gap)return false;
  float d=r3d(true,r3texel(true,hb));
  if((asuint(d)&62u)!=48u || !(abs(-v.z*d-bP.w)<.0025*d))return false;
  float nearZ=-rotT(dR0,dR1,dR2,cover-dP.xyz).z;
  float depth;
  if(!(nearZ>dP.w && nearZ<z-.004) || !r3toA(dP.xyz+dir*nearZ,u,depth) ||
     any(abs(u-.5)>.495))return false;
  int2 at=r3texel(false,u);
  float exposed=r3d(false,at);
  return abs(at.x-q.x)>2 && (asuint(exposed)&62u)==16u &&
      exposed*(depth+.006)<aP.w && abs(exposed*za-aP.w)<.012*exposed;
}


// A narrow steel glint can disappear in one eye on a short stroke.
// Refine the target ray in the old pose and check the fresh blade
// independently. Limit a two-background miss to a narrower radius
// and a shorter image displacement than a measured blade facet.
bool r3sweepSteel(float2 t,float3 color,bool far,bool blind,bool sky,float limit,bool extended,out float3 own,out float depth) {
  float2 uv;own=0;depth=0;
  float dt=skin[2].w;
  float3 shift=skin[10].xyz-skin[11].xyz;
  if(dot(shift,shift)>4.e-7*dt*dt || dot(skin[9].xyz,skin[9].xyz)>6.e-8*dt*dt)return false;
  float3 dir=rotR(dR0,dR1,dR2,ray(dT,t));
  float3 base=skin[10].xyz-dP.xyz,axis=skin[18].xyz-skin[10].xyz;
  float3 normal=cross(dir,axis);
  float scale=dot(normal,normal),side=dot(normal,base);
  if(scale<.012 || side*side>.032*.032*scale)return false;
  depth=dot(cross(base,axis),normal)/scale;
  if(depth<.4 || depth>1.25)return false;
  float along=dot(dir*depth-base,axis)/max(1.e-8,dot(axis,axis));
  if(along<=.08 || along>=.95)return false;
  float3 hit=dP.xyz+dir*depth;
  float3 old=skin[11].xyz+r3qrot(skin[9],hit-skin[10].xyz);
  float3 v=rotT(bR0,bR1,bR2,old-bP.xyz);
  if(v.z>=-.15)return false;
  uv=proj(bT,v);
  if(any(abs(uv-.5)>.49))return false;
  float first=r3d(true,r3texel(true,uv));
  if((asuint(first)&48u)!=16u || !(first>1.e-7))return false;
  float3 step=rotT(bR0,bR1,bR2,r3qrot(skin[9],dir));
  if(step.z>-.4)return false;
  float delta=(-bP.w/first-v.z)/step.z;
  if(abs(delta)>.115*depth+.004)return false;
  depth+=delta;
  v+=step*delta;
  hit+=dir*delta;
  uv=proj(bT,v);
  if(any(abs(uv-.5)>.49))return false;
  float2 link=r3link(hit,skin[10].xyz,skin[18].xyz);
  bool widened=blind && link.x>=.030;
  if(depth<.48 || depth>1.2 || link.y<=.10 || link.y>=.95 || link.x>=.032 ||
     limit<depth-.025 || (!far && limit>depth+.040))return false;
  float3 rest=rotT(bR0,bR1,bR2,hit-bP.xyz);
  float2 current;float z;
  if(rest.z>=-1.e-5 || !r3toA(hit,current,z) || any(abs(current-.5)>.49))return false;
  float2 offset=(uv-proj(bT,rest))*sz.xy;
  float travel=dot(offset,offset);
  if(travel<1.5*1.5 || travel>9.*9.)return false;
  bool fast=travel>4.5*4.5;
  bool tilted=!far && !fast && limit>depth+.025;
  bool outer=fast && link.x>=.025;
  bool extra=along<=.22 || link.y<=.20 || (blind && travel>3.*3.);
  bool reach=!fast && travel>3.*3. && (blind || extended || tilted) &&
      side*side<.009*.009*scale && delta>.025;
  bool seam=widened || tilted || (extended && !(extra || fast));
  if(seam && !reach)return false;

  int2 p=r3texel(true,uv),q=r3texel(false,current);
  float h=r3d(true,p),f=r3d(false,q);
  seam=seam || (asuint(h)&15u)>8u || (far && (asuint(h)&8u)!=0u);
  if((asuint(h)&48u)!=16u || (seam && !reach) ||
     (asuint(f)&32u)!=0u || (asuint(h)&asuint(f)&8u)!=0u ||
     abs(h*v.z+bP.w)>h*(.015*depth+.0015) ||
     f*(z-min(.024,.03*z))>aP.w)return false;
  if(outer && (!far || (asuint(f)&56u)!=16u))return false;
  // A return stroke can run away from the supporting edge.
  // Require a measured bright facet in both eyes before reversing.
  float horizontal=rotT(dR0,dR1,dR2,normal).x;
  bool back=fast && !far && (asuint(f)&62u)==16u && abs(f*z-aP.w)<=f*.008 &&
            side*side<.008*.008*scale && side*horizontal*offset.x<0.;
  int2 dir2=int2(sign(offset)*floor(abs(offset)/max(abs(offset.x),abs(offset.y))+.5));
  dir2.x=back?-dir2.x:dir2.x;
  p+=dir2;q+=dir2;
  if(any(p<0)||any(p>=r3dsz(true))||any(q<0)||any(q>=r3dsz(false)))return false;
  float h1=r3d(true,p),f1=r3d(false,q);
  if((asuint(h1)&48u)!=16u || (asuint(f1)&48u)!=16u ||
     abs(h1*v.z+bP.w)>h1*.024 || abs(f1*z-aP.w)>f1*.040)return false;
  // A steep facet changes range in both eyes along the same step.
  // A closer tap on just one side may be a different object.
  float hz=-v.z;
  if(f*(z-(.025*z+.0025))>aP.w &&
     (((asuint(f)|asuint(h))&60u)!=16u || f1<=f))return false;
  bool slopeH=h1*(hz-.004)>bP.w,slopeF=f1*(z-.004)>aP.w;
  // Keep fresh steel when the flat edge is mixed in both sensors.
  if(!far && (asuint(h)&asuint(f)&4u)!=0u && !slopeH && !slopeF)return false;
  if((h1*(hz-(.015*depth+.0015))>bP.w && !slopeF) ||
     (f1*(z-(.020*z+.002))>aP.w && !slopeH) ||
     (f*(z-(.015*z+.0015))>aP.w && !(slopeH && slopeF)))return false;
  float3 Y=float3(54,183,19)/256.;
  own=r3plain(true,uv);
  float held=dot(r3sparkSignal(true,uv),Y),baseY=dot(afwDecision(color),Y);
  float inside=dot(r3sparkSignal(true,r3center(true,p)),Y);
  bool strong=extra || fast || seam;
  if(held<=baseY+(sky?.25:(strong?.125:.15625)) ||
     inside<=baseY+(strong?.09375:.125) || (strong && inside+held<=2*baseY+.25) ||
     inside<held-.125 || inside>held+.15625)return false;
  [branch] if(strong) {
    // Use a shared projected endpoint for every pixel on the row.
    float3 av=rotT(dR0,dR1,dR2,axis),gate=rotT(dR0,dR1,dR2,base+axis*.18);
    float ry=ray(dT,t).y;
    float y0=gate.y+ry*gate.z, slope=av.y+ry*av.z;
    // The projected root can lie below the measured facet.
    // Keep both centers clear and retain a margin at the grip.
    if((y0-.08*slope)*slope>=0. ||
       ((y0-.06*slope)*slope>=0. && (link.y<=.11 || ((asuint(f)|asuint(h))&62u)!=16u)))return false;
    // A slower sweep can also expose the central blade when
    // both world rays missed. Keep the tip and outer strip out.
    if(!fast && (y0+.04*slope)*slope<0. &&
       (!blind || side*side>=.008*.008*scale || (y0+.52*slope)*slope<0.))seam=true;
    // An inclined facet can alternate between fresh steel and the
    // background. Require steel on both inner taps and the fresh ray.
    if(seam && (!reach || (y0+.52*slope)*slope<0. || (y0+.12*slope)*slope>=0. ||
       ((asuint(h1)|asuint(f1))&60u)!=16u || (asuint(f)&56u)!=16u ||
       ((asuint(f)&4u)!=0u && (asuint(h)&62u)!=16u) || !slopeH || !slopeF ||
       held<=.65 || inside<=.65))return false;
    if(back && ((y0+.12*slope)*slope>=0. || (y0+.52*slope)*slope<=0. ||
                !slopeH || !slopeF || (asuint(f1)&60u)!=16u))return false;
    bool lower=y0*slope>=0.;
    // At the hilt keep to the projected inner span. The
    // refined facet radius can vary across neighboring pixels.
    if(lower && ((asuint(f)&56u)!=16u || side*side>=.008*.008*scale || link.x>=.025))return false;
    float3 arm0=hit-skin[1].xyz,arm1=hit-skin[4].xyz;
    // Stay within a third texel of the normal at the next tap.
    bool incline=h1*(hz-.004*hz)>bP.w;
    bool repeated=abs(h1*hz-bP.w)<h1*.0005 && delta>(lower?.010:.020);
    if(dt>34. || horizontal*horizontal<.90*scale || (!back && side*horizontal*offset.x<=0) ||
       dir2.y!=0 || !(incline || repeated) || delta<=0. ||
       !(skin[1].w>0 && skin[4].w>0) || dot(arm0,arm0)<=.20*.20 || dot(arm1,arm1)<=.20*.20 ||
       (!seam && ((asuint(h)|asuint(h1))&60u)!=16u) ||
       held<=.5 || inside<=.5)return false;
  }
  // Require bright fresh steel on both outer and inclined facets.
  // Allow four display codes for interpolation and HDR quantization
  // at the outer sample and its second supporting tap only.
  [branch] if(outer || seam || back) {
    float light=dot(r3sparkSignal(false,current),Y);
    if((seam && (asuint(f)&4u)!=0u) ? abs(light-held)>.03125 :
       light<=held-((seam || back)?.125:(.21875+4./255.)))return false;
  }
  // Do not extend a blade behind a hand or a nearer static edge.
  // Gather coordinates use the allocation extent, including unused rows and columns.
  float2 hInv=r3inverseExtent(true),fInv=r3inverseExtent(false);
  [loop] for(int i=0;i<4;++i) {
    int2 step2=int2(i&1,i>>1)-dir2;
    float4 hh=r3depthGather(true,p+step2,hInv),ff=r3depthGather(false,q+step2,fInv);
    if(any(((asuint(hh)|asuint(ff))&32u)!=0u) ||
       any(hh*(hz-(((asuint(hh)&16u)!=0u)?.040:.004))>bP.w) ||
       any(ff*(z-(((asuint(ff)&16u)!=0u)?.040:.004))>aP.w))return false;
  }
  if((asuint(f)&16u)!=0u)return f*(z+.040)>=aP.w;
  if((fast || (extra && ((asuint(f1)&8u)==0u || (asuint(h)&62u)==16u))) &&
     f*(z+.50)<aP.w)return true;
  // At an oblique edge the opposite eye may see past the facet.
  // Require a connected pair moving into the blade in both sensors.
  p+=dir2;q+=dir2;
  if((asuint(h)&62u)!=16u || f*(z+.5)>aP.w ||
     abs(f1*z-aP.w)>f1*(.015*z+.0015) ||
     any(p<0)||any(p>=r3dsz(true))||any(q<0)||any(q>=r3dsz(false)))return false;
  float f2nd=r3d(false,q),h2nd=r3d(true,p);
  if((asuint(f2nd)&48u)!=16u || (asuint(h2nd)&48u)!=16u ||
     abs(f2nd*z-aP.w)>f2nd*.040 || abs(h2nd*hz-bP.w)>h2nd*.040)return false;
  float second=dot(r3sparkSignal(true,r3center(true,p)),Y);
  if(abs(second-held)<.125+4./255.)return true;
  // On bright steel a smooth falloff can span more than one
  // contrast step. Tighten the limit near the tip or when both
  // world rays missed, and require both depth slopes there.
  return far && slopeH && ((asuint(h1)|asuint(h2nd)|asuint(f2nd))&60u)==16u &&
         ((!blind && link.y<.875 && held-second<.1875) ||
          (slopeF && link.y<.90 && held-second<.125+6./255.)) &&
         held>.65 && second>.5 && held>inside && inside>second &&
         inside-second<.125 && abs(held+second-2.*inside)<.0625;
}

// A grazing moving blade may have no cross-eye depth seed, or its
// lighting projection may land on a neighboring facet. Reconstruct this
// eye's requested ray in the measured earlier pose, and validate it on
// the current blade and a ring of same-surface depth samples.
bool r3slideSteel(C3 f,C3 h,float2 t,bool missing,bool search,bool gap,out float2 uv,out float depth,out float strength) {
  uv=0;depth=0;strength=.875;
  float dt=skin[2].w;
  float3 shift=skin[10].xyz-skin[11].xyz;
  if(dot(shift,shift)>4.e-7*dt*dt || dot(skin[9].xyz,skin[9].xyz)>6.e-8*dt*dt)return false;
  bool haze=false,wrap=false;
  if(!search) {
    uint tag=asuint(r3d(missing,r3texel(missing,missing?h.su:f.su)))&63u;
    if((tag&48u)!=16u)return false;
    wrap=(tag&62u)==16u;
    haze=(tag&15u)>3u;
    if(haze && (missing?(h.tz<.35 || (tag&8u)!=0u):
        (f.err>.35 || f.tz>.48 || !h.ok || h.fg || abs(h.tz-f.tz)>.04*f.tz+.002)))return false;
  }
  float3 dir=rotR(dR0,dR1,dR2,ray(dT,t));
  depth=missing?h.tz:f.tz;
  // If both depth seeds see the background, bound the solve with
  // the measured line. Its depth is only a starting estimate.
  [branch] if(search) {
    float3 base=skin[10].xyz-dP.xyz,axis=skin[18].xyz-skin[10].xyz;
    float3 normal=cross(dir,axis);
    float scale=dot(normal,normal),side=dot(normal,base);
    if(scale<.012 || side*side>.024*.024*scale)return false;
    depth=dot(cross(base,axis),normal)/scale;
    if(depth<.20 || depth>1.2)return false;
  }
  float3 hit=dP.xyz+dir*depth;
  float3 old=skin[11].xyz+r3qrot(skin[9],hit-skin[10].xyz);
  float3 v=rotT(bR0,bR1,bR2,old-bP.xyz);
  if(v.z>=-.15)return false;
  uv=proj(bT,v);
  if(any(abs(uv-.5)>.495))return false;
  // Haze on the earlier footprint needs a clean current center and
  // matching color in both eyes. Do not relax a line-only search.
  bool check=haze;
  uint mask=(missing && !search && h.tz>=.35)?56u:60u;
  [branch] if(missing) {
    float d=r3d(true,r3texel(true,uv));
    check=check || (asuint(d)&4u)!=0u;
    wrap=wrap && (asuint(d)&62u)==16u;
    if((asuint(d)&mask)!=16u || !(d>1.e-7))return false;
    float3 step=rotT(bR0,bR1,bR2,r3qrot(skin[9],dir));
    if(step.z>-.4)return false;
    float delta=(-bP.w/d-v.z)/step.z;
    if(abs(delta)>(search?.115:.075)*depth+.004)return false;
    depth+=delta;
    v+=step*delta;
    hit+=dir*delta;
    uv=proj(bT,v);
  }
  float2 link=r3link(hit,skin[10].xyz,skin[18].xyz);
  [branch] if(gap && wrap && missing && !search && f.have && !f.ok && h.ok &&
      link.y<-.10 && link.y>-.36 && depth>.20 && depth<.38 &&
      h.tz<.38 && abs(depth-h.tz)<.012 && (r3owners()&8u)!=0u &&
      (which&6144u)==6144u && R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5)
    return r3movingWrap(dir,hit,uv,depth,-v.z,link.y);
  if(link.x>=0.035 || link.y<=.075 || link.y>=1.01)return false;
  bool outer=link.x>=.032;
  if(search && depth<.35)return false;
  int2 p=r3texel(true,uv);
  if(any(p<1)||any(p>=r3dsz(true)-1))return false;
  float center=r3d(true,p);
  if(search && (asuint(center)&2u)!=0u)return false;
  float z=missing?depth:-v.z;
  check=check || (asuint(center)&4u)!=0u;
  if((asuint(center)&mask)!=16u || !(center>1.e-7) ||
     abs(center*v.z+bP.w)>center*((missing?.009:.012)*(z+.1)))return false;
  float4 ring=float4(r3d(true,p-int2(1,0)),r3d(true,p+int2(1,0)),
                     r3d(true,p-int2(0,1)),r3d(true,p+int2(0,1)));
  bool4 ok=((asuint(ring)&mask)==16u) && abs(ring*v.z+bP.w)<=ring*(.016*z+.0016);
  if(any((asuint(ring)&32u)!=0u))return false;
  [branch] if(outer || dot(float4(ok),1.)<3.) {
    // A bend near the tip can extend just outside the nominal radius.
    // A partial old footprint is limited to the measured centerline.
    if(!missing || check || depth<.35 || link.y<=.20 || link.y>=.95 ||
       (asuint(center)&62u)!=16u)return false;
    if(outer ? (!search || !all(ok)) : (search || link.x>=.012 || dot(float4(ok),1.)!=2.))return false;
    strength=1.;
    return r3steelBoundary(p,uv,hit,-v.z,ring,outer);
  }
  if(!missing) {
    if(haze) {
      if(!all(ok))return false;
      strength=.70;
    }
    return true;
  }
  float coverage=dot(float4(ok && (asuint(ring)&4u)==0u),1.);
  check=check || (coverage<3.) || ((asuint(center)&3u)==3u && coverage<4.);
  // A partially covered edge needs a fully supported bilinear footprint.
  if((asuint(center)&3u)==3u && !all(ok))return false;
  float2 a;
  if(!r3toA(hit,a,z) || any(abs(a-.5)>.495))return false;
  int2 g=r3texel(false,a);
  float f0=r3d(false,g);
  if((asuint(f0)&32u)!=0u || f0*(z-.025)>aP.w)return false;
  float4 nearF=float4(r3d(false,g-int2(1,0)),r3d(false,g+int2(1,0)),
                      r3d(false,g-int2(0,1)),r3d(false,g+int2(0,1)));
  bool4 witness=((asuint(nearF)&60u)==16u) && abs(nearF*z-aP.w)<=nearF*(.020*z+.002);
  [branch] if(check) {
    if(!all(ok) || (asuint(f0)&60u)!=16u || abs(f0*z-aP.w)>f0*(.015*z+.0015))return false;
    float3 gap=abs(r3sparkSignal(true,uv)-r3sparkSignal(false,a));
    if(any(gap>.125))return false;
  }
  if(any((asuint(nearF)&32u)!=0u))return false;
  // Conversely, allow a pair of partially covered current samples
  // only when the earlier center is clear and all four depths agree.
  [branch] if(!any(witness)) {
    if(check || depth<.35 || (asuint(center)&62u)!=16u || !all(ok))return false;
    bool4 covered=((asuint(nearF)&56u)==16u) && abs(nearF*z-aP.w)<=nearF*(.015*z+.0015);
    bool match=(asuint(f0)&56u)==16u && abs(f0*z-aP.w)<=f0*(.015*z+.0015);
    [branch] if(!any(covered) || (!match && dot(float4(covered),1.)<2.)) {
      if(!search || coverage<4.)return false;
      return r3diagonalSteel(p,g,-v.z,z,f0,nearF);
    }
  }
  return true;
}
// The chest estimate and inverse grip can select different folds.
// Use the grip as a veto only. Its RGB never contributes to the result.
float r3coatGain(C3 f,float3 fresh,float3 carried) {
  float3 luma=float3(54,183,19)/256.;
  float3 change=carried-fresh;
  float gap=dot(change,luma);
  if(abs(gap)<=10./255.)return 0;
  float3 p=aP.xyz+rotR(aR0,aR1,aR2,ray(aT,f.su))*f.sz;
  float3 l=p-hR1.xyz,r=p-hprm2.xyz;
  bool left=dot(l,l)<=dot(r,r);
  float3 u=left?l:r;
  if(dot(u,u)>hR0.w*hR0.w)return 0;
  float4 q=left?hP:hR2;
  float3 old=(left?hR0.xyz:hT.xyz)+r3qrot(float4(-q.xyz,q.w),u);
  float3 a=old-hR0.xyz,b=old-hT.xyz;
  if(left!=(dot(a,a)<=dot(b,b)))return 0;
  float3 v=rotT(bR0,bR1,bR2,old-bP.xyz);
  if(v.z>=-.025)return 0;
  float2 at=proj(bT,v);
  if(any(abs(at-.5)>.495))return 0;
  float d=r3d(true,r3texel(true,at));
  if((asuint(d)&63u)!=49u || !(d>1.e-7) || abs(-v.z*d-bP.w)>.003*d*(.1-v.z))return 0;
  float3 other=afwDecision(r3plain(true,at));
  float common=min(abs(gap),sign(gap)*dot(other-fresh,luma));
  if(common<=10./255.)return 0;
  float3 delta=abs(carried-other);
  float risk=max(max(delta.x,delta.y),delta.z)/(common+8./255.);
  float gain=.8*(common/abs(gap))*smoothstep(10./255.,28./255.,common)*(1.-smoothstep(.25,.75,risk));
  float3 amount=abs(change);
  return min(gain,(36./255.)/max(max(amount.x,amount.y),amount.z));
}
bool r3light(C3 f, bool trackedStill,bool confirmed,out float2 uv,out float strength,out float sleeveTurn,out int wrist,out bool coat,bool allowCoat,float2 heldUV,bool activeBlade,float2 target) {
  uv=0; strength=1; sleeveTurn=0; wrist=0; coat=false;
#if defined(AFW_R3_UPRIGHT) && defined(AFW_R3_NO_BLADE) && defined(AFW_R3_STILL)
#ifdef AFW_R3_SDR
  // Without a blade, unmarked surfaces fail the steel check below.
  // The still state also rejects marked foreground. Check it once.
  if(r3state()==-1)return false;
#else
  // Dispatch requires the exact still state. Marked foreground fails
  // that test below. All unmarked surfaces require a drawn blade.
  return false;
#endif
#endif
  float outer=0;
  bool native=r3nativePose()==1 && skin[7].w>0 && skin[2].w>0 && skin[2].w<=50;
  bool nearNative=native && f.fg && f.sz<.65 && f.err<=2.2;
  if(!f.ok || f.sz>1.65 || f.sz<.025 || R3_LAYER || (f.fg && r3state()==-1)) return false;
  float3 p=aP.xyz+rotR(aR0,aR1,aR2,ray(aT,f.su))*f.sz;
  uint tag=asuint(r3d(false,r3texel(false,f.su)));
  // A guide texel spans multiple display pixels under upscaling.
  // Permit the larger footprint only for measured one-bit torso haze.
  bool haze=f.err>.35 && f.fg && f.sz<.45 && prm2.w>0 &&
            (which&6144u)==6144u && (tag&63u)==49u;
  bool collarEdge=confirmed && f.fg && (tag&62u)==48u && f.err<=2.2 && abs(f.su.x-.5)>.49;
  if(f.err>1.45 && !haze && !collarEdge && !(nearNative && (tag&63u)==32u))return false;
  bool armLight=false;
#if defined(AFW_R3_UPRIGHT) && !defined(AFW_R3_STILL) && !defined(AFW_R3_NO_BLADE)
  // A paused hand may lose its motion bit while the elbow turns.
  // At larger reprojection error follow the destination ray, while
  // keeping the confirmed peripheral fold on its own held sample.
  bool paused=(tag&63u)==33u && f.err<=.10;
  bool slipped=(tag&63u)==49u && f.err>1.45 && f.err<=2.2 && (!confirmed || heldUV.x<0);
  armLight=activeBlade && allowCoat && f.fg && (paused || slipped) &&
      f.sz>.11 && f.sz<.25 && skin[18].w==1 && skin[2].w<=24;
  [branch] if(armLight && slipped)p=dP.xyz+rotR(dR0,dR1,dR2,ray(dT,target))*f.tz;
#endif
  bool moving=armLight || (tag&16u)!=0u;
  bool steel=!f.fg;
  float collar=.045;
  // The carried attachment lacks the hero marker, even when drawn. Never
  // promote unmarked world geometry based on distance to a controller.
  [branch] if(steel) {
    if(r3bladeMark()==0) return false;
    float2 t=r3link(p,skin[10].xyz,skin[18].xyz);
    if(((tag&15u)>3u && prm2.w>0) || t.x>(trackedStill?.035:.045) || t.y>1.06)return false;
    // Close to the guard the old longitudinal cutoff split one
    // continuous blade highlight between opposite eyes. Only the
    // measured opaque moving attachment can cross that seam.
    if(t.y<.045) {
      if(t.y<=-.012 || t.x>.022 || f.sz>.40 || trackedStill ||
         r3nativePose()!=0 || skin[2].w<=0 || skin[2].w>50 || prm2.w<=0 || (tag&63u)!=16u)return false;
      collar=t.y;
    }
  } else if((tag&32u)==0u || ((tag&15u)>(moving?1u:0u) && prm2.w>0))return false;
  float3 old=p;
  bool cloth=false,tuft=false,sleeve=false,plate=false,mantle=false;
  float roll=0,arm=0,wrist2=0,cuff=0,innerCuff=0;
  [branch] if(moving || steel) {
    int i=3;
    [branch] if(!steel) {
      float2 l=r3link(p,skin[1].xyz,skin[13].xyz);
      float2 r=r3link(p,skin[4].xyz,skin[16].xyz);
      if(skin[1].w*skin[13].w==0)l.x=2;
      if(skin[4].w*skin[16].w==0)r.x=2;
      if(armLight && (min(l.x,r.x)<.025 || min(l.x,r.x)>.10 ||
         (l.x<r.x?l.y:r.y)<.50 || (l.x<r.x?l.y:r.y)>1.05))return false;
      // The near mantle can sit beyond an elbow while still
      // falling inside its radius. Follow the torso only on
      // a translating one-tick pair with matching depths.
      [branch] if(confirmed && prm2.w>0 && (which&6144u)==6144u && r3gm()==3u &&
         r3bladeMark()==0 && R3_HILT_MARK==1 && r3nativePose()==0 && skin[18].w==1 &&
         skin[2].w>0 && skin[2].w<=17 && skin[1].w*skin[4].w*skin[7].w*skin[13].w*skin[16].w>0 &&
         r3down()>.70 && f.sz>.15 && f.sz<.285 && (f.err<=.35 || collarEdge) &&
         min(l.x,r.x)>.105 && min(l.x,r.x)<(collarEdge?.20:.19) && abs(l.x-r.x)>.04 && (l.x<r.x?l.y:r.y)>1.22) {
        float3 d=p-skin[7].xyz,motion=skin[8].xyz-skin[7].xyz;
        float3 spin=skin[6].xyz,slip=bP.xyz-dP.xyz-motion;
        float3 turn=bR2.xyz-dR2.xyz,tilt=bR0.xyz-dR0.xyz;
        float dt2=skin[2].w*skin[2].w;
        mantle=d.y>.10 && d.y<.24 && dot(d,d)<.36*.36 &&
            dot(motion,motion)>1.6e-9*dt2 && dot(motion,motion)<2.5e-7*dt2 &&
            dot(motion,motion)<.006*.006 && dot(spin,spin)<1.e-7 &&
            dot(slip,slip)<.00075*.00075 && dot(turn,turn)+dot(tilt,tilt)<.0005*.0005;
      }
      if(!mantle && collarEdge && !haze && f.err>1.45)return false;
      [branch] if(mantle) {
        i=2;cloth=true;
        // At a clipped collar follow the destination ray. The
        // tracked center and all four held neighbors must agree.
        [branch] if(f.err>.35) {
          haze=true;
          p=dP.xyz+rotR(dR0,dR1,dR2,ray(dT,target))*f.tz;
        }
      }
      else [branch] if(min(l.x,r.x)<.15) {
        if(abs(l.x-r.x)<.04)return false;
        int hand=l.x<r.x ? 0 : 1;
        float along=l.x<r.x ? l.y:r.y;
        i=hand+(along<.16 ? 0:4);
        // A rotating wrist also twists the sleeve even when its elbow is
        // nearly still. Only trust a current pair of tracked opaque arms.
        if(r3gm()==3u && (which&6144u)==6144u && prm2.w>0 && (tag&63u)==48u &&
           r3nativePose()==0 && skin[2].w>0 && skin[2].w<=50) {
          wrist=3*hand;
          wrist2=dot(skin[wrist].xyz,skin[wrist].xyz);
          roll=smoothstep(.00010,.00048,wrist2);
          arm=smoothstep(.16,.40,along);
          float blend=smoothstep(-.12,.30,along);
          float turnMix=roll*(1.-smoothstep(.0025,.009975,wrist2));
          cuff=roll*(i<2 ? blend:1.-blend)*(1.-smoothstep(.0025,.009975,wrist2));
          float radius=min(l.x,r.x);
          innerCuff=turnMix*smoothstep(.10,.15,along)*(1.-smoothstep(.19,.25,along))*
              smoothstep(.005,.020,radius)*(1.-smoothstep(.035,.045,radius));
          sleeveTurn=roll*arm*(1.-smoothstep(.80,1.,along))*
              smoothstep(.045,.065,radius)*(1.-smoothstep(.115,.14,radius));
        }
      } else {
        // Lower armor can lie beyond 36 cm from the chest. Require a
        // measured native torso clear of both arms. With dt in ms,
        // bound translation to 0.35 m/s and rotation to 23 deg/s.
        if(skin[7].w==0)return false;
        float3 offset=p-skin[7].xyz;
        if(dot(offset,offset)>.36*.36){
          plate=true;
          float dt=skin[2].w;
          float3 shift=skin[8].xyz-skin[7].xyz, rot=skin[6].xyz;
          // Outer shoulder flaps can slip against the chest during turns.
          // Halve the angular limit at close range on this outer surface.
          float turn2=offset.y>-.20 && f.sz<.36 ? 1.e-8 : 4.e-8;
          if(!native || skin[1].w*skin[4].w*skin[13].w*skin[16].w==0 ||
             dot(offset,offset)>.55*.55 || offset.y<-.42 || offset.y>.08 ||
             (tag&15u)!=0u || f.sz>.78 || min(l.x,r.x)<.22 ||
             dot(shift,shift)>1.225e-7*dt*dt || dot(rot,rot)>turn2*dt*dt)return false;
        }
        i=2;
        float3 motion=skin[8].xyz-skin[7].xyz;
        // Below the tracked chest or outside the torso cylinder the
        // belt and loose clothing can move independently while climbing.
        float2 radial=p.xz-skin[7].xz;
        // Preserve the small-turn tolerance. Limit additional upper
        // torso motion to 90 deg/s using the camera timestamps.
        float turnMax=max(.000016,min(.00016,6.16e-7*skin[2].w*skin[2].w));
        cloth=p.y>=skin[7].y && dot(radial,radial)<.24*.24 &&
           R3_DOWN_42>=.42 && f.sz<.45 && min(l.x,r.x)>.19 &&
           skin[1].w*skin[4].w*skin[13].w*skin[16].w>0 && skin[2].w>0 && skin[2].w<=50 &&
           dot(motion,motion)<.020*.020 && dot(skin[6].xyz,skin[6].xyz)<turnMax;
        // A one-bit shoulder highlight can lie outside the .24 m cloth
        // cylinder. Only expand toward a measured, slowly turning torso.
        // A hand, opaque plate or tracked sleeve retains its old path.
        [branch] if(!cloth && allowCoat && r3gm()==3u && r3nativePose()==0 && skin[18].w==1 &&
           (which&6144u)==6144u && prm2.w>0 && (tag&63u)==49u && f.err<=.35 &&
           f.sz>.10 && f.sz<.31 && p.y>=skin[7].y && R3_DOWN_42>=.42 &&
           skin[1].w*skin[4].w*skin[13].w*skin[16].w>0 && skin[2].w>0 && skin[2].w<=50) {
          float dt2=skin[2].w*skin[2].w;
          // Ignore a static chest even when a controller is moving.
          outer=smoothstep(1.6e-9*dt2,6.4e-9*dt2,dot(motion,motion))*
              (1.-smoothstep(.29*.29,.35*.35,dot(radial,radial)))*(1.-smoothstep(.27,.31,f.sz))*
              (1.-smoothstep(1.96e-8*dt2,4.e-8*dt2,dot(skin[6].xyz,skin[6].xyz)))*
              (1.-smoothstep(1.225e-7*dt2,2.50e-7*dt2,dot(motion,motion)));
        }
        // An upper collar near the headset can alternate depth layers
        // on adjacent raster taps even when both layers follow one rig.
        tuft=cloth && f.sz>.105 && f.sz<.235 && p.y>skin[7].y+.18 &&
             dot(radial,radial)<.18*.18 &&
             // At rest the new view can contain a real lighting change.
             // Require tracked travel above 4 cm/s, independent of cadence.
             dot(motion,motion)>1.6e-9*skin[2].w*skin[2].w;
      }
    }
    float4 q=skin[3*i];
    // The thin steel track has a measured pair of poses and its own depth
    // tests. Do not switch eye at a fixed angular velocity. Reduce history
    // support continuously when the local lighting can genuinely change.
    float turn=dot(q.xyz,q.xyz);
    if(steel) strength=.875+(r3state()==-1 ? .125*(1-smoothstep(.000001,.00001,turn)) : 0)-.40*smoothstep(.0004,.0100,turn);
    else {
      if(turn>=.0016 && !(i<2 && roll>0 && turn<.009975))return false;
      strength=1-smoothstep(.00072,.0016,turn);
    }
    old=skin[3*i+2].xyz+r3qrot(q,p-skin[3*i+1].xyz);
    // Keep most of the pose shift. Damp residual jitter against the
    // measured camera shift only on a verified collar patch.
    if(mantle)old+=(bP.xyz-dP.xyz-(old-p))*.125;
    // The cuff is skinned across two joints. Interpolate the measured
    // positions only where they remain close and the arm is unambiguous.
    bool shortMove=dot(old-p,old-p)<.006*.006;
    [branch] if(cuff>0) {
      int other=(i&1)+(i<2 ? 4:0);
      float3 delta=skin[3*other+2].xyz+r3qrot(skin[3*other],p-skin[3*other+1].xyz)-old;
      cuff*=1.-smoothstep(.012*.012,.024*.024,dot(delta,delta));
      // Retain the original sleeve support for subpixel motion. A
      // negligible correction must not switch a hazy cuff to a new eye.
      float angle2=dot(delta,delta)*cuff*cuff;
      cuff*=smoothstep(1.e-8*f.sz*f.sz,9.e-8*f.sz*f.sz,angle2);
      old+=delta*cuff;
      // Rotate the exposed wrist around the forearm, matching the
      // distal twist joint. The larger armor remains on its rigid pose.
      [branch] if(innerCuff>0 && cuff>0) {
        int w=(i&1)*3,e=w+12;
        float3 axis=skin[w+1].xyz-skin[e+1].xyz;
        float4 qw=skin[w],qe=skin[e];
        float3 rel=qw.xyz*qe.w-qe.xyz*qw.w-cross(qe.xyz,qw.xyz);
        float deltaRoll=dot(rel,axis)*(qw.w*qe.w<0 ? -.75:.75)/max(1.e-8,dot(axis,axis));
        float3 u=(skin[w+2].xyz-skin[e+2].xyz)*deltaRoll;
        float4 twist=float4(u,1.-.5*dot(u,u));
        float3 rigid=r3qrot(qe,p-skin[e+1].xyz);
        float3 adjust=skin[e+2].xyz+r3qrot(twist,rigid)-old;
        float a=dot(adjust,adjust);
        float gate=smoothstep(1.e-8*f.sz*f.sz,9.e-8*f.sz*f.sz,a)*(1.-smoothstep(.004*.004,.010*.010,a));
        old+=adjust*(innerCuff*gate);
      }
    }
    // A sleeve or collar can carry one bit of haze. Require a
    // tracked torso and independent depth support for a larger footprint.
    sleeve=!steel && shortMove && (i!=2 || outer>0 || (cloth && (f.err<=.35 || haze))) && prm2.w>0 && skin[2].w>0 && skin[2].w<=50 &&
           turn<.00006 && dot(old-p,old-p)<.006*.006;
  }
  // Allow subpixel reprojection error on opaque near material. A stationary
  // hero sample on a measured native pose may span a depth texel. Require
  // matching held ownership and all four depths on these extra samples.
#if !defined(AFW_R3_STILL) && !defined(AFW_R3_UNGRIPPED) && !defined(AFW_R3_NO_BLADE)
  bool edgeFold=!armLight && haze && !cloth && f.err>1.45;
  if(edgeFold && !(confirmed && sleeve))return false;
#else
  if(haze && !cloth && f.err>1.45)return false;
#endif
  bool aligned=f.fg && ((f.sz<.45 && f.err<=.85) || (nearNative && !moving)) && (tag&15u)==0u;
  if((f.err>.35 && !aligned && !tuft && !sleeve) || (!sleeve && !steel && (tag&15u)!=0u && prm2.w>0))return false;
#ifdef AFW_R3_BODY_COMPACT
  // Compute the same prior camera coordinates for both material tests.
  float3 before=rotT(bR0,bR1,bR2,p-bP.xyz);
#endif
  float3 v=rotT(bR0,bR1,bR2,old-bP.xyz);
  if(-v.z<.025)return false;
  uv=proj(bT,v);
  int2 h=r3texel(true,uv);
  if(any(h<1)||any(h>=r3dsz(true)-1))return false;
  float d=r3d(true,h);
  if(!(d>1e-7) || (asuint(d)&32u)!=(tag&32u))return false;
  bool mist=prm2.w>0 && ((asuint(d)|tag)&15u)!=0u;
  sleeve=sleeve && ((asuint(d)&62u)==48u || (armLight && (asuint(d)&63u)==33u));
  float z=-v.z;
  float residual=abs(d*z-bP.w);
#if !defined(AFW_R3_STILL) && !defined(AFW_R3_UNGRIPPED) && !defined(AFW_R3_NO_BLADE)
  // A sleeve fold can send the fresh solve to the neighboring
  // highlight. Require the tracked arm and held guide to agree in
  // depth on both sides of that small screen-space displacement.
  [branch] if(edgeFold) {
    float2 gap=(heldUV-uv)*sz.xy;
    [branch] if(heldUV.x<0 || any(abs(f.su-.5)>.48) || !sleeve ||
       dot(gap,gap)>9. || residual>d*(.006*z+.0006))return false;
    if((asuint(r3d(true,r3texel(true,heldUV)))&62u)!=48u)return false;
    // Reserve -1 for a peripheral fold confirmed by the held guide.
    // Real turn weights are in [0,1].
    uv=heldUV;sleeveTurn=-1.;
    return true;
  }
#endif
  bool wide=residual>d*(.005*z+.0005);
  bool retry=wide || (f.err>.35 && !aligned);
  sleeve=sleeve && residual<=d*(z*.016+.0016);
  if(!steel && mist && !sleeve)return false;
  if(retry && !sleeve && (!tuft || (asuint(d)&16u)==0u || residual>d*.029))return false;
  // A shallow chest slope can agree at the *wrong* unmoved texel.
  // When the pose and both masks identify tracked cloth, retain the
  // projected sample only when center depth and a coherent ring agree.
  cloth=cloth && (asuint(d)&16u)!=0u;
  bool rimBlend=false;
  [branch] if(!steel && moving) {
    rimBlend=residual>d*(.0035*z+.00035);
    if(!sleeve && !cloth && rimBlend)return false;
#ifndef AFW_R3_BODY_COMPACT
    float3 before=rotT(bR0,bR1,bR2,p-bP.xyz);
#endif
    if(-before.z<.025)return false;
    float2 previous=proj(bT,before);
    float sampleD=r3d(true,r3texel(true,previous));
    if(sampleD>0 && abs(-sampleD*before.z-bP.w)<sampleD*(.001*z+.0001) &&
       residual*sampleD>abs(-sampleD*before.z-bP.w)*d) {
      if(!cloth && !sleeve)return false;
      rimBlend=true;
    }
  }
  if(trackedStill) {
#ifndef AFW_R3_BODY_COMPACT
    float3 before=rotT(bR0,bR1,bR2,p-bP.xyz);
#endif
    if(-before.z<.025 || (asuint(d)&16u)!=0u)return false;
    float2 delta=(proj(bT,before)-uv)*sz.xy;
    // The estimated subpixel trajectory is least useful below the
    // footprint of a color sample. Ease it in as that footprint separates.
    float shift2=dot(delta,delta);
    if(shift2<=.0625 || shift2>81.0)return false;
    // A tiny change in the measured grip can shift a glint across
    // the blade. Taper the correction below 26 mm/s on a fixed rig.
    if(r3state()==-1 && skin[2].w>0 && skin[2].w<=50 &&
       dot(bP.xyz-dP.xyz,bP.xyz-dP.xyz)<1e-10 &&
       dot(bR2.xyz-dR2.xyz,bR2.xyz-dR2.xyz)<1e-10 &&
       dot(skin[9].xyz,skin[9].xyz)<4.e-8) {
      float3 drift=skin[10].xyz-skin[11].xyz;
      float time2=skin[2].w*skin[2].w;
      strength*=smoothstep(3.24e-10*time2,6.76e-10*time2,dot(drift,drift));
    }
    strength*=smoothstep(.0625,1.44,shift2)*(1-smoothstep(36,81,shift2));
  }
  if(steel && (asuint(d)&15u)>3u && prm2.w>0)return false;
#undef AFW_R3_BODY_COMPACT
  float4 ring=float4(r3d(true,h-int2(1,0)),r3d(true,h+int2(1,0)),
                     r3d(true,h-int2(0,1)),r3d(true,h+int2(0,1)));
  [branch] if(trackedStill) {
    // A wall sliding past the attachment can agree in depth in both
    // frames. Reversed Z on a plane is affine in image coordinates.
    // Require a break from that plane beyond the local color footprint.
    int2 dims=r3dsz(true);
    int w=clamp((dims.x+32)/64,1,64);
    int2 o=int2(h.x+w<dims.x ? w:-w,h.y+w<dims.y ? w:-w);
    float2 outer=float2(r3d(true,h+int2(o.x,0)),r3d(true,h+int2(0,o.y)));
    float2 planar=d+(.5*float2(o))*(ring.yw-ring.xz);
    if(all(abs(outer-planar)<=d*.001))return false;
  }
  bool4 ok=abs(ring*z-bP.w)<=ring*(z*.016+.0016);
#if defined(AFW_R3_UPRIGHT) && !defined(AFW_R3_STILL) && !defined(AFW_R3_NO_BLADE)
  [branch] if(armLight) {
    if(!sleeve || !all(ok) || (asuint(d)&47u)!=33u || residual>d*(z*.006+.0006) ||
       any((asuint(ring)&47u)!=33u))return false;
    // Reserve -2 for an elbow projection with a five-sample depth check.
    sleeveTurn=-2;
    strength=1;
    return true;
  }
#endif
  [branch] if(outer>0) {
    if(!sleeve || (asuint(d)&63u)!=49u || !all(ok) || any((asuint(ring)&62u)!=48u))return false;
    float4 gap=abs(ring*z-bP.w)/ring;
    float edge=max(max(gap.x,gap.y),max(gap.z,gap.w));

    // Check the diagonal when the color footprint spans both guide axes.
    uint sw,sh;CB.GetDimensions(sw,sh);
    float2 size=float2(sw,sh),lo=(floor(uv*size-.5)+.5)/size;
    int2 a=r3texel(true,lo),b=r3texel(true,lo+1./size);
    if(any(b-a>1) || any(h<a) || any(h>b))return false;
    [branch] if(all(a!=b)) {
      float corner=r3d(true,a+b-h);
      if((asuint(corner)&62u)!=48u || !(corner>1.e-7))return false;
      edge=max(edge,abs(corner*z-bP.w)/corner);
    }
    float margin=max(residual/d,.5*edge)/(z+.1);
    strength=outer*(1.-smoothstep(.002,.007,margin));
    coat=true;
    return strength>0;
  }
  [branch] if(roll>0) {
    // At the palm a real highlight can move with the wrist. Farther
    // up the sleeve, pose error across the footprint predicts slips.
    // Fade the held contribution using the same five depth samples.
    bool opaque=(asuint(d)&63u)==48u && all((asuint(ring)&63u)==48u);
    if(cuff>0 && !opaque)return false;
    if(!opaque)sleeveTurn=0;
    if(opaque) {
      float4 gap=abs(ring*z-bP.w);
      float edge=max(max(gap.x,gap.y),max(gap.z,gap.w));
      float risk=max(residual,.5*edge)/(d*(.001*z+.0001));
      float palm=.72-.37*smoothstep(.0005,.0025,wrist2);
      // Reversed depth is affine across a plane. Use its squared
      // view cosine to reduce stale color on a grazing sleeve.
      float2 g=.5*(ring.yw-ring.xz)*sz2.zw/(bT.yw-bT.xz);
      float3 normal=float3(g*z,dot(g,v.xy)-d*z);
      float projected=d*z*z;
      float facing=projected*projected/max(1.e-18,dot(normal,normal)*dot(v,v));
      float tilt=(.48+.52*smoothstep(.40,.96,facing))*(.10+.90/(1.+risk*risk));
      float front=.10+.90/(1.+risk*risk*risk);
      float angular=lerp(tilt,front,smoothstep(.89,.98,facing));
      // On a narrow highlight one outlier can face away. Require
      // a tight center and a neighbor on each axis of the same sheet.
      float across=max(min(gap.x,gap.y),min(gap.z,gap.w));
      float inner=max(residual,.5*across)/(d*(.001*z+.0001));
      float facingSupport=smoothstep(.08,.30,facing);
      float rim=.72*smoothstep(1.,2.,risk)*(1.-smoothstep(.45,1.05,inner))*
          (1.-facingSupport);
      // A tracked plane keeps its depth confidence except at grazing
      // incidence, where a strong highlight can slide across it.
      float confidence=lerp(palm,max(front*facingSupport,max(angular,rim)),arm);
      float ceiling=1.-(1.-arm)*smoothstep(.0025,.009975,wrist2);
      float weight=arm>0 && strength>0 ? min(strength,ceiling*confidence) : ceiling*confidence;
      if(all(ok) || strength>0)strength=lerp(strength,weight,roll);
    }
    if(strength<=0)return false;
  }
  if(sleeve && (mist || rimBlend || retry || !all(ok))) {
    // During a nod the measured chest can pitch through the collar.
    // Project onto the camera's right axis to exclude roll and yaw.
    // Taper partially covered near cloth from 16 to 26 degrees/s.
    float limit=mantle?.975:.8;
    if(cloth && mist && !native && r3gm()==3u) {
      float dt2=skin[2].w*skin[2].w;
      float pitch=dot(float3(aR0.x,aR1.x,aR2.x),skin[6].xyz);
      limit*=1.-.92*smoothstep(1.96e-8*dt2,5.29e-8*dt2,pitch*pitch)*(1.-smoothstep(.12,.18,f.sz));
    }
    if(haze && cloth) {
      // A single uncertain depth or mask could straddle a fold. Taper
      // before the center or any neighbor reaches the sheet's margin.
      if(!all(ok) || !all((asuint(ring)&62u)==48u))return false;
      float4 gap=abs(ring*z-bP.w)/ring;
      float edge=max(max(gap.x,gap.y),max(gap.z,gap.w));
      float margin=max(residual/d,edge/1.5)/(.004*z+.0004);
      float guide=max(1.,max(sz.x/sz2.x,sz.y/sz2.y));
      // One guide-pixel diagonal, plus half a texel of jitter.
      strength=limit*(1.-smoothstep(.5,1.,margin))*(1.-smoothstep(1.414214,1.914214,f.err/guide));
      return strength>0;
    }
    if(dot(float4(ok),1)>=3 && all((asuint(ring)&62u)==48u)) {strength=min(strength,limit);return true;}
    if(mist || rimBlend)return false;
  }
  // Broaden the test only inside the same moving, opaque material.
  // Require all four depths when the center lands on a different layer.
  if(tuft && cloth && all((asuint(ring)&63u)==48u) && dot(float4(ok),1)>=(wide?4:2)) {
    strength=(rimBlend || !all(ok))?.8:1;
    return true;
  }
  if(retry)return false;
  if(collar<.045) {
    if(!all(ok) || (asuint(d)&63u)!=16u || any((asuint(ring)&63u)!=16u))return false;
    strength*=smoothstep(-.012,.002,collar);
    strength*=1.-.36*smoothstep(14.,30.,skin[2].w)*(1.-smoothstep(.026,.041,collar));
  }
  if(plate || (f.err>.35 && !tuft && !sleeve)) {
    if(!all(ok) || (asuint(d)&63u)!=(tag&63u) ||
       any((asuint(ring)&63u)!=(tag&63u)))return false;
    // Reject uncertain moving samples during a fast tracked turn.
    if(moving && !native && (skin[7].w==0 ||
       dot(skin[6].xyz,skin[6].xyz)>6.16e-7*skin[2].w*skin[2].w))return false;
  }
  // Thin stationary clothing can have two neighbors on another fold.
  // Both solves must agree at the center. Require opaque hero across
  // the entire ring, then taper out by 6 cm/s of measured torso travel.
  [branch] if(confirmed && r3gm()==0u && nearNative && prm2.w>0 && (which&6144u)==6144u &&
     f.sz>.075 && f.err<=.35 && (tag&63u)==32u && (asuint(d)&63u)==32u &&
     !all(ok) && dot(float4(ok),1)>=2 && all((asuint(ring)&63u)==32u)) {
    float3 shift=skin[8].xyz-skin[7].xyz;
    float speed=dot(shift,shift)/(skin[2].w*skin[2].w);
    float depth=residual/(d*(z+.1));
    strength=(.65+.35*smoothstep(.10,.20,f.sz))*(1.-smoothstep(.002,.0035,depth))*
             (1.-smoothstep(9.e-10,3.6e-9,speed));
    return strength>0;
  }
  if(cloth && (rimBlend || !all(ok)))strength=.8;
  return (all(ok) || ((steel || cloth) && dot(float4(ok),1)>=3)) &&
         all((asuint(ring)&32u)==(tag&32u));
}
// At face distance A can see the glove in front of a stationary
// handle. Verify the held ray against the grip, blade and hand mask
// before replacing a row fill. No hit or moving pose is displaced.
bool r3quietHilt(float2 t,C3 h,bool farFill,bool behind) {
  float2 shift=(h.su-t)*sz.xy;
  float3 l=hR1.xyz-hR0.xyz,r=hprm2.xyz-hT.xyz,tool=skin[10].xyz-skin[11].xyz;
  // A stationary grip can still have submillimeter weapon animation.
  // Above half a millimeter require both tracked hands and all three
  // orientations to be fixed, and restrict recovery to the measured
  // glove and wrap overlap. Other paths keep the half-millimeter limit.
  bool drift=dot(tool,tool)>.0005*.0005;
  if(drift && (dot(tool,tool)>.0009*.0009 || max(dot(l,l),dot(r,r))>=1.e-10 ||
      max(dot(hP.xyz,hP.xyz),dot(hR2.xyz,hR2.xyz))>=4.e-10 ||
      dot(skin[9].xyz,skin[9].xyz)>=4.e-10))return false;
  if(dot(shift,shift)>.04 ||
     dot(skin[9].xyz,skin[9].xyz)>=.000001 ||
     max(dot(l,l),dot(r,r))>=.0005*.0005 || max(dot(hP.xyz,hP.xyz),dot(hR2.xyz,hR2.xyz))>=.000001)return false;
  float3 p=r3heldW(h.su,h.sz,false),off=p-skin[11].xyz;
  float3 shaft=skin[18].xyz-skin[10].xyz;
  float len2=dot(shaft,shaft);
  float along=dot(shaft,off)/max(.0001,len2);
  float3 side=off-shaft*along,grip=p-hT.xyz;
  if(len2<.09 || along>=0 || dot(off,off)>.20*.20 ||
     dot(side,side)>.055*.055 || dot(grip,grip)>.10*.10)return false;
  float radius2=dot(side,side);
  bool original=!drift && radius2<=.048*.048 && h.sz<.35;
  // A palm can cover the flared wrapping or the handle next to the
  // guard. The measured held eye must be stationary over its footprint.
  bool wrap=h.sz>.20 && h.sz<.30 && radius2>.044*.044 && dot(off,off)>.14*.14;
  bool neck=h.sz>=.30 && h.sz<.40 && radius2<.032*.032 && dot(off,off)<.12*.12;
  bool proof=behind && (wrap || neck) && dot(shift,shift)<.0004;
  if(!original && !proof)return false;
  float2 uv;float z;
  if(!r3toA(p,uv,z) || any(uv<0) || any(uv>=1))return false;
  float d=r3d(false,r3texel(false,uv));
  int2 at=r3texel(true,h.su);
  if((asuint(d)&62u)!=32u || any(at<1) || any(at>=r3dsz(true)-1))return false;
  float b=r3d(true,at);
  if((asuint(b)&46u)!=0u)return false;
  float4 ring=float4(r3d(true,at-int2(1,0)),r3d(true,at+int2(1,0)),
                     r3d(true,at-int2(0,1)),r3d(true,at+int2(0,1)));
  bool narrow=dot(side,side)<=.044*.044;
  bool covered=d*(z-.004)>aP.w;
  // Marked grip interiors must carry the same clean motion tag
  // across the full cross and be hidden by a nearby glove in A.
  if((asuint(b)&16u)!=0u)
    return !drift && farFill && narrow && covered && h.sz<.245 && d*(z-.035)<aP.w &&
           (asuint(b)&63u)==16u && all((asuint(ring)&63u)==16u && abs(ring-b)<.010*b);
  // At the guard, a single held neighbor may be on the occluding
  // glove. Require the same glove depth within 4 mm and one more
  // matching current neighbor. Keep the full cross on the lower wrap.
  bool4 flat=(asuint(ring)&62u)==0u && abs(ring-b)<.005*b;
  bool seam=neck && dot(float4(flat),1)==3 &&
      any((asuint(ring)&62u)==32u && abs(ring*aP.w-d*bP.w)<.004*ring*d);
  [branch] if(proof && d*(z-.010)>aP.w && d*(z-(drift && neck?.025:.035))<aP.w && (all(flat) || seam)) {
    // A failed fresh seed alone cannot replace the row. Verify the
    // occluding glove at the actual held projection and two neighbors.
    int2 atF=r3texel(false,uv);
    if(all(atF>=1) && all(atF<r3dsz(false)-1)) {
      float4 front=float4(r3d(false,atF-int2(1,0)),r3d(false,atF+int2(1,0)),
                         r3d(false,atF-int2(0,1)),r3d(false,atF+int2(0,1)));
      if(dot(float4((asuint(front)&62u)==32u && abs(front-d)<.018*d),1)>=(seam?3:2))return true;
    }
  }
  if(!original)return false;
  if(narrow && covered && h.sz<.30)
    return dot(float4((abs(ring-b)<.025*b)&&((asuint(ring)&46u)==0u)),1)>=3;
  // A seam at the glove can invalidate the depth seed in A.
  // Require an adjacent current sample of this exact handle surface.
  if(!farFill || h.sz<.27 || d*(z-.035)>=aP.w || d*(z+.016)<=aP.w ||
     !all((asuint(ring)&62u)==0u && abs(ring-b)<.020*b))return false;
  int2 p0=r3texel(false,uv);
  if(any(p0<1) || any(p0>=r3dsz(false)-1))return false;
  float4 around=float4(r3d(false,p0-int2(1,0)),r3d(false,p0+int2(1,0)),
                       r3d(false,p0-int2(0,1)),r3d(false,p0+int2(0,1)));
  return any((asuint(around)&62u)==0u && abs(around*z-aP.w)<.003*around);
}

// Inputs to the ceiling are display colors. A saturated channel
// may represent many levels in PQ. Never brighten it or let a small
// display correction erase its unrepresented highlight.
float3 r3dimSteel(float3 raw,float3 level,float3 amount) {
  [branch] if(!afwPQ())return raw-amount;
  float3 target=afwDecisionPack(level-amount);
  return clamp(target,max(0.,raw-2.*amount),raw);
}
// A blade can hide the same world ray in both source images. Row
// fill may then import distant light. Keep the measured fill depth.
// Correct its color only if local world samples support the change.
float3 r3bladeFill(float2 t,C3 h,float farZ,float3 color) {
  if((asuint(r3d(true,r3texel(true,h.su)))&46u)!=0u)return color;
  float3 base=skin[11].xyz,span=skin[18].xyz-skin[10].xyz;
  float3 axis=r3qrot(skin[9],span);
  float3 offset=r3heldW(h.su,h.sz,false)-base;
  float along=dot(offset,axis)/max(dot(axis,axis),1.e-7);
  float3 gap=offset-axis*along;
  if(along<.02 || along>1.06 || dot(gap,gap)>.04*.04)return color;
  R3Ray fresh=r3ray(false,t),old=r3ray(true,t);
  float depthF=-fresh.o.z-fresh.dir.z*farZ,depthH=-old.o.z-old.dir.z*farZ;
  float2 back=fresh.inf+fresh.scale/depthF;
  float2 front=fresh.inf+fresh.scale/(-fresh.o.z-fresh.dir.z*h.tz);
  float2 uv=old.inf+old.scale/depthH;
  if(fresh.dir.z>=-.10 || old.dir.z>=-.10 || depthH<=1 ||
     any(min(uv,min(back,front))<=0) || any(max(uv,max(back,front))>=1))return color;
  float a=r3d(false,r3texel(false,back)),b=r3d(false,r3texel(false,front));
  if((asuint(a)&62u)!=16u || a*1.25<=aP.w || (asuint(b)&62u)!=0u || b*1.30>=aP.w)return color;

  float3 now=aP.xyz+rotR(aR0,aR1,aR2,ray(aT,back))*(aP.w/a)-skin[10].xyz;
  float fraction=dot(span,now)/max(dot(span,span),1.e-7);
  float3 mismatch=now-span*fraction;
  if(fraction<.01 || fraction>1.08 || dot(mismatch,mismatch)>.05*.05)return color;

  // Probe normal to the tracked blade. Opposite edges can be
  // hidden in one eye. Require two separate quiet background pairs.
  // Only refine the bound on a moving blade when the exposed
  // background at its old position agrees with the donor's depth.
  float3 travel=(skin[10].xyz-base)+along*(span-axis);
  bool isolate=abs(b*depthF-aP.w)<.06*aP.w && dot(travel,travel)>.010*.010;
  float3 ceiling=0,second=0;
  uint support=0;
  [loop]for(int camera=0;camera<2;++camera) {
    bool held=camera!=0;
    float z=held?depthH:depthF,nearZ=held?bP.w:aP.w;
    int2 center=r3texel(held,held?uv:back),ds=r3dsz(held);
    float3 u=held?rotT(bR0,bR1,bR2,base-bP.xyz):rotT(aR0,aR1,aR2,skin[10].xyz-aP.xyz);
    float3 v=held?rotT(bR0,bR1,bR2,axis):rotT(aR0,aR1,aR2,span);
    float4 lens=held?bT:aT;
    float2 n=cross(u,v).xy*(lens.yw-lens.xz)/float2(ds);
    float spread=max(abs(n.x),abs(n.y));
    if(!(spread>1.e-9))continue;
    n/=spread;
    [loop]for(int dir=-1;dir<=1;dir+=2) {
      [loop]for(int j=0;j<3;j++) {
        int distance=j==0?3:j==1?8:20;
        int2 r=center+int2(round(n*(dir*distance)));
        int2 s=center+int2(round(n*(dir*(distance+2))));
        if(any(min(r,s)<2) || any(max(r,s)>=ds-2))break;
        float d=r3d(held,r),e=r3d(held,s);
        if(((asuint(d)|asuint(e))&62u)!=0u || !(d*1.30<nearZ &&
           d*z*.65<nearZ && d*z*1.35>nearZ) || abs(d-e)>=.08*e)continue;
        int2 ip=int2(r3center(held,r)*sz.xy),op=int2(r3center(held,s)*sz.xy);
        float3 inner=held?CB.Load(int3(ip,0)).rgb:CA.Load(int3(ip,0)).rgb;
        float3 outer=held?CB.Load(int3(op,0)).rgb:CA.Load(int3(op,0)).rgb;
        inner=afwDecision(inner);
        outer=afwDecision(outer);
        bool quiet=all(abs(inner-outer)<=.06);
        float3 light=max(inner,outer)*(quiet?1.:0.75);
        second=max(second,min(ceiling,light));
        ceiling=max(ceiling,light);
        if(quiet)support++;
        break;
      }
    }
  }
  // One isolated patch need not preserve a remote row glint.
  // Keep light supported by two independent edge probes.
  if(isolate)ceiling=clamp(second+.02,ceiling-.24,ceiling);
  float3 level=afwDecision(color),excess=level-ceiling;
  if(support<2u || any(excess<=0) || dot(excess,float3(.2126,.7152,.0722))<.043)return color;
  return r3dimSteel(color,level,.875*excess);
}
// A bright strip in the previous eye can be assigned background
// depth. Remove only the light confirmed to be on the moving blade,
// when its new projection has moved away from this world ray.
float3 r3bladeTrail(float2 t,C3 f,C3 h,float3 color) {
  int2 mid=r3texel(true,h.su);
  uint oldBits=asuint(r3d(true,mid));
  if((oldBits&48u)!=0u)return color;
  bool faint=!h.rimMotion || (f.clearMask&2u)==0u;
  bool mist=(h.clearMask&1024u)!=0u || f.bladeEdge<=1.e-7 ||
            ((asuint(h.bladeEdge)|oldBits)&14u)!=0u;
  // In haze both center rays must agree on depth and coverage.
  if(mist || faint) {
    uint fresh=asuint(r3d(false,r3texel(false,f.su)))&63u;
    uint held=oldBits&63u;
    if(mist) {
      if(min(fresh,held)<2u || max(fresh,held)>12u || max(fresh,held)-min(fresh,held)>1u ||
         h.tz<3.5 || abs(f.tz-h.tz)>.015*min(f.tz,h.tz)+.01)return color;
    } else if((fresh&held&1u)==0u)return color;
  }
  float3 base=skin[10].xyz,old=skin[11].xyz,span=skin[18].xyz-base;
  float3 prior=r3qrot(skin[9],span);
  float3 delta=r3heldW(h.su,bP.w/h.bladeEdge,false)-old;
  float u=dot(delta,prior)/max(dot(prior,prior),1.e-8);
  float3 gap=delta-prior*u;
  float radius2=dot(gap,gap);
  if(u<.03 || u>1.06 || radius2>.035*.035)return color;

  // The lengths below are signed-distance denominators in depth
  // pixels. Evaluate both using the held depth grid as a common unit.
  float2 inv=1./float2(r3dsz(true));
  float3 a=cross(rotT(bR0,bR1,bR2,old-bP.xyz),rotT(bR0,bR1,bR2,prior));
  float3 b=cross(rotT(dR0,dR1,dR2,base-dP.xyz),rotT(dR0,dR1,dR2,span));
  float2 n=a.xy*(bT.yw-bT.xz)*inv;
  float2 newNormal=b.xy*(dT.yw-dT.xz)*inv;
  float before=dot(a,ray(bT,h.su))/max(1.e-9,length(n));
  float after=dot(b,ray(dT,t))/max(1.e-9,length(newNormal));
  // A curved tip can recede from the pixel while moving closer to
  // the line from the hand to the tip. In that case require measured
  // lateral travel, aligned normals and a bright steel witness.
  float shift=after-before;
  bool outer=mist || radius2>.018*.018 || abs(after)<max(3.5,abs(before)+1.6);
  bool fast=false;
  if(outer) {
    float cosine=dot(n,newNormal);
    float3 travel=(base-old)+(span-prior)*u;
    float length2=dot(travel,travel);
    if(!(abs(shift)>=5. && cosine>0. && cosine*cosine>.85*dot(n,n)*dot(newNormal,newNormal) &&
         length2>.004*.004))return color;
    // Otherwise only a witness on the retreating side may authorize a change.
    fast=abs(shift)>=16. && abs(after)>=5. && u>.45 && length2>.020*.020;
  }
  n/=max(1.e-9,max(abs(n.x),abs(n.y)));

  // Retain a bright background detail seen at any of the four
  // current color taps. Search for adjacent, measured moving steel
  // on both sides of the old ray before fading any excess.
  float4 red=CA.GatherRed(S0,f.su),green=CA.GatherGreen(S0,f.su),blue=CA.GatherBlue(S0,f.su);
  float3 high=float3(r3max4(red),r3max4(green),r3max4(blue));
  [branch] if(afwPQ()) {
    // Gamut conversion mixes channels. Take maxima after conversion.
    high=0.;
    [loop] for(int j=0;j<4;j++)
      high=max(high,afwDecision(float3(red[j],green[j],blue[j])));
  }
  float3 weight=float3(.2126,.7152,.0722),level=afwDecision(color),excess=level-high;
  if(any(excess<=0) || dot(excess,weight)<.035)return color;
  if(mist && (excess.z<.7*excess.x || dot(excess,weight)<.055))return color;
  [loop]for(int i=0;i<6;i++) {
    int offset=(1+i/2)*((i&1)?1:-1);
    if(outer && !fast && offset*shift>=0.)continue;
    int2 pos=mid+int2(round(n*offset));
    if(any(pos<1) || any(pos>=r3dsz(true)-1))continue;
    float d=r3d(true,pos);
    if((asuint(d)&(mist?48u:62u))!=16u || abs(d-h.bladeEdge)>.05*h.bladeEdge)continue;
    int2 pixel=int2(r3center(true,pos)*sz.xy);
    float3 witness=afwDecision(CB.Load(int3(pixel,0)).rgb);
    if((outer || faint) && dot(witness,weight)<.33)continue;
    // Warm flames retain their own color even next to a blade.
    if(mist && (witness.b+.03<witness.r || dot(witness-level,weight)<.03))continue;
    if(dot(level-witness,weight)<(i>=4?0.:.04))return r3dimSteel(color,level,.9*excess);
  }
  return color;
}
// A marked steel center can lie between the fresh grid seeds. Use
// the old hit only to find the exact current texel. Its depth, color,
// tracked position and two local neighborhoods must all agree.
bool r3steelCenter(float2 t, C3 f, C3 h, float B, out float2 uv, out float z) {
  uv=0; z=0;
  R3Ray a=r3ray(false,t);
  float expected=-a.o.z-a.dir.z*h.tz;
  float2 first=a.inf+a.scale/max(.001,expected);
  if(a.dir.z>=-.001 || expected<=.1 || any(first<=0) || any(first>=1))return false;
  int2 xy=r3texel(false,first),old=r3texel(true,h.su);
  float d=r3d(false,xy);
  if((asuint(d)&62u)!=16u ||
     (asuint(r3d(false,r3texel(false,f.su)))&62u)!=0u ||
     !(d>1e-7) || abs(d*expected-aP.w)>.006*aP.w+.001*d)return false;
  uv=a.inf+a.scale*(d/aP.w);
  if(any(xy!=r3texel(false,uv)) || any(xy<1) || any(xy>=r3dsz(false)-1) ||
     any(old<1) || any(old>=r3dsz(true)-1))return false;
  z=(-aP.w/d-a.o.z)/a.dir.z;
  float3 P=dP.xyz+rotR(dR0,dR1,dR2,ray(dT,t))*z;
  float3 axis=skin[18].xyz-skin[10].xyz,off=P-skin[10].xyz;
  float s=dot(axis,off)/max(1.e-8,dot(axis,axis));
  float3 radial=off-axis*s;
  if(s<.05 || s>1.03 || dot(radial,radial)>.018*.018)return false;
  [unroll] for(int i=0;i<4;++i) {
    int delta=(i&1)?1:-1;
    int2 offset=i<2?int2(delta,0):int2(0,delta);
    float f0=r3d(false,xy+offset),h0=r3d(true,old+offset);
    if(((asuint(f0)|asuint(h0))&46u)!=0u ||
       abs(f0-d)>=.025*d || abs(h0-B)>=.025*B)return false;
  }
  return true;
}
bool r3stillGrip() {
  float3 shift=skin[10].xyz-skin[11].xyz;
  return r3state()==-1 && r3nativePose()==0 &&
         dot(shift,shift)<=1e-6 && dot(skin[9].xyz,skin[9].xyz)<=1e-6;
}
bool r3pommelRing(bool old,int2 p,float d) {
  if(any(p<1) || any(p>=r3dsz(old)-1))return false;
  float4 ring=float4(r3d(old,p-int2(1,0)),r3d(old,p+int2(1,0)),
                     r3d(old,p-int2(0,1)),r3d(old,p+int2(0,1)));
  return dot(float4((abs(ring-d)<.015*d)&&((asuint(ring)&46u)==0u)),1)>=3;
}
#if defined(AFW_R3_NO_QUIET) && !defined(AFW_R3_UNGRIPPED) && !defined(AFW_R3_STILL) && !defined(AFW_R3_NO_BLADE)
// A farther grip can be hidden from A by its own end cap or by a
// different sleeve. Confirm both depths in B and prove that the closer
// surface moves clear of the destination ray at the actual eye baseline.
bool r3gripVisibility(float3 D,float3 P,float2 a,float za,float ad) {
  uint mark=asuint(ad)&62u;
  if(mark!=16u && mark!=48u)return false;
  float delta=za*ad-aP.w;
  [branch] if(abs(delta)<.003*ad) {
    if(mark!=16u)return false;
    int2 p=r3texel(false,a);
    if(any(p<1) || any(p>=r3dsz(false)-1))return false;
    float4 ring=float4(r3d(false,p-int2(1,0)),r3d(false,p+int2(1,0)),
                       r3d(false,p-int2(0,1)),r3d(false,p+int2(0,1)));
    if(any((asuint(ring)&32u)!=0u))return false;
    return dot(float4(((asuint(ring)&62u)==16u) && abs(ring*za-aP.w)<.003*ring),1)>=2;
  }
  if(delta<=.003*ad || delta>.15*ad)return false;
  float3 eye=rotT(dR0,dR1,dR2,aP.xyz-dP.xyz);
  float3 front=lerp(eye,P,aP.w/(ad*za));
  float z=-front.z;
  if(z<=dP.w || abs(front.x-D.x*z)*r3dsz(true).x<=2*z*(dT.y-dT.x))return false;
  float4 u=float4(front,1);
  float3 b=float3(dot(gripHeld[0],u),dot(gripHeld[1],u),dot(gripHeld[2],u));
  if(b.z>=-bP.w)return false;
  int2 p=r3texel(true,b.xy/(-b.z));
  if(any(p<0) || any(p>=r3dsz(true)))return false;
  float bd=r3d(true,p);
  if((asuint(bd)&62u)!=mark || !(abs(-b.z*bd-bP.w)<.0025*bd))return false;
  // A second intersection on the target ray must not hit the occluder.
  u=float4(D*z,1);
  float3 c=float3(dot(gripFresh[0],u),dot(gripFresh[1],u),dot(gripFresh[2],u));
  if(c.z>=-aP.w)return false;
  int2 k=r3texel(false,c.xy/(-c.z));
  if(any(k<0) || any(k>=r3dsz(false)))return false;
  float cd=r3d(false,k);
  return cd>1e-7 && cd*(za+.012)<aP.w;
}

bool r3slideGrip(float2 t,C3 f,C3 h,bool stale,int cls,float chosen,out float2 uv,out float z) {
  uv=0;z=0;
  bool outer=gripMotion.w>1.5;
  // Keep both foreground hits. Failed seeds alone cannot own a fill.
  if((f.fg || h.fg) && (!outer || cls!=5 || f.ok || h.ok))return false;
  [branch] if(outer) {
    if(cls==1 || chosen<.85 || chosen>=5 || (f.ok && f.tz<.85) ||
       (h.ok?(!stale || h.err>.25 || h.sz<.115 || h.sz>.5):
        !(h.err>.71 && h.err<.020*r3dsz(true).y)))return false;
  }
  bool missed=!h.ok && ((h.sz>=dP.w && h.sz<.16) || (h.sz>.7 && h.sz<2)) &&
              h.err>.71 && h.err<.02*r3dsz(true).y;
  bool clipped=h.ok && h.sz<.16 && h.sz>=dP.w && h.err<=.2 && stale;
  bool rim=!f.ok && f.have && f.err>4 && f.sz>=dP.w && f.sz<.16 &&
           (f.su.x>.999 || f.su.x<.001);
  bool edgeMiss=!f.ok && f.have && f.err>4 && !rim &&
       ((f.sz>=dP.w && f.sz<.16) || (f.sz>.8 && f.sz<2));
  uint freshTag=0;
  [branch] if(!outer) {
    if(cls==6 && !edgeMiss)return false;
    [branch] if(!(missed || clipped) ||
                !(rim || edgeMiss || (f.ok && f.tz>.8 && f.tz<2)))return false;
    uint oldTag=asuint(r3d(true,r3texel(true,h.su)))&62u;
    freshTag=asuint(r3d(false,r3texel(false,f.su)))&62u;
    if(freshTag!=((rim || (edgeMiss && f.sz<.16))?16u:0u) || !(oldTag==16u || (oldTag==0u && h.sz>.7)))return false;
  }
  // The host has already moved both source cameras into target space.
  float3 D=ray(dT,t);
  float3 origin=float3(gripHeld[0].w,gripHeld[1].w,gripHeld[2].w);
  float3 direction=float3(dot(gripHeld[0].xyz,D),dot(gripHeld[1].xyz,D),dot(gripHeld[2].xyz,D));
  float initial=-origin.z-direction.z*(outer?.25:.13);
  if(!(direction.z<=-.10 && initial>1e-5 && bP.w>1e-5))return false;
  float invDepth=rcp(-direction.z);
  float2 base=direction.xy*invDepth;
  float2 slope=(origin.xy+base*origin.z)/bP.w;
  float lo=-origin.z-direction.z*(outer?.11:max(dP.w,.085)),hi=-origin.z-direction.z*(outer?.51:.175);
  int2 tex=0;
  float raw=0;
  uv=base+slope*(bP.w/initial);
  [loop] for(int i=0;i<3;++i) {
    tex=r3texel(true,uv);
    if(any(tex<1) || any(tex>=r3dsz(true)-1))return false;
    raw=r3d(true,tex);
    if(!(raw>1e-7 && raw<=1.00001) || (asuint(raw)&32u)!=0u || (asuint(raw)&15u)>3u)return false;
    if(lo*raw>bP.w || hi*raw<bP.w)return false;
    uv=base+slope*raw;
    if(all(r3texel(true,uv)==tex))break;
  }
  z=(bP.w/raw+origin.z)*invDepth;
  if(!(outer?(z>=.12 && z<.5):(z>=dP.w*1.0005 && z<.16)) || (asuint(raw)&62u)!=16u ||
     (f.ok && f.tz<=z*(outer?3:6)) || any(abs(uv-r3center(true,tex))*r3dsz(true)>.57))return false;
  float3 P=D*z,local=P+gripMotion.xyz;
  float s=dot(local,gripAxis.xyz)*abs(gripAxis.w);
  float3 radial=local-s*gripAxis.xyz;
  float radius=.035-.190*s;
  bool guard=outer && abs(s)<.036 && dot(radial,radial)<.060*.060;
  if(!guard && (s<-.38 || s>(outer?-.06:-.12) || dot(radial,radial)*abs(gripAxis.w)>radius*radius))return false;
  float4 pt=float4(P,1);
  float3 fresh=float3(dot(gripFresh[0],pt),dot(gripFresh[1],pt),dot(gripFresh[2],pt));
  float za=-fresh.z;
  if(!(za>1e-5))return false;
  float2 a=fresh.xy/za;
  if(abs(a.x-.5)>.75 || a.y<0 || a.y>=1)return false;
  bool outside=a.x<0 || a.x>=1;
  int2 dims=r3dsz(false),edge=r3texel(false,a);
  if(outside)edge.x=a.x<0?0:dims.x-1;
  if(edge.x<0 || edge.x>=dims.x || edge.y<1 || edge.y>=dims.y-1 || dims.x<2)return false;
  float ad=r3d(false,edge);
  if(!(ad>1e-7 && ad<=1))return false;
  [branch] if(outer) {
    if(outside || z<dP.w*1.0005)return false;
    [branch] if((asuint(ad)&62u)==0u && ad*za*4<aP.w && s<-.20 && h.ok && stale && abs(h.sz-z)<.010) {
      if(edge.x<1 || edge.x>=dims.x-1)return false;
      int support=0;
      [loop]for(int j=0;j<9;++j) {
        float v=r3d(false,edge+int2(j%3-1,j/3-1));
        uint mask=asuint(v)&62u;
        if(!(v>1e-7 && v<=1))return false;
        if(mask==0u && v*za*4<aP.w)continue;
        if(mask!=16u || !(abs(za*v-aP.w)<.004*v))return false;
        if(abs(za*v-aP.w)<.002*v)++support;
      }
      if(support<3)return false;
    } else if(!r3gripVisibility(D,P,a,za,ad))return false;
  } else {
    bool rear=(asuint(ad)&62u)==0u && ad*za*4<aP.w;
    bool wrap=(asuint(ad)&62u)==16u && ad*za<aP.w+.004*ad &&
              abs(ad*za-aP.w)<(outside?.022:.002)*ad;
    if((!wrap && !(rear && outside)) || (rim && (!wrap || abs(ad*f.sz-aP.w)>.002*ad)))return false;
    if(edgeMiss) {
      if(outside || !wrap || (freshTag==16u && abs(f.sz-za)>.004))return false;
      bool projected=abs(ad*za-aP.w)<.0005*ad;
      if(!projected && (cls==6 || any(abs(a-f.su)>.008) ||
         (freshTag==16u && abs(ad*f.sz-aP.w)>.002*ad)))return false;
    }
    int inward=(edge.x==0 || (edge.x<dims.x-1 && gripAxis.w<0))?1:-1;
    float3 adjacent=float3(r3d(false,edge+int2(inward,0)),
                           r3d(false,edge+int2(0,1)),r3d(false,edge-int2(0,1)));
    bool3 coherent=((asuint(adjacent)^asuint(ad))&62u)==0u && abs(adjacent-ad)<.015*ad;
    [branch] if(!all(coherent)) {
      // A single edge tap may switch between a verified grip and distant
      // background. A closer or actor tap always vetoes the correction.
      if(dot(int3(coherent),int3(1,1,1))<2)return false;
      float n=!coherent.x?adjacent.x:(!coherent.y?adjacent.y:adjacent.z);
      bool farTap=(asuint(n)&62u)==0u && n>1e-7 && n*za*6<aP.w;
      bool wrapTap=(asuint(n)&62u)==16u && n>1e-7 && n<=1 &&
          n*za<aP.w+.002*n && abs(n*za-aP.w)<.022*n;
      if(!((wrap && farTap) || (outside && rear && wrapTap)))return false;
    }
  }
  float2 inv=r3inverseExtent(true);
  float4 nearest=raw;
  [loop]for(int j=0;j<4;++j) {
    float4 q=r3depthGather(true,tex+int2(j&1,j>>1),inv);
    if(!all((asuint(q)&62u)==16u && abs(q-raw)<(outer?.012:.025)*raw))return false;
    nearest=max(nearest,q);
  }
  // The nearest sample must remain visible through the target near cut.
  return bP.w+r3max4(nearest)*(origin.z+dP.w*1.0005*direction.z)>0;
}
#endif

// The renderer marks carried geometry separately from the arm. At face
// distance parallax can put this eye's surface completely outside A.
// Intersect this pixel in the object's rigid frame, never in the stale
// screen footprint, and require a measured, locally continuous B surface.
bool r3attachment(float2 t, C3 f,C3 h, bool stale, bool guardMiss, bool carry, out float2 huv, out float z) {
  huv=0;z=0;
  float3 O=dP.xyz-skin[10].xyz,D=rotR(dR0,dR1,dR2,ray(dT,t));
  float3 W=skin[11].xyz-bP.xyz+r3qrot(skin[9],O);
  float3 origin=rotT(bR0,bR1,bR2,W);
  float3 direction=rotT(bR0,bR1,bR2,r3qrot(skin[9],D));
  if(direction.z>-.10)return false;
  float start=(-h.sz-origin.z)/direction.z;
  float3 axis=skin[18].xyz-skin[10].xyz;
  // At grazing incidence both grid seeds can miss the guard. Intersect
  // its tracked plane only to find a candidate texel in B. Depth and
  // color must come from the same measured surface below.
  [branch] if(guardMiss) {
    if(!f.ok || f.fg || r3nativePose()!=0 || skin[2].w>36 ||
       (which&6144u)!=6144u || !(prm2.w>0 && R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5))return false;
    float L=length(axis),side=dot(axis,O),den=dot(axis,D);
    if(L<=.3 || abs(side)<=.030*L || abs(den)<.1*L ||
       abs(dot(axis,aP.xyz-skin[10].xyz))>=.018*L)return false;
    start=-side/den;
    if(start<.17 || start>=.22 || length(O+D*start)>.048)return false;
  }
  int2 coord;float d=0;float2 target=proj(bT,origin+direction*start);
  [branch] if(start<.05 || start>.55) return false;
  [loop]for(int j=0;j<3;j++) {
    coord=r3texel(true,target);
    if(any(coord<1)||any(coord>=r3dsz(true)-1))return false;
    d=r3d(true,coord);
    if(!(d>1e-7) || (asuint(d)&32u)!=0u || (prm2.w>0 && (asuint(d)&15u)>3u))return false;
    z=(-bP.w/d-origin.z)/direction.z;
    if(z<dP.w||abs(z-start)>.045)return false;
    huv=proj(bT,origin+direction*z);
    if(all(r3texel(true,huv)==coord))break;
    if(guardMiss)return false;
    target=huv;
  }
  float2 err=(huv-r3center(true,coord))*float2(r3dsz(true));
  if(any(abs(err)>.57))return false;
  float3 P=dP.xyz+D*z;
  float2 g=r3link(P,skin[10].xyz,skin[18].xyz);
  [branch] if(carry && (f.ok || g.y<-.055)) {
    float width=.035-.190*g.y;
    float3 side=P-skin[10].xyz-axis*g.y;
    if(!(prm2.w>0 && R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5 && (which&6144u)==6144u &&
         g.y>-.38 && g.y<-.19 && z>.16 && z<.30 && z>=dP.w &&
         (!f.ok || f.tz>z+.025) && (asuint(d)&62u)==16u &&
         all(r3texel(true,huv)==coord) && abs(h.sz-z)<.014 &&
         dot(side,side)<min(.075*.075,dot(axis,axis)*width*width)))return false;
    float2 a;float za;
    if(!r3toA(P,a,za) || any(a<0) || any(a>=1))return false;
    float d0=r3d(false,r3texel(false,a));
    return (asuint(d0)&62u)==16u && d0>1e-7 && abs(d0*za-aP.w)<.002*d0;
  }
  bool overArm=f.ok && f.fg && r3nativePose()==0;
  // A still grip can project in front of a deeper sleeve. Require
  // direct support from both eyes before allowing that overlap.
  [branch] if(g.y<-.055) {
    if(g.y<-.38 || !f.ok || !h.ok || h.err>.20 || r3nativePose()!=0 ||
       !(prm2.w>0 && R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5) || (which&6144u)!=6144u)return false;
    // At face distance the wrap can leave A horizontally. Use its
    // border only as evidence of continuity. B still supplies the
    // actual intersection, with four matching raw neighbors.
    float3 shift=skin[10].xyz-skin[11].xyz,slide=dP.xyz-bP.xyz;
    float travel=dot(shift,shift),camera=dot(slide,slide),allowed=min(.006,.0002*skin[2].w);
    bool ride=r3state()!=-1 && travel<allowed*allowed && travel>.0005*.0005 &&
              camera>.0005*.0005 && camera<.010*.010 && dot(slide,shift)>.25*max(camera,travel) &&
              dot(skin[9].xyz,skin[9].xyz)<=1e-6;
    // At face distance the wrap can cross the other eye's border
    // while only the measured grip drifts. Verify both old footprints.
    bool drift=r3state()==-1 && travel>1.e-6 && travel<=.003*.003 &&
        camera<=.0005*.0005 && dot(skin[9].xyz,skin[9].xyz)<=1e-6 &&
        skin[4].w>0 && dot(skin[4].xyz-skin[5].xyz,skin[4].xyz-skin[5].xyz)<=.00025*.00025 &&
        skin[18].w>=1 && skin[18].w<=3 && skin[2].w>0 && skin[2].w<=50 &&
        g.y<-.12 && h.tz>=dP.w && abs(h.tz-z)<.003;
    bool edge=(r3stillGrip() || ride || drift) && !f.fg && z<.16 && f.tz>z*6;
    if(overArm ? f.tz<=z+.015 : (f.fg || !stale || !((edge || f.tz>=2.0) && f.tz<1e29) || (asuint(d)&62u)!=16u))return false;
    float width=.035-.190*g.y;
    float3 radial=P-skin[10].xyz-axis*g.y;
    if(dot(radial,radial)>dot(axis,axis)*width*width)return false;
    float2 fresh;float az;
    if(!r3toA(P,fresh,az))return false;
    bool outside=any(fresh<0) || any(fresh>=1);
#if !defined(AFW_R3_UPRIGHT) || !defined(AFW_R3_STILL) || defined(AFW_R3_NO_BLADE)
    if(!outside && !overArm && f.tz<2.0)return false;
#endif
    [branch] if(outside && drift) {
      int2 prev=r3texel(true,h.su);
      float old=r3d(true,prev);
      if((asuint(old)&62u)!=16u || !r3seatTile(true,prev,old) || !r3seatTile(true,coord,d))return false;
    }
    if(outside && (!edge || abs(fresh.x-.5)>.75 || fresh.y<0 || fresh.y>=1 ||
       (asuint(r3d(false,r3texel(false,f.su)))&62u)!=0u))return false;
    int2 ac=r3texel(false,fresh);
    if(outside)ac.x=fresh.x<0?0:r3dsz(false).x-1;
    float ad=r3d(false,ac);
    if(!(ad>1e-7 && ad<=1))return false;
#if defined(AFW_R3_UPRIGHT) && defined(AFW_R3_STILL) && !defined(AFW_R3_NO_BLADE)
    // A submillimetre grip update can move a silhouette by several
    // texels. Check the full held footprint in the socket frame.
    [branch] if(edge && (outside || f.tz<2) && skin[18].w==1 && skin[2].w<=24 && g.y<-.12 &&
       travel<=.0005*.0005 && camera<=.0005*.0005 && dot(skin[9].xyz,skin[9].xyz)<=1e-8 &&
       abs(h.tz-z)<.003 && h.tz>=dP.w) {
      bool rear=(asuint(ad)&62u)==0u && ad*az*4<aP.w;
      bool wrap=(asuint(ad)&62u)==16u && ad*az<aP.w+.004*ad && abs(ad*az-aP.w)<.022*ad;
      bool exact=(asuint(ad)&62u)==0u && abs(ad*az-aP.w)<.002*ad;
      bool good=(outside ? (rear || wrap) : (exact && (asuint(r3d(false,r3texel(false,f.su)))&62u)==0u)) &&
          (asuint(r3d(true,r3texel(true,h.su)))&62u)==16u &&
          ac.y>=1 && ac.y<r3dsz(false).y-1 && r3dsz(false).x>=2 &&
          (outside || (ac.x>=1 && ac.x<r3dsz(false).x-1));
      // Only recover a lost edge, where the original held ray
      // saw background immediately ahead of the wrap's motion.
      [branch] if(good && outside) {
        // A lost ray outside A needs an independent body-motion witness.
        float3 trunk=skin[7].xyz-skin[8].xyz;
        bool coMotion=skin[7].w>0 && dot(trunk,shift)>.5*max(dot(trunk,trunk),travel);
        int2 hc=r3texel(true,h.su);
        float2 delta=(h.su-huv)*r3dsz(true);
        int2 side=int2(delta.x>=0?1:-1,delta.y>=0?1:-1);
        bool lateral=abs(delta.x)>=abs(delta.y);
        int2 front=lateral?int2(2*side.x,0):int2(0,2*side.y);
        int2 flank=lateral?int2(0,2):int2(2,0);
        float4 n=float4(r3d(true,hc+int2(side.x,0)),r3d(true,hc+int2(0,side.y)),
                         r3d(true,hc+front-flank),r3d(true,hc+front+flank));
        bool4 gap=(asuint(n)&62u)==0u && n>1e-7 && 4*n<d;
        good=coMotion && all(hc>=2) && all(hc<r3dsz(true)-2) &&
             all((asuint(n)&46u)==0u && n>1e-7 && n<1.025*d) &&
             (any(gap.xy && abs(delta)>.5) ||
              (abs(ad*az-aP.w)>.008*ad && any(abs(delta)>.5) && any(gap.zw)));
      }
      [branch] if(good) {
        float4 support=float4(r3d(false,ac+int2(ac.x==0?1:-1,0)),
                              r3d(false,ac+int2(0,1)),r3d(false,ac-int2(0,1)),
                              r3d(false,ac+int2(outside?0:1,0)));
        good=all(((asuint(support)^asuint(ad))&62u)==0u && abs(support-ad)<.015*ad);
      }
      // A thin occluder can cover only a corner of a footprint.
      // Protect both the old ray and the current projected ray.
      float2 inv=r3inverseExtent(true),aInv=r3inverseExtent(false);
      int2 old=r3texel(true,h.su);
      // Require overlap or edge contact between the two footprints.
      int2 span=abs(old-coord);
      good=good && all(old>=1) && all(old<r3dsz(true)-1) &&
           all(span<=3) && span.x+span.y<=5;
      [loop] for(int j=0;j<4 && good;++j) {
        int2 step=int2(j&1,j>>1);
        float4 n=r3depthGather(true,coord+step,inv);
        float4 hn=r3depthGather(true,old+step,inv),an=r3depthGather(false,ac+step,aInv);
        good=all(((asuint(hn)|asuint(an))&46u)==0u && hn>1e-7 && hn<1.025*d &&
                 an>1e-7 && an*az<=aP.w+.004*an &&
                 (asuint(n)&62u)==16u && abs(n-d)<.015*d) &&
             bP.w+r3max4(n)*(origin.z+dP.w*1.0005*direction.z)>0;
      }
      if(good)return true;
    }
    if(!outside && !overArm && f.tz<2.0)return false;
#endif
    // A narrower eye can miss the wrap entirely. Require a uniform
    // border, matching held rays and a second ring on the grip.
    bool beyond=outside && abs(ad*az-aP.w)>.008*ad;
    [branch] if(beyond) {
      bool rear=(asuint(ad)&62u)==0u && ad*az*4<aP.w;
      bool nearEdge=(asuint(ad)&62u)==16u;
#if !defined(AFW_R3_NO_BLADE) && !defined(AFW_R3_UNGRIPPED) && (!defined(AFW_R3_UPRIGHT) || defined(AFW_R3_STILL))
      // A quiet border can lose its motion bit one frame before the
      // measured grip. Never recover it across a nearer surface.
      [branch] if((asuint(ad)&62u)==0u && ad*az<aP.w && aP.w-ad*az<.022*ad &&
          !overArm && r3state()==-1 && r3owners()==12u && R3_DOWN_42<.42 && r3gm()==3 &&
          skin[18].w==1 && skin[2].w<=24 && travel<=.0005*.0005 &&
          camera<=.0005*.0005 && dot(skin[9].xyz,skin[9].xyz)<=1e-8) {
        int2 inward=ac+int2(ac.x==0?1:-1,0);
        float2 corners=float2(r3d(false,inward-int2(0,1)),r3d(false,inward+int2(0,1)));
        nearEdge=all((asuint(corners)&62u)==0u && abs(corners-ad)<.015*ad);
      }
#endif
      nearEdge=nearEdge && abs(ad*az-aP.w)<.022*ad;
      if(!(rear || nearEdge) || g.y>-.12 || h.tz<dP.w || !(abs(h.tz-z)<.003) ||
         (asuint(r3d(true,r3texel(true,h.su)))&62u)!=16u || travel>.003*.003)return false;
    }
    [branch] if(outside && (beyond || (asuint(ad)&62u)!=16u)) {
      if(!beyond && (!r3stillGrip() || travel>.0005*.0005 || (asuint(ad)&62u)!=0u))return false;
      if(ac.y<1 || ac.y>=r3dsz(false).y-1 || r3dsz(false).x<2)return false;
      float3 nearBorder=float3(r3d(false,ac+int2(ac.x==0?1:-1,0)),
                               r3d(false,ac-int2(0,1)),r3d(false,ac+int2(0,1)));
      if(!all(((asuint(nearBorder)^asuint(ad))&62u)==0u && abs(nearBorder-ad)<.015*ad))return false;
    }
    // For a settled grip, keep the same sample as adjacent valid
    // held rows instead of alternating between two subpixel phases.
    [branch] if(outside && (drift || travel<=.0005*.0005) && abs(h.tz-z)<.003 && h.tz>=dP.w &&
       (asuint(r3d(true,r3texel(true,h.su)))&62u)==16u) {
      coord=r3texel(true,h.su);
      if(any(coord<1) || any(coord>=r3dsz(true)-1))return false;
      d=r3d(true,coord);
      huv=h.su;z=h.tz;
    }
    [branch] if(!outside && abs(ad*az-aP.w)>.003*ad) {
      // The other eye can see the nearer wrap across the stationary
      // pommel. Keep the held intersection only on the same grip.
      float3 wrist=skin[4].xyz-skin[5].xyz;
      return overArm && !stale && r3stillGrip() && r3owners()==12u && skin[18].w==1 &&
          skin[2].w<=24 && R3_DOWN_42>.42 && camera<1e-8 && dot(wrist,wrist)<1e-8 &&
          g.y>-.355 && g.y<-.25 && h.err<.02 && f.err<.25 &&
          z>.20 && h.tz>.20 && z<.26 && f.tz>z+.035 && abs(h.tz-z)<.006 &&
          (asuint(d)&63u)==1u && (asuint(ad)&46u)==0u &&
          ad*(az-.013)>aP.w && ad*(az-.08)<aP.w &&
          (asuint(r3d(false,r3texel(false,f.su)))&62u)==32u &&
          (asuint(r3d(true,r3texel(true,h.su)))&63u)==1u;
    }
    [branch] if(beyond) {
      if(any(coord<2) || any(coord>=r3dsz(true)-2))return false;
      float4 diagonal=float4(r3d(true,coord+int2(-2,-2)),r3d(true,coord+int2(2,-2)),
                             r3d(true,coord+int2(-2,2)),r3d(true,coord+int2(2,2)));
      if(!all((asuint(diagonal)&62u)==16u && abs(diagonal-d)<.025*d))return false;
    }
    bool quietHit=overArm || (!outside && (asuint(ad)&62u)!=16u);
    [branch] if(quietHit) {
      if(!r3stillGrip() || ((asuint(ad)|asuint(d))&46u)!=0u || abs(ad*az-aP.w)>.002*ad ||
         !r3pommelRing(false,ac,ad))return false;
    }
    float4 close=float4(r3d(true,coord-int2(1,0)),r3d(true,coord+int2(1,0)),
                        r3d(true,coord-int2(0,1)),r3d(true,coord+int2(0,1)));
    uint moving=quietHit?0u:16u;
    return dot(float4((abs(close-d)<(quietHit?.015:.025)*d)&&((asuint(close)&(46u|moving))==moving)),1)>=(outside?4:3);
  }
  if(overArm || g.x>.050 || g.y>1.01)return false;
  if(f.ok && f.tz<z-.001)return false;
  // A fresh hand in ordinary play is never displaced. Reversing
  // priority on a climb requires a short age, coherent positions,
  // three agreeing neighbours and separation behind this sample.
  [branch] if(f.ok && f.fg) {
    if(f.tz<z+.01 || g.x>.044 || g.y>.34 || skin[2].w>36 ||
       length(W+bP.xyz+r3qrot(skin[9],D*z)-P)>.013)return false;
  }
  // The thin plate nearest the hilt can be exactly edge-on to A.
  // Prefer B only at this measured grazing angle, with a current
  // rigid pose and three agreeing depth neighbors below.
  // A surviving own-eye sample already provides its anti-aliased
  // edge. Only repair a missing ray or geometry behind the plate.
  bool reveal=f.ok ? f.tz>z+.013 : stale;
  // Farther along the same guard, A can see the plate edge-on
  // and return a distant world seed. Require a recent marked hit,
  // a resolved ray in each eye, and a face visible from this eye.
  bool plate=h.sz>=.17 && h.sz<.22 && z<.22 && stale && h.ok && f.ok && h.err<=.2 && f.tz>16 && f.tz<1e29 &&
    (which&6144u)==6144u && prm2.w>0 && R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5 &&
    skin[2].w<=36 && (asuint(d)&60u)==16u && abs(dot(axis,dP.xyz-P))>.03*length(axis);
  bool grazing=reveal && r3nativePose()==0 && g.x<=.048 && abs(g.y)<.018 && (z<.17 || plate || guardMiss) &&
    dot(axis,axis)>.09 && abs(dot(axis,aP.xyz-P))<.018*length(axis) &&
    length(W+bP.xyz+r3qrot(skin[9],D*z)-P)<.004;
  [branch] if(guardMiss && (!grazing || z<.17 || z>=.22 || abs(z-start)>.010 ||
      (asuint(d)&60u)!=16u || any(coord<3) || any(coord>=r3dsz(true)-3) ||
      (asuint(r3d(false,r3texel(false,f.su)))&60u)!=0u))return false;
  float2 uv;float za;
  if(!r3toA(P,uv,za))return false;
  [branch] if(all(uv>=0) && all(uv<1)) {
    float da=r3d(false,r3texel(false,uv));
    // Allow the plate thickness in A. A separate foreground
    // surface across the projected point invalidates this repair.
    if(guardMiss && ((asuint(da)&40u)!=0u || da*za>aP.w+da*.010))return false;
    if(!grazing && da*za<aP.w+da*.001 && (r3nativePose()!=1 || da*za<aP.w-da*.002 ||
       (asuint(da)&48u)!=16u || (prm2.w>0 && (asuint(da)&15u)>3u)))return false;
  }
  if(!grazing && ((asuint(r3d(true,r3texel(true,h.su)))&16u)==0u ||
    (skin[2].w>40 && (!reveal || abs(uv.x-.5)<.502 || length(W+bP.xyz+r3qrot(skin[9],D*z)-P)>.003))))return false;
  float4 ring=float4(r3d(true,coord-int2(1,0)),r3d(true,coord+int2(1,0)),
                     r3d(true,coord-int2(0,1)),r3d(true,coord+int2(0,1)));
  // At a missing seed, reject folds and mixed surfaces on both rings.
  [branch] if(guardMiss) {
    float4 rim=float4(r3d(true,coord-int2(3,0)),r3d(true,coord+int2(3,0)),
                      r3d(true,coord-int2(0,3)),r3d(true,coord+int2(0,3)));
    return all((asuint(ring)&60u)==16u) && all((asuint(rim)&60u)==16u) &&
      all(max(abs(ring-d),abs(rim-d))<.025*d);
  }
  return dot(float4((abs(ring-d)<.025*d)&&((asuint(ring)&32u)==0u)),1)>=3;
}
// A finger can lie outside A when a farther part of the same hand is visible.
// Permit only a short, verified pose interval and a fully clipped A ray.
bool r3finger(float2 target,C3 f,C3 h, out float2 uv,out float tz) {
  uv=0;tz=0;
  if(!r3enabled(16777216u) || R3_FRESH_MOTION<=.5 || R3_HELD_MOTION<=.5 ||
     r3gm()!=3u || (which&6144u)!=6144u || skin[2].w<=0 || skin[2].w>34 ||
     (prm2.w>0 && (asuint(r3d(false,r3texel(false,f.su)))&15u)!=0u))return false;
  float3 D=rotR(dR0,dR1,dR2,ray(dT,target));
  float3 farP=dP.xyz+f.tz*D;
  float l=length(farP-skin[1].xyz),r=length(farP-skin[4].xyz);
  bool left=l<r;
  int slot=left?0:3;
  if(skin[1].w*skin[4].w==0 || abs(l-r)<.04 || min(l,r)>.19)return false;
  float4 q=skin[slot];float3 cur=skin[slot+1].xyz,prev=skin[slot+2].xyz;
  if(dot(q.xyz,q.xyz)>.0004 || length(cur-prev)>.012)return false;
  uv=h.su;tz=h.tz;
  int2 coord=r3texel(true,uv);
  float d=r3d(true,coord);
  float3 held=bP.xyz+rotR(bR0,bR1,bR2,ray(bT,uv))*h.sz;
  if(tz<dP.w+.004 || tz>f.tz-.009 || length(held-prev)>.14)return false;
  float3 pf=dP.xyz+tz*D;
  float3 check=prev+r3qrot(q,pf-cur);
  if(length(check-held)>.001 || length(r3grip(held)-pf)>.001)return false;
  float2 clip;float za;
  if(!r3toA(pf,clip,za) || abs(clip.x-.5)<.5+1.5/r3dsz(false).x)return false;
  if(any(coord<1) || any(coord>=r3dsz(true)-1) ||
     (asuint(d)&(prm2.w>0?47u:32u))!=32u)return false;
  // Confirm the near sheet independently just inside A. A previous
  // object disappearing across the frustum must not leave a double edge.
  [branch] if(!(r3state()==-1 && (asuint(d)&16u)==0u && length(cur-prev)<.0002)) {
    float2 edge=float2(clip.x<0 ? 1.5/r3dsz(false).x : 1-1.5/r3dsz(false).x,clip.y);
    float fresh=r3d(false,r3texel(false,edge));
    if((asuint(fresh)&(prm2.w>0?47u:32u))!=32u ||
       abs(fresh*za-aP.w)>fresh*min(.015,(f.tz-tz)*.60))return false;
    float3 sampleP=aP.xyz+rotR(aR0,aR1,aR2,ray(aT,edge))*(aP.w/fresh);
    float3 oldP=prev+r3qrot(q,sampleP-cur);
    float3 v=rotT(bR0,bR1,bR2,oldP-bP.xyz);
    if(-v.z<bP.w)return false;
    int2 bh=r3texel(true,proj(bT,v));
    float other=r3d(true,bh);
    if(any(bh<1) || any(bh>=r3dsz(true)-1) ||
       (asuint(other)&(prm2.w>0?47u:32u))!=32u || abs(other*v.z+bP.w)>other*.002)return false;
  }
  float4 ring=float4(r3d(true,coord-int2(1,0)),r3d(true,coord+int2(1,0)),
                     r3d(true,coord-int2(0,1)),r3d(true,coord+int2(0,1)));
  if(!all((abs(ring-d)<.025*d)&&((asuint(ring)&32u)!=0u)))return false;
  {
    [unroll]for(int j=-2;j<=2;j+=2)[unroll]for(int i=-2;i<=2;i+=2){
      float neighbor=r3d(true,coord+int2(i,j));
      if((asuint(neighbor)&32u)==0u || abs(neighbor-d)*bP.w>neighbor*d*.008)return false;
    }
  }
  return true;
}
// A very near articulated elbow may be visible only in the older
// eye. Trace the current ray in that elbow's rigid frame. Never let
// this recovery replace a fresh candidate, a held hand or regular grip.
bool r3elbow(float2 t,C3 h,out float2 uv,out float z) {
  uv=0;z=0;
  float3 V=rotR(dR0,dR1,dR2,ray(dT,t));
  float3 P=dP.xyz+V*h.tz;
  float2 d=float2(length(P-skin[13].xyz),length(P-skin[16].xyz));
  if(min(d.x,d.y)>.18 || abs(d.x-d.y)<.045 || V.y>-.28)return false;
  int j=d.x<d.y?12:15;
  float4 q=skin[j];float3 E=skin[j+1].xyz,O=skin[j+2].xyz;
  if(skin[j+1].w==0 || dot(q.xyz,q.xyz)>.0004 || length(E-O)>.012)return false;
  float3 o=rotT(bR0,bR1,bR2,O-bP.xyz+r3qrot(q,dP.xyz-E));
  float3 r=rotT(bR0,bR1,bR2,r3qrot(q,V));
  if(r.z>-.1)return false;
  // Start from the old camera's measured Z. The inverse ray is
  // affine in reversed depth, including parallax from the elbow.
  float2 base=proj(bT,r);
  float2 step=(o.xy-r.xy*(o.z/r.z))/float2(bT.y-bT.x,bT.w-bT.z);
  uv=base+step/h.sz;
  [loop]for(int i=0;i<4;++i) {
    if(any(uv<=.001)||any(uv>=.999))return false;
    int2 p=r3texel(true,uv);
    float b=r3d(true,p);
    if((asuint(b)&63u)!=48u || b<bP.w/.25 || b>.99999)return false;
    z=(-bP.w/b-o.z)/r.z;
    if(abs(z-h.tz)>.028 || z<=dP.w)return false;
    uv=base+step*(b/bP.w);
    // Allow only one eighth of a texel past a cell boundary.
    // Sloping cloth close to the near plane can ping-pong by a
    // pixel at iteration four even with matching old depth.
    if(all(abs(r3gridUV(true,uv)-(float2(p)+.5))<=.625))return true;
  }
  return false;
}
// Marked wisps may carry the cliff's depth. Require an exact, still
// sample in the old eye at that actual depth, without applying any grip.
bool r3nativeFringe(float2 t,C3 f,out float2 uv,out float z,out bool fg){
  uv=0; z=0; fg=false;
  if(R3_LAYER || r3gm()!=0u || !r3enabled(16777216u) || R3_DOWN_42<.42 ||
     (which&6144u)!=6144u || R3_FRESH_MOTION<=.5 || R3_HELD_MOTION<=.5 || (f.ok && f.tz<=.8) ||
     skin[7].w==0 || !(skin[2].w>0 && skin[2].w<=34) ||
     dot(bP.xyz-dP.xyz,bP.xyz-dP.xyz)>.004*.004)return false;
  float3 D=rotR(dR0,dR1,dR2,ray(dT,t));
  if(D.y>-.28)return false;
  R3Ray r=r3ray(true,t);
  float d0=r3d(true,r3texel(true,r.inf));
  float2 probe=r.inf+r.scale*(d0/bP.w);
  int2 p=r3texel(true,probe);
  float d=r3d(true,p);
  if(r.dir.z>=-1e-5 || !(d>1e-7))return false;
  uv=r.inf+r.scale*(d/bP.w);
  z=(-bP.w/d-r.o.z)/r.dir.z;
  if(z<=.8 || any(r.inf<=0) || any(r.inf>=1) || any(uv<=0) || any(uv>=1) ||
     any(r3texel(true,uv)!=p) || (f.ok && !f.fg && f.tz*1.05+.01<z))return false;
  uint held=asuint(d),fresh=f.have?asuint(r3d(false,r3texel(false,f.su))):0u;
  fg=(held&32u)!=0u;
  if((!fg && !(f.ok && f.fg)) || ((held|fresh)&(prm2.w>0?31u:16u))!=0u)return false;
  float3 P=dP.xyz+D*.22;
  if(length(P-skin[7].xyz)>.41)return false;
  float2 l=r3link(P,skin[1].xyz,skin[13].xyz);
  float2 a=r3link(P,skin[4].xyz,skin[16].xyz);
  if(min(l.x,a.x)<.17 || skin[1].w*skin[4].w*skin[13].w*skin[16].w==0)return false;
  if(r3bladeMark()!=0 && r3link(P,skin[10].xyz,skin[18].xyz).x<.08)return false;

  return true;
}
// A drawn weapon can expose another unmarked surface in front
// of the garment. Keep both the active blade and its guard out of
// this decision. Check one common 2x2 block for color and the
// whole 3x3 footprint for depth. At a fold require a neighboring
// hit, no closer fresh surface, and keep the current depth.
uint r3torsoCover(C3 f,C3 h,float2 t) {
  if(!(r3state()==-1 && (r3owners()&8u)!=0u && (which&16u)!=0u &&
       r3enabled(33554432u) && prm2.w>0 && prm4.w>.5 &&
       f.ok && f.fg && h.ok && !h.fg && h.err<=.2 && h.tz>.38 && h.tz<.60 &&
       f.tz>1.03*h.tz+.01 && f.tz<.85 && skin[18].w==1 && skin[2].w>0 &&
       skin[2].w<=24 && r3nativePose()==0 && skin[7].w>0))return 0;
  float3 hit=bP.xyz+rotR(bR0,bR1,bR2,ray(bT,h.su))*h.sz;
  float3 local=hit-skin[7].xyz,shift=skin[8].xyz-skin[7].xyz;
  float3 residual=r3qrot(float4(-skin[6].xyz,skin[6].w),local-shift)-local;
  float3 grip=hit-skin[10].xyz;
  float2 delta=(h.su-t)*sz.xy;
  if(!(dot(local,local)<.40*.40 && dot(grip,grip)>.20*.20 && r3link(hit,skin[10].xyz,skin[18].xyz).x>.08 &&
       dot(shift,shift)<.001*.001 && dot(skin[6].xyz,skin[6].xyz)<.000001 &&
       dot(residual,residual)<1.e-6*h.tz*h.tz && dot(delta,delta)<4. &&
       dot(bP.xyz-dP.xyz,bP.xyz-dP.xyz)<.001*.001))return 0;
  float2 uv;float z;
  if(!r3toA(hit+residual,uv,z))return 0;
  int2 p=r3texel(false,uv),q=r3texel(true,h.su);
  if(any(p<1)||any(q<1)||any(p>=r3dsz(false)-1)||any(q>=r3dsz(true)-1))return 0;
  float a=r3d(false,p),b=r3d(true,q);
  float error=a*z-aP.w;
  bool direct=abs(error)<.005*a;
  if(((asuint(a)|asuint(b))&62u)!=0u || (asuint(r3d(false,r3texel(false,f.su)))&62u)!=32u ||
     !(error<.005*a && error>-.03*aP.w && abs(b*h.sz-bP.w)<.003*b))return 0;
  float2 invA=r3inverseExtent(false),invB=r3inverseExtent(true);
  uint agree=0u;
  float limit=direct?.020:.035;
  [loop]for(int i=0;i<4;++i) {
    int2 step=int2(i&1,i>>1);
    float4 m=r3depthGather(false,p+step,invA),n=r3depthGather(true,q+step,invB);
    if(all(((asuint(m)|asuint(n))&62u)==0u && abs(m-a)<limit*a && abs(n-b)<limit*b) &&
       (direct || any(abs(m*z-aP.w)<.005*m)))++agree;
  }
  return direct && agree==4u?2u:(agree!=0u?1u:0u);
}

// A foreground hand seed does not prove visibility. An unmarked
// moving surface can be closer, with a disparity large enough to skip
// the region covered by that seed. Require at least 4 cm separation
// to exclude close folds on the same hand. Use held depth to propose
// the position but never copy its stale color. The
// fresh eye must independently draw the same surface at that depth.
bool r3nearCover(float2 t,float current,out float2 uv,out float z) {
  uv=0;z=0;
  R3Ray r=r3ray(true,t);
  if(r.dir.z>=-1.e-5)return false;
  float h=-r.o.z-r.dir.z*current;
  if(h<.025)return false;
  float2 u=r.inf+r.scale*(1.0/h);
  // A still unmarked foreground can hide the hand just as completely.
  // Only accept a still patch on a stationary camera and require exactly
  // the same class and depth support in both sources.
  bool stable=r3state()==-1 && dot(bP.xyz-dP.xyz,bP.xyz-dP.xyz)<.001*.001;
  uint flags=16u;
  [unroll] for(int j=0;j<2;++j) {
    if(any(u<0)||any(u>=1))return false;
    float d=r3d(true,r3texel(true,u));
    if(j==0 && stable && (asuint(d)&48u)==0u)flags=0u;
    if((asuint(d)&48u)!=flags || d<=bP.w/.28 || (prm2.w>0 && (asuint(d)&15u)>6u))return false;
    h=bP.w/d;
    z=(-h-r.o.z)/r.dir.z;
    if(z<.045 || z+.04>=current)return false;
    u=r.inf+r.scale*(d/bP.w);
  }
  float3 P=dP.xyz+rotR(dR0,dR1,dR2,ray(dT,t))*z;
  float a;
  if(!r3toA(P,uv,a)||any(uv<0)||any(uv>=1))return false;
  float d=r3d(false,r3texel(false,uv));
  return (asuint(d)&48u)==flags && (prm2.w<=0 || (asuint(d)&15u)<=6u) &&
         abs(a*d-aP.w)<=d*(a*.01+.002);
}
// Match the old center to the fallback background. Each source also
// needs a marked, moving edge at the independently projected depth.
bool r3cuffEdge(bool held,float2 uv,float z,float farZ) {
  int2 m=r3texel(held,uv);
  if(any(m<1) || any(m>=r3dsz(held)-1))return false;
  float nearM=held?bP.w:aP.w,d=r3d(held,m);
  uint flags=asuint(d)&62u;
  bool back=flags==0u && d>1.e-7 && d<nearM;
  if(held && !(back && abs(d*farZ-nearM)<.15*nearM))return false;
  float4 v=float4(r3d(held,m-int2(1,0)),r3d(held,m+int2(1,0)),
                  r3d(held,m-int2(0,1)),r3d(held,m+int2(0,1)));
  uint4 bits=asuint(v)&62u;
  bool rim=flags==48u && abs(d*z-nearM)<.05*nearM;
  return (back || any(bits==0u && v>1.e-7 && v<nearM)) &&
         (rim || any(bits==48u && abs(v*z-nearM)<.05*nearM));
}
float3 r3movingCuff(C3 f,C3 h,float2 t,float farZ,float3 c) {
  if(!(f.have && h.have && !f.ok && !h.ok && farZ>1. && farZ<80. && r3down()<.42 &&
       skin[2].w>0 && skin[2].w<=24. && skin[18].w==1 && r3nativePose()==0 &&
       r3bladeMark()==0 && R3_HILT_MARK==1))return c;
  bool nearF=f.fg && f.tz>.30 && f.tz<.48;
  if(!nearF && !(h.fg && h.tz>.30 && h.tz<.48))return c;
  float2 u=nearF?f.su:h.su;
  [branch] if((asuint(r3d(!nearF,r3texel(!nearF,u)))&62u)!=48u)return c;
  float z=nearF?f.tz:h.tz;
  float3 p=dP.xyz+rotR(dR0,dR1,dR2,ray(dT,t))*z;
  float3 left=p-skin[1].xyz,right=p-skin[4].xyz;
  float l=dot(left,left),r=dot(right,right);
  int w=l<r?0:3;
  if(!(min(l,r)<.0225 && max(l,r)>.04 && skin[w+1].w && skin[w+13].w))return c;
  float3 shift=skin[w+1].xyz-skin[w+2].xyz,arm=skin[w+13].xyz-skin[w+14].xyz;
  float motion=dot(shift,shift);
  if(!(motion>6.25e-8 && motion<8.1e-5 && dot(shift-arm,shift-arm)<2.25e-6 &&
       dot(skin[w].xyz,skin[w].xyz)<4.e-6 && dot(skin[w+12].xyz,skin[w+12].xyz)<6.4e-5))return c;
  float3 old=skin[w+2].xyz+r3qrot(skin[w],p-skin[w+1].xyz);
  float3 view=rotT(bR0,bR1,bR2,old-bP.xyz);
  float za;float2 now;
  if(!(-view.z>1.e-5) || !r3toA(p,now,za))return c;
  float2 uv=proj(bT,view);
  [branch] if(!r3cuffEdge(true,uv,-view.z,farZ))return c;
  [branch] if(!r3cuffEdge(false,now,za,farZ))return c;
  float3 prior=r3plain(true,uv),a=afwDecision(c),b=afwDecision(prior);
  float3 diff=abs(b-a);
  // Keep both PQ endpoints in their native gamut. Fade unrelated hues
  // and recheck display and raw values after limiting the blend.
  [branch] if(afwPQ())diff=max(diff,abs(prior-c));
  float gap=max(max(diff.x,diff.y),diff.z);
  float cap=(afwPQ()?8.:4.)/255.;
  float amount=min(.55,cap/max(gap,cap));
  float3 tone=prior-c;
  float spread=max(tone.x,max(tone.y,tone.z))-min(tone.x,min(tone.y,tone.z));
  float3 mixed=lerp(c,prior,afwPQ()?amount*saturate((.16-spread)*10.):amount);
  [branch] if(afwPQ()) {
    float3 delta=max(abs(mixed-c),abs(afwDecision(mixed)-a));
    float peak=255.*max(delta.x,max(delta.y,delta.z));
    [branch] if(peak>6.) {
      mixed=lerp(c,mixed,saturate((12.-peak)/6.));
      float3 check=max(abs(mixed-c),abs(afwDecision(mixed)-a));
      if(!all(check<=8.25/255.))return c;
    }
  }
  return mixed;
}

// When neither source can project a near-clipped foreground patch,
// keep the same eye's angle only over a short, stable interval. Both
// inputs must independently mark this direction as near character.
bool r3nearGap(float2 t,out float2 uv,out float z) {
  uv=0;z=0;
  float3 dp=dP.xyz-bP.xyz;
  float3 r0=dR0.xyz-bR0.xyz,r1=dR1.xyz-bR1.xyz,r2=dR2.xyz-bR2.xyz;
  // Sum of squared row deltas = 8 sin^2(theta/2). Limit to one degree.
  if(!(skin[2].w>0 && skin[2].w<=50 && dot(dp,dp)<=.004*.004 &&
       dot(r0,r0)+dot(r1,r1)+dot(r2,r2)<.00060922))return false;
  R3Ray a=r3ray(false,t),b=r3ray(true,t);
  if(!(a.dir.z<-.00001 && b.dir.z<-.00001 && all(a.inf>=0) && all(a.inf<1) &&
       all(b.inf>=0) && all(b.inf<1)))return false;
  int2 ap=r3texel(false,a.inf),bp=r3texel(true,b.inf);
  if(any(ap<0)||any(ap>=r3dsz(false))||any(bp<1)||any(bp>=r3dsz(true)-1))return false;
  uint m=prm2.w>0?47u:32u;
  float da=r3d(false,ap),db=r3d(true,bp);
  float za=aP.w/da,zb=bP.w/db;
  // Avoid bringing back a vanished near sheet over farther clothing.
  if((asuint(da)&m)!=32u || (asuint(db)&m)!=32u ||
     !(za>=.09999 && za<.18 && zb>=.09999 && zb<.18 && za<1.4*zb))return false;
  int2 side[4]={int2(1,0),int2(-1,0),int2(0,1),int2(0,-1)};
  int count=0;
  [unroll]for(int i=0;i<4;i++){
    float d=r3d(true,bp+side[i]);
    if((asuint(d)&m)==32u && abs(zb*d-bP.w)<.005*d)++count;
  }
  z=(-zb-b.o.z)/b.dir.z;
  uv=b.inf;
  return count>=3 && z>=max(.09999,dP.w) && z<.18;
}
// At the near clip plane the last visible sheet can hide every seed
// in both images. Only consider an empty pixel or a distant row
// donor behind two failed, near, drawn foreground rays.
bool r3clippedSheet(float2 t,bool rejectedOnly,bool remote,out float3 rgb,out float z) {
  rgb=0;z=0;
  float3 dp=dP.xyz-bP.xyz;
  float3 r0=dR0.xyz-bR0.xyz,r1=dR1.xyz-bR1.xyz,r2=dR2.xyz-bR2.xyz;
  float rot=dot(r0,r0)+dot(r1,r1)+dot(r2,r2),move=length(dp);
  if(!(skin[2].w>0 && skin[2].w<=50 && rot<.015 && move<.065 &&
       prm2.w>0 && R3_HELD_MOTION>.5 && R3_FRESH_MOTION>.5 && dP.w>0))return false;
  R3Ray a=r3ray(false,t), b=r3ray(true,t);
  if(!(a.dir.z<-.00001 && b.dir.z<-.00001 && a.inf.y>=0 && a.inf.y<1 &&
       abs(a.inf.x-.5)<.565 && all(b.inf>=0) && all(b.inf<1)))return false;
  int2 pa=r3texel(false,a.inf),pb=r3texel(true,b.inf);
  if(pa.y<0 || pa.y>=r3dsz(false).y || any(pb<1) || any(pb>=r3dsz(true)-1))return false;
  bool outside=a.inf.x<0 || a.inf.x>=1 || pa.x<0 || pa.x>=r3dsz(false).x;
  float da=r3d(false,pa),db=r3d(true,pb);
  // Confirm a coherent, near-clipped surface in the destination eye.
  // Exclude strong post effects. A tiny coverage mark is common on fur.
  if(!(da>0 && db>0))return false;
  float za=aP.w/da,zb=bP.w/db;
  if(!(zb>=bP.w*.9999 && za>=aP.w*.9999))return false;
  uint tags=asuint(db)|asuint(da);
  // At the far horizontal cut the current frustum can be outside
  // even at infinity. The same-eye angular sample may lie almost on
  // the clip plane while a second fold remains measurable behind it.
  [branch] if(abs(a.inf.x-.5)>=.51) {
#if !defined(AFW_R3_UPRIGHT)
    // On a near-clipped garment an isolated moving texel can miss
    // its actor bit. Track only a genuinely empty ray. The near plane
    // and the corrected depth must identify the same marked cell.
    [branch] if((asuint(db)&63u)==16u && (asuint(da)&63u)==48u &&
       r3bladeMark()==0 && r3down()>.70 && r3owners()==12u && r3gm()==3u &&
       outside && !remote && !rejectedOnly && skin[2].w<=17 &&
       rot<.00060922 && move<.002 && abs(ray(dT,t).x)>1. &&
       za>.11 && za<.18 && zb>.11 && zb<.14 && r3enabled(33554432u) &&
       R3_HILT_MARK==1 && skin[18].w==1 && skin[7].w>0) {
      float3 dir=rotR(dR0,dR1,dR2,ray(dT,t));
      float3 nearPt=dP.xyz+dir*dP.w,rel=nearPt-skin[7].xyz;
      float3 moved=skin[8].xyz+r3qrot(skin[6],rel);
      if(!(dir.y<-.28 && dot(rel,rel)<.45*.45 &&
           dot(skin[6].xyz,skin[6].xyz)<.00018*.00018 && dot(moved-nearPt,moved-nearPt)<.002*.002))return false;
      float3 v=rotT(bR0,bR1,bR2,r3qrot(skin[6],dir));
      float3 probe=rotT(bR0,bR1,bR2,moved-bP.xyz);
      if(!(v.z<-.5 && probe.z<-.05))return false;
      float2 aim=proj(bT,probe);
      int2 cell=r3texel(true,aim),step2=cell-pb;
      if(any(aim<0) || any(aim>=1) || abs(step2.x)!=1 || abs(step2.y)>1 ||
         any(cell<1) || any(cell>=r3dsz(true)-1))return false;
      float m=r3d(true,cell);
      if((asuint(m)&63u)!=48u || !(m>0))return false;
      float hz=bP.w/m,adjust=(-hz-probe.z)/v.z;
      float2 hit=proj(bT,probe+v*adjust);
      if(!(hz>bP.w+.0002 && hz<bP.w+.005 && adjust>.0002 && adjust<.005 &&
           all(hit>=0) && all(hit<1) && all(r3texel(true,hit)==cell)))return false;
      float2 inv=r3inverseExtent(true);
      [loop]for(int row=0;row<=1;++row) {
        float4 d=r3depthGather(true,cell+int2(max(step2.x,0),row),inv);
        if(!all((asuint(d)&63u)==48u && abs(d*hz-bP.w)<.00065*d))return false;
      }
      z=dP.w+adjust;rgb=r3plain(true,hit);return true;
    }
#endif
    if(remote || rejectedOnly || rot>=.0014 || move>.008 ||
       abs(ray(dT,t).x)<1. || za>=.20 || zb>=bP.w*1.03 ||
       (asuint(da)&62u)!=48u || (asuint(db)&62u)!=48u)return false;
    float2 mid=b.inf+b.scale*(.5/zb);
    if(any(mid<0) || any(mid>=1))return false;
    float m=r3d(true,r3texel(true,mid));
    if((asuint(m)&62u)!=48u || !(m>bP.w/.22 && m<bP.w/.125))return false;
    float2 tap=b.inf+b.scale*(m/bP.w);
    if(any(tap<0) || any(tap>=1))return false;
    float d=r3d(true,r3texel(true,tap));
    if((asuint(d)&62u)!=48u || abs(d-m)>.03*m)return false;
    float2 hit=b.inf+b.scale*(d/bP.w);
    if(any(hit<0) || any(hit>=1))return false;
    float e=r3d(true,r3texel(true,hit));
    if((asuint(e)&62u)!=48u)return false;
    [branch] if(abs(e-d)>.004*d) {
      // The projection can alternate across one texel boundary.
      // Only accept a reciprocal pair on the same marked fold.
      if(abs(e-d)>.0125*min(e,d) || ((asuint(e)^asuint(d))&63u)!=0u)return false;
      float2 back=b.inf+b.scale*(e/bP.w);
      int2 p=r3texel(true,tap),q=r3texel(true,hit);
      if(any(abs(p-q)>1) || any(r3texel(true,back)!=p))return false;
      hit=(hit+back)*.5;
      int2 r=r3texel(true,hit);
      if(all(r==p))e=d;
      else if(any(r!=q))return false;
    }
    z=(-bP.w/e-b.o.z)/b.dir.z;
    if(!(z>.12 && z<.23))return false;
    rgb=r3plain(true,hit);
    return true;
  }
  // The far side of the lens can lose the other eye entirely at
  // near depth. Keep the held angle only for a true hole, and only
  // if both eyes still see the near sheet at the horizontal cut.
  [branch] if(outside || ((asuint(db)&32u)==0u && zb>=R3_BAND)) {
    bool shortTurn=rot<.00060922;
    bool crossed=!outside && move<=.002 && rot<.0024367;
    if(remote || rejectedOnly || (!shortTurn && !crossed) || move>.008 ||
       (tags&14u)!=0u || (asuint(da)&32u)==0u || za>=.22 || abs(ray(dT,t).x)<1.)return false;
    float2 cut=a.inf+a.scale/za;
    float2 nearB=b.inf+b.scale*(.5/bP.w);
    if((cut.x>=0 && cut.x<1) || cut.y<0 || cut.y>=1 || !all(nearB>=0 && nearB<1))return false;
    float fa=r3d(false,r3texel(false,cut)),hb=r3d(true,r3texel(true,nearB));
    if((asuint(fa)&46u)!=32u || !(fa>aP.w/.22 && fa<=1.0001))return false;
    if(outside ? ((asuint(db)&32u)==0u || zb>=.13) : ((asuint(db)&16u)!=0u || zb>=3.))return false;
    bool halfHit=(asuint(hb)&46u)==32u && hb>bP.w/.13 && hb<=1.0001;
    bool paired=shortTurn && halfHit;
    [branch] if(!paired) {
      // A small translation can carry a wall ray across the very last
      // texel of the sleeve. Keep the angular wall only when the actual
      // blocker is already behind the destination near plane and an
      // independent world texel agrees on the other side of the wall.
      if(!crossed)return false;
      float2 hit=b.inf+b.scale/zb,travel=(hit-b.inf)*sz.xy;
      int2 cell=r3texel(true,hit);
      if(dot(travel,travel)>1. || any(abs(cell-pb)>1))return false;
      // pb has a full one-texel border. Both coordinates are in range.
      float last=DS.Load(int3(cell,0)),other=DS.Load(int3(2*pb-cell,0));
      if((asuint(last)&62u)!=48u || (asuint(other)&62u)!=0u ||
         !(last>bP.w/.13 && last<=1.0001 && abs(other-db)<.01*db &&
           (-bP.w/last-b.o.z)/b.dir.z<dP.w-.0001))return false;
    }
    // If the same moving fringe crosses both cuts, use its measured
    // color and depth together, provided it survives the near plane.
    float edgeZ=(-bP.w/(paired?hb:db)-b.o.z)/b.dir.z;
    bool fringe=paired && !outside && (asuint(fa)&asuint(hb)&17u)==17u && edgeZ>=dP.w;
    z=fringe?edgeZ:max(dP.w,(-zb-b.o.z)/b.dir.z);
    rgb=r3plain(true,fringe?nearB:b.inf);
    return true;
  }
  // A remote row can show scenery through a fold. Require a near
  // drawn sample in each direction, both at infinity and at measured Z.
  [branch] if(remote) {
    if(rejectedOnly || za>=.30 || zb>=.30 || (tags&14u)!=0u ||
       (asuint(da)&asuint(db)&32u)==0u)return false;
    float2 ua=a.inf+a.scale/za,ub=b.inf+b.scale/zb;
    if(!all(ua>=0 && ua<1 && ub>=0 && ub<1))return false;
    float d0=r3d(false,r3texel(false,ua)),d1=r3d(true,r3texel(true,ub));
    if((asuint(d0)&46u)!=32u || (asuint(d1)&46u)!=32u ||
       !(d0>aP.w/.30 && d1>bP.w/.30 && max(d0,d1)<=1.0001))return false;
    // When a layer exits the near plane the angular and projected
    // samples may straddle two folds. Do not reinstate the clipped one.
    if(zb<1.03*bP.w && bP.w>1.5*zb*d1)return false;
    z=max(dP.w,(-zb-b.o.z)/b.dir.z);
    if(!(z<.35))return false;
    float3 own=r3plain(true,b.inf);
    [branch] if(move<.001 && (asuint(db)&16u)!=0u) {
      // A stationary camera can still see a fast moving occluder.
      // Require the fresh angular sample to support the old color.
      if(any(abs(afwDecision(own)-afwDecision(r3plain(false,a.inf)))>.09))return false;
    }
    rgb=own;
    [branch] if(move<.012 && abs(zb*d1-bP.w)<.045*d1) {
      float3 back=r3plain(true,ub),live=r3plain(false,ua);
      rgb=clamp(live,min(own,back),max(own,back));
    }
    return true;
  }
  bool edgeOnly=rejectedOnly || (asuint(db)&46u)!=32u || zb>=.32;
  // During a small step a single texel straddling a silhouette need not
  // have three agreeing neighbors. Keep the color from this eye only.
  bool small=move<=.004 && rot<.003 && zb<R3_BAND && (tags&14u)==0u &&
             (((asuint(db)&32u)!=0u) || ((asuint(da)&32u)!=0u && za<.42));
  // The stale test can reject an otherwise converged tap. A sample
  // behind BOTH clip-plane cutouts then has no visible row donor at all.
  // Never restore that tap. Bracket the new edge in inverse depth in
  // this eye, and bound the brightness with an independent fresh ray.
  [branch]if(rejectedOnly && !small && move<=.020 && rot<.003 &&
       zb<.125 && za<.13 && (tags&14u)==0u && (asuint(db)&asuint(da)&32u)!=0u) {
    float2 aEdge=a.inf+a.scale/za;
    float2 mid=b.inf+b.scale*(.5/zb),nearer=b.inf+b.scale*((2./3.)/zb);
    if(!all(aEdge>=0 && aEdge<1 && mid>=0 && mid<1 && nearer>=0 && nearer<1))return false;
    float fillA=r3d(false,r3texel(false,aEdge));
    float d0=r3d(true,r3texel(true,mid)),d1=r3d(true,r3texel(true,nearer));
    if(!((asuint(fillA)|asuint(d0)|asuint(d1))&14u) &&
       fillA>0 && min(d0,d1)>0 && max(d0,d1)<1.0001) {
      float behind=bP.w/min(d0,d1);
      z=max(dP.w,(-behind-b.o.z)/b.dir.z);
      if(!(z<1.5))return false;
      float3 x=r3plain(true,mid),y=r3plain(true,nearer),live=r3plain(false,aEdge);
      float3 weights=float3(54,183,19);
      float3 local=dot(x-y,weights)<=0?x:y;
      rgb=dot(local-live,weights)<=0?local:live;
      return true;
    }
    return false;
  }
  if(rejectedOnly && !small)return false;
  int2 edges[4]={int2(-1,0),int2(1,0),int2(0,-1),int2(0,1)};
  int count=0;
  [unroll]for(int j=0;j<4;j++){
    float d=r3d(true,pb+edges[j]);
    if((asuint(d)&46u)==32u && abs(zb*d-bP.w)<.008*d)++count;
  }
  edgeOnly=edgeOnly || count<3;
  float2 ua=a.inf+a.scale/za,ub=b.inf+b.scale/zb;
  bool inA=all(ua>=0)&&all(ua<1);
  bool inB=all(ub>=0)&&all(ub<1);
  // At the outer edge a full IPD shift may take A to the world.
  // Verify the projected texel as well before admitting those rays.
  [branch]if(!edgeOnly && ((asuint(da)&46u)!=32u || za>=.45)) {
    float dd=inA?r3d(false,r3texel(false,ua)):0;
    edgeOnly=!((asuint(dd)&46u)==32u && dd>0 && abs(aP.w-zb*dd)<.09*dd && aP.w<.28*dd);
  }
  [branch] if(edgeOnly && !small) {
    // No available row, world ray or converged hit. A clipped fold
    // can put a valid point to either side of an inverse-depth step.
    // Verify drawn clothing in both views, with no strong effect.
    if(rot>=.007 || (tags&14u)!=0u || (asuint(db)&32u)==0u)return false;
    float2 at=b.inf;
    [branch] if(move<=.012) {
      if(za>=R3_BAND || zb>=2. || (asuint(da)&32u)==0u)return false;
      at+=b.scale*(.5/zb);
      if(!all(at>=0 && at<1))return false;
      float d=r3d(true,r3texel(true,at));
      if((asuint(d)&46u)!=32u || !(d>bP.w*.5 && d<=1.0001))return false;
      zb=bP.w/d;
    } else {
      // The near plane can leave A completely outside the frame.
      // Verify the clipped foreground at A's horizontal border.
      if(skin[2].w>25 || zb>=.15)return false;
      float2 edge=a.inf+a.scale/zb;
      if((edge.x>=0 && edge.x<1) || edge.y<=0 || edge.y>=1)return false;
      float d=r3d(false,r3texel(false,saturate(edge)));
      if((asuint(d)&46u)!=32u || !(d>aP.w/.18 && d<=1.0001))return false;
    }
    z=max(dP.w,(-zb-b.o.z)/b.dir.z);
    if(!(z<2.))return false;
    rgb=r3plain(true,at);
    return true;
  }
  z=max(dP.w,(-zb-b.o.z)/b.dir.z);
  [branch]if(edgeOnly) {
    if(!small || !(z<R3_BAND))return false;
    rgb=r3plain(true,b.inf);
    return true;
  }
  if(!(z<.35))return false;
  // A modest turn preserves the same eye's local texture. For a
  // translated head follow the angle of the old ray instead.
  float stay=smoothstep(.0005,.003,move)*(1.-smoothstep(.010,.035,move));
  float3 axial=r3plain(true,b.inf);
  rgb=lerp(axial,r3plain(true,t),stay);
  // At near-plane cutouts the two projected colors can straddle
  // unrelated material. Limit the angular color to their local range.
  float span=smoothstep(.0025,.005,move)*(1.-smoothstep(.011,.020,move))*
             (1.-smoothstep(.0008,.0038,rot))*(1.-smoothstep(.111,.138,zb));
  [branch]if(inA && inB && span>0) {
    float3 other=r3plain(false,ua),back=r3plain(true,ub);
    rgb=lerp(rgb,clamp(other,min(axial,back),max(axial,back)),span);
  }
  return true;
}
// The linear sample at a fractional phase t loses more contrast near
// half-texel positions. Recover the 1D cubic term separately on each
// axis, using the same eye and phase as the resolved surface. Bound it
// to local extrema and suppress isolated hot pixels and dark overshoot.
float3 r3surfaceDetail(float2 uv, float2 dim, float3 core, float2 target, bool clear, float2 checkUV, float2 voteUV, bool moderate, float rangeM) {
  // Outside about 40 degrees, adding high frequencies can amplify
  // peripheral noise. Fade the correction to zero at 45 degrees.
  float2 p=ray(dT,target).xy;
  float r2=dot(p,p);
  [branch] if(r2>=(moderate ? .25 : 1.))return core;
  float a=saturate((1.-r2)*(1./.30));
  float weight=moderate ? saturate((.25-r2)*8.) : a*a*(3.-2.*a);
  float2 t = frac(uv*dim-.5);
  float2 w = .5*t*(1.0-t);
  float3 l=CB.SampleLevel(S0,uv,0,int2(-1,0)).rgb;
  float3 r=CB.SampleLevel(S0,uv,0,int2(1,0)).rgb;
  float3 u=CB.SampleLevel(S0,uv,0,int2(0,-1)).rgb;
  float3 d=CB.SampleLevel(S0,uv,0,int2(0,1)).rgb;
  // Never invent a local extremum in any channel. The four
  // bilinear contributors are the complete allowable range.
  float4 cr=CB.GatherRed(S0,uv), cg=CB.GatherGreen(S0,uv), cb=CB.GatherBlue(S0,uv);
  float3 lo=float3(r3min4(cr),r3min4(cg),r3min4(cb));
  float3 hi=float3(r3max4(cr),r3max4(cg),r3max4(cb));
  float3 dx=core*2.-l-r, dy=core*2.-u-d;
  float3 delta=dx*w.x+dy*w.y;
  // Clear tiles already received a bounded cubic correction. Retain it
  // when limiting the extra response, even at a genuine isolated peak.
  float3 prior=clear?core+delta:core;
  // Share the luma correction across channels on nearly flat surfaces.
  // At a half-texel phase, strong texture loses contrast mainly along
  // the interpolated axis. Recover a bounded fraction on each axis.
  float3 range=hi-lo;
  // PQ is already perceptual but not in the same units as sRGB.
  // Estimate the local display slope only for the high-coverage
  // world filter. Taper at roll-off and extreme channel separation.
  float scale=1.;
  [branch] if(afwPQ()) {
    float peak=max(max(core.r,core.g),core.b);
    float width=peak-min(min(core.r,core.g),core.b);
    float pw=log2(abs(aR0.w)*(1./200.));
    scale=clamp(exp2(5.*peak-(.41666667*pw+.8254)),1.,4.5);
    weight*=saturate(min((.585+.07*pw-peak)*20.,(.26-width)*12.5));
  }
  float span=max(range.x,max(range.y,range.z))*(255.*scale);
  float quiet=saturate((5.-span)*.25),strong=saturate((span-4.)*.125);
  float yDelta=dot(delta,float3(54,183,19)/256.);
  delta+=(4.0*strong)*(dx*w.x*w.x+dy*w.y*w.y)+(yDelta-delta)*quiet;
  // The two unfiltered slopes remove a phase error that curvature
  // alone leaves on a quarter-pixel shift. Gather order is BL BR TR TL.
  float3 tl=float3(cr.w,cg.w,cb.w),tr=float3(cr.z,cg.z,cb.z);
  float3 bl=float3(cr.x,cg.x,cb.x),br=float3(cr.y,cg.y,cb.y);
  float3 twist=tl-tr-bl+br;
  float2 offset=1.-2.*t;
  float2 tilt=.5*offset*(1.+12.*w);
  float3 gx=tr-tl+t.y*twist-.5*(r-l)+tilt.x*dx;
  float3 gy=bl-tl+t.x*twist-.5*(d-u)+tilt.y*dy;
  float2 align=offset*w;
  float3 phase=2.*(align.x*gx+align.y*gy);
  float2 travel=(uv-target)*dim;
  float witness=0.,delayed=0.,supportF=0.;
  float confidence=0.;
  float trust=saturate((dot(travel,travel)-.015625)*(64./3.));
  // A six-sample reconstruction on the same ray. The outer pair supplies
  // the fourth difference and the odd part of the fifth difference. Keep
  // this confined to motion and textured footprints away from hard edges.
  [branch] if(trust>0. && span>1. && span<32.) {
    float3 left2=CB.SampleLevel(S0,uv,0,int2(-2,0)).rgb;
    float3 right2=CB.SampleLevel(S0,uv,0,int2(2,0)).rgb;
    float3 up2=CB.SampleLevel(S0,uv,0,int2(0,-2)).rgb;
    float3 down2=CB.SampleLevel(S0,uv,0,int2(0,2)).rgb;
    // Reject a faint patch next to a stronger transition in the outer taps.
    float beyond=max(abs(left2.g-right2.g),abs(up2.g-down2.g))*(255.*scale);
    float support=max(strong,saturate((2.*span-beyond)*.25));
    float amount=(1.-quiet)*support*saturate((32.-span)*(1./16.));
    float2 k=w,o=offset;
    float2 odd=o*(.625*saturate(32.*k)-2.*k);
    float2 dif=.875*o*k;
    float2 fourth=k*(.4375+2.*k);
    float2 second=k*(k*(32.*k-7.5-4.*strong)-6.*o*odd);
    // The green channel tracks the local luma slope at lower ALU cost.
    float2 d2=float2(dx.g,dy.g);
    float2 d4=4.*d2-2.*core.g+float2(left2.g+right2.g,up2.g+down2.g);
    float2 gap=.5*float2(right2.g-left2.g,down2.g-up2.g)-float2(r.g-l.g,d.g-u.g);
    float shiftY=dot(odd,float2(gx.g,gy.g))+dot(dif,gap)+dot(fourth,d4)+dot(second,d2);
    // The subsequent luma mix, interval clamps and tapers cannot amplify
    // this one-code bound relative to the existing four-sample answer.
    float stepCode=(.96875/255.)/scale;
    float shift=clamp(shiftY,-stepCode,stepCode);
    // Compare the held interpolation with the opposite eye on the
    // same surface. Remove the opposite bilinear footprint first.
    // Its color controls the taper only. No fresh color is transferred.
    [branch] if(voteUV.x>=0.) {
      float2 tF=frac(voteUV*dim-.5);
      float2 wF=.5*tF*(1.-tF);
      float toCode=255.*scale;
      float check=CA.SampleLevel(S0,voteUV,0).g-core.g;
      // Moderate coverage needs cross-eye agreement and a textured,
      // low-contrast footprint. Reuse this vote without copying color.
      confidence=saturate((8.-abs(check*toCode))*.25)*saturate(span-1.)*saturate((32.-span)*.125);
      float offsetF=check+dot(wF,d2)-delta.g;
      float gapF=offsetF*toCode-clamp(phase.g*toCode,-.75,.75);
      float direction=6.*(shiftY*toCode)*gapF;
      // Fade on a mismatched signal, a flat patch or a steep flank.
      // Keep the one-code bound and all directional and travel limits.
      float nearF=saturate((4.-abs(gapF))*.5);
      float offF=saturate((3.-abs(gapF))*.5);
      float wide=saturate((4.*span-beyond)*.25);
      float extra=saturate((32.-span)*(1./16.))*saturate((span-1.)*2.)*wide;
      amount+=extra*(1.-amount)*nearF*saturate(direction)
          -.5*amount*offF*saturate(.5-direction);
      witness=offsetF;
      delayed=(1.-amount)*shift;
      // Moderate coverage keeps its separate one-level correction.
      supportF=moderate ? 0. : extra*saturate((24.-span)*0.08333333);
      // Clear surfaces already carry their cubic detail. At the
      // near end, parallax makes the extra vote less reliable.
      if(clear)supportF*=saturate((rangeM-2.)*2.);
    }
    phase+=amount*shift;
  }
  // Retain the same-eye phase estimate before its local limiter.
  float rawG=phase.g;
  phase+=(dot(phase,float3(54,183,19)/256.)-phase)*quiet;
  // Keep the previous answer on the far side of an existing extremum.
  float3 provisional=core+delta;
  float3 minimum=min(min(l,r),min(u,d));
  float3 maximum=max(max(l,r),max(u,d));
  phase=clamp(phase,min(minimum-provisional,0.),max(maximum-provisional,0.));
  // Keep the previous result through tiny pose changes. Ramp in with
  // the squared displacement on the held eye's color grid (1/8 to 1/4 px).
  float code=(1./255.)/scale;
  phase=clamp(phase,-.75*code,.75*code);
  // The local limiter can suppress a genuine moving peak. Use the
  // remaining held estimate only in the direction confirmed by the
  // fresh ray. Fade if the two disagree by 2 to 4 display levels.
  float room=witness-phase.g;
  float shapeG=clamp(rawG+delayed-phase.g,-.75*code,.75*code);
  float residual=supportF*saturate((4.-abs(room*(255.*scale)))*.5)*
      clamp(shapeG,min(0.,room),max(0.,room));
  delta+=trust*(phase+residual);
  // Limit a new isolated peak using adjacent samples at the same
  // phase. Keep both the original RGB interval and the absolute cap.
  float gap=2.*code;
  lo=max(lo,min(prior,min(min(l,r),min(u,d))-gap));
  hi=min(hi,max(prior,max(max(l,r),max(u,d))+gap));
  if(moderate)weight*=trust*confidence;
  float limit=(moderate ? .96875/255. : .030)/scale;
  float3 bounded=clamp(delta, max(min(lo-core,0.),-limit), min(max(hi-core,0.),limit));
  // Under moderate coverage restore only the common part of all
  // three approved corrections. Opposite channel signs cancel.
  if(moderate)bounded=min(0.,max(bounded.x,max(bounded.y,bounded.z)))+
      max(0.,min(bounded.x,min(bounded.y,bounded.z)));
  // Where both rings border sky, require a real continuing slope in
  // the held eye and the same signed signal on the fresh ray. Compensate
  // only the fresh bilinear footprint. Its color never enters the result.
  [branch] if(checkUV.x>=0.) {
    float3 Y=float3(54,183,19)/256.;
    float factor=sign(dot(bounded,Y))*(255.*scale);
    float4 side=float4(dot(l-core,Y),dot(r-core,Y),dot(u-core,Y),dot(d-core,Y))*factor;
    float2 hiSide=max(side.xz,side.yw),loSide=min(side.xz,side.yw);
    float slope=max(max(loSide.x,loSide.y),min(hiSide.x,hiSide.y));
    float2 q=frac(checkUV*dim-.5);
    float2 f=.5*q*(1.-q);
    float3 predicted=CA.SampleLevel(S0,checkUV,0).rgb-core+f.x*dx+f.y*dy;
    weight*=trust*saturate(slope)*saturate(dot(predicted,Y)*factor);
  }
  return core+weight*bounded;
}
// A moving dark surface can briefly mask a bright sheet in the
// previous eye. Require a full footprint of the newly visible sheet
// behind that surface, plus its dark edge still present in both eyes.
bool r3leavingSheet(C3 f,C3 h,float2 uv,float z,float rowsA,float rowsB) {
  int2 g=r3texel(false,uv),a=r3dsz(false),p=r3texel(true,h.su),b=r3dsz(true);
  int reach=max(3,int(.0028*min(a.x,b.x)));
  if(min(g.x,a.x-1-g.x)<reach || min(g.y,a.y-1-g.y)<reach+rowsA ||
     min(p.x,b.x-1-p.x)<reach || min(p.y,b.y-1-p.y)<reach+rowsB)return false;
  // Load preserves the low mask bits on zero-depth sky. The sampler
  // can flush those subnormal values to zero during a Gather.
  int2 base=int2(floor(r3gridUV(false,uv)-.5));
  [unroll] for(int k=0;k<4;k++) {
    float live=r3d(false,base+int2(k&1,k>>1));
    if((asuint(live)&56u)!=8u || live*z>=.75*aP.w)return false;
  }
  const float3 Y=float3(.2126,.7152,.0722);
  float old=dot(afwDecision(r3plain(true,h.su)),Y);
  float now=dot(afwDecision(r3plain(false,f.su)),Y);
  float direct=dot(afwDecision(r3plain(false,uv)),Y);
  if(now<old+.20 || direct<old+max(.13,.50*(now-old)))return false;
  [loop] for(int j=0;j<4;j++) {
    int r=(j&1)?reach:-reach;
    int2 side=(j&2)?int2(0,r):int2(r,0);
    float left=r3d(true,p+side),right=r3d(true,p-side),same=r3d(false,g+side);
    if(((asuint(left)|asuint(same))&56u)==0u && (asuint(right)&56u)==8u &&
       abs(left*h.sz-bP.w)<.10*bP.w && right*h.sz<.75*bP.w && abs(same*z-aP.w)<.10*aP.w &&
       dot(afwDecision(r3plain(true,r3center(true,p+side))),Y)<old+.16 &&
       dot(afwDecision(r3plain(false,r3center(false,g+side))),Y)<old+.16)return true;
  }
  return false;
}

// Highlights lose code contrast near white. Keep a
// strict brightness ordering, with headroom for a 10-bit rounding step.
float r3sparkMargin(float r) {
    return max(.006,min(.025,.125*(1.-r)));
}
// Match the light detector's bilinear footprint. Filtering packed PQ
// first can turn a tiny hot sample into a dark texel at the boundary.
// Only the classifier at a measured light source uses these four taps.
float3 r3sparkSignal(bool b,float2 uv) {
    [branch] if(!afwPQ())return r3plain(b,uv);
    uint x,y;if(b)CB.GetDimensions(x,y);else CA.GetDimensions(x,y);
    float2 loc=saturate(uv)*float2(x,y)-.5;
    float2 f=frac(loc);
    int2 anchor=int2(floor(loc));
    float3 sum=0.;
    [loop]for(int j=0;j<4;++j) {
        int2 d=int2(j&1,j>>1);
        int2 q=clamp(anchor+d,int2(0,0),int2(x,y)-1);
        float3 code=b?CB.Load(int3(q,0)).rgb:CA.Load(int3(q,0)).rgb;
        sum+=afwDecision(code)*((d.x?f.x:1.-f.x)*(d.y?f.y:1.-f.y));
    }
    return sum;
}
// A compact spark has a bright center and at least three open sides.
// A zero depth here asks for sky. A solid backdrop also needs visible
// depth separation and an unobstructed fourth tap.
bool r3compactSpark(bool b,float2 at,float rows,float depth,float threshold=.60) {
  int2 center=r3texel(b,at),ds=r3dsz(b);
  int radius=max(5,int(.010*ds.x));
  if(min(center.x,ds.x-1-center.x)<radius || min(center.y,ds.y-1-center.y)<radius+rows)return false;
  float3 core=r3sparkSignal(b,at);
  int2 step=int2(radius,0);
  float4 support=float4(r3d(b,center+step),r3d(b,center-step),
                        r3d(b,center+step.yx),r3d(b,center-step.yx));
  if(depth>0.) {
    // A nearby bonfire can cross a distant actor. Its solid center
    // does not locate the whole sheet. Preserve native fire ownership.
    if(depth<1.8)return false;
    float limit=(b?bP.w:aP.w)/depth;
    return core.r>threshold && core.g>.49 && core.r+.03>core.b && all(support<1.06*limit) &&
           dot(float4(support<limit*.85),1.)>=3.;
  }
  return core.r>.48 && core.g>.34 && dot(float4(support<1.e-7),1.)>=3.;
}
#if !defined(AFW_R3_NO_BLADE) && !defined(AFW_R3_UNGRIPPED) && (!defined(AFW_R3_UPRIGHT) || defined(AFW_R3_STILL))
// A clipped armor strip can lie outside the fresh eye. Validate its
// visible end at the edge of A, then project that sample back into B.
// Reject cloth moving into or out of the near plane.
bool r3stillStrip(C3 f,C3 h,float2 t) {
  float2 shift=(h.su-t)*sz.xy;
  float3 camera=bP.xyz-dP.xyz;
  float3 l=hR1.xyz-hR0.xyz,r=hprm2.xyz-hT.xyz;
  if(!(dot(shift,shift)<.04 && dot(camera,camera)<.0005*.0005 &&
       r3stillGrip() && R3_DOWN_42<.42 && skin[18].w==1 && skin[2].w<=34 &&
       skin[1].w*skin[4].w*skin[13].w*skin[16].w>0 &&
       max(dot(l,l),dot(r,r))<.0005*.0005 &&
       max(dot(hP.xyz,hP.xyz),dot(hR2.xyz,hR2.xyz))<.000001 &&
       (asuint(r3d(false,r3texel(false,f.su)))&47u)==32u))return false;
  float2 uv;float z;
  if(!r3toA(r3heldW(h.su,h.sz,true),uv,z) || uv.y<=0 || uv.y>=1 ||
     abs(uv.x-.5)<.484375 || abs(uv.x-.5)>.5625)return false;
  int2 s=r3texel(true,h.su);
  if(any(s<1) || any(s>=r3dsz(true)-1))return false;
  float2 inv=r3inverseExtent(true);
  float3 d=float3(r3depthGather(true,s,inv).xy,r3depthGather(true,s+int2(1,0),inv).y);
  // Keep the hero and coverage fields. Test motion with shared depth.
  bool3 hit=(asuint(d)&47u)==33u && abs(d*h.sz-bP.w)<d*.00075;
  if(!hit.y || !any(hit.xz))return false;
  int2 sizeA=r3dsz(false);
  // Just inside the edge, require the projected texel too. The
  // strip must agree on both sides in B and at the shared end.
  [branch] if(uv.x>=0 && uv.x<1) {
    int2 q=r3texel(false,uv);
    if(any(q<0) || any(q>=sizeA) || h.err>=.01 || !all(hit) || f.tz-h.tz<=.048)return false;
    float direct=r3d(false,q);
    if(!(((asuint(direct)^asuint(d.y))&63u)==0u && abs(direct*z-aP.w)<direct*.00075))return false;
  }
  bool left=uv.x<.5;
  int row=r3texel(false,uv).y,dy=max(1,sizeA.y/120)*(uv.y<.5?1:-1);
  // If the strip ends against scenery, move one small step toward
  // the center. Never skip a measured motion disagreement.
  [loop] for(int tap=0;tap<2;tap++) {
    int2 p=int2(left?0:sizeA.x-1,row+tap*dy);
    if(p.y<1 || p.y>=sizeA.y-1 || sizeA.x<3)return false;
    float2 nearPair=r3depthGather(false,p+int2(left?1:0,0),r3inverseExtent(false)).xy;
    float a=left?nearPair.x:nearPair.y;
    if(!(all((asuint(nearPair)&47u)==33u) && a>0 && a*(aP.w+.015)>aP.w &&
         abs(nearPair.x-nearPair.y)<.01*a))continue;
    float2 au=(float2(p)+.5)/float2(sizeA)-r3J(false);
    float3 front=aP.xyz+rotR(aR0,aR1,aR2,ray(aT,au))*(aP.w/a);
    float3 old=rotT(bR0,bR1,bR2,front-bP.xyz);
    if(-old.z<=1.e-5)return false;
    float2 peer=proj(bT,old);
    if(any(peer<0) || any(peer>=1))return false;
    float b=r3d(true,r3texel(true,peer));
    if((asuint(b)&47u)==33u && b*(bP.w+.015)>bP.w)return abs(-b*old.z-bP.w)<b*.00075;
  }
  return false;
}

// A stationary sleeve can lose its own lighting when the fresh
// seed sees scenery or a deeper fold. Confirm the tracked surface on
// both guides. Require two matching axial neighbors for a direct hit,
// all four to replace far depth and extra color proof at a silhouette.
float r3stillSleeve(C3 f,C3 h,float2 t,float3 hit,float2 uf,float z,float raw) {
  float2 shift=(h.su-t)*sz.xy;
  float3 camera=bP.xyz-dP.xyz;
  float A=.006*z+.0006,B=.006*h.sz+.0006;
  bool direct=(asuint(raw)&48u)==32u && abs(raw*z-aP.w)<raw*A;
  // At a settled fold the projected center can hit a slightly deeper
  // fabric layer. Require the same depth and color witnesses as an edge.
  bool edge=f.fg ? (asuint(raw)&63u)==33u && raw*(z+.006)<aP.w && raw*(z+.020)>aP.w
                 : (asuint(raw)&48u)==0u && raw>1.e-7 && raw<aP.w;
  if(!((direct || edge) && dot(shift,shift)<.04 &&
       dot(camera,camera)<.0005*.0005 && r3stillGrip() && R3_DOWN_42<.42 &&
       skin[18].w==1 && skin[2].w<=34 && skin[1].w*skin[4].w*skin[13].w*skin[16].w>0 &&
       (asuint(r3d(false,r3texel(false,f.su)))&(f.fg?63u:48u))==(f.fg?32u:0u)))return 0;
  float dl=r3link(hit,skin[1].xyz,skin[13].xyz).x,dr=r3link(hit,skin[4].xyz,skin[16].xyz).x;
  if(min(dl,dr)>.09 || abs(dl-dr)<.04 || r3link(hit,skin[10].xyz,skin[18].xyz).x<.06)return 0;
  bool left=dl<dr;
  float3 grip=left?hR1.xyz-hR0.xyz:hprm2.xyz-hT.xyz;
  float3 wrist=left?skin[1].xyz-skin[2].xyz:skin[4].xyz-skin[5].xyz;
  float3 q=left?hP.xyz:hR2.xyz,qw=left?skin[0].xyz:skin[3].xyz;
  float3 elbow=left?skin[13].xyz-skin[14].xyz:skin[16].xyz-skin[17].xyz;
  float3 qe=left?skin[12].xyz:skin[15].xyz;
  if(dot(elbow,elbow)>.0005*.0005 || dot(qe,qe)>1.e-6 ||
     dot(grip,grip)>.0005*.0005 || dot(wrist,wrist)>.0005*.0005 ||
     dot(q,q)>1.e-6 || dot(qw,qw)>1.e-6)return 0;
  int2 p=r3texel(false,uf),s=r3texel(true,h.su);
  if(any(p<1) || any(s<1) || any(p>=r3dsz(false)-1) || any(s>=r3dsz(true)-1))return 0;
  float2 invA=r3inverseExtent(false),invB=r3inverseExtent(true);
  float4 first=r3depthGather(true,s,invB);
  if(!((asuint(first.y)&48u)==32u && abs(first.y*h.sz-bP.w)<first.y*B))return 0;
  if(f.fg && ((asuint(first.y)&63u)!=33u || (asuint(raw)&62u)!=32u))return 0;
  // The x and z lanes of two diagonal gathers are the four axial taps.
  float4 a=float4(r3depthGather(false,p,invA).xz,r3depthGather(false,p+1,invA).xz);
  float4 b=float4(first.xz,r3depthGather(true,s+1,invB).xz);
  float4 da=a*z-aP.w,db=b*h.sz-bP.w;
  if(any(da>a*A || db>b*B || (((asuint(a)&16u)!=0u) && da>=-a*A) ||
         (((asuint(b)&16u)!=0u) && db>=-b*B)))return 0;
  bool4 prior=(asuint(b)&48u)==32u && abs(db)<b*B;
  bool4 same=prior && (asuint(a)&48u)==32u && abs(da)<a*A;
  if(direct)return dot(float4(same),1.);
  // A silhouette may miss the fresh depth center by one guide texel.
  // Keep current depth and require the fresh color to corroborate B.
  if(!any(same) || dot(float4(prior),1.)<2.)return 0;
  float3 current=afwDecision(r3plain(false,uf));
  float3 own=afwDecision(r3plain(true,h.su));
  float3 backdrop=afwDecision(r3plain(false,f.su));
  return dot(current-own,current-own)<dot(current-backdrop,current-backdrop)?2.:0.;
}

#endif
PO ps3(float4 pos : SV_Position) {
  float2 ud = pos.xy / sz.xy; int2 px = int2(pos.xy); int2 mx = int2(sz.zw) - 1; int2 m = min(int2(ud * sz.zw), mx);
  bool smp = ((uint)(pos.x) & 15u) == 0u && ((uint)(pos.y) & 15u) == 0u;
  bool layerOn = R3_LAYER;   // 0.18.57 R3-3: the game's native hero layer is present in this warp (eye B's own hands drawn this tick)
  if (layerOn) { uint v = MA.Load(int3(m, 0)); if (v > 3u && (v & 2u) != 0u) { if (smp) InterlockedAdd(CNT[19], 1u); return ps(pos); } }   // 0.18.57 R3-3 (audit 2119 note 9a): the layer's OWN texel only (was +-2 map texels: the ring round the hands - the owner's outline - went to resolve 1's ladder uncounted); counted
  // The engine paints black bars after transparency, with reversed Z = 1.
  // These are screen pixels, not geometry at the near plane. Only trust
  // validated camera row counts. Follow A even while the bars animate.
  float rowsA=dR0.w,rowsB=dR1.w;
  bool barsA=rowsA>0 && rowsA*2.0<sz2.y;
  bool barsB=rowsB>0 && rowsB*2.0<sz2.w;
  [branch] if(barsA && min(ud.y,1.0-ud.y)*sz2.y<rowsA+1.0) {
    // Only the matte is in screen space. The adjacent protected row
    // still contains image detail, so match its horizontal ray too.
    float2 direct=ud;
    if(min(ud.y,1.0-ud.y)*sz2.y>=rowsA && aT.x==-dT.y && aT.y==-dT.x && aT.x!=dT.x)
      direct.x=saturate(ud.x+(dT.x-aT.x)/(aT.y-aT.x));
    return po(afwDisplay(r3plain(false,direct)),0.0);
  }
  float tol = R3_TOLMUL * max(1.0, sz.x / sz2.x); C3 cF = r3cand(false, px, ud, tol);
  // Camera test is uniform. Upright frames avoid all extra depth reads.
  float2 bodyUV;float bodyZ;bool bodyFg;float gapZ=0;bool fringe=false;
  [branch] if((r3owners()&4u)!=0 && R3_DOWN_42>=.42) {
    bool recent;
    [branch] if(r3body(ud,cF,gapZ,bodyUV,bodyZ,bodyFg,fringe,recent)) {
      int kind=bodyFg?4:(recent?2:1);
      if(smp)InterlockedAdd(CNT[8u+kind],1u);
      float3 own=r3plain(!recent,bodyUV);
      if(bodyFg && (((int)(prm.y+.5))&1)!=0)own=lerp(own,float3(1,1,0),.5);
      return po(afwDisplay(own),saturate(dP.w/bodyZ));
    }
    // Preserve the deferred body hit if the sheath lookup fails.
    float2 parkedUV;float parkedZ;
    [branch] if(R3_HILT_MARK==1)
    [branch] if(r3parked(ud,cF,parkedUV,parkedZ,false)) {
      if(smp)InterlockedAdd(CNT[9],1u);
      return po(afwDisplay(r3plain(true,parkedUV)),saturate(dP.w/parkedZ));
    }
  }
  // Skip held refinement when fresh foreground wins unconditionally.
  // Both routes still share color validation, tint and output depth.
  bool quiet=false;
  // Only the single stationary controller case needs cross-eye hand
  // validation. The shader for other frames avoids its register cost.
#ifndef AFW_R3_NO_QUIET
  [branch] if((r3owners()&3u)!=0)quiet=r3gripQuiet(cF);
#endif
  bool freshWins=!quiet && r3enabled(67108864u) && !layerOn && cF.ok && cF.fg &&
      (r3state()>=-0.5 || (r3state()<-1.5 && !r3movingPossible(cF)));
  bool tryFinger=(r3owners()&8u)!=0u && !layerOn && r3gm()==3u && cF.ok && cF.fg && cF.tz<.32 &&
                  abs(cF.su.x-.5)>.43;
  // During a climb both controllers yield to animation. A nearby
  // unmarked attachment can be closer than the fresh clothing seed.
  // Keep the second candidate for the measured rigid-ray test below.
  freshWins=freshWins && !tryFinger && !((r3owners()&8u)!=0u &&
      r3nativePose()==1 && r3bladeMark()>0 && cF.tz>.11);
  C3 cH=(C3)0;
  [branch] if(!freshWins)cH=r3cand(true,px,ud,tol);
  // Do not import bar fragments into the picture when a projected
  // source ray or an invalid seed landed on a source bar. The current
  // unwarped sample is guaranteed present at this destination row.
  [branch] if(barsA || barsB) {
    bool badA=barsA && min(cF.su.y,1.0-cF.su.y)*sz2.y<rowsA+1.0;
    // During an opening transition a few reconstructed color rows can
    // still be black just inside the held mask. Current world geometry
    // has the right stereo displacement even when the held eye does not.
    bool opening=barsB && rowsB*sz2.y>rowsA*sz2.w;
    bool badB=barsB && !freshWins && min(cH.su.y,1.0-cH.su.y)*sz2.w<rowsB+(opening?3.0:1.0);
    [branch] if (opening && badB && !badA && cF.ok)
      return po(afwDisplay(r3plain(false,cF.su)),cF.tz<1e29?saturate(dP.w/cF.tz):0.0);
    [branch] if(badA || badB) {
      // The outer columns of a mirrored pair need not exist in A.
      // Preserve the guaranteed interior row, but follow the same angular
      // column in A. Prefer a valid own-eye row beyond A's coverage.
      float2 at=ud;
      if(aT.x==-dT.y && aT.y==-dT.x && aT.x!=dT.x) {
        at.x+=(dT.x-aT.x)/(aT.y-aT.x);
        if((at.x<0 || at.x>=1) && !badB && cH.ok)
          return po(afwDisplay(r3plain(true,cH.su)),cH.tz<1e29?saturate(dP.w/cH.tz):0.0);
        at.x=saturate(at.x);
      }
      float z=r3d(false,r3texel(false,at));
      return po(afwDisplay(r3plain(false,at)),z<.999?saturate(z*dP.w/aP.w):0.0);
    }
  }
#if defined(AFW_R3_SDR_COMMON) && defined(AFW_R3_UPRIGHT) && !defined(AFW_R3_NO_BLADE) && defined(AFW_R3_STILL)
  // Preserve the earlier decision to construct the held candidate.
  [branch] if(!(skin[2].w<=0 || skin[2].w>34))
#endif
  [branch]if(tryFinger && cH.ok && cH.fg && cH.tz<cF.tz-.009 && cH.err<.3) {
    float2 uv;float z;
    [branch] if(r3finger(ud,cF,cH, uv,z)) {
      if(smp) InterlockedAdd(CNT[12],1);
      float3 own=r3plain(true,uv);
      if((((int)(prm.y+.5))&1)!=0)own=lerp(own,float3(1,1,0),.5);
      return po(afwDisplay(own),dP.w/z);
    }
  }
  // An independently animated strand can move away while a different
  // strand still occupies the wider stale neighborhood. Hold the center
  // measurement only for a bounded fresh-background check below.
  bool exposed=false,reveal=false,wide=false,localFill=false;
  float2 revealUV=0;float revealZ=0,exposedDepth=0;
  uint settled=0u;
  bool stale = false; if (cH.have && cH.err < R3_NEARMISS && cH.sz < 1e29) { float2 uf; float mz; float3 heldPoint=r3heldW(cH.su,cH.sz,cH.fg); if (r3toA(heldPoint, uf, mz) && all(uf >= 0.0) && all(uf < 1.0)) { int2 f = r3texel(false,uf);
      float limit = mz * (1.0 + R3_STALE) + 0.01;
      float zc = r3z(false, f); float zn = min(1e30, zc);
      // The center is part of the minimum. If it alone rules out stale,
      // fourteen neighboring depth reads cannot change the decision.
      [branch] if (!r3enabled(536870912u) || zn > limit) {
#if defined(AFW_R3_SDR_COMMON) && !defined(AFW_R3_UPRIGHT) && !defined(AFW_R3_NO_BLADE)
        // The 5 by 3 test consumes only the minimum distance. With
        // reversed depth and a positive near plane, the largest raw
        // neighbor supplies that value. Keep tags, edge clamps and
        // the center unchanged. An all-sky neighborhood stays sky.
        float closest=0;
        [unroll] for (int dy = -1; dy <= 1; dy++) [unroll] for (int dx = -2; dx <= 2; dx++) {
          if(dx!=0 || dy!=0) {
            float raw=r3d(false,f+int2(dx,dy));
            closest=max(closest,raw);
          }
        }
        zn=min(zn,closest>1e-7?aP.w/closest:1e30);
#else
        [unroll] for (int dy = -1; dy <= 1; dy++) [unroll] for (int dx = -2; dx <= 2; dx++)
          if (dx != 0 || dy != 0) zn = min(zn, r3z(false, f + int2(dx, dy)));
#endif
        stale = !r3fg(false, f) && zn > limit;
        exposedDepth=zc;
        // A moving silhouette can expose real background in A while both
        // views still hide the requested ray. The own-eye stale test must
        // have rejected the whole 5x3 neighborhood before extending fill.
        // The exposed plane must be beyond the attachment-light band.
        // Accept at most one unit of residual cover (1/15 ambient haze).
        uint fields=asuint(r3d(false,f));
        exposed=zc>mz*1.05+.01 && (fields&(prm2.w>0.0?63u:48u))==0u;
        wide=stale && cH.sz>R3_BAND && zc>max(1.65,mz*1.15+.02) && zc<1e29 &&
             (fields&(prm2.w>0.0?62u:48u))==0u;
        exposed=exposed||wide;
#if defined(AFW_R3_UPRIGHT) && defined(AFW_R3_STILL)
        // A narrow moving world edge can occupy the anchor next to
        // its new tip when refinement misses. Use the revealed color
        // at this old position only when both masks agree on haze.
        [branch] if(!cF.ok && !stale && (fields&63u)==1u) {
          [branch] if(!layerOn && !cF.fg && cH.ok && !cH.fg && cH.err<=.10 &&
             r3state()==-1 && cH.sz>4. && cH.sz<24. && zc>1.05*mz+.01 && zc<1e29 &&
             (which&6144u)==6144u && prm2.w>0 && prm3.z>.5 && tprm2.w>.5 &&
             (r3owners()&8u)!=0u && skin[18].w==1 && skin[2].w>0 && skin[2].w<=24 &&
             r3enabled(131072u) && r3enabled(16777216u) && r3enabled(33554432u) && r3enabled(1073741824u)) {
            float2 delta=(cH.su-ud)*sz.xy;
            if(dot(delta,delta)<.04 && all(abs(uf-.5)<.495) &&
               (asuint(r3d(true,r3texel(true,cH.su)))&63u)==17u) {
              float3 old=r3plain(true,cH.su),now=r3plain(false,uf);
              float3 a=afwDecision(old),b=afwDecision(now);
              float weight=smoothstep(12./255.,28./255.,dot(a-b,float3(54,183,19)/256.));
              if(weight>0)return po(afwDisplay(afwDecisionLerp(old,now,weight,a,b)),dP.w/cH.tz);
            }
          }
        }
#endif
      }
      // afw_r3_fresh_hand_owns (policy bit 31; mirror afwseed.h): the held image called this sample WORLD, but the point
      // lies ON the hand the fresh image draws there (its drawn mask, the same distance). The held mask missed it - a rim
      // texel, a renderer it does not know - and the ladder then painted the OLD hand beside the new one as untinted
      // class 1: the displaced second hand outline. Hands come from the fresh image (guide 9, rule 1): not from here.
      // World BEHIND the fresh hand (the hand nearer than the point) is untouched - guide 9.8 rule 3 stays as written.
      if (r3enabled(2147483648u) && !cH.fg && (which & 6144u) == 6144u && r3fg(false, f) && abs(zc - mz) <= mz * 0.03 + 0.02) stale = true;
      // A motion bit spans the interval before its source. An attachment
      // can be still in H and A, leaving only H's bit. Reuse the actual
      // projected center, not the background candidate on a failed seed.
      [branch] if(cH.sz<.32 && r3state()==-1 && (r3owners()&8u)!=0 &&
         !layerOn && cF.ok && cH.ok && cH.err<=.2 && !cF.fg &&
         r3nativePose()==0 && skin[7].w>0 && r3bladeMark()==0 &&
         (which&6144u)==6144u && R3_FRESH_MOTION>.5 && cF.tz>=cH.tz-.002) {
        float3 delta=skin[8].xyz-skin[7].xyz;
        uint fresh=asuint(r3d(false,f));
        bool same=abs(zc-mz)<.004*mz+.0004 && (fresh&48u)==0u;
        // At pronounced stereo parallax a much nearer hand can hide this
        // surface from A, while its own-eye ray still sees the attachment.
        bool hidden=(fresh&32u)!=0u && zc<mz-.028;
        bool backed=cF.tz>max(.72,cH.tz*3) && (hidden ||
           (abs(zc-mz)<=mz*R3_STALE+.01 && (fresh&48u)==0u));
        if(dot(delta,delta)<.0005*.0005 && dot(skin[6].xyz,skin[6].xyz)<.000001 &&
           length(heldPoint-skin[7].xyz)<.36) {
          // A near plane cut can leave only a strip of marked body in A
          // at this point and route the ray to a distant background seed.
          // Require A's projected support, not merely an older close pose.
          if(cH.fg) {
            bool clip=cF.tz>.72 && cH.sz> bP.w+.0006 && cH.sz<bP.w+.018;
            bool direct=(fresh&40u)==32u && abs(zc-mz)<.012;
            uint held=asuint(r3d(true,r3texel(true,cH.su)))&56u;
            // At grazing incidence the near clip can leave a narrow
            // strip in the other eye. Its seed may select scenery even
            // though the actual projected ray confirms the body in both
            // images. Require the newer motion bit and center support.
            bool strip=held==32u && (fresh&56u)==48u && abs(zc-mz)<.008 &&
               cF.tz>.72 && cH.sz>bP.w+.0006 && cH.sz<bP.w+.030;
            if(strip || (clip && (direct || (zc>limit && zn<=limit)) &&
               held==48u))settled=32u;
          } else if(same || backed) {
            uint cover=prm2.w<=0?16u:backed?8u:4u;
            if((fresh&15u)<cover)settled=cover;
          }
        }
      }
      } }
  // A paired, current blade pose is required for each of the
  // moving steel tests. Ownership includes source and timing checks.
  bool activeBlade=!layerOn && (r3owners()&8u)!=0u && r3gm()==3u &&
     r3bladeMark()>0 && r3nativePose()==0 && skin[2].w>0 && skin[2].w<=50 &&
     (which&6144u)==6144u && prm2.w>0 && R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5 &&
     r3enabled(131072u) && r3enabled(16777216u) && r3enabled(33554432u) && r3enabled(1073741824u);
  // Camera reprojection cannot advance independently animated world pixels.
  // The held mask removes the old silhouette. Its leading edge can occupy
  // previously static texels. Trust a fresh-only mark only when both masks
  // are live and both world reconstructions agree on a finite surface.
  [branch] if (((cF.clearMask&cH.clearMask&4u)==0u || cH.rimMotion) && r3enabled(16777216u) && R3_HELD_MOTION > 0.5 && cH.have && !cH.fg && ((cF.ok && !cF.fg) || (exposed && cH.ok && R3_FRESH_MOTION>.5))) {
    uint held=asuint(r3d(true,r3texel(true,cH.su)));
    bool moved=(held&16u)!=0u && (held&15u)>=settled;
    if (cF.ok && !moved && R3_FRESH_MOTION > 0.5 && cH.ok && max(cF.tz,cH.tz) < 1e29 &&
        abs(cF.tz-cH.tz) <= R3_STALE*min(cF.tz,cH.tz)+0.01)
      moved = (asuint(r3d(false, r3texel(false,cF.su))) & 16u) != 0u;
    // Anti-aliased color spills a few pixels past a moving silhouette.
    // Only if the other eye also sees unobstructed sky here, trust it
    // in the known vacated footprint. Never move depth across surfaces.
    if(!layerOn && R3_FRESH_MOTION>.5 && (which&6144u)==6144u && r3enabled(1073741824u) &&
       cF.ok && ((cF.clearMask&1u)!=0u) && cH.ok && cH.rimMotion &&
       min(cF.sz,cH.sz)>1e29) moved=true;
    if (moved && cF.ok && !cF.fg) stale=true;
    [branch] if(stale && activeBlade && cF.ok && !cF.fg && cH.ok &&
       cF.tz>1.65 && cH.tz>.17 && cH.tz<1.25 && cH.err<=.2 &&
       (held&62u)==16u && dot(skin[9].xyz,skin[9].xyz)<.001*.001) {
      float2 center;float centerZ;
      [branch] if(r3steelCenter(ud,cF,cH,asfloat(held),center,centerZ))
        return po(afwDisplay(r3plain(false,center)),dP.w/centerZ);
    }
    // At the new disparity the observed center could be dozens of
    // pixels away. Require both drawn masks and a clean sample near
    // the fresh ray at that depth. Only clear the old moving silhouette
    // when this sample can actually replace it.
    [branch]if (moved && !cF.ok && cH.ok && exposed && !layerOn && (which & 6144u)==6144u) {
        R3Ray r=r3ray(false,ud);
        int2 p=r3texel(false,r.inf+r.scale*(1.0/exposedDepth));
        float d=aP.w/exposedDepth;
        // Bound by horizontal parallax to the exposed surface. Keep near
        // attachments, sky and the narrow, non-stale rescue unchanged.
        float span=abs(r.scale.x*r3dsz(false).x*(1.0/cH.sz-1.0/exposedDepth));
        int reach=wide?(int)ceil(clamp(span,2.0,11.0)):2;
        [loop]for(int j=0;j<=reach*2;j++) {
            int2 q=p+int2((1+j)/2*((j&1)?1:-1),0);
            if(any(q<0)||any(q>=r3dsz(false)))continue;
            float z=r3d(false,q);
            if((asuint(z)&(prm2.w>0.0?(wide?62u:63u):48u))!=0u || abs(z-d)>max(d*.03,1e-7))continue;
            float2 aim=r.inf+r.scale*(z/aP.w);
            float2 at=r3center(false,q);
            float2 e=(at-aim)*sz.xy;
            if(r.dir.z>=-1e-5 || dot(e,e)>(wide?289.0:16.0) || any(aim<0)||any(aim>=1)) continue;
            revealUV=all(r3texel(false,aim)==q)?aim:at;
            revealZ=z>1e-7?(-aP.w/z-r.o.z)/r.dir.z:1e30;
            if(revealZ>1e-5) {
              stale=true;
              localFill=wide && (j>4 || dot(e,e)>16.0);
              reveal=!localFill;
              break;
            }
        }
    }
  }
  // Match the near-field attachment seed range. At longer range the
  // material transfer may move lighting, never the measured depth.
  bool carry=false;
#if !defined(AFW_R3_UPRIGHT) && !defined(AFW_R3_NO_BLADE) && !defined(AFW_R3_STILL)
  // The ordinary fresh foreground shortcut skips the held ray. Recover
  // it only for a camera-following grip. Keep the original decision for
  // bars, moving world checks and any failed attachment below.
  [branch] if(!layerOn && r3state()!=-1 && r3owners()==12u && r3nativePose()==0 && skin[4].w>0 &&
      (skin[18].w==1 || skin[18].w==3) && skin[2].w>0 && skin[2].w<=48 && dR1.z>.45 &&
      ((cF.ok && cF.fg && cF.tz>.255 && cF.tz<.45 && !barsA && !barsB) ||
       (!cF.ok && !cF.fg && (!cH.ok || stale)))) {
    float3 delta=skin[10].xyz-skin[11].xyz;
    float3 slip=dP.xyz-bP.xyz-delta,wrist=skin[4].xyz-skin[5].xyz-delta;
    carry=dot(delta,delta)>1e-6 && dot(delta,delta)<.018*.018 && dot(skin[9].xyz,skin[9].xyz)<1e-6 &&
          dot(slip,slip)<.0015*.0015 && dot(wrist,wrist)<.001*.001;
  }
  bool gripRetry=carry && freshWins;
  [branch] if(gripRetry)cH=r3cand(true,px,ud,tol);
  carry=carry && cH.have && cH.sz>.15 && cH.sz<.335;
#endif
  bool nearHeld=cH.have && cH.sz<.42;
  bool overArm=cF.ok && cF.fg && cH.ok && cH.sz<.305 &&
               cF.tz>cH.tz+.015 && cF.tz<.45 && r3nativePose()==0 && r3state()==-1;
  [branch] if((r3owners()&8u)!=0u && !layerOn && r3bladeMark()>0 &&
      skin[2].w>0 && skin[2].w<=50 && r3enabled(16777216u) &&
      (!cF.ok || !cF.fg || carry || overArm || (r3nativePose()==1 && cF.tz>cH.tz+.01 && cH.sz<.305)) &&
      !cH.fg && (nearHeld ? (!cF.ok || cF.tz>cH.tz-.02) :
        (!cH.ok && cF.tz>16 && cF.tz<1e29))){
    [branch] if(overArm || !nearHeld || (asuint(r3d(true,r3texel(true,cH.su)))&16u)!=0u ||
       (r3nativePose()==0 && cH.sz<.17 && (stale || !cH.ok) && (!cF.ok || cF.tz>cH.tz-.004))) {
    float2 attachmentUV;float attachmentZ;
    [branch] if(r3attachment(ud,cF,cH,stale,!nearHeld,carry,attachmentUV,attachmentZ)){
      if(smp) InterlockedAdd(CNT[9],1u);
      return po(afwDisplay(r3plain(true,attachmentUV)),dP.w/attachmentZ);
    }
  }
  }
#if !defined(AFW_R3_UPRIGHT) && !defined(AFW_R3_NO_BLADE) && !defined(AFW_R3_STILL)
  if(gripRetry)cH=(C3)0;
#endif
  // Effects do not write depth. Projecting fire through the wall or actor
  // behind it cuts their silhouette into the flame. For a broad marked
  // effect use this eye's sample when it has the smaller camera baseline.
  // Keep the normal visibility, geometry, and moving-world decisions.
  bool effectOwn=false;
  float skyHeld=0,flash=0;
#if defined(AFW_R3_SDR_COMMON) && defined(AFW_R3_UPRIGHT) && (defined(AFW_R3_STILL) == defined(AFW_R3_NO_BLADE))
  [branch] if ((cF.clearMask&cH.clearMask&16384u)==0u && r3enabled(33554432u) && (which&16u)!=0u && prm2.w>0.0 && prm4.w>0.5 && cF.ok && cH.ok && !cF.fg && !cH.fg) {
#else
  [branch] if ((cF.clearMask&cH.clearMask&2u)==0u && r3enabled(33554432u) && (which&16u)!=0u && prm2.w>0.0 && prm4.w>0.5 && cF.ok && cH.ok && !cF.fg && !cH.fg) {
#endif
    bool same=abs(cF.tz-cH.tz)<=R3_STALE*min(cF.tz,cH.tz)+0.01;
    float ca=r3cover(false,cF.su),cb=r3cover(true,cH.su);
    float coverage=max(ca,cb);
    [branch] if(coverage>0.0 && coverage>=prm5.x) {
      float3 b=dP.xyz-bP.xyz,a=dP.xyz-aP.xyz;
      bool native=!layerOn && dot(b,b)<dot(a,a);
      // A nonmoving ray behind the effect can cross a cage/actor edge.
      // Require strong coverage and live motion/hero masks at such
      // edges. Never restore an old actor in front of a moving hand.
      // Dense haze can impersonate an occluding surface around a
      // moving projectile. Use current color for the sky, including
      // a far core that briefly writes its own depth over the sky.
      bool sky=cH.tz>=1e29 && cF.tz>28.;
      [branch] if(native && sky && cF.tz>=1e29 && !stale) {
        if(coverage<1.0 && prm5.x<1.0) skyHeld=1.-smoothstep(prm5.x,1.,coverage);
        // Bright embers leave a zero-depth glow around a small opaque
        // core. The core already landed at its correct stereo disparity.
        // Do not paste another copy of the glow in its original eye.
        // Budget the complete search path and the final depth taps
        // before the first lookup, away from both validated bars.
        [branch] if(ca>cb && cb<.5 && (!barsA || min(cF.su.y,1.-cF.su.y)*sz2.y>rowsA+3.+sz2.y*(6.5/304.))) {
          // Follow the broad glow, then require an unmasked, near-depth
          // core. Sparse regular Z grids miss narrow particles in stripes.
          float2 u=cF.su;
          [loop] for(int i=0;i<3;++i) {
            float2 step=(i==0?3.5:i==1?2.:1.)*float2(1./288.,1./304.);
            float2 delta=float2(afwDecision(r3plain(false,u+float2(step.x,0))).r-afwDecision(r3plain(false,u-float2(step.x,0))).r,
                                afwDecision(r3plain(false,u+float2(0,step.y))).r-afwDecision(r3plain(false,u-float2(0,step.y))).r);
            u+=step*delta/(abs(delta)+(i==0?.125:.0625));
          }
          int2 p=r3texel(false,u);
          float4 d=float4(r3d(false,p+int2(-1,-1)),r3d(false,p+int2(1,-1)),
                          r3d(false,p+int2(-1,1)),r3d(false,p+int2(1,1)));
          if(any((d>aP.w) && (d<.9999) && ((asuint(d)&48u)==0u)))skyHeld=1.;
        }
      }
      [branch] if(native && !sky && ((!stale && same) || ca>=.75 || cb>=.75)) {
        bool held=cb>=ca;
        int2 p=r3texel(held,held?cH.su:cF.su);
        // Distant surfaces have little stereo disparity. Require broader
        // support at range so fast spark trails stay on the fresh tick.
        int pitch=int(clamp(min(cF.tz,cH.tz)*.5-10.,3.,20.));
        uint count=0;
        [unroll]for(int j=0;j<4;j++) {
          float d=r3d(held,p+int2((j&1)?pitch:-pitch,(j&2)?pitch:-pitch));
          count+=cover(d)>=.25 ? 1u:0u;
        }
        // Narrow streaks over distant terrain update faster than the
        // native-eye sample. Their backing depth produces tiny disparity,
        // so keep fresh color unless all four taps confirm a sheet.
        bool broad=count>=2u && (pitch==3 || (count==4u && R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5));
        bool stable=!stale && same;
        [branch]if(!stable && R3_FRESH_MOTION>0.5 && R3_HELD_MOTION>0.5 && (which&6144u)==6144u) {
          uint marks=asuint(r3d(false,r3texel(false,cF.su)))|asuint(r3d(true,r3texel(true,cH.su)));
          // Both eyes must show a strong sheet over moving geometry.
          // A newly nearer opaque sample can displace an effect when the
          // held view moved. Insist on a mark there except on near-static
          // reprojection, where a covered held ray is direct evidence.
          bool sheet=min(ca,cb)>.93 && count>=3u;
          stable=(marks&32u)==0u && ((marks&16u)==0u || sheet) &&
                 (cF.tz>=cH.tz*.985 || ca>=.5 || (cb>=.93 && dot(b,b)<.004*.004));
        }
        // A new explosion or a vanished flash can be broad, too. Keep
        // those fresh unless both eyes saw an effect along this ray.
        bool linked=min(ca,cb)>0.0;
        [branch] if(stable && !linked && broad) {
          float2 origin=held?cF.su:cH.su;
          float2 direction=(held?1.0:-1.0)*r3ray(false,ud).scale;
          [loop]for(int j=0;j<5;j++) {
            float2 at=origin+direction*(.125*(1u<<j));
            float mark=r3d(!held,r3texel(!held,at));
            if(all(at>=0)&&all(at<1)&&(asuint(mark)&15u)!=0u){linked=true;break;}
          }
        }
        effectOwn=stable && linked && broad;
        // A narrow luminous sheet can fall between all four broad
        // probes. Confirm displacement in both eyes before admitting
        // native color. Preserve the fresh depth and classification.
        [branch] if(count<4u && pitch>3 && min(ca,cb)>=.25)
        [branch] if(!stale && same && (which&6144u)==6144u &&
           R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5 && rowsA==0 && rowsB==0 &&
           cF.err<=.2 && cH.err<=.2 &&
           abs(cF.tz-cH.tz)<.005*cF.tz && cF.tz<1e5 &&
           all(abs(cH.su-ud)*sz.xy<1.5) && dot(b,b)<.004*.004) {
          float f=afwDecision(r3plain(false,cF.su)).g;
          float h=afwDecision(r3plain(true,cH.su)).g;
          float gap=abs(f-h);
          [branch] if(min(f,h)>.21875 && gap>.0625) {
            // Test a luminous layer at 16 m, keeping at least
            // one 32 m disparity step from its backing plane.
            float2 d=r3ray(false,ud).scale*max(1./32.,1./16.-1./cF.tz);
            float2 u=cF.su+d,v=cH.su-d;
            float a1=r3d(false,r3texel(false,u)),b1=r3d(true,r3texel(true,v));
            uint4 marks=asuint(float4(a1,b1,r3d(false,r3texel(false,cF.su)),r3d(true,r3texel(true,cH.su))));
            float nearInv=max(a1/aP.w,b1/bP.w);
            float split=nearInv-1./cF.tz;
            // The far diagonal can miss a narrow flame. Confirm
            // its local extent on both sides of the held row.
            bool local=false;
            [branch] if(count==0u && pitch==20 && nearInv*cF.tz<1.2) {
              int2 q=r3texel(true,cH.su);
              uint2 vertical=asuint(float2(r3d(true,q-int2(0,3)),r3d(true,q+int2(0,3))));
              local=all((vertical&15u)>=4u) && all((vertical&48u)==0u);
            }
            bool shape=((count>0u || local) && nearInv*cF.tz<1.2) || (split>1./64. && split<1./16.);
            [branch] if(shape && all(float4(u,v)>=0) && all(float4(u,v)<1) &&
                        all((marks&48u)==0u) && all((marks&15u)>=4u)) {
              float recent=afwDecision(r3plain(false,u)).g;
              float x=abs(recent-h),y=abs(afwDecision(r3plain(true,v)).g-f);
              if(x<.5*gap && x+y<gap) {
                // One diagonal on a flat backing may see a fading spark.
                // During motion trust less of the old peak when even
                // the displaced fresh tap is dimmer.
                float limit=.75;
                if(count==1u && nearInv*cF.tz<1.2) {
                  float2 travel=abs(cH.su-ud)*sz.xy;
                  float fade=min(h-recent,h-f-.3125);
                  limit-=clamp(3.*fade,0.,.25)*saturate(2.*max(travel.x,travel.y)-1.);
                }
                skyHeld=min(limit,abs(recent-f)/gap);
              }
            }
          }
        }
        // Bright compact embers write depth at the center and only
        // coverage in the halo. Avoid alternating the core between the
        // live and older image. Require an empty corresponding ray over
        // solid backgrounds and exclude moving and hero masks.
        float coreZ=min(cF.tz,cH.tz),backZ=max(cF.tz,cH.tz);
        [branch] if(effectOwn && (stale || cF.tz<cH.tz) && coreZ>1. && coreZ<16. &&
            backZ>coreZ*1.2 && R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5 &&
            (which&6144u)==6144u && r3enabled(16777216u)) {
          bool prior=cH.tz<cF.tz;
          bool backing=backZ<1e29,ok=true;
          uint flags=asuint(r3d(false,r3texel(false,cF.su)))|asuint(r3d(true,r3texel(true,cH.su)));
          [branch] if(backing) {
            R3Ray other=r3ray(!prior,ud);
            float z=-other.o.z-other.dir.z*(prior?cH.tz:cF.tz);
            float2 uv=other.inf+other.scale/max(.01,z);
            int2 p=r3texel(!prior,uv),ds=r3dsz(!prior);
            float4 q=r3depthGather(!prior,p,r3inverseExtent(!prior));
            ok=(flags&8u)!=0u && min(p.x,ds.x-p.x)>2 && min(p.y,ds.y-p.y)>2+(prior?rowsA:rowsB) &&
               z>.9 && r3max4(q)*z<.85*(prior?aP.w:bP.w) && all((asuint(q)&48u)==0u) &&
               r3sparkSignal(!prior,uv).g<.49;
            // A released surface is confirmed directly at its old depth.
            [branch] if(prior && stale && coreZ<6. && backZ>10. && z>.9 &&
                cH.ok && cF.err<=.20 && cH.err<=.20 && ca>=.5 && cb>=.20 &&
                (flags&48u)==0u && (asuint(r3d(false,r3texel(false,cF.su)))&8u)!=0u) {
              if(r3leavingSheet(cF,cH,uv,z,rowsA,rowsB))effectOwn=false;
            }
          }
          [branch] if(ok && (flags&48u)==0u && r3compactSpark(prior,prior?cH.su:cF.su,
              prior?rowsB:rowsA,backing?(prior?cH.sz:cF.sz):0.))effectOwn=false;
        }
        // A bright sheet can be *behind* a dark moving silhouette.
        // Even if the old center still has near depth, its upsampled
        // color can already belong to the far sheet. Require the same
        // nearby dark surface beside a genuinely more distant ray
        // before taking the fresh color at the existing fresh depth.
        // A solid dark limb entering the fire can drive coverage down
        // to the ambient haze floor. Require direct fresh visibility
        // over the entire color footprint before trusting that drop.
        bool entering=ca>0. && ca<.20 && cb>=.75 && cF.err<=.20;
        [branch] if(effectOwn && cF.tz>1. && cF.tz<6. && cH.tz>.90*cF.tz &&
            (entering || min(ca,cb)>=.20) && R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5 && (which&6144u)==6144u &&
            r3enabled(16777216u) && cF.err<=1.2) {
          int2 center=r3texel(true,cH.su),ds=r3dsz(true);
          int reach=max(3,int(.0025*ds.x));
          uint liveMark=asuint(r3d(false,r3texel(false,cF.su))),heldMark=asuint(r3d(true,center));
          float3 fresh=afwDecision(r3plain(false,cF.su)),lit=afwDecision(r3plain(true,cH.su));
          // Include the exact 40% red code. Half a code of slack
          // keeps the CPU conversion and UNORM sampler in agreement.
          bool contrast=entering ?
              fresh.g<.22 && fresh.r<.28 && lit.r>(.40-.5/255.) && lit.g>max(.30,fresh.g+.17) &&
              (liveMark&15u)>=1u && (liveMark&15u)<=2u && (heldMark&8u)!=0u :
              fresh.g<.30 && fresh.r<.42 && lit.r>.47 && lit.g>max(.37,fresh.g+.22);
          [branch] if(entering && contrast) {
            int2 corner=int2(floor(r3gridUV(false,cF.su)-.5))+1;
            float4 d=r3depthGather(false,corner,r3inverseExtent(false));
            contrast=all(corner>int2(0,rowsA) && corner<r3dsz(false)-int2(0,rowsA)) &&
                all((asuint(d)&48u)==0u && abs(d*cF.sz-aP.w)<.03*aP.w);
          }
          [branch] if(((liveMark|heldMark)&48u)==0u && contrast && lit.r+.03>lit.b &&
              min(center.x,ds.x-1-center.x)>=reach && min(center.y,ds.y-1-center.y)>=reach+rowsB) {
            [loop] for(int j=0;j<4;j++) {
              int sign=(j&1)?reach:-reach;
              int2 step=(j&2)?int2(0,sign):int2(sign,0);
              float a=r3d(true,center+step),beyond=r3d(true,center-step);
              [branch] if(((asuint(a)|asuint(beyond))&48u)==0u && abs(a*cF.tz-bP.w)<.10*bP.w &&
                  beyond*cF.tz<.75*bP.w &&
                  (!entering || ((asuint(a)&15u)<4u && (asuint(beyond)&8u)!=0u)) &&
                  afwDecision(r3plain(true,r3center(true,center+step))).g<fresh.g+.10) {
                // On a weak fresh mark the old edge tells us which side
                // was exposed. Both outer corners must have filled in.
                [branch] if(entering) {
                  int2 fc=r3texel(false,cF.su),fd=r3dsz(false);
                  if(min(fc.x,fd.x-1-fc.x)<1 || min(fc.y,fd.y-1-fc.y)<1+rowsA)continue;
                  int side=(j&1)?1:-1;
                  int2 unit=(j&2)?int2(0,side):int2(side,0);
                  float2 outer=float2(r3d(false,fc-unit-unit.yx),r3d(false,fc-unit+unit.yx));
                  if(!all((asuint(outer)&48u)==0u && abs(outer*cF.sz-aP.w)<.03*aP.w))continue;
                }
                effectOwn=false;
                break;
              }
            }
          }
        }
        // Bright projectiles may write opaque close depth only in their
        // core. The surrounding glow appears on a far wall with a light
        // haze mask in both eyes. Don't leave the old glow as a hollow
        // ring if only one eye has an isolated, short-lived bright mark.
        // A spark can leave 4..6/15 ambient haze. Require matching
        // backdrops with no closer, moving or hero sample in either
        // 6x6 footprint. A broad fire keeps the full held color.
        bool haze=ca>=.25 && ca<.45 && cb-ca>.30 && same && !stale &&
          cH.sz>8. && min(cH.sz,cF.sz)<20. && (cF.clearMask&cH.clearMask&5u)==5u &&
          R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5 && (which&6144u)==6144u;
        [branch] if(effectOwn && held && (ca<.25 || haze) && cF.sz>8.0) {
          int2 reach=int2(max(12,int(r3dsz(true).x*.021)),0);
          bool wideGlow=cH.sz>1.0 && (cover(r3d(true,p+reach))>=.75 || cover(r3d(true,p-reach))>=.75 ||
                    cover(r3d(true,p+reach.yx))>=.75 || cover(r3d(true,p-reach.yx))>=.75);
          // Keep the original weak-coverage ownership test below
          // 4/15. The haze case can adjust only color, never depth.
          if(!haze)effectOwn=wideGlow;
          else [branch] if(!wideGlow) {
            uint fresh=asuint(r3d(false,r3texel(false,cF.su)))&15u;
            if(fresh>=4u && fresh<=6u)flash=smoothstep(.25,.60,cb-ca);
          }
        }
        // A broad flash may have moved off the dark canopy while both
        // views still carry haze. Fade the held excess only as the two
        // coverage levels separate. Preserve marked actors and motion.
        [branch] if(effectOwn && ca<.5 && cb-ca>1./3. && min(cF.sz,cH.sz)>20. &&
                    R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5 && (which&6144u)==6144u) {
          uint marks=asuint(r3d(false,r3texel(false,cF.su)))|asuint(r3d(true,p));
          if((marks&48u)==0u)flash=smoothstep(1./3.,14./15.,cb-ca)*smoothstep(20.,24.,min(cF.sz,cH.sz));
        }
      }
      if(same) stale=true;
    }
  }
  bool freshNearer = cF.ok && cH.ok && cF.tz < cH.tz * (1.0 - R3_STALE);
  bool edgeBand = ud.x < 0.25 || ud.x > 0.75 || ud.y < 0.25 || ud.y > 0.75;
  // Only the held-foreground rule consumes this visibility test.
  bool hiddenHeldForeground = false,armInFront=false,armColor=false;
  bool deeper=cF.ok && cF.fg && r3state()==-1 && (r3owners()&8u)!=0u && cF.tz<.65 &&
      cF.tz-cH.tz>.03*cF.tz+.005 && cF.tz-cH.tz<.060;
  bool torso=R3_DOWN_42>=.42 && r3state()==-1 && (r3owners()&8u)!=0u &&
      R3_HILT_MARK==1 && skin[10].w==0 && cF.ok && cH.tz>.20 && cH.tz<.50 &&
      cF.tz-cH.tz>.03*cF.tz+.005 && cF.tz<.85;
  [branch] if (!layerOn && (!(cF.ok && cF.fg) || deeper || torso) && cH.ok && cH.fg && !stale && (edgeBand || r3gm() != 0u)) {
    float2 uf; float mz;
    hiddenHeldForeground = true;
    float3 heldPoint=r3heldW(cH.su,cH.sz,true);
    if (r3toA(heldPoint, uf, mz) && all(uf >= 0.0) && all(uf < 1.0)) {
      int2 f=r3texel(false,uf);
      float raw=r3d(false,f),measured=raw>1e-7 ? aP.w/raw : 1e30;
      hiddenHeldForeground = settled==32u || measured < mz * (1.0 - R3_STALE) - 0.005;
#if defined(AFW_R3_SDR_COMMON) && !defined(AFW_R3_UPRIGHT) && !defined(AFW_R3_NO_BLADE)
      // Defer both marker reads until this pixel can use the torso test.
      [branch] if(torso && !hiddenHeldForeground)
      [branch] if(r3torsoFold(cF,cH,heldPoint,mz,measured,raw,ud)) {
#else
      [branch] if(torso && !hiddenHeldForeground &&
                   r3torsoFold(cF,cH,heldPoint,mz,measured,raw,ud)) {
#endif
        // At a partial edge the independent depth samples can straddle
        // adjacent coverage phases. Retain the current geometry there.
        int2 hc=r3texel(true,cH.su);
        if(all(hc>=1) && all(hc<r3dsz(true)-1)) {
          float4 d=float4(r3d(true,hc-int2(1,0)),r3d(true,hc+int2(1,0)),
                          r3d(true,hc-int2(0,1)),r3d(true,hc+int2(0,1)));
          bool4 contact=(asuint(d)&62u)==32u && abs(d*cH.sz-bP.w)<.020*bP.w;
          float tol=.006*mz+.0006;
          bool direct=abs(measured-mz)<tol,full=direct && all(contact);
          [branch] if(full) {
            float4 corner=float4(r3d(true,hc+int2(1,1)),r3d(true,hc+int2(-1,1)),
                                 r3d(true,hc+int2(1,-1)),r3d(true,hc+int2(-1,-1)));
            full=dot(float4((asuint(corner)&62u)==32u && abs(corner*cH.sz-bP.w)<.020*bP.w),1.)>=3.;
          }
          armColor=direct && !full;
          float2 shift=(cH.su-ud)*sz.xy;
          [branch] if(!direct && dot(shift,shift)<.5625 && all(f>=1) && all(f<r3dsz(false)-1)) {
            float4 n=float4(r3d(false,f-int2(1,0)),r3d(false,f+int2(1,0)),
                            r3d(false,f-int2(0,1)),r3d(false,f+int2(0,1)));
            armColor=any(contact && (asuint(n)&62u)==32u && abs(n*mz-aP.w)<n*tol);
          }
          hiddenHeldForeground=full;
          armInFront=cF.fg && full;
        }
      }
      // A coarse fresh seed can hit scenery through a subpixel gap in
      // the forearm. A settled, tracked arm must have a matching
      // depth and stationary marker in both guides, one frame apart.
      [branch] if(!hiddenHeldForeground && !armColor && cF.ok && (deeper || cF.tz>1.) && cH.err<=.2 && cH.sz>.25 && cH.sz<.60 &&
          r3state()==-1 && r3gm()==3u && (r3owners()&8u)!=0u &&
          (which&6144u)==6144u && prm2.w>0 && R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5 &&
          r3enabled(16777216u) &&
          skin[18].w==1 && skin[2].w>0 && skin[2].w<=34 && skin[5].w==0 && skin[10].w==0 &&
          skin[1].w*skin[4].w*skin[13].w*skin[16].w>0) {
        float3 l=hR1.xyz-hR0.xyz,r=hprm2.xyz-hT.xyz;
        float3 el=skin[14].xyz-skin[13].xyz,er=skin[17].xyz-skin[16].xyz;
        // A settled, open hand can extend beyond the forearm. At
        // subpixel alignment use r3finger's wrist reach and separation.
        float2 shift=(cH.su-ud)*sz.xy;
        float dl=length(heldPoint-skin[1].xyz),dr=length(heldPoint-skin[4].xyz);
        bool finger=!cF.fg && dot(shift,shift)<.04 && abs(dl-dr)>=.04;
        bool left=dot(el,el)<.0005*.0005 && dot(skin[12].xyz,skin[12].xyz)<.000001 &&
            (r3link(heldPoint,skin[1].xyz,skin[13].xyz).x<.15 || (finger && dl<=.19));
        bool right=dot(er,er)<.0005*.0005 && dot(skin[15].xyz,skin[15].xyz)<.000001 &&
            (r3link(heldPoint,skin[4].xyz,skin[16].xyz).x<.15 || (finger && dr<=.19));
        bool stable=(left || right) && max(dot(l,l),dot(r,r))<.0005*.0005 &&
           max(dot(hP.xyz,hP.xyz),dot(hR2.xyz,hR2.xyz))<.000001 &&
           (asuint(r3d(true,r3texel(true,cH.su)))&62u)==32u;
        float tol=.006*mz+.0006;
        hiddenHeldForeground=stable && (asuint(raw)&62u)==32u && abs(measured-mz)<tol;
        // On a jittered silhouette A can sample the background one
        // depth pixel from the arm. Require a stationary neighbor at
        // this exact Z and a held color ray within .2 output pixel.
        // Leave Z untouched because that center belongs to the world.
        [branch] if(stable && !cF.fg && measured>1. && measured<1e29 && dot(shift,shift)<.04 &&
            ((asuint(raw)|asuint(r3d(false,r3texel(false,cF.su))))&62u)==0u) {
          float4 lockZ=float4(r3d(false,f-int2(1,0)),r3d(false,f+int2(1,0)),
                             r3d(false,f-int2(0,1)),r3d(false,f+int2(0,1)));
          armColor=any(((asuint(lockZ)&62u)==32u) && (lockZ>1e-7) && (abs(lockZ*mz-aP.w)<lockZ*tol));
        }
        // A farther seed can still carry the hero bit on an overlapping
        // glove or plate. Both layers must be stationary in this case.
        armInFront=deeper && hiddenHeldForeground && (asuint(r3d(false,r3texel(false,cF.su)))&62u)==32u;
      }
#if !defined(AFW_R3_NO_BLADE) && !defined(AFW_R3_UNGRIPPED) && (!defined(AFW_R3_UPRIGHT) || defined(AFW_R3_STILL))
#if defined(AFW_R3_SDR_COMMON) && !defined(AFW_R3_UPRIGHT) && !defined(AFW_R3_NO_BLADE)
      // Both sleeve tests reject the full frame at this downward angle.
      [branch] if(R3_DOWN_42<.42)
#endif
      [branch] if(activeBlade && r3state()==-1 && !hiddenHeldForeground && !armColor && cF.ok &&
          (deeper || (!cF.fg && cF.tz>1. && cF.tz<1.e29)) && cF.err<=.20 && cH.err<=.20 &&
          cH.sz>bP.w+.01 && cH.sz<(deeper?.32:.25)) {
        float support=r3stillSleeve(cF,cH,ud,heldPoint,uf,mz,raw);
        hiddenHeldForeground=!cF.fg && support==4.;
        armColor=support>=2. && !hiddenHeldForeground;
      }
#endif
#if defined(AFW_R3_SDR_COMMON) && defined(AFW_R3_UPRIGHT) && !defined(AFW_R3_NO_BLADE) && defined(AFW_R3_STILL)
      // Every successful arm witness requires this material stamp and age.
      [branch] if(skin[18].w==1 && skin[2].w>0 && skin[2].w<=34)
#endif
      [branch] if(!hiddenHeldForeground && !armColor && cF.ok && !cF.fg &&
          cH.err<=.20 && cH.sz>.25 && cH.sz<.60 &&
          // A settled glove can cover a second near surface even
          // when A's world seed misses the glove. Require a clear
          // depth gap and the same projected witness as a far miss.
          (cF.tz>1. || (r3state()==-1 && cF.tz>cH.tz+.06 && cH.sz<.32 &&
#if defined(AFW_R3_SDR_COMMON) && (!defined(AFW_R3_UPRIGHT) || defined(AFW_R3_STILL))
            (asuint(raw)&16u)==0u)))
#else
            (asuint(raw)&16u)==0u && (asuint(r3d(true,r3texel(true,cH.su)))&62u)==32u)))
#endif
        armColor=r3armWitness(cF,cH,ud,heldPoint,uf,mz,raw);
    }
  }
#if !defined(AFW_R3_NO_BLADE) && !defined(AFW_R3_UNGRIPPED) && (!defined(AFW_R3_UPRIGHT) || defined(AFW_R3_STILL))
#if defined(AFW_R3_SDR_COMMON) && !defined(AFW_R3_UPRIGHT) && !defined(AFW_R3_NO_BLADE)
  [branch] if(R3_DOWN_42<.42)
#endif
  [branch] if(activeBlade && r3state()==-1 && !armInFront && !armColor && !stale &&
      cF.ok && cF.fg && cH.ok && cH.fg && cH.sz>bP.w+.00005 && cH.sz<bP.w+.0125 &&
      cF.tz-cH.tz>.03*cF.tz+.005 && cF.tz<.25 && cH.err<=.20)
    armInFront=r3stillStrip(cF,cH,ud);
#endif
  bool checkSheet=false,noSource=false;float4 quietColor=0.;
#if defined(AFW_R3_UPRIGHT) && defined(AFW_R3_STILL)
  bool backed=false;
#endif
  int cls = 7; float3 c = float3(0, 0, 0); float tz = 1e30; bool wb = false, wf = true; float2 wu = float2(0, 0);   /* the chosen sample: source, uv, foreground */
  // 0.18.57 R3-3 (plan 0c.1, audit 2119 note 9b): with the native layer present it IS the hands - rules 1 / 2 only where it is missing, and
  // no fresh / held foreground texel may land outside it as "world" (a second hand); counted (CNT[20])
  bool fgOut = layerOn && ((cF.ok && cF.fg) || (cH.ok && cH.fg));
  if (smp && fgOut) InterlockedAdd(CNT[20], 1u);
  // Single-hand recovery affects texture only. Keep the fresh Z.
  [branch] if(quiet)quiet=cH.ok && cH.fg && !stale && cH.err<=.2 && abs(cH.tz-cF.tz)<=.01*cF.tz+.001 &&
                       (asuint(r3d(true,r3texel(true,cH.su)))&(prm2.w>0?63u:48u))==32u;
  if(quiet || armColor) {
    cls=4;c=r3plain(true,cH.su);wb=true;wu=cH.su;wf=true;tz=cF.tz;if(smp)InterlockedAdd(CNT[22],1u);
  }
  else if (!layerOn && r3state() < -0.5 && cF.ok && cF.fg && cH.ok && cH.fg && !stale && (r3state() > -1.5 ? armInFront || abs(cH.tz-cF.tz)<=0.03*cF.tz+0.005 : r3movingOwn(cF,cH))) { cls=4;c = r3plain(true, cH.su); wb = true; wu = cH.su; wf = cH.fg;tz=cH.tz;if(smp)InterlockedAdd(CNT[22],1u); }
  else if (!layerOn && cF.ok && cF.fg) { cls = 0; c = r3plain(false, cF.su); wb = false; wu = cF.su; wf = cF.fg; tz = cF.tz; }
  else if (hiddenHeldForeground) {
    cls=4;wu=r3garmentEdge(ud,cF,cH);c=r3plain(true,wu);wb=true;wf=cH.fg;tz=cH.tz;
  }
  else if (reveal) {cls=5;wb=false;wf=false;wu=revealUV;tz=revealZ;c=r3plain(false,wu);}
  else if (cH.ok && !cH.fg && !stale && !freshNearer) { cls = 1; c = r3plain(true, cH.su); wb = true; wu = cH.su; wf = cH.fg; tz = cH.tz; }
  else if (cH.have && !cH.ok && !cH.fg && cH.err < R3_NEARMISS && !stale && cF.ok && !cF.fg && cF.tz > cH.tz * (1.0 + R3_STALE)) { cls = 6; c = r3plain(true, cH.su); wb = true; wu = cH.su; wf = cH.fg; tz = cH.tz; }
  else if (cF.ok && !(layerOn && cF.fg)) {
    // Distant cutouts can flicker even when a background gap is
    // much deeper than the leaf or slat. The same-eye color is
    // reprojected. Stop at 3 mm translation or half a pixel of motion.
    float holdWeight=0.;
    // Match both eyes on one case. Clear tiles require closer surfaces.
    // Weak coverage must be present in both, without moving or hero tags.
    uint both=cF.clearMask&cH.clearMask;
    [branch] if((both&4480u)!=0u && !layerOn &&
       freshNearer && !stale && !effectOwn && !fringe && !cH.fg && !cF.fg &&
       cH.err==0. && cF.tz>8. &&
       cF.sz>1.8 && cH.sz>1.8 && rowsA==0 && rowsB==0 &&
       all(sz2.xy<=sz.xy) && all(sz2.zw<=sz.xy) && (which&6160u)==6160u &&
       prm2.w>0. && prm4.w>.5 && R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5 &&
       r3enabled(16777216u) && r3enabled(33554432u) && r3enabled(1073741824u)) {
      float2 shift=(cH.su-ud)*sz.xy;
      float3 delta=bP.xyz-dP.xyz;
      float drift=max(dot(shift,shift)/.25,dot(delta,delta)/9.e-6);
      // The sky itself supplies no depth. Require the held
      // silhouette near this ray to match the fresh foreground.
      bool finite=(both&384u)!=0u && cH.tz<80. && cF.tz>.32*cH.tz;
      bool horizon=(both&4096u)!=0u && cH.tz>1.e29 && cF.err<=.2 &&
         cF.tz>12. && cF.tz<80. && abs(cH.bladeEdge*cF.tz-bP.w)<.12*bP.w &&
         prm5.x>.2 && skin[2].w>0. && skin[2].w<=50.;
      holdWeight=finite?.5*saturate(1.-drift*drift):horizon?.18*saturate(1.-drift):0.;
#if defined(AFW_R3_UPRIGHT) && defined(AFW_R3_STILL)
      // A gentle turn can move these edges several pixels while
      // leaving the same-eye sample well registered. Require matching
      // foreground, faint coverage, and less than 1.5 mm of translation.
      bool weak=(both&256u)!=0u && r3state()==-1 && skin[2].w>0. && skin[2].w<=24.;
      backed=weak && ((horizon && holdWeight>.1797) ||
        (finite && cF.tz<48. && cF.err<=.20 && (cF.clearMask&1u)!=0u &&
         abs(cH.bladeEdge*cF.tz-bP.w)<.08*bP.w));
      if(backed && finite) {
        float turn=max(dot(shift,shift)/36.,dot(delta,delta)/2.25e-6);
        holdWeight=max(holdWeight,.45*saturate(1.-turn*turn));
      }
#endif
    }
    float sourceRim=0.;
    [branch] if(freshNearer && !stale && !effectOwn && !fringe && !cF.fg && !layerOn &&
       (which&6160u)==6160u && prm2.w>0 && prm4.w>.5 && R3_FRESH_MOTION>.5 &&
       R3_HELD_MOTION>.5 && r3enabled(33554432u))sourceRim=r3sourceRim(cF,cH);
    cls=2; wb=effectOwn; wu=wb?cH.su:cF.su;
    // The ordinary source select samples both textures at wu before
    // selecting. Redirect the unused held lookup to its registered UV.
    float2 hu=(holdWeight>0. || sourceRim>0.)?cH.su:wu;
    float3 donor=CB.SampleLevel(S0,hu,0).rgb;
    float3 live=CA.SampleLevel(S0,wu,0).rgb;
    // Keep a bright moving core when its previous position was dark.
    // One weight for RGB limits the change without rotating its hue.
    c=wb?donor:live;
    [branch] if(sourceRim>0.) {
      float3 prior=afwDecision(donor),current=afwDecision(live);
      float3 diff=abs(prior-current);
      float range=max(max(diff.r,diff.g),max(diff.b,96./255.));
      sourceRim=min(sourceRim,(96./255.)/range);
      c=afwDecisionLerp(live,donor,sourceRim,current,prior);
    }
    wf=cF.fg; tz=cF.tz;
    quietColor=float4(donor,cH.tz<80. || sourceRim==0.?holdWeight:0.);
#if defined(AFW_R3_UPRIGHT) && defined(AFW_R3_STILL)
    // Both validated quiet cases are class 2 and already have a
    // clear fresh footprint. Finish those colors with the two samples
    // at hand and leave the later correction for the other cases.
    [branch] if(backed && quietColor.w>0.) {
      float3 prior=afwDecision(quietColor.xyz),current=afwDecision(c);
      float3 delta=prior-current, mag=abs(delta);
      float span=max(mag.x,max(mag.y,mag.z));
      float u=saturate(1.-64.*span*span);
      float weight=quietColor.w*u*u;
      if(cH.tz<80.) {
        // A real disocclusion is more likely across a deep gap.
        // Reduce the cap across the same 15 percent support boundary.
        float drop=smoothstep(.10,.17,(cH.tz-cF.tz)/cF.tz);
        float cap=(12.-6.5*drop)/255.;
        float lift=smoothstep(8./255.,16./255.,span);
        weight=max(weight,saturate(quietColor.w/.45)*min(.75,cap/max(span,8./255.))*lift);
        // A sideways turn loses the most contrast half way between
        // taps. Recover a little contrast in the same display units in
        // both paths. Preserve the original PQ samples so the native
        // blend bound continues to protect highlights and wide gamut.
        float2 shift=abs(cH.su-ud)*sz.xy;
        float horizontal=shift.x-shift.y;
        [branch] if(horizontal>.5 && span<16./255.) {
          float2 dx=float2(1./sz.x,0.);
          float left=afwDecision(r3plain(true,cH.su-dx)).g;
          float right=afwDecision(r3plain(true,cH.su+dx)).g;
          float v=frac(cH.su.x*sz.x-.5);
          float d=2.5*v*(1.-v)*(prior.g-.5*(left+right));
          d=clamp(d,-6./255.,6./255.)*(1.-lift)*saturate(horizontal-.5);
          prior=saturate(prior+d);
          if(!afwPQ())quietColor.xyz=prior;
        }
      }
      else weight=min(quietColor.w*saturate((abs(delta.y)-.02)*10.),(9./255.)/max(span,9./255.));
      // Both eyes see the same distant foreground. At rest, use a
      // further bounded part of the registered same-eye color.
      {
        float settled=cH.tz<80.?saturate(1.-(.5-quietColor.w)*1.e6):saturate(1.-(.18-quietColor.w)*4096.);
        float threshold=cH.tz<80.?16.:24.;
        float lift=settled*smoothstep(16.,20.,cF.tz)*smoothstep(threshold,threshold+8.,span*255.);
        weight+=lift*min(.75*(1.-weight),(7./255.)/max(span,8./255.));
      }
      c=afwDecisionLerp(c,quietColor.xyz,weight,current,prior);
      quietColor.w=0.;
    }
#endif
  }
  else if (cH.ok && !stale && !(layerOn && cH.fg)) { cls = 3; c = r3plain(true, cH.su); wb = true; wu = cH.su; wf = cH.fg; tz = cH.tz; }
  else { bool wF = cF.have && !cF.fg && cF.err < R3_NEARMISS, wH = cH.have && !cH.fg && !stale && cH.err < R3_NEARMISS;
    if (wF || wH) { bool useH = wH && (!wF || cH.err <= cF.err); cls = 6; c = useH ? r3plain(true, cH.su) : r3plain(false, cF.su); wb = useH; wu = useH ? cH.su : cF.su; wf = useH ? cH.fg : cF.fg; tz = useH ? cH.tz : cF.tz; }
    else { float bz = -1.0; int bs = -1; float2 bu = float2(0, 0); int offs[6] = { 4, 8, 16, 32, 64, 128 }; int2 sw = int2(sz.xy) / 2;
      bool lastF=cF.have && cF.err<R3_NEARMISS && (!cF.fg || r3enabled(2097152u)) && !(layerOn && cF.fg);
      bool lastH=cH.have && cH.err<R3_NEARMISS && !stale && (!cH.fg || r3enabled(2097152u)) && !(layerOn && cH.fg);
      // Reuse the ordinary row search: no second search body/register set.
      // The first six distances always run; farther distances only repair black.
      [loop] for (int distance=4;distance<max(129,(int)sz.x);distance*=2) {
        if(distance>=256 && (!r3enabled(268435456u)||bs>=0||lastF||lastH))break;
        [unroll] for (int sg = -1; sg <= 1; sg += 2) { int pxx = px.x + sg * distance; if (pxx < 0 || pxx >= (int)sz.x) continue; int2 q = int2(min(pxx / 2, sw.x - 1), min(px.y / 2, sw.y - 1));
        [unroll] for (int si = 0; si < 2; si++) { float4 s = r3seed(si == 1, q); uint f = (uint)floor(s.w); if ((f & 1u) == 0u || (f & 4u) != 0u || (f & 2u) != 0u || r3fg(si == 1, r3texel(si==1,s.xy))) continue; float zz = s.z < 1e29 ? s.z : 1e30; if (zz > bz) { bz = zz; bs = si; bu = s.xy; } } }
      }
      // Tracked grips and animation-driven attachments retain their own
      // transport. In a source pair without either, a departing arm can
      // uncover the world but leave the row search with only
      // unmarked moving near fragments. Verify that the fresh eye still
      // hides this background ray behind a nearer moving arm. Fill with
      // the coherent, low-coverage patch newly exposed at the old depth.
      [branch]if(bs>=0 && bz<R3_BAND && stale && cH.ok && cH.fg && !layerOn &&
         cH.err<.5 && r3gm()==0u && (r3owners()&8u)==0u &&
         cH.sz<R3_BAND && (which&6144u)==6144u &&
         R3_HELD_MOTION>.5 && R3_FRESH_MOTION>.5 && r3enabled(16777216u) &&
         (asuint(r3d(true,r3texel(true,cH.su)))&48u)==48u &&
         (asuint(r3d(bs==1,r3texel(bs==1,bu)))&48u)==16u) {
        R3Ray rayA=r3ray(false,ud);
        float zA=-rayA.o.z-rayA.dir.z*cH.tz;
        float2 back=rayA.inf+rayA.scale/max(zA,.001);
        if(zA>.001 && rayA.dir.z<-.00001 && all(back>0.001) && all(back<0.999)) {
          int2 pp=r3texel(false,back);
          float zc=r3d(false,pp);
          float4 ab=float4(r3d(false,pp-int2(1,0)),r3d(false,pp+int2(1,0)),
                           r3d(false,pp-int2(0,1)),r3d(false,pp+int2(0,1)));
          uint4 tag=asuint(ab);
          if(((tag.x|tag.y|tag.z|tag.w|asuint(zc))&(prm2.w>0?60u:48u))==0u &&
             zc>aP.w/128 && zc<aP.w/1.65 && all(abs(ab-zc)<=.08*zc)){
            float2 expected=rayA.inf+rayA.scale*(zc/aP.w);
            float block=r3d(false,r3texel(false,expected));
            float d=(-aP.w/zc-rayA.o.z)/rayA.dir.z;
            if(d>1.65 && all(expected>0) && all(expected<1) &&
               (asuint(block)&48u)==48u && block*(-rayA.o.z-rayA.dir.z*bz)>aP.w){
              bs=0;bu=back;bz=d;
            }
          }
        }
      }
      // An animator-driven arm briefly at the headset can have a
      // deep hole in A, with no usable ordinary row except the cliff.
      [branch]if(bs>=0 && bz<1.65 && bz>cH.tz+.065 && stale && cH.ok && cH.fg && cH.sz<.25 &&
         !layerOn && cH.err<.5 && r3gm()==0u && (r3owners()&8u)!=0u &&
         (which&6144u)==6144u && R3_HELD_MOTION>.5 && R3_FRESH_MOTION>.5 && r3enabled(16777216u) &&
         r3nativePose()==1 && skin[2].w>0 && skin[2].w<=50 &&
         R3_DOWN_42>.42 && dot(bP.xyz-dP.xyz,bP.xyz-dP.xyz)<.004*.004 &&
         (asuint(r3d(true,r3texel(true,cH.su)))&63u)==48u) {
        float2 e; float depth;
        [branch]if(r3elbow(ud,cH,e,depth)) {
          if(smp)InterlockedAdd(CNT[12],1u);
          float3 own=r3plain(true,e);
          if((((int)(prm.y+.5))&1)!=0)own=lerp(own,float3(1,1,0),.5);
          return po(afwDisplay(own),saturate(dP.w/depth));
        }
      }
      // Preserve the guide's row fill first. A horizontal occluder can hide the
      // whole row, so only an unanswered row searches above/below for WORLD.
      if (r3enabled(262144u) && bs < 0) [loop] for (int oi=0;oi<6;oi++) [unroll] for(int sg=-1;sg<=1;sg+=2) {
        int yy=px.y+sg*offs[oi]; if(yy<0 || yy>=(int)sz.y) continue;
        int2 q=int2(min(px.x/2,sw.x-1),min(yy/2,sw.y-1));
        [unroll] for(int si=0;si<2;si++) {float4 s=r3seed(si==1,q);uint f=(uint)floor(s.w);
          if((f&1u)==0u || (f&6u)!=0u || r3fg(si==1,r3texel(si==1,s.xy))) continue;
          float zz=s.z<1e29?s.z:1e30;if(zz>bz){bz=zz;bs=si;bu=s.xy;}
        }
      }
      // Only genuine no-source pixels reach this extra search. Keep the row,
      // column and bounded near-miss results unchanged, including valid hands.
      if(r3enabled(524288u) && bs<0 && !lastF && !lastH) [loop] for(int oi=0;oi<6;oi++)
        [unroll] for(int sx=-1;sx<=1;sx+=2) [unroll] for(int sy=-1;sy<=1;sy+=2) {
          int2 dp=px+int2(sx,sy)*offs[oi];if(any(dp<0)||any(dp>=int2(sz.xy)))continue;
          int2 q=min(dp/2,sw-1);
          [unroll]for(int si=0;si<2;si++){float4 s=r3seed(si==1,q);uint f=(uint)floor(s.w);
            if((f&1u)==0u || (f&6u)!=0u || r3fg(si==1,r3texel(si==1,s.xy)))continue;
            float zz=s.z<1e29?s.z:1e30;if(zz>bz){bz=zz;bs=si;bu=s.xy;}
          }
        }
      [branch]if(bs<0 && !lastF && !lastH && !layerOn && r3enabled(268435456u) && (which&6144u)==6144u) {
        if(r3rawWorld(ud,bu,bz))bs=1;
      }
      // Do not displace a valid same-plane row fill, especially along
      // sloping surfaces. The wider probe can only replace a wrong layer.
      if(localFill && (bs<0 || abs(bz-revealZ)>revealZ*.05+.01)) {
        cls=5;wb=false;wf=false;wu=revealUV;tz=revealZ;c=r3plain(false,wu);
      }
      else if (bs >= 0) {
        wb=bs==1; wu=r3worldFillUV(wb,bu);
        // Invalidated edge rays can still hit the same translucent sheet.
        // Keep the world fill depth but avoid importing distant RGB through it.
        [branch] if (!layerOn && !cF.have && !cH.have && !cF.fg && !cH.fg &&
            max(cF.err,cH.err)<3.0 && cF.tz>R3_BAND && cF.tz<28.0 &&
            abs(cF.tz-cH.tz)<.05*min(cF.tz,cH.tz)+.01 &&
            (which&6160u)==6160u && r3enabled(33554432u) && prm2.w>0 && prm4.w>.5 &&
            R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5) {
          uint a=asuint(r3d(false,r3texel(false,cF.su)))&63u;
          uint b=asuint(r3d(true,r3texel(true,cH.su)))&63u;
          if (min(a,b)>=4u && max(a,b)<16u && float(max(a,b))/15.0>=prm5.x) {
            wb=true; wu=cH.su;
          }
        }
        // At a thin slat the inverse search can alternate between the
        // slat and the wall. Keep the fill depth. Take local effect color
        // only if the wall agrees with the opposite eye and its projection
        // returns to the exact slat texel where this cycle began.
        [branch] if(!layerOn && !stale && cF.have && !cF.ok && !cH.have &&
           !cF.fg && !cH.fg && cH.err<5. && cH.tz>R3_BAND && cF.tz<28. &&
           cF.tz>cH.tz*1.05+.01 && (which&6160u)==6160u && r3enabled(33554432u) &&
           prm2.w>0 && prm4.w>.5 && R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5) {
          float3 a=dP.xyz-aP.xyz,b=dP.xyz-bP.xyz;
          int2 st=r3texel(true,cH.su);
          uint fa=asuint(r3d(false,r3texel(false,cF.su)))&63u;
          uint hb=asuint(r3d(true,st))&63u;
          [branch] if(dot(b,b)<dot(a,a) && min(fa,hb)>=4u && max(fa,hb)<16u &&
             max(fa,hb)>=8u && float(max(fa,hb))/15.>=prm5.x) {
            R3Ray r=r3ray(true,ud);
            float2 local=r.inf+r.scale*(1./cH.sz);
            if(r.dir.z<-1e-5 && all(local>=0.) && all(local<1.) &&
               (!barsB || min(local.y,1.-local.y)*sz2.w>rowsB+3.)) {
              float d=r3d(true,r3texel(true,local));
              uint hc=asuint(d)&63u;
              float wall=bP.w/max(d,1e-7);
              float farZ=(-wall-r.o.z)/r.dir.z;
              float2 back=r.inf+r.scale*(1./wall);
              if(hc>=4u && hc<16u && farZ>cH.tz*1.05+.01 &&
                 abs(farZ-cF.tz)<=.05*cF.tz+.01 && all(back>=0.) && all(back<1.) &&
                 all(r3texel(true,back)==st)) {wb=true;wu=local;}
            }
          }
        }
        cls=5; c=r3plain(wb,wu); wf=false; tz=bz;
        [branch] if(!layerOn && !stale && !localFill && !reveal && cF.have && cH.have &&
           !cF.ok && !cH.ok && cF.fg && cH.fg && max(cF.sz,cH.sz)<.30 &&
           bz>R3_BAND && bz<1e29 && !barsA && !barsB && (which&6144u)==6144u &&
           (r3owners()&8u)!=0u && r3enabled(268435456u) && r3enabled(16777216u)) {
          uint marks=asuint(r3d(false,r3texel(false,cF.su)))|asuint(r3d(true,r3texel(true,cH.su)));
          checkSheet=(marks&14u)==0u;
        }
      }
      else if(lastF || lastH) {
        // Keep the bounded near-miss ahead of any interpolation.
        bool useH=lastH && (!lastF || cH.err<cF.err);
        cls=7;wb=useH;wu=useH?cH.su:cF.su;wf=useH?cH.fg:cF.fg;
        tz=useH?cH.tz:cF.tz;c=r3plain(useH,wu);
      }
      else [branch] if(!layerOn && (which&6144u)==6144u && r3enabled(268435456u)) {
        checkSheet=!cF.ok && (!cH.ok || stale) && !barsA && !barsB && (r3owners()&8u)!=0u;
        noSource=checkSheet && !stale;
        [branch] if(!stale && cF.have && cH.have && cF.fg && cH.fg) {
          if(r3bracket(px,ud,cH.tz,c,tz)){cls=5;checkSheet=false;}
        }
      }
    }
  }
  // The wider marked band is only a last resort for an empty pixel.
  // Preserve every valid fresh, held, disocclusion and world answer.
  [branch] if(cls==7 && tz>=1e29 && gapZ>0) {
    float3 P=dP.xyz+rotR(dR0,dR1,dR2,ray(dT,ud))*gapZ;
    float2 late=proj(bT,rotT(bR0,bR1,bR2,P-bP.xyz));
    if(smp)InterlockedAdd(CNT[12],1u);
    float3 own=r3plain(true,late);
    if((((int)(prm.y+.5))&1)!=0)own=lerp(own,float3(1,1,0),.5);
    return po(afwDisplay(own),saturate(dP.w/gapZ));
  }
  [branch] if(!layerOn && (cls==0 || cls==4 || (cls==2 && cH.have && !cH.fg && cH.sz<.42)) &&
     tz>.08 && tz<2 && r3gm()==3u && (which&6144u)==6144u && R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5 &&
     r3enabled(16777216u)) {
    float2 uv;float z;
    [branch] if(r3nearCover(ud,tz,uv,z)) {
      if(smp)InterlockedAdd(CNT[10],1u);
      return po(afwDisplay(r3plain(false,uv)),saturate(dP.w/z));
    }
    [branch] if(cls==0 && !stale && R3_DOWN_42>=.42 && r3bladeMark()>0) {
      uint cover=r3torsoCover(cF,cH,ud);
      if(cover!=0u)return po(afwDisplay(r3plain(true,cH.su)),saturate(dP.w/(cover==2u?cH.tz:tz)));
    }
    [branch] if(cls==0 && R3_DOWN_42<.42 && R3_HILT_MARK==1 &&
                (r3owners()&4u)!=0u && cF.fg && cF.tz>.18 && cF.tz<.85) {
      float2 parkedUV;float parkedZ;
      [branch] if(r3parked(ud,cF,parkedUV,parkedZ,false)) {
        if(smp)InterlockedAdd(CNT[9],1u);
        return po(afwDisplay(r3plain(true,parkedUV)),saturate(dP.w/parkedZ));
      }
    }
  }
  // Reuse the depth range and mask already inspected by the ridge test.
  // At equal or upscaled resolution it covers both the linear taps and rim.
  bool clearMask=(cls==1 && ((cH.clearMask&1u)!=0u)) || (cls==2 && (((wb?cH.clearMask:cF.clearMask)&1u)!=0u));
  float cw,ch; if(wb) CB.GetDimensions(cw,ch); else CA.GetDimensions(cw,ch);
  clearMask=clearMask && all(float2(r3dsz(wb))<=float2(cw,ch));
  [branch] if ((!wf || cls==0 || cls==4 || cls==3) && !clearMask && r3enabled(1073741824u))
    c=r3footprint(wb,wu,c,wf,ud);
  [branch] if(activeBlade && cls==5 && stale && !reveal && !localFill && !cF.ok &&
      cH.ok && !cH.fg && cH.err<=.2 && cH.sz<.40 && !barsA && !barsB && r3state()==-1) {
    [branch] if(r3quietHilt(ud,cH,tz>R3_BAND,tz>cH.tz+.010 && cF.err>7))return po(afwDisplay(r3plain(true,cH.su)),saturate(dP.w/cH.tz));
  }
  [branch] if(activeBlade && cls==5 && stale && !reveal && !localFill &&
      tz>4 && tz<130 && abs(wu.x-ud.x)*sz.x>32 &&
      cH.ok && !cH.fg && cH.err<.4 && cH.tz>.06 && cH.tz<1.32)
    c=r3bladeFill(ud,cH,tz,c);
  [branch] if(activeBlade && (cls==1 || (cls==2 && effectOwn)) && (asuint(cH.bladeEdge)&48u)==16u &&
      cH.bladeEdge*1.15>bP.w && (cF.clearMask&5u)==5u && cF.ok && !cF.fg && cF.err<=.4 && cH.err<=.4 &&
      min(cF.tz,cH.tz)>1.8 && abs(cF.tz-cH.tz)<.035*min(cF.tz,cH.tz)+.01)
    c=r3bladeTrail(ud,cF,cH,c);
  // The base blend moves up to 4.57/255 and fades out at 1/8.
  // Ordinary finite quiet edges cap the target at 12/255, sky at 9/255.
  // Each uses one weight for all channels.
  [branch] if(quietColor.w>0.) {
    float3 prior=afwDecision(quietColor.xyz),current=afwDecision(c);
    float3 delta=prior-current, mag=abs(delta);
    float span=max(mag.x,max(mag.y,mag.z));
    float u=saturate(1.-64.*span*span);
    float weight=quietColor.w*u*u;
    // A nearer layer 2-15% in front is weaker evidence than a deep
    // cutout. Compress only these new unmarked matches. For magnitude x,
    // x*(1-56*x+(56*x)^2/3) has slope (1-56*x)^2 and stays under 1.52/255.
    if((cF.clearMask&128u)!=0u && ((cF.clearMask|cH.clearMask)&1u)!=0u) {
      float q=56.*span*weight;
      weight*=1.-q+q*q*(1./3.);
      // Faster angular motion at short range gives the older color less weight.
      weight*=saturate(0.125*cF.tz-1.0);
    }
    // The 1.5% visibility threshold can switch on the same sloped
    // backdrop. Only use the donor already approved for this ray.
    // A half-weight finite donor within 1e-6 of its maximum implies
    // under .019 pixel reprojection and .12 mm translation.
    if(quietColor.w>.499999 && (cF.clearMask&cH.clearMask&256u)!=0u &&
       cF.tz>16. && cH.tz<1.035*cF.tz && cF.err<=.20 && cF.bladeEdge>0. &&
       abs(cF.bladeEdge*cF.sz-aP.w)<.04*aP.w &&
       abs(cH.bladeEdge*cF.tz-bP.w)<.04*bP.w &&
       skin[2].w>0. && skin[2].w<=50.) {
      float tie=1.-smoothstep(.023,.035,(cH.tz-cF.tz)/cF.tz);
      float lift=saturate((span-8./255.)*(255./12.));
      float settled=saturate(1.-(.5-quietColor.w)*1.e6);
      weight=max(weight,settled*tie*lift*min(.75,(12./255.)/max(span,12./255.)));
    }
#if defined(AFW_R3_UPRIGHT) && defined(AFW_R3_STILL)
    // A small gap can reveal a slightly different background in the two
    // views. Both tiles must contain the same closer surface. Fresh
    // bladeEdge is nonzero only up to 1/15 coverage for these weak tiles.
    if(quietColor.w>.499999 && (cF.clearMask&cH.clearMask&256u)!=0u &&
       ((cF.clearMask|cH.clearMask)&1u)==0u && r3state()==-1 && cF.err<=.20 &&
       cH.tz<1.10*cF.tz && skin[2].w>0. && skin[2].w<=24. &&
       abs(cH.bladeEdge*aP.w-cF.bladeEdge*bP.w)<.08*cF.bladeEdge*bP.w) {
      float rise=saturate((span*255.-16.)/16.);
      weight=max(weight,rise*min(.5,(24./255.)/max(span,24./255.)));
    }
#endif
    // At the distant sky edge preserve part of the older same-eye
    // antialiasing. One bounded weight keeps the RGB direction.
    if(cH.tz>1.e29)weight=min(quietColor.w*saturate((delta.y-.02)*10.),(9./255.)/max(span,9./255.));
    c=afwDecisionLerp(c,quietColor.xyz,weight,current,prior);
  }
  // Keep fresh visibility and depth when removing the color fringe.
  [branch] if((cF.clearMask&cH.clearMask&32u)!=0u && cls==2 && !wb && !wf && !stale &&
     freshNearer && cF.sz>16. && !layerOn && prm2.w>0 && R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5 &&
     (which&6144u)==6144u && r3enabled(16777216u) && r3enabled(1073741824u)) {
    if((asuint(r3d(false,r3texel(false,cF.su)))&48u)==0u) c=r3plain(true,cH.su);
  }
  // The current eye can carry an upscaler fringe outside the drawn
  // blade. Only try the other color when both hits are background,
  // the earlier eye sees a clear patch, and current depth confirms
  // the physical blade beside this ray. Preserve depth and all steel.
  [branch] if(cls==2 && !wb && !wf && !stale && freshNearer && !layerOn &&
      cF.tz>1.8 && cH.tz<1.035*cF.tz+.01 && cH.err<.3 &&
      (cH.clearMask&15u)==7u && cF.bladeEdge*.95>aP.w &&
      (r3owners()&8u)!=0u && r3bladeMark()>0 && r3nativePose()==0 &&
      skin[2].w>0 && skin[2].w<=50 && (which&6160u)==6160u &&
      prm2.w>0 && prm4.w>.5 && R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5 &&
      r3enabled(16777216u) && r3enabled(33554432u) && r3enabled(1073741824u)) {
    float3 projected=aP.xyz+rotR(aR0,aR1,aR2,ray(aT,cF.su))*(aP.w/cF.bladeEdge);
    float2 anchor=r3link(projected,skin[10].xyz,skin[18].xyz);
    if(anchor.x<.038 && anchor.y>.03 && anchor.y<1.06 &&
       (asuint(r3d(false,r3texel(false,cF.su)))&62u)==0u)c=r3plain(true,cH.su);
  }
  // A slat behind a broad flame can fail the held depth lookup.
  // When both native taps still carry the sheet, only take its color.
  [branch] if(cls==2 && !wb && !wf && !stale && !layerOn && !cH.ok && !cH.fg &&
      cH.err<3. && all(cH.su>=0) && all(cH.su<1) &&
      min(cF.tz,cH.tz)>1. && max(cF.tz,cH.tz)<28. &&
      (which&6160u)==6160u && r3enabled(33554432u) && prm2.w>0 && prm4.w>.5 &&
      R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5) {
    float3 a=dP.xyz-aP.xyz,b=dP.xyz-bP.xyz;
    uint f=asuint(r3d(false,r3texel(false,cF.su)))&63u;
    uint h=asuint(r3d(true,r3texel(true,cH.su)))&63u;
    if(dot(b,b)<min(dot(a,a),.006*.006) && min(f,h)>=4u && max(f,h)<16u && max(f,h)>=8u &&
       float(max(f,h))/15.0>=prm5.x)c=r3plain(true,cH.su);
  }
  // A second spark beside an old core can keep its broad visibility
  // test alive. Check the exact projected 2x2 instead. Require clean
  // motion and hero masks, a dark receiver, and a marked live effect
  // if the held center has full coverage. Preserve some native light
  // along a partially exposed edge. Never replace the depth.
  [branch] if(cls==1 && (cH.clearMask&64u)!=0u &&
      cH.sz>=4. && cH.sz<16. && cH.tz*1.20<cF.tz) {
    float3 glow=afwDecision(c);
    [branch] if(afwPQ() && all(c==r3plain(true,cH.su)))glow=r3sparkSignal(true,cH.su);
    [branch] if(glow.r>.58 && glow.g>.49 && !layerOn && cF.ok && !cF.fg && (which&6160u)==6160u &&
        R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5 && prm2.w>0 && prm4.w>.5 &&
        r3enabled(33554432u) && r3enabled(16777216u)) {
      uint f=asuint(r3d(false,r3texel(false,cF.su))),h=asuint(r3d(true,r3texel(true,cH.su)));
      uint mask=f|h;
      float2 uv;float z;
      [branch] if((mask&48u)==0u && (mask&12u)!=0u && ((h&15u)<15u || (f&8u)!=0u) &&
          r3toA(r3heldW(cH.su,cH.sz,false),uv,z) && all(min(uv,1.-uv)*sz2.xy>3.) &&
          min(uv.y,1.-uv.y)*sz2.y>rowsA+3. && r3compactSpark(true,cH.su,rowsB,cH.sz,.58)) {
        int2 p=r3texel(false,uv);
        float4 q=r3depthGather(false,p,r3inverseExtent(false));
        float3 live=r3plain(false,cF.su),level=r3sparkSignal(false,cF.su);
        bool clearRay=r3max4(q)*z<.85*aP.w && all((asuint(q)&48u)==0u);
        // A neighbor at the old range can veto a visibly empty ray.
        // Only retry a dark, clean footprint centered on the actual
        // projection. Never look through a nearer or marked blocker.
        // An adjacent stationary lamp has the same range. Require a
        // measurable change beyond quantization in the retained tap.
        float change=abs(r3max4(q)*z-aP.w);
        // A single code step at the glint threshold used to trigger
        // the full replacement. Keep the same surface tests but fade
        // through both color thresholds on partially lit samples.
        float confidence=smoothstep(.58,.62,glow.r);
        // Sky has no backing range. With an old or undated pair,
        // keep the original gather instead of trusting one corner.
        [branch] if(!clearRay && level.g<.27 && all((asuint(q)&48u)==0u) &&
            (cF.tz<1.e29 || ((r3owners()&8u)!=0u && skin[2].w>0 && skin[2].w<=34)) &&
            change>.0005*aP.w && change<.01*aP.w && cF.err<=.2 && cH.err<=.2 &&
            all(abs(cH.su-ud)*r3dsz(true)<.5)) {
          int2 center=int2(floor(r3gridUV(false,uv)+.5));
          float4 other=r3depthGather(false,center,r3inverseExtent(false));
          float brightness=max(level.g,r3sparkSignal(false,uv).g);
          confidence*=1.-smoothstep(.23,.27,brightness);
          clearRay=r3max4(other)*z<.80*aP.w && all((asuint(other)&48u)==0u) &&
                   brightness<.27;
        }
        [branch] if(clearRay && level.g<.50) {
          bool replace=r3sparkSignal(false,uv).g<.49;
          // The ray through an old spark may now see another bright
          // layer. Require separate stable depth support for that layer
          // and for the darker receiver in both images.
          [branch] if(!replace && cF.err<=.2 && cH.err<=.2 &&
              (f&12u)!=0u && (h&12u)!=0u && cF.sz>2.*cH.sz && cF.sz<500. &&
              r3min4(q)*cF.sz>1.25*aP.w && r3max4(q)<r3min4(q)*1.03 &&
              all((asuint(q)&12u)!=0u)) {
            int2 j=r3texel(false,cF.su),k=r3texel(true,cH.su);
            [branch] if(all(j>0) && all(j<r3dsz(false)-1) &&
                any(abs(j-p)>=2) && all(abs(cH.su-ud)*r3dsz(true)<.5)) {
              float4 liveZ=r3depthGather(false,j,r3inverseExtent(false));
              float4 oldZ=float4(r3d(true,k+int2(-1,-1)),r3d(true,k+int2(1,-1)),
                                r3d(true,k+int2(-1,1)),r3d(true,k+int2(1,1)));
              bool4 same=((asuint(oldZ)&48u)==0u) && abs(oldZ*cF.tz-bP.w)<.015*bP.w;
              replace=all((asuint(liveZ)&48u)==0u && abs(liveZ*cF.sz-aP.w)<.015*aP.w)
                       && dot(float4(same),1.)>=2.;
            }
          }
          [branch] if(replace) {
            float w=.84*confidence*smoothstep(.13,.40,glow.g-level.g);
            c=afwDecisionLerp(c,live,w,glow,level);
          }
        }
      }
    }
  }
  // Fade through thin coverage so the dim glow has no hard contour.
  [branch] if(cls==2 && skyHeld>0.) c=afwDecisionLerp(c,r3plain(true,cH.su),skyHeld);
  // When the old luminous core is gone, do not retain a hollow ring
  // of its glow. A mid-distance rim also needs a verified compact
  // core ahead of the same solid surface, a marked halo in each
  // image and an unobstructed fresh footprint. Preserve the original
  // sky and distant tests. They require marked haze, a clear fresh
  // footprint, and a brighter finite core immediately next to this
  // held pixel. Preserve the existing visibility and depth.
  [branch] if(cH.sz>4. && (cH.clearMask&65u)==64u) {
    bool rim=cH.sz<=16. && cls==2 && wb && abs(cH.tz-cF.tz)<.015*cH.tz &&
        r3enabled(16777216u) && (cF.clearMask&4u)!=0u;
    [branch] if((cF.clearMask&1u)!=0u && (rim || min(cF.sz,cH.sz)>16.) &&
        (cls==1 || (cls==2 && (skyHeld>0. || wb))) && cF.ok && cH.ok && !cF.fg && !cH.fg &&
        !layerOn && (which&6160u)==6160u && r3enabled(33554432u) &&
        prm2.w>0. && prm4.w>.5 && R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5 &&
        (!barsB || min(cH.su.y,1.-cH.su.y)*sz2.w>rowsB+3.)) {
      int2 p=r3texel(true,cH.su);
      uint f=asuint(r3d(false,r3texel(false,cF.su)))&63u,h=asuint(r3d(true,p))&63u;
      float3 raw=r3plain(false,cF.su);
      float3 fresh=r3sparkSignal(false,cF.su),glow=afwDecision(c);
      [branch] if(afwPQ() && all(c==r3plain(true,cH.su)))glow=r3sparkSignal(true,cH.su);
      [branch] if((rim?(glow.r>.38 && h>=8u && f>=2u && max(f,h)<16u):(glow.r>=.08 && min(f,h)>0u && max(f,h)<=12u)) &&
                  glow.r>fresh.r+.03 && all(p>0) && all(p<r3dsz(true)-1)) {
        // Prefer the original strong core over a marginal candidate that
        // happens to come first. Test visibility only once, on the chosen ray.
        int2 peak=p;
        float peakD=0.,threshold=max(.30,glow.r+r3sparkMargin(glow.r));
        [loop] for(int j=0;j<12;j++) {
          int2 step=int2((j&1)?1:-1,(j&2)?1:-1);
          int2 q=p+(j<4?step:j<8?((j&2)?int2(0,step.x):int2(step.x,0)):2*step);
          if(any(q<0) || any(q>=r3dsz(true)))continue;
          float d=r3d(true,q);
          [branch] if(d>bP.w/16. && d<bP.w && (!rim || d*cH.sz>1.20*bP.w)) {
            float v=r3sparkSignal(true,r3center(true,q)).r;
            if(v>threshold) {
              peakD=d;peak=q;threshold=v;
              if(v>glow.r+.03)break;
            }
          }
        }
        [branch] if(peakD>0.) {
          int2 q=peak;float d=peakD;
          // A lamp or static glint can make an identical footprint.
          // Prove that the measured old core has left this ray in the
          // other camera, allowing one depth texel for raster jitter.
          float2 u;float z;
          if(r3toA(r3heldW(r3center(true,q),bP.w/d,false),u,z) &&
             all(min(u,1.-u)*sz2.xy>3.) && (!barsA || min(u.y,1.-u.y)*sz2.y>rowsA+3.)) {
            int2 hub=r3texel(false,u);
            float2 e=r3inverseExtent(false);
            float4 a=max(r3depthGather(false,hub,e),r3depthGather(false,hub+int2(1,0),e));
            float4 b=max(r3depthGather(false,hub+int2(0,1),e),r3depthGather(false,hub+1,e));
            float nearest=r3max4(max(a,b));
            bool sky=cF.sz>=1e29 && cH.sz>=1e29 && nearest<=1e-7;
            // Over distant foliage and walls require a large change,
            // an unoccupied ray well beyond the old core and a dark
            // fresh footprint. A stationary lamp still has depth or light.
            bool distant=nearest*max(16.,1.25*z)<aP.w && fresh.r<.30;
            // Avoid moving the bright rim to the first lower-contrast
            // texel just outside the accepted core footprint.
            bool vacated=rim && nearest*1.2*z<aP.w && fresh.r<.56 &&
                r3compactSpark(true,r3center(true,q),rowsB,bP.w/d);
            if((rim?vacated:(sky || distant)) && r3sparkSignal(false,u).r<(rim?.56:.30))
              c=afwDecisionLerp(c,raw,sky?1.:smoothstep(.03,.10,glow.r-fresh.r),glow,fresh);
          }
        }
      }
    }
  }
  [branch] if(cls==2 && flash>0.) {
    float3 raw=r3plain(false,cF.su);
    float3 recent=afwDecision(raw),glow=afwDecision(c);
    const float3 y=float3(54.,183.,19.)/256.;
    float dark=dot(recent,y),lit=dot(glow,y);
    float w=flash*(1.-smoothstep(.125,.1875,dark))*(1.-smoothstep(.375,.625,lit))*smoothstep(0.,.075,lit-dark);
    // The distant flash curve above is unchanged at and beyond 20 m.
    // For isolated haze preserve bright cores, cap all three channels
    // with one weight and retain the selected depth.
    if(min(cH.sz,cF.sz)<20.) {
      float3 gap=abs(glow-recent);
      float strength=flash*(1.-smoothstep(.22,.35,dark))*(1.-smoothstep(.55,.75,lit))*smoothstep(.07,.24,lit-dark);
      w=min(strength,.125/max(.125,max(gap.x,max(gap.y,gap.z))));
    }
    c=afwDecisionLerp(c,raw,w,glow,recent);
  }
#if defined(AFW_R3_SDR_COMMON) && defined(AFW_R3_UPRIGHT) && defined(AFW_R3_STILL) && defined(AFW_R3_NO_BLADE)
  // Sky recovery needs a missing fresh candidate. Surface detail
  // needs a valid one beyond the actor range. Both use held world.
  [branch] if(cls==1 && (!cF.ok || cF.sz>=1.8)) {
#endif
  // Recover a subpixel moving core over sky. Keep the resolved depth.
  [branch] if(cls==1 && !layerOn && !cF.ok && !cF.fg && cH.tz>=1e29 && cF.tz>28. && cF.tz<1e29 && cF.err<2. &&
      (which&6160u)==6160u && R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5 && r3enabled(33554432u) && prm2.w>0 && prm4.w>.5 &&
      all(cF.su>=0) && all(cF.su<1)) {
    [branch] if((asuint(r3d(false,r3texel(false,cF.su)))&63u)==31u)
      c=r3plain(false,cF.su);
  }
  bool ordinary=(cF.clearMask&514u)!=0u && (cH.clearMask&514u)!=0u;
  bool moderate=!ordinary && (cF.clearMask&cH.clearMask&8192u)!=0u &&
      cF.err==0. && cH.err==0. && cH.ok && !cH.fg && min(cH.sz,cF.sz)>8.;
  [branch] if(cls==1 && !layerOn && !fringe && cH.sz>1.80 && cH.sz<1e29 &&
              cF.ok && !cF.fg && cF.sz>1.80 && abs(cH.tz-cF.tz)<.015*cH.tz &&
              (which&6144u)==6144u && prm2.w>0 && R3_HELD_MOTION>.5 &&
              clearMask && (cH.clearMask&8u)==0u && (cF.clearMask&cH.clearMask&1u)!=0u &&
              (ordinary || moderate) &&
              // Both finite rays must border sky. A lone gap can be a depth discontinuity.
              // Require exact finite rays with weak coverage and no hero
              // or movement mark in either ring before reusing its phase.
              ((cF.clearMask&cH.clearMask&4u)!=0u ||
               (((cF.clearMask|cH.clearMask)&4u)==0u && (cF.clearMask&cH.clearMask&512u)!=0u &&
                min(cF.sz,cH.sz)>8. &&
                cF.err==0. && cH.err==0.)))
    c=r3surfaceDetail(wu,float2(cw,ch),c,ud,(cF.clearMask&cH.clearMask&2u)!=0u,
        (cF.clearMask&cH.clearMask&4u)!=0u ? float2(-1.,-1.) : cF.su,
        (cF.clearMask&cH.clearMask&4u)!=0u && cF.err==0. && cH.err==0. ? cF.su : float2(-1.,-1.),moderate,min(cH.sz,cF.sz));
#if defined(AFW_R3_SDR_COMMON) && defined(AFW_R3_UPRIGHT) && defined(AFW_R3_STILL) && defined(AFW_R3_NO_BLADE)
    // Keep the fringe and blade paths eligible for later corrections.
    if(!fringe && !activeBlade) {
      if(smp)InterlockedAdd(CNT[9],1u);
      return po(afwDisplay(c),tz<1e29?saturate(dP.w/tz):0.0);
    }
  }
#endif
#if defined(AFW_R3_SDR_COMMON) && defined(AFW_R3_UPRIGHT) && defined(AFW_R3_STILL) && !defined(AFW_R3_NO_BLADE)
  // With stationary hands, a held world ray outside the actor
  // checks has reached its final color. Keep the class counter.
  [branch] if(cls==1 && !fringe && (!cF.ok || cF.sz>=1.8) &&
              (!activeBlade || r3state()==-1)) {
    if(smp)InterlockedAdd(CNT[9],1u);
    return po(afwDisplay(c),tz<1e29?saturate(dP.w/tz):0.0);
  }
#endif
  // Low-velocity opaque actors can move a whole output pixel over two
  // eye ticks without reaching the full moving-world rejection threshold.
  // Keep held visibility and depth. Use only color at an agreed surface.
#ifdef AFW_R3_DEFAULT
  [branch] if(prm3.z>1.5 && cls==1 && !layerOn && cF.ok && !cF.fg &&
#else
  bool sceneHint=prm3.z==3 && (which&6144u)==0u && r3gm()==0u;
  [branch] if((prm3.z==2 || sceneHint) && cls==1 && !layerOn && cF.ok && !cF.fg &&
#endif
             cF.sz>.60 && cF.sz<1.8 && cF.tz>.68 && cF.tz<1.65 && abs(cH.tz-cF.tz)<.01*cF.tz+.004 &&
#ifdef AFW_R3_DEFAULT
             r3enabled(16777216u) && (which&6144u)==6144u && R3_HELD_MOTION>.5 &&
             prm2.w>0 && ((cF.clearMask&cH.clearMask&3u)|(cH.clearMask&8u))==3u) {
#else
             r3enabled(16777216u) && R3_HELD_MOTION>.5 && prm2.w>0 &&
             (sceneHint ? (cF.clearMask&cH.clearMask&18u)==18u :
                          (which&6144u)==6144u && ((cF.clearMask&cH.clearMask&3u)|(cH.clearMask&8u))==3u)) {
#endif
    float first=r3d(false,r3texel(false,cF.su)),held=r3d(true,r3texel(true,cH.su));
    // Check the actual two texels. A seed may have crossed a silhouette.
    // Do not interpret depth precision outside the band marked this frame.
    [branch]if(first*1.8>aP.w && first*.6<aP.w &&
               abs(first*cF.sz-aP.w)<.005*aP.w && abs(held*cH.sz-bP.w)<.005*bP.w &&
#ifndef AFW_R3_DEFAULT
               (sceneHint ? (asuint(first)&63u)==32u && (asuint(held)&31u)==0u :
                            (asuint(first)&127u)==64u && (asuint(held)&63u)==0u)) {
#else
               (asuint(first)&127u)==64u && (asuint(held)&63u)==0u) {
#endif
      // On patterned armor a row can fall just short of the full movement
      // marker. Reduce the jump to the next row only if both eyes already
      // confirmed slow motion at the same surface. Use the same display contrast for either signal.
      float3 now=r3plain(false,cF.su);
      bool both=prm3.z==2 && (which&6144u)==6144u && (asuint(held)&64u)!=0u &&
                held*1.8>bP.w && held*.6<bP.w;
      float3 prior=afwDecision(c),current=afwDecision(now);
      float contrast=saturate((dot(abs(current-prior),float3(1,1,1))-.072)*(32.0/3.0));
      c=afwDecisionLerp(c,now,.46+(both ? .20*contrast : 0),prior,current);
    }
  }
  bool steelDone=false;
  [branch] if((r3owners()&8u)!=0u && cF.ok && cF.sz<=1.65 && (cls<=2)) {
    // A few pixels of attachment motion can fall below the movement
    // marker. Retain held visibility and only adjust UV at matching depth.
    bool trackedStill=cls==1 && !cF.fg && cH.ok &&
        abs(cF.tz-cH.tz)<.006*min(cF.tz,cH.tz)+.0006;
    float2 litUV; float strength,sleeveTurn; int wrist; bool coat;
    [branch] if(activeBlade && r3state()==-1 && ((cls==0 && !stale) || (cls==2 && stale))) {
      [branch] if(r3gripContact(cF,cH,ud,cls==0,c,strength)) {
        float3 own=r3plain(true,cH.su);
        if(cls==2)own=afwDecisionLerp(c,own,strength,afwDecision(c),afwDecision(own));
        return po(afwDisplay(own),saturate(dP.w/(cls==0?cH.tz:tz)));
      }
    }
    [branch]if((cls!=1 || trackedStill) && r3light(cF,trackedStill,
        cls==0 && !stale && cH.ok && cH.fg && cH.err<=.35 &&
        abs(cH.tz-cF.tz)<.0035*cF.tz+.00035,litUV,strength,sleeveTurn,wrist,coat,cls==0 && !stale,
        activeBlade && tryFinger && skin[18].w==1 && skin[2].w<=24 &&
        cH.err<.10 && cH.sz>.11 && cH.sz<.25 ? cH.su:float2(-1,-1),activeBlade,ud)) {
      float3 carried=r3steelColor(litUV,c,cF);

      // A rotating outer sleeve can shift bright ridges even when
      // both depths agree. Limit the old highlight on strong contrast.
      [branch] if(cls==0 && (sleeveTurn!=0 || coat)) {
        // Match all four sleeve probes in the same display color space.
        float3 now=afwDecision(c),prior=afwDecision(carried);
        float3 luma=float3(54,183,19)/256.;
        float nowY=dot(now,luma),heldY=dot(prior,luma),span=abs(heldY-nowY);
#if defined(AFW_R3_UPRIGHT) && !defined(AFW_R3_STILL) && !defined(AFW_R3_NO_BLADE)
        if(sleeveTurn==-1)strength*=smoothstep(10./255.,26./255.,nowY-heldY);
        if(sleeveTurn==-2) {
          strength*=smoothstep(8./255.,24./255.,span);
          // A dim fresh sample can be a new shadow. Fade out history there.
          if(cF.err>1.45)strength*=smoothstep(64./255.,96./255.,nowY);
        }
#else
        if(sleeveTurn<0)strength*=smoothstep(10./255.,26./255.,nowY-heldY);
#endif
        [branch] if(coat)strength*=r3coatGain(cF,now,prior);
        [branch] if(sleeveTurn>0) {
          strength*=1.-.20*sleeveTurn*smoothstep(8./255.,24./255.,span)*
            smoothstep(.28,.61,span/(max(nowY,heldY)+5./255.));
          strength*=1.-sleeveTurn*r3sleeveSlip(cF,litUV,now,prior,wrist);
        }
        c=afwDecisionLerp(c,carried,strength,now,prior);
      } else c=lerp(c,carried,strength);
      steelDone=true;
      if(smp)InterlockedAdd(CNT[23],1u);
    }
#if defined(AFW_R3_SDR_COMMON) && !defined(AFW_R3_NO_BLADE) && (!defined(AFW_R3_UPRIGHT) || defined(AFW_R3_STILL))
    // Class 0 is the only consumer of plate, armor and sleeve repairs.
    else [branch] if(cls==0) {
#if defined(AFW_R3_SDR_COMMON) && defined(AFW_R3_UPRIGHT) && !defined(AFW_R3_NO_BLADE) && defined(AFW_R3_STILL)
      // The plate and non-quiet armor paths both reject an out-of-date pose.
      bool used=false;
      [branch] if(!(skin[2].w<=0 || skin[2].w>34)) {
        if(!stale && r3stillPlate(cF,cH,ud)) {
          c=r3plain(true,cH.su);
          if(smp)InterlockedAdd(CNT[23],1u);
          used=true;
        }
        else if(r3armorRay(ud,cF,cH,false,litUV,strength)) {
          c=lerp(c,r3plain(true,litUV),strength);
          if(smp)InterlockedAdd(CNT[23],1u);
          used=true;
        }
      }
      if(!used && cH.ok && r3state()==-1 &&
#else
      if(!stale && r3stillPlate(cF,cH,ud)) {
        c=r3plain(true,cH.su);
        if(smp)InterlockedAdd(CNT[23],1u);
      }
      else if(r3armorRay(ud,cF,cH,false,litUV,strength)) {
        c=lerp(c,r3plain(true,litUV),strength);
        if(smp)InterlockedAdd(CNT[23],1u);
      }
      else if(cH.ok && r3state()==-1 &&
#endif
              (cH.fg?(cF.err<=.20 && cH.tz>cF.tz+.010 && cH.tz<cF.tz+.023):cH.tz>1.8)) {
        c=r3sleeveRim(cF,cH,ud,c);
      }
    } else [branch] if(cls==2) {
      if(stale && r3wrapColor(cF,cH,tz)) {
        c=r3plain(true,cH.su);
        if(smp)InterlockedAdd(CNT[23],1u);
      }
      else if(activeBlade && !stale && !cF.fg && cH.ok && !cH.fg &&
              r3state()==-1 && cF.tz<1.15 &&
              ((cF.err<=.20 && cH.err<=.20 && cF.tz>.40 && cH.tz>1.8) ||
               (freshNearer && !effectOwn && !fringe && cF.err<=.9 && cH.err<=.4 &&
                cF.tz>.18 && cH.tz<1.04*cF.tz)))
        c=r3heldSteelRim(cF,cH,ud,c);
    }
#else
    else if(cls==0 && !stale && r3stillPlate(cF,cH,ud)) {
      c=r3plain(true,cH.su);
      if(smp)InterlockedAdd(CNT[23],1u);
    }
    else if(cls==2 && stale && r3wrapColor(cF,cH,tz)) {
      c=r3plain(true,cH.su);
      if(smp)InterlockedAdd(CNT[23],1u);
    }
    else if(cls==2 && !activeBlade && stale && !fringe && !effectOwn) {
      // Keep the color update inside the eligibility branch.
      [branch] if(r3seatedColor(cF,cH,tz,c)) {
        if(smp)InterlockedAdd(CNT[23],1u);
      }
    }
    else if(cls==2 && activeBlade && !stale && !cF.fg && cH.ok && !cH.fg &&
            r3state()==-1 && cF.tz<1.15 &&
            ((cF.err<=.20 && cH.err<=.20 && cF.tz>.40 && cH.tz>1.8) ||
             (freshNearer && !effectOwn && !fringe && cF.err<=.9 && cH.err<=.4 &&
              cF.tz>.18 && cH.tz<1.04*cF.tz)))
      c=r3heldSteelRim(cF,cH,ud,c);
    else if(cls==0 && r3armorRay(ud,cF,cH,false,litUV,strength)) {
      c=lerp(c,r3plain(true,litUV),strength);
      if(smp)InterlockedAdd(CNT[23],1u);
    }
    else if(cls==0 && cH.ok && r3state()==-1 &&
            (cH.fg?(cF.err<=.20 && cH.tz>cF.tz+.010 && cH.tz<cF.tz+.023):cH.tz>1.8)) {
      c=r3sleeveRim(cF,cH,ud,c);
    }
#endif
  }
  [branch] if(cls==2 && activeBlade && r3state()==-1 && cF.ok && !cF.fg && cH.ok && !cH.fg &&
              cF.tz>.30 && cF.tz<1.15 && cF.err<=1.45 && cH.err<=.20 &&
              ((!stale && cH.tz>1.8) || abs(cF.tz-cH.tz)<.05*cF.tz+.005))
    c=r3steelRange(cF,cH,ud,c);
  [branch] if(activeBlade && r3state()!=-1 && !cF.fg && !steelDone && (cls==1 || cls==2 || cls==5)) {
    bool missing=stale && cH.ok && !cH.fg && cH.err<=.35 && cH.tz>.20 && cH.tz<1.2 &&
       tz>1.8 && !barsA && !barsB && (cls==5 || (cF.ok && cF.tz>1.8));
    float3 travel=skin[10].xyz-skin[11].xyz;
    bool search=dot(travel,travel)>.005*.005 && !cH.fg && !barsA && !barsB && tz>1.8 && (!cH.ok || cH.tz>1.8) && (!cF.ok || cF.tz>1.8);
    missing=missing || search;
    bool colorOnly=cls==2 && cF.ok && cF.sz<=1.65 && cF.err<2.1 && cF.tz>.20 && cF.tz<1.2;
    float2 coord;float z,weight;
#if (defined(AFW_R3_UPRIGHT) || defined(AFW_R3_SDR_COMMON)) && !defined(AFW_R3_STILL) && !defined(AFW_R3_NO_BLADE)
    // HLSL 2016 can evaluate both sides of &&. Keep the guide reads
    // inside the cases that can actually use the returned steel sample.
    [branch] if(missing || colorOnly)
    [branch] if(r3slideSteel(cF,cH,ud,missing,search,cls==5 && !localFill && !reveal,coord,z,weight)) {
#else
    [branch] if((missing || colorOnly) && r3slideSteel(cF,cH,ud,missing,search,cls==5 && !localFill && !reveal,coord,z,weight)) {
#endif
      float3 own=r3plain(true,coord);
      c=missing?own:lerp(c,own,weight);
      tz=missing?z:tz;
    }
  }
#if !defined(AFW_R3_STILL) && !defined(AFW_R3_NO_BLADE)
  // A displaced world hit can leave a one-pixel break on a moving
  // facet even when the old ray is classed as valid. Retry when its
  // error exceeds the minimum blade displacement and the current
  // ray is exact. Keep measured near depth on either side.
  [branch] if(activeBlade && r3state()!=-1 && !barsA && !barsB)
  [branch] if(!cF.fg && !steelDone && !cH.fg) {
#if defined(AFW_R3_SDR_COMMON)
    // Before any guide read, reject rays outside the swept blade radius.
    float3 sweepDir=rotR(dR0,dR1,dR2,ray(dT,ud));
    float3 sweepBase=skin[10].xyz-dP.xyz,sweepAxis=skin[18].xyz-skin[10].xyz;
    float3 sweepNormal=cross(sweepDir,sweepAxis);
    float sweepScale=dot(sweepNormal,sweepNormal),sweepSide=dot(sweepNormal,sweepBase);
    [branch] if(!(sweepScale<.012 || sweepSide*sweepSide>.032*.032*sweepScale)) {
#endif
      bool primary=((cls==1 || cls==2) && !stale && cF.ok && cF.err<=.2 && cH.ok && cH.tz>1.8 && cH.err>1.5) ||
        (cls==2 && cF.ok && ((!cH.ok && cH.err>1.) || (stale && cH.ok && cH.tz>.31))) ||
        (!cF.ok && cF.err>3. && cF.tz>1.8 &&
         ((cls==6 && !cH.ok && cH.err>1. && cH.tz>1.8 && tz>1.8) ||
          (cls==1 && cH.ok && cH.err<=.2 && tz>.35 && tz<1.2)));
      bool extended=!primary && ((!cF.ok && cF.err>.75 && (cls==5 || cls==6 || cls==1)) ||
          (cls==6 && !cH.ok && cH.err>1. && cF.tz>1.8 && tz>1.8));
      bool far=(extended || cF.tz>1.8) && tz>1.8;
      bool blind=far && !cH.ok;
      float limit=far?(cH.ok?cH.tz:tz):((extended || cls==1)?tz:cF.tz);
      bool measured=primary && far;
      [branch] if(primary && cls==1 && !far)measured=(asuint(r3d(true,r3texel(true,cH.su)))&48u)==16u;
      [branch] if(primary && !measured && cF.tz>.35 && cF.tz<1.2 && cF.err<2.5) {
        uint mark=asuint(r3d(false,r3texel(false,cF.su)));
        measured=(mark&(cH.ok?48u:56u))==16u;
        extended=!measured && (mark&48u)==16u;
      }
      float3 ownColor;float z;
      [branch] if(measured || extended)
      [branch] if(r3sweepSteel(ud,c,far,blind,cF.tz>=1.e5,limit,extended,ownColor,z)) {
        c=ownColor;
        if(far)tz=z;
      }
#if defined(AFW_R3_SDR_COMMON)
    }
#endif
  }
#endif
#ifndef AFW_R3_DEFAULT
  [branch] if(hprm.y<0 && !layerOn && cls==0 && cF.ok && cF.fg && cF.err<=.35 &&
       cF.tz>4. && cF.tz<16. && (which&6144u)==6144u && r3enabled(16777216u) &&
       prm2.w>0 && R3_FRESH_MOTION>.5 && R3_HELD_MOTION>.5 && !afwHeldBar(ud.y)) {
    [branch] if(r3stillActor(false,cF.su,cF.sz) && r3stillActor(true,ud,cF.tz)) {
      c=r3plain(true,ud);
      if(smp)InterlockedAdd(CNT[23],1u);
    }
  }
#endif
  [branch] if((r3owners()&8u)!=0u && cls==4 && r3state()==-1 && cF.ok && cF.fg) {
    float2 corrected;float weight;
    [branch] if(r3armorRay(ud,cF,cH,true,corrected,weight)) {
      c=r3armorColor(cF.su,cH.su,corrected,c,r3plain(true,corrected));
      if(smp)InterlockedAdd(CNT[23],1u);
    }
#if !defined(AFW_R3_UNGRIPPED) && (!defined(AFW_R3_UPRIGHT) || defined(AFW_R3_STILL))
    else if(!stale && r3quietSleeve(ud,cF,cH,corrected,weight)) {
      float3 lit=r3plain(true,corrected),a=afwDecision(c),b=afwDecision(lit);
      float3 channel=abs(b-a);
      [branch] if(afwPQ())channel=max(channel,abs(lit-c));
      float peak=max(channel.r,max(channel.g,channel.b));
      float amount=weight*((4./255.)/max(4./255.,peak));
      float3 y=float3(54,183,19)*(255./256.);
      float before=dot(a-afwDecision(r3plain(false,cF.su)),y);
      float after=before+dot((b-a)*amount,y);
      amount*=smoothstep(-.8,.8,abs(before)-abs(after));
      float3 mixed=afwDecisionLerp(c,lit,amount,a,b);
      // A clipped endpoint can hide a large change inside the PQ blend.
      // Keep the original if either raw or display space exceeds the cap.
      [branch] if(afwPQ()) {
        float3 diff=max(abs(mixed-c),abs(afwDecision(mixed)-a));
        if(!all(diff<=(4./255.)))mixed=c;
      }
      c=mixed;
      if(smp)InterlockedAdd(CNT[23],1u);
    }
#endif
  }
  [branch]if((r3owners()&8u)!=0u && r3nativePose()==1 && tz>.8){
    fringe=r3nativeFringe(ud,cF,bodyUV,bodyZ,bodyFg);
  }
  [branch] if(fringe && ((bodyZ>.8 && (tz>.8 || cls==5)) ||
     (bodyZ<.26 && cls==0 && abs(tz-bodyZ)<.036))) {
    c=r3plain(true,bodyUV);
    if(cls==7 && tz>=1e29)tz=bodyZ;
    cls=bodyFg?4:1;
  }
  // A bounded last resort (even infinity), bracket, gap or fringe wins.
  [branch]if(checkSheet && ((cls==7 && tz>=1e29) || cls==5)) {
    float2 uv;float z;
    float3 col;
    [branch]if(noSource && r3nearGap(ud,uv,z)) {
      c=r3plain(true,uv);tz=z;cls=4;
    } else [branch] if(r3enabled(16777216u) && r3clippedSheet(ud,cH.ok,cls==5,col,z)) {
      c=col;tz=z;cls=4;
    }
  }
#if defined(AFW_R3_NO_QUIET) && !defined(AFW_R3_UNGRIPPED) && !defined(AFW_R3_STILL) && !defined(AFW_R3_NO_BLADE)
  // Preserve every accepted near hit, especially hands and sleeves.
  [branch] if(gripMotion.w>0) {
    [branch] if(activeBlade && tz>.35 && (cls==1 || cls==2 || cls==5 || cls==6) &&
                all(ud>=gripBounds.xy && ud<=gripBounds.zw)) {
      float2 uv;float z;
      [branch] if(r3slideGrip(ud,cF,cH,stale,cls,tz,uv,z)) {
        c=r3plain(true,uv);tz=z;cls=1;
      }
    }
  }
#endif
#if !defined(AFW_R3_STILL)
  // Neither solve has a valid sample. The previous eye can improve a
  // row fill along a translating cuff without changing fallback depth.
  [branch] if((cls==5 || cls==6) && !stale && !localFill && !reveal && !fringe && !noSource &&
       !layerOn && r3owners()==12u && r3gm()==3u && r3state()!=-1 && (which&6144u)==6144u &&
       R3_HELD_MOTION>.5 && R3_FRESH_MOTION>.5 && r3enabled(16777216u) && prm2.w>0 &&
       !barsA && !barsB) {
    c=r3movingCuff(cF,cH,ud,tz,c);
  }
  // The still-hand variant has no moving-hand repair. Preserve its
  // zero extra projection cost. Check that same state on general PSOs.
  // A shallow view can lose part of a mounted hilt. Require both
  // rasters and an old marked center at the same pixel. Fade the
  // partial coverage to zero as those measured surfaces separate.
  // Keep the rim fractional. Fully measured interiors can use depth.
  [branch] if(r3state()!=-1 && cls==2 && stale && R3_HILT_MARK==1 && cH.ok && !cH.fg &&
              cH.tz>.13 && cH.tz<.70 && tz>cH.tz+.247 && tz<1e29) {
    float2 uv;float measured;
    [branch] if(r3lowHilt(ud,cF,cH,uv,measured) && tz>measured+.25) {
      float3 old=r3plain(true,uv),now=afwDecision(c),prior=afwDecision(old),delta=abs(prior-now);
      float weight=.25*saturate((.003-abs(measured-cH.tz))/.0015);
      // One weight caps the largest channel change to 6 codes.
      float span=max(6./255.,max(delta.x,max(delta.y,delta.z)));
      [branch] if(r3solidHilt(ud,uv,measured)) {
        c=old;tz=measured;cls=1;
      } else {
        float3 drift=skin[11].xyz-skin[10].xyz;
        if(dot(drift,drift)>=2.25e-6)c=afwDecisionLerp(c,old,min(weight,(6./255.)/span),now,prior);
      }
    }
  }
#endif
  if ((((int)(prm.y + 0.5)) & 1) != 0) { float3 tc[8] = { float3(0, 0.8, 0), float3(0.5, 0.5, 0.5), float3(0.1, 0.3, 1), float3(1, 0.1, 0.1), float3(1, 1, 0), float3(1, 0, 1), float3(0, 1, 1), float3(0, 0, 0) }; if (cls != 1) c = lerp(c, tc[cls], 0.5); }   // the tint (guide 14.2): green F hands, none H world, blue F world, red H fallback, yellow H hands unseen, magenta fill, cyan near-miss, black none
  // Reject an unsupported highlight on a moving surface. The prior
  // eye can veto a change but cannot contribute color or visibility.
  [branch] if(cls==2 && stale && !layerOn && !fringe && !effectOwn &&
      cF.ok && cH.ok && !cH.fg && !cF.fg && cF.err<=.20 && cH.err<=.40 &&
      cF.tz>1.15 && cF.tz<4. && abs(cF.tz-cH.tz)<.016*cF.tz+.003 &&
      (cF.clearMask&cH.clearMask&1u)!=0u && (which&6144u)==6144u && prm2.w>0) {
    int2 fg=r3texel(false,cF.su);
    uint mt=asuint(r3d(false,fg))&63u;
    [branch] if(mt==17u && (asuint(r3d(true,r3texel(true,cH.su)))&63u)==17u &&
                all(fg>0) && all(fg<r3dsz(false)-1)) {
      float4 z4=float4(r3d(false,fg-int2(1,0)),r3d(false,fg+int2(1,0)),
                       r3d(false,fg-int2(0,1)),r3d(false,fg+int2(0,1)));
      [branch] if(all((asuint(z4)&63u)==17u) && all(abs(z4*cF.sz-aP.w)<.01*aP.w)) {
        const float3 lum=float3(54,183,19)/256.;
        float2 diff=1./sz.xy;
        float3 avg=.25*(r3plain(false,cF.su+float2(diff.x,0))+
            r3plain(false,cF.su-float2(diff.x,0))+r3plain(false,cF.su+float2(0,diff.y))+
            r3plain(false,cF.su-float2(0,diff.y)));
        float3 now=afwDecision(c),local=afwDecision(avg);
        float3 dx=local-now;
        float guide=dot(afwDecision(r3plain(true,cH.su))-now,lum);
        float a=dot(dx,lum);
        float span=max(abs(dx.r),max(abs(dx.g),abs(dx.b)));
        float w=min(.1875*saturate(guide*a/max(1.e-7,a*a)),(3.5/255.)/max(.00001,span));
        c=afwDecisionLerp(c,avg,w,now,local);
      }
    }
  }
  if (smp) InterlockedAdd(CNT[8u + (uint)cls], 1u);   // the beat line: 1 pixel in 256 per class
  if (smp && cls == 7 && !(cF.have && cF.err<R3_NEARMISS && (!cF.fg || r3enabled(2097152u)) && !(layerOn && cF.fg)) && !(cH.have && cH.err<R3_NEARMISS && !stale && (!cH.fg || r3enabled(2097152u)) && !(layerOn && cH.fg))) InterlockedAdd(CNT[21], 1u);   // 0.18.60 audit 2317 note 9: class 7 with no candidate at all (black) apart from the last resort
  if (((uint)(pos.x) & 15u) == 0u && ((uint)(pos.y) & 15u) == 0u && cls != 1 && cls != 0 && cH.have && !cH.fg) InterlockedAdd(CNT[!cH.ok ? 16u : stale ? 17u : 18u], 1u);   // 0.18.56 audit 2119 note 8: why the held world was not taken (none within tolerance / stale / the fresh one nearer)
  return po(afwDisplay(c), tz < 1e29 ? saturate(dP.w / tz) : 0.0); }

// Only the extra projection margin beyond the active lens and late-motion
// reserve uses this shader. Both full-resolution targets must receive a
// valid sample. Reuse the usual depth seeds, grid phase, HDR conversion,
// and matte rules. A second full-resolution resolve still runs to the
// guarded boundary and never reads this result.
PO ps3Guard(float4 pos : SV_Position) {
  float2 ud=pos.xy/sz.xy;
  int2 px=int2(pos.xy);
  if(afwBar(ud.y,dR0.w,sz2.y)) return po(afwDisplay(r3plain(false,ud)),0.0);
  [unroll]for(int i=0;i<2;i++){
    bool b=i==0;
    R3Ray r=r3ray(b,ud);
    float4 seed=r3seed(b,px/2);
    float n=b?bP.w:aP.w;
    float2 at=seed.w>=1?seed.xy:ud;
    [unroll]for(int j=0;j<2;j++){
      int2 st=r3texel(b,at);
      float d=r3d(b,st);
      float2 next=r.inf+r.scale*(d/n);
      float tz=d>1.e-7?(-n/d-r.o.z)/r.dir.z:1.e30;
      if((!b || (asuint(d)&63u)==0u) && tz>.01 && r.dir.z<-.00001 && all(next>=0)&&all(next<1)&&
         all(st==r3texel(b,next)) && !(b?afwHeldBar(next.y):afwBar(next.y,dR0.w,sz2.y)))
        return po(afwDisplay(r3plain(b,next)),tz<1.e29?saturate(dP.w/tz):0.);
      at=saturate(next);
    }
  }
  // Fall back to a single coarser solved source ray in a gap.
  [unroll]for(int k=0;k<2;k++){
    bool b=k==1;
    float4 s=r3seed(b,px/2);
    if(s.w>=1 && all(s.xy>=0) && all(s.xy<1) && s.z>.01 && !(b?afwHeldBar(s.y):afwBar(s.y,dR0.w,sz2.y)))
      return po(afwDisplay(r3plain(b,s.xy)),s.z<1e29?saturate(dP.w/s.z):0.);
  }
  return po(afwDisplay(r3plain(false,ud)),0.0);
}
#ifdef AFW_R3_SDR_COMMON
#undef AFW_R3_SDR_COMMON
#endif
#undef R3_FRESH_MOTION
#undef R3_HELD_MOTION
)HLSL"

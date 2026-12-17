// N-AFW-2 resolve 3 (afw_resolve 3): the guide's seed maps + decision ladder - HLSL, appended to xrafw.h kSrc. CPU mirror: afwseed.h (keep in step).
// Seed pass (seedvs / seedps): one source's depth as a mesh (a vertex every 2 depth texels, two triangles per cell, one row per instance) forward into a
// half-size map; the depth test (LESS) on the key (fg in the near half); out: source uv, target distance, flags (1 ok, 2 sheet, 4 fg).
// which bit 13: the source (0 = A, DA / a camera; 1 = B, DS / b camera); bits 11 / 12: A / B carry the drawn hero mask (bit 5), else the 0.6 m band.
// Compose (ps3): per pixel the two seeds refined, the edge rescue, the ladder; a pixel where the splat map holds the hero layer is resolve 1's.
R"HLSL(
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
uint r3gm() { return R3_LAYER ? 0u : (uint)(hR1.w + 0.5); }
float3 r3qrot(float4 q, float3 v) { float3 t = 2.0 * cross(q.xyz, v); return v + q.w * t + cross(q.xyz, t); }
float3 r3grip(float3 w) { uint m = r3gm(); if (m == 0u) return w; float d0 = (m & 1u) != 0u ? length(w - hR0.xyz) : 1e30; float d1 = (m & 2u) != 0u ? length(w - hT.xyz) : 1e30;
  if (d0 <= d1) return d0 <= hR0.w ? hR1.xyz + r3qrot(hP, w - hR0.xyz) : w; return d1 <= hR0.w ? hprm2.xyz + r3qrot(hR2, w - hT.xyz) : w; }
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
  bool nn=((uint)hprm2.w&8u)!=0u && !R3_LAYER && skin[5].w==1 && skin[10].w>0 && !b && z<.42;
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
struct C3 { bool have, ok, fg, rimMotion; uint clearMask; float2 su, colorUV; float tz, err, sz; };
C3 r3refine(bool b, float2 t, float2 s0, float tol, R3Ray r) {
  C3 c; c.rimMotion=false;c.clearMask=0u; c.have=false; c.ok=false; c.fg=false;
  c.su=c.colorUV=float2(0,0); c.tz=1e30; c.err=1e9; c.sz=1e30;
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
        c.have=true;c.ok=true;c.fg=fg;c.su=c.colorUV=uv;
        c.tz=z<1e29?dist:1e30;c.sz=z;c.err=0;
        return c;
      }
      if(i<R3_REFINE) {s=saturate(uv);continue;}
    }
    float2 m;float tz;if(!r3map(b,s,z,fg,m,tz))return c;
    float2 e=(t-m)*sz.xy;c.have=true;c.fg=fg;c.tz=tz;c.sz=z;
    c.su=c.colorUV=s;c.err=length(e);c.ok=c.err<=tol;
    if(i==R3_REFINE || (tprm3.w>0.0 && c.err<=tprm3.w))break;
    s=saturate(s+(t-m));
  }
  return c;
}
float4 r3seed(bool b, int2 q) { int2 sw = int2(sz.xy) / 2; q = clamp(q, int2(0, 0), sw - 1); return b ? SB3.Load(int3(q, 0)) : SA3.Load(int3(q, 0)); }
bool r3thinWorld(bool b,int2 p,float z) {
  int2 offsets[4]={int2(-1,0),int2(1,0),int2(0,-1),int2(0,1)};
  bool far[4];
  bool hero=b?(which&4096u)!=0u:(which&2048u)!=0u;
  [unroll]for(int i=0;i<4;i++) {
    float d=r3d(b,p+offsets[i]);float nz=d>1e-7?(b?bP.w:aP.w)/d:1e30;
    bool fg=hero?(asuint(d)&32u)!=0u:nz<R3_BAND;
    far[i]=!fg && nz>z*1.05+0.01;
  }
  return (far[0]&&far[1])||(far[2]&&far[3]);
}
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
      [unroll] for(int gy=0;gy<3;gy++) [unroll] for(int gx=0;gx<3;gx++) {
        float4 d=r3depthGather(b,center+int2(-1+gx*2,-1+gy*2),inverseExtent);
        marks|=asuint(d);nearest=max(nearest,r3max4(d));
        farthest=min(farthest,r3min4(d));
      }
      c.rimMotion=b && (asuint(nearest)&48u)==16u && nearest>bP.w*.25 &&
         ((marks.x|marks.y|marks.z|marks.w)&(prm2.w>0?47u:32u))==0;
      uint bits=marks.x|marks.y|marks.z|marks.w;
      c.clearMask=((bits&32u)==0u && nearest<=max((b?bP.w:aP.w)/c.sz*1.15,1e-7)?1u:0u) |
         (farthest>1e-7 && (bits&15u)==0u?2u:0u) | (farthest>1e-7 && (bits&16u)==0u?4u:0u);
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
      // Keep coverage when both settled grips agree, or outside all
      // held-item range with no grips. In either case require even
      // the nearest sample of this 6x6 footprint shifts < half a pixel
      // relative to this ray. No extra texture reads or visibility changes.
      [branch] if(b && !R3_LAYER && (which&6144u)==6144u &&
                  tprm2.w>.5 && prm3.z>.5 && (bits&48u)==32u && c.err==0 && direction.z<-1.e-5) {
        float3 l=hR1.xyz-hR0.xyz, rgt=hprm2.xyz-hT.xyz;
        float2 shift=r.scale*sz.xy*(nearest/bP.w-1.0/c.sz);
        bool own=hprm.w==-1 && r3gm()==3u && max(dot(l,l),dot(rgt,rgt))<.0005*.0005 &&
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
          c.have=true;c.ok=true;c.fg=false;c.rimMotion=false;c.clearMask=0u;c.su=c.colorUV=uv;c.sz=z;c.tz=distance;c.err=0;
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
      int lo=mid.x-2, hi=mid.x+2;
      if(c.ok && ridgeZ>0) {
        float2 a=r3gridUV(b,r.inf+r.scale*(1.0/ridgeZ));
        float2 z=r3gridUV(b,r.inf+r.scale*(1.0/c.sz));
        float2 seg=scanX?float2(a.x,z.x):float2(a.y,z.y);
        lo=max(lo,(int)floor(clamp(min(seg.x,seg.y)-.125,mid.x-3,mid.x+3)));
        hi=min(hi,(int)floor(clamp(max(seg.x,seg.y)+.125,mid.x-3,mid.x+3)));
      }
      [loop]for(int u=lo;u<=hi;u++) {
        int first=mid.y-2,last=mid.y+2;
        [branch]if(clipped) {
          float2 ends=-(axis.x*float2(u,u+1)+intercept)/axis.y;
          // Leave margin at pixel boundaries and clamp before float-to-int.
          first=max(first,(int)floor(clamp(min(ends.x,ends.y)-0.1,mid.y-3,mid.y+3)));
          last=min(last,(int)floor(clamp(max(ends.x,ends.y)+0.1,mid.y-3,mid.y+3)));
        }
        [loop]for(int v=first;v<=last;v++) {
        int2 p=scanX?int2(u,v):int2(v,u);if(any(p<0)||any(p>=dsz))continue;
        float dep=r3d(b,p);float z=dep>1e-7?(b?bP.w:aP.w)/dep:1e30;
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
        c.have=true;c.ok=true;c.fg=false;c.rimMotion=false;c.clearMask=0u;c.su=c.colorUV=uv;c.sz=z;c.tz=tz;c.err=0;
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
float3 r3plain(bool b, float2 su) { return b ? CB.SampleLevel(S0, su, 0).rgb : CA.SampleLevel(S0, su, 0).rgb; }
// Native AA can mix near color into a background pixel before this pass.
// Reproject both depths and test separation across the edge, preserving AA
// during pure rotation and motion along it. An independently moving hand
// is identified by the drawn mask. Never change depth or ownership here.
float3 r3worldRim(bool b,float2 uv,float2 cs,float2 ds,float3 color,bool fg) {
  int2 p=clamp(r3texel(b,uv),int2(0,0),int2(ds)-1);
  float d=r3d(b,p);
  float4 edgeD=float4(r3d(b,p-int2(1,0)),r3d(b,p+int2(1,0)),
                      r3d(b,p-int2(0,1)),r3d(b,p+int2(0,1)));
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
  float dn=r3d(b,at),d1=r3d(b,one),d2=r3d(b,two);
  uint deltaBits=fg?32u:0u;
  if((hero && (((asuint(d)^deltaBits)|(asuint(d1)^deltaBits)|(asuint(d2)^deltaBits))&32u)!=0u) ||
      dn<=max(d*1.15,1e-7) ||
      max(abs(d1-d),abs(d2-d))>max(d*0.04,1e-7))return color;
  float blend=1;
  if(!marked) {
    float3 r=b?rotR(bR0,bR1,bR2,ray(bT,uv)):rotR(aR0,aR1,aR2,ray(aT,uv));
    float3 w=rotT(dR0,dR1,dR2,r);
    float4 cam=b?bP:aP;
    float3 delta=rotT(dR0,dR1,dR2,cam.xyz-dP.xyz)/cam.w;
    float3 q=w+delta*d,qn=w+delta*dn;
    if(max(q.z,qn.z)>=-1e-5)return color;
    float2 separation=(proj(dT,qn)-proj(dT,q))*sz.xy;
    float shift=abs(dot(separation,float2(normal)))/length(float2(normal));
    if(shift<=.6)return color;
    blend=smoothstep(.6,1.4,shift);
  }
  int2 cm=int2(cs)-1;
  int2 qt=clamp(int2(r3center(b,at)*cs),0,cm), q1=clamp(int2(r3center(b,one)*cs),0,cm);
  int2 q2=clamp(int2(r3center(b,two)*cs),0,cm);
  float3 nearColor=b?CB.Load(int3(qt,0)).rgb:CA.Load(int3(qt,0)).rgb;
  float3 inner=b?CB.Load(int3(q1,0)).rgb:CA.Load(int3(q1,0)).rgb;
  float3 outer=b?CB.Load(int3(q2,0)).rgb:CA.Load(int3(q2,0)).rgb;
  float3 edge=nearColor-outer, gradient=inner-outer;
  float energy=dot(edge,edge);
  if(energy<0.0064)return color;
  float3 delta=color-outer;
  float mix=dot(delta,edge)/energy;
  float3 residual=delta-mix*edge;
  if(dot(gradient,gradient)<=min(0.0064,energy*0.08) && mix>=0.07 && mix<=1.12 && dot(residual,residual)<=min(energy*0.055,0.007))
    return lerp(color,.5*(inner+outer),blend);
  // Keep still own-eye hand edges on their original strict test. With a
  // textured background, constrain only a confirmed spill toward the nearer
  // color to the range of the two outward background samples.
  if(marked && b && hprm.w<-.5)return color;
  float3 lo=min(inner,outer),hi=max(inner,outer);
  float3 clipped=clamp(color,lo,hi);
  float3 spill=color-clipped;
  if(dot(spill,spill)>0.0025 && dot(spill,nearColor-clipped)>0.02 && dot(residual,residual)<energy*.13 && mix<=1.08 && mix>.06)
    return lerp(color,clipped,blend);
  return color;
}
// First remove directly hand-marked taps from the world footprint, then
// test for residual native AA blending. Both share the footprint A/B switch.
float3 r3footprint(bool b, float2 su, float3 plain, bool fg=false) {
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
  return r3worldRim(b,su,cs,ds,plain,fg); }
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
float3 r3heldW(float2 su, float z, bool fg) { float3 P = bP.xyz + rotR(bR0, bR1, bR2, ray(bT, su)) * z; return fg ? r3grip(P) : P; }
bool r3toA(float3 Pw, out float2 u, out float z) { float3 q = rotT(aR0, aR1, aR2, Pw - aP.xyz); u = float2(-1, -1); z = 0; if (!(-q.z > 1e-5)) return false; u = proj(aT, q); z = -q.z; return true; }
// hprm2.w low pair: the host observed exactly one quiet grip across
// both poses. Keep the fresh surface unless both marked images agree
// on unmoving geometry, well away from the other controller.
bool r3gripQuiet(C3 f) {
  if(hprm.w<-.5 || r3gm()!=3u || tprm2.w<=.5 || prm3.z<=.5 || (which&6144u)!=6144u ||
     !r3enabled(16777216u) || !f.ok || !f.fg || f.err>.2 || R3_LAYER) return false;
  uint bit=(uint)hprm2.w&3u;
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
  uint fields=32u | (tprm2.w>.5?16u:0u) | (prm2.w>0.0?15u:0u);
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
    if(dot(a-b,a-b)>.16)continue;
    c=lerp(a,b,4.0/(4.0+abs(delta.x)));z=tz;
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
// The hero image contains armor, ties and fur as well as hands. At
// chest distance, more than one marked depth sheet can intersect the
// fresh ray. Test the held eye's own surface without a grip transform.
// Regular hits must round trip to the held depth texel including jitter.
bool r3body(float2 t,C3 f,out float delayed,out float2 uv,out float z,out bool fg,out bool fringe) {
  delayed=0;uv=0;z=1e30;fg=false;fringe=false;
  if(R3_LAYER || (which&6144u)!=6144u || tprm2.w<=.5 || prm3.z<=.5 || r3gm()!=3u ||
     !r3enabled(16777216u) || dot(bP.xyz-dP.xyz,bP.xyz-dP.xyz)>.004*.004)return false;
  float3 dir=rotR(dR0,dR1,dR2,ray(dT,t));
  if(dir.y>=-.28)return false;
  R3Ray r=r3ray(true,t);
  if(r.dir.z>=-1e-5)return false;
  float d=r3d(true,r3texel(true,r.inf));
  float2 q=r.inf+r.scale*(d/bP.w);
  int2 p=r3texel(true,q);
  d=r3d(true,p);
  if(!(d>1e-7))return false;
  uv=r.inf+r.scale*(d/bP.w);
  bool exact=all(r.inf>0) && all(r.inf<1) && all(uv>0) && all(uv<1) && all(r3texel(true,uv)==p);
  z=(-bP.w/d-r.o.z)/r.dir.z;
  if(z<=1e-5)return false;
  fg=(asuint(d)&32u)!=0u;
  if(f.ok && !f.fg && f.tz*1.05+.01<z)return false;
  uint held=asuint(d),fresh=f.have?asuint(r3d(false,r3texel(false,f.su))):0u;
  if(prm2.w>0 && ((held|fresh)&15u)!=0u)return false;
  fringe=exact && z>.8 && ((uint)hprm2.w&8u)!=0u && skin[2].w>0 && skin[2].w<=34 &&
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
  bool settled=together && hprm.w<-.5 && hprm.w>-1.5 && distance2<.0005*.0005 &&
                dot(bP.xyz-dP.xyz,bP.xyz-dP.xyz)<.001*.001;
  bool close=local.y<-.055 && local.y>-.55 && dot(local.xz,local.xz)<.31*.31 &&
             min(dot(l,l),dot(rh,rh))>.26*.26;
  // When leaning, both grips can stay still while a tracked collar moves.
  // A motion bit alone cannot distinguish this from a hand crossing.
  // Limit the exception to a short, coherent change of chest pose below
  // the eyes and away from the grips. Verify the transformed held depth.
  [branch] if((fresh&held&16u)!=0u && exact && fg && close && z<.26 && together && (hprm.w==-1 || dot(pair,pair)<.0001*.0001) &&
              dot(hP.xyz,hP.xyz)<.000001 && distance2<.004*.004 &&
              dot(bP.xyz-dP.xyz,bP.xyz-dP.xyz)>.0001*.0001 &&
              ((uint)hprm2.w&8u)!=0u && skin[2].w>0 && skin[2].w<=34 && skin[7].w!=0 &&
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
    if(((uint)hprm2.w&8u)==0u || !(skin[2].w>0 && skin[2].w<=34))return false;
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
  [branch] if(((uint)hprm2.w&8u)!=0u && skin[2].w>0 && skin[2].w<=34 &&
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
// Fresh visibility is authoritative. A highlight can be bright in one
// eye and absent from the other even on completely stationary material.
// Map the fresh hit to its location in this eye's previous image instead
// of borrowing the opposite eye's lighting for a frame. Never move Z.
float2 r3link(float3 p,float3 start,float3 end) {
  float3 r=end-start;float s=dot(p-start,r)/max(dot(r,r),1e-8);
  return float2(length(p-(start+ saturate(s)*r)),s);
}
bool r3light(C3 f, bool trackedStill,out float2 uv,out float strength) {
  uv=0; strength=1;
  if(!f.ok || f.err>1.45 || f.sz>1.65 || f.sz<.025 || R3_LAYER || (f.fg && hprm.w==-1)) return false;
  float3 p=aP.xyz+rotR(aR0,aR1,aR2,ray(aT,f.su))*f.sz;
  uint tag=asuint(r3d(false,r3texel(false,f.su)));
  bool moving=(tag&16u)!=0u;
  bool steel=!f.fg;
  // The carried attachment lacks the hero marker, even when drawn. Never
  // promote unmarked world geometry based on distance to a controller.
  [branch] if(steel) {
    if(skin[10].w==0) return false;
    float2 t=r3link(p,skin[10].xyz,skin[18].xyz);
    if(((tag&15u)>3u && prm2.w>0) || t.x>(trackedStill?.035:.045) || t.y<.045 || t.y>1.06)return false;
  } else if((tag&32u)==0u || ((tag&15u)>(moving?1u:0u) && prm2.w>0))return false;
  float3 old=p;
  bool cloth=false,tuft=false,sleeve=false;
  [branch] if(moving || steel) {
    int i=3;
    [branch] if(!steel) {
      float2 l=r3link(p,skin[1].xyz,skin[13].xyz);
      float2 r=r3link(p,skin[4].xyz,skin[16].xyz);
      if(skin[1].w*skin[13].w==0)l.x=2;
      if(skin[4].w*skin[16].w==0)r.x=2;
      [branch] if(min(l.x,r.x)<.15) {
        if(abs(l.x-r.x)<.04)return false;
        i=(l.x<r.x ? 0 : 1)+((l.x<r.x ? l.y:r.y)<.16 ? 0:4);
      } else {
        if(skin[7].w==0 || length(p-skin[7].xyz)>.36)return false;
        i=2;
        float3 motion=skin[8].xyz-skin[7].xyz;
        // Below the tracked chest or outside the torso cylinder the
        // belt and loose clothing can move independently while climbing.
        float2 radial=p.xz-skin[7].xz;
        cloth=p.y>=skin[7].y && dot(radial,radial)<.24*.24 &&
           dR1.z>=.42 && f.sz<.45 && min(l.x,r.x)>.19 &&
           skin[1].w*skin[4].w*skin[13].w*skin[16].w>0 && skin[2].w>0 && skin[2].w<=50 &&
           dot(motion,motion)<.012*.012 && dot(skin[6].xyz,skin[6].xyz)<.000016;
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
    if(steel) strength=.875+(hprm.w==-1 ? .125*(1-smoothstep(.000001,.00001,turn)) : 0)-.40*smoothstep(.0004,.0100,turn);
    else {
      if(turn>=.0016)return false;
      strength=1-smoothstep(.00072,.0016,turn);
    }
    old=skin[3*i+2].xyz+r3qrot(q,p-skin[3*i+1].xyz);
    // Subpixel changes in firelight and haze can toggle coverage between
    // zero and 1/15 across a moving sleeve. Reuse only that sleeve's
    // own lighting, with the same geometric ownership in both eyes.
    sleeve=!steel && i!=2 && prm2.w>0 && skin[2].w>0 && skin[2].w<=50 &&
           turn<.00006 && dot(old-p,old-p)<.006*.006;
  }
  if((f.err>.35 && !tuft && !sleeve) || (!sleeve && !steel && (tag&15u)!=0u && prm2.w>0))return false;
  float3 v=rotT(bR0,bR1,bR2,old-bP.xyz);
  if(-v.z<.025)return false;
  uv=proj(bT,v);
  int2 h=r3texel(true,uv);
  if(any(h<1)||any(h>=r3dsz(true)-1))return false;
  float d=r3d(true,h);
  if(!(d>1e-7) || (asuint(d)&32u)!=(tag&32u))return false;
  bool mist=prm2.w>0 && ((asuint(d)|tag)&15u)!=0u;
  sleeve=sleeve && (asuint(d)&62u)==48u;
  float z=-v.z;
  float residual=abs(d*z-bP.w);
  bool wide=residual>d*(.005*z+.0005);
  bool retry=wide || f.err>.35;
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
    float3 before=rotT(bR0,bR1,bR2,p-bP.xyz);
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
    float3 before=rotT(bR0,bR1,bR2,p-bP.xyz);
    if(-before.z<.025 || (asuint(d)&16u)!=0u)return false;
    float2 delta=(proj(bT,before)-uv)*sz.xy;
    // The estimated subpixel trajectory is least useful below the
    // footprint of a color sample. Ease it in as that footprint separates.
    float shift2=dot(delta,delta);
    if(shift2<=.0625 || shift2>81.0)return false;
    strength*=smoothstep(.0625,1.44,shift2)*(1-smoothstep(36,81,shift2));
  }
  if(steel && (asuint(d)&15u)>3u && prm2.w>0)return false;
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
  if(sleeve && (mist || rimBlend || retry || !all(ok))) {
    if(dot(float4(ok),1)>=3 && all((asuint(ring)&62u)==48u)) {strength=.8;return true;}
    if(mist || rimBlend)return false;
  }
  // Broaden the test only inside the same moving, opaque material.
  // Require all four depths when the center lands on a different layer.
  if(tuft && cloth && all((asuint(ring)&63u)==48u) && dot(float4(ok),1)>=(wide?4:2)) {
    strength=(rimBlend || !all(ok))?.8:1;
    return true;
  }
  if(retry)return false;
  if(cloth && (rimBlend || !all(ok)))strength=.8;
  return (all(ok) || ((steel || cloth) && dot(float4(ok),1)>=3)) &&
         all((asuint(ring)&32u)==(tag&32u));
}

// The renderer marks carried geometry separately from the arm. At face
// distance parallax can put this eye's surface completely outside A.
// Intersect this pixel in the object's rigid frame, never in the stale
// screen footprint, and require a measured, locally continuous B surface.
bool r3attachment(float2 t, C3 f,C3 h, bool stale, out float2 huv, out float z) {
  huv=0;z=0;
  float3 O=dP.xyz-skin[10].xyz,D=rotR(dR0,dR1,dR2,ray(dT,t));
  float3 W=skin[11].xyz-bP.xyz+r3qrot(skin[9],O);
  float3 origin=rotT(bR0,bR1,bR2,W);
  float3 direction=rotT(bR0,bR1,bR2,r3qrot(skin[9],D));
  if(direction.z>-.10)return false;
  float start=(-h.sz-origin.z)/direction.z;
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
    target=huv;
  }
  float2 err=(huv-r3center(true,coord))*float2(r3dsz(true));
  if(any(abs(err)>.57))return false;
  float3 P=dP.xyz+D*z;
  float2 g=r3link(P,skin[10].xyz,skin[18].xyz);
  if(g.x>.050 || g.y<-.055 || g.y>1.01)return false;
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
  float3 axis=skin[18].xyz-skin[10].xyz;
  // A surviving own-eye sample already provides its anti-aliased
  // edge. Only repair a missing ray or geometry behind the plate.
  bool reveal=f.ok ? f.tz>z+.013 : stale;
  bool grazing=reveal && skin[5].w==0 && g.x<=.048 && abs(g.y)<.018 && z<.17 &&
    dot(axis,axis)>.09 && abs(dot(axis,aP.xyz-P))<.018*length(axis) &&
    length(W+bP.xyz+r3qrot(skin[9],D*z)-P)<.004;
  float2 uv;float za;
  if(!r3toA(P,uv,za))return false;
  [branch] if(all(uv>=0) && all(uv<1)) {
    float da=r3d(false,r3texel(false,uv));
    if(!grazing && da*za<aP.w+da*.001 && (skin[5].w!=1 || da*za<aP.w-da*.002 ||
       (asuint(da)&48u)!=16u || (prm2.w>0 && (asuint(da)&15u)>3u)))return false;
  }
  if(!grazing && ((asuint(r3d(true,r3texel(true,h.su)))&16u)==0u ||
    (skin[2].w>40 && (!reveal || abs(uv.x-.5)<.502 || length(W+bP.xyz+r3qrot(skin[9],D*z)-P)>.003))))return false;
  float4 ring=float4(r3d(true,coord-int2(1,0)),r3d(true,coord+int2(1,0)),
                     r3d(true,coord-int2(0,1)),r3d(true,coord+int2(0,1)));
  return dot(float4((abs(ring-d)<.025*d)&&((asuint(ring)&32u)==0u)),1)>=3;
}
// A finger can lie outside A when a farther part of the same hand is visible.
// Permit only a short, verified pose interval and a fully clipped A ray.
bool r3finger(float2 target,C3 f,C3 h, out float2 uv,out float tz) {
  uv=0;tz=0;
  if(!r3enabled(16777216u) || prm3.z<=.5 || tprm2.w<=.5 ||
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
  [branch] if(!(hprm.w==-1 && (asuint(d)&16u)==0u && length(cur-prev)<.0002)) {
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
  if(R3_LAYER || r3gm()!=0u || !r3enabled(16777216u) || dR1.z<.42 ||
     (which&6144u)!=6144u || prm3.z<=.5 || tprm2.w<=.5 || (f.ok && f.tz<=.8) ||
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
  if(skin[10].w!=0 && r3link(P,skin[10].xyz,skin[18].xyz).x<.08)return false;

  return true;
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
  bool stable=hprm.w==-1 && dot(bP.xyz-dP.xyz,bP.xyz-dP.xyz)<.001*.001;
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
  [branch] if(barsA && min(ud.y,1.0-ud.y)*sz2.y<rowsA+1.0)
    return po(afwDisplay(r3plain(false,ud)),0.0);
  float tol = R3_TOLMUL * max(1.0, sz.x / sz2.x); C3 cF = r3cand(false, px, ud, tol);
  // Camera test is uniform. Upright frames avoid all extra depth reads.
  float2 bodyUV;float bodyZ;bool bodyFg;float gapZ=0;bool fringe=false;
  [branch] if(((uint)hprm2.w&4u)!=0 && dR1.z>=.42) {
    [branch] if(r3body(ud,cF,gapZ,bodyUV,bodyZ,bodyFg,fringe)) {
      int kind=bodyFg?4:1;
      if(smp)InterlockedAdd(CNT[8u+kind],1u);
      float3 own=r3plain(true,bodyUV);
      if(bodyFg && (((int)(prm.y+.5))&1)!=0)own=lerp(own,float3(1,1,0),.5);
      return po(afwDisplay(own),saturate(dP.w/bodyZ));
    }
  }
  // Skip held refinement when fresh foreground wins unconditionally.
  // Both routes still share color validation, tint and output depth.
  bool quiet=false;
  // Only the single stationary controller case needs cross-eye hand
  // validation. The shader for other frames avoids its register cost.
#ifndef AFW_R3_NO_QUIET
  [branch] if(((uint)hprm2.w&3u)!=0)quiet=r3gripQuiet(cF);
#endif
  bool freshWins=!quiet && r3enabled(67108864u) && !layerOn && cF.ok && cF.fg &&
      (hprm.w>=-0.5 || (hprm.w<-1.5 && !r3movingPossible(cF)));
  bool tryFinger=((uint)hprm2.w&8u)!=0u && !layerOn && r3gm()==3u && cF.ok && cF.fg && cF.tz<.32 &&
                  abs(cF.su.x-.5)>.43;
  // During a climb both controllers yield to animation. A nearby
  // unmarked attachment can be closer than the fresh clothing seed.
  // Keep the second candidate for the measured rigid-ray test below.
  freshWins=freshWins && !tryFinger && !(((uint)hprm2.w&8u)!=0u &&
      skin[5].w==1 && skin[10].w>0 && cF.tz>.11);
  C3 cH=(C3)0;
  [branch] if(!freshWins)cH=r3cand(true,px,ud,tol);
  // Do not import bar fragments into the picture when a projected
  // source ray or an invalid seed landed on a source bar. The current
  // unwarped sample is guaranteed present at this destination row.
  [branch] if(barsA || barsB) {
    bool badA=barsA && min(cF.colorUV.y,1.0-cF.colorUV.y)*sz2.y<rowsA+1.0;
    // During an opening transition a few reconstructed color rows can
    // still be black just inside the held mask. Current world geometry
    // has the right stereo displacement even when the held eye does not.
    bool opening=barsB && rowsB*sz2.y>rowsA*sz2.w;
    bool badB=barsB && !freshWins && min(cH.colorUV.y,1.0-cH.colorUV.y)*sz2.w<rowsB+(opening?3.0:1.0);
    [branch] if (opening && badB && !badA && cF.ok)
      return po(afwDisplay(r3plain(false,cF.colorUV)),cF.tz<1e29?saturate(dP.w/cF.tz):0.0);
    [branch] if(badA || badB) {
      float z=r3d(false,r3texel(false,ud));
      return po(afwDisplay(r3plain(false,ud)),z<.999?saturate(z*dP.w/aP.w):0.0);
    }
  }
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
        [unroll] for (int dy = -1; dy <= 1; dy++) [unroll] for (int dx = -2; dx <= 2; dx++)
          if (dx != 0 || dy != 0) zn = min(zn, r3z(false, f + int2(dx, dy)));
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
      [branch] if(cH.sz<.32 && hprm.w==-1 && ((uint)hprm2.w&8u)!=0 &&
         !layerOn && cF.ok && cH.ok && cH.err<=.2 && !cF.fg &&
         skin[5].w==0 && skin[7].w>0 && skin[10].w==0 &&
         (which&6144u)==6144u && prm3.z>.5 && cF.tz>=cH.tz-.002) {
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
  // Camera reprojection cannot advance independently animated world pixels.
  // The held mask removes the old silhouette. Its leading edge can occupy
  // previously static texels. Trust a fresh-only mark only when both masks
  // are live and both world reconstructions agree on a finite surface.
  [branch] if (((cF.clearMask&cH.clearMask&4u)==0u || cH.rimMotion) && r3enabled(16777216u) && tprm2.w > 0.5 && cH.have && !cH.fg && ((cF.ok && !cF.fg) || (exposed && cH.ok && prm3.z>.5))) {
    uint held=asuint(r3d(true,r3texel(true,cH.su)));
    bool moved=(held&16u)!=0u && (held&15u)>=settled;
    if (cF.ok && !moved && prm3.z > 0.5 && cH.ok && max(cF.tz,cH.tz) < 1e29 &&
        abs(cF.tz-cH.tz) <= R3_STALE*min(cF.tz,cH.tz)+0.01)
      moved = (asuint(r3d(false, r3texel(false,cF.su))) & 16u) != 0u;
    // Anti-aliased color spills a few pixels past a moving silhouette.
    // Only if the other eye also sees unobstructed sky here, trust it
    // in the known vacated footprint. Never move depth across surfaces.
    if(!layerOn && prm3.z>.5 && (which&6144u)==6144u && r3enabled(1073741824u) &&
       cF.ok && ((cF.clearMask&1u)!=0u) && cH.ok && cH.rimMotion &&
       min(cF.sz,cH.sz)>1e29) moved=true;
    if (moved && cF.ok && !cF.fg) stale=true;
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
  [branch] if(((uint)hprm2.w&8u)!=0u && !layerOn && skin[10].w>0 &&
      skin[2].w>0 && skin[2].w<=50 && r3enabled(16777216u) &&
      (!cF.ok || !cF.fg || (skin[5].w==1 && cF.tz>cH.tz+.01 && cH.sz<.305)) &&
      cH.have && !cH.fg && cH.sz<.42 && (!cF.ok || cF.tz>cH.tz-.02)){
    [branch] if((asuint(r3d(true,r3texel(true,cH.su)))&16u)!=0u ||
       (skin[5].w==0 && cH.sz<.17 && (stale || !cH.ok) && (!cF.ok || cF.tz>cH.tz-.004))) {
    float2 attachmentUV;float attachmentZ;
    [branch] if(r3attachment(ud,cF,cH,stale,attachmentUV,attachmentZ)){
      if(smp) InterlockedAdd(CNT[9],1u);
      return po(afwDisplay(r3plain(true,attachmentUV)),dP.w/attachmentZ);
    }
  }
  }
  // Effects do not write depth. Projecting fire through the wall or actor
  // behind it cuts their silhouette into the flame. For a broad marked
  // effect use this eye's sample when it has the smaller camera baseline.
  // Keep the normal visibility, geometry, and moving-world decisions.
  bool effectOwn=false;
  float skyHeld=0;
  [branch] if ((cF.clearMask&cH.clearMask&2u)==0u && r3enabled(33554432u) && (which&16u)!=0u && prm2.w>0.0 && prm4.w>0.5 && cF.ok && cH.ok && !cF.fg && !cH.fg) {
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
            float2 delta=float2(r3plain(false,u+float2(step.x,0)).r-r3plain(false,u-float2(step.x,0)).r,
                                r3plain(false,u+float2(0,step.y)).r-r3plain(false,u-float2(0,step.y)).r);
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
        bool broad=count>=2u && (pitch==3 || (count==4u && prm3.z>.5 && tprm2.w>.5));
        bool stable=!stale && same;
        [branch]if(!stable && prm3.z>0.5 && tprm2.w>0.5 && (which&6144u)==6144u) {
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
            float2 at=origin+direction*(.125*(1<<j));
            float mark=r3d(!held,r3texel(!held,at));
            if(all(at>=0)&&all(at<1)&&(asuint(mark)&15u)!=0u){linked=true;break;}
          }
        }
        effectOwn=stable && linked && broad;
        // Bright projectiles may write opaque close depth only in their
        // core. The surrounding glow appears on a far wall with a light
        // haze mask in both eyes. Don't leave the old glow as a hollow
        // ring if only one eye has an isolated, short-lived bright mark.
        [branch] if(effectOwn && held && ca<.25 && cF.sz>8.0) {
          int2 reach=int2(max(12,int(r3dsz(true).x*.021)),0);
          effectOwn=cH.sz>1.0 && (cover(r3d(true,p+reach))>=.75 || cover(r3d(true,p-reach))>=.75 ||
                    cover(r3d(true,p+reach.yx))>=.75 || cover(r3d(true,p-reach.yx))>=.75);
        }
      }
      if(same) stale=true;
    }
  }
  bool freshNearer = cF.ok && cH.ok && cF.tz < cH.tz * (1.0 - R3_STALE);
  bool edgeBand = ud.x < 0.25 || ud.x > 0.75 || ud.y < 0.25 || ud.y > 0.75;
  // Only the held-foreground rule consumes this visibility test.
  bool hiddenHeldForeground = false;
  [branch] if (!layerOn && !(cF.ok && cF.fg) && cH.ok && cH.fg && !stale && (edgeBand || r3gm() != 0u)) {
    float2 uf; float mz;
    hiddenHeldForeground = true;
    if (r3toA(r3heldW(cH.su, cH.sz, true), uf, mz) && all(uf >= 0.0) && all(uf < 1.0))
      hiddenHeldForeground = settled==32u || r3z(false, r3texel(false,uf)) < mz * (1.0 - R3_STALE) - 0.005;
  }
  bool noSource=false;
  int cls = 7; float3 c = float3(0, 0, 0); float tz = 1e30; bool wb = false, wf = true; float2 wu = float2(0, 0);   /* the chosen sample: source, uv, foreground */
  // 0.18.57 R3-3 (plan 0c.1, audit 2119 note 9b): with the native layer present it IS the hands - rules 1 / 2 only where it is missing, and
  // no fresh / held foreground texel may land outside it as "world" (a second hand); counted (CNT[20])
  bool fgOut = layerOn && ((cF.ok && cF.fg) || (cH.ok && cH.fg));
  if (smp && fgOut) InterlockedAdd(CNT[20], 1u);
  // Single-hand recovery affects texture only. Keep the fresh Z.
  [branch] if(quiet)quiet=cH.ok && cH.fg && !stale && cH.err<=.2 && abs(cH.tz-cF.tz)<=.01*cF.tz+.001 &&
                       (asuint(r3d(true,r3texel(true,cH.su)))&(prm2.w>0?63u:48u))==32u;
  if(quiet) {
    cls=4;c=r3plain(true,cH.su);wb=true;wu=cH.su;wf=true;tz=cF.tz;if(smp)InterlockedAdd(CNT[22],1u);
  }
  else if (!layerOn && hprm.w < -0.5 && cF.ok && cF.fg && cH.ok && cH.fg && !stale && (hprm.w > -1.5 ? abs(cH.tz-cF.tz)<=0.03*cF.tz+0.005 : r3movingOwn(cF,cH))) { cls=4;c = r3plain(true, cH.su); wb = true; wu = cH.su; wf = cH.fg;tz=cH.tz;if(smp)InterlockedAdd(CNT[22],1u); }
  else if (!layerOn && cF.ok && cF.fg) { cls = 0; c = r3plain(false, cF.su); wb = false; wu = cF.su; wf = cF.fg; tz = cF.tz; }
  else if (hiddenHeldForeground) { cls = 4;   /* 0.18.61: anywhere on the held hands once moved by grips (guide 7 rule 2) */ c = r3plain(true, cH.su); wb = true; wu = cH.su; wf = cH.fg; tz = cH.tz; }
  else if (reveal) {cls=5;wb=false;wf=false;wu=revealUV;tz=revealZ;c=r3plain(false,wu);}
  else if (cH.ok && !cH.fg && !stale && !freshNearer) { cls = 1; c = r3plain(true, cH.colorUV); wb = true; wu = cH.colorUV; wf = cH.fg; tz = cH.tz; }
  else if (cH.have && !cH.ok && !cH.fg && cH.err < R3_NEARMISS && !stale && cF.ok && !cF.fg && cF.tz > cH.tz * (1.0 + R3_STALE)) { cls = 6; c = r3plain(true, cH.su); wb = true; wu = cH.su; wf = cH.fg; tz = cH.tz; }
  else if (cF.ok && !(layerOn && cF.fg)) { cls = 2; wb=effectOwn; wu=wb?cH.colorUV:cF.colorUV; c=r3plain(wb,wu); wf=cF.fg; tz=cF.tz; }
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
         cH.err<.5 && r3gm()==0u && ((uint)hprm2.w&8u)==0u &&
         cH.sz<R3_BAND && (which&6144u)==6144u &&
         tprm2.w>.5 && prm3.z>.5 && r3enabled(16777216u) &&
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
         !layerOn && cH.err<.5 && r3gm()==0u && ((uint)hprm2.w&8u)!=0u &&
         (which&6144u)==6144u && tprm2.w>.5 && prm3.z>.5 && r3enabled(16777216u) &&
         skin[5].w==1 && skin[2].w>0 && skin[2].w<=50 &&
         dR1.z>.42 && dot(bP.xyz-dP.xyz,bP.xyz-dP.xyz)<.004*.004 &&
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
            prm3.z>.5 && tprm2.w>.5) {
          uint a=asuint(r3d(false,r3texel(false,cF.su)))&63u;
          uint b=asuint(r3d(true,r3texel(true,cH.su)))&63u;
          if (min(a,b)>=4u && max(a,b)<16u && float(max(a,b))/15.0>=prm5.x) {
            wb=true; wu=cH.su;
          }
        }
        cls=5; c=r3plain(wb,wu); wf=false; tz=bz;
      }
      else if(lastF || lastH) {
        // Keep the bounded near-miss ahead of any interpolation.
        bool useH=lastH && (!lastF || cH.err<cF.err);
        cls=7;wb=useH;wu=useH?cH.su:cF.su;wf=useH?cH.fg:cF.fg;
        tz=useH?cH.tz:cF.tz;c=r3plain(useH,wu);
      }
      else [branch] if(!layerOn && !stale && (which&6144u)==6144u && r3enabled(268435456u)) {
        noSource=!cF.ok && !cH.ok && !barsA && !barsB && ((uint)hprm2.w&8u)!=0u;
        [branch] if(cF.have && cH.have && cF.fg && cH.fg) {
          if(r3bracket(px,ud,cH.tz,c,tz))cls=5;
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
     tz>.08 && tz<2 && r3gm()==3u && (which&6144u)==6144u && prm3.z>.5 && tprm2.w>.5 &&
     r3enabled(16777216u)) {
    float2 uv;float z;
    [branch] if(r3nearCover(ud,tz,uv,z)) {
      if(smp)InterlockedAdd(CNT[10],1u);
      return po(afwDisplay(r3plain(false,uv)),saturate(dP.w/z));
    }
  }
  // Reuse the depth range and mask already inspected by the ridge test.
  // At equal or upscaled resolution it covers both the linear taps and rim.
  bool clearMask=(cls==1 && ((cH.clearMask&1u)!=0u)) || (cls==2 && (((wb?cH.clearMask:cF.clearMask)&1u)!=0u));
  float cw,ch; if(wb) CB.GetDimensions(cw,ch); else CA.GetDimensions(cw,ch);
  clearMask=clearMask && all(float2(r3dsz(wb))<=float2(cw,ch));
  [branch] if ((!wf || cls==0 || cls==4 || cls==3) && !clearMask && r3enabled(1073741824u))
    c=r3footprint(wb,wu,c,wf);
  // Fade through thin coverage so the dim glow has no hard contour.
  [branch] if(cls==2 && skyHeld>0.) c=lerp(c,r3plain(true,cH.colorUV),skyHeld);
  // Recover a subpixel moving core over sky. Keep the resolved depth.
  [branch] if(cls==1 && !layerOn && !cF.ok && !cF.fg && cH.tz>=1e29 && cF.tz>28. && cF.tz<1e29 && cF.err<2. &&
      (which&6160u)==6160u && prm3.z>.5 && tprm2.w>.5 && r3enabled(33554432u) && prm2.w>0 && prm4.w>.5 &&
      all(cF.su>=0) && all(cF.su<1)) {
    [branch] if((asuint(r3d(false,r3texel(false,cF.su)))&63u)==31u)
      c=r3plain(false,cF.su);
  }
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
             r3enabled(16777216u) && (which&6144u)==6144u && tprm2.w>.5 &&
             prm2.w>0 && ((cF.clearMask&cH.clearMask&3u)|(cH.clearMask&8u))==3u) {
#else
             r3enabled(16777216u) && tprm2.w>.5 && prm2.w>0 &&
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
      // confirmed slow motion at the same surface. This is SDR contrast.
      float3 now=r3plain(false,cF.colorUV);
      bool both=prm3.z==2 && (which&6144u)==6144u && aR0.w<40 && (asuint(held)&64u)!=0u &&
                held*1.8>bP.w && held*.6<bP.w;
      float contrast=saturate((dot(abs(now-c),float3(1,1,1))-.072)*(32.0/3.0));
      c=lerp(c,now,.46+(both ? .20*contrast : 0));
    }
  }
  [branch] if(((uint)hprm2.w&8u)!=0u && cF.ok && cF.sz<=1.65 && (cls<=2)) {
    // A few pixels of attachment motion can fall below the movement
    // marker. Retain held visibility and only adjust UV at matching depth.
    bool trackedStill=cls==1 && !cF.fg && cH.ok &&
        abs(cF.tz-cH.tz)<.006*min(cF.tz,cH.tz)+.0006;
    float2 litUV; float strength;
    [branch]if((cls!=1 || trackedStill) && r3light(cF,trackedStill,litUV,strength)) {
      c=lerp(c,r3plain(true,litUV),strength);
      if(smp)InterlockedAdd(CNT[23],1u);
    }
  }
  [branch]if(((uint)hprm2.w&8u)!=0u && skin[5].w==1 && tz>.8){
    fringe=r3nativeFringe(ud,cF,bodyUV,bodyZ,bodyFg);
  }
  [branch] if(fringe && ((bodyZ>.8 && (tz>.8 || cls==5)) ||
     (bodyZ<.26 && cls==0 && abs(tz-bodyZ)<.036))) {
    c=r3plain(true,bodyUV);
    if(cls==7 && tz>=1e29)tz=bodyZ;
    cls=bodyFg?4:1;
  }
  // A bounded last resort (even infinity), bracket, gap or fringe wins.
  [branch]if(noSource && cls==7 && tz>=1e29) {
    float2 uv;float z;
    [branch]if(r3nearGap(ud,uv,z)) {
      c=r3plain(true,uv);tz=z;cls=4;
    }
  }
  if ((((int)(prm.y + 0.5)) & 1) != 0) { float3 tc[8] = { float3(0, 0.8, 0), float3(0.5, 0.5, 0.5), float3(0.1, 0.3, 1), float3(1, 0.1, 0.1), float3(1, 1, 0), float3(1, 0, 1), float3(0, 1, 1), float3(0, 0, 0) }; if (cls != 1) c = lerp(c, tc[cls], 0.5); }   // the tint (guide 14.2): green F hands, none H world, blue F world, red H fallback, yellow H hands unseen, magenta fill, cyan near-miss, black none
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
)HLSL"

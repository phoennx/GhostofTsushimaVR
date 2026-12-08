// N-AFW-2 resolve 3 (afw_resolve 3): the guide's seed maps + decision ladder - HLSL, appended to xrafw.h kSrc. CPU mirror: afwseed.h (keep in step).
// Seed pass (seedvs / seedps): one source's depth as a mesh (a vertex every 2 depth texels, two triangles per cell, SV_VertexID) forward into a
// half-size map; the depth test (LESS) on the key (fg in the near half); out: source uv, target distance, flags (1 ok, 2 sheet, 4 fg).
// which bit 13: the source (0 = A, DA / a camera; 1 = B, DS / b camera); bits 11 / 12: A / B carry the drawn hero mask (bit 5), else the 0.6 m band.
// Compose (ps3): per pixel the two seeds refined, the edge rescue, the ladder; a pixel where the splat map holds the hero layer is resolve 1's.
R"HLSL(
static const float R3_BAND = 0.6, R3_TOLMUL = 1.5, R3_STALE = 0.015, R3_NEARMISS = 6.0, R3_SHEET = 9.0; static const int R3_GRID = 2, R3_REFINE = 3;
Texture2D<float4> SA3 : register(t9); Texture2D<float4> SB3 : register(t10);
bool r3enabled(uint bit) { return (which & bit)==0u; }
bool r3src() { return (which & 8192u) != 0u; }
int r3g() { return (which & 65536u) != 0u ? 2 : (which & 16384u) != 0u ? 4 : 2; }   // 0.18.69 R3-8 step 4: the seed grid (afw_r3_grid 2 = the guide's, 4); 0.18.74 owner B: 3 = mixed (the fine pass 2)
int2 r3dsz(bool b) { return b ? int2(sz2.zw) : int2(sz2.xy); }
float r3d(bool b, int2 t) { int2 m = r3dsz(b) - 1; t = clamp(t, int2(0, 0), m); return b ? DS.Load(int3(t, 0)) : DA.Load(int3(t, 0)); }
// Gather UVs address the allocated texture, not the smaller valid depth region.
// At a valid-region edge, clamp individual point reads rather than importing
// unused allocation padding. Order is immaterial to the caller's min/max.
float4 r3depthGather(bool b,int2 p,float2 inverseExtent,bool interior) {
  [branch] if(interior) {
    float2 uv=float2(p)*inverseExtent;
    return b?DS.Gather(S0,uv):DA.Gather(S0,uv);
  }
  return float4(r3d(b,p+int2(-1,-1)),r3d(b,p+int2(0,-1)),r3d(b,p+int2(-1,0)),r3d(b,p));
}
float r3z(bool b, int2 t) { float d = r3d(b, t); return d > 1e-7 ? (b ? bP.w : aP.w) / d : 1e30; }
bool r3fg(bool b, int2 t) { bool hero = b ? (which & 4096u) != 0u : (which & 2048u) != 0u; float d = r3d(b, t); if (hero) return (asuint(d) & 32u) != 0u; return r3z(b, t) < R3_BAND; }
// 0.18.61 R3-3 (guide 4.7 / 9.7 run 25): the held eye's foreground moved rigidly with the nearer grip within reach (layer absent: tp[12..31] / hprm2.xyz -
// q0 hP, a0 hR0.xyz, reach hR0.w, b0 hR1.xyz, mask hR1.w, q1 hR2, a1 hT.xyz, b1 hprm2.xyz). Mirror: afwseed.h gripMove
uint r3gm() { return hprm.x > 0.5 ? 0u : (uint)(hR1.w + 0.5); }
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
// 1 = foreground (replace coarse); 2 = interior world detail (add fine seeds,
// retain coarse coverage). A world silhouette must not depend on the hero bit.
uint r3fgCell(bool b, int2 pc) {
  int2 dm = r3dsz(b)-1; bool detail=false, sky=false, finiteDepth=false;
  float lo=1e30, hi=0.0, cornerLo=1e30,cornerHi=0.0;bool cornerSky=false,cornerFinite=false;
  bool hero=b ? (which & 4096u)!=0u : (which & 2048u)!=0u;
  [unroll] for(int y=0;y<3;y++) [unroll] for(int x=0;x<3;x++) {
    float d=r3d(b,min(pc*4+int2(x,y)*2,dm));
    float z=d>1e-7 ? (b ? bP.w : aP.w)/d : 1e30;
    detail=detail || (hero ? (asuint(d)&32u)!=0u : z<R3_BAND);
    if(z<1e29) {finiteDepth=true;lo=min(lo,z);hi=max(hi,z);} else sky=true;
    if(x!=1 && y!=1){if(z<1e29){cornerFinite=true;cornerLo=min(cornerLo,z);cornerHi=max(cornerHi,z);}else cornerSky=true;}
  }
  bool interiorDetail=(sky && finiteDepth) || (finiteDepth && hi>lo*1.05+0.01);
  bool cornersMissDetail=!cornerFinite || (!cornerSky && cornerHi<=cornerLo*1.05+0.01);
  return detail ? 1u : (r3enabled(8388608u) && interiorDetail && cornersMissDetail) ? 2u : 0u;
}
SV3 seedvs(uint vid : SV_VertexID) {
  bool b = r3src(); bool worldDetail=false; int2 dsz = r3dsz(b); int G3 = r3g(); int gw = (dsz.x + G3 - 1) / G3 + 1, gh = (dsz.y + G3 - 1) / G3 + 1; uint cell = vid / 6u, k = vid % 6u;
  int ci = (int)(cell % (uint)(gw - 1)), cj = (int)(cell / (uint)(gw - 1));
  { uint mix = which & (32768u | 65536u); if (mix != 0u) { bool fine = (mix & 65536u) != 0u; uint fc = r3fgCell(b, fine ? int2(ci, cj) / 2 : int2(ci, cj));
      worldDetail=fine && fc==2u;
      if (fine ? fc == 0u : fc == 1u) { SV3 z; z.pos = float4(2, 2, 2, 1); z.uv = float2(0, 0); z.tz = 0; z.key = 1; z.fl = 0u; return z; } } } int2 cs[6] = { int2(0, 0), int2(1, 0), int2(1, 1), int2(0, 0), int2(1, 1), int2(0, 1) };
  uint tri = k / 3u; float2 sw = sz.xy * 0.5; float2 P[3]; float2 U[3]; float Z[3]; float K[3]; bool ok = true; int nfg = 0; int ninf = 0;
  [unroll] for (int v = 0; v < 3; v++) { int2 g = int2(ci, cj) + cs[tri * 3u + (uint)v]; int2 st = min(g * G3, dsz - 1); float2 uv = (float2(st) + 0.5) / float2(dsz);
    float z = r3z(b, st); float2 t; float tz; bool fg = r3fg(b, st); bool o1 = r3map(b, uv, z, fg, t, tz); ok = ok && o1; bool inf = !(z < 1e29); nfg += fg ? 1 : 0; ninf += inf ? 1 : 0;
    float dz = inf ? 0.9999 : min(tz / (tz + 1.0), 0.9998); K[v] = fg ? 0.5 * dz : 0.5 + 0.5 * dz; P[v] = round(t * sw * 256.0) / 256.0;   /* the 8-bit sub-pixel snap, before the area test (the mirror does the same) */ U[v] = uv; Z[v] = tz; }
  SV3 o; o.pos = float4(2, 2, 2, 1); o.uv = float2(0, 0); o.tz = 0; o.key = 1; o.fl = 0u;
  float area = (P[1].x - P[0].x) * (P[2].y - P[0].y) - (P[2].x - P[0].x) * (P[1].y - P[0].y);
  float2 lo = min(P[0], min(P[1], P[2])), hi = max(P[0], max(P[1], P[2])); float2 bb = clamp(ceil(hi), 0, sw - 1) - clamp(floor(lo), 0, sw - 1) + 1;
  if (!ok || !(abs(area) >= 1e-9) || bb.x * bb.y > sw.x * sw.y * 0.25) return o;   // behind / degenerate / a sheet across the whole view (the mirror's rule)
  float nomA = (sw.x / dsz.x) * (sw.y / dsz.y) * G3 * G3 * 0.5; bool sheet = abs(area) > R3_SHEET * nomA || (ninf != 0 && ninf != 3); bool fgT = nfg >= 2;
  uint vi = k % 3u; o.pos = float4(P[vi].x / sw.x * 2.0 - 1.0, 1.0 - P[vi].y / sw.y * 2.0, 0.5, 1.0); o.uv = U[vi]; o.tz = ninf != 0 ? 0.0 : Z[vi]; o.key = K[vi];
  o.fl = 1u | (sheet ? 2u : 0u) | (fgT ? 4u : 0u) | (ninf != 0 ? 8u : 0u) | (worldDetail ? 16u : 0u); return o; }
struct SO3 { float4 c : SV_Target0; float d : SV_Depth; };
SO3 seedps(SV3 i) { SO3 o;
  if((i.fl&16u)!=0u){bool b=r3src();float2 t;float tz;float z=r3z(b,int2(i.uv*float2(r3dsz(b))));
    if(!r3map(b,i.uv,z,false,t,tz)) discard;
    float2 e=t*sz.xy*0.5-i.pos.xy;if(dot(e,e)>0.5625) discard;}
  bool fgT = (i.fl & 4u) != 0u; o.d = fgT ? min(0.5, i.key) : max(0.5, i.key); o.c = float4(i.uv, (i.fl & 8u) != 0u ? 1e30 : i.tz, (float)(i.fl & 7u) + o.d * 0.999); return o; }
// At world silhouettes finish the guide's three steps, using its existing stale
// tolerance. Preserve the established foreground/hand early exit: continuing
// across a hero edge can switch surface ownership and regress hand coverage.
bool r3smooth(bool b,int2 st,float z,bool fg) {
 if(fg || !r3enabled(4194304u)) return true;
 bool smooth=true,anyFg=false;
 const bool hero=b ? (which&4096u)!=0u : (which&2048u)!=0u;
 const bool finite=z<1e29;
 const float nearZ=b ? bP.w : aP.w;
 [unroll] for(int y=-1;y<=1;y++) [unroll] for(int x=-1;x<=1;x++){
   const float raw=r3d(b,st+int2(x,y));
   const float zn=raw>1e-7 ? nearZ/raw : 1e30;
   anyFg=anyFg || (hero ? (asuint(raw)&32u)!=0u : zn<R3_BAND);
   smooth=smooth && ((zn<1e29)==finite) && (!finite || abs(zn-z)<=z*R3_STALE+0.01);
 }
 return anyFg || smooth;
}
// Refinement needs distance and foreground ownership from the same depth texel.
float r3refineSample(bool b, int2 st, out bool fg) {
  const float raw = r3d(b, st);
  const float z = raw > 1e-7 ? (b ? bP.w : aP.w) / raw : 1e30;
  const bool hero = b ? (which & 4096u) != 0u : (which & 2048u) != 0u;
  fg = hero ? (asuint(raw) & 32u) != 0u : z < R3_BAND;
  return z;
}
struct C3 { bool have, ok, fg; float2 su; float tz, err, sz; };
C3 r3refine(bool b, float2 t, float2 s0, float tol) { C3 c; c.have = false; c.ok = false; c.fg = false; c.su = float2(0, 0); c.tz = 1e30; c.err = 1e9; c.sz = 1e30; float2 s = s0; int2 dsz = r3dsz(b);
  if (tprm3.w > 0.0) {   // 0.18.67 R3-8: tprm3.w = afw_r3_early_px - the refinement stops once a step lands within it
  [loop] for (int i = 0; i <= R3_REFINE; i++) { int2 st = clamp(int2(s * float2(dsz)), int2(0, 0), dsz - 1); bool fg; float z = r3refineSample(b, st, fg); float2 m; float tz; if (!r3map(b, s, z, fg, m, tz)) return c;
    float2 e = (t - m) * sz.xy; c.have = true; c.su = s; c.tz = tz; c.sz = z; c.err = sqrt(dot(e, e)); c.fg = fg; if (i == R3_REFINE || (c.err <= tprm3.w && r3smooth(b,st,z,fg))) break; s = saturate(s + (t - m)); }
  } else {   // 0.18.71 audit 0321 FIX 8c: afw_r3_early_px 0 = the guide's 3 steps in their own constant-trip loop (the 0.18.66 code, bit for bit)
  [loop] for (int i = 0; i <= R3_REFINE; i++) { int2 st = clamp(int2(s * float2(dsz)), int2(0, 0), dsz - 1); bool fg; float z = r3refineSample(b, st, fg); float2 m; float tz; if (!r3map(b, s, z, fg, m, tz)) return c;
    float2 e = (t - m) * sz.xy; c.have = true; c.su = s; c.tz = tz; c.sz = z; c.err = sqrt(dot(e, e)); c.fg = fg; if (i == R3_REFINE) break; s = saturate(s + (t - m)); }
  }
  c.ok = c.err <= tol; return c; }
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
  C3 c = r3refine(b, t, sok ? sd.xy : t, tol);
  // Guide pass 3: a consistent background hit may still have slid off a nearer
  // surface. The miss-only optimization is separately reversible for A/B cost.
  if (sok && (!c.ok || !r3enabled(134217728u)) && (((sf & 2u) != 0u) || (c.have && sd.z < 1e29 && c.tz > sd.z * 1.05 + 0.01))) {
    int2 nb[4] = { int2(-1, 0), int2(1, 0), int2(0, -1), int2(0, 1) }; int bi = -1; float bk = 2.0; float4 bs = float4(0, 0, 0, 0);
    [unroll] for (int j = 0; j < 4; j++) { int2 a2 = q + nb[j]; if (any(a2 < 0) || any(a2 >= sw)) continue; float4 s2 = r3seed(b, a2); uint f2 = (uint)floor(s2.w);
      if ((f2 & 1u) != 0u && (f2 & 2u) == 0u) { float k2 = (s2.w - floor(s2.w)) / 0.999; if (k2 < bk) { bk = k2; bi = j; bs = s2; } } }
    if (bi >= 0) { C3 c2 = r3refine(b, t, bs.xy, tol); if (c2.ok && (!c.ok || c2.tz < c.tz)) c = c2; } }
  if(r3enabled(131072u) && c.have && !c.fg) {
    int2 dsz=r3dsz(b), center=int2(c.su*float2(dsz));
    float3 origin=b?rotT(bR0,bR1,bR2,dP.xyz-bP.xyz):rotT(aR0,aR1,aR2,dP.xyz-aP.xyz);
    float3 worldRay=rotR(dR0,dR1,dR2,ray(dT,t));
    float3 direction=b?rotT(bR0,bR1,bR2,worldRay):rotT(aR0,aR1,aR2,worldRay);
    // With coincident source/target origins, projection is depth-independent.
    // If the exact ray lands in the already accepted source texel, a neighboring
    // depth sample cannot cover it. Preserve the search for all translated views.
    if(c.ok && all(origin==float3(0,0,0)) && direction.z < -0.00001 &&
       all(int2(floor(proj(b?bT:aT,direction)*float2(dsz)))==center))return c;
    bool search=true;
    if(c.ok) {
      float nearest=0, farthest=1e30;
      uint allocationW,allocationH;if(b)DS.GetDimensions(allocationW,allocationH);else DA.GetDimensions(allocationW,allocationH);
      float2 inverseExtent=1.0/float2(allocationW,allocationH);
      bool gatherInterior=all(center>=int2(2,2)) && all(center+int2(3,3)<dsz);
      [unroll]for(int gy=0;gy<3;gy++)[unroll]for(int gx=0;gx<3;gx++) {
        float4 d=r3depthGather(b,center+int2(-1+gx*2,-1+gy*2),inverseExtent,gatherInterior);
        nearest=max(nearest,max(max(d.x,d.y),max(d.z,d.w)));
        farthest=min(farthest,min(min(d.x,d.y),min(d.z,d.w)));
      }
      // A ridge needs an opposite farther neighbor. At least one of those
      // neighbors is inside this 6x6 gather footprint for every searched 5x5
      // texel. A smooth depth range therefore cannot contain an accepted ridge.
      // The slightly looser bound preserves the later 5% + 1cm exact test.
      float zn=nearest>1e-7?(b?bP.w:aP.w)/nearest:1e30;
      float zf=farthest>1e-7?(b?bP.w:aP.w)/farthest:1e30;
      search=nearest>(b?bP.w:aP.w)/c.sz*1.000001 && zf>zn*1.049+0.009;
    }
    if(search && direction.z < -0.00001) {
      float z0=r3z(b,center);
      if(!c.ok && r3thinWorld(b,center,z0)) {
        float distance=(-z0-origin.z)/direction.z;
        float2 uv=proj(b?bT:aT,origin+direction*distance);
        if(!(distance>0) || any(int2(floor(uv*float2(dsz)))!=center))c.have=false;
      }
      // An accepted texel holds the projection of this pixel's ray, so its square
      // meets the ray's image: the line A x + B y + C = 0 in texels (the plane
      // through the source eye and the ray). Walk the 5x5 block along that line,
      // a step per texel on its major axis, at most three texels across; the
      // texels it misses would all be rejected below. Accepting needs a nearer
      // point on the same ray, so the walk's order keeps the result.
      float4 sT=b?bT:aT;float3 n=cross(origin,direction);
      float lA=n.x*(sT.y-sT.x)/float(dsz.x),lB=-n.y*(sT.z-sT.w)/float(dsz.y),lC=dot(n,float3(sT.x,sT.z,-1.0));
      bool hx=abs(lB)>=abs(lA);float la=hx?lA:lB,lb=hx?lB:lA;int cM=hx?center.x:center.y,cm=hx?center.y:center.x;
      bool hasLine=abs(lb)>1e-30;
      [loop]for(int i=-2;i<=2;i++) {
        int k0=cm-2,k1=cm+2;
        [branch] if(hasLine) { float m0=-(la*float(cM+i)+lC)/lb,m1=-(la*float(cM+i+1)+lC)/lb;
          k0=max(k0,(int)floor(clamp(min(m0,m1)-0.1,float(cm-3),float(cm+3))));k1=min(k1,(int)floor(clamp(max(m0,m1)+0.1,float(cm-3),float(cm+3)))); }
        [loop]for(int k=k0;k<=k1;k++) {
        int2 p=hx?int2(cM+i,k):int2(k,cM+i);if(any(p<0)||any(p>=dsz))continue;
        float dep=r3d(b,p);float z=dep>1e-7?(b?bP.w:aP.w)/dep:1e30;
        bool hero=b?(which&4096u)!=0u:(which&2048u)!=0u;
        bool fg=hero?(asuint(dep)&32u)!=0u:z<R3_BAND;
        if(fg || z>=1e29 || (c.ok && z>=c.sz))continue;
        float distance=(-z-origin.z)/direction.z;if(!(distance>0))continue;
        float2 uv=proj(b?bT:aT,origin+direction*distance);
        if(any(int2(floor(uv*float2(dsz)))!=p))continue;
        // Most neighboring depth planes do not cover this ray. Reject those
        // before the four extra ridge reads (same acceptance, less edge cost).
        if(!r3thinWorld(b,p,z))continue;
        float2 mapped;float tz;if(!r3map(b,uv,z,false,mapped,tz)||(c.ok && !(tz<c.tz)))continue;
        c.have=true;c.ok=true;c.fg=false;c.su=uv;c.sz=z;c.tz=tz;c.err=0;
      }}
    }
  }
  return c; }
// Decode flags before filtering; interpolating the packed float destroys bits.
float r3cover(bool b,float2 uv) {
  float2 p=uv*float2(r3dsz(b))-0.5;int2 q=int2(floor(p));float2 f=frac(p);
  float a=cover(r3d(b,q)),c=cover(r3d(b,q+int2(1,0)));
  float d=cover(r3d(b,q+int2(0,1))),e=cover(r3d(b,q+int2(1,1)));
  return lerp(lerp(a,c,f.x),lerp(d,e,f.x),f.y);
}
float3 r3plain(bool b, float2 su) { return b ? CB.SampleLevel(S0, su, 0).rgb : CA.SampleLevel(S0, su, 0).rgb; }
// afw_r3_world_color_footprint (policy bit 30, default ON; CPU mirror afwseed.h worldColorFootprint): a WORLD point whose
// bilinear colour footprint straddles a drawn-hand boundary must not import the hand's taps (capture11: the untinted hand outline).
// Only with the image's real hero mask; foreground, unknown mask or an all-world footprint keep the guide's plain bilinear sample
// (guide 7.5) bit for bit; no surviving weight falls back to the plain sample. Depth / mask reads are point reads.
// Called once, after the ladder, under [branch]: when the policy is off the ladder costs exactly what it did.
float3 r3footprint(bool b, float2 su, float3 plain) {
  float cw, ch; if (b) CB.GetDimensions(cw, ch); else CA.GetDimensions(cw, ch);
  float2 cs = float2(cw, ch), p = su * cs - 0.5, p0 = floor(p), f = p - p0; float2 ds = float2(r3dsz(b)); int2 cm = int2(cs) - 1;
  int2 t[4]; float w[4]; bool hand[4]; bool rejected = false;
  [unroll] for (int i = 0; i < 4; i++) { int2 o = int2(i & 1, i >> 1); w[i] = (o.x != 0 ? f.x : 1.0 - f.x) * (o.y != 0 ? f.y : 1.0 - f.y);
    t[i] = clamp(int2(p0) + o, int2(0, 0), cm); hand[i] = w[i] > 0.0 && r3fg(b, int2((float2(t[i]) + 0.5) * ds / cs)); rejected = rejected || hand[i]; }
  if (!rejected) return plain;
  float3 sum = float3(0, 0, 0); float wt = 0.0;
  [unroll] for (int j = 0; j < 4; j++) if (w[j] > 0.0 && !hand[j]) { sum += (b ? CB.Load(int3(t[j], 0)).rgb : CA.Load(int3(t[j], 0)).rgb) * w[j]; wt += w[j]; }
  return wt > 1e-6 ? sum / wt : plain; }
float3 r3heldW(float2 su, float z, bool fg) { float3 P = bP.xyz + rotR(bR0, bR1, bR2, ray(bT, su)) * z; return fg ? r3grip(P) : P; }
bool r3toA(float3 Pw, out float2 u, out float z) { float3 q = rotT(aR0, aR1, aR2, Pw - aP.xyz); u = float2(-1, -1); z = 0; if (!(-q.z > 1e-5)) return false; u = proj(aT, q); z = -q.z; return true; }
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
  int2 p[2]={int2(f.su*sz2.xy),int2(h.su*sz2.zw)};
  int2 offsets[4]={int2(-1,0),int2(1,0),int2(0,-1),int2(0,1)};
  [unroll]for(int b=0;b<2;b++)[unroll]for(int i=0;i<4;i++){
    float z=r3z(b!=0,p[b]+offsets[i]);float center=b!=0?h.sz:f.sz;
    if(!r3fg(b!=0,p[b]+offsets[i]) || abs(z-center)>0.01*center+0.001)return false;
  }
  return true;
}
// One pixel's decision at the target point P (pixels): the candidate the ladder takes, not its colour. P is a pixel centre in the
// full-size compose, the centre of a 2 x 2 block in the half-size decision pass (afw_r3_half). false = the native layer's own texel
// (resolve 1's answer). smp: P is the beat line's 1-in-256 sample (its counters).
struct R3D { uint cls; bool wb, wf, have; float2 wu; float tz; };
bool r3decide(float2 P, bool smp, out R3D r) {
  r.cls = 7u; r.wb = false; r.wf = true; r.have = false; r.wu = float2(0, 0); r.tz = 1e30;
  float2 ud = P / sz.xy; int2 px = int2(P); int2 mx = int2(sz.zw) - 1; int2 m = min(int2(ud * sz.zw), mx);
  bool layerOn = hprm.x > 0.5;   // 0.18.57 R3-3: the game's native hero layer is present in this warp (eye B's own hands drawn this tick)
  if (layerOn) { uint v = MA.Load(int3(m, 0)); if (v > 3u && (v & 2u) != 0u) { if (smp) InterlockedAdd(CNT[19], 1u); return false; } }   // 0.18.57 R3-3 (audit 2119 note 9a): the layer's OWN texel only (was +-2 map texels: the ring round the hands - the owner's outline - went to resolve 1's ladder uncounted); counted
  float tol = R3_TOLMUL * max(1.0, sz.x / sz2.x); C3 cF = r3cand(false, px, ud, tol);
  // A valid fresh foreground wins unconditionally when own-eye still shading
  // and the native layer are off. Do not refine/validate a held candidate that
  // cannot affect this pixel. Preserve class-0 tint, counters and output depth.
  [branch] if (r3enabled(67108864u) && !layerOn && cF.ok && cF.fg && (hprm.w >= -0.5 || (hprm.w < -1.5 && !r3movingPossible(cF)))) {
    if(smp) InterlockedAdd(CNT[8],1u);
    r.cls = 0u; r.wu = cF.su; r.have = true; r.tz = cF.tz; return true;
  }
  C3 cH = r3cand(true, px, ud, tol);
  bool stale = false; if (cH.have && cH.err < R3_NEARMISS && cH.sz < 1e29) { float2 uf; float mz; if (r3toA(r3heldW(cH.su, cH.sz, cH.fg), uf, mz) && all(uf >= 0.0) && all(uf < 1.0)) { int2 f = int2(uf * sz2.xy);
      float limit = mz * (1.0 + R3_STALE) + 0.01;
      float zc = r3z(false, f); float zn = min(1e30, zc);
      // The center is part of the minimum. If it alone rules out stale,
      // fourteen neighboring depth reads cannot change the decision.
      [branch] if (!r3enabled(536870912u) || zn > limit) {
        [unroll] for (int dy = -1; dy <= 1; dy++) [unroll] for (int dx = -2; dx <= 2; dx++)
          if (dx != 0 || dy != 0) zn = min(zn, r3z(false, f + int2(dx, dy)));
        stale = !r3fg(false, f) && zn > limit;
      }
      // afw_r3_fresh_hand_owns (policy bit 31; mirror afwseed.h): the held image called this sample WORLD, but the point
      // lies ON the hand the fresh image draws there (its drawn mask, the same distance). The held mask missed it - a rim
      // texel, a renderer it does not know - and the ladder then painted the OLD hand beside the new one as untinted
      // class 1: the displaced second hand outline. Hands come from the fresh image (guide 9, rule 1): not from here.
      // World BEHIND the fresh hand (the hand nearer than the point) is untouched - guide 9.8 rule 3 stays as written.
      if (r3enabled(2147483648u) && !cH.fg && (which & 6144u) == 6144u && r3fg(false, f) && abs(zc - mz) <= mz * 0.03 + 0.02) stale = true;
      } }
  // Camera reprojection cannot advance independently animated world pixels.
  // Prefer a valid fresh WORLD sample only where the held image explicitly
  // carries the game's moving mask; preserve own-eye shading everywhere else.
  if (r3enabled(16777216u) && tprm2.w > 0.5 && cH.have && !cH.fg && cF.ok && !cF.fg &&
      (asuint(r3d(true, int2(cH.su * sz2.zw))) & 16u) != 0u) stale = true;
  // The cover nibble marks the engine's transparent pass, not a guessed hue.
  // On agreeing world surfaces, prefer this tick's effects and erase the old
  // effect's footprint too. Do not replace a nearer held occluder or a hand.
  if (r3enabled(33554432u) && (which&16u)!=0u && prm2.w>0.0 && prm4.w>0.5 && cF.ok && cH.ok && !cF.fg && !cH.fg &&
      abs(cF.tz-cH.tz)<=R3_STALE*min(cF.tz,cH.tz)+0.01) {
    float coverage=max(r3cover(false,cF.su),r3cover(true,cH.su));
    if(coverage>0.0 && coverage>=prm5.x) stale=true;
  }
  bool freshNearer = cF.ok && cH.ok && cF.tz < cH.tz * (1.0 - R3_STALE);
  bool edgeBand = ud.x < 0.25 || ud.x > 0.75 || ud.y < 0.25 || ud.y > 0.75;
  // Only the held-foreground rule consumes this visibility test.
  bool hiddenHeldForeground = false;
  [branch] if (!layerOn && cH.ok && cH.fg && !stale && (edgeBand || r3gm() != 0u)) {
    float2 uf; float mz;
    hiddenHeldForeground = true;
    if (r3toA(r3heldW(cH.su, cH.sz, true), uf, mz) && all(uf >= 0.0) && all(uf < 1.0))
      hiddenHeldForeground = r3z(false, int2(uf * sz2.xy)) < mz * (1.0 - R3_STALE) - 0.005;
  }
  int cls = 7; bool hv = false; float tz = 1e30; bool wb = false, wf = true; float2 wu = float2(0, 0);   /* the chosen sample: source, uv, foreground (wf true = no footprint) */
  // 0.18.57 R3-3 (plan 0c.1, audit 2119 note 9b): with the native layer present it IS the hands - rules 1 / 2 only where it is missing, and
  // no fresh / held foreground texel may land outside it as "world" (a second hand); counted (CNT[20])
  bool fgOut = layerOn && ((cF.ok && cF.fg) || (cH.ok && cH.fg));
  if (smp && fgOut) InterlockedAdd(CNT[20], 1u);
  if (!layerOn && hprm.w < -0.5 && cF.ok && cF.fg && cH.ok && cH.fg && !stale && (hprm.w > -1.5 ? abs(cH.tz-cF.tz)<=0.03*cF.tz+0.005 : r3movingOwn(cF,cH))) { cls=4;hv = true; wb = true; wu = cH.su; wf = cH.fg;tz=cH.tz;if(smp)InterlockedAdd(CNT[22],1u); }
  else if (!layerOn && cF.ok && cF.fg) { cls = 0; hv = true; wb = false; wu = cF.su; wf = cF.fg; tz = cF.tz; }
  else if (hiddenHeldForeground) { cls = 4;   /* 0.18.61: anywhere on the held hands once moved by grips (guide 7 rule 2) */ hv = true; wb = true; wu = cH.su; wf = cH.fg; tz = cH.tz; }
  else if (cH.ok && !cH.fg && !stale && !freshNearer) { cls = 1; hv = true; wb = true; wu = cH.su; wf = cH.fg; tz = cH.tz; }
  else if (cH.have && !cH.ok && !cH.fg && cH.err < R3_NEARMISS && !stale && cF.ok && !cF.fg && cF.tz > cH.tz * (1.0 + R3_STALE)) { cls = 6; hv = true; wb = true; wu = cH.su; wf = cH.fg; tz = cH.tz; }
  else if (cF.ok && !(layerOn && cF.fg)) { cls = 2; hv = true; wb = false; wu = cF.su; wf = cF.fg; tz = cF.tz; }
  else if (cH.ok && !stale && !(layerOn && cH.fg)) { cls = 3; hv = true; wb = true; wu = cH.su; wf = cH.fg; tz = cH.tz; }
  else { bool wF = cF.have && !cF.fg && cF.err < R3_NEARMISS, wH = cH.have && !cH.fg && !stale && cH.err < R3_NEARMISS;
    if (wF || wH) { bool useH = wH && (!wF || cH.err <= cF.err); cls = 6; hv = true; wb = useH; wu = useH ? cH.su : cF.su; wf = useH ? cH.fg : cF.fg; tz = useH ? cH.tz : cF.tz; }
    else { float bz = -1.0; int bs = -1; float2 bu = float2(0, 0); int offs[6] = { 4, 8, 16, 32, 64, 128 }; int2 sw = int2(sz.xy) / 2;
      bool lastF=cF.have && cF.err<R3_NEARMISS && (!cF.fg || r3enabled(2097152u)) && !(layerOn && cF.fg);
      bool lastH=cH.have && cH.err<R3_NEARMISS && !stale && (!cH.fg || r3enabled(2097152u)) && !(layerOn && cH.fg);
      // Reuse the ordinary row search: no second search body/register set.
      // The first six distances always run; farther distances only repair black.
      [loop] for (int distance=4;distance<max(129,(int)sz.x);distance*=2) {
        if(distance>=256 && (!r3enabled(268435456u)||bs>=0||lastF||lastH))break;
        [unroll] for (int sg = -1; sg <= 1; sg += 2) { int pxx = px.x + sg * distance; if (pxx < 0 || pxx >= (int)sz.x) continue; int2 q = int2(min(pxx / 2, sw.x - 1), min(px.y / 2, sw.y - 1));
        [unroll] for (int si = 0; si < 2; si++) { float4 s = r3seed(si == 1, q); uint f = (uint)floor(s.w); if ((f & 1u) == 0u || (f & 4u) != 0u || (f & 2u) != 0u || r3fg(si == 1, int2(s.xy * float2(r3dsz(si == 1))))) continue; float zz = s.z < 1e29 ? s.z : 1e30; if (zz > bz) { bz = zz; bs = si; bu = s.xy; } } }
      }
      // Preserve the guide's row fill first. A horizontal occluder can hide the
      // whole row, so only an unanswered row searches above/below for WORLD.
      if (r3enabled(262144u) && bs < 0) [loop] for (int oi=0;oi<6;oi++) [unroll] for(int sg=-1;sg<=1;sg+=2) {
        int yy=px.y+sg*offs[oi]; if(yy<0 || yy>=(int)sz.y) continue;
        int2 q=int2(min(px.x/2,sw.x-1),min(yy/2,sw.y-1));
        [unroll] for(int si=0;si<2;si++) {float4 s=r3seed(si==1,q);uint f=(uint)floor(s.w);
          if((f&1u)==0u || (f&6u)!=0u || r3fg(si==1,int2(s.xy*float2(r3dsz(si==1))))) continue;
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
            if((f&1u)==0u || (f&6u)!=0u || r3fg(si==1,int2(s.xy*float2(r3dsz(si==1)))))continue;
            float zz=s.z<1e29?s.z:1e30;if(zz>bz){bz=zz;bs=si;bu=s.xy;}
          }
        }
      if (bs >= 0) { float cw, ch; if (bs == 1) CB.GetDimensions(cw, ch); else CA.GetDimensions(cw, ch); float2 bq = (floor(bu * float2(cw, ch)) + 0.5) / float2(cw, ch); cls = 5; hv = true; wb = bs == 1; wu = bq; wf = false; tz = bz; }
      else if ((cF.have && cF.err<R3_NEARMISS && (!cF.fg || r3enabled(2097152u)) && !(layerOn && cF.fg)) || (cH.have && cH.err<R3_NEARMISS && !stale && (!cH.fg || r3enabled(2097152u)) && !(layerOn && cH.fg))) { bool useH = cH.have && cH.err<R3_NEARMISS && !stale && (!cH.fg || r3enabled(2097152u)) && !(layerOn && cH.fg) && (!cF.have || cF.err>=R3_NEARMISS || (!r3enabled(2097152u) && cF.fg) || (layerOn && cF.fg) || cH.err < cF.err); cls = 7;   /* 0.18.58 R3-5 (audit 2119 note 10, 1819 6a): last resort is bounded by the same near-miss tolerance; never display an arbitrarily misplaced sample */ hv = true; wb = useH; wu = useH ? cH.su : cF.su; wf = useH ? cH.fg : cF.fg; tz = useH ? cH.tz : cF.tz; } } }
  if (smp) InterlockedAdd(CNT[8u + (uint)cls], 1u);   // the beat line: 1 pixel in 256 per class
  if (smp && cls == 7 && !(cF.have && cF.err<R3_NEARMISS && (!cF.fg || r3enabled(2097152u)) && !(layerOn && cF.fg)) && !(cH.have && cH.err<R3_NEARMISS && !stale && (!cH.fg || r3enabled(2097152u)) && !(layerOn && cH.fg))) InterlockedAdd(CNT[21], 1u);   // 0.18.60 audit 2317 note 9: class 7 with no candidate at all (black) apart from the last resort
  if (smp && cls != 1 && cls != 0 && cH.have && !cH.fg) InterlockedAdd(CNT[!cH.ok ? 16u : stale ? 17u : 18u], 1u);   // 0.18.56 audit 2119 note 8: why the held world was not taken (none within tolerance / stale / the fresh one nearer)
  r.cls = (uint)cls; r.wb = wb; r.wf = wf; r.have = hv; r.wu = wu; r.tz = tz; return true; }
float3 r3shade(R3D d) {
  float3 c = d.have ? r3plain(d.wb, d.wu) : float3(0, 0, 0);
  [branch] if (d.have && !d.wf && r3enabled(1073741824u) && (d.wb ? (which & 4096u) != 0u : (which & 2048u) != 0u)) c = r3footprint(d.wb, d.wu, c);   // afw_r3_world_color_footprint: world shading without hand-marked colour taps
  if ((((int)(prm.y + 0.5)) & 1) != 0) { float3 tc[8] = { float3(0, 0.8, 0), float3(0.5, 0.5, 0.5), float3(0.1, 0.3, 1), float3(1, 0.1, 0.1), float3(1, 1, 0), float3(1, 0, 1), float3(0, 1, 1), float3(0, 0, 0) }; if (d.cls != 1u) c = lerp(c, tc[d.cls], 0.5); }   // the tint (guide 14.2): green F hands, none H world, blue F world, red H fallback, yellow H hands unseen, magenta fill, cyan near-miss, black none
  return c; }
PO r3out(R3D d) { float3 c = r3shade(d); return po((which & 1u) != 0u ? lin(c) : c, d.tz < 1e29 ? dP.w / d.tz : 0.0); }
PO ps3(float4 pos : SV_Position) { R3D d; if (!r3decide(pos.xy, ((uint)(pos.x) & 15u) == 0u && ((uint)(pos.y) & 15u) == 0u, d)) return ps(pos); return r3out(d); }
// afw_r3_half: the ladder runs once per 2 x 2 block (ps3d, at the seed maps' size) - the depth it reads is the render's, about 0.67 x the output
// per axis, so the full-size ladder decided every surface ~2.2 times. The compose (ps3h) interpolates the four decisions round each pixel and keeps
// the result only where all four took the same candidate kind from the same image and the interpolated source point, checked and corrected once
// as r3refine does, lands within 0.5 px of the pixel; anywhere else (silhouettes, fills, the native layer) the pixel runs the full ladder.
// Decision texel (RGBA16_UINT): source uv in 1/65535, -, cls | 8 held image | 16 foreground | 32 a candidate | 64 the layer's.
Texture2D<uint4> DEC : register(t11);
uint4 ps3d(float4 pos : SV_Position) : SV_Target0 { const uint2 h = (uint2)pos.xy; R3D d; const bool own = r3decide(pos.xy * 2.0, (h.x & 7u) == 0u && (h.y & 7u) == 0u, d);
  return uint4((uint)round(saturate(d.wu.x) * 65535.0), (uint)round(saturate(d.wu.y) * 65535.0), 0u, d.cls | (d.wb ? 8u : 0u) | (d.wf ? 16u : 0u) | (d.have ? 32u : 0u) | (own ? 0u : 64u)); }
PO ps3h(float4 pos : SV_Position) {
  const int2 hm = int2(sz.xy) / 2 - 1; const float2 g = pos.xy * 0.5 - 0.5, f = frac(g); const int2 i0 = int2(floor(g));
  const uint4 q0 = DEC.Load(int3(clamp(i0, int2(0, 0), hm), 0)), q1 = DEC.Load(int3(clamp(i0 + int2(1, 0), int2(0, 0), hm), 0));
  const uint4 q2 = DEC.Load(int3(clamp(i0 + int2(0, 1), int2(0, 0), hm), 0)), q3 = DEC.Load(int3(clamp(i0 + int2(1, 1), int2(0, 0), hm), 0));
  R3D d; d.cls = q0.w & 7u; d.wb = (q0.w & 8u) != 0u; d.wf = (q0.w & 16u) != 0u; d.have = true; d.wu = float2(0, 0); d.tz = 1e30;
  bool fast = (q0.w & 96u) == 32u && d.cls <= 4u && q1.w == q0.w && q2.w == q0.w && q3.w == q0.w;   // a real candidate of one kind (no fill, near miss or last resort)
  [branch] if (fast) {
    const float2 dsz = float2(r3dsz(d.wb)), ud = pos.xy / sz.xy; const float2 u0 = q0.xy / 65535.0, u1 = q1.xy / 65535.0, u2 = q2.xy / 65535.0, u3 = q3.xy / 65535.0;
    fast = all(abs(u1 - u0) * dsz <= 4.0) && all(abs(u2 - u0) * dsz <= 4.0) && all(abs(u3 - u0) * dsz <= 4.0);   // one surface: neighbouring decisions ~1.3 texels apart
    float2 s = lerp(lerp(u0, u1, f.x), lerp(u2, u3, f.x), f.y);
    [unroll] for (int i = 0; i < 2 && fast; i++) { bool fg; const float z = r3refineSample(d.wb, clamp(int2(s * dsz), int2(0, 0), int2(dsz) - 1), fg); float2 m; float tz;
      fast = fg == d.wf && r3map(d.wb, s, z, fg, m, tz); const float2 e = (ud - m) * sz.xy;
      if (fast && dot(e, e) <= 0.25) { d.wu = s; d.tz = tz; break; }
      fast = fast && i == 0; s = saturate(s + (ud - m)); } }
  if (!fast) { if (((uint)(pos.x) & 15u) == 0u && ((uint)(pos.y) & 15u) == 0u) InterlockedAdd(CNT[23], 1u); if (!r3decide(pos.xy, false, d)) return ps(pos); }   // CNT[23]: the full ladder's share (the decisions counted the classes)
  return r3out(d); }
)HLSL"

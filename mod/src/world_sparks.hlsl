// World collision spark overlay. Canonical shader source; see world_sparks_math.h for attribution.
cbuffer C:register(b0){float4 streak[4];float4 look[2];float4 flash;float4 info;float4 box;float4 depth;float4 tailDepth;float4 occ;}
Texture2D<float> scene:register(t0);
Texture2D<float4> capture:register(t1);
// The preferred spray is a game particle. This shader is only responsible
// for the small backup spray if no game particle started. Estimate reflected
// light at the wound, never from a composited eye, and share it across eyes.
float3 incident(int2 xy) {
 float3 c=capture.Load(int3(xy,0)).rgb;
 if(flash.w<1.5)return pow(saturate(c),2.2);
 if(flash.w<3)return saturate(c);
 // HDR10, as used by the eye blit. Only a low-frequency light estimate,
 // so do the chromatic adaptation after averaging and bound hot highlights.
 float3 n=pow(saturate(c),1.0/78.84375);
 return saturate((10000.0/flash.w)*pow(max(n-.8359375,0)/(18.8515625-18.6875*n),1.0/.1593017578125));
}
float3 woundLight(){
 if(!(flash.w>0))return float3(.34,.32,.32);
 int2 p=int2(flash.xy);
 int r=int(flash.z);
 float3 a=incident(p),b=incident(p+int2(r,0)),c=incident(p-int2(r,0));
 float3 d=incident(p+int2(0,r)),e=incident(p-int2(0,r));
 // Remove the brightest and darkest tap (e.g. metal glint or shadow).
 float3 l=(a+b+c+d+e-min(a,min(min(b,c),min(d,e)))-max(a,max(max(b,c),max(d,e))))/3;
 float y=saturate(dot(l,float3(.213,.715,.072)));
 return .044+.956*sqrt(saturate(lerp(y.xxx,l,.27)*2.3));
}
struct V{float4 pos:SV_POSITION;float2 place:TEXCOORD0;nointerpolation float3 tint:TEXCOORD1;};
V vs(uint id:SV_VertexID){
 V o;o.place=float2((id&1)?box.z:box.x,(id&2)?box.w:box.y);
 o.pos=float4(o.place.x/info.x,o.place.y,0,1);
 o.tint=1;
 [branch]if(info.w>1.5)o.tint=woundLight();
 return o;
}
bool hidden(float z,float sceneZ){return occ.x>0&&z>0&&sceneZ>occ.x/max(.01,z-.015);}
float4 ps(V i):SV_TARGET{
 float sceneZ=0;if(occ.x>0){
   // place interpolates across this view, including subrects in larger eye images.
   float2 uv=saturate(float2(.5+.5*i.place.x/info.x,.5-.5*i.place.y));
   uint2 xy=min(uint2(uv*occ.yz),uint2(occ.yz)-1);sceneZ=scene.Load(int3(xy,0));
 }
 float3 light=0;float bloodAlpha=0;
 for(uint k=0;k<4;k++){float2 lookK=(k&1u)?look[k>>1].zw:look[k>>1].xy;
  if(lookK.y>0){float2 ab=streak[k].zw-streak[k].xy;
   float t=saturate(dot(i.place-streak[k].xy,ab)/max(dot(ab,ab),1e-8));
   float z=1/max(1e-5,lerp(1/max(.01,tailDepth[k]),1/max(.01,depth[k]),t));if(hidden(z,sceneZ))continue;
   float2 off=i.place-(streak[k].xy+ab*t);float r=max(lookK.x,info.y);float d=dot(off,off)/(r*r);
   if(info.w>1.5){
    // A fast drop tapers into a thin tail. A foreshortened trajectory
    // keeps its rounded bead. Composite as liquid, with no additive glow.
    float stretch=saturate(dot(ab,ab)/(16*r*r));
    // Neck down along the filament between the head and the small
    // secondary bead so the fan does not read as parallel laser lines.
    float bulb=1-smoothstep(.01,.19,abs(t-.23));
    float radius=r*lerp(1,.14+.86*smoothstep(.43,.94,t)+.34*bulb,stretch);
    float2 q=off/radius;
    float edge=clamp(.00195/radius,.07,1.0);
    float coverage=1-smoothstep(1-edge,1+edge,length(q));
    float a=(1-bloodAlpha)*lookK.y*coverage;
    float body=1-saturate(dot(q,q));
    float2 glint=q-float2(-.26,.32);
    float shine=saturate(1-5*dot(glint,glint))*t;
    float3 tint=lerp(float3(.045,.0014,.0024),float3(.139,.0032,.0058),body);
    light+=a*i.tint*(tint+float3(.037,.015,.012)*shine*shine);
    bloodAlpha+=a;
    continue;
   }
   if(info.w>.5){
    float edge=clamp(.00195/r,.07,1.0);
    float coverage=1-smoothstep(1-edge,1+edge,sqrt(d));
    bloodAlpha+=coverage*lookK.y*(1-bloodAlpha);
    continue;
   }
   light+=(float3(1,.85,.5)*exp(-d)+float3(1,.4,.05)*(.35*exp(-d/9)))*(lookK.y*lerp(.2,1,t));}}
 if(info.w>1.5)return float4(light,bloodAlpha);
 if(info.w>.5)return float4(float3(.32,.009,.013)*bloodAlpha,bloodAlpha);
 if(flash.w>0&&!hidden(info.z,sceneZ)){float2 off=(i.place-flash.xy)/max(flash.z,1e-5);float d=dot(off,off);
  light+=flash.w*(float3(1,.95,.8)*exp(-12*d)+float3(1,.55,.15)*(.5*exp(-3*d)));}
 // Premultiplied transparent projection. No scene-color/history modifications.
 float a=saturate(max(light.r,max(light.g,light.b)));return float4(min(light,a),a);
}
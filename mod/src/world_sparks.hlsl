// World collision spark overlay. Canonical shader source; see world_sparks_math.h for attribution.
cbuffer C:register(b0){float4 streak[4];float4 look[2];float4 flash;float4 info;float4 box;float4 depth;float4 tailDepth;float4 occ;}
Texture2D<float> scene:register(t0);
struct V{float4 pos:SV_POSITION;float2 place:TEXCOORD0;};
V vs(uint id:SV_VertexID){V o;o.place=float2((id&1)?box.z:box.x,(id&2)?box.w:box.y);o.pos=float4(o.place.x/info.x,o.place.y,0,1);return o;}
bool hidden(float z,float sceneZ){return occ.x>0&&z>0&&sceneZ>occ.x/max(.01,z-.015);}
float4 ps(V i):SV_TARGET{
 float sceneZ=0;if(occ.x>0){
   // place interpolates across this view, including subrects in larger eye images.
   float2 uv=saturate(float2(.5+.5*i.place.x/info.x,.5-.5*i.place.y));
   uint2 xy=min(uint2(uv*occ.yz),uint2(occ.yz)-1);sceneZ=scene.Load(int3(xy,0));
 }
 float3 light=0;float bloodAlpha=0;
 for(int k=0;k<4;k++){float2 lookK=(k&1)?look[k/2].zw:look[k/2].xy;
  if(lookK.y>0){float2 ab=streak[k].zw-streak[k].xy;
   float t=saturate(dot(i.place-streak[k].xy,ab)/max(dot(ab,ab),1e-8));
   float z=1/max(1e-5,lerp(1/max(.01,tailDepth[k]),1/max(.01,depth[k]),t));if(hidden(z,sceneZ))continue;
   float2 off=i.place-(streak[k].xy+ab*t);float r=max(lookK.x,info.y);float d=dot(off,off)/(r*r);
   if(info.w>.5){
    float edge=clamp(.00195/r,.07,1.0);
    float coverage=1-smoothstep(1-edge,1+edge,sqrt(d));
    bloodAlpha+=coverage*lookK.y*(1-bloodAlpha);
    continue;
   }
   light+=(float3(1,.85,.5)*exp(-d)+float3(1,.4,.05)*(.35*exp(-d/9)))*(lookK.y*lerp(.2,1,t));}}
 if(info.w>.5)return float4(float3(.32,.009,.013)*bloodAlpha,bloodAlpha);
 if(flash.w>0&&!hidden(info.z,sceneZ)){float2 off=(i.place-flash.xy)/max(flash.z,1e-5);float d=dot(off,off);
  light+=flash.w*(float3(1,.95,.8)*exp(-12*d)+float3(1,.55,.15)*(.5*exp(-3*d)));}
 // Premultiplied transparent projection. No scene-color/history modifications.
 float a=saturate(max(light.r,max(light.g,light.b)));return float4(min(light,a),a);
}
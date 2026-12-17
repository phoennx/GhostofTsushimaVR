// Spectator output only. All vectors use OpenXR right/up/-forward space.
Texture2D<float4> images[2] : register(t0);
Texture2D<float> depths[2] : register(t2);
Texture2D<float4> hud : register(t4);
SamplerState linearClamp : register(s0);
struct Eye {float4 row[3];float4 bounds;float4 depth;};
cbuffer Scene : register(b0){Eye eyes[2];float4 view;float4 aperture;}
cbuffer Quad : register(b1){float4 clipCorners[4];float4 rectUV;float4 tint;float4 flags;}
cbuffer Cutouts : register(b2){float4 cut[18];}
struct Vary {float4 pos:SV_Position;float2 uv:TEXCOORD0;};
Vary sceneVS(uint id:SV_VertexID){
    Vary v;float2 u=float2((id<<1)&2,id&2);v.pos=float4(u*float2(2,-2)+float2(-1,1),0,1);v.uv=u;return v;
}
Vary quadVS(uint id:SV_VertexID){
    Vary v;v.pos=clipCorners[id];v.uv=rectUV.xy+float2(id&1,id>>1)*rectUV.zw;return v;
}
float2 eyeUV(float3 p,float4 f){
    float2 slope=p.xy/max(-p.z,.000001);return float2((slope.x-f.x)/(f.y-f.x),(f.z-slope.y)/(f.z-f.w));
}
bool inside(float2 uv){return all(uv>=0)&&all(uv<1);}
struct Hit {float2 uv,background;float distance;bool valid,covered;};
Hit hit(float3 dest,int e){
    Eye c=eyes[e];Hit h=(Hit)0;h.distance=1e15;
    float3 dir=float3(dot(c.row[0].xyz,dest),dot(c.row[1].xyz,dest),dot(c.row[2].xyz,dest));
    float3 origin=float3(c.row[0].w,c.row[1].w,c.row[2].w);
    h.background=eyeUV(dir,c.bounds);h.uv=h.background;h.covered=dir.z<0&&inside(h.uv);
    if(!h.covered)return h;
    if(c.depth.y<1||c.depth.z<1||c.depth.x<=0){h.valid=true;return h;}
    float t=1e15;
    [unroll] for(int step=0;step<4;step++){
        int2 size=int2(c.depth.yz);
        int2 px=clamp(int2(h.uv*size),int2(0,0),size-1);
        float d=e==0?depths[0].Load(int3(px,0)):depths[1].Load(int3(px,0));
        if(!isfinite(d)||d<0)return h;
        if(d<=1e-7){h.valid=step==0;h.uv=h.background;return h;}
        float next=(-c.depth.x/d-origin.z)/dir.z;
        if(!(next>.001))return h;
        float2 uv=eyeUV(origin+dir*next,c.bounds);
        if(!inside(uv))return h;
        if(step && abs(next-t)<max(.002,next*.015)){h.distance=next;h.uv=uv;h.valid=true;return h;}
        h.uv=uv;t=next;
    }
    return h;
}
float3 encodeSRGB(float3 rgb){
    return lerp(12.92*max(rgb,0),1.055*pow(max(rgb,0),1./2.4)-.055,step(.0031308,rgb));
}
float4 sampleEye(int e,float2 uv){
    float4 c=e==0?images[0].SampleLevel(linearClamp,uv,0):images[1].SampleLevel(linearClamp,uv,0);
#ifdef GOTVR_AFW_RECORDER_PQ
    [branch] if(eyes[e].depth.w<0)c=eyeHDR(c,-eyes[e].depth.w);
#else
    if(eyes[e].depth.w>.5)c.rgb=encodeSRGB(c.rgb);
#endif
    return c;
}
struct CapturedEye {float4 color:SV_Target0;float depth:SV_Target1;};
CapturedEye capturePS(Vary v) {
    CapturedEye result;
    result.color=sampleEye(0,v.uv);
    int2 size=int2(eyes[0].depth.yz);
    result.depth=0;
    if(all(size>0))result.depth=depths[0].Load(int3(clamp(int2(v.uv*size),0,size-1),0));
    return result;
}
// An eye owns the middle of the recording. Transfer its weight across the
// final 0.08 projection tangents of its nasal field, in head space. Both
// the game-side fallback and the post-headset compositor use this same seam.
float primaryWeight(float2 leftUV,float2 rightUV,bool leftOK,bool rightOK,bool preferRight){
    if(!rightOK)return 1;
    if(!leftOK)return 0;
    const float band=.08;
    float left=saturate((1-leftUV.x)*(eyes[0].bounds.y-eyes[0].bounds.x)/band);
    float right=saturate(rightUV.x*(eyes[1].bounds.y-eyes[1].bounds.x)/band);
    if(preferRight)left*=1-right;else right*=1-left;
    return left/max(left+right,1e-6);
}
bool frameY(inout float y){
    if(aperture.w<=aperture.z)return true;
    if(y<aperture.z||y>=aperture.w)return false;
    y=lerp(aperture.x,aperture.y,(y-aperture.z)/(aperture.w-aperture.z));
    return true;
}
float4 scenePS(Vary v):SV_Target {
    if(!frameY(v.uv.y))return float4(0,0,0,1);
    // Flat scenes already include the game background. Swapchain alpha
    // is unspecified and must not erase a map on a capture surface.
    if(view.w>.5)return float4(sampleEye(0,eyes[0].bounds.xy+v.uv*eyes[0].bounds.zw).rgb,1);
    float3 ray=float3((2*v.uv.x-1)*view.x,(1-2*v.uv.y)*view.y,-1);
    Hit a=hit(ray,0);
    if(view.z<1.5)return sampleEye(0,a.valid?a.uv:a.background);
    Hit b=hit(ray,1);
    if(!a.covered&&!b.covered)return float4(0,0,0,1);
    bool metric=eyes[0].depth.x>0&&eyes[1].depth.x>0;
    // A nearer surface owns a depth discontinuity. A color-only stereo pair
    // remains usable when either depth buffer is unavailable.
    if(metric&&a.valid&&b.valid){
        float threshold=max(.003,.025*min(a.distance,b.distance));
        if(a.distance+threshold<b.distance)return sampleEye(0,a.uv);
        if(b.distance+threshold<a.distance)return sampleEye(1,b.uv);
    }
    bool left=a.valid||(!b.valid&&a.covered),right=b.valid||(!a.valid&&b.covered);
    float weight=primaryWeight(a.background,b.background,left,right,view.z>2.5);
    if(weight<=0)return sampleEye(1,b.valid?b.uv:b.background);
    if(weight>=1)return sampleEye(0,a.valid?a.uv:a.background);
    return lerp(sampleEye(1,b.valid?b.uv:b.background),sampleEye(0,a.valid?a.uv:a.background),weight);
}
float4 quadPS(Vary v):SV_Target {
    [loop] for(int i=0;i<(int)flags.y;i++)
        if(all(v.uv>=cut[i].xy)&&all(v.uv<cut[i].zw))discard;
    if(flags.z>.5)return float4(tint.rgb*tint.a,tint.a);
    float4 c=hud.SampleLevel(linearClamp,v.uv,0);
    if(flags.w>.5)c.rgb=encodeSRGB(c.rgb);
    if(flags.x>.5)c.rgb*=c.a;
    return c;
}
Texture2D<float4> desktopSource:register(t5);
Vary blitVS(uint id:SV_VertexID){
    Vary v=sceneVS(id);v.uv.y=.5+(v.uv.y-.5)*clipCorners[0].x;return v;
}
// This is the final desktop picture, after HUD blending.
float4 blitPS(Vary v):SV_Target{return float4(desktopSource.SampleLevel(linearClamp,v.uv,0).rgb,1);}
// Drawn with D3D12_COLOR_WRITE_ENABLE_ALPHA on the opaque XR theatre layer.
float4 theatreAlphaPS():SV_Target{return float4(0,0,0,1);}

// Used only for the recorder copy of a flat cinema image. Draw the same
// game rectangle through quadVS. The host keeps the actual theatre intact.
#ifdef GOTVR_OBS_THEATRE
float4 theatreCopyPS(Vary v):SV_Target {
    float4 color=desktopSource.SampleLevel(linearClamp,v.uv,0);
    if(tint.z>0)color=eyeHDR(color,tint.z);
    else if(tint.x>.5)
        color.rgb=lerp(color.rgb/12.92,pow(max((color.rgb+.055)/1.055,0),2.4),step(.04045,color.rgb));
    if(tint.y>.5)color.rgb=encodeSRGB(color.rgb);
    return float4(color.rgb,1);
}
#endif

Texture2D<float4> desktopOther:register(t6);
float4 desktopWidePS(Vary v):SV_Target {
    if(!frameY(v.uv.y))return float4(0,0,0,1);
    float3 ray=float3((2*v.uv.x-1)*view.x,(1-2*v.uv.y)*view.y,-1);
    float3 l=float3(dot(eyes[0].row[0].xyz,ray),dot(eyes[0].row[1].xyz,ray),dot(eyes[0].row[2].xyz,ray));
    float3 r=float3(dot(eyes[1].row[0].xyz,ray),dot(eyes[1].row[1].xyz,ray),dot(eyes[1].row[2].xyz,ray));
    float2 uvL=eyeUV(l,eyes[0].bounds),uvR=eyeUV(r,eyes[1].bounds);
    bool left=l.z<0&&inside(uvL),right=r.z<0&&inside(uvR);
    if(view.z<1.5)return left?desktopSource.SampleLevel(linearClamp,uvL,0):float4(0,0,0,1);
    if(!left&&!right)return float4(0,0,0,1);
    float weight=primaryWeight(uvL,uvR,left,right,view.z>2.5);
    if(weight<=0)return desktopOther.SampleLevel(linearClamp,uvR,0);
    if(weight>=1)return desktopSource.SampleLevel(linearClamp,uvL,0);
    return lerp(desktopOther.SampleLevel(linearClamp,uvR,0),desktopSource.SampleLevel(linearClamp,uvL,0),weight);
}

#ifdef GOTVR_AFW_RECORDER_PQ
// Same target as the game window. The sRGB XR SRV decodes Rec.709 on read.
// A native sample receives the exact XR grading before linear seam blending.
float3 afwPq(float3 l, float white) {
    float3 n=float3(dot(l,float3(.62740944,.32926025,.04327189)),
                    dot(l,float3(.06912484,.91954861,.01132077)),
                    dot(l,float3(.01642336,.08804785,.89561671)));
    float3 v=pow(saturate(n*(white*.0001)),.1593017578125);
    return pow((.8359375+18.8515625*v)/(1+18.6875*v),78.84375);
}
float4 afwScenePqPS(Vary v):SV_Target {
    float3 rgb=scenePS(v).rgb;
    return float4(afwPq(rgb,abs(eyes[0].depth.w)),1);
}
#endif

// The optional display overlays: settings, placement, sight marks and painting.
//   hud_katana_v2  health, resolve, stance and carried items along the drawn blade
//   hud_ranged_v2  the game's own ammo panel below the bow's ammo icon while you look at it
//   hud_sight_v2   a ring where the arrow crosses the bow's line, with optional drop marks
// Pure: no game, OpenXR or Windows access, so tools/review_display.cpp covers all of it.
// Points are metres in one OpenXR LOCAL space: x right, y up, -z forward.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

namespace display_v2 {
// ---- settings (all read only; nothing here ever writes the settings file) ----
struct Settings {
    bool katana=false,ranged=false,sight=false,drop=false;
    int sightSize=100,sightOpacity=90;       // percent
    int rangedDelayMs=250,rangedOpacity=80;  // milliseconds, percent
    bool any()const{return katana||ranged||sight;}
};
inline int clampInt(int v,int low,int high){return v<low?low:v>high?high:v;}
// get(key, fallback) returns the integer stored for the key, or the fallback when it is absent.
template<class Get> Settings readSettings(Get get){
    Settings s;
    s.katana=get(L"hud_katana_v2",0)>0;
    s.ranged=get(L"hud_ranged_v2",0)>0;
    s.sight=get(L"hud_sight_v2",0)>0;
    s.drop=get(L"hud_sight_drop",0)>0;
    s.sightSize=clampInt(get(L"hud_sight_size",100),50,200);
    s.sightOpacity=clampInt(get(L"hud_sight_opacity",90),15,100);
    s.rangedDelayMs=clampInt(get(L"hud_ranged_delay_ms",250),0,2000);
    s.rangedOpacity=clampInt(get(L"hud_ranged_opacity",80),10,100);
    return s;
}

// ---- vectors ----
inline float dot(const float a[3],const float b[3]){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
inline bool finite3(const float v[3]){return std::isfinite(v[0])&&std::isfinite(v[1])&&std::isfinite(v[2]);}
inline void sub(const float a[3],const float b[3],float out[3]){for(int i=0;i<3;++i)out[i]=a[i]-b[i];}
inline void cross(const float a[3],const float b[3],float out[3]){
    const float x=a[1]*b[2]-a[2]*b[1],y=a[2]*b[0]-a[0]*b[2],z=a[0]*b[1]-a[1]*b[0];
    out[0]=x;out[1]=y;out[2]=z;
}
inline bool normalize(float v[3]){
    const float n=std::sqrt(dot(v,v));
    if(!std::isfinite(n)||n<1e-5f)return false;
    for(int i=0;i<3;++i)v[i]/=n;
    return true;
}
inline float distance(const float a[3],const float b[3]){float d[3];sub(a,b,d);return std::sqrt(dot(d,d));}
inline void rotate(const float q[4],const float v[3],float out[3]){
    const float t[3]={2*(q[1]*v[2]-q[2]*v[1]),2*(q[2]*v[0]-q[0]*v[2]),2*(q[0]*v[1]-q[1]*v[0])};
    const float r[3]={v[0]+q[3]*t[0]+q[1]*t[2]-q[2]*t[1],v[1]+q[3]*t[1]+q[2]*t[0]-q[0]*t[2],v[2]+q[3]*t[2]+q[0]*t[1]-q[1]*t[0]};
    std::memcpy(out,r,sizeof r);
}
// The rotation whose local x, y and z axes are the given unit vectors.
inline void axesToQuat(const float x[3],const float y[3],const float z[3],float q[4]){
    const float t=x[0]+y[1]+z[2];
    if(t>0){const float s=std::sqrt(t+1)*2;q[3]=.25f*s;q[0]=(y[2]-z[1])/s;q[1]=(z[0]-x[2])/s;q[2]=(x[1]-y[0])/s;}
    else if(x[0]>y[1]&&x[0]>z[2]){const float s=std::sqrt(1+x[0]-y[1]-z[2])*2;q[3]=(y[2]-z[1])/s;q[0]=.25f*s;q[1]=(y[0]+x[1])/s;q[2]=(z[0]+x[2])/s;}
    else if(y[1]>z[2]){const float s=std::sqrt(1+y[1]-x[0]-z[2])*2;q[3]=(z[0]-x[2])/s;q[0]=(y[0]+x[1])/s;q[1]=.25f*s;q[2]=(z[1]+y[2])/s;}
    else{const float s=std::sqrt(1+z[2]-x[0]-y[1])*2;q[3]=(x[1]-y[0])/s;q[0]=(z[0]+x[2])/s;q[1]=(z[1]+y[2])/s;q[2]=.25f*s;}
    const float n=std::sqrt(q[0]*q[0]+q[1]*q[1]+q[2]*q[2]+q[3]*q[3]);
    for(int i=0;i<4;++i)q[i]=n>1e-6f?q[i]/n:(i==3?1.f:0.f);
}
struct Quad{bool ok=false;float center[3]{},q[4]{0,0,0,1},width=0,height=0;};

// ---- the blade ----
static constexpr float kBladeStart=.05f,kBladeWidth=.30f,kBladeLift=.012f;
inline bool sameBlade(const float guardA[3],const float tipA[3],const float guardB[3],const float tipB[3]){
    return distance(guardA,guardB)<.0015f && distance(tipA,tipB)<.0015f;
}
// The reading direction: +1 runs from guard to tip, -1 from tip to guard. The dead zone
// keeps text from flipping back and forth on an upright blade. Both eyes use one answer.
inline int bladeSide(const float guard[3],const float tip[3],const float viewRight[3],int side){
    float axis[3];sub(tip,guard,axis);
    if(!finite3(axis)||!finite3(viewRight)||!normalize(axis))return side<0?-1:1;
    const float reading=dot(axis,viewRight);
    if(side<0)return reading>.15f?1:-1;
    return reading<-.15f?-1:1;
}
// A strip lying along the blade from just above the guard, turned about the blade to
// face the eye.
inline Quad bladeQuad(const float guard[3],const float tip[3],const float eye[3],float aspect,int side){
    Quad out;
    if(!finite3(guard)||!finite3(tip)||!finite3(eye)||!(aspect>.5f))return out;
    float axis[3];sub(tip,guard,axis);
    const float length=std::sqrt(dot(axis,axis));
    if(!(length>.25f&&length<1.6f)||!normalize(axis))return out;
    out.width=std::fmin(kBladeWidth,length-kBladeStart-.05f);
    if(out.width<.12f)return Quad{};
    out.height=out.width/aspect;
    for(int i=0;i<3;++i)out.center[i]=guard[i]+axis[i]*(kBladeStart+.5f*out.width);
    float face[3];sub(eye,out.center,face);
    const float range=std::sqrt(dot(face,face));
    if(!(range>.12f&&range<3.f))return Quad{};
    const float along=dot(face,axis);
    for(int i=0;i<3;++i)face[i]-=axis[i]*along;
    // Looking down the blade there is no surface left to read.
    if(std::sqrt(dot(face,face))<.21f*range||!normalize(face))return Quad{};
    float x[3],y[3];
    for(int i=0;i<3;++i)x[i]=axis[i]*(side<0?-1.f:1.f);
    cross(face,x,y);
    if(!normalize(y))return Quad{};
    for(int i=0;i<3;++i)out.center[i]+=face[i]*kBladeLift;
    axesToQuat(x,y,face,out.q);
    out.ok=true;
    return out;
}

// ---- looking at something for a while ----
struct Dwell{
    bool shown=false;float in=0,out=0;
    bool step(bool looking,float seconds,float showAfter,float hideAfter=.35f){
        if(!(seconds>0))seconds=0;
        if(looking){out=0;in+=seconds;if(in>=showAfter)shown=true;}
        else{in=0;out+=seconds;if(out>=hideAfter)shown=false;}
        return shown;
    }
    void clear(){*this=Dwell{};}
};
inline bool lookingAt(const float eye[3],const float headQ[4],const float point[3],float degrees,float farthest){
    const float ahead[3]={0,0,-1};float forward[3],to[3];
    rotate(headQ,ahead,forward);sub(point,eye,to);
    const float range=std::sqrt(dot(to,to));
    if(!std::isfinite(range)||range<.05f||range>farthest)return false;
    return dot(forward,to)>=range*std::cos(degrees*.01745329f);
}

// ---- the ammo panel ----
// The world UI set already carries the small ammo icon (kind 5) and the whole ammo panel
// (kind 7, published only so that its rectangle is cut from the room HUD). The throw arc
// can also publish a kind 7, so take the one that contains the icon.
template<class Piece> bool ammoPanel(const Piece *pieces,uint32_t count,int &icon,int &panel){
    icon=panel=-1;
    for(uint32_t i=0;i<count;++i)if(pieces[i].kind==5&&pieces[i].size[0]>.001f){icon=int(i);break;}
    if(icon<0)return false;
    const auto &a=pieces[icon];
    const int cx=a.px[0]+a.px[2]/2,cy=a.px[1]+a.px[3]/2;
    for(uint32_t i=0;i<count;++i){
        const auto &b=pieces[i];
        if(b.kind!=7||b.px[2]<8||b.px[3]<8||cx<b.px[0]||cy<b.px[1]||cx>=b.px[0]+b.px[2]||cy>=b.px[1]+b.px[3])continue;
        const float ratio=b.size[1]/b.size[0];
        if(!std::isfinite(ratio)||ratio<.2f||ratio>3.f)continue;
        panel=int(i);return true;
    }
    return false;
}
// A published rectangle (x, y, width, height) that lies wholly in the image it is read from.
inline bool rectInside(const int32_t r[4],uint64_t width,uint64_t height){
    return r[0]>=0&&r[1]>=0&&r[2]>0&&r[3]>0&&uint64_t(r[0])+uint64_t(r[2])<=width&&uint64_t(r[1])+uint64_t(r[3])<=height;
}
// Upright and facing the eye, as the host turns its other world UI.
inline bool facing(const float at[3],const float eye[3],float x[3],float y[3],float z[3]){
    sub(eye,at,z);if(!normalize(z))return false;
    x[0]=z[2];x[1]=0;x[2]=-z[0];
    if(!normalize(x)){x[0]=1;x[1]=x[2]=0;}
    cross(z,x,y);return normalize(y);
}
static constexpr float kAmmoWidth=.17f;
// Below the icon: above it the panel would sit between the eye and what the bow points at.
inline Quad ammoQuad(const float icon[3],float iconHeight,float heightOverWidth,const float eye[3]){
    Quad out;float x[3],y[3],z[3];
    if(!finite3(icon)||!finite3(eye)||!(iconHeight>=0&&iconHeight<1)||!facing(icon,eye,x,y,z))return out;
    out.width=kAmmoWidth;out.height=kAmmoWidth*heightOverWidth;
    const float down=.5f*(iconHeight+out.height)+.012f;
    for(int i=0;i<3;++i)out.center[i]=icon[i]-y[i]*down;
    axesToQuat(x,y,z,out.q);out.ok=true;
    return out;
}

// ---- the sight ----
// The game raises the arrow just enough to carry to bow_zero_m. The angle between the
// arrow and the bow's line, logged for 65 shots at full power (the note in gotvr.cpp's
// hAim: .5-.7 degrees for 49 m, 1.0-1.2 for 80 m), gives .00023 radians per metre.
// That is gravity / (2 * speed squared) without knowing either of them.
static constexpr float kArrowRise=2.3e-4f;
// Height above the bow's line at `metres`, per metre travelled. The rise is chosen for
// full speed; a weaker draw then flies slower at the same rise.
inline float dropSlope(float metres,float zero,float power){
    return kArrowRise*(zero-metres/(power*power));
}
struct Mark{float x=0,y=0;int metres=0;};      // metres right / up of the ring, on its plane
struct Sight{
    bool ok=false;float center[3]{},x[3]{},y[3]{},z[3]{},range=0;
    Mark mark[3];int marks=0;
};
// The ring follows the configured zero. Drop marks follow the effective zero of this draw.
// A negative arrowZero uses the configured zero.
inline Sight aimSight(const float hand[3],const float direction[3],const float eye[3],float zero,float power,bool drop,float arrowZero=-1){
    Sight out;float line[3]={direction[0],direction[1],direction[2]};
    if(!finite3(hand)||!finite3(eye)||!finite3(line)||!normalize(line)||!std::isfinite(zero)||zero<0)return out;
    const float at=zero>0?std::fmin(80.f,std::fmax(3.f,zero)):25.f;
    for(int i=0;i<3;++i)out.center[i]=hand[i]+line[i]*at;
    if(!facing(out.center,eye,out.x,out.y,out.z))return out;
    out.range=distance(out.center,eye);
    if(!(out.range>1.f))return out;
    out.ok=true;
    // With no sight-in distance of our own the game picks one, and the rise is unknown.
    if(!drop||!(zero>0)||!std::isfinite(power)||!(power>=.05f&&power<=1.f))return out;
    const float meets=arrowZero>0&&std::isfinite(arrowZero)?std::fmin(80.f,std::fmax(3.f,arrowZero)):at;
    static constexpr int distances[]={10,20,30,40,50,60,80,100,120,150};
    // A full draw is nearly flat, so only distances that can be told apart get a mark.
    const float gap=out.range*.005f;float last=0;
    for(int metres:distances){
        // Before this the arrow is still above the line.
        if(float(metres)<meets*power*power*1.25f||out.marks>=3)continue;
        const float slope=dropSlope(float(metres),meets,power);
        if(slope<-.17f)break;                   // under 10 degrees; farther marks only fall more
        float to[3];
        for(int i=0;i<3;++i)to[i]=hand[i]+line[i]*float(metres)-eye[i];
        to[1]+=float(metres)*slope;
        // Seen from the eye, not from the hand: put the mark where its sight line meets the ring's plane.
        const float depth=-dot(to,out.z);
        if(!(depth>1.f))continue;
        const float k=out.range/depth,y=dot(to,out.y)*k;
        if(!(y<=last-gap))continue;
        Mark &m=out.mark[out.marks++];
        m.x=dot(to,out.x)*k;m.y=last=y;m.metres=metres;
    }
    return out;
}

// ---- layers ----
// Optional layers only take what is left once every existing layer has its place.
inline uint32_t spareLayers(uint32_t used,uint32_t limit,uint32_t capacity,uint32_t keepFree=1){
    const uint32_t top=limit<capacity?limit:capacity;
    return top>used+keepFree?top-used-keepFree:0;
}

// ---- painting: premultiplied 0xAARRGGBB, the colour order of the other painted overlays ----
struct Color{float r=1,g=1,b=1,a=1;};
struct Canvas{
    uint32_t *px=nullptr;int w=0,h=0;
    void clear(){std::memset(px,0,size_t(w)*size_t(h)*4);}
    void put(int x,int y,const Color &c,float coverage){
        const float a=c.a*(coverage<0?0:coverage>1?1:coverage);
        if(a<=0||x<0||y<0||x>=w||y>=h)return;
        uint32_t &p=px[size_t(y)*size_t(w)+size_t(x)];
        const float keep=1-a;
        const auto mix=[&](int shift,float value){
            const float v=float((p>>shift)&255u)*keep+value*a*255.f+.5f;
            return uint32_t(v<0?0:v>255?255:v)<<shift;
        };
        p=mix(24,1.f)|mix(16,c.r)|mix(8,c.g)|mix(0,c.b);
    }
    // Fill where the signed distance is negative, with a one-pixel soft edge.
    template<class Distance> void fill(float x0,float y0,float x1,float y1,const Color &c,Distance d){
        const int ax=x0<1?0:int(x0)-1,ay=y0<1?0:int(y0)-1;
        const int bx=x1+2>float(w)?w:int(x1)+2,by=y1+2>float(h)?h:int(y1)+2;
        for(int y=ay;y<by;++y)for(int x=ax;x<bx;++x)put(x,y,c,.5f-d(float(x)+.5f,float(y)+.5f));
    }
    void line(float x0,float y0,float x1,float y1,float radius,const Color &c){
        const float dx=x1-x0,dy=y1-y0,n=dx*dx+dy*dy;
        fill(std::fmin(x0,x1)-radius,std::fmin(y0,y1)-radius,std::fmax(x0,x1)+radius,std::fmax(y0,y1)+radius,c,[=](float x,float y){
            float t=n>0?((x-x0)*dx+(y-y0)*dy)/n:0;t=t<0?0:t>1?1:t;
            return std::hypot(x-x0-dx*t,y-y0-dy*t)-radius;
        });
    }
    void disc(float cx,float cy,float r,const Color &c){
        fill(cx-r,cy-r,cx+r,cy+r,c,[=](float x,float y){return std::hypot(x-cx,y-cy)-r;});
    }
    void ring(float cx,float cy,float r,float half,const Color &c){
        fill(cx-r-half,cy-r-half,cx+r+half,cy+r+half,c,[=](float x,float y){return std::fabs(std::hypot(x-cx,y-cy)-r)-half;});
    }
    void box(float x0,float y0,float x1,float y1,float corner,const Color &c){
        if(!(x1>x0&&y1>y0))return;
        const float cx=.5f*(x0+x1),cy=.5f*(y0+y1),hx=.5f*(x1-x0)-corner,hy=.5f*(y1-y0)-corner;
        fill(x0,y0,x1,y1,c,[=](float x,float y){
            const float dx=std::fabs(x-cx)-hx,dy=std::fabs(y-cy)-hy;
            return std::hypot(std::fmax(dx,0.f),std::fmax(dy,0.f))+std::fmin(std::fmax(dx,dy),0.f)-corner;
        });
    }
};
// Seven strokes per digit, so no font is needed. Returns the width drawn.
inline float number(Canvas &c,float x,float y,float height,int value,const Color &color){
    static constexpr uint8_t strokes[10]={0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};
    static constexpr float ends[7][4]={{0,0,1,0},{1,0,1,.5f},{1,.5f,1,1},{0,1,1,1},{0,.5f,0,1},{0,0,0,.5f},{0,.5f,1,.5f}};
    value=clampInt(value,0,999);
    int digits[3],n=0;
    do{digits[n++]=value%10;value/=10;}while(value&&n<3);
    const float width=height*.52f,step=height*.80f,radius=height*.075f;
    for(int i=0;i<n;++i){
        const float left=x+float(i)*step;const uint8_t on=strokes[digits[n-1-i]];
        for(int s=0;s<7;++s)if(on>>s&1)
            c.line(left+ends[s][0]*width,y+ends[s][1]*height,left+ends[s][2]*width,y+ends[s][3]*height,radius,color);
    }
    return float(n-1)*step+width;
}
inline Color stanceColor(int stance){
    switch(stance){
    case 0:return{.93f,.74f,.36f,1};
    case 1:return{.42f,.70f,.98f,1};
    case 2:return{.56f,.88f,.62f,1};
    case 3:return{.80f,.68f,.98f,1};
    case 4:return{.96f,.36f,.32f,1};
    default:return{.75f,.72f,.66f,1};
    }
}
// Our own simple shapes, not the game's art: a peak, waves, streaks, a crescent, a mask.
inline void stanceGlyph(Canvas &c,float cx,float cy,float r,int stance){
    const Color color=stanceColor(stance);const float s=r*.13f;
    if(stance==0){
        c.line(cx-r,cy+.8f*r,cx-.05f*r,cy-.85f*r,s,color);c.line(cx-.05f*r,cy-.85f*r,cx+r,cy+.8f*r,s,color);
        c.line(cx-r,cy+.8f*r,cx+r,cy+.8f*r,s,color);
    }else if(stance==1){
        for(int row=-1;row<=1;++row)for(int i=0;i<12;++i){
            const float a=float(i)/12,b=float(i+1)/12;
            c.line(cx+r*(2*a-1),cy+r*(.6f*float(row)+.18f*std::sin(a*12.566f)),cx+r*(2*b-1),cy+r*(.6f*float(row)+.18f*std::sin(b*12.566f)),s,color);
        }
    }else if(stance==2){
        c.line(cx-r,cy-.55f*r,cx+.55f*r,cy-.55f*r,s,color);c.line(cx-.7f*r,cy,cx+r,cy,s,color);c.line(cx-r,cy+.55f*r,cx+.3f*r,cy+.55f*r,s,color);
        c.line(cx+.55f*r,cy-.55f*r,cx+.8f*r,cy-.85f*r,s,color);c.line(cx+.3f*r,cy+.55f*r,cx+.55f*r,cy+.85f*r,s,color);
    }else if(stance==3){
        c.fill(cx-r,cy-r,cx+r,cy+r,color,[=](float x,float y){
            return std::fmax(std::hypot(x-cx,y-cy)-r,.80f*r-std::hypot(x-cx-.48f*r,y-cy+.16f*r));
        });
    }else if(stance==4){
        c.ring(cx,cy,.88f*r,s,color);
        c.line(cx-.5f*r,cy-.18f*r,cx-.16f*r,cy-.02f*r,s,color);c.line(cx+.5f*r,cy-.18f*r,cx+.16f*r,cy-.02f*r,s,color);
        c.line(cx-.3f*r,cy+.45f*r,cx+.3f*r,cy+.45f*r,s,color);
    }
}
// What the mod carries: 0 kunai, then smoke, sticky and black powder bombs, wind chime, firecracker.
enum : int32_t { ItemNone=-1,ItemKunai=0,ItemSmoke=1,ItemSticky=2,ItemPowder=3,ItemChime=4,ItemCracker=5 };
inline void itemGlyph(Canvas &c,float cx,float cy,float r,int kind,const Color &color){
    const float s=r*.14f;
    switch(kind){
    case ItemKunai:
        c.line(cx-.15f*r,cy+.15f*r,cx+.75f*r,cy-.75f*r,r*.2f,color);c.line(cx-.15f*r,cy+.15f*r,cx-.6f*r,cy+.6f*r,s,color);
        c.ring(cx-.78f*r,cy+.78f*r,.2f*r,s*.7f,color);break;
    case ItemSmoke:
        c.disc(cx-.4f*r,cy+.25f*r,.42f*r,color);c.disc(cx+.35f*r,cy+.3f*r,.45f*r,color);c.disc(cx,cy-.3f*r,.5f*r,color);break;
    case ItemSticky:
        c.disc(cx,cy,.55f*r,color);
        for(int i=0;i<6;++i){const float a=float(i)*1.0472f;c.line(cx+.5f*r*std::cos(a),cy+.5f*r*std::sin(a),cx+.95f*r*std::cos(a),cy+.95f*r*std::sin(a),s,color);}
        break;
    case ItemPowder:
        c.disc(cx-.1f*r,cy+.2f*r,.68f*r,color);c.line(cx+.35f*r,cy-.3f*r,cx+.7f*r,cy-.8f*r,s,color);break;
    case ItemChime:
        c.line(cx-.6f*r,cy+.35f*r,cx-.35f*r,cy-.6f*r,s,color);c.line(cx+.6f*r,cy+.35f*r,cx+.35f*r,cy-.6f*r,s,color);
        c.line(cx-.35f*r,cy-.6f*r,cx+.35f*r,cy-.6f*r,s,color);c.line(cx-.6f*r,cy+.35f*r,cx+.6f*r,cy+.35f*r,s,color);
        c.disc(cx,cy+.7f*r,.2f*r,color);break;
    case ItemCracker:
        for(int i=-1;i<=1;++i)c.line(cx-.6f*r,cy+.55f*r*float(i),cx+.6f*r,cy+.55f*r*float(i),r*.18f,color);
        break;
    default:break;
    }
}
struct BladeItem{
    int kind=ItemNone,count=-1;
    bool operator==(const BladeItem &o)const{return kind==o.kind&&count==o.count;}
};
// Whole steps only, so the image is repainted when something visible changes.
struct BladeView{
    bool vitals=false,low=false;int health=0,resolve=0,resolveMax=0,stance=-1;BladeItem item[2];
    bool empty()const{return !vitals&&stance<0&&item[0].kind<0&&item[1].kind<0;}
    bool operator==(const BladeView &o)const{
        return vitals==o.vitals&&low==o.low&&health==o.health&&resolve==o.resolve&&resolveMax==o.resolveMax&&
               stance==o.stance&&item[0]==o.item[0]&&item[1]==o.item[1];
    }
};
static constexpr int kBladeW=512,kBladeH=64,kHealthSteps=280,kResolveSteps=4;
inline void setVitals(BladeView &v,bool ok,float hp,float hpMax,float res,float resMax,float low){
    v.vitals=ok&&std::isfinite(hp)&&std::isfinite(hpMax)&&hpMax>0;
    v.low=false;v.health=v.resolve=v.resolveMax=0;
    if(!v.vitals)return;
    const float f=std::fmin(1.f,std::fmax(0.f,hp/hpMax));
    v.health=int(f*kHealthSteps+.5f);
    if(hp>0&&!v.health)v.health=1;
    v.low=f>0&&f<low;
    if(std::isfinite(res)&&std::isfinite(resMax)&&resMax>=1&&resMax<=30){
        v.resolveMax=clampInt(int(resMax+.5f),1,12);
        v.resolve=clampInt(int(std::fmax(0.f,res)*kResolveSteps+.01f),0,v.resolveMax*kResolveSteps);
    }
}
// An unknown count is left out: a wrong zero would read as "none left".
inline BladeItem itemView(int kind,int count,int capacity){
    BladeItem out;
    if(kind<ItemKunai||kind>ItemCracker||count<0||capacity==0)return out;
    out.kind=kind;out.count=clampInt(count,0,99);
    return out;
}
inline void paintBlade(Canvas &c,const BladeView &v){
    c.clear();
    c.box(1,1,float(c.w-1),float(c.h-1),14,{.05f,.045f,.045f,.62f});
    if(v.stance>=0)stanceGlyph(c,32,32,19,v.stance);
    if(v.vitals){
        const float x0=66,x1=x0+kHealthSteps;
        c.box(x0-2,12,x1+2,30,5,{.25f,.21f,.17f,.9f});
        const Color bar=v.low?Color{.86f,.20f,.16f,1}:Color{.93f,.90f,.83f,1};
        if(v.health)c.box(x0,14,x0+float(v.health),28,std::fmin(4.f,float(v.health)*.5f),bar);
        for(int i=0;i<v.resolveMax;++i){
            const float x=x0+9+float(i)*23.5f;const int part=clampInt(v.resolve-i*kResolveSteps,0,kResolveSteps);
            c.ring(x,46,7.5f,1.2f,{.78f,.63f,.30f,.95f});
            if(part)c.disc(x,46,6.f*std::sqrt(float(part)/kResolveSteps),{.98f,.79f,.32f,part==kResolveSteps?1.f:.7f});
        }
    }
    for(int i=0;i<2;++i)if(v.item[i].kind>=0){
        const float x=374+float(i)*72;
        const Color color=v.item[i].count?Color{.94f,.92f,.86f,1}:Color{.55f,.52f,.48f,1};
        itemGlyph(c,x,32,13,v.item[i].kind,color);number(c,x+20,23,18,v.item[i].count,color);
    }
}
// The sight's image: the ring near the top, room for the drop marks below it.
static constexpr int kSightW=256,kSightH=512,kRingX=128,kRingY=96;
static constexpr float kSightPixelsPerDegree=42.f;
struct SightView{
    int size=100,marks=0;struct{int x=0,y=0,metres=0;}mark[3];
    bool operator==(const SightView &o)const{
        if(size!=o.size||marks!=o.marks)return false;
        for(int i=0;i<marks;++i)if(mark[i].x!=o.mark[i].x||mark[i].y!=o.mark[i].y||mark[i].metres!=o.mark[i].metres)return false;
        return true;
    }
};
inline float sightMetresPerPixel(float range){return range*.01745329f/kSightPixelsPerDegree;}
inline SightView sightView(const Sight &s,int size){
    SightView out;out.size=size;
    const float scale=sightMetresPerPixel(s.range);
    if(!s.ok||!(scale>0))return out;
    for(int i=0;i<s.marks;++i){
        const float x=s.mark[i].x/scale,y=-s.mark[i].y/scale;   // pixels run down
        if(!(std::fabs(x)<70)||!(y>-60&&y<float(kSightH-kRingY-20)))continue;
        auto &m=out.mark[out.marks++];
        // Steps of two pixels, a twentieth of a degree: a steady hand needs no repaint.
        m.x=2*int(std::floor(x*.5f+.5f));m.y=2*int(std::floor(y*.5f+.5f));m.metres=s.mark[i].metres;
    }
    return out;
}
inline Quad sightQuad(const Sight &s){
    Quad out;if(!s.ok)return out;
    const float scale=sightMetresPerPixel(s.range),down=(.5f*kSightH-kRingY)*scale;
    for(int i=0;i<3;++i)out.center[i]=s.center[i]-s.y[i]*down;
    out.width=kSightW*scale;out.height=kSightH*scale;
    axesToQuat(s.x,s.y,s.z,out.q);out.ok=true;
    return out;
}
inline void paintSight(Canvas &c,const SightView &v,int opacity){
    c.clear();
    const float k=float(clampInt(v.size,50,200))/100.f,x=kRingX+.5f,y=kRingY+.5f;
    const float r=std::fmin(26.f*k,60.f),w=1.3f*std::sqrt(k);
    const Color dark{.02f,.02f,.02f,.55f},light{.97f,.95f,.88f,1},mark{.98f,.80f,.36f,1};
    c.ring(x,y,r,w+1.4f,dark);c.ring(x,y,r,w,light);
    c.disc(x,y,2.f*k+1.4f,dark);c.disc(x,y,2.f*k,light);
    for(int i=0;i<v.marks;++i){
        // Each farther mark is a little shorter.
        const float mx=x+float(v.mark[i].x),my=y+float(v.mark[i].y),half=(13.f-3.f*float(i))*k;
        c.line(mx-half,my,mx+half,my,w+1.4f,dark);c.line(mx-half,my,mx+half,my,w,mark);
        const float h=11.f*std::sqrt(k);
        number(c,mx+half+7,my-.5f*h,h,v.mark[i].metres,mark);
    }
    const uint32_t scale=uint32_t(clampInt(opacity,15,100));
    if(scale<100)for(size_t i=0,n=size_t(c.w)*size_t(c.h);i<n;++i){
        const uint32_t p=c.px[i];if(!p)continue;
        uint32_t o=0;for(int s=0;s<32;s+=8)o|=((((p>>s)&255u)*scale+50u)/100u)<<s;
        c.px[i]=o;
    }
}

// Run with the game DLL's other start-up checks. tools/review_display.cpp goes further.
inline bool selfTest(){
    bool ok=true;
    const Settings none=readSettings([](const wchar_t*,int fallback){return fallback;});
    ok&=!none.any()&&!none.drop&&none.sightSize==100&&none.sightOpacity==90&&none.rangedDelayMs==250&&none.rangedOpacity==80;
    const float guard[3]={0,1.2f,-.5f},tip[3]={.7f,1.2f,-.5f},eye[3]={.2f,1.6f,0},right[3]={1,0,0};
    const Quad q=bladeQuad(guard,tip,eye,8,bladeSide(guard,tip,right,1));
    float x[3],z[3];const float ex[3]={1,0,0},ez[3]={0,0,1};rotate(q.q,ex,x);rotate(q.q,ez,z);
    ok&=q.ok&&std::fabs(q.width-.30f)<1e-4f&&x[0]>.999f&&z[1]>0&&z[2]>0;
    ok&=bladeSide(tip,guard,right,1)==-1&&!bladeQuad(guard,tip,tip,8,1).ok;
    // At the sighted distance the arrow is on the line; beyond it, below.
    ok&=std::fabs(dropSlope(25,25,1))<1e-6f&&dropSlope(50,25,1)<-.005f&&dropSlope(50,25,.5f)<dropSlope(50,25,1);
    const float hand[3]={-.2f,1.4f,-.5f},ahead[3]={0,0,-1};
    const Sight s=aimSight(hand,ahead,eye,25,1,true);
    ok&=s.ok&&s.marks==3&&s.mark[0].y<0&&s.mark[1].y<s.mark[0].y&&s.mark[2].y<s.mark[1].y;
    ok&=!aimSight(hand,ahead,eye,0,1,true).marks&&!aimSight(hand,ahead,eye,25,1,false).marks;
    // Sighted in nearer for a weak draw: the ring stays, the marks fall further.
    const Sight weak=aimSight(hand,ahead,eye,25,.5f,true),low=aimSight(hand,ahead,eye,25,.5f,true,14);
    ok&=low.ok&&low.range==weak.range&&weak.marks&&low.marks&&low.mark[0].metres==weak.mark[0].metres&&low.mark[0].y<weak.mark[0].y;
    ok&=spareLayers(3,16,24)==12&&!spareLayers(15,16,24)&&!spareLayers(16,16,24);
    return ok;
}
} // namespace display_v2

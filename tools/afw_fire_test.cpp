#include "../mod/src/afwseed.h"
#include <cstdio>
#include <cmath>
#include <vector>
#include <algorithm>
using namespace afwref;
namespace {
constexpr int W=320,H=64;
struct Scene {
    float k[128]{};
    std::vector<unsigned> depth[3];
    std::vector<float> rgb[3];
    Src a[3]{};
    void fill(float sign,float drift,int mode,int phase) {
      const float dx[]={sign*.064f,drift,0};
      // Narrow central frustum of a 3K display. Actor 3 m away, wall 11 m,
      // translucent sheet 1.8 m away. Their projected disparities differ.
      const float f=870;
      for(int e=0;e<3;e++) {
        float *p=k+20*e;
        p[0]=dx[e];p[3]=.1f;p[4]=p[9]=p[14]=1;
        p[16]=-W/(2*f);p[17]=-p[16];p[18]=H/(2*f);p[19]=-p[18];
        depth[e].resize(W*H);rgb[e].resize(W*H*3);
        for(int y=0;y<H;y++)for(int x=0;x<W;x++) {
          int i=y*W+x;float u=x+.5f-W/2,v=y+.5f-H/2;
          float ax=u+dx[e]*f/3+((mode==1 && e==1)?4.f:0.f);
          float z=std::fabs(ax)<35.f?3.f:11.f;
          bool hero=mode==2 && std::fabs(u+dx[e]*f/.5f)<30;
          if(hero)z=.5f;
          float fu=u+dx[e]*f/1.8f+phase*3;
          if(mode==3)fu=u+dx[e]*f/1.8f+(e==1?20:0);
          float w=std::fabs(fu)<90.f && std::fabs(v)<22.f?1.f:0.f;
          if(mode==3)w=std::fabs(fu)<1.1f && std::fabs(v)<1.1f?1.f:0.f;
          if(mode==4 && e==1)w=0;
          if(mode==5 && e!=1)w=0;
          if(mode==6 && std::fabs(ax)<35.f)w=0;
          if(mode==7)w=0;
          if(hero)w=0;
          unsigned mark=hero?32u:(mode==1&&z==3.f)?16u:0u;
          depth[e][i]=(asU(.1f/z)&~63u)|mark|(w>0.f?15u:0u);
          float c=hero?.7f:z==3.f?.12f:.28f;
          float pulse=.78f+.15f*std::sin(fu*.29f+std::cos(v*.21f));
          if(mode==3)pulse=1;
          rgb[e][i*3]=c*(1-w)+pulse*w;
          rgb[e][i*3+1]=c*(1-w)+pulse*.48f*w;
          rgb[e][i*3+2]=hero?.88f:c*(1-w)+pulse*.09f*w;
        }
        a[e].d={W,H,depth[e].data()};a[e].c={W,H,rgb[e].data()};
      }
      for(int j=60;j<68;j++)k[j]=(j&1)?H:W;
      k[75]=1;k[78]=1;k[83]=2;k[84]=8.f/15.f;
    }
};
}

// Project a picket edge onto mismatched source grids. The opaque ray is
// invalid in both views, but a bright sheet still covers the two offsets.
static int testFillColor() {
    constexpr int width=136,height=20;
    struct Case { unsigned a,b; int threshold; bool recover; };
    const Case cases[]={
        {15,15,8,true}, {8,4,8,true}, {4,8,8,true}, {7,7,8,false},
        {8,8,9,false}, {15,3,8,false}, {0,15,8,false}, {15,0,8,false},
        {15,31,8,false}, {31,15,8,false}, {0,0,8,false}
    };
    int errors=0;
    for (auto test:cases) for (float sign:{-1.f,1.f}) {
        float k[128]{};
        std::vector<u32> depth[2];
        std::vector<float> color[2];
        Src src[2]{};
        for (int eye=0; eye<3; ++eye) {
            float* c=k+20*eye;
            c[0]=sign*(eye==0 ? .078f : eye==1 ? .04f : 0.f);
            c[3]=.1f;c[4]=c[9]=c[14]=1.f;
            c[16]=-width/1600.f;c[17]=-c[16];c[18]=height/1600.f;c[19]=-c[18];
            if (eye==2) continue;
            depth[eye].resize(width*height);
            color[eye].resize(width*height*3);
            for (int y=0;y<height;++y) for (int x=0;x<width;++x) {
                const int i=y*width+x,p=int(floorf(x+800.f*c[0]/10.f));
                const float z=(p%13+13)%13<7 ? 10.f : 14.f;
                depth[eye][i]=(asU(.1f/z)&~63u)|(eye ? test.b : test.a);
                for (int channel=0; channel<3; ++channel)
                    color[eye][i*3+channel]=x/float(width);
            }
            src[eye].d={width,height,depth[eye].data()};
            src[eye].c={width,height,color[eye].data()};
        }
        for (int idx=60;idx<68;++idx) k[idx]=(idx&1)?height:width;
        k[75]=1;k[78]=1;k[83]=2;k[84]=test.threshold/15.f;
        afwseed::SCfg cfg;
        cfg.grid=3;cfg.worldColorFootprint=true;cfg.disabled=0x083c0000u;cfg.heldMoveBit=true;
        afwseed::PixelProbe trace{15,10,width-30,1};
        afwseed::SStats stats;
        Out out;
        afwseed::warpS(k,src[0],src[1],true,true,cfg,out,stats,nullptr,0,nullptr,&trace);
        int samples=0;
        for (const auto& p:trace.samples) {
            const auto& a=p.fresh;
            const auto& b=p.held;
            if (p.rule!=5 || a.have || b.have || std::max(a.err,b.err)>=3.f ||
                std::fabs(a.tz-b.tz)>.5f) continue;
            ++samples;
            const bool rescued=p.sourceMask==2 && std::fabs(p.chosen[1].x-b.su.x)<.0001f;
            errors+=rescued!=test.recover;
        }
        errors+=samples==0;
    }
    std::printf("fill color failures %d\n",errors);
    return errors;
}

// Only the held view misses a narrow slat. Reuse the measured effect
// color when covered in both views, with the fresh depth preserved.
static int testOneSidedSlat() {
    constexpr int width=136,height=20;
    struct Case { unsigned a,b; int threshold; bool recover; };
    const Case cases[]={
        {15,15,8,true}, {8,4,8,true}, {4,8,8,true}, {7,7,8,false},
        {8,8,9,false}, {15,3,8,false}, {0,15,8,false}, {15,0,8,false},
        {15,31,8,false}, {31,15,8,false}, {0,0,8,false}
    };
    int errors=0;
    for (auto test:cases) for (float sign:{-1.f,1.f}) for(float drift:{.0045f,.0075f}) {
        float k[128]{};
        std::vector<u32> depth[2];
        std::vector<float> color[2];
        Src src[2]{};
        for (int eye=0; eye<3; ++eye) {
            float* c=k+20*eye;
            c[0]=sign*(eye==0 ? .078f : eye==1 ? drift : 0.f);
            c[3]=.1f;c[4]=c[9]=c[14]=1.f;
            c[16]=-width/1600.f;c[17]=-c[16];c[18]=height/1600.f;c[19]=-c[18];
            if (eye==2) continue;
            depth[eye].resize(width*height);
            color[eye].resize(width*height*3);
            for (int y=0;y<height;++y) for (int x=0;x<width;++x) {
                const int i=y*width+x,p=int(floorf(x+800.f*c[0]/10.f));
                const float z=eye && (p%13+13)%13<7 ? 1.2f*(drift/.0045f) : 14.f*(drift/.0045f);
                depth[eye][i]=(asU(.1f/z)&~63u)|(eye ? test.b : test.a);
                for (int channel=0; channel<3; ++channel)
                    color[eye][i*3+channel]=x/float(width);
            }
            src[eye].d={width,height,depth[eye].data()};
            src[eye].c={width,height,color[eye].data()};
        }
        for (int idx=60;idx<68;++idx) k[idx]=(idx&1)?height:width;
        k[75]=1;k[78]=1;k[83]=2;k[84]=test.threshold/15.f;
        afwseed::SCfg cfg;
        cfg.grid=3;cfg.worldColorFootprint=true;cfg.disabled=0x083c0000u;cfg.heldMoveBit=true;
        afwseed::PixelProbe trace{15,10,width-30,1};
        afwseed::SStats stats;
        Out out;
        afwseed::warpS(k,src[0],src[1],true,true,cfg,out,stats,nullptr,0,nullptr,&trace);
        int samples=0;
        for (const auto& p:trace.samples) {
            const auto& a=p.fresh;
            const auto& b=p.held;
            if (p.rule!=2 || p.heldStale || !a.ok || b.ok || b.err>=3.f ||
                a.fg || b.fg || std::min(a.tz,b.tz)<=1.f || std::max(a.tz,b.tz)>=28.f) continue;
            ++samples;
            const bool own=p.sourceMask==2 && std::fabs(p.chosen[1].x-b.su.x)<.0001f;
            errors+=own!=(test.recover && drift<.006f);
            errors+=std::fabs(out.d[p.y*width+p.x]-.1f/a.tz)>.00001f;
        }
        errors+=samples==0;
    }
    std::printf("one-sided slat failures %d\n",errors);
    return errors;
}

// Two rails around an effect can send the depth search back and
// forth between the same texels. Only the exposed marked color is
// eligible. Preserve the original fill depth in both eyes.
static int testAlternatingDepth() {
    constexpr int width=136,height=20;
    struct Case { unsigned a,b; int threshold; bool recover; };
    const Case cases[]={
        {15,15,8,true}, {8,4,8,true}, {4,8,8,true}, {7,7,8,false},
        {8,8,9,false}, {15,3,8,false}, {0,15,8,false}, {15,0,8,false},
        {15,31,8,false}, {31,15,8,false}, {0,0,8,false}
    };
    int errors=0;
    constexpr int period=11,widthBar=3;
    for(auto test:cases) for(float sign:{-1.f,1.f}) for(int mode=0;mode<4;++mode) {
        constexpr float move=.015f;
        float k[128]{};
        std::vector<u32> depth[2];
        std::vector<float> color[2];
        Src src[2]{};
        for (int eye=0; eye<3; ++eye) {
            float* c=k+20*eye;
            c[0]=sign*(eye==0 ? .064f : eye==1 ? move : 0.f);
            c[3]=.1f;c[4]=c[9]=c[14]=1.f;
            c[16]=-width/1600.f;c[17]=-c[16];c[18]=height/1600.f;c[19]=-c[18];
            if (eye==2) continue;
            depth[eye].resize(width*height);
            color[eye].resize(width*height*3);
            for (int y=0;y<height;++y) for (int x=0;x<width;++x) {
                const int i=y*width+x,p=int(floorf(x+800.f*c[0]/2.5f));
                const float z=(p%period+period)%period<widthBar ? 2.5f : (mode==2 && eye==0 ? 7.5f : 6.8f);
                depth[eye][i]=(asU(.1f/z)&~63u)|(eye ? test.b : test.a);
                for (int channel=0; channel<3; ++channel)
                    color[eye][i*3+channel]=x/float(width);
            }
            src[eye].d={width,height,depth[eye].data()};
            src[eye].c={width,height,color[eye].data()};
        }
        for (int idx=60;idx<68;++idx) k[idx]=(idx&1)?height:width;
        k[75]=1;k[78]=1;k[83]=2;k[84]=test.threshold/15.f;
        afwseed::SCfg cfg;
        cfg.early=.25f;cfg.grid=3;cfg.worldColorFootprint=true;cfg.disabled=0x083c0000u;cfg.heldMoveBit=true;
        if(mode==1)cfg.disabled|=afw_live::TransparentFresh;
        if(mode==3)cfg.heldMoveBit=false;
        afwseed::PixelProbe trace{15,10,width-30,1};
        afwseed::SStats stats;
        Out out;
        afwseed::warpS(k,src[0],src[1],true,true,cfg,out,stats,nullptr,0,nullptr,&trace);
        auto off=cfg;off.disabled|=afw_live::TransparentFresh;
        Out reference;
        afwseed::warpS(k,src[0],src[1],true,true,off,reference,stats);
        const bool recover=test.recover && mode==0;
        int samples=0;
        for (const auto& p:trace.samples) {
            const auto& a=p.fresh;
            const auto& b=p.held;
            if(p.rule!=5 || !a.have || b.have || a.ok || p.heldStale || b.err>=5.f ||
               b.tz<.6f || a.tz<b.tz*1.05f+.01f)continue;
            ++samples;
            afwseed::K camera{k};
            afwseed::InverseRay ray(camera,CB_,{(p.x+.5f)/width,(p.y+.5f)/height});
            const auto predicted=ray.uv(2.5f);
            const bool hit=p.sourceMask==2 && fabsf(predicted.x-p.chosen[1].x)<.00001f;
            errors+=hit!=recover;
            const int ip=p.y*width+p.x;
            errors+=out.d[ip]!=reference.d[ip];
        }
        if(mode==0 && test.a<16 && test.b<16)errors+=samples==0;
    }
    std::printf("alternating depth failures %d\n",errors);
    return errors;
}

// After a moving ember leaves a sky pixel, the old core can fail
// visibility but its former halo can still be selected as sky. A
// persistent light at the measured old position must keep its glow.
// A marginal near-white core must not hide a later stronger core.
// Project the two independently and keep the sky if either claim
// selected by the strong-first rule is still supported in the fresh eye.
static int testRolledSky() {
    enum Case { Roll, WeakFirst, Stationary, NewNearby, Flat, Cool, End };
    int failures=0,checks=0;
    for(float sign:{-1.f,1.f})for(int mode=0;mode<End;++mode)
    for(float white:{0.f,80.f,-200.f,200.f,-320.f,320.f}) {
        Scene s;s.fill(sign,0,0,0);
        const int x=W/2,y=H/2,center=y*W+x;
        s.k[7]=white;
        K k{s.k};
        auto tint=[&](float value){
            auto packed=afwseed::decisionPack(k,{value,value,value});
            return white==0.f?value:roundf(packed.x*1023.f)/1023.f;
        };
        float bg=mode==Cool?.47f:.94f,weak=mode==Flat?bg:bg+.016f;
        for(int eye=0;eye<2;eye++){
            std::fill(s.depth[eye].begin(),s.depth[eye].end(),7u);
            std::fill(s.rgb[eye].begin(),s.rgb[eye].end(),tint(eye?bg:.10f));
        }
        auto ember=[&](int eye,int i,float l){
            s.depth[eye][i]=asU(.1f/8.f)&~63u;
            for(int j=0;j<3;++j)s.rgb[eye][3*i+j]=tint(l);
        };
        const int first=center-W-1,second=center+W+1,offset=-int(sign)*7;
        ember(1,first,weak);
        if(mode==WeakFirst || mode==NewNearby){
            ember(1,second,.995f);
            ember(0,(mode==WeakFirst?first:second)+offset,mode==WeakFirst?weak:.995f);
        }
        if(mode==Stationary)ember(0,first+offset,weak);
        afwseed::SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;
        cfg.disabled=0x083c0000u;cfg.heldMoveBit=true;
        afwseed::PixelProbe probe{x,y,1,1};
        afwseed::SStats st;Out out;
        afwseed::warpS(s.k,s.a[0],s.a[1],true,true,cfg,out,st,nullptr,0,nullptr,&probe);
        float expect=tint((mode==Roll || mode==WeakFirst)?.10f:bg);
        checks++;
        if(std::fabs(out.c[3*center]-expect)>.01f || out.d[center]>.0001f){
            std::printf("peak mode %d sign %.0f white %.0f expected %.4f got %.4f\n",
                        mode,sign,white,expect,out.c[3*center]);
            failures++;
        }
    }
    std::printf("rolled sky checks %d failures %d\n",checks,failures);
    return failures;
}

static int testSkyHalo() {
    enum Case { Gone, Static, Left, Right, Above, Below, BrightSky, DarkCore,
        NoCore, Near, Far, Motion, Hero, NoFreshMask, NoHeldMask, TooDense,
        NearBar, NoTransparent, NoRidge, NoPair, End };
    int failures=0;
    for(float sign:{-1.f,1.f})for(int mark:{7,8})for(int mode=0;mode<End;++mode) {
        Scene s;s.fill(sign,0,0,0);
        const int x=W/2,y=mode==NearBar?11:H/2;
        s.k[47]=s.k[51]=9.f;
        for(int eye=0;eye<2;eye++) {
            const int mask=mode==TooDense?13:
                ((!eye && mode==NoFreshMask)||(eye && mode==NoHeldMask))?0:mark;
            std::fill(s.depth[eye].begin(),s.depth[eye].end(),unsigned(mask));
            std::fill(s.rgb[eye].begin(),s.rgb[eye].end(),eye?.22f:.10f);
        }
        const int old=(y+1)*W+x+1;
        const float z=mode==Near?.8f:mode==Far?18.f:8.f;
        const unsigned tag=mode==Hero?32u:mode==Motion?16u:0u;
        if(mode!=NoCore) s.depth[1][old]=(asU(.1f/z)&~63u)|tag;
        if(mode!=DarkCore) for(int j=0;j<3;++j)s.rgb[1][3*old+j]=.90f;
        // 870px focal length * 64mm / 8m projects the old point seven
        // pixels horizontally. Perturb one raster step in each direction.
        const int live=old-int(sign)*7+(mode==Left?-1:mode==Right?1:
                       mode==Above?-W:mode==Below?W:0);
        if(mode>=Static && mode<=Below)s.depth[0][live]=asU(.1f/z)&~63u;
        if(mode==BrightSky)for(int j=0;j<3;++j)s.rgb[0][3*live+j]=.9f;
        afwseed::SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;
        cfg.disabled=0x083c0000u;cfg.heldMoveBit=true;
        if(mode==NoTransparent)cfg.disabled|=afw_live::TransparentFresh;
        if(mode==NoRidge)cfg.disabled|=afw_live::ThinWorld;
        afwseed::PixelProbe probe{x,y,1,1};
        afwseed::SStats stats;Out out;
        afwseed::warpS(s.k,s.a[0],s.a[1],mode!=NoPair,true,cfg,out,stats,nullptr,0,nullptr,&probe);
        const int i=y*W+x;
        const bool changed=mode==Gone;
        // Existing sky blend at 13/15 covers five of seven steps.
        const float t=5.f/7.f;
        const float expected=changed?.10f:mode==TooDense?.22f-.12f*t*t*(3.f-2.f*t):.22f;
        if(std::fabs(out.c[3*i]-expected)>.01f || out.d[i]>.0001f) {
            std::printf("halo mode %d mark %d sign %.0f c %.4f d %.4f\n",mode,mark,sign,out.c[3*i],out.d[i]);
            ++failures;
        }
    }
    std::printf("sky halo failures %d\n",failures);
    return failures;
}

// A drifting bright point at 8 m can also leave a ring over a
// distant canopy. Keep any persistent light, depth, foreground or
// weak-contrast difference at either stereo projection.
static int testDistantHalo() {
    enum Case { Gone, Static, Left, Right, Above, Below, BrightSky, DarkCore,
        NoCore, Near, Far, Motion, Hero, NoFreshMask, NoHeldMask, TooDense,
        NearBar, NoTransparent, NoRidge, NoPair, Dim, Glare, CloseWall, Occluded, ShallowGap, WideGap, Weak, Midpoint, Full, End };
    int failures=0;
    for(float sign:{-1.f,1.f})for(int mark:{7,8})for(int mode=0;mode<End;++mode) {
        Scene s;s.fill(sign,0,0,0);
        const int x=W/2,y=mode==NearBar?11:H/2;
        s.k[47]=s.k[51]=9.f;
        const float lf=mode==Glare?.31f:.10f;
        const float lh=mode==Glare?.46f:mode==Dim?.18f:mode==Weak?.12f:mode==Midpoint?.165f:mode==Full?.20f:.22f;
        const float wall=mode==CloseWall?15.f:(mode==ShallowGap||mode==WideGap)?18.f:24.f;
        for(int eye=0;eye<2;eye++) {
            const int mask=mode==TooDense?13:
                ((!eye && mode==NoFreshMask)||(eye && mode==NoHeldMask))?0:mark;
            std::fill(s.depth[eye].begin(),s.depth[eye].end(),(asU(.1f/wall)&~63u)|unsigned(mask));
            std::fill(s.rgb[eye].begin(),s.rgb[eye].end(),eye?lh:lf);
        }
        const int old=(y+1)*W+x+1;
        const float z=mode==Near?.8f:mode==Far?18.f:(mode==ShallowGap||mode==WideGap)?14.f:8.f;
        const unsigned tag=mode==Hero?32u:mode==Motion?16u:0u;
        if(mode!=NoCore) s.depth[1][old]=(asU(.1f/z)&~63u)|tag;
        if(mode!=DarkCore) for(int j=0;j<3;++j)s.rgb[1][3*old+j]=.90f;
        // 870px focal length * 64mm / 8m projects the old point seven
        // pixels horizontally. Perturb one raster step in each direction.
        const int live=old-int(sign)*int(55.68f/z+.5f)+(mode==Left?-1:mode==Right?1:
                       mode==Above?-W:mode==Below?W:0);
        if(mode>=Static && mode<=Below)s.depth[0][live]=asU(.1f/z)&~63u;
        if(mode==ShallowGap || mode==WideGap)
            s.depth[0][live]=(asU(.1f/(mode==ShallowGap?17.f:18.f))&~63u)|mark;
        if(mode==Occluded)s.depth[0][y*W+x-int(sign)*2+W]=asU(.1f/6.f)&~63u;
        if(mode==BrightSky)for(int j=0;j<3;++j)s.rgb[0][3*live+j]=.9f;
        afwseed::SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;
        cfg.disabled=0x083c0000u;cfg.heldMoveBit=true;
        if(mode==NoTransparent)cfg.disabled|=afw_live::TransparentFresh;
        if(mode==NoRidge)cfg.disabled|=afw_live::ThinWorld;
        afwseed::PixelProbe probe{x,y,1,1};
        afwseed::SStats stats;Out out;
        afwseed::warpS(s.k,s.a[0],s.a[1],mode!=NoPair,true,cfg,out,stats,nullptr,0,nullptr,&probe);
        const int i=y*W+x;
        const bool changed=mode==Gone || mode==WideGap;
        float expected=(changed || (mark==8 && (mode==NoFreshMask||mode==NoHeldMask)))?lf:lh;
        // The verified core has left the ray. Halfway through the
        // .03 to .10 range, the two colors should contribute equally.
        if(mode==Dim || mode>=Weak) {
            const float f=std::clamp((lh-lf-.03f)/.07f,0.f,1.f);
            expected=lh+(lf-lh)*f*f*(3.f-2.f*f);
        }
        if(std::fabs(out.c[3*i]-expected)>.01f || std::fabs(out.d[i]-.1f/wall)>.0001f) {
            std::printf("distant mode %d mark %d sign %.0f c %.4f d %.4f\n",mode,mark,sign,out.c[3*i],out.d[i]);
            ++failures;
        }
    }
    std::printf("distant halo failures %d\n",failures);
    return failures;
}

// A drifting bright point at 8 m can also leave a ring over a
// distant canopy. Keep any persistent light, depth, foreground or
// weak-contrast difference at either stereo projection.
static int testHaloNeighbors() {
    enum Case { Gone, Static, Left, Right, Above, Below, BrightSky, DarkCore,
        NoCore, Near, Far, Motion, Hero, NoFreshMask, NoHeldMask, TooDense,
        NearBar, NoTransparent, NoRidge, NoPair, Dim, Glare, CloseWall, Occluded, ShallowGap, WideGap, Weak, Midpoint, Full, End };
    int failures=0;
    for(int offset:{-1,1,-W,W,-2*W-2,-2*W+2,2*W-2,2*W+2,3*W+3}) {
      for(float sign:{-1.f,1.f})for(int mark:{7,8})
        for(int mode:{Gone,Static,BrightSky,Hero,Motion,Dim,NoPair,Occluded}) {
        Scene s;s.fill(sign,0,0,0);
        const int x=W/2,y=mode==NearBar?11:H/2;
        s.k[47]=s.k[51]=9.f;
        const float lf=mode==Glare?.31f:.10f;
        const float lh=mode==Glare?.46f:mode==Dim?.18f:mode==Weak?.12f:mode==Midpoint?.165f:mode==Full?.20f:.22f;
        const float wall=mode==CloseWall?15.f:(mode==ShallowGap||mode==WideGap)?18.f:24.f;
        for(int eye=0;eye<2;eye++) {
            const int mask=mode==TooDense?13:
                ((!eye && mode==NoFreshMask)||(eye && mode==NoHeldMask))?0:mark;
            std::fill(s.depth[eye].begin(),s.depth[eye].end(),(asU(.1f/wall)&~63u)|unsigned(mask));
            std::fill(s.rgb[eye].begin(),s.rgb[eye].end(),eye?lh:lf);
        }
        const int old=y*W+x+offset;
        const float z=mode==Near?.8f:mode==Far?18.f:(mode==ShallowGap||mode==WideGap)?14.f:8.f;
        const unsigned tag=mode==Hero?32u:mode==Motion?16u:0u;
        if(mode!=NoCore) s.depth[1][old]=(asU(.1f/z)&~63u)|tag;
        if(mode!=DarkCore) for(int j=0;j<3;++j)s.rgb[1][3*old+j]=.90f;
        // 870px focal length * 64mm / 8m projects the old point seven
        // pixels horizontally. Perturb one raster step in each direction.
        const int live=old-int(sign)*int(55.68f/z+.5f)+(mode==Left?-1:mode==Right?1:
                       mode==Above?-W:mode==Below?W:0);
        if(mode>=Static && mode<=Below)s.depth[0][live]=asU(.1f/z)&~63u;
        if(mode==ShallowGap || mode==WideGap)
            s.depth[0][live]=(asU(.1f/(mode==ShallowGap?17.f:18.f))&~63u)|mark;
        if(mode==Occluded)s.depth[0][y*W+x-int(sign)*2+W]=asU(.1f/6.f)&~63u;
        if(mode==BrightSky)for(int j=0;j<3;++j)s.rgb[0][3*live+j]=.9f;
        afwseed::SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;
        cfg.disabled=0x083c0000u;cfg.heldMoveBit=true;
        if(mode==NoTransparent)cfg.disabled|=afw_live::TransparentFresh;
        if(mode==NoRidge)cfg.disabled|=afw_live::ThinWorld;
        afwseed::PixelProbe probe{x,y,1,1};
        afwseed::SStats stats;Out out;
        afwseed::warpS(s.k,s.a[0],s.a[1],mode!=NoPair,true,cfg,out,stats,nullptr,0,nullptr,&probe);
        const int i=y*W+x;
        const bool changed=mode==Gone && offset!=3*W+3;
        float expected=(changed || (mark==8 && (mode==NoFreshMask||mode==NoHeldMask)))?lf:lh;
        // The verified core has left the ray. Halfway through the
        // .03 to .10 range, the two colors should contribute equally.
        if(mode==Dim && offset!=3*W+3) {
            const float f=std::clamp((lh-lf-.03f)/.07f,0.f,1.f);
            expected=lh+(lf-lh)*f*f*(3.f-2.f*f);
        }
        if(std::fabs(out.c[3*i]-expected)>.01f || std::fabs(out.d[i]-.1f/wall)>.0001f) {
            std::printf("neighbor offset %d mode %d mark %d sign %.0f c %.4f d %.4f\n",offset,mode,mark,sign,out.c[3*i],out.d[i]);
            ++failures;
        }
    }
    }
    std::printf("neighbor halo failures %d\n",failures);
    return failures;
}

// A strong haze mark in the held image may outlast a flash over
// a distant canopy. Keep the depth and any documented foreground intact.
static int testFlashFade() {
    enum Case { Gone, Far, Mid, Near, Bright, Dim, Covered, Different,
                Hero, Motion, NoPair, NoHeldMove, End };
    int failures=0;
    for(float sign:{-1.f,1.f})for(int mode=0;mode<End;++mode) {
        Scene s;s.fill(sign,0,0,0);
        int x=W/2,y=H/2;
        const float z=mode==Near?18.f:mode==Mid?22.f:mode==Far?36.f:24.f;
        const float a=mode==Bright?.25f:mode==Dim?.11f:.10f;
        const float b=mode==Bright?.39f:mode==Dim?.12f:.22f;
        for(int eye=0;eye<2;++eye) {
            unsigned mark=eye?15u:mode==Covered?8u:mode==Different?6u:1u;
            if(mode==Hero)mark|=32u;
            if(mode==Motion)mark|=16u;
            std::fill(s.depth[eye].begin(),s.depth[eye].end(),(asU(.1f/z)&~63u)|mark);
            std::fill(s.rgb[eye].begin(),s.rgb[eye].end(),eye?b:a);
        }
        afwseed::SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;
        cfg.disabled=0x083c0000u;cfg.heldMoveBit=mode!=NoHeldMove;
        afwseed::PixelProbe probe{x,y,1,1};
        afwseed::SStats stats;Out out;
        afwseed::warpS(s.k,s.a[0],s.a[1],mode!=NoPair,true,cfg,out,stats,nullptr,0,nullptr,&probe);
        const int i=y*W+x;
        float w=mode==Gone||mode==Far?1.f:mode==Mid?.5f:0.f;
        if(mode==Different){float u=4.f/9.f;w=u*u*(3.f-2.f*u);}
        float expected=(mode==Motion || mode==Hero)?a:b+(a-b)*w;
        if(std::fabs(out.c[3*i]-expected)>.005f || std::fabs(out.d[i]-.1f/z)>.0001f) {
            std::printf("flash mode %d sign %.0f c %.4f d %.4f expected %.4f\n",mode,sign,out.c[3*i],out.d[i],expected);
            ++failures;
        }
    }
    std::printf("flash failures %d\n",failures);
    return failures;
}

// A short-lived light behind a weak haze mark can outlast the
// particle itself. Test both directions, including nearby silhouettes
// and bright cores which must retain their original response.
static int testHaze() {
    enum Case { Faded, Broad, Core, Near, NoPair, NoMove, NearA, NearB, Hero, Motion, End };
    int failed=0;
    for(float side:{-1.f,1.f})for(unsigned cover:{3u,4u,5u,6u,7u})for(int mode=0;mode<End;mode++) {
        Scene sc;sc.fill(side,0,0,0);
        const float z=mode==Near?7.f:16.f;
        const float glow=mode==Core?.8f:.5f;
        const int radius=mode==Broad?24:6;
        const int center=H/2*W+W/2;
        for(int j=0;j<2;j++)for(int y=0;y<H;y++)for(int x=0;x<W;x++) {
            const int i=y*W+x;
            bool bright=j==1 && std::abs(x-W/2)<=radius && std::abs(y-H/2)<=radius;
            unsigned mark=bright?15u:cover;
            float depth=z;
            if(y==H/2+2) {
                if((j==0 && mode==NearA) || (j==1 && mode==NearB))depth=3.f;
                if(j==0 && mode==Hero)mark|=32u;
                if(j==1 && mode==Motion)mark|=16u;
            }
            sc.depth[j][i]=(asU(.1f/depth)&~63u)|mark;
            for(int k=0;k<3;k++)sc.rgb[j][3*i+k]=bright?glow:.1f;
        }
        afwseed::SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;
        cfg.disabled=0x083c0000u;cfg.heldMoveBit=mode!=NoMove;
        afwseed::SStats stats;Out out;
        afwseed::warpS(sc.k,sc.a[0],sc.a[1],mode!=NoPair,true,cfg,out,stats);
        const bool fresh=cover<4 && mode!=Broad && mode!=Near;
        const bool fade=cover>=4 && cover<=6 && mode==Faded;
        const float expected=fresh?.1f:fade?glow-.125f:glow;
        if(std::fabs(out.c[3*center]-expected)>.005f || std::fabs(out.d[center]-.1f/z)>.0001f) {
            std::printf("haze side %.0f cover %u mode %d expected %.3f got %.3f depth %.5f\n",
                        side,cover,mode,expected,out.c[3*center],out.d[center]);
            ++failed;
        }
    }
    std::printf("haze failures %d\n",failed);
    return failed;
}

// Ambient smoke can mark the whole backing surface. A compact, bright
// glow in the held eye with a thin haze in the fresh image must not leave a
// stale ring after the same particle moves in the other eye.
static int testSpark() {
    int failed=0;
    for(float sign:{-1.f,1.f})for(int backdrop:{6,16,50,10000000})for(int coverage:{1,3,5})for(int r:{6,24}){
        Scene sc;sc.fill(sign,0,0,0);
        const bool compact=r==6;
        for(int j=0;j<3;j++)for(int y=0;y<H;y++)for(int x=0;x<W;x++) {
            int ix=y*W+x;
            const bool bright=(j==1 && std::abs(x-W/2)<=r && std::abs(y-H/2)<=r);
            unsigned mask=bright?15u:unsigned(coverage);
            sc.depth[j][ix]=(asU(.1f/backdrop)&~63u)|mask;
            for(int k=0;k<3;k++)sc.rgb[j][3*ix+k]=bright?.8f:.1f;
        }
        afwseed::SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;cfg.disabled=0x083c0000u;cfg.heldMoveBit=true;
        afwseed::SStats stats;Out o;afwseed::warpS(sc.k,sc.a[0],sc.a[1],true,true,cfg,o,stats);
        bool fresh=backdrop>10000 || (compact && backdrop>8 && coverage<4);
        float expected=fresh?.1f:.8f;
        if(std::fabs(o.c[3*(H/2*W+W/2)]-expected)>.05f){
            printf("spark width %d z%d mark%d expected %.2f got %.2f\n",r,backdrop,coverage,expected,o.c[3*(H/2*W+W/2)]);
            ++failed;
        }
    }
    return failed;
}
// 55.68 pixels of parallax per meter give nine pixels at 6.187 m.
// Phase 0 is a live core. Phase 1 is a vacated core.
static int testEmber() {
    int failed=0;
    enum Case{ Core, Large, Cool, Tagged, Moving, NoMotion, OneCamera, Occluded, Off, End };
    for(float side:{-1.f,1.f})for(int phase:{0,1})for(int mode=0;mode<End;mode++) {
        Scene sc;sc.fill(side,0,0,0);
        const int center=H/2*W+W/2;
        const int r=mode==Large?6:2;
        const int index=phase==1?1:0;
        for(int j=0;j<2;j++)for(int y=0;y<H;y++)for(int x=0;x<W;x++) {
            const int i=y*W+x;
            const int u=x-W/2+(phase==0?int(side)*9:0);
            const int v=y-H/2;
            bool core=j==index && std::abs(u)<=r && std::abs(v)<=r;
            bool next=mode==Occluded && j==index && (std::abs(u)==5 || std::abs(v)==5);
            unsigned mark=15u;
            if(core && mode==Tagged)mark|=32u;
            if(core && mode==Moving)mark|=16u;
            sc.depth[j][i]=((core || next)?(asU(.1f/6.187f)&~63u):0u)|mark;
            for(int k=0;k<3;k++)sc.rgb[j][3*i+k]=core?(mode==Cool?.25f:.86f):j==0?.45f:.1f;
        }
        afwseed::SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;
        cfg.disabled=0x083c0000u|(mode==Off?0x01000000u:0u);cfg.heldMoveBit=mode!=NoMotion;
        afwseed::SStats stats;Out out;
        afwseed::warpS(sc.k,sc.a[0],sc.a[1],mode!=OneCamera,true,cfg,out,stats);
        // Missing pairing or move metadata and hero flags affect
        // established center selection. Preserve those earlier outcomes.
        const bool direct=mode==Core || mode==Tagged || mode==NoMotion || mode==OneCamera;
        const float expected=phase==0?(direct?.86f:.1f):
                             direct?.45f:mode==Cool?.25f:.86f;
        const float depth=phase==0?.1f/6.187f:0.f;
        if(std::fabs(out.c[3*center]-expected)>.005f || std::fabs(out.d[center]-depth)>.0001f) {
            std::printf("ember side %.0f phase %d mode %d expected %.3f got %.3f depth %.5f\n",
                       side,phase,mode,expected,out.c[3*center],out.d[center]);
            ++failed;
        }
    }
    std::printf("ember failures %d\n",failed);
    return failed;
}
// The core lies nine pixels from the old camera ray. A smaller
// disparity leaves a revealed wall at the same output pixel.
static int testBurningPost() {
    enum Case { Ember, Low, Large, Blue, Still, Neighbor, Actor, Moving, Front, Off, Bonfire, End };
    int failed=0;
    for(float side:{-1.f,1.f})for(int phase:{0,1})for(int mode=0;mode<End;mode++) {
        Scene sc;sc.fill(side,0,0,0);
        const int center=H/2*W+W/2;
        const int r=mode==Large?6:2;
        for(int j=0;j<2;j++)for(int y=0;y<H;y++)for(int x=0;x<W;x++) {
            const int i=y*W+x;
            const int u=x-W/2+(j==0?int(side)*(mode==Bonfire?36:9):0),v=y-H/2;
            const bool core=j==phase && std::abs(u)<=r && std::abs(v)<=r;
            const bool next=j==phase && ((mode==Front && u==5) ||
                            (mode==Neighbor && (std::abs(u)==5 || std::abs(v)==5)));
            const bool mark=j!=phase && mode==Still && (std::abs(u)<=1 && std::abs(v)<=1);
            unsigned mask=15u;
            if(j==phase && mode==Actor)mask|=32u;
            if(j==phase && mode==Moving)mask|=16u;
            float z=core || mark?(mode==Bonfire?1.547f:6.187f):next?3.f:mode==Low?6.5f:13.92f;
            sc.depth[j][i]=(asU(.1f/z)&~63u)|mask;
            for(int k=0;k<3;k++)sc.rgb[j][3*i+k]=core?(mode==Blue && k!=2?.52f:.82f):j==0?.28f:.12f;
        }
        afwseed::SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;
        cfg.disabled=0x083c0000u|(mode==Off?0x01000000u:0u);cfg.heldMoveBit=true;
        afwseed::SStats stats;Out out;
        afwseed::warpS(sc.k,sc.a[0],sc.a[1],true,true,cfg,out,stats);
        const bool direct=mode==Ember || mode==Actor;
        const float expected=phase==0?(direct?.82f:.12f):
                             direct?.28f:mode==Blue?.52f:.82f;
        const float depth=.1f/(phase==0 || mode==Still?(mode==Bonfire?1.547f:6.187f):mode==Low?6.5f:13.92f);
        if(std::fabs(out.c[3*center]-expected)>.005f || std::fabs(out.d[center]-depth)>.0001f) {
            std::printf("post side %.0f phase %d mode %d expected %.3f got %.3f depth %.5f\n",
                       side,phase,mode,expected,out.c[3*center],out.d[center]);
            ++failed;
        }
    }
    std::printf("post failures %d\n",failed);
    return failed;
}
// With a pale one-texel ring on the held backdrop, verify that the
// missing projected spark also clears its halo. Keep lamps and broad
// surfaces, motion, nearby occlusion and control-mask opt outs.
static int testPostRim() {
    enum Case { Spark, Broad, Nearer, Deep, Still, Light, Hero, Moving, NoMove, NoMask, Off, Bonfire, End };
    int failed=0;
    for(float side:{-1.f,1.f})for(int mode=0;mode<End;mode++) {
        Scene sc;sc.fill(side,0,0,0);
        const int center=H/2*W+W/2;
        const float wall=mode==Nearer?3.5f:mode==Deep?18.f:13.92f;
        const float spark=mode==Nearer || mode==Bonfire?1.55f:6.187f;
        for(int j=0;j<2;j++)for(int y=0;y<H;y++)for(int x=0;x<W;x++) {
            const int i=y*W+x,u=x-W/2,v=y-H/2;
            const int r=mode==Broad?6:0;
            bool core=j==1 && std::abs(u-1)<=r && std::abs(v-1)<=r && (u!=0 || v!=0);
            bool near=j==0 && std::abs(u+int(side)*9-1)<=2 && std::abs(v-1)<=2;
            float z=core || (near && mode==Still)?spark:wall;
            unsigned mask=j==0?6u:15u;
            if(mode==NoMask && j==0)mask=1u;
            if(mode==Hero && core)mask|=32u;
            if(mode==Moving && core)mask|=16u;
            sc.depth[j][i]=(asU(.1f/z)&~63u)|mask;
            float color=core?.94f:j==1?.61f:(near && mode==Light)?.88f:.23f;
            for(int k=0;k<3;k++)sc.rgb[j][3*i+k]=color;
        }
        afwseed::SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;
        cfg.disabled=0x083c0000u|(mode==Off?0x01000000u:0u);cfg.heldMoveBit=mode!=NoMove;
        afwseed::SStats stats;Out out;
        afwseed::warpS(sc.k,sc.a[0],sc.a[1],true,true,cfg,out,stats);
        const float expected=mode==Spark?.23f:.61f;
        const float depth=.1f/(mode==Still?spark:wall);
        if(std::fabs(out.c[3*center]-expected)>.005f || std::fabs(out.d[center]-depth)>.0001f) {
            std::printf("post rim side %.0f mode %d expected %.3f got %.3f depth %.5f\n",
                        side,mode,expected,out.c[3*center],out.d[center]);
            ++failed;
        }
    }
    std::printf("post rim failures %d\n",failed);
    return failed;
}
// An actor entering the old effect can leave a nearly opaque center.
// Preserve the normal bright sheet when the old edge has no coverage
// step, when it lacks a dark side, or when A still sees through a corner.
static int testEnteringLight() {
    enum Case { Limb, Haze, Neutral, SolidSheet, NoBacklight, MixedDepth, Moving,
                Hero, Off, MissingMotion, Cool, OldWall, NewWall, DarkSheet, ExactCode, LowCode, RoundedCode, End };
    int failed=0,checks=0;
    for(float side:{-1.f,1.f})for(int phase:{0,1})for(int mode=0;mode<End;++mode) {
        Scene sc;sc.fill(side,0,0,0);
        const int center=H/2*W+W/2;
        const float actor=55.68f/36.f;
        for(int j=0;j<2;j++)for(int y=0;y<H;y++)for(int x=0;x<W;x++) {
            const int i=y*W+x,u=int(side)*(x-W/2)+(j==0?36:0),v=y-H/2;
            const bool dark=j==0?u<=1:u<0;
            const bool witness=j==1 && u==-3 && !v;
            const bool corner=!j && u==1 && std::abs(v)==1;
            bool near=j==0?dark:u<phase;
            unsigned mask=j==0?(mode==Haze?2u:1u):15u;
            if(witness && mode!=SolidSheet)mask=1u;
            if(j==1 && u==3 && !v && mode==NoBacklight)mask=2u;
            if(corner && mode==MixedDepth)near=false;
            if(corner && mode==Moving)mask|=16u;
            if(corner && mode==Hero)mask|=32u;
            if(witness && mode==OldWall)near=false;
            if(j==0 && u==0 && std::abs(v)==1 && mode==NewWall)near=false;
            sc.depth[j][i]=(asU(.1f/(near?actor:13.92f))&~63u)|mask;
            for(int k=0;k<3;k++) {
                const float bright=(k==0 && mode==ExactCode)?.40f:
                                   (k==0 && mode==RoundedCode)?102.f*(1.f/255.f):
                                   (k==0 && mode==LowCode)?101.f/255.f:
                                   mode==Neutral?.62f:mode==DarkSheet?.24f:
                                   (mode==Cool && k==2)?.86f:k==0?.56f:k==1?.42f:.34f;
                sc.rgb[j][3*i+k]=dark?.12f:bright;
            }
        }
        afwseed::SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;
        cfg.disabled=0x083c0000u|(mode==Off?0x01000000u:0u);
        cfg.heldMoveBit=mode!=MissingMotion;
        afwseed::SStats stats;Out out;
        afwseed::warpS(sc.k,sc.a[0],sc.a[1],true,true,cfg,out,stats);
        const bool recover=mode==Limb || mode==Haze || mode==Neutral || mode==RoundedCode || mode==ExactCode || (mode==MissingMotion && !phase);
        const float expected=recover?.12f:mode==LowCode?101.f/255.f:mode==DarkSheet?.24f:.56f;
        ++checks;
        if(std::fabs(out.c[3*center]-expected)>.005f || std::fabs(out.d[center]-.1f/actor)>.0001f) {
            std::printf("entering %.0f phase %d mode %d expected %.3f got %.3f depth %.5f\n",
                        side,phase,mode,expected,out.c[3*center],out.d[center]);
            ++failed;
        }
    }
    std::printf("entering light checks %d failures %d\n",checks,failed);
    return failed;
}
// The near surface moves across a bright sheet. The old center
// supplies either the backing depth, or the near depth mixed with
// the old bright backing. Only a supported near silhouette may win.
static int testBacklight() {
    enum Case { Arm, Broad, Absent, Cool, Lamp, Fire, Marked, Motion, NoMotion, Off, Weak, End };
    int failed=0;
    for(float side:{-1.f,1.f})for(int phase:{0,1})for(int mode=0;mode<End;++mode) {
        Scene sc;sc.fill(side,0,0,0);
        const int center=H/2*W+W/2;
        const float actor=55.68f/36.f;
        for(int j=0;j<2;j++)for(int y=0;y<H;y++)for(int x=0;x<W;x++) {
            const int i=y*W+x,u=int(side)*(x-W/2)+(j==0?36:0),v=y-H/2;
            const bool dark=j==0?u<=1:u<0;
            const bool near=j==0?dark:((u<phase && mode!=Absent) || mode==Broad);
            const bool witness=j==1 && std::abs(u)==3 && !v;
            unsigned mask=j==1?15u:mode==Weak?2u:6u;
            if(witness && mode==Marked)mask|=32u;
            if(witness && mode==Motion)mask|=16u;
            sc.depth[j][i]=(asU(.1f/(near?actor:13.92f))&~63u)|mask;
            for(int k=0;k<3;k++) {
                const float shade=(j==1 && mode==Lamp) || mode==Fire?.49f:.15f;
                const float bright=mode==Cool && k!=2?.62f:.86f;
                sc.rgb[j][3*i+k]=dark?shade:bright;
            }
        }
        afwseed::SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;
        cfg.disabled=0x083c0000u|(mode==Off?0x01000000u:0u);cfg.heldMoveBit=mode!=NoMotion;
        afwseed::SStats stats;Out out;
        afwseed::warpS(sc.k,sc.a[0],sc.a[1],true,true,cfg,out,stats);
        // Absent motion metadata bypasses native effect ownership at a depth break.
        const float expected=(mode==Arm || (mode==NoMotion && !phase))?.15f:mode==Cool?.62f:.86f;
        if(std::fabs(out.c[3*center]-expected)>.005f || std::fabs(out.d[center]-.1f/actor)>.0001f) {
            std::printf("backlight %.0f phase %d mode %d expected %.3f got %.3f depth %.5f\n",
                        side,phase,mode,expected,out.c[3*center],out.d[center]);
            ++failed;
        }
    }
    std::printf("backlight failures %d\n",failed);
    return failed;
}
// A bright surface on the old projection may be a different depth
// layer. Test its separation, then the receiver under the old glow.
static int testSplitSpark(){
    enum Case { Split, TwoCorners, Persistent, Mixed, Unmarked, SameDepth,
                NearReceiver, NoCorners, Bright, Actor, Terrain, Disabled, End };
    int failed=0;
    for(int side:{-1,1})for(int phase:{-1,0,1})for(int mode=0;mode<End;mode++){
        Scene sc;sc.fill(float(side),0,0,0);
        sc.k[11]=phase*.34f/W;sc.k[31]=-phase*.27f/W;
        const float spark=6.187f,wall=55.68f;
        const int center=W/2+W*(H/2);
        for(int eye=0;eye<2;eye++)for(int y=0;y<H;y++)for(int x=0;x<W;x++){
            const int i=x+W*y,u=x-W/2,v=y-H/2;
            int dp=u+side*9;
            bool displaced=eye==0 && dp==2 && v==0;
            bool sheet=eye==0 && dp>=-1 && dp<=0 && v>=-1 && v<=0;
            bool core=eye==1 && std::abs(u)<=1 && std::abs(v)<=1;
            if(core && u*v && (mode!=NoCorners && (mode!=TwoCorners || v<0)))core=false;
            float z=core || displaced?spark:sheet?18.56f:wall;
            unsigned tag=eye?4u:5u;
            if(sheet){
                if(mode==Persistent)z=spark;
                if(mode==SameDepth)z=wall;
                if(mode==NearReceiver)z=wall*.91f;
                if(mode==Unmarked)tag=1;
                if(dp==-1 && v==-1 && mode==Mixed)z=22.f;
                if(mode==Actor)tag|=32u;
            }
            if(!eye && u==-side-1 && v==-1 && mode==Terrain)z=28.f;
            sc.depth[eye][i]=(asU(.1f/z)&~63u)|tag;
            float color=core?.92f:sheet?.56f:mode==Bright?.58f:.19f;
            for(int channel=0;channel<3;channel++)sc.rgb[eye][3*i+channel]=color;
        }
        afwseed::SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;
        cfg.disabled=0x083c0000u|(mode==Disabled?0x01000000u:0u);cfg.heldMoveBit=true;
        afwseed::SStats stats;Out out;
        afwseed::warpS(sc.k,sc.a[0],sc.a[1],true,true,cfg,out,stats);
        const float expected=mode==Split || mode==TwoCorners?.3068f:.92f;
        if(std::fabs(out.c[3*center]-expected)>.006f || std::fabs(out.d[center]-.1f/spark)>.0001f){
            if(failed++<8)std::printf("split side %d phase %d mode %d expected %.3f got %.3f depth %.5f\n",
                    side,phase,mode,expected,out.c[3*center],out.d[center]);
        }
    }
    std::printf("split spark failures %d\n",failed);
    return failed;
}

// A compact glow has vacated the exact stereo ray. A nearby depth
// two pixels away still belongs to the wider stale visibility test.
// A compact moving spark may have vacated the centered projection,
// while one corner of the uncentered gather remains at its old range.
// Equal-depth lights and any occupied, nearer or marked ray must win.
static int testCenteredSpark() {
    enum Case { Passed, Persist, Near, Mark, Hero, Behind, Occupied, Player, Bright, Dense, Quiet, Off, End };
    int failed=0;
    for(float age:{0.f,14.f,34.f,42.f})for(float side:{-1.f,1.f})for(float wall:{13.92f,1.e8f})for(int mode=0;mode<End;mode++) {
        Scene sc;sc.fill(side,0,0,0);
        sc.k[11]=.23f/W;sc.k[15]=.11f/H;
        const int center=H/2*W+W/2;
        const float spark=6.187f;
        for(int j=0;j<2;j++)for(int y=0;y<H;y++)for(int x=0;x<W;x++) {
            int i=y*W+x,u=x-W/2,v=y-H/2,d=u+int(side)*9;
            const bool core=j==1 && std::abs(u)<=1 && std::abs(v)<=1;
            const bool shifted=j==0 && d==-1 && v==0;
            const bool next=j==0 && d==1 && v==1;
            float z=core?spark:wall;
            unsigned mask=8u;
            if(shifted){
                z=spark*(mode==Persist?1.f:mode==Near?.95f:mode==Quiet?.9999f:.998f);
                if(mode==Mark)mask|=16u;
                if(mode==Hero)mask|=32u;
            }
            if(next){
                if(mode==Behind)z=spark*1.16f;
                if(mode==Occupied)z=spark;
                if(mode==Player)mask|=32u;
                if(mode==Dense)mask|=16u;
            }
            sc.depth[j][i]=(asU(.1f/z)&~63u)|mask;
            float color=core?.84f:j==1?.61f:(d==0 && mode==Bright)?.34f:.22f;
            for(int k=0;k<3;k++)sc.rgb[j][3*i+k]=color;
        }
        afwseed::SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;
        cfg.disabled=0x083c0000u|(mode==Off?0x01000000u:0u);cfg.heldMoveBit=true;cfg.ownership=8;cfg.surfaceAgeMs=age;
        afwseed::SStats stats;Out out;
        afwseed::warpS(sc.k,sc.a[0],sc.a[1],true,true,cfg,out,stats);
        const bool allowed=wall<1.e6f || (age>0 && age<=34);
        const float expected=mode==Passed && allowed?.3192f:.84f;
        if(std::fabs(out.c[3*center]-expected)>.005f || std::fabs(out.d[center]-.1f/spark)>.0001f) {
            std::printf("centered side %.0f wall %.0f mode %d expected %.3f got %.3f depth %.5f\n",
                        side,wall,mode,expected,out.c[3*center],out.d[center]);
            ++failed;
        }
    }
    std::printf("centered failures %d\n",failed);
    return failed;
}
static int testMovingGlow() {
    enum Case { Spark, Broad, Deep, Still, Lamp, Cool, Hero, Moving, NoMove, NoMask, Off, Adjacent, Dense, Both, Close, End };
    int failed=0;
    for(float side:{-1.f,1.f})for(float wall:{13.92f,1.e8f})for(int mode=0;mode<End;mode++) {
        Scene sc;sc.fill(side,0,0,0);
        const int center=H/2*W+W/2;
        const float spark=mode==Close?3.0933f:6.187f;
        const int disparity=mode==Close?18:9;
        for(int j=0;j<2;j++)for(int y=0;y<H;y++)for(int x=0;x<W;x++) {
            int i=y*W+x,u=x-W/2,v=y-H/2;
            int r=mode==Broad?6:1;
            bool core=j==1 && std::abs(u)<=r && std::abs(v)<=r;
            bool ray=j==0 && u+int(side)*disparity==0 && v==0;
            bool shifted=j==0 && u+int(side)*disparity==(mode==Adjacent?-1:2) && v==0;
            float z=core || shifted || (ray && mode==Still)?spark:wall;
            unsigned mask=mode==NoMask?1u:8u;
            if(mode==Dense || mode==Both)mask=j==1?15u:mode==Both?8u:5u;
            if(j==1 && u==1 && v==2 && mode==Hero)mask|=32u;
            if(j==1 && u==1 && v==2 && mode==Moving)mask|=16u;
            if(ray && mode==Deep)mask|=32u;
            sc.depth[j][i]=(asU(.1f/z)&~63u)|mask;
            float color=core?.84f:j==1?.61f:(ray && mode==Lamp)?.88f:.22f;
            for(int k=0;k<3;k++)sc.rgb[j][3*i+k]=(mode==Cool && core && k==0)?.63f:color;
        }
        afwseed::SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;
        cfg.disabled=0x083c0000u|(mode==Off?0x01000000u:0u);cfg.heldMoveBit=mode!=NoMove;
        afwseed::SStats stats;Out out;
        afwseed::warpS(sc.k,sc.a[0],sc.a[1],true,true,cfg,out,stats);
        const float expected=(mode==Spark || mode==Both)?.3192f:mode==Cool?.63f:.84f;
        if(std::fabs(out.c[3*center]-expected)>.005f || std::fabs(out.d[center]-.1f/spark)>.0001f) {
            std::printf("retained side %.0f wall %.0f mode %d expected %.3f got %.3f depth %.5f\n",
                        side,wall,mode,expected,out.c[3*center],out.d[center]);
            ++failed;
        }
    }
    std::printf("retained failures %d\n",failed);
    return failed;
}
// A trail over sky should remain continuous as it passes through
// widespread smoke. Thin haze fades gently into current color around
// the coverage threshold. A distant bright core may write its own Z.
static int testSky() {
    int failed=0;
    for(float sign:{-1.f,1.f})for(int mark=0;mark<=15;mark++)for(int threshold:{5,8,15})for(int core:{0,50}) {
        Scene s;s.fill(sign,0,0,0);s.k[84]=threshold/15.f;
        for(int j=0;j<2;j++)for(int i=0;i<W*H;i++) {
            bool fresh=j==0;
            unsigned z=(fresh && core)?(asU(.1f/core)&~63u)|16u:0u;
            s.depth[j][i]=z|unsigned(fresh?mark:std::min(3,mark));
            for(int k=0;k<3;k++)s.rgb[j][3*i+k]=fresh?.8f:.1f;
        }
        afwseed::SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;cfg.disabled=0x083c0000u;cfg.heldMoveBit=true;
        afwseed::SStats stats;Out o;afwseed::warpS(s.k,s.a[0],s.a[1],true,true,cfg,o,stats);
        float w=mark==15?1.f:mark<=threshold?0.f:(mark-threshold)/float(15-threshold);
        float expected=core?.8f:.1f+.7f*w*w*(3.f-2.f*w);
        const int p=H/2*W+W/2;
        if(std::fabs(o.c[3*p]-expected)>.01f || std::fabs(o.d[p]-(core?.1f/core:0.f))>.0001f){
            printf("sky z%d mark%d threshold%d expected %.3f got %.3f z=%.4f\n",core,mark,threshold,expected,o.c[3*p],o.d[p]);
            ++failed;
        }
    }
    return failed;
}
// A bright, close ember has an opaque core and untranslated sky glow.
// Never override the fresh image on a hero, a moving object, a distant
// particle, an uncorroborated bright spot or a signal in both eyes.
static int testGlow() {
    int failed=0;
    for(float sign:{-1.f,1.f})for(unsigned mark:{0u,16u,32u})
    for(int z:{0,1,4,9})for(int held:{1,15})for(int cy:{12,H/2,H-13}) {
        Scene s;s.fill(sign,0,0,0);s.k[47]=s.k[51]=9.f;
        for(int j=0;j<2;j++)for(int y=0;y<H;++y)for(int x=0;x<W;++x) {
            const int i=y*W+x;
            int dx=x-W/2-4,dy=y-cy;
            bool core=j==0 && dx*dx+dy*dy<=2 && z;
            if(y<9 || y>=H-9) {
                s.depth[j][i]=asU(1.f);
                for(int k=0;k<3;k++)s.rgb[j][3*i+k]=0.f;
                continue;
            }
            s.depth[j][i]=core?((asU(z==9?1.f:z==1?.25f:.025f)&~63u)|mark):unsigned(j==0?15:held);
            for(int k=0;k<3;k++)s.rgb[j][3*i+k]=j==0?1.f-.001f*std::min(880,dx*dx*15+dy*dy):.1f;
        }
        afwseed::SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;cfg.disabled=0x083c0000u;cfg.heldMoveBit=true;
        afwseed::SStats stats;Out o;afwseed::warpS(s.k,s.a[0],s.a[1],true,true,cfg,o,stats);
        const int p=cy*W+W/2;
        const bool remove=cy==H/2 && z==1 && mark==0 && held==1;
        const float expected=remove?.1f:.76f;
        if(std::fabs(o.c[3*p]-expected)>.01f || o.d[p]>.0001f) {
            printf("glow z%d mark%u held%d expected %.3f got %.3f z=%.4f\n",z,mark,held,expected,o.c[3*p],o.d[p]);
            ++failed;
        }
    }
    return failed;
}
// The exiting edge must be nearby in both measured views. Test
// each direction, texture scale, occlusion veto and strong-coverage tap.
static int testLeavingSheet() {
    using namespace afwseed;
    int fails=0,tests=0;
    constexpr int w=96,h=72;
    constexpr float nearM=.1f,z=2.5f;
    for(int scale:{1,2})for(int sy:{-1,0,1})for(int sx:{-1,0,1}) {
        if(sx*sx+sy*sy!=1)continue;
        const int dw=w/scale,dh=h/scale;
        const int reach=3,fy=dh/2,hy=fy,fx=dw/2-2,hx=fx+5;
        const int fi=fy*dw+fx,hi=hy*dw+hx,off=reach*(sx+dw*sy);
        auto depth=[](float d,u32 mark){return (asU(nearM/d)&~63u)|mark;};
        for(float jitter:{-.24f,.24f})for(int mode=0;mode<35;++mode) {
            std::vector<u32> da(dw*dh,depth(14.f,13)),db(dw*dh,depth(z,11));
            std::vector<float> ca(w*h*3,.78f),cb(w*h*3,.12f);
            float values[128]{};K k{values};
            values[3]=values[23]=values[43]=nearM;
            values[60]=w;values[61]=h;
            values[64]=values[66]=dw;values[65]=values[67]=dh;
            Src a{{w,h,ca.data()},{dw,dh,da.data()}},b{{w,h,cb.data()},{dw,dh,db.data()}};
            SrcCam F{&a,CA_,dw,dh,nearM,true,.6f},H{&b,CB_,dw,dh,nearM,true,.6f};
            F.jitter={jitter/dw,-jitter/dh};H.jitter={-jitter/dw,jitter/dh};
            f2 f={F.ux(fx-8),F.uy(fy)},p={F.ux(fx),F.uy(fy)},old={H.ux(hx),H.uy(hy)};
            auto paint=[&](std::vector<float>& image,f2 uv,float value) {
                const int x=int(uv.x*w),y=int(uv.y*h);
                for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i)for(int m=0;m<3;++m)
                    image[3*((y+j)*w+x+i)+m]=value;
            };
            da[fi+off]=depth(z,4);db[hi+off]=depth(z,5);db[hi-off]=depth(14.f,15);
            const f2 u={F.ux(fx+sx*reach),F.uy(fy+sy*reach)};
            const f2 v={H.ux(hx+sx*reach),H.uy(hy+sy*reach)};
            paint(ca,u,.12f);
            if(mode==1)db[hi+off]=depth(z,8);
            if(mode==2)da[fi+off]=depth(z,15);
            if(mode==3)db[hi-off]=depth(z,12);
            if(mode==4)db[hi-off]=depth(14.f,7);
            if(mode==5)da[fi+off]=depth(z*.8f,2);
            if(mode==6)db[hi+off]=depth(z*1.2f,1);
            if(mode==7)db[hi-off]=depth(14.f,48);
            if(mode==8)da[fi+off]=depth(z,32);
            if(mode==9)db[hi+off]=depth(z,16);
            if(mode==10)paint(ca,u,.54f);
            if(mode==11)paint(cb,v,.54f);
            if(mode==12)paint(ca,f,.19f);
            if(mode==13)paint(ca,p,.17f);
            if(mode==14)p.x=F.ux(0);
            if(mode==15)old.x=H.ux(dw-1);
            int rowsA=mode==16?fy:0,rowsB=mode==17?hy:0;
            if(mode>=30) {
                // A marked sky sample consists entirely of low mask bits.
                const int x=int(floorf((p.x+F.jitter.x)*dw-.5f));
                const int y=int(floorf((p.y+F.jitter.y)*dh-.5f));
                for(int i=0;i<4;++i)
                    da[(y+(i>>1))*dw+x+(i&1)]=mode==31+i?0u:15u;
            } else if(mode>=18) {
                const int tx=int(floorf((p.x+F.jitter.x)*dw-.5f))+(mode&1);
                const int ty=int(floorf((p.y+F.jitter.y)*dh-.5f))+((mode-18)>>1&1);
                da[ty*dw+tx]=mode<22?depth(z,12):mode<26?depth(14.f,7):depth(14.f,28);
            }
            const bool ok=leavingSheet(k,F,H,f,old,z,p,z,rowsA,rowsB);
            if(ok!=(mode==0 || mode==30)) {
                if(fails<5)std::printf("leave sheet scale=%d dir=(%d,%d) mode=%d got=%d\n",scale,sx,sy,mode,int(ok));
                ++fails;
            }
            ++tests;
        }
    }
    std::printf("Leaving sheet %d/%d checks passed\n",tests-fails,tests);
    return fails;
}



// A spark can cross a texel edge while its depth remains nearer than
// all four support samples. Check the decision in both output encodings
// with the same fractional core, including actual 10-bit rounding.
static int testSubpixelSpark() {
    int failures=0,checks=0;
    for(float white:{0.f,80.f,-80.f,200.f,-200.f,320.f,-320.f}) {
        Scene s;s.fill(1.f,0,0,0);
        s.k[7]=white;
        K k{s.k};
        auto gray=[&](float value){
            const auto code=afwseed::decisionPack(k,{value,value,value});
            return white==0.f ? value : std::round(code.x*1023.f)/1023.f;
        };
        const float hot=gray(.96f),low=gray(.035f);
        for(int b=0;b<2;++b) {
            afwseed::SrcCam cam{&s.a[b],b?CB_:CA_,W,H,.1f,true,.6f};
            const int i=H/2*W+W/2;
            std::fill(s.rgb[b].begin(),s.rgb[b].end(),low);
            for(int c=0;c<3;++c)s.rgb[b][3*i+c]=hot;
            for(int axis=0;axis<2;++axis)for(float dir:{-1.f,1.f}) {
                for(float z:{0.f,1.55f,6.f})for(float fraction:{0.f,.21f,.28f,.47f}) {
                    const f2 at{(W/2+.5f+(axis?0.f:fraction*dir))/W,
                                (H/2+.5f+(axis?fraction*dir:0.f))/H};
                    for(bool occluded:{false,true}){
                        const float bg=occluded?.4f:z==0.f?0.f:.002f;
                        std::fill(s.depth[b].begin(),s.depth[b].end(),asU(bg)&~63u);
                        s.depth[b][i]=(asU(.1f/6.f)&~63u)|7u;
                        const bool want=!occluded && (z==0.f || (z>1.8f && fraction<.4f));
                        const bool picked=afwseed::compactSpark(k,cam,at,0,z);
                        if(want!=picked && ++failures<=4)
                            std::printf("Spark %.0f eye %d z%.2f fraction %.2f wanted %d found %d\n",
                                        white,b,z,fraction,int(want),int(picked));
                        ++checks;
                    }
                }
            }
        }
    }
    std::printf("Subpixel source light %d cases %d failures\n",checks,failures);
    return failures;
}

// A luminous strip on a wall can miss three or four diagonal
// probes. Test two backing depths and both directions of parallax.
// Without a matching stereo pair and supporting guide, keep fresh.
static int testRemoteSheet() {
    enum Case { OneSide, NearGuide, NoSupport, Unlinked, Weak, Dark, Moved, WrongWay,
                HeroA, HeroB, MotionA, MotionB, MissingA, MissingB, NoPair, NoHeldMove,
                NearBlocker, NoFreshMatch, NoHeldMatch, Moderate,
                Fading, StrongFade, TwoCorners, NearFade, SmallGap, Gaining, Local, ShortLocal, MovingLocal, HeroLocal, End };
    int failures=0,cases=0;
    for(int shift:{-2,-1,0,1,2})for(int sign:{-1,1})for(int distance:{32,64})for(int inverse:{0,1})for(int mode=0;mode<End;++mode) {
        Scene s;s.fill(float(sign),mode==Moved?.005f:0.f,0,0);
        const int x=W/2,y=H/2,i=y*W+x;
        const int displacement=64/distance,step=4-displacement;
        const int cf=i-sign*displacement,ch=i+shift;
        const int uf=cf-sign*step,uh=ch+sign*step;
        const int pitch=distance==32?5:20;
        const bool fadeTest=mode>=Fading && mode<=Gaining;
        const float drop=mode==StrongFade?.1f:mode==Gaining?-.0625f:mode==SmallGap?.03125f:.0625f;
        const float f=mode==SmallGap?.7f:mode==Dark?.2f:mode==Moderate?.225f:inverse?.85f:.4f;
        const float h=mode==Weak?f+.05f:inverse?.4f:.85f;
        for(int eye=0;eye<3;++eye) {
            float *p=s.k+20*eye;
            p[16]=-W/2000.f;p[17]=-p[16];p[18]=H/2000.f;p[19]=-p[18];
            // Move the held frustum horizontally relative to output.
            if(eye==1) {p[16]-=.001f*shift;p[17]-=.001f*shift;}
            if(eye==2)continue;
            const u32 wall=(asU(.1f/float(distance))&~63u);
            std::fill(s.depth[eye].begin(),s.depth[eye].end(),wall);
            std::fill(s.rgb[eye].begin(),s.rgb[eye].end(),eye?h:f);
            const int a=eye?ch:cf,b=eye?uh:uf;
            for(int dy=-2;dy<=2;dy++)for(int dx=-4;dx<=4;dx++)
                s.depth[eye][a+dy*W+dx]=wall|15u;
            if(mode!=NearGuide && mode!=NoSupport && mode<Local)
                s.depth[eye][a+pitch*W+pitch]=wall|15u;
            if(mode==TwoCorners)s.depth[eye][a+pitch*W-pitch]=wall|15u;
            if(eye && mode>=Local) {
                s.depth[eye][a-3*W]=wall|15u;
                if(mode!=ShortLocal)s.depth[eye][a+3*W]=wall|15u;
                if(mode==MovingLocal)s.depth[eye][a+3*W]|=16u;
                if(mode==HeroLocal)s.depth[eye][a-3*W]|=32u;
            }
            if(eye && (mode==NearGuide || mode==NearFade || mode==NearBlocker))
                s.depth[eye][b]=(asU(.1f/(mode==NearBlocker?4.f:16.f))&~63u)|15u;
            if(mode==Unlinked && !eye)s.depth[eye][a]=wall|2u;
            if(mode==(eye?HeroB:HeroA))s.depth[eye][b]|=32u;
            if(mode==(eye?MotionB:MotionA))s.depth[eye][b]|=16u;
            if(mode==(eye?MissingB:MissingA))s.depth[eye][b]=wall;
            if(mode!=(eye?NoHeldMatch:NoFreshMatch)) {
                const int select=mode==WrongWay?2*a-b:b;
                for(int c=0;c<3;c++)s.rgb[eye][3*select+c]=eye?f:fadeTest?h-drop:h;
            }
        }
        afwseed::SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;
        cfg.disabled=0x083c0000u;cfg.heldMoveBit=mode!=NoHeldMove;
        afwseed::PixelProbe probe{x,y,1,1};
        afwseed::SStats stats;Out out;
        afwseed::warpS(s.k,s.a[0],s.a[1],mode!=NoPair,true,cfg,out,stats,nullptr,0,nullptr,&probe);
        const bool own=std::abs(shift)<=1 && (fadeTest || mode==OneSide || mode==NearGuide || mode==Moderate || (mode==Local && distance==64));
        // A dimmer new sample can reduce an old moving peak with
        // one corner of support. A real depth step or two corners
        // keeps the original weight.
        const bool fade=!inverse && std::abs(shift)==1 && (mode==Fading || mode==StrongFade);
        const float weight=fade?(mode==Fading?.5625f:.5f):.75f;
        const float expected=own?f+weight*(h-f):f;
        if(std::fabs(out.c[i*3]-expected)>.01f || std::fabs(out.d[i]-.1f/distance)>.0001f) {
            std::printf("remote sheet shift %d mode %d sign %d distance %d reverse %d got %.3f expected %.3f z %.6f class %d\n",
                shift,mode,sign,distance,inverse,out.c[i*3],expected,out.d[i],out.src[i]);
            ++failures;
        }
        ++cases;
    }
    std::printf("remote sheet cases %d failures %d\n",cases,failures);
    return failures;
}

int main() {
  g_trComp=1;
  int failures=testRemoteSheet()+testHaze()+testFlashFade()+testHaloNeighbors()+testDistantHalo()+testRolledSky()+testSubpixelSpark()+testSkyHalo()+testAlternatingDepth()+testOneSidedSlat()+testFillColor()+testSpark()+testEmber()+testBurningPost()+testPostRim()+testBacklight()+testEnteringLight()+testLeavingSheet()+testMovingGlow()+testCenteredSpark()+testSplitSpark()+testSky()+testGlow();
  for(float drift:{0.f,.0015f,.006f})for(int mode=0;mode<8;mode++) {
    int count=0,large=0,native=0,wrongZ=0;float mae=0;
    for(float sign:{-1.f,1.f})for(int phase:{-2,1}) {
       Scene s;s.fill(sign,drift,mode,phase);
       afwseed::SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;cfg.disabled=0x083c0000u;cfg.heldMoveBit=true;
       afwseed::SStats stats;Out o;afwseed::warpS(s.k,s.a[0],s.a[1],true,true,cfg,o,stats);
       for(int y=14;y<H-14;y++)for(int x=54;x<W-54;x++) {
         int i=y*W+x;float err=std::fabs(o.c[3*i]-s.rgb[2][3*i]);count++;mae+=err;
         large+=err>.1f;native+=o.src[i]==1;
         wrongZ+=std::fabs(o.d[i]-asF(s.depth[2][i]))>.002f;
       }
    }
    if(mode==0 || mode==6)failures+=mae/count>.068;
    if(mode==1)failures+=mae/count>.125;
    if(mode==2)failures+=mae/count>.067;
    if(mode==3 || mode==7)failures+=mae/count>.005;
    if(mode==4)failures+=mae/count>.26;
    if(mode==5)failures+=mae/count>.08;
    printf("m%d drift%.4f  avg=%.4f severe=%d n=%d own=%d z=%d\n",mode,drift,mae/count,large,count,native,wrongZ);
  }
  return failures?1:0;
}

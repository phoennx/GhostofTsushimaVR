// A moving attachment must stay opaque when the fresh view is clipped or
// occluded. Require a measured old surface and a consistent pair of poses.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;
using namespace afwseed;

static int run(int side,int phase,int scale,int hz) {
    const int w=160*scale/3,h=104*scale/3;
    constexpr float n=.1f, z=.18f;
    auto bits=[](float depth,u32 mask){return (asU(n/depth)&~63u)|mask;};
    std::vector<u32> da(w*h,bits(.14f,32u)),db(w*h,bits(z,16u));
    Src a{{},{w,h,da.data()}},b{{},{w,h,db.data()}};
    float k[88]{};
    for(int i=0;i<3;i++) {
        float *p=k+20*i;
        p[3]=n;p[4]=p[9]=p[14]=1;
        p[16]=-1.28f;p[17]=1.05f;p[18]=.94f;p[19]=-.91f;
    }
    k[0]=side*.064f;k[75]=k[78]=1;
    K cam{k};
    SCfg cfg;cfg.grid=3;cfg.heldMoveBit=true;cfg.ownership=8;
    afw_surface::Pair pose{};cfg.material=&pose;
    pose.j[0].h[3]=1000.f/hz;
    auto& j=pose.j[3];j.f[3]=j.q[3]=1;
    j.h[0]=phase*.007f;
    j.f[2]=j.h[2]=pose.tip[2]=-z;pose.tip[3]=1;
    pose.tip[1]=.77f;
    SrcCam F{&a,CA_,w,h,n,true,.6f},H{&b,CB_,w,h,n,true,.6f};
    F.jitter={phase*.35f/w,-phase*.42f/h};H.jitter={-phase*.34f/w,phase*.21f/h};
    Cand f{},p{};p.have=p.ok=true;p.sz=p.tz=z;f.ok=true;f.tz=1.8f;
    f2 t=proj(cam,CD_,{0,.05f,-z});
    p.su=proj(cam,CB_,{j.h[0],.05f,-z});
    int errors=0;
    auto expect=[&](bool want,const char* why) {
        f2 uv{};float depth=0;
        bool actual=attachment(cam,F,H,cfg,t,f,p,uv,depth);
        if(actual!=want || (actual && (fabsf(depth-z)>.0001f ||
                       fabsf(uv.x-p.su.x)*w>.01f || fabsf(uv.y-p.su.y)*h>.01f))) {
            if(!errors)std::printf("Mismatch %s side%d scale%d phase%d at %d Hz\n",why,side,scale,phase,hz);
            ++errors;
        }
    };
    expect(true,"hidden from fresh eye");
    p.sz=.42f;expect(false,"outside attachment seed range");p.sz=z;
    f.fg=true;expect(false,"fresh VR hand keeps priority");
    pose.j[1].h[3]=1;
    expect(true,"native traversal clothing behind attachment");
    f.tz=.182f;expect(false,"clothing overlaps attachment");
    f.tz=1.8f;
    pose.j[0].h[3]=37;expect(false,"climbing pose expired");pose.j[0].h[3]=1000.f/hz;
    std::fill(da.begin(),da.end(),bits(z,16u));
    expect(true,"fresh and held see same moving attachment");
    std::fill(da.begin(),da.end(),bits(z+.012f,16u));
    expect(false,"clear ray behind attachment");
    std::fill(da.begin(),da.end(),bits(.14f,32u));
    pose.j[1].h[3]=0;f.fg=false;
    f.tz=.115f;expect(false,"closer surface");f.tz=1.8f;
    std::fill(da.begin(),da.end(),bits(3.f,0));expect(false,"fresh eye sees through");
    k[0]=side*.35f;expect(true,"outside fresh frustum");k[0]=side*.064f;
    std::fill(da.begin(),da.end(),bits(.14f,32));
    p.have=false;expect(false,"missing history");p.have=true;
    p.fg=true;expect(false,"other hand");p.fg=false;
    pose.j[0].h[3]=41;expect(false,"old joint");pose.j[0].h[3]=1000.f/hz;
    j.f[3]=0;expect(false,"unverified attachment");j.f[3]=1;
    j.f[0]=j.h[0]+.09f;pose.tip[0]=j.f[0];expect(false,"separate motion");
    j.f[0]=pose.tip[0]=0;
    cfg.ownership=0;expect(false,"disabled");cfg.ownership=8;
    cfg.disabled|=afw_live::MovingWorld;expect(false,"movement policy disabled");cfg.disabled=0;
    for(u32 mask:{0u,16u|8u,32u|16u}) {
        std::fill(db.begin(),db.end(),bits(z,mask));expect(false,"untagged or covered");
    }
    std::fill(db.begin(),db.end(),bits(z,16u));
    int o=H.dy(p.su.y)*w+H.dx(p.su.x);
    db[o+1]=db[o-1]=bits(.3f,16u);expect(false,"discontinuous neighbor");
    // A very thin, rigidly tracked plate seen edge-on by the opposite
    // eye can be unmarked in exactly one frame. Hold the reconstructed
    // object only with verified pose, distance, and neighborhood.
    p.sz=p.tz=.125f;
    std::fill(da.begin(),da.end(),bits(2.f,0u));
    std::fill(db.begin(),db.end(),bits(.125f,0u));
    bool stale=true;
    auto plate=[&](bool expected) {
        f2 uv{};float depth=0;
        bool ok=attachment(cam,F,H,cfg,t,f,p,uv,depth,stale);
        if(ok!=expected || (ok && (fabsf(depth-.125f)>.0001f ||
                    fabsf(uv.x-p.su.x)*w>.01f || fabsf(uv.y-p.su.y)*h>.01f))) {
            if(!errors)std::printf("Plate mismatch side%d scale%d phase%d at %d Hz\n",side,scale,phase,hz);
            ++errors;
        }
    };
    // Set an axis with a nonzero offset from the viewing center.
    // F grazes the tracked axis, while this eye looks at the face.
    j.f[0]=j.h[0]=side*.064f;
    j.f[1]=j.h[1]=.025f;
    j.f[2]=j.h[2]=pose.tip[2]=-.125f;
    pose.tip[0]=side*.834f;pose.tip[1]=.025f;
    j.h[0]=j.f[0]+phase*.001f;
    t=proj(cam,CD_,{side*.064f,0,-.125f});
    p.su=proj(cam,CB_,{j.h[0],0,-.125f});
    plate(true);stale=false;plate(false);
    p.ok=false;plate(true);p.ok=true;
    // Preserve the anti-aliased own-eye value when the fresh seed
    // missed but the held scene sample survived the visibility test.
    f.ok=false;plate(false);stale=true;plate(true);
    stale=true;f.ok=true;
    f.tz=.127f;plate(false);f.tz=1.8f;
    f.fg=true;plate(false);f.fg=false;
    f.tz=.1f;plate(false);f.tz=1.8f;
    auto oldX=j.h[0];
    j.h[0]=j.f[0]+.007f;plate(false);j.h[0]=oldX;
    k[0]=side*.03f;plate(false);k[0]=side*.064f;
    pose.j[1].h[3]=1;plate(false);pose.j[1].h[3]=0;
    pose.j[0].h[3]=50.1f;plate(false);pose.j[0].h[3]=1000.f/hz;
    std::fill(db.begin(),db.end(),bits(.125f,8u));plate(false);
    std::fill(db.begin(),db.end(),bits(.125f,32u));plate(false);
    std::fill(db.begin(),db.end(),bits(.125f,0u));plate(true);
    int a0=H.dy(p.su.y)*w+H.dx(p.su.x);
    db[a0+1]=db[a0-1]=bits(.3f,0u);plate(false);
    // The extended interval covers an offscreen low-motion strip only.
    j.f[1]=j.h[1]=0.f;
    j.f[2]=j.h[2]=-.125f;
    pose.tip[0]=j.f[0]+side*.75f;pose.tip[1]=0.f;pose.tip[2]=-.125f;
    k[0]=side*.35f;
    std::fill(db.begin(),db.end(),bits(.125f,16u));
    stale=false;pose.j[0].h[3]=47;plate(true);
    f.ok=false;plate(false);stale=true;plate(true);stale=false;f.ok=true;
    k[0]=side*.03f;plate(false);k[0]=side*.35f;
    f.tz=.130f;plate(false);f.tz=1.8f;
    std::fill(db.begin(),db.end(),bits(.125f,0u));plate(false);
    std::fill(db.begin(),db.end(),bits(.125f,16u));
    pose.j[0].h[3]=51;plate(false);
    // A distant background seed cannot erase the rigid guard when A
    // sees its thin edge and the current eye sees its supported face.
    auto edge=[&](float depth,bool ok) {
        f2 at{};float zOut=0;
        j.f[2]=j.h[2]=pose.tip[2]=-depth;
        t=proj(cam,CD_,{side*.064f,0,-depth});
        p.su=proj(cam,CB_,{j.h[0],0,-depth});
        bool hit=attachment(cam,F,H,cfg,t,f,p,at,zOut,stale);
        if(hit!=ok || (hit && (fabsf(zOut-depth)>.0001f ||
           fabsf(at.x-p.su.x)*w>.01f || fabsf(at.y-p.su.y)*h>.01f))) {
            if(!errors)std::printf("Guard mismatch side%d scale%d phase%d %d Hz expected %d\n",side,scale,phase,hz,int(ok));
            ++errors;
        }
    };
    k[0]=side*.064f;
    f.tz=30.f;f.ok=true;p.ok=true;p.err=0;stale=true;
    pose.j[0].h[3]=33.f;
    j.f[1]=j.h[1]=pose.tip[1]=.032f;
    p.sz=p.tz=.19f;
    std::fill(da.begin(),da.end(),bits(30.f,1u));
    std::fill(db.begin(),db.end(),bits(.19f,17u));
    edge(.19f,true);
    pose.j[0].h[3]=37;edge(.19f,false);pose.j[0].h[3]=33;
    p.sz=.165f;edge(.19f,false);p.sz=.19f;
    p.err=.24f;edge(.19f,false);p.err=0;
    p.ok=false;edge(.19f,false);p.ok=true;
    f.ok=false;edge(.19f,false);f.ok=true;
    f.fg=true;edge(.19f,false);f.fg=false;
    f.tz=15.f;edge(.19f,false);f.tz=1e30f;edge(.19f,false);f.tz=30.f;
    stale=false;edge(.19f,false);stale=true;
    k[0]=side*.035f;edge(.19f,false);k[0]=side*.064f;
    k[40]=side*.05f;edge(.19f,false);k[40]=0;
    j.h[0]=j.f[0]+.006f;edge(.19f,false);j.h[0]=oldX;
    k[75]=0;edge(.19f,false);k[75]=1;
    pose.j[1].h[3]=1;edge(.19f,false);pose.j[1].h[3]=0;
    for(u32 mask:{0u,1u,20u,48u}) {
        std::fill(db.begin(),db.end(),bits(.19f,mask));edge(.19f,false);
    }
    p.sz=p.tz=.225f;
    std::fill(db.begin(),db.end(),bits(.225f,17u));edge(.225f,false);
    p.sz=p.tz=.19f;
    std::fill(db.begin(),db.end(),bits(.19f,17u));edge(.19f,true);
    int edgeAt=H.dy(p.su.y)*w+H.dx(p.su.x);
    db[edgeAt-1]=db[edgeAt+1]=bits(.3f,17u);edge(.19f,false);
    // A guard plane may seed a missed ray only when its actual
    // target texel and both depth rings are measured moving steel.
    std::fill(db.begin(),db.end(),bits(.19f,17u));
    stale=false;p.have=p.ok=false;p.sz=p.tz=INFINITY;f.su=t;
    edge(.19f,true);
    p.have=true;p.sz=p.tz=30.f;edge(.19f,true);
    p.ok=true;edge(.19f,false);p.ok=false;
    p.sz=p.tz=.19f;edge(.19f,false);
    p.have=false;p.sz=p.tz=INFINITY;
    p.fg=true;edge(.19f,false);p.fg=false;
    f.ok=false;edge(.19f,false);f.ok=true;
    f.fg=true;edge(.19f,false);f.fg=false;
    f.tz=16.f;edge(.19f,false);f.tz=INFINITY;edge(.19f,false);f.tz=30.f;
    for(int delta:{-3*w,-3,-w,-1,0,1,w,3,3*w}) {
        db[edgeAt+delta]=bits(.19f,1u);edge(.19f,false);
        db[edgeAt+delta]=bits(.19f,20u);edge(.19f,false);
        db[edgeAt+delta]=bits(.19f,48u);edge(.19f,false);
        db[edgeAt+delta]=bits(.16f,17u);edge(.19f,false);
        db[edgeAt+delta]=bits(.19f,17u);
    }
    // The tracked plane cannot substitute for a missing face,
    // a displaced surface, a hand, or an effect over the new ray.
    for(float z0:{.12f,.206f,.31f,20.f}) {
        std::fill(db.begin(),db.end(),bits(z0,17u));edge(.19f,false);
    }
    std::fill(db.begin(),db.end(),bits(.19f,17u));
    for(u32 mask:{4u,16u,32u,48u}) {
        const int at=F.dy(f.su.y)*w+F.dx(f.su.x);
        da[at]=bits(30.f,mask);edge(.19f,false);da[at]=bits(30.f,1u);
    }
    const f2 grazingUV=proj(cam,CA_,{0,0,-.19f});
    const int cover=F.dy(grazingUV.y)*w+F.dx(grazingUV.x);
    for(u32 mask:{8u,32u,48u}) {
        da[cover]=bits(.14f,mask);edge(.19f,false);da[cover]=bits(30.f,1u);
    }
    // An unmarked foreground crossing the projected ray in A
    // also blocks a recovery. A small shift through the plate does not.
    for(u32 mask:{0u,1u,16u,19u}) {
        da[cover]=bits(.177f,mask);edge(.19f,false);
        da[cover]=bits(.184f,mask);edge(.19f,true);
    }
    da[cover]=bits(30.f,1u);
    cfg.heldMoveBit=false;edge(.19f,false);cfg.heldMoveBit=true;
    k[75]=0;edge(.19f,false);k[75]=1;
    F.hero=false;edge(.19f,false);F.hero=true;
    H.hero=false;edge(.19f,false);H.hero=true;
    pose.j[1].h[3]=1;edge(.19f,false);pose.j[1].h[3]=0;
    pose.j[0].h[3]=37.f;edge(.19f,false);pose.j[0].h[3]=33.f;
    k[0]=side*.034f;edge(.19f,false);k[0]=side*.064f;
    j.h[0]=j.f[0]+.007f;edge(.19f,false);j.h[0]=oldX;
    j.f[3]=0;edge(.19f,false);j.f[3]=1;
    edge(.19f,true);

    // The skinning marker starts at the guard. The wrapped handle extends
    // toward the pommel, where a far fresh seed sometimes shows through.
    // Aim at a measured point behind the guard across two moving poses.
    p={};p.have=p.ok=true;p.err=0;p.tz=p.sz=z;
    f={};f.have=f.ok=true;f.err=0;f.tz=2.f;
    stale=true;pose.j[0].h[3]=1000.f/hz;
    std::fill(da.begin(),da.end(),bits(2.f,0u));
    std::fill(db.begin(),db.end(),bits(z,17u));
    const f3 point{0,.02f,-z};
    t=proj(cam,CD_,point);f.su=t;
    f2 current{};float currentZ;
    if(!mapToCam(cam,point,CA_,current,currentZ))return errors+1;
    const int freshAt=F.dy(current.y)*w+F.dx(current.x);
    da[freshAt]=bits(z,16u);
    auto hilt=[&](float along,float radius,bool expected,const char* why) {
        j.q[2]=sinf(phase*.035f);j.q[3]=cosf(phase*.035f);
        j.f[0]=-.765f*along;j.f[1]=point.y-radius;j.f[2]=-z;
        j.h[0]=j.f[0]+phase*.01f;j.h[1]=j.f[1];j.h[2]=-z;
        pose.tip[0]=j.f[0]+.765f;pose.tip[1]=j.f[1];pose.tip[2]=-z;
        p.su=proj(cam,CB_,xyz(j.h)+qrotS(j.q,point-xyz(j.f)));
        f2 at{};float got=0;
        const bool ok=attachment(cam,F,H,cfg,t,f,p,at,got,stale);
        if(ok!=expected || (ok && (fabsf(got-z)>.0001f ||
           fabsf(at.x-p.su.x)*w>.01f || fabsf(at.y-p.su.y)*h>.01f))) {
            if(!errors)std::printf("Hilt %s side%d scale%d phase%d %d Hz expected %d\n",why,side,scale,phase,hz,int(expected));
            ++errors;
        }
    };
    hilt(-.060f,.012f,true,"wrap at guard");
    hilt(-.355f,.063f,true,"pommel");
    hilt(-.385f,.035f,false,"beyond pommel");
    hilt(-.19f,.063f,false,"off grip");
    auto wrap=[&](bool expected,const char* why){hilt(-.19f,.038f,expected,why);};
    wrap(true,"far world");
    const int oldAt=H.dy(p.su.y)*w+H.dx(p.su.x);
    f.tz=1.999f;wrap(false,"existing near cover");f.tz=3.f;
    f.tz=INFINITY;wrap(false,"sky");f.tz=3.f;
    f.ok=false;wrap(false,"fresh hole");f.ok=true;
    f.fg=true;wrap(false,"fresh arm");f.fg=false;
    p.ok=false;wrap(false,"held hole");p.ok=true;
    p.err=.201f;wrap(false,"held miss");p.err=0;
    p.fg=true;wrap(false,"held arm");p.fg=false;
    stale=false;wrap(false,"uncontested history");stale=true;
    pose.j[1].h[3]=1;wrap(false,"native traversal");pose.j[1].h[3]=0;
    j.f[3]=0;wrap(false,"no tracked blade");j.f[3]=1;
    pose.j[0].h[3]=51;wrap(false,"old pose");pose.j[0].h[3]=33;
    k[75]=0;wrap(false,"no coverage guide");k[75]=1;
    for(u32 mask:{0u,1u,18u,32u,48u}) {
        da[freshAt]=bits(z,mask);wrap(false,"wrong fresh material");da[freshAt]=bits(z,17u);
        db[oldAt]=bits(z,mask);wrap(false,"wrong held material");db[oldAt]=bits(z,17u);
    }
    for(float testZ:{.15f,.184f,2.f,NAN}) {
        da[freshAt]=bits(testZ,17u);wrap(false,"unconfirmed fresh depth");
    }
    da[freshAt]=bits(.182f,17u);wrap(true,"subpixel depth tolerance");
    db[oldAt-1]=bits(z,48u);wrap(true,"three held neighbors");
    db[oldAt+1]=bits(z,32u);wrap(false,"two held neighbors");

    cfg.handsStill=true;f.sz=f.tz=p.sz=p.tz=z;f.su=current;
    j.q[2]=0.f;j.q[3]=1.f;j.h[0]=j.f[0];
    p.su=proj(cam,CB_,point);
    const int atH=H.dy(p.su.y)*w+H.dx(p.su.x);
    // A stationary pommel may lie in front of a sleeve or a distant
    // world seed, even when the two motion tags disagree at release.
    f.tz=.226f;f.fg=true;stale=false;
    auto pommel=[&](bool expected,const char* why) {
        f2 at{};float got=0;
        const bool ok=attachment(cam,F,H,cfg,t,f,p,at,got,stale);
        if(ok!=expected || (ok && (fabsf(got-z)>.0001f ||
           fabsf(at.x-p.su.x)*w>.01f || fabsf(at.y-p.su.y)*h>.01f))) {
            if(!errors)std::printf("Pommel %s side%d scale%d phase%d %d Hz expected %d\n",why,side,scale,phase,hz,int(expected));
            ++errors;
        }
    };
    std::fill(da.begin(),da.end(),bits(z,17u));
    std::fill(db.begin(),db.end(),bits(z,1u));
    pommel(true,"wrap in front of sleeve");
    auto gripAxis=[&](float along,float radius) {
        j.f[0]=j.h[0]=point.x-.765f*along;
        j.f[1]=j.h[1]=point.y-radius;
        pose.tip[0]=j.f[0]+.765f;pose.tip[1]=j.f[1];
    };
    gripAxis(-.35f,.070f);pommel(true,"pommel in front of armor");
    gripAxis(-.39f,.025f);pommel(false,"past pommel");
    gripAxis(.24f,.015f);pommel(false,"blade keeps its own armor test");
    gripAxis(.00f,.015f);pommel(false,"guard keeps its own armor test");
    gripAxis(-.19f,.038f);
    p.fg=true;pommel(false,"held armor");p.fg=false;
    db[atH]=bits(z,32u);pommel(false,"held actor in raw depth");db[atH]=bits(z,1u);
    f.tz=.194f;pommel(false,"small gap");f.tz=.226f;
    f.tz=.164f;pommel(false,"nearer sleeve");f.tz=.226f;
    f.tz=.46f;pommel(false,"distant marked seed");f.tz=.226f;
    cfg.handsStill=false;pommel(false,"moving hand");cfg.handsStill=true;
    j.h[0]=j.f[0]+.002f;pommel(false,"grip translating");j.h[0]=j.f[0];
    j.q[2]=.002f;pommel(false,"grip turning");j.q[2]=0;
    pose.j[0].h[3]=51.f;pommel(false,"expired pose");pose.j[0].h[3]=1000.f/hz;
    da[freshAt]=bits(.16f,32u);pommel(false,"arm actually in front");
    da[freshAt]=bits(z,18u);pommel(false,"fresh effect");
    da[freshAt]=bits(z+.003f,1u);pommel(false,"disagreement");
    da[freshAt]=bits(z,17u);
    db[atH]=bits(z,18u);pommel(false,"held effect");db[atH]=bits(z,1u);
    da[freshAt+1]=bits(.16f,48u);pommel(true,"one fresh edge");
    da[freshAt-1]=bits(.16f,48u);pommel(false,"two fresh edges");
    std::fill(da.begin(),da.end(),bits(z,1u));
    db[atH+1]=bits(.16f,48u);pommel(true,"one held edge");
    db[atH+w]=bits(.16f,48u);pommel(false,"two held edges");
    std::fill(db.begin(),db.end(),bits(z,17u));
    f.fg=false;f.tz=3.f;stale=true;
    pommel(true,"supported stationary release");
    std::fill(db.begin(),db.end(),bits(z,1u));pommel(false,"no held motion signal");

    // Color alone can use this eye's own sample on a still wrapped grip
    // when both depth rays already agree and the held footprint is solid.
    f.tz=f.sz=z;
    std::fill(db.begin(),db.end(),bits(z,17u));
    std::fill(da.begin(),da.end(),bits(z,17u));
    j.h[0]=j.f[0]+phase*.00035f;
    auto color=[&](bool expected,const char* why,float resolved=.18f) {
        if(wrapColor(cam,F,H,cfg,f,p,resolved)!=expected) {
            if(!errors)std::printf("Wrap color %s side%d scale%d phase%d %d Hz expected %d\n",why,side,scale,phase,hz,int(expected));
            ++errors;
        }
    };
    color(true,"supported still grip");
    color(false,"different resolved surface",.24f);
    cfg.handsStill=false;color(false,"moving hands");cfg.handsStill=true;
    p.ok=false;color(false,"unresolved history");p.ok=true;
    f.fg=true;color(false,"fresh sleeve");f.fg=false;
    p.fg=true;color(false,"held sleeve");p.fg=false;
    f.tz=.177f;color(false,"fresh hit in front",.177f);f.tz=z;
    f.tz=.183f;color(false,"held hit in front",.183f);f.tz=z;
    f.sz=.43f;color(false,"distant world");f.sz=z;
    k[75]=0;color(false,"unknown coverage");k[75]=1;
    da[freshAt]=bits(z,31u);color(false,"bright fresh effect");da[freshAt]=bits(z,17u);
    db[atH]=bits(z,31u);color(false,"bright held effect");db[atH]=bits(z,17u);
    f.err=.21f;color(false,"fresh miss");f.err=0;
    p.err=.21f;color(false,"held miss");p.err=0;
    p.tz=.182f;color(false,"different ray depths");p.tz=z;
    j.h[0]=j.f[0]+.002f;color(false,"translated grip");j.h[0]=j.f[0];
    j.q[2]=.002f;color(false,"rotated grip");j.q[2]=0;
    j.f[3]=0;color(false,"untracked grip");j.f[3]=1;
    pose.j[1].h[3]=1;color(false,"native pose");pose.j[1].h[3]=0;
    pose.j[0].h[3]=51;color(false,"expired");pose.j[0].h[3]=15;
    F.hero=false;color(false,"missing fresh guide");F.hero=true;
    H.hero=false;color(false,"missing held guide");H.hero=true;
    cfg.heldMoveBit=false;color(false,"missing movement");cfg.heldMoveBit=true;
    for(u32 mask:{0u,1u,18u,32u,48u}) {
        da[freshAt]=bits(z,mask);color(false,"wrong fresh surface");da[freshAt]=bits(z,16u);
        db[atH]=bits(z,mask);color(false,"wrong held surface");db[atH]=bits(z,16u);
    }
    db[atH+1]=bits(.15f,16u);color(true,"three samples");
    db[atH-1]=bits(.15f,16u);color(false,"discontinuous surface");

    // A very close wrap can leave the horizontal field of the current
    // eye. Require a continuous edge and the old eye's own hit.
    constexpr float clipZ=.112f;
    const float rayX=side>0?-1.46f:1.23f;
    k[0]=side*.064f;
    const f3 clipped{k[0]+rayX*clipZ,.012f,-clipZ};
    t=proj(cam,CD_,clipped);
    j.f[0]=clipped.x+.29f*.765f;j.f[1]=clipped.y-.06f;j.f[2]=-clipZ;
    for(int i=0;i<3;++i)j.h[i]=pose.tip[i]=j.f[i];
    j.h[0]+=phase*.00035f;pose.tip[0]+=.765f;
    j.q[0]=j.q[1]=j.q[2]=0;j.q[3]=j.f[3]=1;
    f={};p={};f.have=f.ok=p.have=p.ok=true;f.err=p.err=0;
    p.su=t;p.tz=p.sz=clipZ;f.su=t;f.tz=1.15f;
    stale=true;cfg.handsStill=true;
    const int border=F.dy(t.y)*w+(side>0?0:w-1),vc=H.dy(t.y)*w+H.dx(t.x);
    std::fill(da.begin(),da.end(),bits(f.tz,1u));
    std::fill(db.begin(),db.end(),bits(clipZ,17u));
    da[border]=bits(clipZ,16u);
    auto clippedGrip=[&](bool expected,const char* why) {
        f2 hit{};float tz=0;
        const bool ok=attachment(cam,F,H,cfg,t,f,p,hit,tz,stale);
        if(ok!=expected || (ok && (fabsf(tz-clipZ)>.0001f || fabsf(hit.x-t.x)*w>.01f ||
                                   fabsf(hit.y-t.y)*h>.01f))) {
            if(!errors)std::printf("Edge wrap %s side%d scale%d phase%d %d Hz expected %d\n",why,side,scale,phase,hz,int(expected));
            ++errors;
        }
    };
    for(int ticks:{1,3}) {
        pose.j[0].h[3]=1000.f*ticks/hz;
        pose.tip[3]=float(ticks);
        clippedGrip(true,"supported grip outside current eye");
    }
    pose.j[0].h[3]=50.1f;clippedGrip(false,"expired hold");
    pose.j[0].h[3]=0.f;clippedGrip(false,"missing hold clock");
    pose.j[0].h[3]=1000.f/hz;pose.tip[3]=1;
    k[0]=side*.16f;clippedGrip(false,"too far beyond border");k[0]=side*.064f;
    k[1]=side*.2f;clippedGrip(false,"beyond vertical extent");k[1]=0;
    stale=false;clippedGrip(false,"no hold rejection");stale=true;
    f.tz=.62f;clippedGrip(false,"near scene");f.tz=1.15f;
    f.fg=true;clippedGrip(false,"marked foreground");f.fg=false;
    cfg.handsStill=false;clippedGrip(false,"moving hand");cfg.handsStill=true;
    j.h[0]=j.f[0]+.002f;clippedGrip(false,"moving sword");j.h[0]=j.f[0];
    // The closer background allowance is exclusive to the missing eye.
    k[0]=0;f.su={.5f,.5f};
    int onScreen=F.dy(t.y)*w+F.dx(t.x);
    da[onScreen]=bits(clipZ,17u);
    clippedGrip(false,"near background and both eyes in bounds");
    f.tz=2.1f;clippedGrip(true,"distant background and both eyes in bounds");
    f.tz=1.15f;f.su=t;k[0]=side*.064f;da[onScreen]=bits(f.tz,1u);
    // A co-moving camera and grip can still have a valid registered hit.
    cfg.handsStill=false;
    j.h[0]=j.f[0]+side*.001f;k[20]=side*.001f;
    clippedGrip(true,"sliding grip");
    k[20]=0;clippedGrip(false,"grip moves independently");
    k[20]=-side*.001f;clippedGrip(false,"opposed motion");
    k[20]=side*.001f;j.q[0]=.002f;clippedGrip(false,"turning grip");j.q[0]=0;
    pose.j[0].h[3]=4;clippedGrip(false,"implausible grip speed");
    pose.j[0].h[3]=1000.f/hz;
    k[20]=0;j.h[0]=j.f[0];cfg.handsStill=true;
    // The held mark can outlast the fresh mark for one stationary pair.
    const int inward=side>0?1:-1;
    da[border]=bits(clipZ,1u);
    for(int i:{inward,-w,w})da[border+i]=bits(clipZ,0u);
    clippedGrip(true,"grip just stopped");
    for(int i:{inward,-w,w}) {
        da[border+i]=bits(clipZ,32u);clippedGrip(false,"armor touches border");
        da[border+i]=bits(clipZ,2u);clippedGrip(false,"effect touches border");
        da[border+i]=bits(.222f,1u);clippedGrip(false,"depth jump at border");
        da[border+i]=bits(clipZ,0u);
    }
    j.h[0]=j.f[0]+.0007f;clippedGrip(false,"unsettled border");j.h[0]=j.f[0];
    // An unmarked but continuous wrap on the far horizontal border.
    // In the near-eye view only, the visible depth is still measured.
    for(int i:{0,inward,-w,w,inward-w,inward+w})da[border+i]=bits(clipZ+.011f,1u);
    clippedGrip(false,"unsupported mode");
    cfg.ownership=12;
    GripT trackedHands{};
    clippedGrip(false,"no grip transforms");H.g=&trackedHands;
    for(int m:{0,1,2}){trackedHands.mask=m;clippedGrip(false,"incomplete tracking");}
    trackedHands.mask=3;
    clippedGrip(true,"settled horizontal wrap");
    for(int i:{0,inward,-w,w,inward-w,inward+w}) {
        for(unsigned marker:{2u,16u,32u}) {
            da[border+i]=bits(clipZ+.011f,marker);
            clippedGrip(false,"border mixed tags");
        }
        da[border+i]=bits(clipZ-.008f,1u);
        clippedGrip(false,"thin foreground");
        da[border+i]=bits(clipZ+.011f,1u);
    }
    for(int i:{0,1,-1,w,-w,2*w+2,2*w-2,-2*w+2,-2*w-2}) {
        db[vc+i]=bits(clipZ,33u);clippedGrip(false,"armor overlaps held");
        db[vc+i]=bits(clipZ,17u);
    }
    for(float offset:{-.011f,.025f}) {
        for(int i:{0,inward,-w,w,inward-w,inward+w})da[border+i]=bits(clipZ+offset,1u);
        clippedGrip(false,"incompatible quiet surface");
    }
    for(int i:{0,inward,-w,w,inward-w,inward+w})da[border+i]=bits(clipZ+.011f,1u);
    j.h[0]=j.f[0]+.0007f;clippedGrip(false,"displaced grip");j.h[0]=j.f[0];
    j.q[0]=.0005f;clippedGrip(false,"grip twist");j.q[0]=0;
    k[20]=.0008f;clippedGrip(false,"translated eye");k[20]=0;
    pose.tip[3]=2;clippedGrip(false,"old measured wrap");pose.tip[3]=1;
    pose.j[0].h[3]=25;clippedGrip(false,"late measured wrap");pose.j[0].h[3]=1000.f/hz;
    cfg.handsStill=false;clippedGrip(false,"moving wrist");cfg.handsStill=true;
    H.g=nullptr;cfg.ownership=8;
    da[border]=bits(clipZ,1u);
    for(int i:{inward-w,inward+w})da[border+i]=bits(f.tz,1u);
    for(int i:{inward,-w,w})da[border+i]=bits(f.tz,1u);
    // The opposite eye has only distant unmarked scene here.
    // The measured wrap still has to occupy this eye's full neighborhood.
    da[border]=bits(f.tz,0u);
    clippedGrip(true,"missing fresh border, full held footprint");
    // The measured grip can drift with a steady tracked wrist. The
    // old ray and its displaced footprint must both remain uncovered.
    auto driftGrip=[&](float mm,bool expected,const char* why) {
        j.h[0]=j.f[0]+side*mm*.001f;
        f2 uv{};float depth{};
        const bool ok=attachment(cam,F,H,cfg,t,f,p,uv,depth,stale);
        const auto reached=fabsf(mm)>1.f?t:proj(cam,CB_,{clipped.x+j.h[0]-j.f[0]-k[20],clipped.y,-clipZ});
        if(ok!=expected || (ok && (fabsf(depth-clipZ)>.0001f ||
                fabsf(uv.x-reached.x)*w>.01f || fabsf(uv.y-reached.y)*h>.01f))) {
            if(!errors)std::printf("Drifting wrap %s side%d scale%d phase%d %d Hz expected %d got %d\n",
                                   why,side,scale,phase,hz,int(expected),int(ok));
            ++errors;
        }
        j.h[0]=j.f[0];
    };
    auto& wrist=pose.j[1];
    wrist.f[3]=1;
    for(int age:{1,3}) {
        pose.j[0].h[3]=1000.f*age/hz;pose.tip[3]=float(age);
        for(float mm:{.51f,.99f,1.01f,1.25f,-1.25f,1.8f,2.5f,2.99f})
            driftGrip(mm,true,"two clear footprints");
        driftGrip(3.01f,false,"large uncorroborated translation");
    }
    pose.j[0].h[3]=1000.f/hz;pose.tip[3]=1;
    wrist.f[3]=0;driftGrip(1.1f,false,"missing wrist");wrist.f[3]=1;
    wrist.f[0]=.00026f;driftGrip(1.1f,false,"wrist moves");wrist.f[0]=0;
    k[20]=.00051f;driftGrip(1.1f,false,"camera moves");k[20]=0;
    j.q[1]=.0011f;driftGrip(1.1f,false,"turning blade");j.q[1]=0;
    stale=false;driftGrip(1.1f,false,"fresh owns the ray");stale=true;
    f.fg=true;driftGrip(1.1f,false,"fresh hand");f.fg=false;
    p.tz=clipZ+.0031f;driftGrip(1.1f,false,"different layers");p.tz=clipZ;
    da[border]=bits(clipZ,33u);driftGrip(1.1f,false,"border arm");da[border]=bits(f.tz,0u);
    db[vc+w+1]=bits(clipZ,33u);driftGrip(1.1f,false,"corner hand");db[vc+w+1]=bits(clipZ,17u);
    db[vc+w-1]=bits(clipZ,3u);driftGrip(1.1f,false,"sparse coverage");db[vc+w-1]=bits(clipZ,17u);
    db[vc-w-1]=bits(.15f,17u);driftGrip(1.1f,false,"depth discontinuity");db[vc-w-1]=bits(clipZ,17u);
    cfg.handsStill=false;driftGrip(1.1f,false,"moving hand");cfg.handsStill=true;
    wrist.f[3]=0;
    for(int delta:{-2*w-2,-2*w+2,2*w-2,2*w+2}) {
        db[vc+delta]=bits(clipZ,32u);clippedGrip(false,"covered held diagonal");
        db[vc+delta]=bits(.31f,17u);clippedGrip(false,"held depth discontinuity");
        db[vc+delta]=bits(clipZ,17u);
    }
    da[border]=bits(f.tz,32u);clippedGrip(false,"armor on far border");
    da[border]=bits(.35f,0u);clippedGrip(false,"intermediate background");
    da[border]=bits(.125f,17u);
    for(int i:{inward,-w,w})da[border+i]=bits(.125f,17u);
    clippedGrip(true,"near continuation");
    for(int i:{inward,-w,w})da[border+i]=bits(f.tz,1u);
    for(u32 mark:{0u,2u,18u,32u,48u}) {
        da[border]=bits(clipZ,mark);clippedGrip(false,"unsupported border");
    }
    da[border]=bits(.129f,17u);clippedGrip(false,"unrelated border depth");
    da[border]=bits(clipZ,17u);
    for(int i:{-1,1,-w,w}) {
        db[vc+i]=bits(clipZ,49u);clippedGrip(false,"hand touches held edge");
        db[vc+i]=bits(clipZ,17u);
    }
    db[vc]=bits(clipZ,18u);clippedGrip(false,"held effect");
    db[vc]=bits(clipZ,17u);
    da[F.dy(t.y)*w+F.dx(t.x)]=bits(1.15f,4u);clippedGrip(false,"fresh effect");

    return errors;
}
int main(){
    int errors=0;
    for(int side:{-1,1})for(int phase:{-1,0,1})for(int scale:{2,3,4})
        for(int hz:{60,72,75,80,90,100,110,120,144,165})errors+=run(side,phase,scale,hz);
    std::printf("Near attachment, 180 combinations, %d failures\n",errors);
    return errors!=0;
}

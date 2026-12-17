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
    return errors;
}
int main(){
    int errors=0;
    for(int side:{-1,1})for(int phase:{-1,0,1})for(int scale:{2,3,4})
        for(int hz:{60,72,75,80,90,100,110,120,144,165})errors+=run(side,phase,scale,hz);
    std::printf("Near attachment, 180 combinations, %d failures\n",errors);
    return errors!=0;
}

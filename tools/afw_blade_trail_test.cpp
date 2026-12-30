// A moving highlight belongs on the blade. Test light carried at
// background depth beside its old position, and a genuine star in the
// current background footprint. Preserve the actual moving steel.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;
using namespace afwseed;
static int trial(int side,int phase,int scale,int hz,float tilt) {
    const int W=180,H=96,dw=W*scale/3,dh=H*scale/3;
    constexpr float n=.10f,blade=.51f,back=11.f;
    auto bits=[](float z,u32 m){return (asU(n/z)&~63u)|m;};
    float k[88]{};
    for(int i=0;i<3;i++) {
        float* c=k+20*i;c[3]=n;c[4]=c[9]=c[14]=1;
        c[16]=-1;c[17]=1;c[18]=.9f;c[19]=-.9f;
    }
    k[0]=.064f*side;k[11]=phase*.31f/dw;k[31]=-phase*.29f/dw;
    k[60]=W;k[61]=H;k[62]=1.f/W;k[63]=1.f/H;k[64]=k[66]=dw;k[65]=k[67]=dh;
    k[75]=k[78]=k[83]=1;k[84]=.2f;K cam{k};
    std::vector<u32> da(dw*dh),db(dw*dh);
    std::vector<float> ca(W*H*3),cb(W*H*3);
    Src A{{W,H,ca.data()},{dw,dh,da.data()}},B{{W,H,cb.data()},{dw,dh,db.data()}};
    SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;cfg.heldMoveBit=true;cfg.ownership=8;cfg.early=.5f;
    afw_surface::Pair pose{};pose.tip[3]=1;pose.j[0].h[3]=1000.f/hz;
    auto& j=pose.j[3];j.f[3]=j.q[3]=1;
    cfg.material=&pose;cfg.surfaceAgeMs=pose.j[0].h[3];g_trComp=1;
    int bad=0;
    const int x=W/2,y=H/2;
    f2 t{(x+.5f)/W,(y+.5f)/H};
    InverseRay r(cam,CA_,t);
    SrcCam F{&A,CA_,dw,dh,n,true,.6f},Hd{&B,CB_,dw,dh,n,true,.6f};
    F.jitter={k[11],k[15]};Hd.jitter={k[31],k[35]};
    Cand f{},h{};
    f.have=f.ok=f.initialTile=h.have=h.ok=h.initialTile=true;
    f.su=f.colorUV=r.uv(back);h.su=h.colorUV=t;
    f.err=h.err=0;f.sz=f.tz=h.sz=h.tz=back;
    const int ax=F.dx(f.su.x),ay=F.dy(f.su.y),hx=Hd.dx(t.x),hy=Hd.dy(t.y);
    const float dx=2.f*blade*side/dw;
    const float base=(2*t.x-1)*blade+dx;
    j.h[0]=base-.30f*tilt; j.f[0]=j.h[0]+7*dx;pose.tip[0]=j.f[0]+.60f*tilt;
    j.f[1]=j.h[1]=-.30f;pose.tip[1]=.30f;
    j.f[2]=j.h[2]=pose.tip[2]=-blade;
    const auto ref=j;
    const f3 halo{.66f,.69f,.70f};
    auto reset=[&]() {
        std::fill(da.begin(),da.end(),bits(back,0));
        std::fill(db.begin(),db.end(),bits(back,0));
        std::fill(ca.begin(),ca.end(),.08f);
        std::fill(cb.begin(),cb.end(),.98f);
        db[hx+side+hy*dw]=bits(blade,16);
    };
    auto check=[&](bool fade) {
        const f3 result=bladeTrail(cam,F,Hd,cfg,t,f,h,halo);
        const f3 wanted=fade?f3{.138f,.141f,.142f}:halo;
        if(squared(result-wanted)>1.e-8f)++bad;
    };
    reset();check(true);
    // Very light coverage can be shared by the entire scene. Even
    // in that case the two world centers must match, the blade must be
    // moving off this ray and its neighbor must really be bright steel.
    auto faint=[&]() {
        reset();
        std::fill(da.begin(),da.end(),bits(back,1));
        std::fill(db.begin(),db.end(),bits(back,1));
        db[hx+side+hy*dw]=bits(blade,17);
    };
    faint();check(true);
    // Faint marked backgrounds also require bright steel for a
    // normally projected, straight blade. Keep dim details intact.
    std::fill(cb.begin(),cb.end(),.30f);
    {
        const f3 low{.18f,.18f,.18f};
        if(squared(bladeTrail(cam,F,Hd,cfg,t,f,h,low)-low)>1.e-8f)++bad;
    }
    faint();check(true);
    for(u32 m=0;m<64;m++){
        da[ax+ay*dw]=bits(back,m);check(m==1u);da[ax+ay*dw]=bits(back,1);
        db[hx+hy*dw]=bits(back,m);check(m==1u);db[hx+hy*dw]=bits(back,1);
        db[hx+side+hy*dw]=bits(blade,m);check(m==16u || m==17u);
        db[hx+side+hy*dw]=bits(blade,17);
    }
    for(int dv=0;dv<=1;++dv)for(int du=0;du<=1;++du){
        const int cx=int(floorf(f.su.x*W-.5f))+du;
        const int cy=int(floorf(f.su.y*H-.5f))+dv;
        auto& star=ca[3*(cx+cy*W)+1];
        star=.85f;check(false);star=.08f;
    }
    for(u32 m:{2u,3u,7u,15u,32u,48u}){
        da[ax+(ay+1)*dw]=bits(back,m);check(false);
        da[ax+(ay+1)*dw]=bits(back,1);
        db[hx+(hy+1)*dw]=bits(back,m);check(m<=3u);
        db[hx+(hy+1)*dw]=bits(back,1);
    }
    da[ax+(ay+1)*dw]=bits(.95f,1);check(false);faint();
    // The two world centers and the departing bright steel can
    // share atmospheric coverage. Preserve an opaque flame, a
    // mismatched edge, current bright detail and warm light.
    auto sheet=[&](u32 a,u32 b,u32 steel) {
        reset();
        std::fill(da.begin(),da.end(),bits(back,a));
        std::fill(db.begin(),db.end(),bits(back,b));
        db[hx+side+hy*dw]=bits(blade,steel);
    };
    for(u32 m=2;m<=12;m++) {
        sheet(m,m,16u|m);check(true);
        sheet(m,m+1,16u|m);check(m<12);
        sheet(m+1,m,16u|m);check(m<12);
        sheet(m,m+2,16u|m);check(false);
    }
    sheet(15,15,31);check(false);
    sheet(7,7,7);check(false);
    sheet(7,7,55);check(false);
    sheet(7,8,23);check(true);
    std::fill(ca.begin(),ca.end(),.87f);check(false);
    sheet(7,8,23);
    for(size_t i=2;i<cb.size();i+=3)cb[i]=.66f;
    check(false);
    sheet(7,8,23);
    const f3 flame{.79f,.48f,.21f};
    if(squared(bladeTrail(cam,F,Hd,cfg,t,f,h,flame)-flame)>1.e-8f)++bad;
    f.tz=back*.98f;check(false);f.tz=back;
    j.f[0]=j.h[0];pose.tip[0]=j.f[0]+.60f*tilt;check(false);
    j=ref;pose.tip[0]=j.f[0]+.60f*tilt;
    faint();
    f.tz=back-1.f;check(false);f.tz=back;
    f.fg=true;check(false);f.fg=false;
    h.fg=true;check(false);h.fg=false;
    j.f[3]=0;check(false);j=ref;
    pose.j[1].h[3]=1;check(false);pose.j[1].h[3]=0;
    j.f[0]=j.h[0]+.4f*dx;pose.tip[0]=j.f[0]+.60f*tilt;check(false);
    j=ref;pose.tip[0]=j.f[0]+.60f*tilt;
    std::fill(cb.begin(),cb.end(),.22f);check(false);
    // The low marker on steel alone must not relax either world center.
    reset();db[hx+side+hy*dw]=bits(blade,17);check(false);
    reset();check(true);
    // A curved edge can move away from a world ray as the straight
    // hand-to-tip line crosses it. The steel must be on the receding
    // side, unless the upper blade has travelled well past the ray.
    faint();
    j.h[0]=ref.h[0]-4.3f*dx;
    j.f[0]=ref.h[0]+2.3f*dx;
    pose.tip[0]=j.f[0]+.60f*tilt;
    check(true);
    std::fill(cb.begin(),cb.end(),.29f);
    {
        const f3 low{.22f,.22f,.22f};
        if(squared(bladeTrail(cam,F,Hd,cfg,t,f,h,low)-low)>1.e-8f)++bad;
    }
    faint();
    std::swap(j.h[0],j.f[0]);pose.tip[0]=j.f[0]+.60f*tilt;
    check(false);
    j.h[0]=ref.h[0]-3.f*dx;
    j.f[0]=ref.h[0]+1.f*dx;pose.tip[0]=j.f[0]+.60f*tilt;
    check(false);
    j.h[0]=ref.h[0]-9.f*dx;
    j.f[0]=ref.h[0]+8.f*dx;pose.tip[0]=j.f[0]+.60f*tilt;
    check(false);
    j=ref;pose.tip[0]=j.f[0]+.60f*tilt;
    faint();
    db[hx+(hy+1)*dw]=bits(back,3);check(true);
    db[hx+hy*dw]=bits(back,0);check(false);
    db[hx+hy*dw]=bits(back,1);da[ax+ay*dw]=bits(back,0);check(false);
    reset();check(true);
    // The four fresh taps have independent authority to retain real light.
    const int ix=int(floorf(f.su.x*W-.5f)),iy=int(floorf(f.su.y*H-.5f));
    for(int v=0;v<=1;++v)for(int u=0;u<=1;++u) {
        auto& bright=ca[3*(ix+u+(iy+v)*W)+1];
        bright=.85f;check(false);bright=.08f;
    }
    f.fg=true;check(false);f.fg=false;
    h.fg=true;check(false);h.fg=false;
    f.tz=blade;check(false);f.tz=back;
    h.tz=blade;check(false);h.tz=back;
    h.err=.55f;check(false);h.err=0;
    f.initialTile=false;check(false);f.initialTile=true;
    h.initialTile=false;check(false);h.initialTile=true;
    j.f[3]=0;check(false);j=ref;
    pose.j[1].h[3]=1;check(false);pose.j[1].h[3]=0;
    // No motion, subpixel motion and an unrelated nearby object.
    j.f[0]=j.h[0];pose.tip[0]=j.f[0]+.60f*tilt;check(false);
    j.f[0]=j.h[0]+.4f*dx;pose.tip[0]=j.f[0]+.60f*tilt;check(false);
    j=ref;pose.tip[0]=j.f[0]+.60f*tilt;
    j.h[0]+=.09f;check(false);j=ref;
    cfg.disabled=afw_live::TransparentFresh;check(false);cfg.disabled=0;
    cfg.disabled=afw_live::ThinWorld;check(false);
    cfg.disabled=afw_live::WorldColorFootprint;check(false);cfg.disabled=0;
    cfg.worldEdges=false;check(false);cfg.worldEdges=true;
    cfg.worldColorFootprint=false;check(false);cfg.worldColorFootprint=true;
    // A real fire sheet, a moving hand and the blade itself must survive.
    for(u32 m:{1u,5u,9u,15u,16u,32u,48u}) {
        da[ax+ay*dw]=bits(back,m);check(false);reset();
        db[hx+hy*dw]=bits(back,m);check(false);reset();
    }
    db[hx+side+hy*dw]=bits(blade,0);check(false);reset();
    db[hx+side+hy*dw]=bits(blade,16|8);check(false);reset();
    db[hx+side+hy*dw]=bits(blade,16|32);check(false);reset();
    std::fill(cb.begin(),cb.end(),.22f);check(false);
    reset();check(true);
    if(bad)std::printf("side %d phase %d scale %d rate %d failures %d\n",side,phase,scale,hz,bad);
    return bad;
}
int main(){
    int errors=0;
    for(int side:{-1,1})for(int phase:{-1,0,1})for(int scale:{2,3})
        for(int hz:{60,72,90,120,144})for(float tilt:{-.25f,0.f,.25f})
            errors+=trial(side,phase,scale,hz,tilt);
    std::printf("Moving bright blade, 180 combinations, %d failures\n",errors);
    return errors!=0;
}

// A crossing blade can hide the same distant point in both cameras.
// Verify the color-only correction using distinct near and far projections.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;
using namespace afwseed;
static int trial(int side,int phase,int scale,int hz) {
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
    GripT g{};g.mask=3;g.q[0][3]=g.q[1][3]=1;
    afw_surface::Pair pose{};pose.tip[3]=1;pose.j[0].h[3]=1000.f/hz;
    auto& j=pose.j[3];j.f[3]=j.q[3]=1;
    cfg.material=&pose;cfg.surfaceAgeMs=pose.j[0].h[3];g_trComp=1;
    int bad=0;
    const int x=W/2,y=H/2;
    f2 t{(x+.5f)/W,(y+.5f)/H};
    InverseRay r(cam,CA_,t);
    const int fx=int((r.uv(back).x+k[11])*dw);
    const f2 old=t,front=r.uv(blade);
    const f2 distant{t.x+float(side)*.25f,t.y};
    SrcCam F{&A,CA_,dw,dh,n,true,.6f},Hd{&B,CB_,dw,dh,n,true,.6f};
    F.jitter={k[11],k[15]};Hd.jitter={k[31],k[35]};
    const int u=F.dx(front.x),v=F.dy(front.y);
    const int hx=Hd.dx(old.x),hy=Hd.dy(old.y);
    if(std::abs(u-fx)<6)return 1;
    j.f[0]=pose.tip[0]=k[0]+(r.uv(back).x*2-1)*blade;
    j.h[0]=(2*t.x-1)*blade;
    j.f[1]=j.h[1]=-.3f;pose.tip[1]=.3f;
    j.f[2]=j.h[2]=pose.tip[2]=-blade;
    Cand h{};
    h.have=h.ok=true;h.err=0;h.su=old;h.tz=h.sz=blade;
    auto reset=[&](u32 flags){
        std::fill(da.begin(),da.end(),bits(back,flags));
        std::fill(db.begin(),db.end(),bits(back,flags));
        std::fill(ca.begin(),ca.end(),.08f);
        std::fill(cb.begin(),cb.end(),.08f);
        for(int y=0;y<dh;++y)for(int dx=-1;dx<=1;++dx){
            db[hx+dx+y*dw]=da[fx+dx+y*dw]=bits(blade,16);
        }
        da[u+v*dw]=bits(back,0);
    };
    auto check=[&](bool fade,float depth,f2 sample,f3 value){
        auto a=bladeFill(cam,F,Hd,cfg,t,h,depth,sample,value);
        if(fade ? fabsf(a.x-.1825f)>.0001f : squared(a-value)>1.e-9f)++bad;
    };
    const f3 glint{.90f,.92f,.97f};
    reset(0);check(true,back,distant,glint);
    // One remote bright patch should not keep a displaced glint.
    // Two supporting patches or a different exposed depth retain it.
    auto patch=[&](std::vector<float>& rgb,const SrcCam& src,int center){
        for(int off:{3,5}) {
            const int x=int(src.ux(center+off)*W),y=int(src.uy(v)*H);
            for(int c=0;c<3;++c)rgb[3*(x+y*W)+c]=.80f;
        }
    };
    auto shade=[&](float expected){
        const f3 out=bladeFill(cam,F,Hd,cfg,t,h,back,distant,glint);
        if(fabsf(out.x-expected)>.0001f)++bad;
    };
    patch(ca,F,fx);shade(.6025f);
    da[u+v*dw]=bits(back*.75f,0);shade(.8125f);
    da[u+v*dw]=bits(back,0);
    patch(cb,Hd,hx);shade(.8125f);
    reset(0);
    cfg.disabled=afw_live::ThinWorld;check(false,back,distant,glint);
    cfg.disabled=afw_live::WorldColorFootprint;check(false,back,distant,glint);
    cfg.disabled=afw_live::TransparentFresh;check(false,back,distant,glint);
    cfg.disabled=0;
    cfg.worldEdges=false;check(false,back,distant,glint);cfg.worldEdges=true;
    cfg.worldColorFootprint=false;check(false,back,distant,glint);cfg.worldColorFootprint=true;
    check(false,back,t,glint);
    check(false,blade,distant,glint);
    check(false,3.5f,distant,glint);
    check(false,back,distant,{.85f,.36f,.06f});
    check(false,back,distant,{.10f,.10f,.10f});
    da[fx+v*dw]=bits(back,0);check(false,back,distant,glint);
    da[fx+v*dw]=bits(blade,16|8);check(false,back,distant,glint);
    da[fx+v*dw]=bits(blade,32);check(false,back,distant,glint);
    reset(0);
    da[u+v*dw]=bits(blade,16);check(false,back,distant,glint);
    reset(0);
    db[hx+hy*dw]=bits(blade,8|16);check(false,back,distant,glint);
    reset(0);j.f[3]=0;check(false,back,distant,glint);j.f[3]=1;
    h.fg=true;check(false,back,distant,glint);h.fg=false;
    j.h[0]+=.05f;check(false,back,distant,glint);j.h[0]-=.05f;
    reset(9);check(false,back,distant,glint);
    reset(32);check(false,back,distant,glint);
    reset(0);std::fill(ca.begin(),ca.end(),.9f);
    check(false,back,distant,glint);
    // The glove can obscure the handle in only one eye. The held
    // handle is valid only while the pose and its depth footprint agree.
    constexpr float grip=.19f;
    const f3 p=rotR(cam,CB_,ray(cam,CB_,t))*grip;
    Hd.g=&g;h.sz=h.tz=grip;
    j.f[0]=j.h[0]=pose.tip[0]=g.a[1][0]=g.b[1][0]=p.x;
    j.f[1]=j.h[1]=p.y+.08f;pose.tip[1]=p.y+.72f;g.a[1][1]=g.b[1][1]=p.y;
    j.f[2]=j.h[2]=pose.tip[2]=g.a[1][2]=g.b[1][2]=p.z;
    std::fill(da.begin(),da.end(),bits(grip-.01f,33));
    std::fill(db.begin(),db.end(),bits(grip,1));
    bool farFill=false;
    auto still=[&](bool expect) {
        if(quietHilt(cam,F,Hd,cfg,t,h,farFill)!=expect)++bad;
    };
    still(true);
    cfg.disabled=afw_live::ThinWorld;still(false);cfg.disabled=0;
    j.f[0]+=.001f;still(false);j.f[0]=j.h[0];
    j.q[1]=.002f;still(false);j.q[1]=0;
    pose.j[0].h[3]=51;still(false);pose.j[0].h[3]=1000.f/hz;
    h.su.x+=.25f/W;still(false);h.su=t;
    g.a[1][1]=p.y+.11f;still(false);g.a[1][1]=p.y;
    j.f[1]=j.h[1]=p.y-.08f;still(false);j.f[1]=j.h[1]=p.y+.08f;
    j.f[0]=j.h[0]=pose.tip[0]=p.x+.052f;still(false);
    j.f[0]=j.h[0]=pose.tip[0]=p.x;
    std::fill(da.begin(),da.end(),bits(grip-.01f,1));still(false);
    std::fill(da.begin(),da.end(),bits(grip-.01f,48));still(false);
    std::fill(da.begin(),da.end(),bits(grip-.01f,34));still(false);
    std::fill(da.begin(),da.end(),bits(grip-.002f,32));still(false);
    std::fill(da.begin(),da.end(),bits(grip+.015f,32));still(false);
    std::fill(da.begin(),da.end(),bits(grip-.01f,32));still(true);
    db[hx+hy*dw]=bits(grip,16);still(false);
    db[hx+hy*dw]=bits(grip,2);still(false);
    db[hx+hy*dw]=bits(grip,32);still(false);
    db[hx+hy*dw]=bits(grip,0);
    db[hx-1+hy*dw]=bits(grip-.02f,0);still(true);
    db[hx+1+hy*dw]=bits(grip,32);still(false);
    // The movement bit alone cannot establish ownership. Require a
    // coherent interior under the nearer glove in the current eye.
    std::fill(db.begin(),db.end(),bits(grip,16));still(false);farFill=true;still(true);
    db[hx+hy*dw]=bits(grip,17);still(false);db[hx+hy*dw]=bits(grip,16);
    db[hx+1+hy*dw]=bits(grip,17);still(false);
    db[hx+1+hy*dw]=bits(grip,0);still(false);
    db[hx+1+hy*dw]=bits(grip+.003f,16);still(false);
    db[hx+1+hy*dw]=bits(grip,16);
    std::fill(da.begin(),da.end(),bits(grip-.045f,32));still(false);
    std::fill(da.begin(),da.end(),bits(grip-.003f,32));still(false);
    std::fill(da.begin(),da.end(),bits(grip-.01f,32));still(true);
    // The outer handle requires a second observation of the same
    // depth on the current glove boundary. Check both eye orders.
    constexpr float edge=.318f;
    const f3 e=rotR(cam,CB_,ray(cam,CB_,t))*edge;
    h.tz=h.sz=edge;
    j.f[0]=j.h[0]=pose.tip[0]=e.x+.046f;g.a[1][0]=g.b[1][0]=e.x;
    j.f[1]=j.h[1]=e.y+.13f;pose.tip[1]=e.y+.78f;g.a[1][1]=g.b[1][1]=e.y;
    j.f[2]=j.h[2]=pose.tip[2]=g.a[1][2]=g.b[1][2]=e.z;
    std::fill(db.begin(),db.end(),bits(edge,1));
    std::fill(da.begin(),da.end(),bits(edge+.01f,33));still(false);
    const f2 at=r.uv(edge);
    const int center=F.dx(at.x)+dw*F.dy(at.y);
    da[center+side]=bits(edge+.001f,1);farFill=false;still(false);farFill=true;still(true);
    da[center+side]=bits(edge+.004f,1);still(false);
    da[center+side]=bits(edge,17);still(false);
    da[center+side]=bits(edge,1);still(true);
    da[center]=bits(edge+.018f,32);still(false);
    da[center]=bits(edge-.036f,32);still(false);
    da[center]=bits(edge-.010f,33);still(true);
    db[hx+1+hy*dw]=bits(edge,17);still(false);
    db[hx+1+hy*dw]=bits(edge+.009f,1);still(false);
    db[hx+1+hy*dw]=bits(edge,1);still(true);
    // The flared grip and the narrower wrap just below the guard are
    // measured at different ranges. Test only the row-behind fallback.
    for(bool nearer:{false,true}) {
        const float z=nearer?.248f:.365f;
        const f3 w=rotR(cam,CB_,ray(cam,CB_,t))*z;
        const float radial=nearer?.052f:.018f;
        h.sz=h.tz=z;
        j.f[0]=j.h[0]=pose.tip[0]=w.x+radial;g.a[1][0]=g.b[1][0]=w.x;
        j.f[1]=j.h[1]=w.y+(nearer?.17f:.055f);pose.tip[1]=w.y+.78f;g.a[1][1]=g.b[1][1]=w.y;
        j.f[2]=j.h[2]=pose.tip[2]=g.a[1][2]=g.b[1][2]=w.z;
        const f2 probe=r.uv(z);
        const int at=F.dx(probe.x)+dw*F.dy(probe.y);
        auto glove=[&](float gap,u32 tag){std::fill(da.begin(),da.end(),bits(z-gap,tag));};
        auto observed=[&](bool wanted){
            if(quietHilt(cam,F,Hd,cfg,t,h,false,true)!=wanted)++bad;
        };
        std::fill(db.begin(),db.end(),bits(z,1));glove(.022f,33);farFill=false;
        still(false);observed(true);glove(.022f,32);observed(true);
        glove(.008f,32);observed(false);glove(.038f,32);observed(false);
        glove(.022f,34);observed(false);glove(.022f,1);observed(false);
        glove(.022f,33);da[at+side]=da[at+dw]=bits(z,1);observed(true);
        da[at-dw]=bits(z,1);observed(false);glove(.022f,33);
        db[hx+hy*dw]=bits(z,16);observed(false);db[hx+hy*dw]=bits(z,1);
        db[hx+1+hy*dw]=bits(z,17);observed(false);
        db[hx+1+hy*dw]=bits(z+.004f,1);observed(false);
        // A single flat-ring miss is admissible only at the neck, with
        // a measured glove on that tap and three current glove neighbors.
        db[hx+1+hy*dw]=bits(z-.019f,33);observed(!nearer);
        still(false);
        db[hx+1+hy*dw]=bits(z-.027f,33);observed(false);
        db[hx+1+hy*dw]=bits(z-.019f,34);observed(false);
        db[hx+1+hy*dw]=bits(z-.019f,1);observed(false);
        db[hx+1+hy*dw]=bits(z-.019f,32);observed(!nearer);
        db[hx-1+hy*dw]=bits(z-.022f,32);observed(false);
        db[hx-1+hy*dw]=bits(z,1);
        da[at+side]=bits(z,1);observed(!nearer);
        da[at+dw]=bits(z,1);observed(false);glove(.022f,33);
        h.su.x+=.04f/W;observed(false);h.su=t;
        j.h[0]+=.001f;observed(false);j.h[0]=j.f[0];
        pose.j[0].h[3]=51;observed(false);pose.j[0].h[3]=1000.f/hz;
        db[hx+1+hy*dw]=bits(z,1);observed(true);
        // At the half-millimeter boundary the weapon can move while
        // both hand transforms, the glove depth and wrap stay fixed.
        // A moving grip, another class or age beyond 50 ms still fails.
        for(float age:{13.9f,41.4f}) {
            pose.j[0].h[3]=age;
            j.f[0]=j.h[0]+.00049f;observed(true);
            j.f[0]=j.h[0]+.00051f;observed(true);still(false);
            j.f[0]=j.h[0]+.00091f;observed(false);
            j.f[0]=j.h[0]+.00072f;observed(true);
            j.q[2]=.00003f;observed(false);j.q[2]=0;
            for(int i=0;i<2;i++){
                g.b[i][1]=g.a[i][1]+.00002f;observed(false);g.b[i][1]=g.a[i][1];
                g.q[i][0]=.00003f;observed(false);g.q[i][0]=0;
            }
            h.su.x+=.04f/W;observed(false);h.su=t;
            db[hx+1+hy*dw]=bits(z-.019f,33);observed(!nearer);
            db[hx+1+hy*dw]=bits(z,1);glove(.008f,33);observed(false);
            glove(.028f,33);observed(nearer);
            glove(.022f,33);pose.j[0].h[3]=51;observed(false);
            j.f[0]=j.h[0];
        }
        pose.j[0].h[3]=1000.f/hz;
        h.su.x+=.04f/W;observed(false);h.su=t;
        j.h[0]+=.001f;observed(false);j.h[0]=j.f[0];
        j.q[2]=.002f;observed(false);j.q[2]=0;
        pose.j[0].h[3]=51;observed(false);pose.j[0].h[3]=1000.f/hz;
        cfg.disabled=afw_live::TransparentFresh;observed(false);cfg.disabled=0;
        g.a[1][1]=w.y+.11f;observed(false);g.a[1][1]=w.y;
        j.f[0]=j.h[0]=pose.tip[0]=w.x+.058f;observed(false);
    }

    if(bad)std::printf("side %d phase %d scale %d rate %d failures %d\n",side,phase,scale,hz,bad);
    return bad;
}
int main(){
    int errors=0;
    for(int side:{-1,1})for(int phase:{-1,0,1})for(int scale:{2,3})
        for(int hz:{60,72,90,120,144})errors+=trial(side,phase,scale,hz);
    std::printf("Double occlusion, 60 combinations, %d failures\n",errors);
    return errors!=0;
}

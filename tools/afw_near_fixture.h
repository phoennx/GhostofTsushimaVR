// Shared synthetic dual-eye fixture for near garment and forearm contacts.
// The two source colors identify ownership even if both depths agree.
#pragma once
#include "../mod/src/afwseed.h"
#include <cstdio>

namespace near_fixture {
using namespace afwseed;

struct Scene {
    static constexpr int W=1024,H=128;
    static constexpr float nearM=.1f;
    static u32 mark(float z,u32 bits){return (asU(nearM/z)&~63u)|bits;}

    int side,x,center,checks=0,failures=0;
    std::vector<float> ac,bc;
    std::vector<u32> da,db;
    Src a,b;
    SrcCam F,B;
    float k[88]{};
    K cam{k};
    SCfg cfg;
    GripT g{};
    afw_surface::Pair pair{};
    Cand f{};
    f2 t{};
    f3 rayD{};

    explicit Scene(int eye):side(eye),ac(3*W*H),bc(3*W*H),da(W*H),db(W*H),
        a{{W,H,ac.data()},{W,H,da.data()}},b{{W,H,bc.data()},{W,H,db.data()}},
        F{&a,CA_,W,H,nearM,true,.6f},B{&b,CB_,W,H,nearM,true,.6f}{
        for(int i=0;i<W*H;++i){ac[3*i]=1;bc[3*i+1]=1;}
    }

    // World Y points up. All three cameras look straight down.
    void reset(float tangent,float za,u32 ma,float zb,u32 mb,bool drawn,
               float rel=.325f,float motion=0,float eyeOffset=0) {
        std::fill_n(k,88,0.f);
        for(int i=0;i<3;++i){
            auto* p=k+20*i;
            p[3]=nearM;p[4]=1;p[10]=1;p[13]=-1;
            p[16]=-1.5f;p[17]=1.5f;p[18]=.8f;p[19]=-.8f;
        }
        k[0]=-side*.064f;k[20]=side*eyeOffset;
        for(int i=60;i<68;++i)k[i]=(i&1)?H:W;
        k[75]=k[78]=k[83]=1;
        g_trComp=1;
        x=W/2+side*int(std::round(tangent*W/3))-(side>0?1:0);
        center=x+W*(H/2);
        t={(x+.5f)/W,(H/2+.5f)/H};
        rayD=rotR(cam,CD_,ray(cam,CD_,t));
        std::fill(da.begin(),da.end(),mark(za,ma));
        std::fill(db.begin(),db.end(),mark(zb,mb));
        g={};g.mask=3;g.reach=1.2f;
        for(int i=0;i<2;++i){
            g.q[i][3]=1;
            g.a[i][0]=g.b[i][0]=i?.8f:-.8f;
        }
        F.g=B.g=&g;
        cfg={};cfg.grid=3;cfg.disabled=afw_live::Policy{}.disabled;
        cfg.heldMoveBit=true;cfg.handsStill=true;cfg.ownership=12;cfg.surfaceAgeMs=11;
        pair={};cfg.material=&pair;
        for(auto& j:pair.j)j.q[3]=1;
        pair.j[0].h[3]=11;pair.j[1].f[3]=1;pair.tip[3]=1;
        auto& torso=pair.j[2];
        const f3 p=rayD*zb;
        torso.f[3]=1;
        torso.f[0]=p.x;torso.h[0]=p.x+side*motion;
        torso.f[1]=torso.h[1]=p.y+rel;
        torso.f[2]=torso.h[2]=p.z;
        auto& hand=pair.j[3];
        hand.f[0]=hand.h[0]=side*.65f;pair.tip[0]=side*1.25f;
        if(drawn)hand.f[3]=1;else hand.h[3]=1;
        f={};f.ok=f.have=f.fg=true;f.err=0;f.tz=f.sz=za;
        projectFresh();
    }

    void projectFresh(){
        float z=0;
        if(!mapToCam(cam,rayD*f.tz,CA_,f.su,z))++failures;
        f.su.x=std::clamp(f.su.x,.001f,.999f);
    }

    void check(const char* label,bool ok){
        ++checks;
        if(!ok){printf("FAIL eye %d %s\n",side,label);++failures;}
    }

    void bodyCheck(const char* label,float depth=0,int step=0){
        f2 uv{};float z=0,gap=0;bool fg=false;
        bool own=body(cam,F,B,cfg,t,f,gap,uv,z,fg);
        bool ok=own==(depth>0) && gap==0 && (!own ||
            (fg && fabsf(z-depth)<.00002f && B.dx(uv.x)==x+side*step && B.dy(uv.y)==H/2));
        check(label,ok);
        if(!ok)printf("  owns %d fg %d z %.7f step %d\n",own,fg,z,(B.dx(uv.x)-x)*side);
    }
};
} // namespace near_fixture

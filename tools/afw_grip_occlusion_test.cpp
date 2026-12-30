#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;
using namespace afwseed;

// A distant continuation lies in the silhouette of a moving handle.
// Exercise the measured wrap and the nearer glove as independent layers.
static int checked=0;
static int test(int side,int phase,int scale,int hz) {
    constexpr int W=960,H=240;
    constexpr float grip=.30f,n=.10f,front=.276f;
    const int dw=W*scale/3,dh=H*scale/3;
    float kk[128]={};
    for(int j=0;j<3;j++){
        auto p=kk+20*j;
        p[3]=n;p[4]=p[9]=p[14]=1;
        p[16]=-1.21f-.03f*side;p[17]=1.08f-.03f*side;
        p[18]=.66f;p[19]=-.58f;
    }
    kk[0]=-.064f*side;kk[20]=.0007f*side;
    kk[11]=.37f*phase/dw;kk[15]=-.19f*phase/dh;
    kk[31]=-.38f*phase/dw;kk[35]=.17f*phase/dh;
    kk[60]=W;kk[61]=H;
    for(int j=62;j<68;j++)kk[j]=(j&1)?dh:dw;
    kk[75]=kk[78]=kk[79]=kk[83]=kk[95]=1;kk[127]=12;
    K k{kk};
    std::vector<u32> da(dw*dh),db(dw*dh);
    std::vector<float> ca(W*H*3),cb(W*H*3);
    Src A{{W,H,ca.data()},{dw,dh,da.data()}},B{{W,H,cb.data()},{dw,dh,db.data()}};
    SrcCam F{&A,CA_,dw,dh,n,true,.6f},V{&B,CB_,dw,dh,n,true,.6f};
    GripT g{};g.mask=3;g.q[0][3]=g.q[1][3]=1;V.g=&g;
    F.jitter={kk[11],kk[15]};V.jitter={kk[31],kk[35]};
    afw_surface::Pair pose{};
    const float dt=1000.f/hz,travel=.00028f*dt;
    pose.tip[3]=3;pose.j[0].h[3]=dt;
    SCfg cfg;cfg.material=&pose;cfg.handsStill=false;
    cfg.ownership=12;cfg.grid=3;cfg.worldColorFootprint=true;cfg.heldMoveBit=true;cfg.surfaceAgeMs=dt;
    f2 t{.5f+.09f*side,.54f};
    const f3 dir=rotR(k,CD_,ray(k,CD_,t));
    const f3 hit=dir*grip,move{-travel*side,0,0};
    const f3 pivot=hit+f3{.04f*side,.15f,0};
    auto put=[](float* a,f3 v){a[0]=v.x;a[1]=v.y;a[2]=v.z;};
    for(int j:{1,3}){
        auto& m=pose.j[j];
        m.f[3]=m.q[3]=1;
        put(m.f,pivot);put(m.h,pivot+move);
    }
    put(pose.tip,pivot+f3{0,.75f,0});
    const f3 base=pos(k,CA_),cover=base+(hit-base)*(front/grip);
    auto project=[&](const SrcCam& c,int which,f3 p) {
        f2 u;float z;
        if(!mapToCam(k,p,which,u,z) || !inside(u))return -1;
        return c.dx(u.x)+dw*c.dy(u.y);
    };
    const int a=project(F,CA_,hit),b=project(V,CB_,hit+move);
    const int rear=project(F,CA_,dir*front),glove=project(V,CB_,cover+move);
    if(std::min(std::min(a,b),std::min(rear,glove))<0 ||
       std::abs(a%dw-rear%dw)<=2 || std::abs(b%dw-glove%dw)<=2)return 1;
    auto bits=[](float depth,u32 m){return (asU(.1f/depth)&~63u)|m;};
    auto scene=[&](){
        std::fill(da.begin(),da.end(),bits(grip,17));
        std::fill(db.begin(),db.end(),bits(grip,17));
    };
    auto block=[&](){
        scene();
        for(int j:{0,-1,1,-dw,dw})da[a+j]=bits(front,48);
        db[glove]=bits(front,49);
    };
    Cand h{},f{};
    h.su=t;h.have=h.ok=true;h.err=0;h.tz=h.sz=grip;
    f.have=true;f.ok=false;f.err=8;f.tz=f.sz=2.5f;f.su=t;
    int errors=0;
    auto check=[&](bool expected,const char* name,bool gap=true) {
        f2 uv;float z=0,w=0;checked++;
        bool ok=slideSteel(k,F,V,cfg,f,h,t,true,uv,z,w,false,gap);
        if(ok==expected && (!ok || (fabsf(z-grip)<.0002f && V.dx(uv.x)+dw*V.dy(uv.y)==b)))return;
        if(errors++<3)std::printf("%s side%d phase%d grid%d hz%d got%d z%.4f\n",name,side,phase,scale,hz,ok,z);
    };
    scene();check(true,"paired");
    pose.j[1].f[3]=0;check(false,"untracked wrist");pose.j[1].f[3]=1;
    pose.j[1].q[3]=0;check(false,"invalid wrist");pose.j[1].q[3]=-1;
    check(true,"equivalent wrist sign");pose.j[1].q[3]=1;
    pose.j[1].q[0]=.004f;check(false,"wrist twist");pose.j[1].q[0]=0;
    da[a]=0;check(false,"blank current center");scene();
    check(false,"unresolved false",false);
    f.ok=true;check(false,"accepted fresh");f.ok=false;
    f.have=false;check(false,"no fresh evidence");f.have=true;
    cfg.ownership=4;check(false,"disabled ownership");cfg.ownership=12;
    cfg.heldMoveBit=false;check(false,"no tags");cfg.heldMoveBit=true;
    cfg.handsStill=true;check(false,"stationary");cfg.handsStill=false;
    db[b]=bits(grip,1);check(false,"unowned old");scene();
    db[b]=bits(grip,18);check(false,"haze");scene();
    db[b+1]=bits(grip-.007f,49);check(false,"near old");scene();
    da[a-dw]=bits(grip-.008f,49);check(false,"near current");scene();
    da[a]=bits(2.5f,1);check(true,"edge support");
    da[a-dw]=da[a+dw]=da[a-1]=bits(2.5f,1);check(false,"single edge witness");
    // The glove is 24 mm closer to the eye. At a baseline of
    // 64 mm the angular separation at the wrap corresponds to
    // 5.56 mm. The two longest intervals clear that gap.
    const bool cleared=travel>.00556f;
    block();check(cleared,"separate occluder");
    db[glove]=bits(front,17);check(false,"uncorroborated glove");
    block();db[glove]=bits(front+.006f,48);check(false,"wrong glove depth");
    block();da[rear]=bits(front,49);check(false,"arm owns target");
    block();da[rear]=bits(front+.002f,17);check(false,"no parallax separation");
    block();da[rear]=bits(2.5f,1);check(false,"missing current grip");
    block();da[a-dw]=da[a+dw]=bits(grip,17);check(false,"partial occluder");
    block();pose.j[1].h[0]+=.003f;check(false,"wrist slip");
    pose.j[1].h[0]-=.003f;check(cleared,"restored");
    // Reverse only the motion. The grip now approaches the glove.
    for(int j:{1,3})put(pose.j[j].h,pivot-move);
    const int mirrored=project(V,CB_,cover-move);
    scene();
    for(int j:{0,-1,1,-dw,dw})da[a+j]=bits(front,48);
    db[mirrored]=bits(front,49);
    check(false,"converging silhouette");
    return errors;
}
int main(){
    int errors=0;
    for(int side:{-1,1})for(int phase:{-1,0,1})for(int scale:{2,3})
        for(int hz:{24,36,60,90,120,144})errors+=test(side,phase,scale,hz);
    std::printf("Moving grip occlusion, %d checks, %d errors\n",checked,errors);
    return errors!=0;
}

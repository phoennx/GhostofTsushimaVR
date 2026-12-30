// A narrow unmarked hilt can be in front of the ordinary armor seed.
// The current eye must still see the exact proposed near surface.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;
using namespace afwseed;
static int run(int side,int phase,int scale,int hz) {
    const int w=160*scale/3,h=104*scale/3;
    constexpr float n=.1f, depth=.54f;
    auto bits=[](float z,u32 m){return (asU(n/z)&~63u)|m;};
    std::vector<u32> da(w*h),db(w*h);
    Src a{{},{w,h,da.data()}},b{{},{w,h,db.data()}};
    GripT g{};g.mask=3;g.q[0][3]=g.q[1][3]=1.f;
    SrcCam F{&a,CA_,w,h,n,true,.6f},H{&b,CB_,w,h,n,true,.6f};
    H.g=&g;F.jitter={phase*.35f/w,-phase*.42f/h};H.jitter={-phase*.34f/w,phase*.21f/h};
    float k[88]{};
    for(int i=0;i<3;i++){
        float* v=k+20*i;
        v[3]=n;v[4]=1;v[9]=v[14]=.6f;v[10]=.8f;v[13]=-.8f;
        v[16]=-1.28f;v[17]=1.05f;v[18]=.94f;v[19]=-.91f;
    }
    k[0]=side*.064f;k[75]=k[78]=k[83]=1.f;k[7]=0.f;
    K cam{k};g_trComp=1;
    SCfg cfg;cfg.grid=3;cfg.heldMoveBit=true;cfg.ownership=12;
    afw_surface::Pair pose{};pose.tip[3]=1;
    pose.j[0].h[3]=1000.f/hz;cfg.material=&pose;
    f2 t=proj(cam,CD_,{0,0,-depth});
    const InverseRay r(cam,CA_,t);
    const f2 current=r.uv(depth);
    Cand f{};f.ok=f.have=f.fg=true;f.su=r.uv(.95f);f.tz=f.sz=.95f;
    auto scene=[&](float fresh,u32 fast,u32 history,float prev=depth) {
        std::fill(da.begin(),da.end(),bits(.95f,32u));
        std::fill(db.begin(),db.end(),bits(prev,history));
        const int i=F.dx(current.x),j=F.dy(current.y);
        da[i+j*w]=bits(fresh,fast);
    };
    int errors=0;
    auto expect=[&](bool want,bool recent,const char* why) {
        float gap=0,z=0;f2 hit{};bool fg=false,fringe=false,actual=false;
        const bool ok=body(cam,F,H,cfg,t,f,gap,hit,z,fg,&fringe,&actual);
        const f2 answer=recent?current:t;
        if(ok!=want || (ok && (actual!=recent || fg || fringe ||
          fabsf(z-depth)>.0001f || fabsf(hit.x-answer.x)*w>.01f || fabsf(hit.y-answer.y)*h>.01f))) {
            if(!errors)std::printf("Failed %s side %d scale %d phase %d at %d Hz got%d recent%d z%.6f\n",why,side,scale,phase,hz,ok,actual,z);
            ++errors;
        }
    };
    scene(depth,0,0);expect(true,false,"static hilt");
    scene(depth,1,1);expect(true,false,"thin ambient coverage");
    scene(depth,16,0);expect(true,true,"fresh movement");
    scene(depth,0,17);expect(true,true,"held movement");
    scene(depth,16,16);expect(true,true,"paired movement");
    f.fg=false;expect(true,true,"floor seed behind moving hilt");
    scene(depth,0,0);expect(false,false,"unmarked floor");
    f.fg=true;
    scene(.26f,32,0);expect(false,false,"intervening fresh hand");
    scene(.95f,0,0);expect(false,false,"absent fresh hilt");
    scene(depth+.03f,0,0);expect(false,false,"unrelated fresh surface");
    scene(depth,32,0);expect(false,false,"foreground at the nominated point");
    scene(depth,15,0);expect(false,false,"fresh effect");
    scene(depth,0,15);expect(false,false,"held effect");
    scene(depth,0,1);const int center=H.dx(t.x)+w*H.dy(t.y);
    db[center+2*w+1]=bits(.95f,0);expect(false,false,"discontinuous edge");
    db[center+2*w+1]=bits(depth,32);expect(false,false,"actor on neighboring tap");
    scene(depth,0,1);
    cfg.ownership=0;expect(false,false,"disabled body");cfg.ownership=4;
    expect(false,false,"missing pose");cfg.ownership=12;
    pose.j[0].h[3]=51;expect(false,false,"late pair");
    pose.j[0].h[3]=0;expect(false,false,"missing age");
    pose.j[0].h[3]=1000.f/hz;
    k[7]=200;expect(true,false,"HDR paper white");k[7]=0;
    k[47]=2;expect(false,false,"bars");k[47]=0;
    k[50]=0;expect(false,false,"forward view");k[50]=.8f;
    k[20]=.005f;expect(false,false,"head translation");k[20]=0;
    f.tz=.42f;expect(false,false,"closer fresh object");f.tz=.95f;
    cfg.disabled|=afw_live::TransparentFresh;expect(false,false,"disabled effect tags");
    // The mounted grip carries its own transform. Move the old camera
    // and the weapon together. A static ray would miss this narrow grip.
    cfg.disabled=0;
    auto& socket=pose.j[3];
    const f3 point=pos(cam,CD_)+rotR(cam,CD_,ray(cam,CD_,t))*depth;
    constexpr float length=.263f;
    auto mount=[&](f3 anchor) {
        socket.f[0]=anchor.x;socket.f[1]=anchor.y;socket.f[2]=anchor.z;
        for(int v=0;v<3;v++)pose.tip[v]=socket.h[v]=socket.f[v];
        socket.h[0]+=side*.009f;
        socket.q[3]=1;
        socket.h[3]=1;
        pose.tip[2]-=length;
    };
    k[20]=side*.009f;
    auto longGrip=[&]{mount(point+f3{0,0,.45f*length});};
    longGrip();
    auto target=[&](bool expected,const char* why){
        f2 uv{};float z=0;
        bool ok=parked(cam,F,H,cfg,t,f,uv,z);
        if(ok!=expected || (ok && (fabsf(z-depth)>.0001f ||
            fabsf(t.x-uv.x)*w>.01f || fabsf(t.y-uv.y)*h>.01f))){
            if(!errors)std::printf("Mounted grip %s side %d scale %d phase %d at %d Hz got %d z%.5f\n",why,side,scale,phase,hz,ok,z);
            ++errors;
        }
    };
    scene(depth,1,17);target(true,"stationary grip");
    scene(depth,16,1);target(true,"moving grip");
    pose.tip[3]=3;target(true,"third valid tick");pose.tip[3]=1;
    // The measured grip surface can lie 23 mm from its joint axis.
    for(float radius:{.081f,.089f,.091f}) {
        mount(point+f3{side*radius,0,.45f}*length);
        target(radius<.09f,"long grip radius");
    }
    mount(point-f3{.384f,-.2705f,-.2265f}*length);
    target(true,"short grip");
    mount(point+f3{.24f,0,0}*length);
    target(false,"outside both grips");
    mount(point+f3{.12f,0,-.04f}*length);target(true,"guard");
    longGrip();
    scene(.26f,32u,0);target(false,"arm in front");
    scene(depth,32u,1);target(false,"fresh armor");
    scene(depth,0,32u);target(false,"old armor");
    scene(depth,0,2u);target(false,"held transparency");
    scene(depth,15u,0);target(false,"fresh transparency");
    scene(depth,0,0,.63f);target(false,"unsupported old depth");
    scene(depth,0,0);
    f.tz=.545f;target(false,"nearly coplanar");f.tz=.42f;target(false,"front hand");f.tz=.95f;
    f.fg=false;target(false,"plain scenery");f.fg=true;
    f.ok=false;target(false,"no current hit");f.ok=true;
    // While the sheath moves, a background seed can miss the grip.
    // Both raw surfaces still have to agree at the registered contact.
    auto movingScene=[&](u32 aBits,u32 bBits,float fresh=depth,float held=depth) {
        std::fill(da.begin(),da.end(),bits(fresh,aBits));
        std::fill(db.begin(),db.end(),bits(held,bBits));
    };
    f.fg=false;
    movingScene(17,16);
    target(true,"moving grip over scenery");
    f.tz=.69f;target(false,"insufficient rear separation");
    f.tz=.39f;target(false,"closer unmarked surface");
    f.tz=depth;target(false,"different fresh texel");
    f.su=current;f.err=.01f;
    target(true,"registered moving wrap");
    f.err=.26f;target(false,"poor fresh fit");f.err=.01f;
    f.tz=depth+.003f;target(false,"unaligned wrap");f.tz=depth;
    movingScene(16,17);target(true,"low coverage wrap");
    movingScene(18,17);target(false,"fresh effect");
    movingScene(17,18);target(false,"held effect");
    movingScene(49,17);target(false,"current arm");
    movingScene(17,49);target(false,"previous arm");
    movingScene(17,17,.32f);target(false,"fresh disoccluder");
    movingScene(17,17,depth,depth+.008f);target(false,"held mismatch");
    movingScene(0,0);target(false,"stationary background");
    movingScene(17,1);target(false,"held grip stopped");
    movingScene(1,17);target(false,"fresh grip stopped");
    movingScene(17,17);
    const int freshCenter=F.dx(current.x)+F.dy(current.y)*w;
    const int heldCenter=H.dx(t.x)+H.dy(t.y)*w;
    da[freshCenter+1]=bits(.36f,49u);target(false,"fresh hand at the edge");
    da[freshCenter+1]=bits(.66f,49u);target(false,"one deeper fresh edge");
    da[freshCenter-w]=bits(.66f,49u);target(false,"unsupported fresh edge");
    movingScene(17,17);
    db[heldCenter+1]=bits(.36f,49u);target(false,"held hand at the edge");
    db[heldCenter+1]=bits(.66f,49u);target(false,"one deeper held edge");
    db[heldCenter+w]=bits(.66f,49u);target(false,"unsupported held edge");
    movingScene(17,17);
    socket.q[1]=.020f;target(false,"fast rotation");socket.q[1]=0;
    pose.j[0].h[3]=3.f;target(false,"implausible grip speed");pose.j[0].h[3]=1000.f/hz;
    socket.h[0]=socket.f[0];k[20]=0;target(false,"stationary registration");
    socket.h[0]=socket.f[0]+side*.055f;k[20]=side*.055f;target(false,"jump in registration");
    k[20]=side*.009f;socket.h[0]=socket.f[0]+k[20];
    cfg.heldMoveBit=false;target(false,"motion unavailable");cfg.heldMoveBit=true;
    cfg.disabled=afw_live::MovingWorld;target(false,"moving policy disabled");cfg.disabled=0;
    pose.j[0].h[3]=51.f;target(false,"expired movement");pose.j[0].h[3]=1000.f/hz;
    socket.f[3]=1;target(false,"active drawn blade");socket.f[3]=0;
    f.tz=.95f;f.su=r.uv(.95f);f.fg=true;
    scene(depth,0,0);
    for(int i:{0,4,8}){cfg.ownership=i;target(false,"disabled");}cfg.ownership=12;
    socket.h[3]=0;target(false,"untracked");socket.h[3]=1;
    socket.f[3]=1;target(false,"drawn");socket.f[3]=0;
    pose.j[1].h[3]=1;target(false,"game pose");pose.j[1].h[3]=0;
    pose.j[0].h[3]=51.f;target(false,"stale");
    pose.j[0].h[3]=1000.f/hz;
    pose.tip[3]=4;target(false,"unpaired");pose.tip[3]=1;
    k[47]=.5f;target(false,"bars");k[47]=0;
    k[50]=0;target(false,"level");k[50]=.8f;
    k[7]=200;target(true,"HDR");k[7]=0;
    cfg.disabled=afw_live::TransparentFresh;target(false,"mask policy");
    return errors;
}
// A level head still sees the parked grip low in the eye. Construct
// both stereo rays independently, with a nearer measured cylinder and
// a distant marked layer at the competing fresh seed.
static int levelHilt() {
    constexpr int aw=763,ah=641,bw=713,bh=677;
    std::vector<u32> a(aw*ah),b(bw*bh);
    int errors=0,cases=0;
    auto bits=[](float z,u32 m){return (asU(.1f/z)&~63u)|m;};
    for(int side:{-1,1})for(int jitter:{-1,0,1})
    for(int hz:{60,72,90,120,144,165})for(float ipd:{.048f,.064f,.076f})
    for(float depth:{.165f,.245f,.313f,.396f})for(int mode:{0,1,2}) {
        float k[88]{};
        for(int i=0;i<3;++i) {
            float* v=k+20*i;v[3]=.1f;v[4]=v[9]=v[14]=1.f;
            v[16]=side>0?-1.19f:-1.54f;v[17]=side>0?1.54f:1.19f;
            v[18]=1.072f;v[19]=-1.556f;
        }
        k[0]=side*ipd;k[75]=k[78]=k[83]=1.f;
        k[20]=mode?(mode==1?1.f:-1.f)*side*.0019f:0.f;
        K cam{k};g_trComp=1;
        SCfg cfg;cfg.grid=3;cfg.heldMoveBit=true;cfg.ownership=12;
        cfg.handsStill=mode==0;
        afw_surface::Pair pair{};pair.tip[3]=1;
        pair.j[0].h[3]=1000.f/hz;cfg.material=&pair;
        auto& grip=pair.j[3];grip.h[3]=1.f;grip.q[3]=1.f;
        GripT metadata{};metadata.mask=3;
        Src sa{{},{aw,ah,a.data()}},sb{{},{bw,bh,b.data()}};
        SrcCam F{&sa,CA_,aw,ah,.1f,true,.6f},H{&sb,CB_,bw,bh,.1f,true,.6f};
        H.g=&metadata;F.jitter={jitter*.32f/aw,-jitter*.29f/ah};H.jitter={-jitter*.41f/bw,jitter*.28f/bh};
        const f3 p{.24f*side*depth,-.65f*depth,-depth};
        const float length=.263f;
        auto mount=[&](float radius) {
            grip.f[0]=p.x-.71f*length;grip.f[1]=p.y-radius*length;grip.f[2]=p.z;
            for(int i=0;i<3;++i)grip.h[i]=pair.tip[i]=grip.f[i];
            pair.tip[0]+=length;grip.h[0]+=k[20];
        };
        mount(.085f);
        const f2 t=proj(cam,CD_,p);const InverseRay r(cam,CA_,t);
        const f2 current=r.uv(depth);
        Cand f{};f.ok=f.have=f.fg=true;f.tz=f.sz=depth+.14f;f.su=r.uv(f.tz);
        const int fs=F.dx(current.x)+F.dy(current.y)*aw;
        const int hs=H.dx(t.x)+H.dy(t.y)*bw;
        const int rear=F.dx(f.su.x)+F.dy(f.su.y)*aw;
        auto fresh=[&](float z,u32 m) {
            for(int i=-1;i<=1;++i)for(int j=-1;j<=1;++j)a[fs+i+aw*j]=bits(z,m);
        };
        auto held=[&](float z,u32 m) {
            for(int i=-1;i<=1;++i)for(int j=-1;j<=1;++j)b[hs+i+bw*j]=bits(z,m);
        };
        a[rear]=bits(f.sz,mode?49u:33u);
        const u32 m=mode?17u:1u;
        fresh(depth,m);held(depth,m);
        auto expect=[&](bool want,const char* label) {
            ++cases;
            float z=0;f2 hit{};
            const bool got=parked(cam,F,H,cfg,t,f,hit,z);
            if(got!=want || (got && (fabsf(z-depth)>.00001f ||
                    fabsf(hit.x-t.x)*bw>.005f || fabsf(hit.y-t.y)*bh>.005f))) {
                if(errors<10)std::printf("level %s side %d hz %d mode %d depth %.4f got %d z %.4f\n",
                   label,side,hz,mode,depth,got,z);
                ++errors;
            }
        };
        expect(true,"valid level wrap");
        for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i) {
            const int ia=fs+i+aw*j,ib=hs+i+bw*j;
            a[ia]=bits(depth+.04f,m);expect(false,"depth step at fresh contact");
            a[ia]=bits(depth-.04f,49u);expect(false,"real foreground glove");
            a[ia]=bits(depth,3u);expect(false,"fresh effect");a[ia]=bits(depth,m);
            b[ib]=bits(depth,33u);expect(false,"held armor");
            b[ib]=bits(depth+.04f,m);expect(false,"held disocclusion");
            b[ib]=bits(depth,15u);expect(false,"held blend");b[ib]=bits(depth,m);
        }
        mount(.091f);expect(false,"outside measured shaft");mount(.085f);
        if(mode) {
            held(depth,1u);expect(false,"unpaired held movement");held(depth,m);
            fresh(depth,1u);expect(false,"unpaired fresh movement");fresh(depth,m);
        } else {
            fresh(depth,17u);expect(true,"fresh motion tag during stop");fresh(depth,m);
        }
        f.tz=depth+.04f;expect(false,"insufficient separation");f.tz=f.sz;
        f.fg=false;expect(false,"unrelated scenery");f.fg=true;
        f.ok=false;expect(false,"unsupported seed");f.ok=true;
        pair.tip[3]=3;expect(false,"older held tick");pair.tip[3]=1;
        pair.j[0].h[3]=25;expect(false,"late ticket");pair.j[0].h[3]=1000.f/hz;
        grip.h[3]=0;expect(false,"missing marker");grip.h[3]=1;
        grip.f[3]=1;expect(false,"drawn blade");grip.f[3]=0;
        grip.q[1]=.02f;expect(false,"fast change");grip.q[1]=0;
        grip.h[0]+=.02f;expect(false,"large shift");mount(.085f);
        cfg.heldMoveBit=false;expect(false,"no motion data");cfg.heldMoveBit=true;
        k[47]=1;expect(false,"letterbox");k[47]=0;
        expect(true,"reacquisition");
        if(mode) {
            f.ok=true;f.fg=false;f.tz=f.sz=.96f;f.su=r.uv(f.tz);
            Cand h{};h.have=h.ok=true;h.tz=h.sz=depth;h.err=.04f;h.su=t;
            auto covered=[&](bool want,const char* reason){
                f2 uv{};float z=0;
                const bool measured=lowHilt(cam,F,H,cfg,t,f,h,true,uv,z);
                const bool accepted=measured && solidHilt(cam,F,H,cfg,t,uv,z);
                ++cases;
                if(accepted!=want) {
                    if(errors<10)std::printf("coverage %s side %d mode %d got %d\n",reason,side,mode,accepted);
                    ++errors;
                }
            };
            covered(true,"moving contact");
            a[fs+1+aw]=bits(depth-.03f,49u);covered(false,"diagonal actor over wrap");fresh(depth,m);
            b[hs-bw-1]=bits(depth+.05f,1u);covered(false,"held gap");held(depth,m);
            pair.tip[3]=3.f;covered(false,"third prior");pair.tip[3]=1.f;
            h.tz+=.006f;covered(false,"wrong held depth");h.tz=depth;
            f.tz=depth+.10f;covered(false,"nearer surface");
        }

    }
    std::printf("Level hilt %d checks, %d failures\n",cases,errors);
    return errors;
}

// A downward ray through several folds can land on the weapon behind
// the marked garment. Require actual contact in the other eye and reject
// moving, untracked, or mismatched surfaces.
static int torsoChecks() {
    int errors=0,cases=0;
    auto bits=[](float z,unsigned m) {return (asU(.1f/z)&~63u)|m;};
    for(int side:{-1,1})for(float age:{5.f,6.06f,8.33f,11.11f,13.9f,16.66f,22.22f})
    for(float depth:{.223f,.307f,.38f,.44f,.488f})for(float dx:{0.f,.00003f,.0001f,.00035f})
    for(float ipd:{.048f,.064f,.076f})for(int jitter:{-1,0,1}) {
        float data[88]{};
        for(int i=0;i<3;++i) {
            auto* v=data+20*i;
            v[3]=.10f;v[4]=1.f;v[9]=v[14]=.6f;v[10]=.8f;v[13]=-.8f;
            v[16]=side>0?-1.19f:-1.54f;v[17]=side>0?1.54f:1.19f;
            v[18]=1.072f;v[19]=-1.556f;
        }
        data[0]=side*ipd;data[20]=side*dx;
        data[60]=2696;data[61]=2880;
        K k{data};
        afw_surface::Pair p{};
        p.j[0].h[3]=age;p.j[3].h[3]=1.f;p.j[2].f[3]=1;p.tip[3]=1;
        auto& chest=p.j[2];chest.q[3]=1;
        const f2 t{.52f,.58f};
        const f3 point=rotR(k,CD_,ray(k,CD_,t))*depth;
        chest.f[0]=chest.h[0]=point.x-.18f;
        chest.f[1]=chest.h[1]=point.y;
        chest.f[2]=chest.h[2]=point.z;
        f2 uvA,uvH;float zA,zH;
        if(!mapToCam(k,point,CA_,uvA,zA)||!mapToCam(k,point,CB_,uvH,zH))return 1;
        constexpr int aw=109,ah=93,bw=97,bh=105;
        Cand f{},h{};f.ok=h.ok=h.fg=true;
        h.sz=zH;h.tz=depth;h.su=uvH;h.err=.1f;
        f.tz=depth+.15f;f.su={.14f,.29f};
        std::vector<u32> da(aw*ah,bits(depth+.14f,1)),db(bw*bh,bits(depth+.14f,1));
        Src a{{},{aw,ah,da.data()}},b{{},{bw,bh,db.data()}};
        SrcCam F{&a,CA_,aw,ah,.1f,true,.6f},H{&b,CB_,bw,bh,.1f,true,.6f};
        F.jitter={jitter*.32f/aw,-jitter*.29f/ah};H.jitter={-jitter*.41f/bw,jitter*.28f/bh};
        const int x=F.dx(uvA.x)+F.dy(uvA.y)*aw,y=H.dx(uvH.x)+H.dy(uvH.y)*bw;
        for(int i:{0,-1,1,-bw,bw,-bw-1,bw-1,bw+1,-bw+1})db[y+i]=bits(zH,33);
        const int fs=F.dx(f.su.x)+F.dy(f.su.y)*aw;
        da[x]=bits(zA,32);
        auto expect=[&](int want,const char* why) {
            bool color=false;
            const bool take=torsoFold(k,F,H,p,f,h,point,zA,F.nearM/asF(da[x]),da[x],t,uvA,color);
            const int got=2*int(take)+int(color);
            if(got!=want) {
                if(errors<8)std::printf("torso %s x%.4f z%.3f %d/%d\n",why,dx,depth,got,want);
                ++errors;
            }
            ++cases;
        };
        expect(2,"marked garment in front");
        db[y-bw-1]=bits(zH+.08f,33);expect(2,"one open corner");
        db[y+bw+1]=bits(zH+.08f,33);expect(1,"diagonal depth conflict");
        db[y-bw-1]=db[y+bw+1]=bits(zH,33);
        da[fs]=bits(f.tz,33);f.fg=true;expect(2,"two folds");
        da[fs]=bits(f.tz,49);expect(0,"moving rear layer");
        da[fs]=bits(f.tz,1);f.fg=false;
        db[y+1]=bits(zH+.08f,1);expect(1,"silhouette keeps depth");
        db[y+1]=bits(zH,33);
        da[x]=bits(zA+.04f,33);expect(0,"unsupported edge");
        da[x+1]=bits(zA,32);
        const bool adjacent=dx*2696/(depth*(data[17]-data[16]))<.75f;
        expect(adjacent?1:0,"same side only");
        db[y+1]=bits(zH+.08f,33);expect(0,"opposite side");
        db[y+1]=bits(zH,33);da[x]=bits(zA-.05f,33);expect(0,"closer fold");
        da[x]=bits(zA,32);
        for(unsigned i:{0u,1u,16u,18u,34u,35u,48u,49u,63u}) {
            db[y]=bits(zH,i);expect(0,"held mask");db[y]=bits(zH,32);
            da[x]=bits(zA,i);expect(0,"fresh mask");da[x]=bits(zA,32);
        }
        f.tz=depth+.005f;expect(0,"coplanar");f.tz=depth+.15f;
        chest.h[0]+=.0006f;expect(0,"moving chest");chest.h[0]=chest.f[0];
        chest.q[1]=.002f;expect(0,"moving joint");chest.q[1]=0;
        chest.f[3]=0;expect(0,"lost chest");chest.f[3]=1;
        p.tip[3]=2;expect(0,"older source");p.tip[3]=1;
        p.j[3].h[3]=0;expect(0,"untracked weapon");p.j[3].h[3]=1;
        p.j[3].f[3]=1;expect(0,"drawing");p.j[3].f[3]=0;
        data[50]=.41f;expect(0,"upright");data[50]=.8f;
        p.j[1].h[3]=1;expect(0,"native pose");p.j[1].h[3]=0;
        p.j[0].h[3]=0;expect(0,"unknown capture age");
        p.j[0].h[3]=25;expect(0,"stale capture");
    }
    std::printf("Torso occlusion %d checks, %d failures\n",cases,errors);
    return errors;
}

// The nearer candidate is an unmarked surface in front of a garment.
// Measure that ray in two independent cameras. Do not borrow from the
// drawn blade, its guard, or a disappearing near contact.
static int coverChecks() {
    int checks=0,fail=0;
    auto bits=[](float z,unsigned m){return (asU(.1f/z)&~63u)|m;};
    for(int side:{-1,1})for(int hz:{60,72,90,120,144,165})
    for(float z:{.382f,.446f,.465f,.578f})for(float camera:{0.f,.00003f,.0001f,.0005f})
    for(float ipd:{.048f,.064f,.076f})for(int jitter:{-1,0,1}) {
        float data[88]{};
        for(int i=0;i<3;++i) {
            auto* v=data+20*i;
            v[3]=.1f;v[4]=1;v[9]=v[14]=.6f;v[10]=.8f;v[13]=-.8f;
            v[16]=side>0?-1.19f:-1.54f;v[17]=side>0?1.54f:1.19f;
            v[18]=1.072f;v[19]=-1.556f;
        }
        data[0]=side*ipd;data[20]=camera*side;
        data[60]=2696;data[61]=2880;data[75]=data[78]=data[83]=1;
        K k{data};g_trComp=1;
        afw_surface::Pair p{};p.tip[3]=1;p.j[0].h[3]=1000.f/hz;
        SCfg cfg;cfg.material=&p;cfg.handsStill=true;cfg.ownership=12;
        const f2 t{.52f,.58f};
        const f3 point=rotR(k,CD_,ray(k,CD_,t))*z;
        auto& torso=p.j[2];torso.q[3]=torso.f[3]=1;
        torso.f[0]=torso.h[0]=point.x+.28f;
        torso.f[1]=torso.h[1]=point.y;
        torso.f[2]=torso.h[2]=point.z;
        auto& sword=p.j[3];sword.f[3]=1;sword.q[3]=1;
        p.tip[0]=sword.f[0]=point.x+.36f;
        p.tip[1]=sword.f[1]=point.y;
        p.tip[2]=point.z-.7f;sword.f[2]=point.z;
        f2 a,b;float az,bz;
        if(!mapToCam(k,point,CA_,a,az)||!mapToCam(k,point,CB_,b,bz))return 1;
        constexpr int aw=191,ah=161,bw=179,bh=149;
        std::vector<u32> da(aw*ah,bits(z+.03f,32)),db(bw*bh,bits(z+.03f,32));
        Src sa{{},{aw,ah,da.data()}},sb{{},{bw,bh,db.data()}};
        SrcCam F{&sa,CA_,aw,ah,.1f,true,.6f},H{&sb,CB_,bw,bh,.1f,true,.6f};
        F.jitter={jitter*.32f/aw,-jitter*.29f/ah};H.jitter={-jitter*.41f/bw,jitter*.28f/bh};
        Cand f{},h{};f.ok=f.fg=h.ok=true;
        f.tz=z+.12f;f.su={.23f,.45f};h.tz=z;h.sz=bz;h.su=b;h.err=.15f;
        const int x=F.dx(a.x)+F.dy(a.y)*aw,y=H.dx(b.x)+H.dy(b.y)*bw;
        for(int i:{-1,0,1})for(int j:{-1,0,1}) {
            da[x+i+j*aw]=bits(az,0);db[y+i+j*bw]=bits(bz,1);
        }
        auto check=[&](int want,const char* what){
            int got=torsoCover(k,F,H,cfg,t,f,h);
            if(got!=want && fail++<8)std::printf("Cover %d %s got %d want %d\n",checks,what,got,want);
            ++checks;
        };
        check(2,"visible foreground");
        db[y+1-bw]=bits(bz+.1f,33);check(1,"held corner edge");db[y+1-bw]=bits(bz,1);
        da[x+1-aw]=bits(az+.1f,32);check(1,"fresh corner edge");da[x+1-aw]=bits(az,0);
        db[y+1]=bits(bz+.1f,33);check(1,"partial contact");
        da[x-aw]=bits(az,16);check(1,"one common square");
        da[x+aw-1]=bits(az,32);check(0,"broken contact");
        da[x+aw-1]=bits(az,0);da[x-1]=bits(az,32);check(0,"isolated sample");
        da[x-aw]=da[x-1]=bits(az,0);db[y+1]=bits(bz,1);
        for(unsigned m:{2u,4u,7u,14u,16u,17u,32u,33u,48u,49u,63u}) {
            da[x]=bits(az,m);check(0,"changed source");da[x]=bits(az,0);
            db[y]=bits(bz,m);check(0,"changed held");db[y]=bits(bz,0);
        }
        da[x]=bits(az+.006f,1);check(1,"visible far side of fold");
        da[x]=bits(az+.03f,1);check(0,"deep boundary");
        for(int i:{-1,0,1})for(int j:{-1,0,1})da[x+i+j*aw]=bits(az+.006f,1);
        check(0,"no matching near surface");
        for(int i:{-1,0,1})for(int j:{-1,0,1})da[x+i+j*aw]=bits(az,0);
        da[x]=bits(az-.006f,1);check(0,"nearer raw");da[x]=bits(az,1);
        db[y]=bits(bz+.005f,1);check(0,"slipped old ray");db[y]=bits(bz,0);
        f.tz=z+.005f;check(0,"coincident layers");f.tz=z+.12f;
        p.tip[0]=point.x-.36f;p.tip[2]=point.z;check(0,"blade crossing");
        p.tip[0]=sword.f[0];p.tip[2]=point.z-.7f;
        sword.f[0]=point.x+.19f;check(0,"guard");sword.f[0]=p.tip[0];
        sword.f[3]=0;check(0,"sheathed");sword.f[3]=1;
        p.j[1].h[3]=1;check(0,"native animation");p.j[1].h[3]=0;
        torso.h[0]+=.0007f;check(0,"moving torso");torso.h[0]=torso.f[0];
        cfg.handsStill=false;check(0,"moving hand");cfg.handsStill=true;
        h.fg=true;check(0,"held actor");h.fg=false;
        h.err=.21f;check(0,"slipped seed");h.err=.20f;
        data[50]=0;check(0,"upright");data[50]=.8f;
        const float initial=data[20];data[20]=.0011f;check(0,"camera moved");data[20]=initial;
        auto saved=cfg.ownership;cfg.ownership=4;check(0,"no material");cfg.ownership=saved;
        g_trComp=0;check(0,"composite disabled");g_trComp=1;
        p.tip[3]=2;check(0,"two-old");p.tip[3]=1;
        p.j[0].h[3]=0;check(0,"unknown age");p.j[0].h[3]=25;check(0,"old pair");
    }
    std::printf("Garment cover %d checks, %d failures\n",checks,fail);
    return fail;
}

// A drawn grip can cross a marked glove while the camera remains still.
// Vary the hand pose, eye, sample phase and timing independently.
static int contactChecks() {
    int checks=0,fail=0;
    auto bits=[](float z,unsigned m){return (asU(.1f/z)&~63u)|m;};
    for(int side:{-1,1})for(int hz:{60,72,90,120,144,165})
    for(float z:{.117f,.154f,.232f,.31f})for(float camera:{0.f,.00003f})for(int gap:{1,3})
    for(float ipd:{.048f,.064f,.076f})for(int jitter:{-1,0,1}) {
        float data[88]{};
        for(int i=0;i<3;++i) {
            auto* v=data+20*i;
            v[3]=.1f;v[4]=1;v[9]=v[14]=1;
            v[16]=side>0?-1.19f:-1.54f;v[17]=side>0?1.54f:1.19f;
            v[18]=1.072f;v[19]=-1.556f;
        }
        data[0]=side*ipd;data[20]=camera*side;
        data[60]=2696;data[61]=2880;data[75]=data[78]=data[83]=1;
        K k{data};g_trComp=1;
        afw_surface::Pair p{};p.tip[3]=float(gap);p.j[0].h[3]=1000.f*gap/hz;
        SCfg cfg;cfg.material=&p;cfg.handsStill=true;cfg.ownership=12;cfg.heldMoveBit=true;
        const f2 t{.52f,.58f};
        const f3 point=rotR(k,CD_,ray(k,CD_,t))*z;
        auto& sword=p.j[3];sword.f[3]=1;sword.q[3]=1;
        auto& hand=p.j[1];hand.f[3]=1;hand.q[3]=1;
        sword.f[0]=point.x+.126f;sword.h[0]=sword.f[0]+.00025f;p.tip[0]=sword.f[0]+.70f;
        sword.f[1]=sword.h[1]=p.tip[1]=point.y+.04f;
        sword.f[2]=sword.h[2]=p.tip[2]=point.z;
        hand.f[0]=hand.h[0]=point.x+.07f;
        hand.f[1]=hand.h[1]=point.y;
        hand.f[2]=hand.h[2]=point.z;
        f2 a,b;float az,bz;
        if(!mapToCam(k,point,CA_,a,az)||!mapToCam(k,point,CB_,b,bz))return 1;
        constexpr int aw=191,ah=161,bw=179,bh=149;
        std::vector<u32> da(aw*ah,bits(z+.03f,32)),db(bw*bh,bits(z+.03f,32));
        Src sa{{},{aw,ah,da.data()}},sb{{},{bw,bh,db.data()}};
        SrcCam F{&sa,CA_,aw,ah,.1f,true,.6f},H{&sb,CB_,bw,bh,.1f,true,.6f};
        F.jitter={jitter*.32f/aw,-jitter*.29f/ah};H.jitter={-jitter*.41f/bw,jitter*.28f/bh};
        Cand f{},h{};f.ok=f.fg=h.ok=true;
        f.tz=z+.015f;f.su={.23f,.45f};h.tz=z;h.sz=bz;h.su=b;h.err=.15f;
        const int x=F.dx(a.x)+F.dy(a.y)*aw,y=H.dx(b.x)+H.dy(b.y)*bw;
        for(int i:{-1,0,1})for(int j:{-1,0,1}) {
            da[x+i+j*aw]=bits(az,17);db[y+i+j*bw]=bits(bz,1);
        }
        const int fg=F.dx(f.su.x)+F.dy(f.su.y)*aw;
        auto check=[&](bool want,const char* what) {
            bool got=gripContact(k,F,H,cfg,t,f,h);
            if(got!=want && fail++<8)std::printf("Grip %d %s got %d want %d\n",checks,what,got,want);
            ++checks;
        };
        // A stale wrap can use the earlier color only when testing a
        // second time correspondence gives the same result.
        constexpr int cw=8192;
        std::vector<float> image(cw*3,.4f);
        sb.c={cw,1,image.data()};
        f.fg=false;f.tz=z+.0003f;da[fg]=bits(f.tz,17);
        f2 witness;float wz;
        const f3 tracked=xyz(sword.h)+qrotS(sword.q,point-xyz(sword.f));
        if(!mapToCam(k,tracked,CB_,witness,wz))return 1;
        const int tap=int(floorf(witness.x*cw-.5f));
        if(tap<1 || tap+1>=cw)return 1;
        auto color=[&](float donor,float current,bool want,const char* what) {
            image[tap*3+1]=image[tap*3+4]=donor;
            float weight=0;
            bool got=gripContact(k,F,H,cfg,t,f,h,false,{current,current,current},&weight);
            if(got && !(weight>0.f && weight<=1.f))++fail;
            if(got!=want && fail++<8)std::printf("Tracked grip %d %s got %d want %d\n",checks,what,got,want);
            ++checks;
        };
        color(.4f,.06f,true,"false dark surface");
        color(.4f,.77f,true,"false bright surface");
        color(.4f,.37f,false,"ordinary stereo difference");
        color(.41f,.12f,true,"subtle slope");
        color(.478f,.32f,false,"chromatic disagreement");
        color(.44f,.28f,true,"common surface range");
        color(.61f,.12f,false,"disagreeing color");
        color(.16f,.07f,false,"moving shadow");
        color(.89f,.78f,false,"moving glare");
        db[y]=bits(bz,17);color(.4f,.07f,false,"retained two-mark wrap");db[y]=bits(bz,1);
        f.tz=z+.002f;color(.4f,.12f,false,"geometry mismatch");f.tz=z;
        da[fg]=bits(z,1);color(.4f,.12f,false,"unmarked surface");
        da[fg]=bits(z,17);db[y+1]=bits(bz,33);color(.4f,.12f,false,"occluding sleeve");
        db[y+1]=bits(bz,1);color(.4f,.12f,true,"controls restored");
        f.fg=true;f.tz=z+.015f;da[fg]=bits(f.tz,32);
        check(true,"glove behind wrap");
        da[fg]=bits(f.tz,33);check(true,"marked glove");
        da[fg]=bits(f.tz,49);check(false,"moving sleeve");da[fg]=bits(f.tz,32);
        f.tz=z-.015f;check(false,"closer glove");
        f.tz=z+.005f;check(false,"false split");
        f.tz=z+.051f;check(false,"unrelated background");f.tz=z+.015f;
        db[y]=bits(bz,17);check(true,"motion label on both eyes");
        da[x]=bits(az+.002f,17);check(false,"offset stereo match");
        da[x]=bits(az,1);check(false,"no moving label in fresh");da[x]=bits(az,17);
        db[y]=bits(bz-.002f,1);check(false,"closer old occluder");db[y]=bits(bz,1);
        da[x+aw+1]=bits(az,33);check(false,"fresh sleeve boundary");da[x+aw+1]=bits(az,17);
        db[y-bw-1]=bits(bz,2);check(false,"held effect");db[y-bw-1]=bits(bz,1);
        f.fg=false;da[fg]=bits(z,17);check(false,"world color");
        f.fg=true;da[fg]=bits(z,17);check(false,"non-actor donor");da[fg]=bits(z,32);
        db[y]=bits(bz,16);check(true,"alternate time stamp");
        h.fg=true;check(false,"held actor");h.fg=false;
        h.err=.21f;check(false,"unreliable inverse");h.err=.1f;
        h.ok=false;check(false,"missing inverse");h.ok=true;
        float old=h.tz;h.tz=f.tz=.11f;check(false,"clipping");h.tz=f.tz=.32f;check(false,"distant");
        h.tz=old;f.tz=old+.015f;
        f2 original=h.su;h.su.x=t.x+.51f/2696;check(false,"drift");h.su=original;
        float cx=data[20];data[20]=.00052f;check(false,"camera moved");data[20]=cx;
        sword.f[3]=0;check(false,"sheathed");sword.f[3]=1;
        sword.h[0]=sword.f[0]+.0008f;check(false,"blade moving");sword.h[0]=sword.f[0];
        sword.q[1]=.0011f;check(false,"blade turning");sword.q[1]=0;
        p.tip[0]=sword.f[0]-.70f;check(false,"outside grip");
        p.tip[0]=sword.f[0]+.20f;check(false,"short axis");p.tip[0]=sword.f[0]+.70f;
        hand.f[0]=hand.h[0]=point.x+.125f;check(false,"hand not here");
        hand.f[0]=point.x+.07f;hand.h[0]=hand.f[0]+.00051f;check(false,"hand moving");hand.h[0]=hand.f[0];
        hand.h[3]=1;check(false,"native animation");hand.h[3]=0;
        hand.f[3]=0;check(false,"hand absent");hand.f[3]=1;
        cfg.handsStill=false;check(false,"unsteady");cfg.handsStill=true;
        cfg.heldMoveBit=false;check(false,"held labels missing");cfg.heldMoveBit=true;
        cfg.disabled=afw_live::ThinWorld;check(false,"thin world disabled");
        cfg.disabled=afw_live::WorldColorFootprint;check(false,"footprint disabled");
        cfg.disabled=afw_live::TransparentFresh;check(false,"coverage disabled");cfg.disabled=0;
        check(true,"controls restored");
        p.tip[3]=4;check(false,"wide gap");p.tip[3]=1;
        p.j[0].h[3]=0;check(false,"unknown timing");p.j[0].h[3]=51;check(false,"old pair");
    }
    std::printf("Grip contact %d checks, %d failures\n",checks,fail);
    return fail;
}

int main(){
    int errors=levelHilt()+torsoChecks()+coverChecks()+contactChecks();
    for(int side:{-1,1})for(int phase:{-1,0,1})for(int scale:{2,3,4})
        for(int hz:{60,72,75,80,90,100,110,120,144,165})errors+=run(side,phase,scale,hz);
    std::printf("Near hilt, 180 combinations, %d failures\n",errors);
    return errors!=0;
}

// Only genuine, near-clipped, unanswered holes are eligible. A turn,
// translation, stale interval, mixed coverage or missing mask invalidates it.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwseed;
static int testGap(int side,int phase,int scale) {
    constexpr int W=168,H=84;
    const int dw=W*scale/3,dh=H*scale/3;
    constexpr float nearM=.1f,dist=.13f;
    const auto mark=[](float z,u32 m){return (asU(nearM/z)&~63u)|m;};
    std::vector<u32> da(dw*dh,mark(dist,32)),db(dw*dh,mark(dist,48));
    std::vector<float> ac(W*H*3),bc(W*H*3);
    for(int i=0;i<W*H;++i){ac[3*i]=1;bc[3*i+1]=1;}
    Src a{{W,H,ac.data()},{dw,dh,da.data()}},b{{W,H,bc.data()},{dw,dh,db.data()}};
    float k[88]{};
    for(int i=0;i<3;++i){
        float *p=k+i*20;
        p[3]=nearM;p[4]=p[9]=p[14]=1;p[16]=-1;p[17]=1;p[18]=1;p[19]=-1;
    }
    k[0]=-.064f*side;
    k[11]=phase*.37f/dw;k[15]=-phase*.29f/dh;
    k[31]=-phase*.41f/dw;k[35]=phase*.33f/dh;
    k[60]=W;k[61]=H;for(int i=62;i<68;++i)k[i]=(i&1)?dh:dw;
    k[75]=k[78]=1;
    K cam{k};
    SrcCam F{&a,CA_,dw,dh,nearM,true,.6f},B{&b,CB_,dw,dh,nearM,true,.6f};
    F.jitter={k[11],k[15]};B.jitter={k[31],k[35]};
    SCfg cfg;cfg.disabled=afw_live::Policy{}.disabled;cfg.grid=3;
    cfg.ownership=8;cfg.heldMoveBit=true;cfg.surfaceAgeMs=11;
    afw_surface::Pair pair{};pair.tip[3]=1;pair.j[0].h[3]=11;
    cfg.material=&pair;
    const f2 t{(W/2+.5f)/W,(H/2+.5f)/H};
    const int ca=F.dx(t.x)+F.dy(t.y)*dw,cb=B.dx(t.x)+B.dy(t.y)*dw;
    int fails=0;
    auto check=[&](const char* what,bool want) {
        f2 uv{};float z;
        const bool ok=nearGap(cam,F,B,cfg,t,uv,z);
        if(ok==want && (!want || (inside(uv) && fabsf(z-dist)<.005f)))return;
        std::printf("AFW near gap failed %s %d %d %d\n",what,side,phase,scale);++fails;
    };
    check("same ray",true);
    db[cb+1]=mark(.2f,48);check("3 of 4",true);
    db[cb-1]=mark(.139f,48);check("support",false);
    db[cb-1]=mark(dist,0);check("outside",false);
    db[cb-1]=db[cb+1]=mark(dist,48);
    db[cb]=mark(dist,16);check("held mask",false);
    db[cb]=mark(dist,33);check("held cover",false);
    db[cb]=mark(.22f,48);check("held far",false);
    db[cb]=mark(dist,48);
    da[ca]=mark(dist,0);check("fresh mask",false);
    da[ca]=mark(dist,33);check("fresh cover",false);
    k[75]=0;check("no cover bits",true);k[75]=1;
    da[ca]=mark(.185f,32);check("fresh far",false);
    da[ca]=mark(.092f,32);check("before near",false);
    da[ca]=mark(.162f,32);
    std::fill(db.begin(),db.end(),mark(.109f,48));
    check("vanished near sheet",false);
    std::fill(db.begin(),db.end(),mark(dist,48));
    da[ca]=mark(dist,32);
    cfg.surfaceAgeMs=0;check("unknown age",false);
    cfg.surfaceAgeMs=50;check("accepted age",true);
    cfg.surfaceAgeMs=50.01f;check("old frame",false);cfg.surfaceAgeMs=11;
    k[20]=.0041f;check("translation",false);k[20]=0;
    auto turn=[&](float r){k[24]=k[34]=cosf(r);k[26]=sinf(r);k[32]=-sinf(r);};
    turn(.018f);check("rotation",false);turn(.015f);check("small rotation",true);turn(0);
    GripT g{};g.mask=3;g.reach=1.2f;
    for(int i=0;i<2;++i){
        g.q[i][3]=1;g.a[i][2]=g.b[i][2]=-dist;g.b[i][0]=-.08f*side;
    }
    auto run=[&](bool enabled) {
        // Only this gap refill uses the surface age in this upright fixture.
        cfg.surfaceAgeMs=enabled?11:0;
        Out out;SStats stats;
        warpS(k,a,b,true,true,cfg,out,stats,nullptr,0,&g);return out;
    };
    const auto before=run(false),after=run(true);
    int repaired=0;
    for(int i=0;i<W*H;++i){
        if(before.d[i]==after.d[i] && before.src[i]==after.src[i] &&
           !memcmp(&before.c[3*i],&after.c[3*i],3*sizeof(float)))continue;
        if(before.d[i]!=0 || before.src[i]!=7 || after.src[i]!=4 ||
           after.c[3*i+1]<.999f || fabsf(after.d[i]-nearM/dist)>.0001f)++fails;
        ++repaired;
    }
    if(!repaired){std::printf("No synthetic gaps %d %d %d\n",side,phase,scale);++fails;}
    return fails;
}
int main(){
    int fails=0;
    for(int side:{-1,1})for(int phase:{-1,0,1})for(int scale:{2,3})fails+=testGap(side,phase,scale);
    std::printf("AFW near-clipped foreground (12 grids, both eyes) %d failures\n",fails);
    return fails!=0;
}

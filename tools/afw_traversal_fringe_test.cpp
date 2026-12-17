// AFW Resolve 3. Fine clothing can retain an ownership marker on a
// background depth. Test own-eye color separately from winner depth.
#include "../mod/src/afwseed.h"
#include <cstdio>

using namespace afwref;

static int probe(int side,int phase,int scale) {
    constexpr int W=144,H=96;
    constexpr float nearM=.08f,fresh=1.62f,held=1.52f;
    const int dw=W*scale/3,dh=H*scale/3;
    std::vector<float> aRGB(3*W*H),bRGB(3*W*H);
    auto mark=[](float z,u32 bits){return (asU(nearM/z)&~63u)|bits;};
    std::vector<u32> da(dw*dh,mark(fresh,32)),db(dw*dh,mark(held,32));
    for(int i=0;i<W*H;i++){aRGB[3*i]=1;bRGB[3*i+1]=1;}
    Src a{{W,H,aRGB.data()},{dw,dh,da.data()}},b{{W,H,bRGB.data()},{dw,dh,db.data()}};
    float k[88]{};
    for(int i=0;i<3;i++){
        float *p=k+i*20;
        p[3]=nearM;p[4]=1;p[10]=1;p[13]=-1;
        p[16]=-1.52f;p[17]=1.31f;p[18]=.72f;p[19]=-.52f;
    }
    k[0]=.064f*side;
    k[11]=phase*.37f/dw;k[15]=-phase*.29f/dh;
    k[31]=-phase*.41f/dw;k[35]=phase*.33f/dh;
    k[60]=W;k[61]=H;
    for(int i=62;i<68;i++)k[i]=(i&1)?dh:dw;
    k[70]=k[75]=k[78]=1;
    K cam{k};
    afwseed::SCfg cfg;cfg.grid=3;cfg.disabled=afw_live::Policy{}.disabled;
    cfg.heldMoveBit=true;cfg.ownership=8;cfg.surfaceAgeMs=11.1f;
    afw_surface::Pair pair{};
    pair.j[2].f[1]=-.24f;pair.j[2].f[3]=1;
    pair.tip[3]=1;pair.j[0].h[3]=11.1f;pair.j[1].h[3]=1;
    for(int i:{0,1,4,5}) {
        pair.j[i].f[3]=1;
        pair.j[i].f[0]=(i&1)?.50f:-.50f;
        pair.j[i].f[1]=-.31f;
    }
    cfg.material=&pair;
    afwseed::GripT g;g.mask=3;g.reach=1.2f;
    for(int j=0;j<2;j++){
        g.q[j][3]=1;
        g.a[j][0]=g.b[j][0]=j?.56f:-.56f;
        g.a[j][1]=g.b[j][1]=-.43f;
    }
    afwseed::SrcCam F{&a,CA_,dw,dh,nearM,true,.6f},B{&b,CB_,dw,dh,nearM,true,.6f};
    F.jitter={k[11],k[15]};B.jitter={k[31],k[35]};
    const int px=W/2+side*6,py=H/2;
    const f2 target{(px+.5f)/W,(py+.5f)/H};
    const f3 dir=rotR(cam,CD_,ray(cam,CD_,target));
    afwseed::Cand f;f.ok=f.have=f.fg=true;f.err=0;f.tz=f.sz=fresh;
    float z;
    if(!afwseed::mapToCam(cam,dir*fresh,CA_,f.su,z))return 1;
    const int center=F.dx(f.su.x)+dw*F.dy(f.su.y);
    const int origin=B.dx(target.x)+dw*B.dy(target.y);
    int failures=0;
    auto check=[&](const char* label,bool expected){
        f2 uv;float depth=0,gap=0;bool fg=false,fringe=true;
        bool own=false;fringe=afwseed::nativeFringe(cam,F,B,cfg,target,f,uv,depth,fg);
        bool ok=fringe==expected && (!expected || (!own && fabsf(depth-held)<.0001f &&
                  fabsf(uv.x-target.x)<1e-5f && fabsf(uv.y-target.y)<1e-5f)) && gap==0;
        if(!ok){printf("FAIL %d %d %d %s fringe=%d own=%d depth=%.6f\n",
                      side,phase,scale,label,fringe,own,depth);failures++;}
    };
    auto warp=[&](const char* label,bool expected){
        Out out;afwseed::SStats st;
        afwseed::warpS(k,a,b,true,true,cfg,out,st,nullptr,0,nullptr);
        const int i=px+py*W;
        const float targetZ=out.d[i]>0?nearM/out.d[i]:1e30f;
        if(out.c[i*3+(expected?1:0)]<.99f || fabsf(targetZ-fresh)>.0001f ||
           out.src[i]!=(expected?4:0)){
            printf("FAIL %d %d %d %s color=%.5f,%.5f depth=%.6f class=%d\n",
                   side,phase,scale,label,out.c[3*i],out.c[3*i+1],targetZ,out.src[i]);
            failures++;
        }
    };
    check("marked edge",true);warp("fresh depth with own color",true);
    db[origin]=mark(held,0);check("fresh marker alone",true);
    f.fg=false;da[center]=mark(fresh,0);check("plain background",false);
    db[origin]=mark(held,32);check("held marker alone",true);
    f.tz=1.11f;check("closer unmarked object",false);
    f.tz=.16f;f.fg=true;check("near foreground",false);
    f.tz=fresh;da[center]=mark(fresh,32);
    f.ok=f.have=false;check("missing opposite eye",true);f.ok=f.have=true;
    for(u32 bits:{33u,47u,48u}){
        db[origin]=mark(held,bits);check("held movement or cover",false);
        db[origin]=mark(held,32);da[center]=mark(fresh,bits);
        check("fresh movement or cover",false);da[center]=mark(fresh,32);
    }
    db[origin]=mark(.69f,32);check("ordinary held geometry",false);
    db[origin]=0;check("absent held depth",false);
    db[origin]=mark(held,32);
    cfg.ownership=4;check("no timing lane",false);warp("old layout",false);
    cfg.ownership=8;pair.j[1].h[3]=0;check("missing traversal",false);
    pair.j[1].h[3]=1;pair.j[0].h[3]=0;check("no elapsed time",false);
    pair.j[0].h[3]=34;check("last reliable frame",true);
    pair.j[0].h[3]=std::nextafter(34.f,35.f);check("hitch",false);warp("stale",false);
    pair.j[0].h[3]=10;
    k[20]=.0041f;check("large camera movement",false);k[20]=0;
    k[50]=.41f;check("forward gaze",false);k[50]=1;
    pair.j[2].f[1]=-.85f;check("outside chest",false);
    pair.j[2].f[1]=-.24f;
    for(int i:{0,1,2,4,5}){
        pair.j[i].f[3]=0;check("missing pose",false);pair.j[i].f[3]=1;
    }
    auto saved=pair;
    for(int i:{0,1,3,4,5}){
        auto& j=pair.j[i];j.f[3]=1;
        j.f[0]=.22f*dir.x;j.f[1]=.22f*dir.y;j.f[2]=.22f*dir.z;
        check("arm or attachment over cloth",false);pair=saved;
    }
    B.g=&g;check("grip ownership active",false);B.g=nullptr;
    F.hero=false;check("missing fresh mask",false);F.hero=true;
    B.hero=false;check("missing held mask",false);B.hero=true;
    k[78]=0;check("missing fresh movement channel",false);k[78]=1;
    cfg.heldMoveBit=false;check("missing held movement channel",false);warp("missing movement bit",false);
    return failures;
}
int main() {
    int failed=0;
    for(int side:{-1,1})for(int phase:{-1,0,1})for(int scale:{2,3})failed+=probe(side,phase,scale);
    printf("AFW traversal clothing fringe, both eyes, three phases and two scales, failures %d\n",failed);
    return failed?1:0;
}

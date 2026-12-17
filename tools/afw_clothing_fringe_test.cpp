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
    cfg.heldMoveBit=true;cfg.ownership=12;cfg.surfaceAgeMs=11.1f;
    afw_surface::Pair pair{};
    pair.j[2].f[1]=-.24f;pair.j[2].f[3]=1;
    cfg.material=&pair;
    afwseed::GripT g;g.mask=3;g.reach=1.2f;
    for(int j=0;j<2;j++){
        g.q[j][3]=1;
        g.a[j][0]=g.b[j][0]=j?.56f:-.56f;
        g.a[j][1]=g.b[j][1]=-.43f;
    }
    afwseed::SrcCam F{&a,CA_,dw,dh,nearM,true,.6f},B{&b,CB_,dw,dh,nearM,true,.6f};
    B.g=&g;F.jitter={k[11],k[15]};B.jitter={k[31],k[35]};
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
        bool own=afwseed::body(cam,F,B,cfg,target,f,gap,uv,depth,fg,&fringe);
        bool ok=fringe==expected && (!expected || (!own && fabsf(depth-held)<.0001f &&
                  fabsf(uv.x-target.x)<1e-5f && fabsf(uv.y-target.y)<1e-5f)) && gap==0;
        if(!ok){printf("FAIL %d %d %d %s fringe=%d own=%d depth=%.6f\n",
                      side,phase,scale,label,fringe,own,depth);failures++;}
    };
    auto warp=[&](const char* label,bool expected){
        Out out;afwseed::SStats st;
        afwseed::warpS(k,a,b,true,true,cfg,out,st,nullptr,0,&g);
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
    cfg.ownership=8;check("no torso ownership",false);
    cfg.ownership=12;cfg.surfaceAgeMs=0;check("timing unavailable",false);
    cfg.surfaceAgeMs=34;check("last reliable interval",true);
    cfg.surfaceAgeMs=std::nextafter(34.f,35.f);check("long frame",false);warp("stale",false);
    cfg.surfaceAgeMs=10;
    k[20]=.0041f;check("excess translation",false);k[20]=0;
    k[50]=.41f;check("forward gaze",false);k[50]=1;
    pair.j[2].f[1]=-.85f;check("outside chest",false);
    pair.j[2].f[1]=-.24f;
    for(int j=0;j<2;j++){
        g.b[j][0]=.22f*dir.x;g.b[j][1]=.22f*dir.y;g.b[j][2]=.22f*dir.z;
        check("hand across view",false);
        for(int i=0;i<3;i++)g.b[j][i]=g.a[j][i];
    }
    g.mask=1;warp("invalid second grip",false);g.mask=3;
    cfg.heldMoveBit=false;warp("missing motion marker",false);
    // A near double layer when the wearer leans. The current eye
    // intersects the farther surface and the opposite eye sees an
    // occluding near sheet. Keep the selected depth and correct color.
    constexpr bool match=false;
    constexpr float cloth=.14f,inner=match?cloth:.117f;
    k[20]=.00062f;
    cfg.heldMoveBit=true;cfg.handsStill=true;
    pair.j[2].q[3]=1;pair.j[2].h[0]=.0038f;pair.j[2].h[1]=-.24f;
    pair.j[0].h[3]=cfg.surfaceAgeMs;pair.tip[3]=1;
    const int p2=side>0?46:101,foldY=int(.715f*H);
    pair.j[2].f[1]=pair.j[2].h[1]=-.379f;
    const f2 td{(p2+.5f)/W,(foldY+.5f)/H};
    const f3 ray2=rotR(cam,CD_,ray(cam,CD_,td));
    f.tz=f.sz=inner;
    if(!afwseed::mapToCam(cam,ray2*inner,CA_,f.su,z))return 1;
    const int ax=F.dx(f.su.x);
    const float width=2.83f*cloth;
    const float expectedU=td.x+(.0038f-k[20])/width;
    auto place=[&](){
        for(int y=0;y<dh;++y)for(int x=0;x<dw;++x)
             da[y*dw+x]=mark(inner+(match?0:(x-ax)*.00021f),48);
        std::fill(db.begin(),db.end(),mark(cloth,48));
        const int y0=F.dy(f.su.y+.021f/(inner*1.24f));
        for(int y=y0;y<dh;y++)for(int x=0;x<dw;x++) {
            db[y*dw+x]=mark(inner,48);
            da[y*dw+x]=mark(inner,48);
        }
        if(match){
            const int plain=B.dx(td.x-k[20]/width);
            for(int y=0;y<dh;++y)db[y*dw+plain]=mark(cloth+.00040f,48);
        }
    };
    place();
    auto collar=[&](const char* label,bool expected){
        f2 uv;float depth=0,gap=0;bool fg=false,fringe=true;
        const bool own=afwseed::body(cam,F,B,cfg,td,f,gap,uv,depth,fg,&fringe);
        if(own || fringe!=expected || gap!=0 ||
           (expected && (!fg || fabsf(uv.x-expectedU)>.00005f))){
            printf("FAIL %d %d %d %s own=%d fringe=%d uv=%.6f want=%.6f\n",
                   side,phase,scale,label,own,fringe,uv.x,expectedU);failures++;
        }
    };
    collar("tracked collar",true);
    std::fill(db.begin(),db.end(),mark(cloth,48));
    collar("independent passing patch",false);place();
    cfg.handsStill=false;g.b[0][0]+=.0018f;
    collar("independent hand",false);
    cfg.handsStill=true;g.b[0][0]=g.a[0][0];
    pair.j[2].f[3]=0;collar("no chest pose",false);pair.j[2].f[3]=1;
    pair.j[2].h[0]=.0002f;collar("below motion threshold",false);
    pair.j[2].h[0]=.0041f;collar("excessive motion",false);
    pair.j[2].h[0]=.0038f;cfg.surfaceAgeMs=34.1f;collar("stale lean",false);cfg.surfaceAgeMs=10;
    cfg.ownership=4;collar("timing disabled",false);cfg.ownership=12;
    std::fill(da.begin(),da.end(),mark(inner,48));
    std::fill(db.begin(),db.end(),mark(cloth,48));
    collar("uncorroborated planar sheet",false);
    place();
    for(int y=0;y<H;y++)for(int x=0;x<W;x++)bRGB[3*(y*W+x)+1]=(x+.5f)/W;
    Out baseline;afwseed::SStats reference;
    cfg.ownership=4;
    afwseed::warpS(k,a,b,true,true,cfg,baseline,reference,nullptr,0,&g);
    cfg.ownership=12;
    Out out;afwseed::SStats stats;
    afwseed::warpS(k,a,b,true,true,cfg,out,stats,nullptr,0,&g);
    const int i=p2+foldY*W;
    if(out.src[i]!=4 || fabsf(out.c[3*i+1]-expectedU)>.0001f ||
       out.d[i]!=baseline.d[i] || fabsf(nearM/out.d[i]-(match?cloth+.0004f:inner))>.0001f) {
        printf("FAIL %d %d %d tracked color class=%d uv=%.6f want=%.6f depth=%.6f\n",
               side,phase,scale,out.src[i],out.c[3*i+1],expectedU,nearM/out.d[i]);
        failures++;
    }
    return failures;
}
int main() {
    int failed=0;
    for(int side:{-1,1})for(int phase:{-1,0,1})for(int scale:{2,3})failed+=probe(side,phase,scale);
    printf("AFW clothing fringe, both eyes, three phases and two scales, failures %d\n",failed);
    return failed?1:0;
}

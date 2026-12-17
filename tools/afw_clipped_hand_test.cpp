// The nearer knuckle leaves A while a second, farther knuckle is visible.
// Neither a missing hand tracker nor a stale controller may supply that layer.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;
using namespace afwseed;
static int probe(int side,int phase,int scale) {
    constexpr int W=336,H=96;
    const int dw=W*scale/3,dh=H*scale/3;
    constexpr float nearM=.08f,back=.16f,front=.12f;
    auto mark=[](float z,u32 bits){return (asU(nearM/z)&~63u)|bits;};
    std::vector<float> ac(3*W*H),bc(3*W*H);
    std::vector<u32> da(dw*dh,mark(back,48u)),db(dw*dh,mark(front,48u));
    for(int y=0;y<dh;y++)for(int i=0;i<4;i++)da[y*dw+(side>0?dw-1-i:i)]=mark(front,48);
    for(int i=0;i<W*H;i++){ac[3*i]=1;bc[3*i+1]=1;}
    Src a{{W,H,ac.data()},{dw,dh,da.data()}},b{{W,H,bc.data()},{dw,dh,db.data()}};
    float k[88]{};
    for(int i=0;i<3;i++){
        float *p=k+20*i;
        p[3]=nearM;p[4]=1;p[9]=1;p[14]=1;
        p[16]=-1.5f;p[17]=1.5f;p[18]=.72f;p[19]=-.52f;
    }
    k[0]=-.064f*side;k[11]=phase*.37f/dw;k[15]=-phase*.29f/dh;
    k[31]=-phase*.41f/dw;k[35]=phase*.33f/dh;
    k[60]=W;k[61]=H;
    for(int i=62;i<68;i++)k[i]=(i&1)?dh:dw;
    k[70]=k[75]=k[78]=1;
    K cam{k};
    SCfg cfg;cfg.grid=3;cfg.disabled=afw_live::Policy{}.disabled;
    cfg.heldMoveBit=true;cfg.ownership=8;cfg.surfaceAgeMs=11.1f;
    afw_surface::Pair pair{};pair.tip[3]=1;
    cfg.material=&pair;
    GripT g;g.mask=3;g.reach=1.2f;
    for(int j=0;j<2;j++){
        auto& hand=pair.j[j];
        g.q[j][3]=hand.q[3]=hand.f[3]=1;
        hand.f[0]=hand.h[0]=g.a[j][0]=g.b[j][0]=j?.14f:-.14f;
        hand.f[2]=hand.h[2]=g.a[j][2]=g.b[j][2]=-.14f;
    }
    pair.j[0].h[3]=11.1f;
    SrcCam F{&a,CA_,dw,dh,nearM,true,.6f},B{&b,CB_,dw,dh,nearM,true,.6f};
    B.g=&g;F.jitter={k[11],k[15]};B.jitter={k[31],k[35]};
    const int px=side>0?281:W-1-281,py=H/2;
    f2 target{(px+.5f)/W,(py+.5f)/H};
    const f3 dir=rotR(cam,CD_,ray(cam,CD_,target));
    Cand f,h;f.have=f.fg=f.ok=h.have=h.fg=h.ok=true;f.err=h.err=0;
    h.tz=h.sz=front;f.tz=f.sz=back;h.su=target;
    float z;
    if(!mapToCam(cam,dir*back,CA_,f.su,z))return 1;
    const int center=F.dx(f.su.x)+dw*F.dy(f.su.y);
    const int old=B.dx(target.x)+dw*B.dy(target.y);
    int fails=0;
    auto check=[&](const char* label,bool expected){
        f2 uv{};float dz=0;
        bool ok=finger(cam,F,B,cfg,target,f,h,uv,dz);
        if(ok!=expected || (ok && (fabsf(uv.x-target.x)>.0001f || fabsf(dz-front)>.0001f))) {
            printf("FAIL %d %d %d %s ok=%d z=%.6f\n",side,phase,scale,label,ok,dz);fails++;
        }
    };
    Out off;SStats control;cfg.ownership=0;
    warpS(k,a,b,true,true,cfg,off,control,nullptr,0,&g);
    cfg.ownership=8;
    auto warp=[&](const char* label,bool expected){
        Out out;SStats st;
        warpS(k,a,b,true,true,cfg,out,st,nullptr,0,&g);
        const int i=px+py*W;
        const float targetZ=out.d[i]>0?nearM/out.d[i]:1e30f;
        // At a clipped edge, ordinary seed refinement can already find
        // the near surface. A stale correction must reproduce that exact
        // baseline, regardless of which seed direction wins.
        bool same=off.d[i]==out.d[i] && off.src[i]==out.src[i];
        for(int j=0;j<3;++j)same&=off.c[3*i+j]==out.c[3*i+j];
        if(expected?(out.c[3*i+1]<.99f || fabsf(targetZ-front)>.0001f || out.src[i]!=4):!same){
           printf("FAIL %d %d %d %s z=%.6f cls=%d\n",side,phase,scale,label,targetZ,out.src[i]);fails++;
        }
    };
    check("clipped nearer",true);warp("nearer knuckle",true);
    db[old+2+dw*2]=mark(front+.009f,48);
    check("crossing corner",false);db[old+2+dw*2]=mark(front,48);
    db[old-1]=mark(front,0);check("unmarked edge",false);db[old-1]=mark(front,48);
    h.tz=nearM+.003f;check("near clipping",false);h.tz=front;
    auto& j=pair.j[side>0?1:0];
    pair.j[0].h[3]=34.f;check("last supported frame",true);
    pair.j[0].h[3]=std::nextafter(34.f,35.f);check("late",false);warp("late",false);
    pair.j[0].h[3]=0;check("no clock",false);pair.j[0].h[3]=11;
    j.f[3]=0;check("joint unavailable",false);j.f[3]=1;
    j.h[0]+=.005f;check("joint and controller disagreement",false);j.h[0]-=.005f;
    g.mask=1;check("missing grip",false);g.mask=3;
    cfg.ownership=4;check("no motion contract",false);cfg.ownership=8;
    cfg.heldMoveBit=false;check("no held movement bit",false);cfg.heldMoveBit=true;
    k[78]=0;check("no fresh movement bit",false);k[78]=1;
    k[0]=-.048f*side;check("F can see subject",false);k[0]=-.064f*side;
    da[center]=mark(back,51);check("covered F",false);da[center]=mark(back,48);
    db[old]=mark(front,51);check("covered H",false);
    db[old]=mark(front,16);check("unmarked H",false);db[old]=mark(front,48);
    std::fill(da.begin(),da.end(),mark(back,48));
    check("unsupported moving shape",false);
    cfg.handsStill=true;db[old]=mark(front,32);
    check("quiet and no independent marker",true);
    return fails;
}
int main(){
    int failed=0;
    for(int side:{-1,1})for(int phase:{-1,0,1})for(int scale:{2,3})failed+=probe(side,phase,scale);
    printf("AFW occluded hand, both eyes, three phases, two scales, failures %d\n",failed);
    return failed?1:0;
}

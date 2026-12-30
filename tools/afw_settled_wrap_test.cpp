// A static tracked pose can retain a small socket displacement. A held
// silhouette can move by several texels at the near plane. Only replace
// an old background miss with the current position of a measured wrap.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;
using namespace afwseed;
static unsigned checks,errors,separated;

static void run(int side,int move,int phase,int rate,bool vertical,bool interior,int head) {
    constexpr float n=.1f,z=.112f,slide=.0004f;
    const int w=vertical?120:1792,h=vertical?1728:100;
    const auto bits=[](float d,u32 mask){return (asU(n/d)&~63u)|mask;};
    std::vector<u32> da(w*h,bits(1.15f,1u)),db(w*h,bits(z,17u));
    Src a{{},{w,h,da.data()}},b{{},{w,h,db.data()}};
    SrcCam F{&a,CA_,w,h,n,true,.6f},H{&b,CB_,w,h,n,true,.6f};
    F.jitter={phase*.35f/w,-phase*.42f/h};H.jitter={-phase*.34f/w,phase*.21f/h};
    float k[88]{};
    for(int i=0;i<3;i++) {
        float* p=k+20*i;
        p[3]=n;p[4]=p[9]=p[14]=1;
        p[16]=-1.28f;p[17]=1.05f;p[18]=.94f;p[19]=-.91f;
    }
    k[0]=side*.064f;k[20]=head*.00028f;k[21]=-head*.00034f;k[75]=k[78]=1;
    K cam{k};
    SCfg cfg;cfg.grid=3;cfg.heldMoveBit=true;cfg.ownership=12;cfg.handsStill=true;
    afw_surface::Pair pose{};cfg.material=&pose;
    pose.j[0].h[3]=1000.f/rate;
    const float rayX=interior?.06f:(side>0?-1.46f:1.23f);
    const f3 point{k[0]+rayX*z,.012f,-z};
    const f3 delta{vertical?0.f:-move*slide,vertical?move*slide:0.f,0};
    const f2 t=proj(cam,CD_,point);
    const f3 eye{k[20],k[21],0};
    const f2 held=proj(cam,CB_,point-eye),s=proj(cam,CB_,point+delta-eye);
    const f2 ac=proj(cam,CA_,point-f3{k[0],0,0});
    auto& j=pose.j[3];j.f[3]=j.q[3]=1;
    j.f[0]=point.x+.29f*.765f;j.f[1]=point.y-.06f;j.f[2]=-z;
    for(int i=0;i<3;i++)j.h[i]=pose.tip[i]=j.f[i];
    j.h[0]+=delta.x;j.h[1]+=delta.y;
    pose.tip[0]+=.765f;pose.tip[3]=1;
    auto& body=pose.j[2];
    body.f[3]=1;body.h[0]=delta.x;body.h[1]=delta.y;
    Cand f{},p{};f.have=f.ok=p.have=p.ok=true;
    p.err=f.err=0;p.su=held;p.tz=p.sz=z;f.su=t;f.tz=f.sz=1.15f;
    bool stale=true;
    const int u=H.dx(held.x)+H.dy(held.y)*w,v=H.dx(s.x)+H.dy(s.y)*w;
    const int at=(interior?F.dx(ac.x):(side>0?0:w-1))+F.dy(ac.y)*w;
    const int step=move*(vertical?w:1),other=vertical?1:w;
    const int outside=u+step;
    if(interior)for(int i:{0,-1,1,-w,w})da[at+i]=bits(z,1u);
    else db[outside]=bits(1.15f,1u);
    auto check=[&](bool expected,const char* name,bool raw=false) {
        ++checks;
        f2 uv{};float zz=0;
        const bool hit=attachment(cam,F,H,cfg,t,f,p,uv,zz,stale);
        const f2 target=raw?held:s;
        if(expected!=hit || (hit && (fabsf(uv.x-target.x)*w>.01f ||
           fabsf(uv.y-target.y)*h>.01f || fabsf(zz-z)>.00001f))) {
            if(errors++<8)std::printf("Failed %s side%d move%d phase%d %d Hz %s %s actual%d expected%d\n",
                name,side,move,phase,rate,vertical?"Y":"X",interior?"inside":"border",hit,expected);
        }
    };
    const int dx=std::abs(H.dx(held.x)-H.dx(s.x)),dy=std::abs(H.dy(held.y)-H.dy(s.y));
    const bool connected=std::max(dx-2,0)+std::max(dy-2,0)<=1;
    if(!connected)++separated;
    check(connected,"measured wrap");
    const float original=k[20];
    k[20]=.00058f;
    check(false,"translation beyond tracking bound");
    k[20]=original;
    if(!interior) {
        const auto originalBody=body;
        body.f[3]=0;check(false,"no independent body marker");body=originalBody;
        body.h[0]=-delta.x;body.h[1]=-delta.y;
        check(false,"wrong motion direction");body=originalBody;
        body.h[0]=delta.x*.4f;body.h[1]=delta.y*.4f;
        check(false,"body lags weapon");body=originalBody;
        const auto saved=j;
        j.h[0]=j.f[0];j.h[1]=j.f[1];
        check(false,"head movement alone");
        j=saved;
    }
    cfg.handsStill=false;check(false,"moving hands");cfg.handsStill=true;
    stale=false;check(false,"current hold");stale=true;
    pose.tip[3]=3;check(false,"older frame");pose.tip[3]=1;
    pose.j[0].h[3]=25;check(false,"delayed hold");pose.j[0].h[3]=1000.f/rate;
    f.fg=true;check(false,"fresh foreground");f.fg=false;
    p.fg=true;check(false,"held foreground");p.fg=false;
    k[50]=.43f;check(false,"looking down");k[50]=0;
    cfg.ownership=8;check(false,"other policy");cfg.ownership=12;
    cfg.heldMoveBit=false;check(false,"missing motion");cfg.heldMoveBit=true;
    j.q[1]=.0002f;check(false,"rotated socket");j.q[1]=0;
    for(unsigned tag:{2u,18u,32u,49u}) {
        const u32 old=da[at];
        da[at]=bits(z,tag);check(false,"unrelated fresh surface");da[at]=old;
        db[v]=bits(z,tag);check(false,"wrong held material");db[v]=bits(z,17u);
        db[v+other]=bits(z,tag);check(false,"unsupported held edge");db[v+other]=bits(z,17u);
    }
    const int corner=at+w+(interior?1:side);
    const u32 orig=da[corner];
    da[corner]=bits(z,33u);check(false,"diagonal actor at fresh edge");
    da[corner]=bits(z,2u);check(false,"diagonal effect at fresh edge");
    da[corner]=bits(.103f,1u);check(false,"unmarked thin foreground");
    da[corner]=orig;
    const int oldCorner=u+step+other;
    db[oldCorner]=bits(z,49u);check(false,"diagonal actor at held edge");
    db[oldCorner]=bits(z,2u);check(false,"diagonal effect at held edge");
    db[oldCorner]=bits(.103f,1u);check(false,"thin old foreground");
    db[oldCorner]=bits(z,17u);
    if(interior) {
        da[at+w]=bits(.17f,1u);check(false,"wrong fresh depth");
        da[at+w]=bits(z,49u);check(false,"overlapping finger");
    } else {
        db[outside]=bits(z,17u);check(true,"preserved held ray",true);
        const int outer=u+step*2+2*other;
        db[outer]=bits(1.15f,1u);check(connected,"outer gap");
        db[outer]=bits(.11f,49u);check(false,"outer actor");
        db[outer]=bits(z,17u);db[outside]=bits(.28f,1u);check(false,"intermediate surface");
        db[outside]=bits(1.15f,1u);
        db[outer]=bits(.11f,49u);check(false,"second actor");db[outer]=bits(z,17u);
        db[outside]=bits(.12f,33u);check(false,"old foreground");
    }
}
int main() {
    for(int side:{-1,1})for(int move:{-1,1})for(int phase:{-1,0,1})
        for(int rate:{60,72,90,120,144,165})for(bool axis:{false,true})
            for(bool interior:{false,true})for(int head:{-1,0,1})
                run(side,move,phase,rate,axis,interior,head);
    std::printf("Settled wrap tests, %u checks, %u failures\n",checks,errors);
    return errors!=0 || !separated;
}

// A stationary hilt may be near a plate or straddle a fresh texel.
// The exact previous ray must remain trustworthy in both cases.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;
using namespace afwseed;
static int run(int side,int phase,int scale,int hz) {
    const int w=504*scale/3,h=164*scale/3;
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
    cfg.handsStill=true;
    pose.j[2].q[3]=pose.j[2].f[3]=1;
    const int cx=F.dx(current.x),cy=F.dy(current.y);
    const int hx=H.dx(t.x),hy=H.dy(t.y);
    const auto stamp=[&](int d,u32 flags,float z) {
        db[hx+d+(hy+d)*w]=bits(z,flags);
    };
    auto standing=[&]() {
        scene(depth,1,1);
        for(int y=-4;y<=4;++y)for(int x=-4;x<=4;++x)
            da[cx+x+(cy+y)*w]=bits(depth,1);
        stamp(2,32,.95f);
    };
    standing();expect(true,false,"hilt beside the plate");
    stamp(1,32,.95f);expect(false,false,"plate inside held center");
    standing();stamp(2,32,.44f);expect(false,false,"closer held object");
    standing();stamp(3,16,depth);expect(false,false,"moving three taps from center");
    standing();stamp(3,2,depth);expect(false,false,"coverage on held edge");
    standing();stamp(0,17,depth);expect(false,false,"held movement");
    standing();stamp(1,1,.55f);expect(false,false,"disconnected center");
    standing();
    const int corner=cx+2+(cy+2)*w;
    da[corner]=bits(.95f,32);expect(false,false,"no complete patch");
    da[corner]=bits(depth,16);expect(false,false,"moving fresh corner");
    da[corner]=bits(depth,4);expect(false,false,"coverage on fresh edge");
    standing();da[cx+cy*w]=bits(depth,17);expect(false,false,"moving fresh center");
    standing();cfg.handsStill=false;expect(false,false,"hands moving");cfg.handsStill=true;
    g.b[1][0]=.00055f;expect(false,false,"grip translation");g.b[1][0]=0;
    g.q[0][1]=.0012f;expect(false,false,"grip rotation");g.q[0][1]=0;
    pose.j[2].f[0]=.0035f;expect(false,false,"torso translation");pose.j[2].f[0]=0;
    pose.j[2].q[0]=.0012f;expect(false,false,"torso rotation");pose.j[2].q[0]=0;
    pose.j[2].f[3]=0;expect(false,false,"missing torso");pose.j[2].f[3]=1;
    pose.j[3].f[3]=1;expect(false,false,"drawn blade");pose.j[3].f[3]=0;
    pose.j[0].h[3]=51;expect(false,false,"late pair");pose.j[0].h[3]=1000.f/hz;
    k[7]=200;expect(true,false,"independent of HDR exposure");k[7]=0;
    // For slow movement a stale ray must never be held. A fully
    // supported current patch can supply both depth and color instead.
    cfg.handsStill=false;
    auto drifting=[&]() {
        standing();
        g.b[1][0]=.0035f;
        pose.j[2].f[0]=.003f;
        stamp(0,17,depth);
    };
    drifting();expect(true,true,"moving held center");
    drifting();stamp(0,1,depth);da[cx+cy*w]=bits(depth,17);expect(true,true,"moving fresh center");
    drifting();stamp(1,32,.95f);expect(false,false,"inside armor");
    drifting();stamp(2,32,1.25f);expect(false,false,"deep drop");
    drifting();stamp(2,32,.40f);expect(false,false,"near obstruction");
    drifting();stamp(2,34,.9f);expect(false,false,"covered held tile");
    drifting();da[corner]=bits(depth,32);expect(false,false,"partial current armor");
    drifting();da[corner]=bits(depth,3);expect(false,false,"covered current tile");
    drifting();da[corner]=bits(.89f,1);expect(false,false,"unreliable current patch");
    drifting();g.b[1][0]=.0041f;expect(false,false,"rapid grip");
    drifting();pose.j[2].f[0]=.0041f;expect(false,false,"rapid chest");
    drifting();g.q[0][1]=.0012f;expect(false,false,"rotating grip");g.q[0][1]=0;
    drifting();pose.j[2].q[0]=.0012f;expect(false,false,"turning chest");pose.j[2].q[0]=0;
    drifting();pose.j[3].f[3]=1;expect(false,false,"moving drawn sword");pose.j[3].f[3]=0;
    drifting();pose.j[2].f[3]=0;expect(false,false,"missing moving chest");pose.j[2].f[3]=1;
    pose.j[2].f[0]=0;g.b[1][0]=0;cfg.handsStill=true;
    // Sample a gently sloped plane immediately to the right of a
    // depth boundary. The second inverse step crosses to the left,
    // and the third returns to the original texel.
    auto cycle=[&](float offset){
        const int edge=int(roundf(current.x*w));
        F.jitter.x=(edge+offset)/w-current.x;
        scene(depth,1,1);
        for(int y=-4;y<=4;++y)for(int x=-4;x<=4;++x)
            da[edge+x+(cy+y)*w]=bits(depth,1);
        const float d0=r.scale.x/((edge-.015f)/w-F.jitter.x-r.inf.x);
        da[edge+cy*w]=bits(d0,1);
        if(F.dx(r.uv(d0).x)!=edge-1 || F.dx(current.x)!=edge)++errors;
    };
    cycle(.02f);expect(true,false,"boundary oscillation");
    stamp(2,32,.95f);expect(false,false,"oscillation with an incomplete held patch");
    cycle(.02f);cfg.handsStill=false;expect(false,false,"moving at boundary");cfg.handsStill=true;
    cycle(.12f);expect(false,false,"outside the boundary tolerance");
    return errors;
}
int main(){
    int errors=0;
    for(int side:{-1,1})for(int phase:{-1,0,1})for(int scale:{2,3,4})
        for(int hz:{60,72,75,80,90,100,110,120,144,165})errors+=run(side,phase,scale,hz);
    std::printf("Stationary and moving hilt, 180 combinations, %d failures\n",errors);
    return errors!=0;
}

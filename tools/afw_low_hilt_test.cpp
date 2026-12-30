// A paired sheath is visible in the lower part of an otherwise
// forward camera. Make a hole only in the ordinary world seed.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwseed;
static int sampled=0;
static int run(int side,int phase,int scale,int hz) {
    const int w=180*scale/3,h=144*scale/3;
    constexpr float n=.1f,depth=.31f,farZ=1.4f;
    auto bits=[](float z,u32 m){return (asU(n/z)&~63u)|m;};
    std::vector<u32> a(w*h),b(w*h);
    Src A{{},{w,h,a.data()}},B{{},{w,h,b.data()}};
    GripT g{};g.mask=3;g.q[0][3]=g.q[1][3]=1;
    SrcCam F{&A,CA_,w,h,n,true,.6f},H{&B,CB_,w,h,n,true,.6f};
    H.g=&g;F.jitter={phase*.35f/w,-phase*.42f/h};H.jitter={-phase*.34f/w,phase*.21f/h};
    float k[88]{};
    for(int i=0;i<3;++i){
        float* v=k+20*i;
        v[3]=n;v[4]=v[9]=v[14]=1.f;
        v[16]=v[19]=-1;v[17]=v[18]=1;
    }
    k[0]=side*.064f;k[20]=side*.006f;
    k[75]=k[78]=k[83]=1.f;
    K cam{k};g_trComp=1;
    SCfg cfg;cfg.grid=3;cfg.heldMoveBit=true;cfg.ownership=12;
    afw_surface::Pair pair{};pair.tip[3]=1;pair.j[0].h[3]=1000.f/hz;cfg.material=&pair;
    auto& mount=pair.j[3];mount.q[3]=1;mount.h[3]=1;
    f2 t{(w*.5f+.363f)/w,(h*.75f+.271f)/h};
    const auto point=rotR(cam,CD_,ray(cam,CD_,t))*depth;
    mount.f[0]=point.x-.12f;mount.f[1]=point.y;mount.f[2]=point.z;
    for(int j=0;j<3;++j)pair.tip[j]=mount.h[j]=mount.f[j];
    mount.h[0]+=k[20];pair.tip[0]+=.26f;
    Cand f{},old{};f.ok=f.have=old.ok=old.have=true;
    f.err=old.err=0;f.sz=f.tz=farZ;old.sz=old.tz=depth;
    InverseRay fa(cam,CA_,t),hb(cam,CB_,t);
    f.su=fa.uv(farZ);old.su=hb.uv(depth);
    int fc=0,hc=0,sc=0;
    auto reset=[&](){
        const auto v=fa.uv(depth);
        fc=F.dx(v.x)+F.dy(v.y)*w;hc=H.dx(t.x)+H.dy(t.y)*w;
        sc=H.dx(old.su.x)+H.dy(old.su.y)*w;
        std::fill(a.begin(),a.end(),bits(farZ,0));std::fill(b.begin(),b.end(),bits(farZ,0));
        for(int dy=-1;dy<=1;dy++)for(int dx=-1;dx<=1;dx++){
            a[fc+dx+dy*w]=bits(depth,17);b[hc+dx+dy*w]=bits(depth,17);
        }
        b[sc]=bits(depth,17);
    };
    bool stale=true;int bad=0;
    auto test=[&](bool expected,const char* label){
        ++sampled;f2 uv{};float z=0;
        bool got=lowHilt(cam,F,H,cfg,t,f,old,stale,uv,z);
        bool failed=(expected!=got)||(got&&(fabsf(z-depth)>.0001f ||
            fabsf((uv.x-t.x)*w)>.01f || fabsf((uv.y-t.y)*h)>.01f));
        if(failed && !bad)std::printf("side %d phase %d scale %d %d Hz %s expected %d got %d z %.5f\n",side,phase,scale,hz,label,expected,got,z);
        bad+=failed;
    };
    reset();test(true,"paired near contact");
    cfg.handsStill=true;test(false,"stationary grip input");cfg.handsStill=false;
    stale=false;test(false,"valid nonstale decision");stale=true;
    old.err=.201f;test(false,"poor old registration");old.err=0;
    old.tz=.317f;test(false,"same mark unrelated depth");old.tz=depth;
    old.fg=true;test(false,"older sleeve");old.fg=false;
    f.fg=true;test(false,"current sleeve");f.fg=false;
    old.ok=false;test(false,"invalid held");old.ok=true;
    f.ok=false;test(false,"missing fresh");f.ok=true;
    f.tz=.20f;test(false,"foreground occluder");f.tz=.45f;test(false,"grazing rear");f.tz=farZ;
    cfg.heldMoveBit=false;test(false,"motion unavailable");cfg.heldMoveBit=true;
    cfg.ownership=8;test(false,"body off");cfg.ownership=4;test(false,"material off");cfg.ownership=12;
    cfg.disabled=afw_live::MovingWorld;test(false,"moving world off");
    cfg.disabled=afw_live::TransparentFresh;test(false,"effect control off");cfg.disabled=0;
    pair.j[0].h[3]=50.01f;test(false,"expired pair");pair.j[0].h[3]=1000.f/hz;
    mount.f[3]=1;test(false,"drawn blade");mount.f[3]=0;
    mount.h[3]=0;test(false,"unpaired");mount.h[3]=1;
    k[47]=1;test(false,"bars");k[47]=0;
    k[50]=.42f;test(false,"downward path owns this");k[50]=0;
    pair.j[1].h[3]=1;test(false,"native pose");pair.j[1].h[3]=0;
    b[sc]=bits(depth,1);test(false,"wrong stale mark");reset();
    for(int offset:{0,-w,w,-1,1}){
        a[fc+offset]=bits(.24f,49);test(false,"nearer armor on fresh support");reset();
        b[hc+offset]=bits(.25f,17);test(false,"closer held sheet");reset();
        a[fc+offset]=bits(.31f,19);test(false,"effect on fresh support");reset();
        b[hc+offset]=bits(.31f,18);test(false,"effect on held support");reset();
        a[fc+offset]=bits(.45f,17);test(false,"missing fresh edge");reset();
        b[hc+offset]=bits(.90f,0);test(false,"missing held edge");reset();
    }
    // In the symmetric fixture F's horizontal disparity points away
    // from the inner supporting tap. The outer tap alone may recede.
    const int off=(fa.uv(depth).x>f.su.x)?1:-1;
    const auto opt=fa.uv(depth);
    const bool physicallyVisible=int(opt.x*w)+int(opt.y*h)*w!=fc+off;
    a[fc+off]=bits(1.4f,0);test(physicallyVisible,"outward background and unjittered center");
    a[fc+off]=bits(1.4f,1);test(physicallyVisible,"static background and unjittered center");
    a[fc+off]=bits(1.4f,16);test(false,"other moving sheet");reset();
    a[fc+off]=bits(1.4f,3);test(false,"transparent background");reset();
    a[fc+off]=bits(1.4f,49);test(false,"marked background sleeve");reset();
    a[fc+off]=0;test(false,"invalid outward vacancy");reset();
    a[fc+off]=bits(.44f,0);test(false,"near background tap");reset();
    a[fc+off]=bits(.21f,0);test(false,"unmarked foreground");reset();
    a[fc-off]=bits(1.4f,0);test(false,"wrong disparity side");reset();
    a[fc+w]=bits(1.4f,0);test(false,"lower missing background");reset();
    a[fc-w]=bits(1.4f,0);test(false,"upper missing background");reset();
    a[fc+off]=a[fc+w]=bits(1.4f,0);test(false,"unsupported corner");reset();
    b[hc+off]=bits(1.4f,0);test(false,"outward held vacancy");reset();
    const f2 before=f.su;
    a[fc+off]=bits(1.4f,0);f.su=fa.uv(depth);test(false,"zero measured disparity");
    f.su=before;f.su.y+=fabsf(f.su.x-fa.uv(depth).x);test(false,"vertical disparity");
    f.su=before;reset();
    auto coverage=[&](float foreground,float d,float expected){
        ++sampled;
        const float gain=lowCoverage(foreground,depth,depth+d,{.08f,.05f,-.05f});
        if(fabsf(gain-expected)>.00005f)++bad;
    };
    coverage(.25f,0,0);coverage(.31f,0,0);coverage(.559f,0,0);coverage(1.e30f,0,0);
    coverage(1.4f,0,.25f);coverage(1.4f,.001f,.25f);
    coverage(1.4f,.00225f,.125f);coverage(1.4f,-.00225f,.125f);coverage(1.4f,.0031f,0);
    k[7]=40;test(false,"HDR boundary");k[7]=70;test(false,"HDR linear");k[7]=0;
    for(f3 step:{f3{1.f,0,0},f3{.25f,-.75f,.5f},f3{.7f,.1f,-.9f},f3{0,0,0}}){
        const float weight=lowCoverage(1.4f,depth,depth,step);
        const float peak=std::max({fabsf(step.x),fabsf(step.y),fabsf(step.z)});
        ++sampled;if(fabsf(peak*weight-std::min(.25f*peak,6.f/255.f))>.000001f)++bad;
    }
    // Depth mismatch widens on a static contact crossing a jitter boundary.
    // No color may exceed the previous weight or change sign along the fade.
    for(f3 step:{f3{-.94f,.04f,.12f},f3{.02f,-.03f,.06f}}){
        float previous=.25f;
        for(int i=0;i<=32;++i){
            float w=lowCoverage(1.4f,depth,depth+i*.0001f,step);
            ++sampled;
            if(!(w>=0 && w<=previous+.00001f && (i<31 || w==0)))++bad;
            previous=w;
        }
    }
    // Force a crossed diagonal at the unjittered center. The four
    // raster taps are all valid. The unjittered center is not.
    H.jitter={-.45f/w,-.45f/h};reset();
    const int hi=int(t.x*w)+int(t.y*h)*w;
    if(hi!=hc+1+w)++bad;
    test(true,"verified held diagonal");b[hi]=bits(.24f,49);
    test(false,"hidden held diagonal");reset();
    const auto v=fa.uv(depth);
    F.jitter={((v.x*w-floorf(v.x*w))<.5f?-.4999f:.4999f)/w,-.45f/h};reset();
    const int fi=int(v.x*w)+int(v.y*h)*w;
    if(abs(fi-fc-w)!=1)++bad;
    test(true,"verified fresh diagonal");a[fi]=bits(.24f,49);test(false,"hidden fresh diagonal");
    return bad;
}
int main(){
    int bad=0;
    for(int side:{-1,1})for(int phase:{-1,0,1})for(int scale:{2,3,4})
        for(int hz:{60,72,90,120,165})bad+=run(side,phase,scale,hz);
    std::printf("Low hilt, 90 combinations, %d checks, %d failures\n",sampled,bad);
    return bad!=0;
}

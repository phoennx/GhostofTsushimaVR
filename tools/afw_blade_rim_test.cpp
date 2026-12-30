// At stereo separation, a close bright blade and the world behind it
// project to different pixels. Keep the actual blade and its lighting.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;
using namespace afwseed;
static int trial(int side,int phase,int scale,int hz) {
    const int W=240,H=64,dw=W*scale/3,dh=H*scale/3;
    constexpr float n=.10f,blade=.51f,back=11.f;
    auto bits=[](float z,u32 m){return (asU(n/z)&~63u)|m;};
    float k[88]{};
    for(int i=0;i<3;i++) {
        float* c=k+20*i;c[3]=n;c[4]=c[9]=c[14]=1;
        c[16]=-1;c[17]=1;c[18]=.9f;c[19]=-.9f;
    }
    k[0]=.064f*side;k[11]=phase*.31f/dw;k[31]=-phase*.29f/dw;
    k[60]=W;k[61]=H;k[62]=1.f/W;k[63]=1.f/H;k[64]=k[66]=dw;k[65]=k[67]=dh;
    k[75]=k[78]=k[83]=1;k[84]=.2f;K cam{k};
    std::vector<u32> da(dw*dh),db(dw*dh);
    std::vector<float> ca(W*H*3),cb(W*H*3);
    Src A{{W,H,ca.data()},{dw,dh,da.data()}},B{{W,H,cb.data()},{dw,dh,db.data()}};
    SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;cfg.heldMoveBit=true;cfg.ownership=8;cfg.early=.5f;
    GripT g{};g.mask=3;g.q[0][3]=g.q[1][3]=1;
    afw_surface::Pair pose{};pose.tip[3]=1;pose.j[0].h[3]=1000.f/hz;
    auto& j=pose.j[3];j.f[3]=j.q[3]=1;
    cfg.material=&pose;cfg.surfaceAgeMs=pose.j[0].h[3];g_trComp=1;
    int bad=0;
    const int x=W/2,y=H/2;
    f2 t{(x+.5f)/W,(y+.5f)/H};
    InverseRay r(cam,CA_,t);
    const int fx=int((r.uv(back).x+k[11])*dw);
    const int nearX=fx+2*side;
    const float bladeU=(nearX+.5f)/dw-k[11];
    j.f[0]=j.h[0]=pose.tip[0]=k[0]+(bladeU*2-1)*blade;
    j.f[1]=j.h[1]=-.3f;pose.tip[1]=.3f;j.f[2]=j.h[2]=pose.tip[2]=-blade;
    const float ownBase=.5f+.5f*j.f[0]/blade+float(side)*2/dw;
    const int own=int(ownBase*W);
    auto check=[&](const char* why,bool want,u32 tag=0,bool tracked=true,float farDepth=11.28f,
                   u32 nearby=0,float offset=0.f){
        std::fill(da.begin(),da.end(),bits(back,0));
        std::fill(db.begin(),db.end(),bits(farDepth,0));
        std::fill(ca.begin(),ca.end(),.08f);std::fill(cb.begin(),cb.end(),.08f);
        j.f[3]=tracked?1.f:0.f;
        const float anchor=k[0]+(bladeU*2-1)*blade+offset;
        j.f[0]=j.h[0]=pose.tip[0]=anchor;
        const int core=int((ownBase+k[31])*dw);
        const int previous=int((t.x+k[31])*dw);
        for(int v=0;v<dh;++v){
            if(nearby)db[v*dw+previous+2]=bits(farDepth,nearby);
            for(int u=core-2;u<=core+2;++u)db[v*dw+u]=bits(blade,tag);
            for(int z=0;z<5;++z)da[v*dw+nearX+z*side]=bits(blade,tag);
        }
        for(int v=0;v<H;++v)for(int u=0;u<W;++u) {
            int ix=int(((u+.5f)/W+k[11])*dw);
            float lit=((ix-nearX)*side>=0 && (ix-nearX)*side<=4)?.97f:(std::abs(ix-fx)<=1?.69f:.08f);
            for(int z=0;z<3;++z){
                ca[3*(v*W+u)+z]=lit;
                if(std::abs(u-own)<=2)cb[3*(v*W+u)+z]=.97f;
            }
        }
        Out out;SStats stats;PixelProbe probe{x,y,1,1,1};
        warpS(k,A,B,true,true,cfg,out,stats,nullptr,0,&g,&probe);
        const float halo=out.c[3*(x+y*W)],z=out.d[y*W+x];
        const float specular=out.c[3*(own+y*W)],zn=out.d[y*W+own];
        bool valid=probe.samples.size()==1;
        if(valid) {
            const auto& p=probe.samples[0];
            valid=p.rule==2 && !p.fresh.fg && !p.held.fg && fabsf(z-n/back)<.00001f &&
                  (want ? p.sourceMask==2 && fabsf(halo-.08f)<.005f : p.sourceMask==1 && halo>.45f);
        }
        if(!valid || specular<.75f || fabsf(zn-n/blade)>.0001f){
            if(!bad)std::printf("%s side%d phase%d scale%d t%d halo%.3f z%.4f bright%.3f zn%.4f cls%d src%d\n",
                why,side,phase,scale,hz,halo,z,specular,zn,probe.samples.empty()?-1:probe.samples[0].rule,
                probe.samples.empty()?-1:probe.samples[0].sourceMask);
            ++bad;
        }
    };
    check("bright static",true);
    check("moving",true,16);
    check("no tracked blade",false,16,false);
    check("fire on blade",false,16|8);
    check("other surface",false,16,true,14.f);
    check("unrelated close object",false,16,true,11.28f,0,.12f);
    check("old arm in adjacent tap",false,16,true,11.28f,32);
    check("old motion in adjacent tap",false,16,true,11.28f,16);
    check("old coverage in adjacent tap",false,16,true,11.28f,1);
    pose.j[0].h[3]=51.f;
    check("late pair",false,16);
    return bad;
}
int main(){
    int failures=0;
    for(int side:{-1,1})for(int phase:{-1,0,1})for(int scale:{2,3})
        for(int hz:{72,90,120})failures+=trial(side,phase,scale,hz);
    std::printf("Blade background, 36 combinations, %d failures\n",failures);
    return failures!=0;
}

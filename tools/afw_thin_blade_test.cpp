// At stereo separation, a close bright blade and the world behind it
// project to different pixels. Keep the actual blade and its lighting.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;
using namespace afwseed;
static int trial(int side,int phase,int scale,int hz) {
    constexpr int width=3;
    const int W=180,H=96,dw=W*scale/3,dh=H*scale/3;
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
    const float ownBase=.5f+.5f*j.f[0]/blade+float(side)/dw;
    const int own=int(ownBase*W);
    j.f[0]=j.h[0]=pose.tip[0]=(2*ownBase-1)*blade;
    auto check=[&](u32 tag){
        const float farDepth=11.28f;
        std::fill(da.begin(),da.end(),bits(back,0));
        std::fill(db.begin(),db.end(),bits(farDepth,0));
        std::fill(ca.begin(),ca.end(),.08f);std::fill(cb.begin(),cb.end(),.08f);
        const int hilt=int((ownBase+k[31])*dw);
        for(int v=0;v<dh;++v){
            for(int u=hilt-1;u<=hilt+1;++u)db[v*dw+u]=bits(blade,tag);
            for(int z=0;z<width;++z)da[v*dw+nearX+z*side]=bits(blade,tag);
        }
        for(int v=0;v<H;++v)for(int u=0;u<W;++u) {
            int ix=int(((u+.5f)/W+k[11])*dw);
            float lit=((ix-nearX)*side>=0 && (ix-nearX)*side<width)?.97f:(std::abs(ix-fx)<=1?.69f:.08f);
            for(int z=0;z<3;++z){
                ca[3*(v*W+u)+z]=lit;
                if(std::abs(u-own)<=1)cb[3*(v*W+u)+z]=.97f;
            }
        }
        Out out;SStats stats;
        warpS(k,A,B,true,true,cfg,out,stats,nullptr,0,&g);
        const float specular=out.c[3*(own+y*W)],zn=out.d[y*W+own];
        if(specular<.75f || fabsf(zn-n/blade)>.0001f)++bad;
        // The secondary, brightened world sample keeps the background.
        if(fabsf(out.d[x+y*W]-n/back)>.0001f || out.c[3*(x+y*W)]>.16f)++bad;
    };
    check(0);
    check(16);
    const f2 sample={(own+.5f)/W,(y+.5f)/H};
    SrcCam F{&A,CA_,dw,dh,n,true,.6f},Hd{&B,CB_,dw,dh,n,true,.6f};
    F.jitter={k[11],k[15]};Hd.jitter={k[31],k[35]};
    const InverseRay fresh(cam,CA_,sample);
    const f2 expected=fresh.uv(blade);
    Cand f{},h{};
    f.have=f.ok=h.have=h.ok=true;
    f.su=fresh.uv(back);f.sz=f.tz=back;
    h.su=sample;h.tz=h.sz=blade;h.err=0;
    const int fx0=F.dx(expected.x),fy0=F.dy(expected.y),hx=Hd.dx(sample.x),hy=Hd.dy(sample.y);
    for(int v=-1;v<=1;v++)for(int u=-1;u<=1;u++){
        da[fx0+u+(fy0+v)*dw]=db[hx+u+(hy+v)*dw]=bits(blade,16);
    }
    auto contact=[&](bool yes) {
        float z=0;f2 uv{};
        bool ok=steelCenter(cam,F,Hd,cfg,sample,f,h,uv,z);
        if(ok!=yes || (ok && (fabsf(z-blade)>.0001f || fabsf(uv.x-expected.x)>.0001f)))++bad;
    };
    contact(true);
    cfg.disabled=afw_live::ThinWorld;contact(false);
    cfg.disabled=afw_live::WorldColorFootprint;contact(false);
    cfg.disabled=afw_live::TransparentFresh;contact(false);
    cfg.disabled=0;
    cfg.worldEdges=false;contact(false);cfg.worldEdges=true;
    cfg.worldColorFootprint=false;contact(false);cfg.worldColorFootprint=true;
    j.q[1]=.0011f;contact(false);j.q[1]=0;
    j.f[3]=0;contact(false);j.f[3]=1;
    f.fg=true;contact(false);f.fg=false;
    h.fg=true;contact(false);h.fg=false;
    auto& sideTap=da[fx0+1+fy0*dw];
    sideTap=bits(blade,32);contact(false);
    sideTap=bits(blade,8);contact(false);
    sideTap=bits(back,0);contact(false);sideTap=bits(blade,16);
    db[hx-1+hy*dw]=bits(blade,1|32);contact(false);
    db[hx-1+hy*dw]=bits(blade,16);
    da[fx0+fy0*dw]=bits(back,0);contact(false);
    if(bad)std::printf("side %d phase %d scale %d rate %d failures %d\n",side,phase,scale,hz,bad);
    return bad;
}
int main(){
    int errors=0;
    for(int side:{-1,1})for(int phase:{-1,0,1})for(int scale:{2,3})
        for(int hz:{60,72,90,120,144})errors+=trial(side,phase,scale,hz);
    std::printf("Three-texel blade, 60 combinations, %d failures\n",errors);
    return errors!=0;
}

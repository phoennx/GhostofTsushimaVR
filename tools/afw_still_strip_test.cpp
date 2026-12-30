// A close armor strip can leave the fresh image. Test the shared
// depth witness, the second row and the motion veto on both borders.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwseed;
int main() {
    unsigned total=0,errors=0;
    auto check=[&](bool value,bool expected,const char* label){
        ++total;
        if(value!=expected && errors++<8)
            std::printf("FAIL %s expected=%d actual=%d\n",label,int(expected),int(value));
    };
    auto depth=[](float z,unsigned flags){return (asU(.1f/z)&~63u)|flags;};
    for(int width:{240,2274,2696,3456})for(int div:{1,2})for(int hand:{-1,1})
    for(int corner:{-1,1})for(int move:{0,16})for(int jitter:{-1,1}) {
        const int w=width/div,h=240;
        constexpr float z=.105f;
        float data[88]{};
        for(int i:{0,20,40}){
            data[i+3]=.1f;
            data[i+4]=data[i+9]=data[i+14]=1.f;
            data[i+16]=data[i+19]=-1.f;
            data[i+17]=data[i+18]=1.f;
        }
        data[0]=-.060f*hand;data[60]=width;data[61]=h;data[75]=1;data[78]=2;
        K k{data};
        const u32 near=depth(z,33u+move),world=depth(2.f,0);
        std::vector<u32> a(w*h,near),b(w*h,near);
        Src A{{},{w,h,a.data()}},B{{},{w,h,b.data()}};
        GripT g{};g.mask=3;
        SrcCam F{&A,CA_,w,h,.1f,true,.60f},H{&B,CB_,w,h,.1f,true,.60f};
        H.g=&g;F.jitter={-.30f*jitter/w,.16f*jitter/h};H.jitter={.22f*jitter/w,-.19f*jitter/h};
        afw_surface::Pair pair{};pair.tip[3]=1.f;pair.j[0].h[3]=13.89f;
        for(int i:{0,1,3,4,5}){pair.j[i].f[3]=1;pair.j[i].q[3]=1;}
        SCfg cfg;cfg.handsStill=true;cfg.material=&pair;cfg.ownership=12;cfg.heldMoveBit=true;
        Cand f{},old{};
        f.ok=f.fg=old.ok=old.fg=old.have=f.have=true;
        f.su={.5f,.50f};old.su={.5f+.25f*hand,.50f+.20f*corner};
        f.tz=f.sz=.18f;old.tz=old.sz=z;old.err=.01f;f.err=.5f;
        f2 target=old.su;
        const int x=hand<0?0:w-1,y=F.dy(target.y);
        const int seed=F.dx(f.su.x)+w*F.dy(f.su.y);
        const int edge=x+w*y,backup=edge-w*corner*(h/120);
        const int center=H.dx(target.x)+w*H.dy(target.y);
        a[seed]=depth(f.tz,32u+move);
        auto witness=[&](int row){
            const f3 p=pos(k,CA_)+rotR(k,CA_,ray(k,CA_,{F.ux(x),F.uy(row)}))*(F.nearM/asF(near));
            f2 uv;float expected;
            if(!mapToCam(k,p,CB_,uv,expected) || !inside(uv))return -1;
            return H.dx(uv.x)+w*H.dy(uv.y);
        };
        const int link=witness(y),extra=witness(backup/w);
        if(link<0 || extra<0 || link==extra || abs(center-link)<2)return 2;
        auto invoke=[&](){return stillStrip(k,F,H,cfg,f,old,target);};
        auto flip=[&](auto& value,auto trial,const char* why,bool expected=false){
            auto save=value;value=trial;check(invoke(),expected,why);value=save;
        };
        check(invoke(),true,"shared depths");
        for(int mask=0;mask<64;mask++){
            flip(a[seed],depth(.18f,mask),"far seed mark",(mask&47)==32);
            flip(b[center],depth(z,mask),"held mark",(mask&47)==33);
            a[backup]=world;
            flip(a[edge],depth(z,mask),"edge mark",(mask&47)==33);
            flip(a[edge-hand],depth(z,mask),"second edge mark",(mask&47)==33);
            flip(b[link],depth(z,mask),"peer mark",(mask&47)==33);
            a[backup]=near;
        }
        for(float dz:{-.001f,-.0006f,.0006f,.001f}) {
            flip(b[link],depth(z+dz,33u+move),"motion veto",fabsf(dz)<.00075f);
            flip(b[center],depth(z+dz,33u+move),"held range",fabsf(dz)<.00075f);
        }
        a[edge]=world;
        check(invoke(),true,"scenery backed by shared strip");
        flip(a[backup],world,"no strip");
        flip(a[backup-hand],world,"no second near tap");
        flip(b[extra],depth(z-.001f,33u+move),"moving fallback");
        a[edge]=near;
        for(int side:{-1,1}){
            b[center+side]=world;
            check(invoke(),true,"one adjacent support");
            flip(b[center-side],world,"isolated near target");
            b[center+side]=near;
        }
        flip(old.err,.21f,"held fit");
        flip(old.fg,false,"unmarked held");
        flip(f.fg,false,"fresh scenery");
        flip(f.ok,false,"fresh miss");
        flip(f.tz,.11f,"ambiguous folds");
        flip(f.tz,.28f,"far depth");
        flip(old.sz,.10003f,"clip");
        flip(old.sz,.1126f,"not clipped");
        flip(data[0],0.f,"visible in fresh");
        flip(data[0],-.070f*hand,"outside shared border");
        flip(data[20],.0006f,"view motion");
        flip(data[50],.5f,"torso pose");
        flip(data[75],0.f,"coverage disabled");
        flip(target.x,target.x+.19f/width,"subpixel alignment",true);
        flip(target.y,target.y+.21f/h,"drift");
        flip(cfg.handsStill,false,"moving grip");
        flip(g.mask,1u,"one hand");
        flip(pair.tip[3],3.f,"wrong span");
        flip(pair.j[0].h[3],0.f,"missing age");
        flip(pair.j[0].h[3],34.1f,"expired");
        flip(pair.j[1].h[3],1.f,"animated pose");
        flip(pair.j[3].f[3],0.f,"no blade");
        flip(pair.j[3].q[0],.002f,"blade turned");
        flip(pair.j[3].h[1],.002f,"blade moved");
        for(int i:{0,1,4,5})flip(pair.j[i].f[3],0.f,"missing track");
        for(auto flag:{afw_live::ThinWorld,afw_live::TransparentFresh,afw_live::WorldColorFootprint})
            flip(cfg.disabled,cfg.disabled|flag,"policy");
    }
    std::printf("AFW still strip %u checks, %u failures\n",total,errors);
    return errors!=0;
}

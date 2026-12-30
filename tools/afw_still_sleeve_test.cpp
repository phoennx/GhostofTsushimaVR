// The destination sleeve must agree with both depth guides, even when
// the seed traces to a distant scene or a deeper fabric fold.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwseed;
int main() {
    unsigned checks=0,failures=0;
    auto check=[&](int got,int want,const char* why){
        ++checks;
        if(got!=want && failures++<8)std::printf("FAIL %s got=%d want=%d\n",why,got,want);
    };
    auto depth=[](float z,unsigned flags){return (asU(.1f/z)&~63u)|flags;};
    for(int width:{120,2274,2696,3456})for(int div:{1,2})for(int hand:{0,1})for(int fold:{0,1}) {
        const int w=width/div,h=48;
        constexpr float z=.155f;
        float data[88]{};
        for(int i=0;i<3;i++){
            data[20*i+3]=.1f;
            data[20*i+4]=data[20*i+9]=data[20*i+14]=1;
        }
        data[60]=width;data[61]=h;data[75]=1;data[78]=2;
        K k{data};
        std::vector<u32> a(w*h,depth(z,33)),b(w*h,depth(z,33));
        std::vector<float> fa(w*h*3,.8f),hb(w*h*3,.8f),dark(w*h*3,.1f);
        for(int y=0;y<h;y++)for(int x=0;x<.4f*w;x++)for(int k=0;k<3;k++)fa[(y*w+x)*3+k]=.1f;
        Src A{{w,h,fa.data()},{w,h,a.data()}},B{{w,h,hb.data()},{w,h,b.data()}};
        GripT g{};g.mask=3;
        SrcCam F{&A,CA_,w,h,.1f,true,.60f},H{&B,CB_,w,h,.1f,true,.60f};
        H.g=&g;F.jitter={-.30f/w,.16f/h};H.jitter={.22f/w,-.19f/h};
        afw_surface::Pair pair{};pair.tip[3]=1;
        pair.j[0].h[3]=13.89f;
        for(int i:{0,1,3,4,5}){
            auto& j=pair.j[i];j.f[3]=j.q[3]=1;
            j.h[0]=j.f[0]=i==3?.26f:(i%2==hand?.040f:-.46f);
            j.h[1]=j.f[1]=i>=4?.125f:-.125f;
            j.h[2]=j.f[2]=-z;
        }
        pair.tip[0]=.26f;pair.tip[2]=-1.f;
        SCfg cfg;cfg.handsStill=true;cfg.material=&pair;cfg.ownership=12;cfg.heldMoveBit=true;
        Cand f{},old{};
        old.fg=f.ok=old.ok=old.have=f.have=true;f.fg=fold;
        f.su={.30f,.5f};old.su={.5f,.5f};
        f.tz=f.sz=fold?.175f:15.f;old.tz=old.sz=z;old.err=f.err=.01f;
        f2 location{.65f,.5f},target=old.su;
        const int fresh=F.dx(location.x)+w*F.dy(location.y);
        const int prior=H.dx(old.su.x)+w*H.dy(old.su.y);
        const int far=F.dx(f.su.x)+w*F.dy(f.su.y);
        a[far]=depth(f.tz,fold?32:5);
        auto invoke=[&](){
            return stillSleeve(k,F,H,cfg,f,old,target,{0,0,-z},location,z,a[fresh]);
        };
        auto flip=[&](auto& slot,auto trial,const char* why,int want=0){
            auto saved=slot;slot=trial;check(invoke(),want,why);slot=saved;
        };
        check(invoke(),4,"registered");
        for(int flags=0;flags<64;flags++){
            const bool clean=flags==32 || flags==33;
            flip(a[fresh],depth(z,flags),"projected tag",(fold?clean:(flags&48)==32)?4:0);
            flip(b[prior],depth(z,flags),"held tag",(fold?flags==33:(flags&48)==32)?4:0);
            flip(a[far],depth(f.tz,flags),"seed tag",(fold?flags==32:(flags&48)==0)?4:0);
        }
        for(int l=0;l<16;l++)for(int r=0;r<16;r++){
            const int step[4]={1,-1,w,-w};
            int common=0;
            for(int j=0;j<4;++j){
                a[fresh+step[j]]=l&(1<<j)?depth(z,33):depth(2,0);
                b[prior+step[j]]=r&(1<<j)?depth(z,33):depth(2,0);
                common+=int((l&r&(1<<j))!=0);
            }
            check(invoke(),common,"common axial contact");
            const bool priorPair=r && (r&(r-1));
            const bool supported=!fold && common>0 && priorPair;
            flip(a[fresh],depth(3,5),"outside on silhouette",supported?2:0);
            flip(a[fresh],depth(z+.010f,33),"settled fold",fold && common && priorPair?2:0);
        }
        for(int v:{-w,-1,1,w}){
            for(u32 marker:{0u,16u,32u,33u,48u}) {
                flip(a[fresh+v],depth(z-.003f,marker),"closer fresh");
                flip(b[prior+v],depth(z-.003f,marker),"closer held");
            }
            for(u32 marker:{16u,48u,49u}){
                flip(a[fresh+v],depth(z,marker),"fresh moving");
                flip(b[prior+v],depth(z,marker),"held moving");
            }
        }
        for(float dz:{-.004f,.004f}){
            flip(a[fresh],depth(z+dz,33),"fresh depth");
            flip(b[prior],depth(z+dz,33),"held depth");
        }
        if(fold) {
            const u32 original=a[fresh];
            a[fresh]=depth(z+.010f,33);
            for(unsigned m=0;m<64;m++)
                flip(a[fresh],depth(z+.010f,m),"deeper fabric tag",m==33?2:0);
            for(float d:{-.010f,.0059f,.0061f,.0199f,.0201f,.080f})
                flip(a[fresh],depth(z+d,33),"fold center gap",d>.006f && d<.020f?2:0);
            const float *dim=dark.data(),*uniform=hb.data();
            flip(A.c.p,uniform,"fold color tie");
            flip(B.c.p,dim,"fold color conflict");
            flip(a[fresh+w],depth(.14f,33),"fold foreground blocker");
            flip(b[prior-1],depth(z,16),"fold prior moving");
            flip(a[far],depth(f.tz,33),"fold seed tag");
            flip(b[prior],depth(z,32),"fold prior tag");
            flip(cfg.handsStill,false,"fold moving");
            a[fresh]=original;
        } else {
            const u32 original=a[fresh];
            a[fresh]=depth(3,5);
            check(invoke(),2,"fresh color supports silhouette");
            const float *dim=dark.data(),*uniform=hb.data();
            flip(B.c.p,dim,"held color contradicts fresh");
            flip(A.c.p,uniform,"indistinct backdrop");
            flip(A.c.p,dim,"fresh color opposes held");
            flip(a[fresh],0u,"no fresh depth");
            flip(a[fresh],depth(.90f,5),"near scene");
            flip(a[fresh],depth(3,16),"moving world");
            flip(a[fresh],depth(3,32),"hero mismatch");
            flip(a[fresh+w],depth(.14f,33),"foreground blocker");
            flip(b[prior-1],depth(.14f,1),"held blocker");
            flip(a[fresh-1],depth(z,48),"moving near support");
            flip(b[prior-w],depth(z,16),"moving old support");
            a[fresh]=original;
        }
        flip(target.x,target.x+.21f/width,"camera drift");
        flip(target.x,target.x-.19f/width,"registered target",4);
        flip(data[20],.0006f,"camera movement");
        flip(data[50],.45f,"body route");
        flip(data[75],0.f,"coverage off");
        flip(cfg.handsStill,false,"moving controllers");
        flip(g.mask,1u,"single controller");
        flip(g.a[hand][1],.0006f,"grip moved");
        flip(g.q[hand][2],.0011f,"grip turned");
        flip(pair.j[hand].h[1],-.120f,"wrist moved");
        flip(pair.j[hand].q[2],.0011f,"wrist turned");
        flip(pair.j[hand+4].h[1],.124f,"elbow moved");
        flip(pair.j[hand+4].q[2],.0011f,"elbow turned");
        flip(pair.tip[3],3.f,"wrong span");
        flip(pair.j[0].h[3],0.f,"missing clock");
        flip(pair.j[0].h[3],34.1f,"old input");
        flip(pair.j[1].h[3],1.f,"animated pose");
        flip(pair.j[3].f[3],0.f,"sheathed");
        flip(pair.j[3].q[0],.002f,"blade rotation");
        flip(pair.j[3].h[1],-.122f,"blade travel");
        for(int i:{0,1,4,5})flip(pair.j[i].f[3],0.f,"missing joint");
        for(auto flag:{afw_live::ThinWorld,afw_live::TransparentFresh,afw_live::WorldColorFootprint})
            flip(cfg.disabled,cfg.disabled|flag,"policy");
        flip(f.ok,false,"fresh miss");flip(old.ok,false,"held miss");
        flip(old.fg,false,"held world");
        flip(old.err,.21f,"held fit");flip(f.err,.21f,"fresh fit");
        flip(f.tz,.16f,"near fold");
        flip(f.tz,.3f,"mid depth");
        flip(location.x,.00001f,"edge");
        pair.j[3].f[0]=pair.j[3].h[0]=pair.tip[0]=.05f;
        pair.j[3].f[1]=pair.j[3].h[1]=0;
        check(invoke(),0,"blade exclusion");
    }
    std::printf("AFW still sleeve %u checks, %u failures\n",checks,failures);
    return failures!=0;
}

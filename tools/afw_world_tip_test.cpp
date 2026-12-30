// Exact same-eye held/world pixel and a fresh center farther away.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwseed;
int main(){
    int cases=0,fail=0;
    auto check=[&](bool ok,const char* msg){
        ++cases;
        if(!ok && ++fail<12)std::printf("failure %s\n",msg);
    };
    const auto mark=[](float z,unsigned flags){return (asU(.1f/z)&~63u)|flags;};
    for(int sign:{-1,1})for(int w:{180,900,1800,2696})for(float z:{4.10f,6.35f,12.1f,23.89f})
    for(float shift:{-.22f,.0f,.32f})for(float x:{.08f,.40f,.92f}){
        const int h=32;
        float data[88]{};
        for(int i=0;i<3;i++){
            float* d=data+20*i;
            d[3]=.1f;d[4]=d[9]=d[14]=1.f;
            d[16]=d[19]=-1;d[17]=d[18]=1;
        }
        data[0]=sign*.064f;
        data[60]=2696;data[61]=2880;data[75]=1;data[78]=2;
        K k{data};
        std::vector<u32> rawA(w*h,mark(z*1.2f,1)),rawB(w*h,mark(z,17));
        float dark[3]={.10f,.10f,.10f},bright[3]={.75f,.75f,.75f};
        Src A{{1,1,dark},{w,h,rawA.data()}},B{{1,1,bright},{w,h,rawB.data()}};
        SrcCam F{&A,CA_,w,h,.1f,true,.60f},H{&B,CB_,w,h,.1f,true,.60f};
        F.jitter={shift/w,shift/h};H.jitter={-shift/w,-shift/h};
        afw_surface::Pair p{};p.tip[3]=1;p.j[0].h[3]=14;
        SCfg cfg{};cfg.material=&p;cfg.handsStill=true;cfg.ownership=12;
        GripT g{};g.mask=3;H.g=&g;
        Cand fresh{},held{};held.ok=held.have=true;
        held.tz=held.sz=z;held.err=.05f;held.su={x,.5f};
        f2 target=held.su,found{};
        f3 col{};
        auto run=[&](){
            col={.75f,.75f,.75f};found={};
            return exposedTip(k,F,H,cfg,fresh,held,target,found,col);
        };
        check(run()==1.f,"supported world tip");
        check(fabsf(found.x-(x-data[0]/(2.f*z)))<.000002f && fabsf(found.y-.5f)<.000002f,"fresh ray");
        check(fabsf(col.x-.1f)<.000001f,"highlight replaced");
        const int a=F.dx(found.x)+w*F.dy(found.y);
        const int b=H.dx(held.su.x)+w*H.dy(held.su.y);
        auto test=[&](auto& item,auto value,bool allowed,const char* msg){
            auto saved=item;item=value;
            float result=run();check((result>0)==allowed,msg);
            if(!allowed)check(col.x==.75f && col.y==.75f && col.z==.75f,"untouched rejected tip");
            item=saved;
        };
        for(unsigned i=0;i<64;i++){
            test(rawA[a],mark(z*1.2f,i),i==1,"fresh tag");
            test(rawB[b],mark(z,i),i==17,"held tag");
        }
        test(rawA[a],mark(z*1.049f,1),false,"not revealed");
        test(rawA[a],mark(z*1.06f,1),true,"revealed");
        test(rawA[a],1u,false,"infinite sky");
        test(held.ok,false,false,"failed held");
        test(held.fg,true,false,"held foreground");
        test(fresh.ok,true,false,"valid fresh solution");
        test(fresh.fg,true,false,"fresh foreground");
        test(held.err,.101f,false,"held residual");
        test(held.sz,4.f,false,"too close");
        test(held.sz,24.f,false,"too far");
        test(p.tip[3],3.f,false,"dropped packet");
        test(p.j[0].h[3],0.f,false,"unknown age");
        test(p.j[0].h[3],24.f,true,"age ceiling");
        test(p.j[0].h[3],24.1f,false,"expired");
        test(cfg.handsStill,false,false,"hands moving");
        test(cfg.ownership,13u,false,"different owner set");
        test(g.mask,1u,false,"missing grip");
        test(p.j[1].h[3],1.f,false,"native pose");
        test(data[50],.42f,false,"tilted dispatch");
        test(target.x,x+.21f/2696,false,"target drift");
        test(target.y,.5f-.19f/2880,true,"target aligned");
        test(data[75],0.f,false,"no coverage");
        for(auto bit:{afw_live::ThinWorld,afw_live::TransparentFresh,afw_live::WorldColorFootprint})
            test(cfg.disabled,bit,false,"policy");
        for(int delta:{-10,0,10,12,20,28,90}){
            for(auto& channel:dark)channel=.75f-float(delta)/255.f;
            const float weight=run();
            const float expected=delta<=12?0.f:delta==20?.5f:1.f;
            check(fabsf(weight-expected)<.00002f,"continuous highlight weighting");
        }
    }
    std::printf("world tip %d checks %d failures\n",cases,fail);
    return fail!=0;
}

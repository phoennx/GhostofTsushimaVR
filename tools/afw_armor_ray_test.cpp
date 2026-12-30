// Check quiet chest pose correction and independently visible collar folds.
// Both paths must reject unmarked or covered surfaces, stale poses and arms.
#include "../mod/src/afwseed.h"
#include <cstdio>
#include <cstdlib>
using namespace afwref;
using namespace afwseed;
int main(){
    constexpr int W=512;
    constexpr float near=.1f, z=.15f, back=.17f;
    float constants[88]{};
    for(int i=0;i<3;++i) {
        float* p=constants+20*i;
        p[3]=near;p[4]=p[9]=p[14]=1;
        p[16]=p[19]=-1;p[17]=p[18]=1;
    }
    for(int i=60;i<68;++i)constants[i]=W;
    constants[70]=constants[75]=constants[78]=1;
    K k{constants};
    auto bits=[](float depth,unsigned tag=48u){return (asU(.1f/depth)&~63u)|tag;};
    std::vector<u32> da(W*W,bits(z)),db=da;
    Src a{{W,W,nullptr},{W,W,da.data()}},b{{W,W,nullptr},{W,W,db.data()}};
    SrcCam f{&a,CA_,W,W,near,true,.6f},h{&b,CB_,W,W,near,true,.6f};
    constexpr int center=(W/2)*W+W/2;
    int count=0;
    for(int eye:{-1,1})for(int hz:{60,72,80,90,120,144,165,240})for(int ticks:{1,2,3}){
        afw_surface::Pair pose{};
        for(int i:{0,1,2,4,5}) {
            auto& j=pose.j[i];
            j.q[3]=j.f[3]=1;
            j.f[0]=j.h[0]=(i%2?1:-1)*.4f;
            j.f[2]=j.h[2]=-z;
        }
        const float dt=ticks*1000.f/hz;
        auto& chest=pose.j[2];
        chest.f[0]=0;chest.f[1]=chest.h[1]=-.2f;
        chest.h[0]=eye*5e-5f*dt;
        pose.j[0].h[3]=dt;pose.tip[3]=float(ticks);
        const float u=.5f+chest.h[0]/(2*z);
        const int j=(W/2)*W+int(u*W);
        Cand A{};A.su={.5f,.5f};A.tz=A.sz=z;A.ok=A.fg=true;A.err=0;
        Cand B=A;
        auto test=[&](bool quiet,bool yes,float expected=.5f){
            ++count;
            f2 uv{};
            float weight=0;
            const bool valid=armorRay(k,f,h,pose,A.su,A,B,quiet,uv,weight);
            if(valid && weight!=1.f)std::exit(3);
            if(valid!=yes || (valid && (fabsf(uv.x-expected)>2e-5f || fabsf(uv.y-.5f)>2e-5f))){
                fprintf(stderr,"Case %d hz%d t%d quiet%d expect %d at %.6f got %d at %.6f %.6f\n",
                        count,hz,ticks,quiet,yes,expected,valid,uv.x,uv.y);
                std::exit(1);
            }
        };
        std::fill(db.begin(),db.end(),bits(z));
        auto veto=[&](bool quiet,int idx,float d){
            for(int arm:{0,1,4,5}){
                pose.j[arm].f[3]=0;test(quiet,false);pose.j[arm].f[3]=1;
                const float x=pose.j[arm].f[0];pose.j[arm].f[0]=.15f;test(quiet,false);pose.j[arm].f[0]=x;
            }
            pose.j[0].h[3]=51;test(quiet,false);pose.j[0].h[3]=dt;
            chest.q[0]=.00021f*dt;test(quiet,false);chest.q[0]=0;
            const float dx=chest.h[0];chest.h[0]=.00018f*dt;test(quiet,false);chest.h[0]=dx;
            chest.f[1]=.01f;test(quiet,false);chest.f[1]=-.2f;
            A.err=1;test(quiet,false);A.err=0;
            da[center]=bits(z,49u);test(quiet,false);da[center]=bits(z);
            for(int offset:{0,1,-1,W,-W}){
                for(unsigned code:{0u,16u,33u,49u}){db[idx+offset]=bits(d,code);test(quiet,false);}
                db[idx+offset]=bits(d+.025f);test(quiet,false);db[idx+offset]=bits(d);
            }
        };
        test(true,true,u);veto(true,j,z);
        // Two folds can land one or two millimeters apart. The corrected
        // UV moves continuously toward the previous point near that seam.
        B.sz=B.tz=z+.002f;
        const float ease=(1.f-7.f/27.f)*(.6f*.6f*(3.f-1.2f));
        const float eased=u+(.5f-u)*ease;
        test(true,true,eased);
        const int m=(W/2)*W+int(eased*W);
        if(std::abs(j-m)>1) {
            db[m]=bits(z,49u);test(true,false);
            db[m]=bits(z+.02f,48u);test(true,false);
            db[m]=bits(z,48u);
        }
        B.tz=B.sz=z;
        B.su.x+=.002f;test(true,false);B.su.x=.5f;
        B.fg=false;test(true,false);B.fg=true;
        pose.j[1].h[3]=1;test(true,false);pose.j[1].h[3]=0;
        chest.h[0]=0;test(true,false);
        test(false,false);
        std::fill(db.begin(),db.end(),bits(back));
        test(false,dt<=34);
        if(dt<=34){
            // Distinguish a small but measured separation of two native
            // armor folds from simple depth uncertainty or hand motion.
            pose.j[1].h[3]=1;
            const float close=z+.004f;
            std::fill(db.begin(),db.end(),bits(close,32u));
            test(false,false);
            da[center]=bits(z,32u);test(false,dt<=17);
            if(dt<=17) {
                for(unsigned tag:{32u,48u}){
                    for(int off:{0,-W,W,-1,1})db[center+off]=bits(close,tag);
                    test(false,true);
                    for(int off:{0,-W,W,-1,1}){
                        db[center+off]=bits(close,tag|1u);test(false,false);
                        db[center+off]=bits(close+.012f,tag);test(false,false);
                        db[center+off]=bits(close,tag);
                    }
                }
                // The shallow correction fades at the edge of the torso.
                float prior=1;
                for(int step=0;step<=80;step++){
                    chest.f[1]=chest.h[1]=-.27f-.0005f*step;
                    f2 uv;float weight;
                    if(!armorRay(k,f,h,pose,A.su,A,B,false,uv,weight))weight=0;
                    ++count;
                    if(weight>prior+1.e-5f || prior-weight>.04f)std::exit(6);
                    prior=weight;
                }
                if(prior!=0)std::exit(7);
                chest.f[1]=chest.h[1]=-.2f;
                GripT grip{};grip.mask=3;h.g=&grip;
                test(false,false);h.g=nullptr;
                pose.j[1].h[3]=0;test(false,false);pose.j[1].h[3]=1;
                constants[20]=eye*.0011f;test(false,false);constants[20]=0;
                chest.h[0]=eye*.00035f;test(false,false);chest.h[0]=0;
                for(float jitter:{-.49f,0.f,.49f}) {
                    h.jitter={jitter/W,-jitter/W};
                    const int mid=h.dx(.5f)+W*h.dy(.5f);
                    float previous=0;
                    for(int step=0;step<=100;step++) {
                        const float dz=(.005f*z+.0005f)*(1.8f+.015f*step);
                        for(int off:{0,-W,W,-1,1})db[mid+off]=bits(z+dz,32u);
                        f2 uv;float weight;
                        if(!armorRay(k,f,h,pose,A.su,A,B,false,uv,weight))weight=0;
                        ++count;
                        if(!(weight>=previous-1.e-5f && weight-previous<.03f && weight<=1.f))std::exit(4);
                        previous=weight;
                    }
                    if(previous!=1.f)std::exit(5);
                }
                h.jitter={};
            }
            pose.j[1].h[3]=0;da[center]=bits(z);
            std::fill(db.begin(),db.end(),bits(back));
            veto(false,center,back);
            da[center]=bits(.24f);test(false,false);da[center]=bits(z);
            constants[20]=.004f;test(false,false);constants[20]=0;
            std::fill(db.begin(),db.end(),bits(.23f));test(false,false);
            A.tz=A.sz=.205f;da[center]=bits(.205f);
            std::fill(db.begin(),db.end(),bits(.225f,32u));test(false,false);
            std::fill(db.begin(),db.end(),bits(.225f,48u));test(false,true);
            da[center]=bits(z);
        }
    }
    // Fractional coverage is decoded before interpolation. Both eyes
    // contribute evidence, only the original eye contributes color.
    for(int eye:{-1,1})for(int sign:{-1,1}) {
        auto check=[&](bool ok){
            if(!ok){fprintf(stderr,"Coverage case %d failed\n",count);std::exit(2);}
            ++count;
        };
        std::fill(da.begin(),da.end(),bits(z,48));
        std::fill(db.begin(),db.end(),bits(z,49));
        auto response=[&](float shift,float contrast=.4f) {
            const f3 src{.5f,.5f,.5f};
            const float x=.5f+sign*contrast;
            const f3 dst{x,x,x};
            const f3 v=armorColor(k,f,h,{.5f,.5f},{.5f,.5f},{.5f+eye*shift,.5f},src,dst);
            check(fabsf(v.x-v.y)<1.e-6f && fabsf(v.x-v.z)<1.e-6f);
            return sign*(v.x-.5f);
        };
        float prior=.4f;
        for(int i=0;i<=200;i++) {
            const float value=response(.00005f*i);
            check(value>=0 && value<=prior+1.e-6f && prior-value<.02f);
            prior=value;
        }
        check(prior<1.e-6f);
        const float covered=response(.004f);
        check(covered<=.0625f && covered>=.05f);
        check(fabsf(response(.001f)-.4f)<1.e-6f);
        // Both PQ routes use the same coverage limit in display space.
        // At .006 the distance support is 20/27 and the coverage risk is one.
        const float target=.5f+sign*(20.f/27.f)*.4f/sqrtf(1.f+256.f*.4f*.4f);
        check(fabsf(.5f+sign*response(.006f)-target)<1.e-5f);
        for(float white:{40.f,160.f,1000.f,-40.f,-160.f,-1000.f}){
            constants[7]=white;
            const float x=.5f+sign*.4f;
            const f3 src=decisionPack(k,{.5f,.5f,.5f}),dst=decisionPack(k,{x,x,x});
            auto pq=[&](float shift){
                return armorColor(k,f,h,{.5f,.5f},{.5f,.5f},{.5f+eye*shift,.5f},src,dst);
            };
            // Pure endpoints retain the original PQ signal exactly.
            const f3 a=pq(.001f),b=pq(.011f);
            check(a.x==dst.x && a.y==dst.y && a.z==dst.z);
            check(b.x==src.x && b.y==src.y && b.z==src.z);
            const f3 v=decision(k,pq(.006f));
            check(fabsf(v.x-target)<.0005f && fabsf(v.y-target)<.0005f && fabsf(v.z-target)<.0005f);
        }
        constants[7]=0;
        std::fill(db.begin(),db.end(),bits(z,48));
        const float clear=response(.004f);
        check(clear>.37f);
        for(auto* guide:{&da,&db}) {
            (*guide)[center]=bits(z,49);
            const float partial=response(.004f);
            check(fabsf(partial-(.25f*covered+.75f*clear))<1.e-5f);
            (*guide)[center]=bits(z,52);
            check(fabsf(response(.004f)-covered)<1.e-5f);
            (*guide)[center]=bits(z,48);
        }
    }
    printf("AFW armor ray %d checks passed\n",count);
}

// The camera and depth footprint must agree before carrying an untracked
// actor's light. Keep fresh geometry and color on any evidence of motion.
#include "../mod/src/afwseed.h"
#include "../mod/src/afw_nasal.h"
#include "../mod/src/afw_cache_inputs.h"
#include <cstdio>
#include <cstdlib>
using namespace afwref;
int main(){
    constexpr int W=32,center=16*W+16;
    float k[88]{};
    for(int c=0;c<3;c++){
        float* p=k+20*c;
        p[3]=.1f;p[4]=p[9]=p[14]=1;
        p[16]=p[19]=-1;p[17]=p[18]=1;
    }
    for(int i=60;i<68;i++)k[i]=W;
    k[70]=k[75]=k[78]=1;
    std::vector<float> fresh(W*W*3),held(W*W*3);
    for(int i=0;i<W*W;i++)fresh[i*3]=held[i*3+1]=1;
    auto depth=[](float z,u32 bits=32){return(asU(.1f/z)&~63u)|bits;};
    constexpr float z=11.f;
    std::vector<u32> da(W*W,depth(z)),db=da;
    Src a{{W,W,fresh.data()},{W,W,da.data()}},b{{W,W,held.data()},{W,W,db.data()}};
    afw_surface::Pair pose{};
    afwseed::SCfg cfg;cfg.heldMoveBit=true;cfg.material=&pose;
    int count=0;
    auto check=[&](bool test){
        ++count;
        if(!test) {
            std::fprintf(stderr,"Stationary actor case %d failed\n",count);
            std::exit(1);
        }
    };
    auto verify=[&](bool history,bool body=true){
        Out out;afwseed::SStats st{};
        afwseed::warpS(k,a,b,true,true,cfg,out,st);
        check(out.c[3*center+(history?1:0)]>.9f);
        if(body)check(out.src[center]==0 && fabsf(out.d[center]-asF(da[center]))<1.e-5f);
    };
    float& age=pose.j[0].h[3];
    age=15;verify(false); // Missing replay decision must fail closed.
    cfg.fixedActor=true;
    for(int hz:{60,72,80,90,120,144,165,240})for(int n:{1,2,3}){
        age=1000.f*n/hz;
        verify(age<=34);
    }
    age=0;verify(false);age=35;verify(false);age=15;
    pose.tip[3]=1;verify(false);pose.tip[3]=0;
    cfg.heldMoveBit=false;verify(false);cfg.heldMoveBit=true;
    k[78]=0;verify(false);k[78]=1;
    k[75]=0;verify(false);k[75]=1;
    cfg.disabled=afw_live::MovingWorld;verify(false);cfg.disabled=0;
    cfg.ownership=4;verify(false);cfg.ownership=0;
    for(int i=0;i<20;i++){
        k[20+i]+=.0001f;
        check(afw_surface::fixedView(k,age)==(i<16 && i%4==3));
        k[20+i]=k[40+i];
    }
    for(int i:{20,24,29,33,36}) {
        k[i]+=.0001f;verify(false);k[i]=k[i+20];
    }
    for(auto p:{da.data(),db.data()})for(int off:{-W,-1,0,1,W}){
        for(u32 bits:{48u,49u,33u}) {
            p[center+off]=depth(z,bits);
            verify(false);
            p[center+off]=depth(z);
        }
        if(!off && p==da.data())continue;
        p[center+off]=depth(z,0);
        verify(false);
        p[center+off]=depth(z+.2f);
        verify(false);
        p[center+off]=depth(z);
    }
    for(float v:{.2f,1.f,3.9f,4.1f,11.f,15.9f,16.1f,32.f}){
        std::fill(da.begin(),da.end(),depth(v));
        std::fill(db.begin(),db.end(),depth(v));
        verify(v>4.f&&v<16.f);
    }
    // Exercise the host's per-draw policy, including partial coverage,
    // mask specialization and both signed nasal scissor directions.
    struct Source {
        struct Camera {
            GvPose pose{};
            float fov[4]{-1,1,1,-1};
            float nearM=.1f;
            int dW=32,dH=32;
            bool moveBit=true,heroBit=true;
        } cam;
        bool coverBit=true;
    } A,B;
    struct Grips {
        afw_surface::Pair material{};
        unsigned mask=0;
        bool anchored=true;
    } g;
    g.material.j[0].h[3]=11;
    afw_live::Policy policy;
    auto eligible=[&](bool lean=true,bool transparency=true,bool motion=true) {
        return afw_surface::fixedActor(k,lean,policy,transparency,motion,g,A,B);
    };
    check(eligible());check(!eligible(false));check(!eligible(true,true,false));
    for(bool* bit:{&g.anchored,&A.cam.moveBit,&B.cam.moveBit,&A.cam.heroBit,&B.cam.heroBit}) {
        *bit=false;check(!eligible());*bit=true;
    }
    for(g.mask=1;g.mask<4;g.mask++)check(!eligible());
    g.mask=0;
    for(int flags=0;flags<16;flags++)for(int mode=0;mode<8;mode++) {
        A.coverBit=mode&2;B.coverBit=mode&4;
        policy.ownership=flags;
        const bool allow=(flags&8) && (!(mode&1)||A.coverBit==B.coverBit);
        check(eligible(true,mode&1)==allow);
        policy.disabled|=afw_live::MovingWorld;
        check(!eligible(true,mode&1));
        policy.disabled&=~afw_live::MovingWorld;
    }
    check(afw_live::useDefaultShader(policy.disabled,true,true,false));
    check(!afw_live::useDefaultShader(policy.disabled,false,true,false));
    check(!afw_live::useDefaultShader(policy.disabled,true,false,false));
    check(!afw_live::useDefaultShader(policy.disabled,true,true,true));
    check(!afw_live::useDefaultShader(policy.disabled|afw_live::MovingWorld,true,true,false));
    for(int sign:{-1,1}) {
        const int old=sign*20,expanded=old+4,reduced=old-4;
        check(afw::nasalCovers(old,old));
        check(afw::nasalCovers(0,old));
        check(!afw::nasalCovers(old,0));
        check(!afw::nasalCovers(old,-old));
        check(afw::nasalCovers(old,reduced));
        check(!afw::nasalCovers(old,expanded));
    }
    // Keep the head, eye and image fences fixed. Even a camera change
    // small enough to pass the stationary threshold invalidates the cache.
    auto inputs=[&]{
        afw_cache::Inputs keys;
        keys.camera(A.cam);keys.camera(B.cam);keys.add(A.coverBit);keys.add(B.coverBit);
        keys.add(g.anchored);keys.add(g.mask);keys.add(g.material);
        keys.add(policy.ownership);keys.add(policy.disabled);
        return keys;
    };
    const auto original=inputs();
    auto varies=[&](auto& field,auto value){
        const auto old=field;
        field=value;check(!inputs().same(original));
        field=old;check(inputs().same(original));
    };
    for(auto* s:{&A,&B}) {
        for(auto& v:s->cam.pose.p)varies(v,1.e-7f);
        for(auto& v:s->cam.pose.q)varies(v,1.e-6f);
        for(auto& v:s->cam.fov)varies(v,v+.0001f);
        varies(s->cam.moveBit,false);varies(s->cam.heroBit,false);
        varies(s->cam.nearM,.2f);varies(s->coverBit,false);
    }
    varies(g.anchored,false);varies(g.mask,3u);
    varies(g.material.j[0].h[3],35.f);varies(g.material.tip[3],1.f);
    varies(policy.ownership,7u);varies(policy.disabled,0u);
    for(float* value:{&g.material.j[0].h[3],&k[24],&k[40],&k[36]}) {
        const float prev=*value;
        *value=std::nanf("");check(!eligible());*value=prev;
    }
    check(eligible());
    std::printf("AFW stationary actor %d checks passed\n",count);
}

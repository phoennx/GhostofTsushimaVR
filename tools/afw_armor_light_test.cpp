// Carry a measured armor highlight on both eye histories. The native
// animation pose, correspondence and ownership have independent vetoes.
#include "../mod/src/afwseed.h"
#include <cstdio>
#include <cstdlib>
using namespace afwref;
int main(){
    constexpr int W=256;
    constexpr float z=.45f;
    float constants[88]{};
    for(int i=0;i<3;++i){
        float *p=constants+20*i;
        p[3]=.1f;p[4]=p[9]=p[14]=1.f;
        p[16]=p[19]=-1.f;p[17]=p[18]=1.f;
    }
    for(int i=60;i<68;++i)constants[i]=W;
    constants[70]=constants[75]=constants[78]=1;
    constants[50]=.8f;constants[49]=constants[54]=.6f;constants[53]=-.8f;
    K k{constants};
    auto depth=[](unsigned flags=48,float dist=z){return (asU(.1f/dist)&~63u)|flags;};
    std::vector<u32> da(W*W,depth()),db=da;
    Src a{{W,W,nullptr},{W,W,da.data()}},b{{W,W,nullptr},{W,W,db.data()}};
    afwseed::SrcCam f{&a,CA_,W,W,.1f,true,.6f},h{&b,CB_,W,W,.1f,true,.6f};
    afwseed::Cand c{};c.ok=c.fg=true;c.su={.5f,.5f};c.sz=z;c.err=0;
    int count=0;
    for(int side:{-1,1})for(int hz:{60,72,80,90,120,144,165,240})for(int ticks:{1,2,3}){
        afw_surface::Pair p{};
        for(int i:{0,1,2,4,5}){
            auto& j=p.j[i];j.f[3]=j.q[3]=1;
            j.f[0]=j.h[0]=(i%2==0?-.38f:.38f);
            j.f[2]=j.h[2]=-z;
        }
        const float dt=1000.f*ticks/hz;
        auto& chest=p.j[2];
        chest.f[0]=.04f;chest.f[1]=chest.h[1]=.25f;chest.f[2]=chest.h[2]=-z-.28f;
        const float shift=side*.00008f*dt;
        chest.h[0]=chest.f[0]+shift;
        p.j[1].h[3]=1;p.j[0].h[3]=dt;p.tip[3]=ticks;
        const float expected=.5f+shift/(2.f*z);
        const int mid=(W/2)*W+W/2,old=(W/2)*W+int(expected*W);
        auto check=[&](bool yes,float x=0,float expectedWeight=1){
            ++count;f2 uv{};float weight=0;
            const bool valid=afwseed::lighting(k,f,h,c,p,false,false,uv,weight);
            if(valid!=yes || (valid && (fabsf(uv.x-x)>1e-5f || fabsf(uv.y-.5f)>1e-5f || weight!=expectedWeight))){
                std::fprintf(stderr,"case %d got %d, u=%g w=%g expected %d u=%g w=%g\n",
                             count,int(valid),uv.x,weight,int(yes),x,expectedWeight);
                std::exit(1);
            }
        };
        check(true,expected);
        p.j[1].h[3]=0;check(false);p.j[1].h[3]=1;
        p.j[0].h[3]=51;check(false);p.j[0].h[3]=dt;
        chest.f[3]=0;check(false);chest.f[3]=1;
        for(int j:{0,1,4,5}){p.j[j].f[3]=0;check(false);p.j[j].f[3]=1;}
        chest.h[0]=chest.f[0]+.00036f*dt;check(false);chest.h[0]=chest.f[0]+shift;
        chest.q[1]=.00021f*dt;check(false);chest.q[1]=0;
        chest.f[1]=chest.h[1]=.43f;check(false);chest.f[1]=chest.h[1]=.25f;
        // Rotate about the point-to-chest axis. The expected UV stays
        // fixed while the shoulder and lower plate see different limits.
        auto plate=[&](float depthM,float drop,float turn,bool accept){
            c.sz=depthM;
            std::fill(da.begin(),da.end(),depth(48,depthM));db=da;
            chest.f[1]=chest.h[1]=drop;
            chest.f[2]=chest.h[2]=-depthM-.38f;
            const float s=turn*dt*side;
            const float f=s/sqrtf(.04f*.04f+drop*drop+.38f*.38f);
            chest.q[0]=-.04f*f;chest.q[1]=-drop*f;chest.q[2]=.38f*f;chest.q[3]=sqrtf(1.f-s*s);
            check(accept,.5f+shift/(2.f*depthM));
        };
        plate(.31f,.10f,.00009f,true);
        plate(.31f,.10f,.00011f,false);
        plate(.31f,.19f,.00015f,false);
        plate(.31f,.21f,.00015f,true);
        plate(.31f,.26f,.00019f,true);
        plate(.31f,.26f,.00021f,false);
        plate(.35f,.10f,.00015f,false);
        plate(.37f,.10f,.00015f,true);
        plate(.45f,.10f,.00015f,true);
        plate(.45f,.10f,.00021f,false);
        plate(z,.25f,0.f,true);
        chest.f[2]=chest.h[2]=-z-.28f;
        da[mid]=depth(49);check(false);da[mid]=depth();
        db[old]=depth(0);check(false);db[old]=depth();
        db[old]=depth(32);check(false);db[old]=depth();
        db[old+1]=depth(49);check(false);db[old+1]=depth();
        db[old+W]=depth(48,z-.035f);check(false);db[old+W]=depth();
        // Rasterization can miss the fresh point by a depth texel.
        // A stationary native surface needs a matching opaque center
        // and an unbroken footprint in the destination eye.
        std::fill(da.begin(),da.end(),depth(32));db=da;
        c.err=1.8f;check(true,.5f);
        c.err=2.21f;check(false);c.err=1.8f;
        db[mid]=depth(48);check(false);db[mid]=depth(32);
        db[mid+1]=depth(0);check(false);db[mid+1]=depth(32);
        db[mid+1]=depth(48);check(false);db[mid+1]=depth(32);
        db[mid+1]=depth(32,z-.035f);check(false);db[mid+1]=depth(32);
        p.j[1].h[3]=0;check(false);p.j[1].h[3]=1;
        da[mid]=depth(33);check(false);
        // The projected upper torso moves across a shallow depth slope.
        // Test timestamps independently of the number of elapsed frames.
        constexpr float nearZ=.25f;
        c.err=0;c.sz=nearZ;
        std::fill(da.begin(),da.end(),depth(48,nearZ));db=da;
        chest.f[0]=chest.f[1]=chest.h[1]=0;
        chest.f[2]=chest.h[2]=-nearZ;
        chest.h[0]=side*.015f;
        const float u=.5f+chest.h[0]/(2.f*nearZ);
        const int offset=(W/2)*W+int(u*W);
        db[offset]=depth(48,nearZ+.0004f);
        auto turn=[&](float t){chest.q[1]=side*t;chest.q[3]=sqrtf(1-t*t);};
        turn(std::min(.011f,.00065f*dt));check(true,u,.8f);
        turn(std::max(.0042f,std::min(.014f,.0009f*dt)));check(false);
        turn(0);db[offset]=depth(48,nearZ);
        c.err=.7f;check(true,u);
        c.err=.86f;check(false);c.err=.7f;
        db[offset+1]=depth(49,nearZ);check(false);db[offset+1]=depth(48,nearZ);
        p.j[1].h[3]=0;
        turn(.0009f*dt);check(false);turn(0);check(true,u);
        // A one-level coverage change is eligible only for small travel
        // and tight correspondence to the moving material.
        chest.h[0]=side*.003f;c.err=0;
        da[mid]=depth(49,nearZ);check(true,.5f+chest.h[0]/(2.f*nearZ),.8f);
        da[mid]=depth(50,nearZ);check(false);
        const float projected=.5f+chest.h[0]/(2.f*nearZ);
        da[mid]=depth(49,nearZ);c.err=.4f;check(true,projected,.8f);
        auto weight=[&](bool quiet=false){
            f2 uv{};float v=0;
            const bool valid=afwseed::lighting(k,f,h,c,p,quiet,false,uv,v);
            ++count;
            if(valid && (fabsf(uv.x-projected)>1.e-5f || fabsf(uv.y-.5f)>1.e-5f ||
                         !(v>0 && v<=.8f)))std::exit(2);
            return valid?v:0.f;
        };
        if(weight(true)!=0)std::exit(3);
        for(bool* marker:{&f.hero,&h.hero}){
            *marker=false;check(false);*marker=true;
        }
        for(int j:{0,1,2,4,5}){p.j[j].f[3]=0;check(false);p.j[j].f[3]=1;}
        p.j[0].h[3]=51;check(false);p.j[0].h[3]=dt;
        chest.h[0]=side*.0061f;check(false);chest.h[0]=side*.003f;
        turn(.008f);check(false);turn(0);
        // Skip an unreliable guide or a single depth discontinuity in
        // any direction, including one behind the apparent front layer.
        for(float jitter:{-.49f,.0f,.49f}) {
            f.jitter={jitter/W,jitter/W};
            h.jitter={-jitter/W,-jitter/W};
            const int fp=f.dy(.5f)*W+f.dx(.5f);
            const int hp=h.dy(.5f)*W+h.dx(projected);
            da[fp]=depth(49,nearZ);
            for(float scale:{1.f,1.5f,2.f}) {
                constants[60]=constants[61]=W*scale;
                c.err=1.3f*scale;check(true,projected,.8f);
                float previous=.8f;
                for(int step=0;step<=40;step++) {
                    c.err=(1.25f+.02f*step)*scale;
                    const float value=weight();
                    if(value>previous+1.e-5f || previous-value>.051f)std::exit(4);
                    previous=value;
                }
                if(previous>0)std::exit(5);
            }
            constants[60]=constants[61]=W;c.err=1.1f;
            for(int off:{0,1,-1,W,-W}) {
                for(unsigned code:{0u,16u,32u,47u,50u,63u}) {
                    db[hp+off]=depth(code,nearZ);check(false);
                }
                db[hp+off]=depth(49,nearZ);check(true,projected,.8f);
                for(int sign:{-1,1}) {
                    float previous=.8f;
                    const float tolerance=(.004f*nearZ+.0004f)*(off?1.5f:1.f);
                    for(int step=0;step<=60;step++) {
                        db[hp+off]=depth(48,nearZ+sign*tolerance*.02f*step);
                        const float value=weight();
                        if(value>previous+1.e-5f || previous-value>.06f)std::exit(6);
                        previous=value;
                    }
                    if(previous>0)std::exit(7);
                }
                db[hp+off]=depth(48,nearZ);
            }
            da[fp]=depth(48,nearZ);
        }
        f.jitter={};h.jitter={};
        c.err=0;c.sz=z;std::fill(da.begin(),da.end(),depth());db=da;
    }
    std::printf("AFW armor lighting %d checks passed\n",count);
}

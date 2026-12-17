#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;
using namespace afwseed;
// A character in front of a wall, with a second, farther wall off to one
// side. Projecting across the eyes reveals a strip behind the old silhouette.
// Without the local depth check the fill jumps all the way to the far wall.
static int corridor(int side,int flags) {
    constexpr int W=640,H=32;
    float k[88]{};
    for(int c=0;c<3;c++) {
        float* p=k+20*c;
        p[3]=.1f; p[4]=p[9]=p[14]=1;
        p[16]=-1; p[17]=p[18]=1; p[19]=-1;
    }
    k[0]=side*.064f;
    for(int i=60;i<68;i++) k[i]=i%2?H:W;
    k[70]=1; k[75]=1; k[78]=1;
    std::vector<u32> dep[2];
    std::vector<float> col[2];
    Src src[2];
    for(int j:{0,1}) {
        col[j].resize(W*H*3); dep[j].resize(W*H);
        for(int y=0;y<H;y++) for(int i=0;i<W;i++) {
            int x=side>0?i:W-1-i, index=x+W*y;
            // From [300,372) to [318,390) in the target eye. The fresh
            // source sees it at [298,370) because of stereo parallax.
            bool arm=i>=(j?300:298) && i<(j?372:370);
            bool wall=i>=220 && i<408;
            float z=arm?1.024f:wall?8.f:13.f;
            col[j][index*3+(arm?0:wall?2:1)]=1;
            dep[j][index]=(asU(.1f/z)&~63u)|(arm?16u:wall?flags:0u);
        }
        src[j]={{W,H,col[j].data()},{W,H,dep[j].data()}};
    }
    SCfg cfg;
    cfg.worldColorFootprint=true;
    cfg.heldMoveBit=true;
    Out current,control;
    SStats st;
    warpS(k,src[0],src[1],true,true,cfg,current,st);
    cfg.disabled|=afw_live::MovingWorld;
    warpS(k,src[0],src[1],true,true,cfg,control,st);
    int failed=0;
    for(int x=305;x<=309;x++) {
        int at=(side>0?x:W-1-x)+W*(H/2);
        if(flags<=1) {
            if(current.c[at*3+2]<.9f || std::abs(current.d[at]-.1f/8.f)>.0001f ||
               control.c[at*3+1]<.9f) ++failed;
        } else if(current.d[at]!=control.d[at]) ++failed;
        int visible=(side>0?x+27:W-1-x-27)+W*(H/2);
        if(current.c[visible*3]<.9f) ++failed;
    }
    if(failed) printf("moving occluder side=%d flags=%d failures=%d\n",side,flags,failed);
    return failed;
}

int main(){
    constexpr int W=640,H=64,Y=H/2;
    float k[88]{};
    for(int c=0;c<3;c++){
        float*p=k+20*c;
        p[3]=.1f;p[4]=p[9]=p[14]=1;
        p[16]=-1;p[17]=1;p[18]=1;p[19]=-1;
    }
    for(int i=60;i<68;i++)k[i]=i%2?H:W;
    k[70]=1;k[75]=1;
    int fail=0,count=0;
    for(int side:{1,-1})for(float jitter:{-.37f,0.f,.39f}) {
        k[40]=side*.064f;
        std::vector<float> colors(W*H*3,0);
        std::vector<u32> dep(W*H,asU(.1f/1)&~63u);
        Src a{{W,H,colors.data()},{W,H,dep.data()}};
        SrcCam F{&a,0,W,H,.1f,true,.6f};
        F.jitter.x=jitter/W;
        const K cam{k};f2 t{.5f,.5f};InverseRay ray(cam,0,t);
        int cx=F.dx(ray.uv(8.f).x);
        auto check=[&](float staleZ,int offset,float back,int flags,int expect){
            int idx=Y*W+cx+offset*side;
            dep[idx]=(asU(.1f/back)&~63u)|flags;
            f2 uv{};float z=-1;bool local=false;
            bool found=revealedWorld(cam,F,t,8,uv,z,staleZ,&local);
            dep[idx]=asU(.1f/1)&~63u;
            int outcome=!found?0:(local?2:1);
            count++;
            if(outcome!=expect || (found && (std::abs(z-back)>.005f || F.dx(uv.x)!=cx+offset*side))) {
                printf("case s=%.2f o=%d z=%.1f flags=%d expected %d got %d depth %.3f\n",
                     staleZ,offset,back,flags,expect,outcome,z);
                fail++;
            }
        };
        check(0,0,8,0,1);check(0,2,8,0,1);check(0,3,8,0,0);
        check(0,-5,8,1,0);check(1,0,8,0,1);check(1,-4,8,0,2);
        check(1,9,8,1,2);check(1,11,8,0,2);check(1,12,8,0,0);
        check(1,-6,8,2,0);check(1,-6,8,16,0);check(1,-6,8,32,0);
        check(1,4,6,0,0);check(1,4,10,0,0);check(5,5,8,0,0);
    }
    printf("AFW finite backing plane, masks, disparity, both eye directions and three phases: %d failures in %d checks\n",fail,count);
    for(int side:{-1,1}) for(int flags:{0,1,2,16,32}) fail+=corridor(side,flags);
    return fail!=0;
}

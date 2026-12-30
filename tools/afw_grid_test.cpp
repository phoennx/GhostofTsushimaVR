#include "afw_grid.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace {
using Pair=float[2][4];
using namespace afw_grid;
void lens(Pair &f, float outer=54.f,float inner=40.f) {
    f[0][0]=-outer*rad;f[1][1]=outer*rad;
    f[1][0]=-inner*rad;f[0][1]=inner*rad;
    f[0][2]=f[1][2]=44*rad;f[0][3]=f[1][3]=-54.3f*rad;
}
void add(const Pair &f,float margin,Pair &p) {
    for(int e=0;e<2;e++)for(int j=0;j<4;j++)
        p[e][j]=f[e][j]+((j==0||j==3)?-margin:margin)*rad;
}
void deny(const Pair &f,unsigned w=2696) {
    Pair p,prior;add(f,3,p);std::memcpy(prior,p,sizeof p);
    assert(!pack(f,p,w) && !std::memcmp(prior,p,sizeof p));
}
}
int main() {
    Pair f,g; lens(f);add(f,3,g);
    assert(pack(f,g,2696) && std::fabs(g[0][1]-50.75f*rad)<.000001f);
    assert(g[0][0]==-(54*rad+3*rad) && g[0][2]==(44*rad+3*rad));
    unsigned valid=0,detected=0,rays=0;
    for(unsigned width:{512,1024,1220,1440,1792,2274,2692,2696,2880,3200,4096,6144,8192})
    for(float margin:{0.f,1.f,2.f,3.f,5.f,8.f,12.f})
    for(float outer:{35.f,42.f,44.f,48.f,52.f,54.f,55.f,58.f,61.5f,65.f,70.f})
    for(float inner:{22.f,27.f,31.f,38.f,40.f,41.f,44.f,47.f,50.f,55.f,62.f}) {
        lens(f,outer,inner);add(f,margin,g);Pair prior;std::memcpy(prior,g,sizeof g);
        if(!pack(f,g,width)){
            assert(!std::memcmp(prior,g,sizeof g));++detected;continue;
        }
        assert(std::fabs(std::tan(g[0][0])+std::tan(g[1][1]))<.00001f);
        assert(g[0][1]==-g[1][0]);
        for(int eye=0;eye<2;eye++) {
            auto a=g[1-eye],b=g[eye];
            assert(match(a,b,eye,f[0],f[1]));
            assert(!match(b,a,eye,f[0],f[1]));
            assert(!match(a,b,2,f[0],f[1]));
            assert(!match(a,a,eye,f[0],f[1]));
            for(int j=0;j<4;j++) {
                assert(std::fabs(b[j])>=std::fabs(prior[eye][j]));
                if(j!=1-eye)assert(b[j]==prior[eye][j]);
                float other[4];std::memcpy(other,b,sizeof other);
                other[j]*=.999f;assert(!match(a,other,eye,f[0],f[1]));
            }
            float left=std::tan(b[0]),right=std::tan(b[1]),length=right-left;
            assert(std::fabs((right+left)/length)<=maxBias+.00001f);
            const float edge=std::tan(f[0][1]+8*rad);
            assert(width*(std::tan(g[0][1])-edge)/length>=72.99f);
            for(int col=0;col<19;col++) {
                const float x=(col+.5f)/19;
                const float tx=left+length*x;
                const float u=(tx-std::tan(a[0]))/(std::tan(a[1])-std::tan(a[0]));
                const float center=x+(left-std::tan(a[0]))/length;
                assert(std::fabs(u-center)<1e-6f);
                for(float z:{.10f,.18f,.26f,.465f,1.f,2.3f,130.f,500.f})
                for(float ipd:{.048f,.064f,.076f}) {
                    const float d=eye?ipd:-ipd;
                    const float ua=u+d/(length*z);
                    float check=((std::tan(a[0])+length*ua)*z-d)/z;
                    assert(std::fabs(check-tx)<.00001f);
                    ++rays;
                }
            }
            ++valid;
        }
    }
    assert(valid>2000 && detected>2000 && rays>1000000);
    lens(f);deny(f,0);deny(f,8193);
    lens(f,54,54);deny(f);
    lens(f);f[0][3]-=.01f;deny(f);
    lens(f);f[0][0]-=.01f;deny(f);
    lens(f);f[1][0]+=.01f;deny(f);
    for(int i=0;i<2;i++)for(int j=0;j<4;j++)for(float x:{0.f,NAN,INFINITY,-INFINITY}){
        lens(f);f[i][j]=x;deny(f);
    }
    float q[4]={0,0,0,1},r[4]={0,0,0,-1};
    assert(parallel(q,q) && parallel(q,r)); r[1]=.01f; assert(!parallel(q,r));
    r[1]=NAN;assert(!parallel(q,r));q[3]=0;assert(!parallel(q,q));
    std::printf("AFW target grid %u valid, %u original, %u depth rays\n",valid,detected,rays);
}

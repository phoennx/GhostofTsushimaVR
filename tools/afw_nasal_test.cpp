// Exercise R3's extra-column boundary without a device or runtime.
#include "../mod/src/afw_nasal.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
namespace {
constexpr float rad=.01745329252f;
int check(float yaw,float pitch,float roll,float dx,float dz,unsigned width,int eye) {
    GvPose a{},b{};
    a.q[3]=1;
    float grid[]={-57*rad,57*rad,47*rad,-58*rad};
    float active[]={-(eye?40:54)*rad,(eye?54:40)*rad,44*rad,-55*rad};
    float x=pitch*rad*.5f,y=yaw*rad*.5f,z=roll*rad*.5f;
    b.q[0]=cosf(y)*sinf(x)*cosf(z)+sinf(y)*cosf(x)*sinf(z);
    b.q[1]=sinf(y)*cosf(x)*cosf(z)-cosf(y)*sinf(x)*sinf(z);
    b.q[2]=cosf(y)*cosf(x)*sinf(z)-sinf(y)*sinf(x)*cosf(z);
    b.q[3]=cosf(y)*cosf(x)*cosf(z)+sinf(y)*sinf(x)*sinf(z);
    b.p[0]=dx; b.p[2]=dz;
    int edge=afw::nasalEdge(eye,width,grid,active,a,b,.1f);
    if(!edge)return 0;
    if((eye==1)!=(edge<0) || abs(edge)%32!=(eye?0:int(width%32)))return 1;
    float v[20];afw::putCam(v,b,active,.1f);
    for(float distance:{.1f,.2f,.5f,2.f,40.f,1.e6f})for(int y=0;y<=4;y++)for(int x=0;x<=4;x++) {
        float r[3],w[3];
        afw::ray(v,x*.25f,y*.25f,r);afw::rotR(v,r,w);
        if(w[2]>=0)return 1;
        const float t=-(distance+dz)/w[2],u=(dx+w[0]*t)/distance;
        float p=width*(u-tanf(grid[0]))/(tanf(grid[1])-tanf(grid[0]));
        if(eye==0?p>edge-7:p<-edge+7)return 1;
    }
    return 0;
}
}
int main() {
    GvPose a{};a.q[3]=1;
    float g[]={-57*rad,57*rad,47*rad,-58*rad};
    float x[]={-54*rad,40*rad,44*rad,-55*rad};
    int errors=0,tests=0;
    auto edge=[&](const GvPose&b){return afw::nasalEdge(0,2274,g,x,a,b,.1f);};
    errors+=edge(a)!=1986;
    for(int i:{-288,-64,0,1986,2210})for(int j:{-288,-64,0,1986,2210}){
        int joined=afw::nasalUnion(i,j);
        bool covers=true;
        for(int x=0;x<2274;x++) {
            auto high=[&](int e){return !e || (e<0 ? x>=-e : x<e);};
            covers &= !high(j)||high(i);
        }
        errors+=afw::nasalCovers(i,j)!=covers;
        if(i*j<=0){errors+=joined!=0;continue;}
        errors+=(joined!=i && joined!=j) || joined<i || joined<j;
    }
    errors+=afw::nasalEdge(1,2274,g,x,a,a,.1f)!=0;
    errors+=afw::nasalEdge(1,2274,g,g,a,a,.1f)!=0;
    errors+=afw::nasalEdge(0,0,g,x,a,a,.1f)!=0;
    errors+=afw::nasalEdge(0,2274,g,x,a,a,0)!=0;
    GvPose b=a;b.q[1]=std::numeric_limits<float>::quiet_NaN();errors+=!!edge(b);
    b=a;b.p[0]=std::numeric_limits<float>::quiet_NaN();errors+=!!edge(b);
    b=a;b.p[2]=.1f;errors+=!!edge(b);
    for(int eye:{0,1})for(unsigned w:{1537,2274,2692,4096})
       for(float y:{-15.f,-7.f,0.f,7.f,15.f})for(float p:{-6.f,0.f,6.f})
       for(float roll:{-20.f,0.f,20.f})for(float dx:{-.03f,0.f,.03f})
       for(float dz:{-.04f,0.f,.04f}) {
           errors+=check(y,p,roll,dx,dz,w,eye);++tests;
       }
    std::printf("AFW lens guard %d projections, %d failures\n",tests,errors);
    return errors?1:0;
}

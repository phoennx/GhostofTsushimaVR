// AFW visibility strips. Generate convex and concave synthetic masks, not headset profiles.
#include "../mod/src/afw_visibility.h"
#include <cassert>
#include <cstdio>
#include <limits>
struct V {float x,y;};
using namespace afw::visibility;
constexpr float rad=.01745329252f;
static int used=0,runs=0;
static unsigned long long points=0,rects=0,marginPoints=0;
// Independently rotate a visible ray through three degrees in 16 directions.
// Only check the portion inside the existing rectangular nasal guard.
static void checkMargin(const Bands& b,int nasal,int w,int h,const float *a,double sx,double sy){
    const double length=std::sqrt(1+sx*sx+sy*sy),base=std::sqrt(1+sx*sx);
    const double dx=sx/length,dy=sy/length,dz=-1./length,ux=1./base,uz=sx/base;
    const double vx=dy*uz,vy=dz*ux-dx*uz,vz=-dy*ux;
    const double tilt=3.*rad;
    for(int i=0;i<16;i++){
        const double angle=i*.392699081698724;
        const double p=std::cos(tilt),q=std::cos(angle)*std::sin(tilt),r=std::sin(angle)*std::sin(tilt);
        const double x=dx*p+ux*q+vx*r,y=dy*p+vy*r,z=dz*p+uz*q+vz*r;
        if(z>=0)continue;
        const double u=w*(x/-z-a[16])/(a[17]-a[16]),v=h*(y/-z-a[18])/(a[19]-a[18]);
        if(u<(nasal<0?-nasal:0)||u>=(nasal>0?nasal:w)||v<0||v>=h)continue;
        int j=0;while(b.y(j+1,h)<=v)++j;
        assert(b.left[j]<=u && u<b.right[j]);++marginPoints;
    }
}
static void check(int eye,float yaw,float pitch,float roll,float drift,int width,int height,float shape,bool log,bool requireGuard=false){
    V v[65]; uint32_t indices[64*3];
    GvPose d{},lens{}; d.q[3]=1;
    float x=pitch*rad*.5f,y=yaw*rad*.5f,z=roll*rad*.5f;
    lens.q[0]=cosf(y)*sinf(x)*cosf(z)+sinf(y)*cosf(x)*sinf(z);
    lens.q[1]=sinf(y)*cosf(x)*cosf(z)-cosf(y)*sinf(x)*sinf(z);
    lens.q[2]=cosf(y)*cosf(x)*sinf(z)-sinf(y)*sinf(x)*cosf(z);
    lens.q[3]=cosf(y)*cosf(x)*cosf(z)+sinf(y)*sinf(x)*sinf(z);
    lens.p[0]=drift;lens.p[1]=drift*.6f;lens.p[2]=drift*-.54f;
    const float grid[]={-57*rad,57*rad,47*rad,-58*rad};
    float fov[]={-(eye?40:54)*rad,(eye?54:40)*rad,44*rad,-55*rad};
    const float nearM=.05f;
    float k[20],a[20];afw::putCam(k,lens,fov,nearM);afw::putCam(a,d,grid,nearM);
    v[0]={(k[16]+k[17])*.5f,(k[18]+k[19])*.5f};
    for(unsigned i=0;i<64;i++){
        float t=i*2*3.14159265f/64;
        auto extent=[&](float q){return copysignf(powf(fabsf(q),2.f/fabsf(shape)),q);};
        float scale=shape<0 && (i%4)==2?.83f:1.f;
        v[1+i]={v[0].x+(k[17]-k[16])*.5f*extent(cosf(t))*scale,v[0].y+(k[18]-k[19])*.5f*extent(sinf(t))*scale};
        indices[i*3]=0;indices[i*3+1]=i+1;indices[i*3+2]=(i+1)%64+1;
    }
    Mask mask;
    assert(mask.build(v,65,indices,192));
    Frustum views[]={{fov,d},{fov,lens}};
    int nas=afw::nasalUnion(afw::nasalEdge(eye,width,grid,fov,d,lens,nearM),afw::nasalEdge(eye,width,grid,fov,d,d,nearM));
    Bands b=fit(mask,nas,width,height,grid,d,nearM,views,2);
    ++runs;
    if(log && shape==6.f && yaw==0)assert(!b.active);
    if(requireGuard || (log && shape==4.f && yaw==0))assert(b.active);
    if(!b.active){if(log)printf("shape %.2f yaw %.1f no extra cuts\n",shape,yaw);return;}
    ++used;
    for(int j=0;j<rows;j++){
        const int left=nas<0?-nas:0,right=nas>0?nas:width;
        assert(left<=b.left[j] && b.right[j]<=right);
        assert(b.left[j]-left+right-b.right[j]<=width/3);
    }
    int64_t area[2]={};
    struct Box{int x,y,r,t;};Box boxes[rows*3];int nb=0;
    for(int j=0;j<2;j++)b.draw(j,width,height,[&](int x,int y,int r,int t){
        assert(0<=x && x<r && r<=width && 0<=y && y<t && t<=height);
        for(int k=0;k<nb;k++){auto q=boxes[k];assert(q.r<=x||q.x>=r||q.t<=y||q.y>=t);}
        area[j]+=int64_t(r-x)*(t-y);boxes[nb++]={x,y,r,t};++rects;
    });
    assert(area[0]+area[1]==int64_t(width)*height);
    if(log && shape==4.f && yaw==0){
        const auto extra=area[1]-int64_t(width-nas)*height;
        assert(extra*20>int64_t(width)*height);
    }
    assert(!b.covers({}) && b.covers(b) && Bands{}.covers(b));
    auto more=b;more.left[0]--;assert(!b.covers(more) && more.covers(b));
    if(log)printf("shape %.2f yaw %.1f draws %d skip %.2f%% plus %.2f%%\n",
        shape,yaw,nb,100.*(nas>0?width-nas:-nas)/width,100.*area[1]/width/height-100.*(nas>0?width-nas:-nas)/width);
    for(auto &view:views){
        afw::putCam(k,view.lens,fov,nearM);
        for(auto p:v)for(float u:{.05f,.056f,.095f,.32f,1.f,22.f,1.e6f}) {
            float q[]={p.x,p.y,-1},r[3];afw::rotR(k,q,r);
            float depth=(-u-k[2])/r[2];
            if(!(depth>0))continue;
            float x=width*((k[0]+depth*r[0])/u-a[16])/(a[17]-a[16]);
            float y=height*((k[1]+depth*r[1])/u-a[18])/(a[19]-a[18]);
            if(requireGuard || width==2696 || width==643)
                checkMargin(b,nas,width,height,a,(k[0]+depth*r[0])/u,(k[1]+depth*r[1])/u);
            if(x<0||x>=width||y<0||y>=height)continue;
            int j=0;while(b.y(j+1,height)<=y)j++;
            assert(b.left[j]<=x && x<b.right[j]);++points;
        }
    }
    assert(!fit(mask,0,width,height,grid,d,nearM,views,1).active);
    assert(!fit(mask,nas,width,height,grid,d,0,views,2).active);
    auto invalid=views[1];invalid.lens.q[1]=5;
    assert(!fit(mask,nas,width,height,grid,d,nearM,&invalid,1).active);
    invalid=views[1];invalid.lens.p[1]=std::numeric_limits<float>::quiet_NaN();
    assert(!fit(mask,nas,width,height,grid,d,nearM,&invalid,1).active);
    fov[3]=-57.99f*rad;mask.ymin=-.5f;
    assert(!fit(mask,nas,width,height,grid,d,nearM,views,1).active);
    assert(!mask.build(v,65,indices,0));assert(!mask.build(v,65,indices,191));
    indices[3]=65;assert(!mask.build(v,65,indices,192));indices[3]=0;
    v[0].x=std::numeric_limits<float>::infinity();assert(!mask.build(v,65,indices,192));
}
int main(){
    // At 10 mm translation the bottom strip needs the wider near-plane
    // angular margin. Its three-degree projection reaches column 24.
    check(0,1,2,.2f,-.010f,2701,2971,1.8f,false,true);
    for(float shape:{1.8f,2.f,2.3f,2.7f,2.9f,3.f,3.4f,4.f,6.f,-2.75f})
        for(float yaw:{0.f,1.f,3.f,5.f})check(0,yaw,0,0,0,2696,2880,shape,true);
    for(int e:{0,1})for(int w:{643,1024,2064,2274,2696,3200,4096})for(float ratio:{.83f,1.1f,1.5f})
    for(float shape:{1.8f,2.0f,2.75f,4.f,-2.75f})for(float yaw:{-11.f,-3.f,0.f,1.f,5.f})for(float dx:{-.004f,0.f,.0015f})
    for(float p:{-.5f,0.f,2.f})check(e,yaw,p,yaw*.2f,dx,w,int(w*ratio),shape,false);
    printf("PASS AFW mask. %d/%d guarded frames, %llu projected vertices, %llu half-open rectangles\n",used,runs,points,rects);
    printf("Three-degree angular margin covered %llu rays\n",marginPoints);
    assert(marginPoints>1000000);
    assert(used>500 && points>250000);
}

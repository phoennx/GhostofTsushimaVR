#pragma once
#include "afw_nasal.h"
#include <algorithm>
#include <cstdint>

namespace afw::visibility {
// The ordinary inner guard remains authoritative. Only the expensive
// synthetic-eye resolve may use the additional corner cuts. The border
// shader still fills every color and depth sample, including the corners.
constexpr int rows=12;
struct Bands {
    int left[rows]{}, right[rows]{};
    bool active=false;
    bool covers(const Bands &request) const {
        if(!active)return true;
        if(!request.active)return false;
        for(int j=0;j<rows;j++)
            if(left[j]>request.left[j] || right[j]<request.right[j])return false;
        return true;
    }
    int y(int j,int height) const { return (j*height/rows)&~(j<rows?15:0); }
    // Combine adjacent equal strips, issue full draws first, then one PSO
    // switch for the non-visible left and right complements.
    template<class F> void draw(bool border,int width,int height,F rect) const {
        for(int side=0;side<=(border?1:0);++side)
            for(int j=0,end;j<rows;j=end){
                auto lo=[&](int i){return !border?left[i]:side?right[i]:0;};
                auto hi=[&](int i){return !border?right[i]:side?width:left[i];};
                const int x0=lo(j),x1=hi(j);
                for(end=j+1;end<rows && lo(end)==x0 && hi(end)==x1;++end){}
                if(x1>x0)rect(x0,y(j,height),x1,y(end,height));
            }
    }
};
struct Plane { float x,y,h; };
// A compact conservative outer hull, built only on session/mask changes.
// Each plane is a support line in tangent space. The intersection necessarily
// contains the original triangles even for nonconvex, asymmetric or canted eyes.
struct Mask {
    static constexpr int axes=16;
    Plane planes[axes]{};
    float xmin=0,xmax=0,ymin=0,ymax=0;
    bool valid=false;
    template<class V> bool build(const V *v,unsigned n,const uint32_t *index,unsigned ni) {
        *this=Mask{};
        if(!v || !index || n<3 || n>4096 || ni<3 || ni>24576 || ni%3)return false;
        for(unsigned i=0;i<ni;i++)if(index[i]>=n)return false;
        for(unsigned i=0;i<n;i++){
            float x=v[i].x,y=v[i].y;
            if(!(std::fabs(x)<6 && std::fabs(y)<6))return false;
            xmin=std::min(x,xmin); xmax=std::max(x,xmax);
            ymin=std::min(y,ymin); ymax=std::max(y,ymax);
        }
        // Reject flat or degenerate meshes even if unused vertices have
        // enlarged the bounds. Do not rely on a particular winding.
        float area=0;
        for(unsigned i=0;i<ni;i+=3){
            const auto a=v[index[i]], b=v[index[i+1]], c=v[index[i+2]];
            area+=std::fabs((b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x));
        }
        if(!(area>1.10f*(xmax-xmin)*(ymax-ymin)))return false;
        for(unsigned j=0;j<axes;j++){
            float x=std::cos(j*.3926990817f),y=std::sin(j*.3926990817f),h=0;
            for(unsigned i=0;i<n;i++)h=std::max(h,x*v[i].x+y*v[i].y);
            // Only oblique planes. Never cut the main field of view.
            if(!(h>.35f && h<6.f))return false;
            planes[j]={x,y,h};
        }
        return valid=true;
    }
};
struct Frustum { const float *fov; GvPose lens; };
static Bands fit(const Mask &mask,int nasal,int w,int h,const float *grid,
                 const GvPose &display,float nearM,const Frustum *views,int n) {
    Bands b;
    if(!mask.valid || nasal < -16384 || !nasal || w<640 || w>16384 || h<640 || h>16384 || !grid || !views ||
       n<1 || n>2 || !(nearM>.01f && nearM<=1.f))return b;
    const int l=nasal<0?-nasal:0, r=nasal>0?nasal:w;
    if(l<0 || r>w || r-l<w*3/4)return b;
    float a[20];putCam(a,display,grid,nearM);
    for(int k=0;k<4;k++){
        const float sign=k==0||k==3?-1.f:1.f;
        if(!(grid[k]*sign>.2f && grid[k]*sign<1.45f))return b;
    }
    for(int j=0;j<rows;j++){b.left[j]=r; b.right[j]=l;}
    Bands cone=b;
    for(int q=0;q<n;q++){
        const auto &view=views[q];
        // Existing guard validation also checks poses, angular coverage,
        // near and infinity bounds, and the direction of predicted motion.
        if(!view.fov || !nasalCovers(nasal,nasalEdge(nasal<0,w,grid,view.fov,display,view.lens,nearM)))return {};
        float lens[20];putCam(lens,view.lens,view.fov,nearM);
        // Missing/partial/normalised [0,1] or mismatched lens geometry
        // cannot be used. Restore the ordinary rectangular border instead.
        if(!(mask.xmin<=lens[16]*.90f && mask.xmax>=lens[17]*.90f &&
             mask.ymin<=lens[19]*.90f && mask.ymax>=lens[18]*.90f))return {};
        const float offset[3]={a[0]-lens[0],a[1]-lens[1],a[2]-lens[2]};
        float low[rows],hi[rows],coneLow[rows],coneHigh[rows];
        for(int j=0;j<rows;j++){
            low[j]=coneLow[j]=float(l); hi[j]=coneHigh[j]=float(r);
        }
        const float mx=std::max(-a[16],a[17]),my=std::max(-a[19],a[18]);
        // Extra three degrees outside each view, including all corners.
        const float slack=.05234f*std::sqrt(1.f+mx*mx+my*my);
        for(const auto& p:mask.planes){
            if(std::fabs(p.x)<.20f || std::fabs(p.y)<.20f)continue;
            float normal[3]={p.x,p.y,p.h},world[3],v[3];
            rotR(lens,normal,world);rotT(a,world,v);
            if(std::fabs(v[0])<.05f)continue;
            // A destination ray at z satisfies
            //   v.x*x + v.y*y - v.z <= -dot(world, offset)/z.
            // Take the looser bound over nearM..infinity and both vertical
            // endpoints of the entire strip. Never rely on a mid-row sample.
            const float dot=world[0]*offset[0]+world[1]*offset[1]+world[2]*offset[2];
            if(!(std::fabs(dot)<2))return {};
            const float limit=v[2]+std::max(0.f,-dot/nearM);
            float c=limit+slack*std::sqrt(1+p.h*p.h);
            float scale=w/((a[17]-a[16])*v[0]);
            float x0=scale*(c-a[16]*v[0]-a[18]*v[1]);
            float step=-scale*(a[19]-a[18])*v[1]/h;
            if(!(std::fabs(x0)<1e8f && std::fabs(step)<1e6f))return {};
            for(int j=0;j<rows;j++){
                float x=x0+step*b.y(j+int(v[0]*step>0),h);
                if(v[0]>0)hi[j]=std::min(hi[j],x); else low[j]=std::max(low[j],x);
            }
            // Keep the whole-grid test above for admission. Within an admitted
            // strip, the three-degree margin needs only the local ray length.
            // For u = sign(v.x)*x, a ray in the expanded half-space satisfies
            // k*u - t <= s*sqrt(1+u*u+y*y). Use the larger plane norm including
            // the near translation and round sin(3 degrees) outwards.
            const float k=std::fabs(v[0]);
            const float s=.05236f*std::sqrt(std::max(1+p.h*p.h,k*k+v[1]*v[1]+limit*limit));
            const float den=k*k-s*s;
            if(!(den>.001f))continue;
            const float pixels=w/(a[17]-a[16]);
            auto bound=[&](int j){
                const float y=a[18]+(a[19]-a[18])/h*b.y(j,h);
                const float t=limit-y*v[1];
                // The upper root is affine plus a norm, hence convex in y.
                // Both endpoints together bound every ray in the strip.
                const float u=(k*t+s*std::sqrt(t*t+den*(1.f+y*y)))/den;
                return pixels*((v[0]>0?u:-u)-a[16]);
            };
            float prev=bound(0);
            for(int j=0;j<rows;j++){
                const float x=bound(j+1);
                if(std::fabs(x)<1e8f && std::fabs(prev)<1e8f){
                    if(v[0]>0)coneHigh[j]=std::min(coneHigh[j],std::max(x,prev));
                    else coneLow[j]=std::max(coneLow[j],std::min(x,prev));
                }
                prev=x;
            }
        }
        for(int j=0;j<rows;j++){
            if(!(hi[j]>low[j] && hi[j]>w*.55f && low[j]<w*.45f))return {};
            b.left[j]=std::min(b.left[j],std::max(l,(int(low[j])-8)&~15));
            b.right[j]=std::max(b.right[j],std::min(r,(int(hi[j])+24)&~15));
            cone.left[j]=std::min(cone.left[j],std::max(l,(int(std::min(coneLow[j],w*.45f))-8)&~15));
            cone.right[j]=std::max(cone.right[j],std::min(r,(int(std::max(coneHigh[j],w*.55f))+24)&~15));
        }
    }
    int64_t saved=0;
    for(int j=0;j<rows;j++){
        int cut=r-l-b.right[j]+b.left[j];
        if(cut<0 || cut>w/3)return {};
        saved+=int64_t(cut)*(b.y(j+1,h)-b.y(j,h));
    }
    // Do not add draw calls for negligible extra coverage.
    b.active=saved*40>=int64_t(w)*h;
    // Only refine existing visible-mesh draws. Keep the same per-strip cap
    // and retain the union of both display and render-lead predictions.
    if(b.active)for(int j=0;j<rows;j++){
        const int cut=r-l-b.right[j]+b.left[j];
        const int room=(w/3-cut)&~15;
        int left=std::max(0,cone.left[j]-b.left[j]);
        int right=std::max(0,b.right[j]-cone.right[j]);
        if(left+right>room){
            left=std::min(left,std::max(room-right,(room/2)&~15));
            right=std::min(right,room-left);
        }
        // A larger translation can also require more retained area than
        // the grid-wide estimate. Always cover the entire local cone.
        b.left[j]=std::min(b.left[j]+left,cone.left[j]);
        b.right[j]=std::max(b.right[j]-right,cone.right[j]);
    }
    return b;
}
}

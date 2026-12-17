#pragma once
#include "contact_geometry.h"
#include <memory>
#include <vector>

// Contact-point motion measured between OWNED physics snapshots. Geometry and
// camera poses are not advanced here. The finite difference uses the same point
// on the collider in both samples, so a rotating surface has a different speed
// at its rim than at its centre. Missing continuity is unknown, not zero speed.
namespace contact_motion {
using namespace contact_geometry;
struct Frame { V origin{},axis[3]{{1,0,0},{0,1,0},{0,0,1}}; };
// Move the old sample into the current capsule's frame. This cancels shared
// locomotion before testing a weapon against its owner's arm: otherwise the
// previous sword position can start INSIDE the arm that just moved past it.
// Endpoints are owned, time-matched body samples, never extrapolated velocity.
inline bool capsulePoint(V oldA,V oldB,V nowA,V nowB,V point,V &out,bool articulated=false){
    V oldAxis,nowAxis;
    const float oldLength=length(sub(oldB,oldA)),nowLength=length(sub(nowB,nowA));
    if(!finite(point)||!normal(sub(oldB,oldA),oldAxis)||!normal(sub(nowB,nowA),nowAxis)||
       (!articulated && fabsf(oldLength-nowLength)>std::max(oldLength,nowLength)*.001f))return false;
    const V offset=sub(point,mul(add(oldA,oldB),.5f));
    const float cosine=std::clamp(dot(oldAxis,nowAxis),-1.f,1.f);V rotated;
    if(cosine<-.9999f){
        V axis;const V reference=fabsf(oldAxis.z)<.9f?V{0,0,1}:V{0,1,0};
        if(!normal(cross(oldAxis,reference),axis))return false;
        rotated=sub(mul(axis,2*dot(axis,offset)),offset);
    }else{
        const V axis=cross(oldAxis,nowAxis);
        rotated=add(offset,add(cross(axis,offset),mul(cross(axis,cross(axis,offset)),1/(1+cosine))));
    }
    if(articulated){
        // Only the part between joint centres stretches. Beyond either cap,
        // attach to that cap instead of scaling distance out into the world.
        const float axial=std::clamp(dot(offset,oldAxis)/oldLength,-.5f,.5f);
        rotated=add(rotated,mul(nowAxis,axial*(nowLength-oldLength)));
    }
    out=add(mul(add(nowA,nowB),.5f),rotated);return finite(out);
}
// Isolate crossings of a low-degree polynomial on [0,1]. Between adjacent
// derivative roots it is monotone. Also consider the extrema themselves so
// tangencies survive. Bounds are relative to the polynomial's own units.
inline unsigned crossings(const double* c,unsigned degree,double* times){
    double scale=0;for(unsigned i=0;i<=degree;++i)scale+=std::fabs(c[i]);
    const double tolerance=scale*1e-13;
    while(degree && std::fabs(c[degree])<=tolerance)--degree;
    if(!degree)return 0;
    if(degree==1){const double t=-c[0]/c[1];if(t<0||t>1)return 0;times[0]=t;return 1;}
    // In [0,1], each non-constant term is between 0 and its
    // coefficient. No root (including tangencies) if that whole interval
    // excludes zero by more than both the polynomial and rounding tolerances.
    double loBound=c[0],hiBound=c[0];
    for(unsigned i=1;i<=degree;++i) {
        loBound+=std::min(0.,c[i]);hiBound+=std::max(0.,c[i]);
    }
    if(loBound>4*tolerance || hiBound<-4*tolerance)return 0;
    double d[4],cuts[5]{};
    for(unsigned i=1;i<=degree;++i)d[i-1]=double(i)*c[i];
    const unsigned end=1+crossings(d,degree-1,cuts+1);cuts[end]=1;
    const auto evaluate=[&](double t){
        double y=c[degree];for(unsigned i=degree;i;--i)y=y*t+c[i-1];return y;
    };
    unsigned count=0;
    const auto addRoot=[&](double t){
        if(count<degree && (!count||t-times[count-1]>1e-9))times[count++]=t;
    };
    double lo=0,fl=evaluate(lo);
    if(std::fabs(fl)<=tolerance)addRoot(lo);
    for(unsigned i=1;i<=end;++i){
        const double hi=cuts[i],fh=evaluate(hi);
        if((fl<-tolerance && fh>tolerance)||(fl>tolerance && fh<-tolerance)){
            double left=lo,right=hi;
            for(unsigned j=0;j<27;++j){
                const double mid=(left+right)*.5;
                if((evaluate(mid)<0)==(fl<0))left=mid;else right=mid;
            }
            addRoot((left+right)*.5);
        }
        if(std::fabs(fh)<=tolerance)addRoot(hi);
        lo=hi;fl=fh;
    }
    return count;
}

// A tracked point and the two joints each move linearly between their known
// poses. Test the two moving caps and the actual swept barrel. Transforming
// the point into the final joint frame can create or miss mid-step contacts.
inline Status articulatedCapsule(V from,V to,float pointRadius,V oldA,V oldB,V newA,V newB,
                                float surfaceRadius,Touch &out){
    out={};
    const V a0=sub(oldA,from),b0=sub(oldB,from),a1=sub(newA,to),b1=sub(newB,to);
    const V da=sub(a1,a0),db=sub(b1,b0),axis=sub(b0,a0),turn=sub(db,da);
    if(!finite(a0)||!finite(b0)||!finite(a1)||!finite(b1)||!std::isfinite(surfaceRadius)||
       surfaceRadius<0||!std::isfinite(pointRadius)||pointRadius<=0)return Status::Invalid;
    const double radius=double(surfaceRadius)+pointRadius,r2=radius*radius;
    const V middle=closestSegment({},add(a0,mul(da,.5f)),add(b0,mul(db,.5f)));
    const double bound=radius+.5*std::sqrt(std::max(preciseDot(da,da),preciseDot(db,db)));
    if(preciseDot(middle,middle)>bound*bound)return Status::Miss;

    const V start=closestSegment({},a0,b0);
    float time=0;
    if(preciseDot(start,start)>r2){
        time=2;
        for(const auto &cap:{std::pair<V,V>{a0,da},{b0,db}}){
            float t;
            if(root(preciseDot(cap.second,cap.second),preciseDot(cap.first,cap.second),
                    preciseDot(cap.first,cap.first)-r2,t))time=std::min(time,t);
        }
        // |A(t) x axis(t)|² - radius² |axis(t)|² = 0, with A relative to the point.
        // The cross product has three coefficients and therefore squares to a quartic.
        const V x0=cross(a0,axis),x1=add(cross(a0,turn),cross(da,axis)),x2=cross(da,turn);
        const double c[]={preciseDot(x0,x0)-r2*preciseDot(axis,axis),
            2*(preciseDot(x0,x1)-r2*preciseDot(axis,turn)),
            preciseDot(x1,x1)+2*preciseDot(x0,x2)-r2*preciseDot(turn,turn),
            2*preciseDot(x1,x2),preciseDot(x2,x2)};
        double times[4];const unsigned count=crossings(c,4,times);
        for(unsigned i=0;i<count && times[i]<time;++i){
            const float t=float(times[i]);const V strip=add(axis,mul(turn,t));
            const double span=preciseDot(strip,strip),axial=-preciseDot(add(a0,mul(da,t)),strip);
            if(span>1e-12 && axial>=0 && axial<=span){time=t;break;}
        }
        if(time>1)return Status::Miss;
    }
    const V a=add(a0,mul(da,time)),b=add(b0,mul(db,time));
    const V nearest=closestSegment({},a,b);
    V n;
    if(!normal(mul(nearest,-1),n)){
        // If the point starts on the centre line, its preceding relative
        // direction gives a side. A stationary coincidence remains ambiguous.
        const V span=sub(b,a);const double s2=preciseDot(span,span);
        const float u=s2>1e-12?float(std::clamp(-preciseDot(a,span)/s2,0.,1.)):0.f;
        if(!normal(add(da,mul(turn,u)),n))return Status::Invalid;
    }
    // Consumers form a correction plane on the FINAL surface. Transfer the
    // contacting material point, preserving its position around the capsule.
    const V contact=add(nearest,mul(n,surfaceRadius));
    V finalPoint;
    if(!capsulePoint(a,b,a1,b1,contact,finalPoint,true))return Status::Invalid;
    const V finalAxisPoint=closestSegment(finalPoint,a1,b1);
    if(surfaceRadius>0 && !normal(sub(finalPoint,finalAxisPoint),n))return Status::Invalid;
    out={time,add(to,finalPoint),n};return Status::Hit;
}

// Continuous sweep between two measured weapon sections. Work relative to the
// moving fingertip so a translating blade does not create apparent motion.
inline Status movingPanel(V from,V to,float pointRadius,V oldA,V oldB,V oldWidth,
                          V newA,V newB,V newWidth,float skin,Touch &touch){
    const V da=sub(newA,oldA),db=sub(newB,oldB);
    if(da.x==db.x&&da.y==db.y&&da.z==db.z&&
       oldWidth.x==newWidth.x&&oldWidth.y==newWidth.y&&oldWidth.z==newWidth.z)
        return roundedPanel(add(from,da),to,pointRadius,newA,newB,newWidth,skin,touch);
    const bool round=preciseDot(oldWidth,oldWidth)<1e-12&&preciseDot(newWidth,newWidth)<1e-12;
    if(round)return articulatedCapsule(from,to,pointRadius,oldA,oldB,newA,newB,skin,touch);
    const V start=sub(oldA,from),end=sub(newA,to),oldAxis=sub(oldB,oldA),newAxis=sub(newB,newA);
    const V vA=sub(end,start),vAxis=sub(newAxis,oldAxis),vWidth=sub(newWidth,oldWidth);
    const float radius=pointRadius+skin;
    if(!finite(start)||!finite(end)||!finite(oldAxis)||!finite(newAxis)||!finite(oldWidth)||!finite(newWidth)||
       !(pointRadius>0)||!(skin>=0)||!std::isfinite(radius))return Status::Invalid;
    struct Witness { V closestOffset{};float along=0,rail=0; };
    const auto witness=[&](float t){
        const V a=add(start,mul(vA,t)),axis=add(oldAxis,mul(vAxis,t)),width=add(oldWidth,mul(vWidth,t));
        const double xx=preciseDot(axis,axis),yy=preciseDot(width,width),xy=preciseDot(axis,width);
        const double xa=-preciseDot(a,axis),ya=-preciseDot(a,width),det=xx*yy-xy*xy;
        Witness best{a};
        if(det>1e-12*xx*yy&&det>0){
            const float u=float((xa*yy-ya*xy)/det),v=float((ya*xx-xa*xy)/det);
            if(u>=0&&u<=1&&v>=-1&&v<=1)return Witness{add(a,add(mul(axis,u),mul(width,v))),u,v};
        }
        double distance=preciseDot(a,a);
        const auto visit=[&](float u,float v){
            const V p=add(a,add(mul(axis,u),mul(width,v)));const double squared=preciseDot(p,p);
            if(squared<distance){best={p,u,v};distance=squared;}
        };
        for(float v:{-1.f,1.f})visit(xx>0?float(std::clamp((xa-v*xy)/xx,0.,1.)):0.f,v);
        for(float u:{0.f,1.f})visit(u,yy>0?float(std::clamp((ya-u*xy)/yy,-1.,1.)):0.f);
        return best;
    };
    const auto atContact=[&](float t,const Witness &w){
        const V axis=add(oldAxis,mul(vAxis,t)),width=add(oldWidth,mul(vWidth,t));
        V x{},y{},fx{},fy{},n{};
        if(!normal(axis,x)||!normal(newAxis,fx)||!normal(sub(width,mul(x,dot(width,x))),y)||
           !normal(sub(newWidth,mul(fx,dot(newWidth,fx))),fy))return Status::Invalid;
        if(!normal(mul(w.closestOffset,-1),n)){
            const V rel=add(vA,add(mul(vAxis,w.along),mul(vWidth,w.rail)));
            n=cross(x,y);if(dot(n,rel)<0)n=mul(n,-1);
        }
        const V finalNormal=add(mul(fx,dot(n,x)),add(mul(fy,dot(n,y)),mul(cross(fx,fy),dot(n,cross(x,y)))));
        const V material=add(newA,add(mul(newAxis,w.along),mul(newWidth,w.rail)));
        touch={t,add(material,mul(finalNormal,skin)),finalNormal};return Status::Hit;
    };
    // Every point of the moving panel is a convex combination of its four
    // vertices. Their maximum closing speed along the closest separating
    // axis gives a safe time advance, including oblique edges and grazing.
    float t=0;
    for(unsigned step=0;step<32;++step){
        const Witness w=witness(t);const float dist=length(w.closestOffset);
        if(dist<=radius+.000005f)return atContact(t,w);
        const V n=mul(w.closestOffset,-1.f/dist);
        const float closing=dot(vA,n)+std::max(0.f,dot(vAxis,n))+std::fabs(dot(vWidth,n));
        if(closing<=0||dist-radius>closing*(1.f-t)+.000001f)return Status::Miss;
        t=std::min(1.f,t+(dist-radius)/closing);
    }
    // A glancing contact can converge slowly. On each remaining time
    // interval a midpoint separating axis excludes its entire swept hull
    // when both endpoint projections clear the radius. Resolve uncertain
    // intervals to 10 micrometres of geometry travel.
    const float speed=length(vA)+length(vAxis)+length(vWidth);
    struct Interval{float from,to;};Interval pending[32]={{t,1.f}};unsigned count=1;
    while(count){
        const auto interval=pending[--count];const float mid=(interval.from+interval.to)*.5f;
        const Witness w=witness(mid);const float dist=length(w.closestOffset),half=(interval.to-interval.from)*.5f;
        if(dist>radius){
            const V n=mul(w.closestOffset,-1.f/dist);
            const float v=dot(vA,n),a=dot(vAxis,n),r=std::fabs(dot(vWidth,n));
            const float bound=std::max(std::fabs(v),std::fabs(v+a))+r;
            if(dist-radius>bound*half+.000001f)continue;
        }
        if(speed*(interval.to-interval.from)<.00001f||mid==interval.from||mid==interval.to)
            return atContact(mid,w);
        if(count+2>32)return Status::Invalid;
        pending[count++]={mid,interval.to};pending[count++]={interval.from,mid};
    }
    return Status::Miss;
}

struct Sample {
    bool known=false;
    V atOrigin{},gradient[3]{},origin{};
    bool awaitingSecondSample=false;
    // Exact displacement observed between two identical, rigid native shapes.
    V translation{};
    bool translates=false;
    // A terrain query recrops nearby cells as the hands move. Only identical
    // material triangles seen in consecutive snapshots have measured zero motion.
    std::shared_ptr<const std::vector<unsigned char>> stationaryFaces;
    static Sample firstObservation(){Sample out;out.awaitingSecondSample=true;return out;}
    static Sample stationary(){Sample out;out.known=true;return out;}
    bool velocity(V point,V &out,unsigned face=~0u)const{
        out={};if(!finite(point))return false;
        if(!known)return stationaryFaces&&face<stationaryFaces->size()&&(*stationaryFaces)[face];
        const V local=sub(point,origin);
        out=add(atOrigin,add(add(mul(gradient[0],local.x),mul(gradient[1],local.y)),mul(gradient[2],local.z)));
        if(!finite(out)||length(out)>40.f){out={};return false;}
        return true;
    }
};
inline Sample between(const Frame &previous,const Frame &current,uint64_t elapsed){
    if(elapsed<1000000ull||elapsed>100000000ull||!finite(previous.origin)||!finite(current.origin))return contact_motion::Sample();
    for(unsigned i=0;i<3;++i)if(!finite(previous.axis[i])||!finite(current.axis[i]))return contact_motion::Sample();
    const double determinant=preciseDot(current.axis[0],cross(current.axis[1],current.axis[2]));
    const double oldDet=preciseDot(previous.axis[0],cross(previous.axis[1],previous.axis[2]));
    if(!std::isfinite(determinant)||!std::isfinite(oldDet)||std::fabs(determinant)<1e-10||determinant*oldDet<=0)return contact_motion::Sample();
    // A resized/deformed collider is not rigid-body motion. In particular, a
    // reused slot after a rig/weapon change must not manufacture a hard bump.
    for(unsigned i=0;i<3;++i)for(unsigned j=i;j<3;++j){
        const double a=preciseDot(previous.axis[i],previous.axis[j]);
        const double b=preciseDot(current.axis[i],current.axis[j]);
        const double scale=std::sqrt(preciseDot(current.axis[i],current.axis[i])*preciseDot(current.axis[j],current.axis[j]));
        if(!std::isfinite(scale)||scale<1e-10||std::fabs(a-b)>scale*.001)return contact_motion::Sample();
    }
    const V reciprocal[3]={mul(cross(current.axis[1],current.axis[2]),float(1/determinant)),
        mul(cross(current.axis[2],current.axis[0]),float(1/determinant)),
        mul(cross(current.axis[0],current.axis[1]),float(1/determinant))};
    const float invTime=float(1e9/double(elapsed));
    Sample result;result.origin=current.origin;result.atOrigin=mul(sub(current.origin,previous.origin),invTime);
    if(!finite(result.atOrigin)||length(result.atOrigin)>40.f)return contact_motion::Sample();
    for(unsigned axis=0;axis<3;++axis){
        V direction{};direction[axis]=1;
        const V oldDirection=add(add(mul(previous.axis[0],reciprocal[0][axis]),
            mul(previous.axis[1],reciprocal[1][axis])),mul(previous.axis[2],reciprocal[2][axis]));
        result.gradient[axis]=mul(sub(direction,oldDirection),invTime);
        if(!finite(result.gradient[axis]))return contact_motion::Sample();
    }
    result.known=true;
    const V move=sub(current.origin,previous.origin);
    if(dot(move,move)>1e-10f && dot(move,move)<=.45f*.45f){
        bool unchanged=true;
        for(unsigned i=0;i<3;++i){
            const V delta=sub(current.axis[i],previous.axis[i]);
            unchanged&=dot(delta,delta)<=1e-12f*dot(current.axis[i],current.axis[i]);
        }
        if(unchanged){result.translation=move;result.translates=true;}
    }
    return result;
}
}

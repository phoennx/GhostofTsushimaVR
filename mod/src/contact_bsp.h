#pragma once
#include "contact_geometry.h"
#include <limits>

// The native solid tree uses six-byte {plane, negative, positive} nodes.
// Negative missing children are solid; positive missing children are empty.
// The zero-radius traversal is a segment/solid test. A nonzero radius gives a
// CONSERVATIVE volume candidate: offset halfspaces include sharp outer corners.
// Its output must be refined against actual faces/edges before tactile feedback.
// Keeping this distinction explicit prevents a broad-phase candidate becoming a
// fabricated impact. No native calls, allocations, or writes are made here.
namespace contact_bsp {
using namespace contact_geometry;
struct Node { uint16_t plane;int16_t negative,positive; };
static_assert(sizeof(Node)==6);
struct Plane { V normal{};float distance=0; };
using Read=bool (*)(void*,int,Node&,Plane&); // returns a normalized WORLD plane
struct Interval {
    float enter=0,leave=1;V normal{};float distance=0;bool entered=false;unsigned sourcePlane=~0u;
};
inline bool clip(Interval &i,V from,V to,const Plane &p,float radius,bool negative,unsigned sourcePlane=~0u){
    const V n=negative?p.normal:mul(p.normal,-1);
    // Keep the small skin radius when expanding a plane far from the origin.
    const float boundary=negative?p.distance:-p.distance;
    const double d=double(boundary)+double(radius);
    const double a=double(n.x)*from.x+double(n.y)*from.y+double(n.z)*from.z-d;
    const double b=double(n.x)*to.x+double(n.y)*to.y+double(n.z)*to.z-d;
    if(a>0&&b>0)return false;
    if(a<=0&&b<=0)return true;
    const float t=float(a/(a-b));
    if(a>0){if(t>=i.enter){i.enter=t;i.normal=n;i.distance=boundary;i.entered=true;i.sourcePlane=sourcePlane;}}
    else i.leave=std::min(i.leave,t);
    return i.enter<=i.leave;
}
struct Result { bool touching=false,startsInside=false;Touch touch{};unsigned visited=0; };
enum class ResultCode { Ok,Invalid,Limit };
inline ResultCode candidate(Read read,void *context,int root,V from,V to,float radius,Result &out){
    out={};
    if(!read||root<0||root>32767||!finite(from)||!finite(to)||!std::isfinite(radius)||radius<0)return ResultCode::Invalid;
    // A clipped palm tests every sampled point against this tree, sometimes
    // repeatedly at exactly the same location. A strict point has exactly
    // one child until it lies on a split. Preserve the two-child traversal
    // for coplanar points, including the original depth and malformed guards.
    if(radius==0 && from.x==to.x && from.y==to.y && from.z==to.z){
        int index=root;
        for(unsigned depth=0;depth<127;++depth){
            Node node{};Plane plane{};
            if(!read(context,index,node,plane)||!unit(plane.normal)||!std::isfinite(plane.distance)||
               node.negative==index||node.positive==index)return ResultCode::Invalid;
            const double side=preciseDot(plane.normal,from)-plane.distance;
            if(!side)break;
            index=side<0?node.negative:node.positive;
            if(index<0) {
                out.visited=depth+1;
                if(side<0){out.touching=out.startsInside=true;out.touch={0,{},{}};}
                return ResultCode::Ok;
            }
        }
    }
    struct Work {int index;bool solid;unsigned depth;Interval interval;};
    Work stack[128];unsigned count=1,visited=0;stack[0]={root,false,0,{}};
    Result result{};
    while(count){
        const Work w=stack[--count];
        if(result.touching && w.interval.enter>result.touch.fraction)continue;
        if(w.index<0){
            if(!w.solid)continue;
            if(!w.interval.entered){result.startsInside=true;result.touching=true;result.touch={0,{},{}};break;}
            if(!result.touching||w.interval.enter<result.touch.fraction){
                const auto center=add(from,mul(sub(to,from),w.interval.enter));
                result.touching=true;result.touch={w.interval.enter,sub(center,mul(w.interval.normal,radius)),w.interval.normal,~0u,w.interval.sourcePlane};
            }
            continue;
        }
        if(++visited>4096||w.depth>=127||count+2>128)return ResultCode::Limit;
        Node node{};Plane plane{};
        if(!read(context,w.index,node,plane)||!unit(plane.normal)||!std::isfinite(plane.distance)||
           node.negative==w.index||node.positive==w.index)return ResultCode::Invalid;
        // Stack order near first is an optimization only. Both halfspaces are
        // evaluated; radius overlaps the split plane instead of shrinking solids.
        Work negative{node.negative,true,w.depth+1,w.interval},positive{node.positive,false,w.depth+1,w.interval};
        const bool neg=clip(negative.interval,from,to,plane,radius,true,node.plane);
        const bool pos=clip(positive.interval,from,to,plane,radius,false,node.plane);
        if(neg&&pos){
            if(negative.interval.enter<=positive.interval.enter){stack[count++]=positive;stack[count++]=negative;}
            else {stack[count++]=negative;stack[count++]=positive;}
        }else if(neg)stack[count++]=negative;else if(pos)stack[count++]=positive;
    }
    result.visited=visited;out=result;return ResultCode::Ok;
}
// A filled BSP leaf is a convex intersection of oriented halfspaces. Only
// visit leaves crossed by the expanded sweep, then intersect the sphere with
// their finite faces and edges. Capsule end caps cover the real vertices too.
// All feature calculations are relative to the cast start in metres.
struct SurfaceCast {
    struct Side { V normal; double distance; unsigned source; };
    static constexpr unsigned depthLimit=128, featureBudget=65536;
    Read read; void *data; V from,to,motion; float radius;
    Side path[depthLimit];
    unsigned visited=0,work=0;
    Touch best{};
    double nearestAtStart=0;
    bool found=false;
    static constexpr double tolerance=.000001;

    void offer(Touch t,unsigned source){
        const double distance=t.fraction==0?preciseDot(t.point,t.point):0;
        if(found && (t.fraction>best.fraction || (t.fraction==best.fraction && distance>=nearestAtStart)))return;
        best=t;
        best.sourcePlane=source;
        nearestAtStart=distance;
        found=true;
    }
    bool face(unsigned i,unsigned count){
        const auto &s=path[i];
        const double start=-s.distance, speed=preciseDot(motion,s.normal);
        double t=0;
        if(start>radius){
            if(speed>=0)return true;
            t=(radius-start)/speed;
            if(t>1||(found&&t>best.fraction))return true;
        }else if(start<0)return true;
        const V point=sub(mul(motion,float(t)),mul(s.normal,float(start+t*speed)));
        for(unsigned k=0;k<count;++k){
            if(++work>featureBudget)return false;
            if(k!=i&&preciseDot(path[k].normal,point)>path[k].distance+tolerance)return true;
        }
        offer({float(t),point,s.normal},s.source);
        return true;
    }
    bool edge(unsigned i,unsigned j,unsigned count){
        const auto &a=path[i],&b=path[j];
        V axis=cross(a.normal,b.normal);
        const double axisLength=std::sqrt(preciseDot(axis,axis));
        if(axisLength<1e-8)return true;
        axis=mul(axis,float(1/axisLength));
        const V origin=add(mul(cross(b.normal,axis),float(a.distance/axisLength)),
                           mul(cross(axis,a.normal),float(b.distance/axisLength)));
        // Any true closest point is within a radius of the projected segment.
        // This finite interval is outside either possible end cap until it is
        // clipped by a real plane of the solid.
        const double start=-preciseDot(origin,axis),end=start+preciseDot(motion,axis);
        const double margin=radius+.001;
        double lo=std::min(start,end)-margin,hi=std::max(start,end)+margin;
        for(unsigned k=0;k<count;++k){
            if(++work>featureBudget)return false;
            if(k==i||k==j)continue;
            const auto &cut=path[k];
            const double speed=preciseDot(cut.normal,axis),gap=cut.distance-preciseDot(cut.normal,origin);
            if(std::fabs(speed)<1e-10){
                if(gap < -tolerance)return true;
                continue;
            }
            if(speed>0)hi=std::min(hi,gap/speed);
            else lo=std::max(lo,gap/speed);
            if(lo>hi+tolerance)return true;
        }
        if(lo>hi)lo=hi;
        Touch t{};
        const auto status=capsule({},motion,radius,add(origin,mul(axis,float(lo))),
                                 add(origin,mul(axis,float(hi))),0,t);
        if(status==Status::Hit)offer(t,dot(t.normal,a.normal)>=dot(t.normal,b.normal)?a.source:b.source);
        return status!=Status::Invalid;
    }
    bool separatedCell(unsigned count,const Interval &interval)const{
        // A nonnegative sum of a convex cell's halfspaces still contains
        // the whole cell. Its support plane can clear a rounded corner in
        // one pass even when no individual bevel plane can clear the sphere.
        double nx=0,ny=0,nz=0,atEntry=0,atExit=0;
        for(unsigned i=0;i<count;++i){
            const auto &side=path[i];
            const double speed=preciseDot(motion,side.normal);
            const double a=speed*interval.enter-side.distance,b=speed*interval.leave-side.distance;
            const double weight=std::min(a,b);
            if(weight<=0)continue;
            nx+=weight*side.normal.x;ny+=weight*side.normal.y;nz+=weight*side.normal.z;
            atEntry+=weight*a;atExit+=weight*b;
        }
        const double distance=std::min(atEntry,atExit);
        const double guardedRadius=radius+tolerance;
        return distance>0 && distance*distance>guardedRadius*guardedRadius*(nx*nx+ny*ny+nz*nz);
    }
    bool cell(unsigned count,const Interval &interval){
        if(count>=12){
            if(count>featureBudget-work)return false;
            work+=count;
            if(separatedCell(count,interval))return true;
        }
        unsigned nearby[depthLimit],nearbyCount=0;
        for(unsigned i=0;i<count;++i){
            if(++work>featureBudget)return false;
            const auto &side=path[i];
            const double speed=preciseDot(motion,side.normal);
            const double a=speed*interval.enter-side.distance,b=speed*interval.leave-side.distance;
            if(std::min(a,b)>radius+tolerance || std::max(a,b)<-radius-tolerance)continue;
            if(!face(i,count))return false;
            for(unsigned j=0;j<nearbyCount;++j)if(!edge(i,nearby[j],count))return false;
            nearby[nearbyCount++]=i;
        }
        return true;
    }
    bool walk(int index,bool solid,unsigned depth,const Interval &interval){
        if(found&&interval.enter>best.fraction+tolerance)return true;
        if(index<0)return !solid||cell(depth,interval);
        if(depth>=depthLimit||++visited>4096)return false;
        Node node{};Plane p{};
        if(!read(data,index,node,p)||!unit(p.normal)||!std::isfinite(p.distance)||
           node.negative==index||node.positive==index)return false;
        const double local=p.distance-preciseDot(p.normal,from);
        Interval neg=interval,pos=interval;
        const bool useNeg=clip(neg,from,to,p,radius,true),usePos=clip(pos,from,to,p,radius,false);
        const auto visit=[&](bool negative){
            path[depth]=negative?Side{p.normal,local,node.plane}:Side{mul(p.normal,-1),-local,node.plane};
            return walk(negative?node.negative:node.positive,negative,depth+1,negative?neg:pos);
        };
        if(!useNeg)return !usePos||visit(false);
        if(!usePos)return visit(true);
        const bool negativeFirst=neg.enter<=pos.enter;
        return visit(negativeFirst)&&visit(!negativeFirst);
    }
};

// Exact flat contacts are the common case. Arcs around edges and vertices
// require a finite-feature sweep when the inflated plane has no actual face.
inline Status surfaceSweep(Read read,void *data,int root,V from,V to,float radius,Touch &hit){
    Result candidateHit{};
    if(candidate(read,data,root,from,to,radius,candidateHit)!=ResultCode::Ok)return Status::Invalid;
    if(!candidateHit.touching)return Status::Miss;
    if(radius==0){
        if(candidateHit.startsInside)return Status::Invalid;
        hit=candidateHit.touch;
        return Status::Hit;
    }
    const auto ray=[&](V a,V b,Result &r){return candidate(read,data,root,a,b,0,r)==ResultCode::Ok;};
    if(!candidateHit.startsInside && unit(candidateHit.touch.normal)){
        const Touch &t=candidateHit.touch;
        const V offset=mul(t.normal,.0003f);
        Result face;
        // Stacked bevels can sit within this short ray with nearly identical
        // normals. Only the same boundary at the claimed point certifies the
        // conservative first time. A neighbouring face needs full refinement.
        const float coordinate=std::max({1.f,std::fabs(t.point.x),std::fabs(t.point.y),std::fabs(t.point.z)});
        const float precision=std::max(.000001f,2*std::numeric_limits<float>::epsilon()*coordinate);
        if(ray(add(t.point,offset),sub(t.point,offset),face)&&!face.startsInside&&face.touching&&
           face.touch.sourcePlane==t.sourcePlane&&dot(face.touch.normal,t.normal)>.99999f&&
           length(sub(face.touch.point,t.point))<=precision){hit=t;return Status::Hit;}
    }
    SurfaceCast cast{read,data,from,to,sub(to,from),radius,{}};
    if(!cast.walk(root,false,0,{}))return Status::Invalid;
    if(!cast.found)return Status::Miss;
    hit=cast.best;hit.point=add(from,hit.point);return Status::Hit;
}

}

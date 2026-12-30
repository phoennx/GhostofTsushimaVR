#pragma once
#include "contact_solid_mesh.h"
#include <vector>
#include <numeric>

// Immutable per-scene collision acceleration. Build when verified geometry is
// acquired/changes; queries allocate nothing and test only nearby leaf triangles.
namespace contact_mesh {
using namespace contact_geometry;
using Triangle=contact_solid_mesh::Triangle;
struct Bounds {V minimum{},maximum{};};
inline V min(V a,V b){return {std::min(a.x,b.x),std::min(a.y,b.y),std::min(a.z,b.z)};}
inline V max(V a,V b){return {std::max(a.x,b.x),std::max(a.y,b.y),std::max(a.z,b.z)};}
inline Bounds merge(Bounds a,Bounds b){return {min(a.minimum,b.minimum),max(a.maximum,b.maximum)};}
inline Bounds bounds(const Triangle &t){return {min(min(t.a,t.b),t.c),max(max(t.a,t.b),t.c)};}
inline float axis(V v,unsigned i){return i==0?v.x:i==1?v.y:v.z;}
inline bool intersects(Bounds b,V from,V to,float radius,float last,float &first){
    double enter=0,leave=last;
    for(unsigned i=0;i<3;++i){
        const double x=axis(from,i),d=double(axis(to,i))-x;
        const double low=double(axis(b.minimum,i))-radius,high=double(axis(b.maximum,i))+radius;
        if(std::fabs(d)<1e-15){if(x<low||x>high)return false;continue;}
        double a=(low-x)/d,z=(high-x)/d;if(a>z)std::swap(a,z);
        enter=std::max(enter,a);leave=std::min(leave,z);if(enter>leave)return false;
    }
    first=float(enter);return true;
}
struct Stats {unsigned nodes=0,triangles=0;};
class Mesh {
    struct Node {Bounds box;unsigned first=0,count=0,left=0,right=0;};
    std::vector<Triangle> triangles;
    std::vector<unsigned> order;
    std::vector<Node> tree;
    bool onePlane=false;
    V planeNormal{};
    unsigned branch(unsigned first,unsigned count){
        const unsigned at=unsigned(tree.size());tree.push_back({});Bounds b=bounds(triangles[order[first]]);
        Bounds centers{mul(add(b.minimum,b.maximum),.5f),mul(add(b.minimum,b.maximum),.5f)};
        for(unsigned i=1;i<count;++i){const auto tb=bounds(triangles[order[first+i]]);b=merge(b,tb);
            const V c=mul(add(tb.minimum,tb.maximum),.5f);centers=merge(centers,{c,c});}
        tree[at].box=b;tree[at].first=first;tree[at].count=count;
        if(count<=8)return at;
        const V extent=sub(centers.maximum,centers.minimum);unsigned split=extent.y>extent.x?1:0;if(extent.z>axis(extent,split))split=2;
        const unsigned half=count/2;
        std::nth_element(order.begin()+first,order.begin()+first+half,order.begin()+first+count,[&](unsigned a,unsigned z){
            const auto ab=bounds(triangles[a]),zb=bounds(triangles[z]);
            const float ac=axis(ab.minimum,split)+axis(ab.maximum,split),zc=axis(zb.minimum,split)+axis(zb.maximum,split);
            return ac==zc?a<z:ac<zc;
        });
        const auto left=branch(first,half),right=branch(first+half,count-half);
        tree[at].left=left;tree[at].right=right;tree[at].count=0;return at;
    }
public:
    // A joined hilt can arrive after the player's previous arm touched the mesh.
    // For each nearby triangle prove the real covering sphere remains clear, or
    // approaches the exterior no further than it did at that exact source point.
    bool leavesArmSkin(const Sweep &path,float oldSkin,float newSkin,float curve,Touch& limit,float& support)const{
        if(tree.empty()||!(oldSkin>0&&newSkin>0&&curve>=0)||!finite(path.from)||!finite(path.to))return false;
        limit={};support=0;
        const V step=sub(path.to,path.from);
        unsigned stack[64]{},size=1;
        while(size){
            const auto &node=tree[stack[--size]];float first=0;
            if(!intersects(node.box,path.from,path.to,path.radius,1,first))continue;
            if(!node.count){
                if(size+2>64)return false;
                stack[size++]=node.left;stack[size++]=node.right;continue;
            }
            for(unsigned i=0;i<node.count;++i){
                const auto &f=triangles[order[node.first+i]];Touch hit{};
                if(!intersects(bounds(f),path.from,path.to,path.radius,1,first))continue;
                const auto status=triangle(path.from,path.to,path.radius,f.a,f.b,f.c,hit);
                if(status==Status::Miss)continue;
                if(status!=Status::Hit)return false;
                const V radius=sub(path.from,closestTriangle(path.from,f.a,f.b,f.c));
                V outward{},face{};
                if(!normal(radius,outward)||!normal(cross(sub(f.b,f.a),sub(f.c,f.a)),face))return false;
                // The closest-point normal supports the whole convex triangle.
                // Curvature deviates from the joint chord by at most curve*t*(1-t).
                // Hence clearance at t is >= before+t*(advance-growth-curve).
                const double before=preciseDot(radius,outward)-oldSkin;
                const double slope=preciseDot(step,outward)+oldSkin-newSkin-curve;
                if(before>.000002&&before+std::min(0.,slope)>.000002)continue;
                
                if(before>0||preciseDot(radius,face)<0||slope<.000002){
                    // Pass back the facet that actually prevented separation. A
                    // nearer triangle already being left cannot drive this elbow.
                    if(before<=0&&preciseDot(radius,face)>=0){
                        limit={0,sub(path.from,radius),outward,order[node.first+i]};
                        support=float(newSkin+before+curve)-path.radius;
                    }else limit=hit;
                    return false;
                }
            }
        }
        return true;
    }

    size_t ownedBytes()const{
        return triangles.capacity()*sizeof(Triangle)+order.capacity()*sizeof(unsigned)+tree.capacity()*sizeof(Node);
    }
    bool planar()const{return onePlane;}
    bool supportsPlaneNormal(V n)const{return onePlane&&std::fabs(dot(n,planeNormal))>.99999f;}
    // Only nearby geometry can redirect a held blade around an edge. A wall
    // elsewhere in the same terrain mesh must not change a flat floor contact.
    bool bendsNear(V point,V normalAtContact,float reach)const{
        if(tree.empty()||!finite(point)||!unit(normalAtContact)||!(reach>0))return false;
        if(onePlane)return !supportsPlaneNormal(normalAtContact);
        unsigned stack[64]={0},count=1;
        while(count){
            const auto &node=tree[stack[--count]];
            float first=0;
            if(!intersects(node.box,point,point,reach,1,first))continue;
            if(!node.count){
                if(count+2>64)return false;
                stack[count++]=node.left;stack[count++]=node.right;
                continue;
            }
            for(unsigned i=0;i<node.count;++i){
                const auto &tri=triangles[order[node.first+i]];
                V face;
                if(!normal(cross(sub(tri.b,tri.a),sub(tri.c,tri.a)),face)||
                   std::fabs(dot(face,normalAtContact))>.99999f)continue;
                const V delta=sub(closestTriangle(point,tri.a,tri.b,tri.c),point);
                if(dot(delta,delta)<=reach*reach)return true;
            }
        }
        return false;
    }
    // Sample spheres conservatively cover the panel and can graze the ground
    // while the rendered blade is clear. On a rejected held-grip path only,
    // certify separation between each nearby triangle and the entire swept,
    // rounded panel. A missing separating axis always keeps the original hit.
    bool clearRoundedPanel(const Sweep &path,float departureTolerance=0)const{
        if(tree.empty()||!path.oldPatch||!path.patch)return false;
        const Point &old=*path.oldPatch,&now=*path.patch;
        const float skin=std::max(old.skin,now.skin);
        if(!(skin>0))return false;
        V corners[8];
        float radius=0;
        for(unsigned end=0;end<2;++end){
            const Point &p=end?now:old;const V center=end?path.to:path.from;
            for(unsigned k=0;k<4;++k){
                V offset=add(mul(p.along,k&1?1.f:-1.f),mul(p.across,k&2?1.f:-1.f));
                corners[end*4+k]=add(center,offset);radius=std::max(radius,length(offset)+skin);
            }
        }
        const auto separated=[&](const Triangle &face,V axis){
            V n;if(!normal(axis,n))return false;
            double lo=1e30,hi=-1e30;
            for(V corner:corners){const double d=preciseDot(n,sub(corner,face.a));lo=std::min(lo,d);hi=std::max(hi,d);}
            const double b=preciseDot(n,sub(face.b,face.a)),c=preciseDot(n,sub(face.c,face.a));
            if(lo>std::max({0.,b,c})+skin+.00002 || hi<std::min({0.,b,c})-skin-.00002)return true;
            if(departureTolerance<=0||std::fabs(old.skin-now.skin)>.000001f)return false;
            for(float sign:{-1.f,1.f}){
                const double limit=std::max({0.,sign*b,sign*c})+skin;
                double before=1e30,after=1e30;bool leaving=true;
                for(unsigned i=0;i<4;++i){
                    const double a=sign*preciseDot(n,sub(corners[i],face.a))-limit;
                    const double z=sign*preciseDot(n,sub(corners[i+4],face.a))-limit;
                    if(z<a-.000002){leaving=false;break;}
                    before=std::min(before,a);after=std::min(after,z);
                }
                if(leaving&&before>=-departureTolerance&&after>departureTolerance&&after>before+.00001)return true;
            }
            return false;
        };
        unsigned stack[64]={0},count=1;
        while(count){
            const auto &node=tree[stack[--count]];float first=0;
            if(!intersects(node.box,path.from,path.to,radius,1,first))continue;
            if(!node.count){
                if(count+2>64)return false;
                stack[count++]=node.left;stack[count++]=node.right;continue;
            }
            for(unsigned i=0;i<node.count;++i){
                const auto &face=triangles[order[node.first+i]];
                if(!intersects(bounds(face),path.from,path.to,radius,1,first))continue;
                const V edges[]={sub(face.b,face.a),sub(face.c,face.b),sub(face.a,face.c)};
                const V faceNormal=cross(edges[0],sub(face.c,face.a));
                if(separated(face,faceNormal))continue;
                bool clear=false;
                for(V edge:edges){
                    if(separated(face,cross(edge,faceNormal))){clear=true;break;}
                    for(V along:{old.along,old.across,now.along,now.across}){
                        if(separated(face,cross(edge,along))){clear=true;break;}
                    }
                    if(clear)break;
                }
                if(!clear)return false;
            }
        }
        return true;
    }
    // A wall commonly shares a mesh with a floor or bevel. Prove contact
    // against individual bounded triangle faces in one BVH traversal. A face
    // hit is exact only if its earliest rounded corner lands on the triangle.
    // An earlier unresolved edge must go to the finite-footprint narrow phase.
    bool panelFaces(const Sweep &s,Status &status,Touch &best,float &adjust,V &offsetDelta)const{
        if(tree.empty()||!s.patch||!s.oldPatch)return false;
        const Point &old=*s.oldPatch,&now=*s.patch;
        V before[4],after[4];
        for(unsigned k=0;k<4;++k){
            const float u=k&1?1.f:-1.f,v=k&2?1.f:-1.f;
            before[k]=add(mul(old.along,u),mul(old.across,v));
            after[k]=add(mul(now.along,u),mul(now.across,v));
        }
        unsigned stack[64]{},count=1;float unknown=2.f;bool found=false;
        while(count){
            const auto &node=tree[stack[--count]];float first=0;
            if(!intersects(node.box,s.from,s.to,s.radius,best.fraction,first))continue;
            if(!node.count){
                if(count+2>64)return false;
                stack[count++]=node.left;stack[count++]=node.right;continue;
            }
            for(unsigned at=0;at<node.count;++at){
                const unsigned index=order[node.first+at];const auto &f=triangles[index];
                if(!intersects(bounds(f),s.from,s.to,s.radius,best.fraction,first))continue;
                const V b=sub(f.b,f.a),c=sub(f.c,f.a),start=sub(s.from,f.a),end=sub(s.to,f.a);V n;
                if(!normal(cross(b,c),n)){unknown=std::min(unknown,first);continue;}
                const double side=preciseDot(n,start);
                if(side<0||(side==0&&preciseDot(n,sub(end,start))>0))n=mul(n,-1);
                float when[4],earliest=2.f;
                for(unsigned k=0;k<4;++k){
                    const double d0=preciseDot(n,add(start,before[k]))-old.skin;
                    const double d1=preciseDot(n,add(end,after[k]))-now.skin;
                    when[k]=d0<=0?0.f:(d1>0?2.f:float(d0/(d0-d1)));
                    earliest=std::min(earliest,when[k]);
                }
                if(earliest>best.fraction)continue;
                bool faceHit=false;
                for(unsigned k=0;k<4;++k)if(when[k]==earliest){
                    const V a=add(start,before[k]),z=add(end,after[k]);
                    const V center=add(a,mul(sub(z,a),earliest));
                    const double distance=preciseDot(n,center);
                    // At t=0 a corner may project onto a small face while it
                    // actually sits behind the face, outside the rounded skin.
                    // Let the finite-feature query resolve that configuration.
                    if(earliest==0&&distance< -double(old.skin)-.000001)continue;
                    const V onPlane=sub(center,mul(n,float(distance)));
                    const V error=sub(closestTriangle(onPlane,{},b,c),onPlane);
                    if(dot(error,error)>1e-10f)continue;
                    faceHit=true;
                    const float support=now.skin-s.radius-dot(n,after[k]);
                    if(!found||earliest<best.fraction||(earliest==best.fraction&&support>adjust)){
                        best={earliest,add(f.a,onPlane),n,index};adjust=support;
                        offsetDelta=sub(after[k],before[k]);found=true;
                    }
                }
                if(!faceHit)unknown=std::min(unknown,earliest);
            }
        }
        if(unknown<=(found?best.fraction-.000001f:1.f))return false;
        status=found?Status::Hit:Status::Miss;return true;
    }
    // Compare finite features of a rounded blade with each nearby triangle.
    // Inflating a grid of small spheres makes a neighbouring edge touch too
    // early and can turn sustained pressure on a flat sheet into a sideways snap.
    bool sweepRoundedPanel(const Sweep &s,Status &status,Touch &best,float &adjust,V &offsetDelta)const{
        if(tree.empty()||!s.patch||!s.oldPatch)return false;
        const auto &p=*s.patch,&old=*s.oldPatch;
        const V move=sub(s.to,s.from),du=sub(p.along,old.along),dv=sub(p.across,old.across);
        const float skin=p.skin;
        if(std::fabs(skin-old.skin)>1e-7f)return false;
        // Material coordinates in the blade's mid-plane. They retain the
        // same physical contact point as the blade rotates during the sweep.
        constexpr float cu[]={-1,1,1,-1},cv[]={-1,-1,1,1};
        unsigned stack[64]{},count=1;bool found=false;best={};adjust=0;offsetDelta={};
        while(count){
            const auto &node=tree[stack[--count]];float first;
            if(!intersects(node.box,s.from,s.to,s.radius,best.fraction,first))continue;
            if(!node.count){
                if(count+2>64)return false;
                stack[count++]=node.left;stack[count++]=node.right;continue;
            }
            for(unsigned k=0;k<node.count;++k){
                const unsigned index=order[node.first+k];const auto &face=triangles[index];
                if(!intersects(bounds(face),s.from,s.to,s.radius,best.fraction,first))continue;
                const V tri[]={{},sub(face.b,face.a),sub(face.c,face.a)};
                V triNormal;if(!normal(cross(tri[1],tri[2]),triNormal))return false;
                const V from=sub(s.from,face.a);
                double at=0;
                for(unsigned step=0;step<24;++step){
                    const V center=add(from,mul(move,float(at)));
                    const V u=add(old.along,mul(du,float(at))),v=add(old.across,mul(dv,float(at)));
                    const double uu=preciseDot(u,u),vv=preciseDot(v,v),uv=preciseDot(u,v),uvDet=uu*vv-uv*uv;
                    if(uvDet<1e-12*uu*vv||uvDet<=0)return false;
                    V panel[4];for(unsigned i=0;i<4;++i)panel[i]=add(center,add(mul(u,cu[i]),mul(v,cv[i])));
                    // An already interlocked start retains the native recovery.
                    // Advancing from a clear start never steps through first contact.
                    if(step==0&&std::fabs(dot(triNormal,center))<=std::fabs(dot(triNormal,u))+std::fabs(dot(triNormal,v))+1e-7f){
                        const V pn=cross(u,v);float lo=1e30f,hi=-1e30f;
                        for(V w:tri){const float d=dot(pn,sub(w,center));lo=std::min(lo,d);hi=std::max(hi,d);}
                        if(lo<=0&&hi>=0)return false;
                    }
                    double best2=1e99;V delta{},witness{};float materialU=0,materialV=0;
                    const auto visit=[&](V material,V obstacle,float a,float b){
                        const V gap=sub(material,obstacle);const double q=preciseDot(gap,gap);
                        if(q<best2){best2=q;delta=gap;witness=obstacle;materialU=a;materialV=b;}
                    };
                    for(unsigned i=0;i<4;++i)
                        visit(panel[i],closestTriangle(panel[i],tri[0],tri[1],tri[2]),cu[i],cv[i]);
                    for(V w:tri){
                        for(unsigned i=1;i<=2;++i){
                            const V m=closestTriangle(w,panel[0],panel[i],panel[i+1]),r=sub(m,center);
                            const double ur=preciseDot(u,r),vr=preciseDot(v,r);
                            visit(m,w,float((ur*vv-vr*uv)/uvDet),float((vr*uu-ur*uv)/uvDet));
                        }
                    }
                    for(unsigned i=0;i<4;++i)for(unsigned j=0;j<3;++j){
                        const unsigned next=(i+1)%4;const V a=sub(panel[next],panel[i]),b=sub(tri[(j+1)%3],tri[j]),c=sub(panel[i],tri[j]);
                        const double aa=preciseDot(a,a),bb=preciseDot(b,b),ab=preciseDot(a,b),det=aa*bb-ab*ab;
                        // Endpoint features above include overlapping parallel edges.
                        if(det<=1e-12*aa*bb)continue;
                        const double ac=preciseDot(a,c),bc=preciseDot(b,c);
                        const float x=float((ab*bc-bb*ac)/det),y=float((aa*bc-ab*ac)/det);
                        if(x<=0||x>=1||y<=0||y>=1)continue;
                        visit(add(panel[i],mul(a,x)),add(tri[j],mul(b,y)),
                              cu[i]+(cu[next]-cu[i])*x,cv[i]+(cv[next]-cv[i])*x);
                    }
                    const double distance=std::sqrt(best2);
                    if(distance<1e-8)return false;
                    const V n=mul(delta,float(1/distance));
                    if(distance<=skin+.00000025){
                        const float support=skin-s.radius-dot(n,add(mul(p.along,materialU),mul(p.across,materialV)));
                        if(!found||at<best.fraction||(float(at)==best.fraction&&support>adjust)){
                            best={float(at),add(face.a,witness),n,index};adjust=support;found=true;
                            offsetDelta=add(mul(du,materialU),mul(dv,materialV));
                        }
                        break;
                    }
                    // A separating plane through the closest features remains
                    // clear until even the fastest material point can reach it.
                    const double closing=-preciseDot(n,move)+std::fabs(preciseDot(n,du))+std::fabs(preciseDot(n,dv));
                    if(closing<=1e-10)break;
                    const double next=at+(distance-skin)/closing;
                    if(next>best.fraction)break;
                    if(step==23||next<=at)return false;
                    at=next;
                }
            }
        }
        status=found?Status::Hit:Status::Miss;return true;
    }
    bool intersectsPath(V from,V to,float radius)const{
        float first;
        return !tree.empty()&&intersects(tree[0].box,from,to,radius,1,first);
    }
    // Optional read-only spatial sample for a cosmetic effect. The shared
    // node budget bounds work even in a dense scene. No BVH state changes.
    template<class Visitor>
    void visitLocal(Bounds region,unsigned& budget,Visitor yield)const{
        if(!budget || tree.empty())return;
        unsigned stack[64]{},n=1;
        const auto overlaps=[&](const Bounds& box){
            for(unsigned k=0;k<3;++k)
                if(axis(box.maximum,k)<axis(region.minimum,k) ||
                   axis(box.minimum,k)>axis(region.maximum,k))return false;
            return true;
        };
        while(n && budget){
            const auto& node=tree[stack[--n]];--budget;
            if(!overlaps(node.box))continue;
            if(!node.count){
                if(n>62)return;
                stack[n++]=node.right;stack[n++]=node.left;continue;
            }
            for(unsigned i=0;i<node.count && budget;++i){
                --budget;
                const auto index=order[node.first+i];
                if(overlaps(bounds(triangles[index])))yield(triangles[index],index);
            }
        }
    }
    const std::vector<Triangle>& facets()const{return triangles;}
    void clear(){triangles.clear();order.clear();tree.clear();onePlane=false;}
    bool build(const Triangle *input,unsigned count){
        clear();if(!input||!count||count>65536)return false;
        for(unsigned i=0;i<count;++i)if(!finite(input[i].a)||!finite(input[i].b)||!finite(input[i].c))return false;
        V n;
        onePlane=normal(cross(sub(input[0].b,input[0].a),sub(input[0].c,input[0].a)),n);
        for(unsigned i=1;onePlane&&i<count;++i)for(V v:{input[i].a,input[i].b,input[i].c})
            if(std::fabs(preciseDot(n,sub(v,input[0].a)))>.00005){onePlane=false;break;}
        if(onePlane)planeNormal=n;
        triangles.assign(input,input+count);order.resize(count);std::iota(order.begin(),order.end(),0u);
        tree.reserve(count*2);branch(0,count);return true;
    }
    Status sweep(V from,V to,float radius,Touch &out,Stats *stats=nullptr)const{
        out={};if(stats)*stats={};
        if(tree.empty()||!finite(from)||!finite(to)||!std::isfinite(radius)||radius<=0)return Status::Invalid;
        struct Work {unsigned index;float first;};Work stack[64];unsigned n=0;float start;
        if(!intersects(tree[0].box,from,to,radius,1,start))return Status::Miss;
        stack[n++]={0,start};bool found=false;Touch best{};
        while(n){
            const auto w=stack[--n];if(w.first>best.fraction)continue;const auto &node=tree[w.index];if(stats)++stats->nodes;
            if(node.count){for(unsigned i=0;i<node.count;++i){const auto &t=triangles[order[node.first+i]];float early;
                if(!intersects(bounds(t),from,to,radius,best.fraction,early))continue;
                if(stats)++stats->triangles;Touch hit;const auto status=triangle(from,to,radius,t.a,t.b,t.c,hit);
                if(status==Status::Invalid)return status;
                if(status!=Status::Hit)continue;
                // A ball can overlap both coplanar triangles at time zero. Its
                // closest point is on the face, even if the other triangle's
                // diagonal is the first feature visited by the BVH.
                const auto distance2=[&](V point){const V d=sub(from,point);return dot(d,d);};
                const bool deeper=found&&hit.fraction==0&&best.fraction==0&&distance2(hit.point)<distance2(best.point);
                if(!found||hit.fraction<best.fraction||deeper){best=hit;best.triangleIndex=order[node.first+i];found=true;}
            }}else{
                float a,b;const bool left=intersects(tree[node.left].box,from,to,radius,best.fraction,a);
                const bool right=intersects(tree[node.right].box,from,to,radius,best.fraction,b);
                if(n+unsigned(left)+unsigned(right)>64)return Status::Invalid;
                if(left&&right){if(a<=b){stack[n++]={node.right,b};stack[n++]={node.left,a};}
                    else {stack[n++]={node.left,a};stack[n++]={node.right,b};}}
                else if(left)stack[n++]={node.left,a};else if(right)stack[n++]={node.right,b};
            }
        }
        if(found){out=best;return Status::Hit;}return Status::Miss;
    }
};
}

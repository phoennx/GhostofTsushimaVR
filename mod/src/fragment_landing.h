#pragma once
#include "dismemberment.h"

// Small, copy-only landing patch for split meshes. Triangles are local
// native centimetres about base. A contact must be on the measured face,
// never on a plane extended through a doorway or over the edge of a step.
namespace part_view {
struct Landing {
    using V=death_fx::V3;
    struct Face {
        V a{},n{},edge[3]{},lo{},hi{};
        float offset[3]{},rank=0;
        bool supports(V p,float margin) const {
            if(p.x<lo.x-margin || p.x>hi.x+margin || p.y<lo.y-margin || p.y>hi.y+margin ||
               p.z<lo.z-margin || p.z>hi.z+margin)return false;
            for(int k=0;k<3;++k)if(melee::dot(p,edge[k])<offset[k]-margin)return false;
            return true;
        }
    };
    static constexpr unsigned capacity=24;
    V base{};
    unsigned count=0;
    Face face[capacity]{};
    void insert(V a,V b,V c,V target,float ground){
        using namespace death_fx;
        const auto normal=cross3(sub(b,a),sub(c,a));
        const float area=len(normal);
        if(!valid(a)||!valid(b)||!valid(c)||!(area>1.f && area<1.e12f))return;
        Face q;
        q.a=a;q.n=mul(normal,1.f/area);
        const V tri[3]{a,b,c};
        q.lo=q.hi=a;
        for(int k=0;k<3;++k){
            const V p=tri[k],edge=sub(tri[(k+1)%3],p);
            const auto length=len(edge);
            if(!(length>.01f))return;
            q.edge[k]=mul(cross3(q.n,edge),1.f/length);
            q.offset[k]=dot(p,q.edge[k]);
            q.lo={fminf(q.lo.x,p.x),fminf(q.lo.y,p.y),fminf(q.lo.z,p.z)};
            q.hi={fmaxf(q.hi.x,p.x),fmaxf(q.hi.y,p.y),fmaxf(q.hi.z,p.z)};
        }
        if(fabsf(q.n.z)>=.6f){
            if(q.n.z<0)q.n=mul(q.n,-1.f);
            if(q.lo.z>ground+58 || q.hi.z<ground-58)return;
        }else if(dot(q.a,q.n)>0)q.n=mul(q.n,-1.f);
        const auto score=[&](V p){
            float distance=fabsf(dot(q.n,sub(p,a)));
            for(int k=0;k<3;++k)distance=fmaxf(distance,q.offset[k]-dot(q.edge[k],p));
            return distance;
        };
        q.rank=fminf(score(target),fminf(score(mul(target,.5f)),score({0,0,ground})));
        if(q.rank>93.f)return;
        unsigned j=count;
        if(count>=capacity){
            j=0;
            for(unsigned i=1;i<count;++i)if(face[i].rank>face[j].rank)j=i;
            if(q.rank>=face[j].rank)return;
        }else ++count;
        face[j]=q;
    }
};
} // namespace part_view

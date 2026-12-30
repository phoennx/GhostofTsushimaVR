#pragma once
#include "fragment_motion.h"
#include "contact_service.h"

namespace part_view {
inline void landingGeometry(Landing& out,const Marker& marker,const contact_service::Service::Snapshot& shot){
    using V=contact_constraints::V;
    out.count=0;
    const auto& rq=shot.request;
    if(!shot.scene || !rq.valid() || !valid(marker.at) || !std::isfinite(marker.ground))return;
    const auto& scene=*shot.scene;
    if(!scene.complete || scene.playerOnly || scene.epoch!=rq.epoch || scene.time!=rq.time ||
       scene.surfaces.size()!=scene.motion.size())return;
    const V3 root{rq.origin.x,rq.origin.y,rq.origin.z};
    const V3 start=sub(marker.at,root);
    if(len(start)>1200.f)return;
    out.base=marker.at;
    const auto launch=death_fx::launch(marker.part,marker.direction,marker.speed);
    if(!(launch.turn>0.f))return;
    const float g=marker.ground-out.base.z;
    const float t=fminf(.9f,(launch.velocity.z+sqrtf(launch.velocity.z*launch.velocity.z+
                    1962.f*fmaxf(0.f,-g)))/981.f);
    const V3 end{launch.velocity.x*t,launch.velocity.y*t,g};
    const float u=rq.units;
    const contact_mesh::Bounds region{
        {(start.x+fminf(0,end.x)-85)/u,(start.y+fminf(0,end.y)-85)/u,(start.z+g-58)/u},
        {(start.x+fmaxf(0,end.x)+85)/u,(start.y+fmaxf(0,end.y)+85)/u,(start.z+70)/u}};
    // Keep native coordinates rebased to avoid losing thin faces far from
    // the world origin. Don't use the player's avatar or moving scenery.
    const auto local=[&](V v){return sub(V3{v.x*u,v.y*u,v.z*u},start);};
    unsigned budget=768;
    for(size_t i=0;i<scene.surfaces.size() && budget;++i){
        const auto& s=scene.surfaces[i];
        const auto& mv=scene.motion[i];
        if(!s || s->kind!=contact_constraints::Kind::World || s->form!=contact_scene::Form::Mesh ||
           s->moving || s->bodyHistory || s->traceSolid || mv.awaitingSecondSample ||
           (!mv.known&&!mv.stationaryFaces) || (mv.translates&&contact_constraints::length(mv.translation)>.0001f))
            continue;
        bool fixed=true;
        for(auto v:mv.gradient)if(!(contact_constraints::dot(v,v)<1e-8f))fixed=false;
        if(!fixed)continue;
        s->mesh.visitLocal(region,budget,[&](const contact_mesh::Triangle& f,unsigned face){
            V vel;
            if(!mv.velocity(f.a,vel,face) || contact_constraints::dot(vel,vel)>1.e-6f)return;
            out.insert(local(f.a),local(f.b),local(f.c),end,g);
        });
    }
}
} // namespace part_view

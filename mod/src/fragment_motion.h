#pragma once
#include "fragment_prepare.h"
#include "fragment_impulse.h"
#include "fragment_landing.h"
#include "fingers.h"
#include <cstring>

// Simulation-space centimetres. A private rigid body for mesh-only pieces.
// The victim, game physics scene and hit detection are never modified.
namespace part_view {
struct Row {float m[12];};
static_assert(sizeof(Row)==48);
inline bool finite(const Row& r){
    for(float x:r.m)if(!std::isfinite(x))return false;
    return true;
}
inline V3 xyz(const float* p) {return {p[0],p[1],p[2]};}
inline V3 pos(const Row& r){return {r.m[3],r.m[7],r.m[11]};}
inline void setPos(Row& r,V3 v){r.m[3]=v.x;r.m[7]=v.y;r.m[11]=v.z;}
inline V3 unit(V3 v,V3 fallback) {
    const float n=len(v);
    return n>.0001f && std::isfinite(n)?mul(v,1.f/n):fallback;
}
inline V3 rotate(V3 v,V3 axis,float c,float s) {
    return add(add(mul(v,c),mul(cross3(axis,v),s)),mul(axis,dot(axis,v)*(1.f-c)));
}
inline V3 transform(const Row& m,V3 v) {
    const float *a=m.m;
    return {a[0]*v.x+a[1]*v.y+a[2]*v.z+a[3],
            a[4]*v.x+a[5]*v.y+a[6]*v.z+a[7],
            a[8]*v.x+a[9]*v.y+a[10]*v.z+a[11]};
}
inline bool jointPivot(const Row& m,const Row& inverse,V3& result) {
    fing::Aff bind{};
    if(!finite(m)||!finite(inverse)||!fing::inv(fing::fromRows34(inverse.m),bind))return false;
    result=transform(m,xyz(bind.t));
    return valid(result);
}

struct Flight {
    struct Rotation {
        V3 q{};
        float w=1;
        V3 relative(V3 v) const {
            const V3 t=mul(cross3(q,v),2.f);
            return add(v,add(mul(t,w),cross3(q,t)));
        }
        void normalize(){
            const float factor=1.f/sqrtf(w*w+dot(q,q));
            q=mul(q,factor);w*=factor;
        }
        void step(V3 omega,float dt){
            const auto delta=mul(omega,.5f*dt);
            const auto dq=add(mul(delta,w),cross3(delta,q));
            w-=dot(delta,q);q=add(q,dq);normalize();
        }
    };
    struct Pose { V3 center{}; Rotation turn{}; };
    static constexpr int rate=120, steps=210;
    Pose path[steps+1]{};
    V3 anchor{},center{},arm[3]{};
    float floor=0,radius=0;
    unsigned contacts=0;
    float lowest(const Rotation& r)const{
        return fminf(r.relative(arm[0]).z,fminf(r.relative(arm[1]).z,r.relative(arm[2]).z));
    }
    bool init(V3 start,V3 extremity,V3 middle,V3 direction,float speed,float z,Part part,
              const Landing* patch=nullptr) {
        if(!mask(part)||!valid(start)||!valid(extremity)||!valid(middle)||!valid(direction)||
           !std::isfinite(z)||!(speed>0&&speed<=60)||!(len(direction)>.4f)||
           !(len(sub(start,extremity))<=145.f && len(sub(start,middle))<=95.f))return false;
        const auto launch=death_fx::launch(part,direction,speed);
        if(!(launch.turn>0))return false;
        const auto end=sub(extremity,start),bend=sub(middle,start);
        const bool head=part==Part::Head;
        anchor=start;
        // A heavier proximal segment brings the centroid a little inboard.
        center=head?mul(end,.5f):add(mul(bend,.49f),mul(end,.21f));
        arm[0]=mul(center,-1.f);arm[1]=sub(bend,center);arm[2]=sub(end,center);
        radius=head?10.f:part==Part::LeftThigh||part==Part::RightThigh?7.f:4.3f;
        floor=fmaxf(start.z-260.f,fminf(start.z-radius,z));
        // No pop on the first frame when a ragdoll boot is already buried.
        const float contactPlane=fminf(floor-start.z+radius,center.z+lowest({}));
        floor=start.z+contactPlane-radius;
        auto v=launch.velocity;
        auto omega=mul(unit(cross3(direction,unit(end,{0,0,1})),
                            unit(cross3(direction,{0,0,1}),{0,1,0})),launch.turn);
        const float inverseI=1.f/(.4f*radius*radius+.24f*dot(arm[0],arm[0])+
            .49f*dot(arm[1],arm[1])+.21f*dot(arm[2],arm[2]));
        contacts=0;
        const auto base=patch?sub(start,patch->base):V3{};
        if(!patch || !patch->count || patch->count>Landing::capacity || !(len(base)<=160.f))patch=nullptr;
        const auto resolve=[&](V3 r,V3 n,int pass){
            auto impulse=[&](V3 axis,float speedChange,float cap){
                const auto torque=cross3(r,axis);
                const float magnitude=fminf(cap,speedChange/(1.f+dot(torque,torque)*inverseI));
                v=add(v,mul(axis,magnitude));
                omega=add(omega,mul(torque,magnitude*inverseI));
                return magnitude;
            };
            const float inward=dot(add(v,cross3(omega,r)),n);
            if(inward>=0)return;
            const float push=impulse(n,-inward*(pass==0&&inward<-85.f?1.16f:1.f),2000.f);
            auto tangent=add(v,cross3(omega,r));
            tangent=sub(tangent,mul(n,dot(tangent,n)));
            const float slip=len(tangent);
            if(slip>.001f)impulse(mul(tangent,-1.f/slip),slip,.55f*push);
        };
        Pose p{center,{}};
        path[0]=p;
        // Integrate once at publication. A late/repeated eye does no physics.
        // Three rounded supports use the seam, elbow/knee, and distal end.
        // Solve normal and tangential impulses including angular motion.
        constexpr float dt=1.f/(2*rate);
        float minLevel=contactPlane;
        for(int i=1;i<=steps;++i){
            bool resting=false;
            for(int substep=0;substep<2;++substep){
                const auto prior=p;
                p.turn.step(omega,dt);
                p.center=add(p.center,mul(v,dt));
                p.center.z-=490.5f*dt*dt;
                v.z-=981.f*dt;
                bool grounded=false;
                if(patch){
                    // A verified lower tread may supersede the boot estimate.
                    // If the mesh ends mid-flight, keep the last lower limit.
                    for(const auto& rel:arm){
                        const V3 r=p.turn.relative(rel);
                        V3 point=add(add(p.center,r),base);
                        const V3 old=add(add(prior.center,prior.turn.relative(rel)),base);
                        float below=0.f;
                        const Landing::Face* contact=nullptr;
                        for(unsigned k=0;k<patch->count;++k){
                            const auto& q=patch->face[k];
                            if(point.x<q.lo.x-radius || point.x>q.hi.x+radius ||
                               point.y<q.lo.y-radius || point.y>q.hi.y+radius)continue;
                            const float signedHeight=dot(sub(point,q.a),q.n);
                            if(q.n.z>=.60f && point.z>=q.lo.z && signedHeight>=radius &&
                               q.supports(sub(point,mul(q.n,signedHeight)),.05f)){
                                const float level=point.z-base.z-(signedHeight-radius)/q.n.z;
                                if(level>=contactPlane-50.f && level<minLevel)minLevel=level;
                            }
                            const float penetration=radius-signedHeight;
                            if(penetration<=below || penetration>fminf(radius+.5f,9.f) ||
                               !q.supports(sub(point,mul(q.n,signedHeight)),.09f))continue;
                            // Only the side actually approached can act as a
                            // stop. A cut born on a wall must not teleport.
                            const float before=dot(sub(old,q.a),q.n);
                            if(before<radius-.35f && signedHeight<=before-.01f)continue;
                            if(before<radius-.35f && penetration>.5f)continue;
                            contact=&q;below=penetration;
                        }
                        if(contact){
                            const auto n=contact->n;
                            p.center=add(p.center,mul(n,below));
                            resolve(sub(r,mul(n,radius)),n,0);
                            grounded|=n.z>=.60f;
                            ++contacts;
                        }
                    }
                }
                const float low=lowest(p.turn);
                if(p.center.z+low<=minLevel){
                    grounded=true;
                    p.center.z=minLevel-low;
                    for(int pass=0;pass<2;++pass)for(const V3& support:arm){
                        V3 r=p.turn.relative(support);
                        if(r.z>low+.24f)continue;
                        r.z-=radius;resolve(r,{0,0,1},pass);
                    }
                }
                resting=grounded;
                if(grounded){
                    omega=mul(omega,head?.963f:.95f);
                    v.x*=.973f;v.y*=.973f;
                }
                const float w=len(omega);
                if(w>15.f)omega=mul(omega,15.f/w);
            }
            path[i]=p;
            if(!valid(p.center) || !std::isfinite(p.turn.w))return false;
            if(resting && len(v)<.7f && len(omega)<.03f){
                while(i<steps)path[++i]=p;
                break;
            }
        }
        floor=start.z+minLevel-radius;
        return true;
    }
    struct Rigid {
        V3 t;
        Rotation orientation;
        V3 relative(V3 p)const{return orientation.relative(p);}
        bool apply(const Row& local,Row& moved)const{
            for(unsigned k=0;k<3;++k){
                const V3 r=relative({local.m[k],local.m[4+k],local.m[8+k]});
                moved.m[k]=r.x;moved.m[k+4]=r.y;moved.m[k+8]=r.z;
            }
            setPos(moved,add(t,relative(pos(local))));
            return finite(moved);
        }
    };
    // Interpolate the center of mass and orientation at the game clock.
    // Rebasing the seam last preserves rotation about the moving center.
    Rigid sample(float seconds,V3 origin)const{
        const float frame=fminf(float(steps),fmaxf(0.f,seconds*rate));
        const int tick=(int)frame;
        const float frac=frame-tick;
        Pose p=path[tick];
        if(frac>0.f && tick<steps){
            const Pose& next=path[tick+1];
            p.center=add(p.center,mul(sub(next.center,p.center),frac));
            p.turn.q=add(p.turn.q,mul(sub(next.turn.q,p.turn.q),frac));
            p.turn.w+=(next.turn.w-p.turn.w)*frac;
            p.turn.normalize();
            p.center.z=fmaxf(p.center.z,(floor-anchor.z)+radius-lowest(p.turn));
        }
        return {add(sub(anchor,origin),sub(p.center,p.turn.relative(center))),p.turn};
    }
};

struct Marker {
    Victim victim{};
    Address model=0, binding=0, parts=0;
    int slot=-1;
    uint32_t renderEpoch=0;
    Part part=Part::None;
    V3 at{},tip{},bend{},direction{};
    float ground=0,speed=0;
    int clock=0;
    bool start(const Memory& m,const Rig& r,Part p,const Match& hit) {
        const bool left=p==Part::Left||p==Part::LeftArm||p==Part::LeftHand||
                       p==Part::LeftThigh||p==Part::LeftShin||p==Part::LeftFoot;
        const bool leg=p>=Part::LeftThigh;
        V3 lf{},rf{};
        if(!r.point(m,r.find(name("l_foot")),lf)||!r.point(m,r.find(name("r_foot")),rf)||
           !r.point(m,r.find(jointName(p)),at)||!valid(hit.at)||!valid(hit.direction)||
           !mask(p)||hit.part!=p||!(len(sub(hit.at,at))<120.f))return false;
        ground=fminf(rf.z,lf.z)-7.f;
        part=p;direction=hit.direction;speed=hit.speed;
        if(p==Part::Head){tip=add(at,{0,0,6});bend=at;}
        else {
            const Hash distal=leg?(left?name("l_ball"):name("r_ball")):
                                  (left?name("l_handmiddle1"):name("r_handmiddle1"));
            const Hash mid=p==Part::LeftArm||p==Part::RightArm?(left?name("l_forearm"):name("r_forearm")):
                           p==Part::LeftThigh||p==Part::RightThigh?(left?name("l_leg"):name("r_leg")):
                           leg?(left?name("l_foot"):name("r_foot")):(left?name("l_hand"):name("r_hand"));
            if(!r.point(m,r.find(distal),tip)||!r.point(m,r.find(mid),bend))return false;
        }
        return len(sub(tip,at))<=145.f && len(sub(bend,at))<=95.f && ground<at.z+65.f;
    }
    bool live(const Memory& m,Address hero,uint64_t rigEpoch,uint32_t epoch)const{
        const auto a=victim.actor;
        if(!a||hero!=victim.hero||a==hero||model==hero||victim.epoch!=rigEpoch||renderEpoch!=epoch||
           !binding||!parts||m.pointer(a+0x28)!=victim.definition||m.pointer(model+0x2e8)!=binding||
           m.pointer(binding+0x68)!=model||m.pointer(binding+0x70)!=parts ||
           (m.get<uint8_t>(a+0xe2,8)&8)||m.number(a+0x3dfc)!=3)return false;
        const float hp=m.get<float>(a+0x1974,1.f);
        return hp<=0&&std::isfinite(hp);
    }
};

struct Frozen {
    Flight flight;
    unsigned count=0;
    Row original[maxRig];
    bool take(const Row* rows,const Row& inverse,const Bones& bones,V3 origin,const Marker& mark,
              const Landing* patch=nullptr) {
        if(count||!rows||!bones.n||bones.n>maxRig||bones.joint<0||bones.joint>=int(bones.n)||
           !valid(origin))return false;
        V3 relative{};
        if(!jointPivot(rows[bones.joint],inverse,relative))return false;
        const V3 anchor=add(relative,origin),off=sub(anchor,mark.at);
        if(!(len(off)<160.f)||!flight.init(anchor,add(mark.tip,off),add(mark.bend,off),
                                             mark.direction,mark.speed,mark.ground,mark.part,patch))return false;
        for(unsigned i=0;i<bones.n;++i){
            if(!finite(rows[i]))return false;
            original[i]=rows[i];
            setPos(original[i],sub(pos(rows[i]),relative));
        }
        count=bones.n;
        return true;
    }
    bool pose(const Flight::Rigid& motion,Row* out,unsigned n)const{
        if(!count||n<count||!out)return false;
        for(unsigned j=0;j<count;++j)if(!motion.apply(original[j],out[j]))return false;
        return true;
    }
};
struct Cloth {
    // Virtual influences for the released material only. Rebase groupStart
    // in its private 0x94 block. Never access the GPU-only simulated tail.
    static bool flatten(const WeightTree& tree,int index,const Skin& skin,const Row* original,Row& out,unsigned depth=0) {
        if(depth>4)return false;
        out={};
        if(!WeightTree::influences(skin,[&](int id,float w){
            Row tmp{};
            const Row* src=nullptr;
            if(id>=0&&unsigned(id)<tree.bones.n)src=original+id;
            else if(id<-1&&index>=0&&unsigned(index)<tree.layers.size()){
                const auto& g=tree.layers[index];
                const unsigned k=unsigned(-2-id);
                if(k>=g.skin.size()||!flatten(tree,g.parent,g.skin[k],original,tmp,depth+1))return false;
                src=&tmp;
            }
            if(!src)return false;
            for(int i=0;i<12;i++)out.m[i]+=src->m[i]*w;
            return true;
        }))return false;
        return finite(out);
    }
};
struct Snapshot {
    Frozen frozen;
    uint32_t start[maxGroups]{};
    std::vector<Row> extra;
    bool complete=false;
    bool layers(const Product& data){
        if(complete)return true;
        if(!frozen.count||data.tree.layers.size()>maxGroups)return false;
        unsigned used[maxGroups]{};
        for(const auto& view:data.sections)if(view.cloth) {
            if(view.ref.layer<0 || unsigned(view.ref.layer)>=data.tree.layers.size())return false;
            auto& amount=used[view.ref.layer];amount=(std::max)(amount,view.rows);
        }
        extra.clear();
        size_t count=0;
        for(unsigned n:used)count+=n;
        if(count+frozen.count>maxRows)return false;
        extra.reserve(count);
        for(size_t index=0;index<data.tree.layers.size();++index)if(used[index]){
            const auto& layer=data.tree.layers[index];
            if(used[index]>layer.skin.size())return false;
            start[index]=unsigned(frozen.count+extra.size());
            for(unsigned k=0;k<used[index];++k){
                Row row{};
                if(!Cloth::flatten(data.tree,layer.parent,layer.skin[k],frozen.original,row))return false;
                extra.push_back(row);
            }
        }
        complete=true;
        return true;
    }
    unsigned size()const{return unsigned(frozen.count+extra.size());}
    bool pose(float elapsed,V3 origin,Row* rows,unsigned capacity)const{
        if(!complete||capacity<size()||!valid(origin)||!std::isfinite(elapsed))return false;
        const auto motion=frozen.flight.sample(elapsed,origin);
        if(!frozen.pose(motion,rows,capacity))return false;
        for(unsigned i=0;i<extra.size();++i)
            if(!motion.apply(extra[i],rows[frozen.count+i]))return false;
        return true;
    }
};
} // namespace part_view

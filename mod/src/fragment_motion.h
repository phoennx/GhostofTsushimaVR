#pragma once
#include "fragment_prepare.h"
#include "fingers.h"
#include <cstring>

// Simulation-space centimetres. This is a cosmetic trajectory. No rigid body,
// hitbox, navmesh, animation, IK or character controller is created or moved.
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
    V3 anchor{},velocity{},axis{},end{},bend{};
    float floor=0,radius=0,spin=0;
    bool init(V3 start,V3 extremity,V3 middle,V3 direction,float speed,float z,Part part) {
        if(!mask(part)||!valid(start)||!valid(extremity)||!valid(middle)||!valid(direction)||
           !std::isfinite(z)||!(speed>0&&speed<=60)||!(len(direction)>.4f)||
           !(len(sub(start,extremity))<=145.f && len(sub(start,middle))<=95.f))return false;
        direction=unit(direction,{1,0,0});
        anchor=start;end=sub(extremity,start);bend=sub(middle,start);
        radius=part==Part::Head?10.f:part==Part::LeftThigh||part==Part::RightThigh?7.f:4.3f;
        floor=fmaxf(start.z-260.f,fminf(start.z-radius,z));
        const float rate=fminf(170.f,55.f+speed*6.f);
        velocity=mul(direction,rate);
        velocity.z=fmaxf(-60.f,velocity.z+54.f);
        axis=unit(cross3(unit(end,{0,0,1}),direction),unit(cross3(direction,{0,0,1}),{0,1,0}));
        spin=fminf(8.f,2.5f+speed*.37f);
        return true;
    }
    struct Rigid {
        V3 t,axis;
        float c,s;
        V3 relative(V3 p)const{return rotate(p,axis,c,s);}
        bool apply(const Row& local,Row& moved)const{
            for(unsigned k=0;k<3;++k){
                const V3 r=relative({local.m[k],local.m[4+k],local.m[8+k]});
                moved.m[k]=r.x;moved.m[k+4]=r.y;moved.m[k+8]=r.z;
            }
            setPos(moved,add(t,relative(pos(local))));
            return finite(moved);
        }
    };
    // A bounded fixed-step settle evaluated from the original pose and game
    // time. The same timestamp gives both eyes the same solution. Collision
    // here is with the floor estimated from the victim's two feet only.
    Rigid sample(float seconds,V3 origin)const{
        float remain=fmaxf(0.f,fminf(seconds,1.75f));
        V3 offset{},v=velocity;
        float a=0,omega=spin,c=1,s=0;
        for(int steps=0;steps<211&&remain>0;++steps){
            const float dt=fminf(1.f/120.f,remain);
            remain-=dt;
            a+=omega*dt;
            c=cosf(a);s=sinf(a);
            v.z-=981.f*dt;
            offset=add(offset,mul(v,dt));
            const float low=fminf(0.f,fminf(rotate(end,axis,c,s).z,rotate(bend,axis,c,s).z));
            const float required=(floor-anchor.z)+radius-low;
            if(offset.z<=required) {
                offset.z=required;
                const float damp=expf(-16.f*dt);
                v.x*=damp;v.y*=damp;
                if(v.z<0)v.z=v.z<-85.f?-v.z*.18f:0;
                omega*=expf(-24.f*dt);
                if(len(v)<.55f&&omega<.02f)break;
            }
        }
        return {add(sub(anchor,origin),offset),axis,c,s};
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
    bool take(const Row* rows,const Row& inverse,const Bones& bones,V3 origin,const Marker& mark) {
        if(count||!rows||!bones.n||bones.n>maxRig||bones.joint<0||bones.joint>=int(bones.n)||
           !valid(origin))return false;
        V3 relative{};
        if(!jointPivot(rows[bones.joint],inverse,relative))return false;
        const V3 anchor=add(relative,origin),off=sub(anchor,mark.at);
        if(!(len(off)<160.f)||!flight.init(anchor,add(mark.tip,off),add(mark.bend,off),
                                             mark.direction,mark.speed,mark.ground,mark.part))return false;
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

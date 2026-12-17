#pragma once
#include "avatar_rig.h"
#include "contact_pose.h"
#include "fingers.h"

// A pose-job publication, filled ONLY by successful existing item placement.
// A configured joint number or an earlier frame is not evidence of ownership.
// This records the joints actually moved; it never places/calibrates an item.
namespace contact_items {
inline constexpr contact_constraints::V adultSteelGuard{0.f,-.52f,8.54f};
inline constexpr contact_constraints::V adultGripStart{0.f,-.40f,6.68f},adultGripEnd{0.f,2.80f,-19.38f};
inline constexpr contact_constraints::V adultSteelTip{0.f,5.30f,84.75f};
enum Kind : unsigned { Sword=1,TrainingSword=2,Bow=4,Blowgun=8,Arrow=16,Throwable=32 };
struct SwordDimensions {
    float guardCm=0,tipCm=0,hiltCm=0,unitsPerCm=0;
    static SwordDimensions drawn(float guard,float bladeLength,float hilt,float units){
        // The render joint is offset from the guard. The sheath's release distance
        // is a separate input and is shorter than the visible blade.
        return {guard,bladeLength-guard,hilt,units};
    }
    bool valid()const{return std::isfinite(guardCm)&&std::isfinite(tipCm)&&std::isfinite(hiltCm)&&
        std::isfinite(unitsPerCm)&&guardCm>=-30&&guardCm<=50&&tipCm>=10&&tipCm<=180&&
        hiltCm>=5&&hiltCm<=60&&unitsPerCm>0&&unitsPerCm<=100;}
    uint64_t key()const{
        uint64_t hash=1469598103934665603ull;
        for(float f:{guardCm,tipCm,hiltCm,unitsPerCm}){uint32_t bits;memcpy(&bits,&f,4);hash=(hash^bits)*1099511628211ull;}
        return hash;
    }
};
// Measured footprint of the Sakai Storm guard, shared by its drawn and sheathed poses.
template<class Emit>
inline bool guardStrips(contact_constraints::V guard,contact_constraints::V thin,contact_constraints::V wide,float cm,Emit emit){
    using namespace contact_constraints;
    for(int k=-1;k<=1;++k){
        const float half=k?2.7f:3.5f;
        const V middle=add(guard,mul(wide,float(k)*3.f*cm));
        contact_runtime::Capsule strip{sub(middle,mul(thin,half*cm)),add(middle,mul(thin,half*cm)),
            .44f*cm,0,true,mul(wide,1.40f*cm)};
        if(!emit(unsigned(k+1),strip))return false;
    }
    return true;
}
// Both drawn and sheathed states use the same adult asset. The tracked grab
// position can be calibrated independently of its physical mesh.
template<class PointAt,class Emit>
inline bool adultGrip(PointAt point,contact_constraints::V x,contact_constraints::V y,contact_constraints::V z,Emit emit){
    using namespace contact_constraints;
    const float rx=length(x),rz=length(z);
    if(rx<.00001f||rz<.00001f)return false;
    const V guard=point(V{.02f,-.47f,8.08f});
    const V a=point(adultGripStart),b=point(adultGripEnd);
    if(!finite(guard)||!finite(a)||!finite(b)||
       !emit(0u,contact_runtime::Capsule{a,b,1.4f*rx,0,true,mul(y,.53f)}))return false;
    return guardStrips(guard,mul(x,1.f/rz),mul(y,1.f/rz),rz,
        [&](unsigned i,const contact_runtime::Capsule &strip){return emit(1+i,strip);});
}
// The adult sheathed mesh is attached to the blade child. Its handle curves toward
// local +Y near the pommel. These dimensions are native model units, independent
// of player grab calibration or the conversion from game units to VR metres.
inline bool sheathedModel(contact_runtime::Frame &out,const float *socket,const float *node,float units){
    using namespace contact_constraints;
    if(!socket || !node || !std::isfinite(units) || units<=0)return false;
    const auto model=fing::mul(fing::fromPose(node),fing::fromPose(socket));
    const V x{model.R[0],model.R[3],model.R[6]},y{model.R[1],model.R[4],model.R[7]},
            z{model.R[2],model.R[5],model.R[8]};
    const float rx=length(x),ry=length(y),rz=length(z);
    if(!finite(x)||!finite(y)||!finite(z)||rx<.001f||ry<.001f||rz<.001f||
       std::fabs(dot(contact_geometry::cross(x,y),z))<.1f*rx*ry*rz)return false;
    const auto point=[&](V p){
        return contact_scene::worldPoint(contact_scene::worldPoint(p,socket,{},1.f),node,{},units);
    };
    out.sheathedGuardCount=0;
    if(!adultGrip(point,mul(x,1/units),mul(y,1/units),mul(z,1/units),
        [&](unsigned i,const contact_runtime::Capsule &volume){
            if(!i)out.hilt=volume;
            else{out.sheathedGuard[i-1]=volume;++out.sheathedGuardCount;}
            return true;
        }))return false;
    out.sheathedHilt=true;
    return true;
}
class Publication {
    avatar_rig::Owner owner{};
    uint32_t tick=0;
    const float *buffer=nullptr;
    const int16_t *parents=nullptr;
    bool enabled=false,valid=false;
    unsigned kinds[2]{},sizes[2]{};
    uint16_t joints[2][fbik::MAXSUB]{};
    uint16_t extra[2][fbik::MAXSUB]{};
    bool nockValid=false;
    float nockPoint[3]{};
    struct Shape {int anchor=0;contact_runtime::Capsule local{};float rootScale=0;};
    struct Metric {int anchor=0;uint64_t key=0;float scale=0,units=0,radius=0,bound=0;};
    Shape shapes[2][8]{};Metric metrics[2][8]{};unsigned shapeCount[2]{};
    bool shapeValid=true;
    static bool under(const int16_t *p,int j,int root){
        for(;j>=0;j=p[j])if(j==root)return true;
        return false;
    }
public:
    void begin(bool on,avatar_rig::Owner now,uint32_t frame,const float *pose,const int16_t *table){
        enabled=on;valid=false;nockValid=false;kinds[0]=kinds[1]=sizes[0]=sizes[1]=0;
        shapeCount[0]=shapeCount[1]=0;shapeValid=true;
        if(!owner.matches(now))for(auto &hand:metrics)for(auto &m:hand)m={};
        owner=now;tick=frame;buffer=pose;parents=table;
        if(on)valid=now.valid()&&now.joints<=fbik::MAXJ&&pose&&table&&fbik::parentsOk(table,now.joints);
    }
    bool active()const{return enabled&&valid;}
    bool matches(avatar_rig::Owner now,uint32_t frame,const float *pose)const{
        return active()&&owner.matches(now)&&tick==frame&&buffer==pose;
    }
    bool ownsJoint(unsigned hand,int joint)const{
        if(!active()||hand>=2||joint<=0)return false;
        for(unsigned i=0;i<sizes[hand];++i)if(joints[hand][i]==joint)return true;
        return false;
    }
    bool has(unsigned hand,unsigned kind)const{return active()&&hand<2&&(kinds[hand]&kind)==kind;}
    void nock(const float *point){
        nockValid=active()&&point;
        if(nockValid)for(unsigned k=0;k<3;++k){nockPoint[k]=point[k];nockValid&=std::isfinite(point[k]);}
    }
    bool hasNock()const{return active()&&nockValid;}
    bool correctedNock(const float *node,float units,contact_constraints::V translation,float *point)const{
        contact_pose::Basis basis;
        if(!active()||!nockValid||!point||!contact_constraints::finite(translation)||
           !basis.set(node,units))return false;
        const auto delta=basis.modelVector(translation);
        for(unsigned k=0;k<3;++k)point[k]=nockPoint[k]+delta[k];
        return true;
    }
    bool record(unsigned hand,unsigned kind,const uint16_t *moved,unsigned count,
                const uint16_t *restored=nullptr,unsigned kept=0){
        if(!enabled)return false;
        if(!valid||hand>1||!kind||(kind&~63u)||!moved||!count||count>fbik::MAXSUB||
           kept>fbik::MAXSUB||(kept&&!restored)){valid=false;return false;}
        unsigned added=0;
        for(unsigned i=0;i<count;++i){
            const unsigned j=moved[i];
            if(!j||j>=unsigned(owner.joints)){valid=false;return false;}
            bool skip=false;for(unsigned k=0;k<kept;++k)if(j==restored[k])skip=true;
            if(skip)continue;
            for(unsigned k=0;k<sizes[1-hand];++k)if(j==joints[1-hand][k]){valid=false;return false;}
            for(unsigned k=0;k<sizes[hand];++k)if(j==joints[hand][k])skip=true;
            if(skip)continue;
            if(sizes[hand]==fbik::MAXSUB){valid=false;return false;}
            joints[hand][sizes[hand]++]=uint16_t(j);++added;
        }
        if(added)kinds[hand]|=kind;
        return added!=0;
    }
    bool subtree(unsigned hand,unsigned kind,int root){
        if(!active())return false;
        // Enumerate completely; a truncated subtree could leave visible parts
        // behind when its hand hits a wall.
        if(root<=0||root>=owner.joints){valid=false;return false;}
        uint16_t set[fbik::MAXSUB];unsigned count=0;
        for(int j=root;j<owner.joints;++j)if(under(parents,j,root)){
            if(count==fbik::MAXSUB){valid=false;return false;}set[count++]=uint16_t(j);
        }
        return record(hand,kind,set,count);
    }
    bool capsule(unsigned hand,int anchor,const contact_runtime::Capsule &model,const float *node,float units,uint64_t key){
        using namespace contact_constraints;
        if(!active())return false;
        contact_pose::Basis root,world;fing::Aff inverse;
        bool owned=false;
        if(hand<2)for(unsigned i=0;i<sizes[hand];++i)owned|=joints[hand][i]==anchor;
        if(!shapeValid||hand>1||shapeCount[hand]==8||!owned||anchor<=0||anchor>=owner.joints||!key||
           !finite(model.a)||!finite(model.b)||!std::isfinite(model.radius)||model.radius<=0||
           !root.set(buffer+size_t(anchor)*16,units)||!world.set(node,units)||
           !fing::inv(fing::fromPose(buffer+size_t(anchor)*16),inverse)){shapeValid=false;return false;}
        const unsigned slot=shapeCount[hand];auto &s=shapes[hand][slot];auto &m=metrics[hand][slot];
        const float scale=std::sqrt(root.square*world.square)/units;
        const float radius=model.radius*std::sqrt(world.square)/units;
        const float extent=length(sub(model.b,model.a))*std::sqrt(world.square)/units;
        if(!std::isfinite(radius)||radius<=0||radius>.20f||!std::isfinite(extent)||extent>2.9f){shapeValid=false;return false;}
        if(m.anchor!=anchor||m.key!=key||m.units!=units||fabsf(m.scale-scale)>scale*.001f)
            m={anchor,key,scale,units,radius,extent>1e-5f?extent+.001f:0};
        // Animated scale/geometry that no longer fits its owned metric must not
        // silently expand or re-prime a supposedly rigid blade on every frame.
        if(fabsf(radius-m.radius)>m.radius*.001f||extent>m.bound+1e-5f){shapeValid=false;return false;}
        const auto point=[&](V p){return V{inverse.R[0]*p.x+inverse.R[1]*p.y+inverse.R[2]*p.z+inverse.t[0],
            inverse.R[3]*p.x+inverse.R[4]*p.y+inverse.R[5]*p.z+inverse.t[1],
            inverse.R[6]*p.x+inverse.R[7]*p.y+inverse.R[8]*p.z+inverse.t[2]};};
        s.anchor=anchor;s.rootScale=scale;s.local={point(model.a),point(model.b),m.radius,m.bound,model.gripHardware};
        const V w=model.halfWidth;
        s.local.halfWidth={inverse.R[0]*w.x+inverse.R[1]*w.y+inverse.R[2]*w.z,
            inverse.R[3]*w.x+inverse.R[4]*w.y+inverse.R[5]*w.z,
            inverse.R[6]*w.x+inverse.R[7]*w.y+inverse.R[8]*w.z};
        ++shapeCount[hand];return true;
    }
    bool swordModel(unsigned hand,int anchor,const fing::Aff &model,const float *node,float units){
        using namespace contact_constraints;
        if(!active()||!has(hand,Sword)||has(hand,TrainingSword)||owner.joints!=655||parents[592]!=591)return false;
        float matrix[16]{};fing::toPose(model,matrix);contact_pose::Basis basis;
        if(!basis.set(matrix,units)){shapeValid=false;return false;}
        const V x=basis.row[0],y=basis.row[1],z=basis.row[2];
        const float cm=std::sqrt(basis.square);
        const auto at=[&](V p){return contact_scene::worldPoint(p,matrix,{},1);};
        const auto panel=[&](unsigned id,float z0,float y0,float z1,float y1,float width,float skin){
            return capsule(hand,anchor,{at({0,y0,z0}),at({0,y1,z1}),skin*cm,0,false,mul(y,width)},
                           node,units,0xad017000u+id);
        };
        // Measured local centimetres of the visible blade, including its taper,
        // thin edge and curved tip. The scabbard has a different material mesh.
        if(!panel(1,adultSteelGuard.z,adultSteelGuard.y,40.f,-.23f,1.44f,.32f) ||
           !panel(2,40.f,-.23f,71.f,2.22f,1.32f,.31f) ||
           !panel(3,71.f,2.22f,81.8f,3.80f,1.05f,.28f) ||
           !panel(4,81.8f,3.80f,adultSteelTip.z,adultSteelTip.y,.45f,.16f))return false;
        return adultGrip(at,x,y,z,[&](unsigned i,const contact_runtime::Capsule &volume){
            return capsule(hand,anchor,volume,node,units,0xad017005u+i);
        });
    }
    bool trainingSwordModel(unsigned hand,int anchor,const float *node,float units){
        if(!active()||!has(hand,TrainingSword)||owner.joints!=634||anchor!=616)return false;
        const auto item=fing::fromPose(buffer+size_t(anchor)*16);
        // Socket 616 lies inside the forward palm. In the native two-hand grip
        // the index and rear little-finger joints span local Z +4.2 to -14.84 cm.
        // Include both finger pads. A full calibrated hilt behind the socket
        // extends into the torso despite the visible grip ending at the rear hand.
        constexpr SwordDimensions geometry{-5.5f,72.f,22.f,1.f};
        return sword(hand,anchor,{item.t[0],item.t[1],item.t[2]},
                     {-item.R[2],-item.R[5],-item.R[8]},geometry,node,units);
    }
    bool sword(unsigned hand,int anchor,contact_constraints::V origin,contact_constraints::V hilt,
               const SwordDimensions &d,const float *node,float units){
        using namespace contact_constraints;
        if(!active())return false;
        if(!d.valid()||!finite(origin)||!finite(hilt)||length(hilt)<.01f||length(hilt)>100){shapeValid=false;return false;}
        const auto guard=add(origin,mul(hilt,d.guardCm*d.unitsPerCm));
        const auto tip=sub(origin,mul(hilt,d.tipCm*d.unitsPerCm));
        const auto end=add(guard,mul(hilt,d.hiltCm*d.unitsPerCm));
        const float cm=length(hilt)*d.unitsPerCm;const auto key=d.key();
        if(!has(hand,TrainingSword)){
            // Sakai Storm blade and hilt, measured from their authored position streams.
            // Orient the 0.6 cm thickness, blade curvature and flat guard with the drawn socket.
            const V up=mul(hilt,1.f/length(hilt));
            const float *joint=buffer+size_t(anchor)*16;
            V thin{joint[0],joint[1],joint[2]};
            thin=sub(thin,mul(up,dot(thin,up)));
            if(length(thin)<.2f*length(V{joint[0],joint[1],joint[2]})){
                thin={joint[4],joint[5],joint[6]};thin=sub(thin,mul(up,dot(thin,up)));
            }
            if(length(thin)<.001f)return false;
            thin=mul(thin,1.f/length(thin));
            const V wide=contact_geometry::cross(thin,up);
            const auto at=[&](float z,float y){return add(guard,add(mul(up,-z*cm),mul(wide,y*cm)));};
            const auto panel=[&](unsigned id,float z0,float y0,float z1,float y1,float width,float skin){
                return capsule(hand,anchor,{at(z0,y0),at(z1,y1),skin*cm,0,false,mul(wide,width*cm)},node,units,key^id);
            };
            if(!panel(0x301,0,-.3f,32,-.25f,1.44f,.32f) ||
               !panel(0x302,32,-.25f,63,2.1f,1.32f,.31f) ||
               !panel(0x303,63,2.1f,73.5f,3.9f,1.05f,.28f) ||
               !panel(0x304,73.5f,3.9f,76.25f,5.15f,.45f,.16f))return false;
            const float r=1.4f*cm;
            if(!capsule(hand,anchor,{add(guard,mul(up,r)),sub(end,mul(up,r)),r,0,true},node,units,key^0x202))return false;
            return guardStrips(guard,thin,wide,cm,[&](unsigned index,const contact_runtime::Capsule &strip){
                return capsule(hand,anchor,strip,node,units,key^(0x40f+index));
            });
        }
        // These are physical outer endpoints. A capsule extends by its radius
        // beyond its axis, so inset the axis before publishing the rounded ends.
        const V intoHilt=mul(hilt,1.f/length(hilt));
        const float bladeRadius=2.f*cm, gripRadius=1.8f*cm;
        return capsule(hand,anchor,{guard,add(tip,mul(intoHilt,bladeRadius)),bladeRadius},node,units,key^0x101) &&
               capsule(hand,anchor,{guard,sub(end,mul(intoHilt,gripRadius)),gripRadius,0,true},node,units,key^0x202);
    }
    bool geometry(const float *published,const float *node,float units,contact_runtime::Frame &frame,
                  const float *candidate=nullptr)const{
        using namespace contact_constraints;
        if(!active()||!shapeValid||published!=buffer)return false;
        const float *pose=candidate?candidate:published;
        contact_pose::Basis world;if(!world.set(node,units))return false;
        for(unsigned h=0;h<2;++h){
            if(kinds[h]&&!shapeCount[h])return false; // never advertise unadapted held geometry as empty
            for(unsigned i=0;i<shapeCount[h];++i){
                const auto &s=shapes[h][i];contact_pose::Basis root;
                if(!root.set(pose+size_t(s.anchor)*16,units)||
                   fabsf(std::sqrt(root.square*world.square)/units-s.rootScale)>s.rootScale*.001f)return false;
                auto &out=frame.hand[h].weapon[i];
                const auto point=[&](V p){return contact_scene::worldPoint(contact_scene::worldPoint(p,
                    pose+size_t(s.anchor)*16,{},1),node,{},units);};
                out={point(s.local.a),point(s.local.b),s.local.radius,s.local.lengthBound,s.local.gripHardware};
                // All sword publishers put the handle immediately after the
                // cutting section, before the separate guard strips.
                if(frame.swinging&&frame.playerBlade&&h==frame.holder&&out.gripHardware&&
                   i&&!shapes[h][i-1].local.gripHardware&&(has(h,Sword)||has(h,TrainingSword)))
                    out.swingForearm=uint8_t(1u<<h);
                const V w=s.local.halfWidth;
                if(dot(w,w)>0){
                    const float *joint=pose+size_t(s.anchor)*16;
                    const V model{w.x*joint[0]+w.y*joint[4]+w.z*joint[8],w.x*joint[1]+w.y*joint[5]+w.z*joint[9],w.x*joint[2]+w.y*joint[6]+w.z*joint[10]};
                    out.halfWidth={ (model.x*node[0]+model.y*node[4]+model.z*node[8])/units,
                        (model.x*node[1]+model.y*node[5]+model.z*node[9])/units,
                        (model.x*node[2]+model.y*node[6]+model.z*node[10])/units};
                }
                if(!finite(out.a)||!finite(out.b)||length(sub(out.b,out.a))>out.lengthBound+1e-5f)return false;
            }
            frame.hand[h].weapons=shapeCount[h];
        }
        return true;
    }
    bool held(avatar_rig::Owner now,uint32_t frame,const float *pose,const fbik::Arm arms[2],
              contact_pose::Held out[2],uint64_t identity[2]){
        out[0]={};out[1]={};identity[0]=identity[1]=0;
        if(!matches(now,frame,pose)||!arms)return false;
        for(unsigned h=0;h<2;++h){
            if(arms[h].sh<=0||arms[h].sh>=owner.joints||arms[h].hand<=0||arms[h].hand>=owner.joints)return false;
        }
        for(unsigned h=0;h<2;++h){
            unsigned n=0;uint64_t hash=1469598103934665603ull;
            for(unsigned i=0;i<sizes[h];++i){
                const unsigned j=joints[h][i];
                hash=(hash^j)*1099511628211ull;
                if(under(parents,j,arms[h].hand))continue; // already carried by contact_pose
                if(under(parents,j,arms[0].sh)||under(parents,j,arms[1].sh))return false;
                extra[h][n++]=uint16_t(j);
            }
            out[h]={extra[h],n};
            if(kinds[h])identity[h]=(hash^kinds[h])*1099511628211ull;
        }
        return true;
    }
};
}

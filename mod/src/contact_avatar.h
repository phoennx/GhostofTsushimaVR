#pragma once
#include "contact_sword_path.h"
#include "contact_pose.h"
#include "contact_arm_egress.h"
#include "tsushimavr_self_geometry.h"
#include "fingers.h"
#include <array>

// Body-only geometry from positively identified skeletal chains. No attached
// item bounds, hand descendants, highest-joint guesses or native broadphase
// actor shapes are used. Weapon contacts never move this body or its camera.
namespace contact_avatar {
using namespace contact_scene;
struct Head {
    int neck=-1,head=-1,count=0;V local{},baseLocal{};
    bool capture(const float *pose,int n,const int16_t *parents,int neckJoint,int headJoint,
                 const float *node,float units,int stableAncestor=-1);
};
struct Rig {
    uintptr_t owner=0;uint64_t epoch=0,time=0;
    const float *pose=nullptr,*node=nullptr;const int16_t *parents=nullptr;int count=0;
    const fbik::Arm *arms=nullptr;const fbik::Leg *legs=nullptr;
    float units=0;V originNative{};Kind kind=Kind::Player;const Head *head=nullptr;bool independentLimbs=false;unsigned trackedHands=3;
    const contact_runtime::Frame *seatedGrip=nullptr;
    bool openingGrip=false;
};
constexpr float forearmRadiusRatio=.13f;
struct Part {V a{},b{};float radius=0;unsigned mask=3;};
struct Geometry {std::array<Part,10> part{};unsigned count=0;};
inline bool ancestor(const int16_t *parents,int count,int parent,int child){
    if(parent<0||child<0||parent>=count||child>=count||parent==child)return false;
    for(int j=parents[child];j>=0;j=parents[j])if(j==parent)return true;
    return false; // caller first checks the ordered parent table
}
inline bool Head::capture(const float *pose,int n,const int16_t *parents,int neckJoint,int headJoint,
                          const float *node,float units,int stableAncestor){
    *this={};contact_pose::Basis basis,body;
    if(!pose||!parents||n<=0||n>fbik::MAXJ||!fbik::parentsOk(parents,n)||
       headJoint<0||headJoint>=n||!fbik::shownJ(pose,headJoint)||!body.set(node,units))return false;
    const auto b=fbik::P(pose,headJoint);
    const auto select=[&](int candidate){
        if(!ancestor(parents,n,candidate,headJoint)||!basis.set(pose+size_t(candidate)*16,1))return false;
        const auto a=fbik::P(pose,candidate);const V delta{b[0]-a[0],b[1]-a[1],b[2]-a[2]};
        const float height=body.metres(length(delta));
        if(!finite(delta)||height<.08f||height>.5f)return false;
        // The anatomical neck may itself be among the collapsed head joints.
        // Preserve BOTH native capsule endpoints relative to a surviving ancestor;
        // using that ancestor as the capsule base would enlarge the head to torso size.
        const int anchor=stableAncestor>=0?stableAncestor:candidate;
        if(anchor!=candidate&&!ancestor(parents,n,anchor,candidate))return false;
        if(!basis.set(pose+size_t(anchor)*16,1))return false;
        const auto origin=fbik::P(pose,anchor);
        neck=anchor;head=headJoint;count=n;
        baseLocal=basis.modelVector({a[0]-origin[0],a[1]-origin[1],a[2]-origin[2]});
        local=basis.modelVector({b[0]-origin[0],b[1]-origin[1],b[2]-origin[2]});
        return finite(local)&&finite(baseLocal);
    };
    if(select(neckJoint))return true;
    // A legacy head-hiding target can be an unrelated joint (the saved adult
    // target can even follow the head in index order). It is not an anatomical
    // neck. Use only the positively identified head's OWN native ancestors.
    for(int candidate=parents[headJoint];candidate>=0;candidate=parents[candidate])
        if(select(candidate))return true;
    *this={};return false;
}
struct HandVolume {
    static_assert(2+fing::MAXF*(fing::MAXC+1)<=contact_scene::HandShape::capacity);
    bool ready=false;int wrist=-1;V center{};float radius=0,scale=0;
    struct Endpoint{int joint=-1,previous=-1;bool thumb=false;};Endpoint endpoints[64]{};unsigned n=0;
    // A fixed bind-space volume avoids resetting a continuous sweep whenever
    // the fingers curl or floating-point wrist rotation changes its AABB.
    bool capture(const float *pose,int count,const int16_t *parents,const fing::Hand &fingers,
                 const float *node,float units){
        *this={};contact_pose::Basis body,hand;
        if(!pose||!parents||count<=0||count>fbik::MAXJ||!fbik::parentsOk(parents,count)||
           !fingers.ok||fingers.hand<0||fingers.hand>=count||fingers.nf<1||fingers.nf>fing::MAXF||
           fingers.nq<1||fingers.nq>fing::MAXH||!body.set(node,units)||
           !hand.set(pose+size_t(fingers.hand)*16,units))return false;
        V points[64]{};unsigned size=1;wrist=fingers.hand;
        for(int finger=0;finger<fingers.nf;++finger){
            const auto &chain=fingers.f[finger];
            if(chain.first<0||chain.n>fing::MAXC||chain.n-chain.first<2)return false;
            for(int k=chain.first;k<chain.n;++k){
                const int j=chain.j[k];int slot=-1;
                if(size>=63||!ancestor(parents,count,wrist,j))return false;
                for(int s=1;s<fingers.nq;++s)if(fingers.q[s]==j&&fingers.isF[s]){if(slot>=0)return false;slot=s;}
                if(slot<0||(k>chain.first&&!ancestor(parents,count,chain.j[k-1],j)))return false;
                const auto &p=fingers.rel[slot];points[size++]={p.t[0],p.t[1],p.t[2]};
                if(!finite(points[size-1]))return false;endpoints[n++]={j,-1,chain.thumb};
            }
            // Extend beyond the final phalanx base to include its visible tip.
            points[size]=add(points[size-1],mul(sub(points[size-1],points[size-2]),.75f));++size;
            endpoints[n++]={chain.j[chain.n-1],chain.j[chain.n-2]};
        }
        V minimum{},maximum{};
        for(unsigned i=1;i<size;++i)for(unsigned a=0;a<3;++a){
            minimum[a]=std::min(minimum[a],points[i][a]);
            maximum[a]=std::max(maximum[a],points[i][a]);
        }
        center=mul(add(minimum,maximum),.5f);float localRadius=0;
        for(unsigned i=0;i<size;++i)localRadius=std::max(localRadius,length(sub(points[i],center)));
        scale=std::sqrt(hand.square*body.square)/units;radius=localRadius*scale+.02f;
        ready=finite(center)&&std::isfinite(radius)&&radius>=.02f&&radius<=.20f;return ready;
    }
    bool apply(const float *pose,int count,const float *node,float units,contact_runtime::Hand &out)const{
        out=contact_runtime::Hand();contact_pose::Basis body,hand;
        if(!ready||!pose||wrist<0||wrist>=count||!body.set(node,units)||
           !hand.set(pose+size_t(wrist)*16,units))return false;
        const float nowScale=std::sqrt(hand.square*body.square)/units;
        if(fabsf(nowScale-scale)>scale*.001f)return false; // rig/scale change needs new ownership epoch
        const auto hp=pose+size_t(wrist)*16;
        const auto local=worldPoint(center,hp,{},1);
        const auto palm=worldPoint(local,node,{},units);
        const V wristPosition=worldPoint({hp[12],hp[13],hp[14]},node,{},units);
        auto &shape=out.shape;
        // Grip contact follows the rendered wrist frame even as its fingers curl.
        contact_geometry::normal(body.worldVector(hand.worldVector({1,0,0})),shape.palmAxis);
        contact_geometry::normal(body.worldVector(hand.worldVector({0,1,0})),shape.palmAcross);
        const V wristOffset=sub(wristPosition,palm);
        // The palm is a thin fan between wrist and knuckles, rather than
        // a ball as thick as the hand is wide. Fit its heel to the long
        // fingers of this pose, independently of the thumb and fingertip curl.
        shape.addPad(wristOffset,.024f);
        shape.addPad(mul(wristOffset,.4f),.019f,0);
        V bases{};unsigned longFingers=0;
        // Confirm the posed fingers fit the bound; a wrong analysis or an
        // unusual authored pose cannot silently leave uncovered fingertips.
        for(unsigned i=0;i<n;++i){
            const auto &e=endpoints[i];if(e.joint<0||e.joint>=count||e.previous>=count)return false;
            const auto p=fbik::P(pose,e.joint);V at{p[0],p[1],p[2]};
            if(e.previous>=0){const auto q=fbik::P(pose,e.previous);at=add(at,mul(sub(at,{q[0],q[1],q[2]}),.75f));}
            at=worldPoint(at,node,{},units);
            if(!finite(at)||length(sub(at,palm))>radius)return false;
            // Each independently bent phalanx needs its own link. Connecting
            // the knuckle directly to the distal joint cuts through a curled
            // finger and misses the middle knuckle against a post or hilt.
            const bool first=!i || endpoints[i-1].previous>=0;
            const bool last=i+1<n && endpoints[i+1].previous>=0;
            if(first&&!e.thumb){bases=add(bases,sub(at,palm));++longFingers;}
            const float padRadius=first?.0125f:(e.previous>=0?.0085f:(last?.0095f:.0105f));
            shape.addPad(sub(at,palm),padRadius,first?1:int(shape.count)-1);
        }
        if(longFingers>=2){
            auto &heel=shape.pads[1];
            heel.offset=add(mul(wristOffset,.45f),mul(bases,.55f/longFingers));
            shape.bound=std::max(shape.bound,length(heel.offset)+heel.radius);
        }
        out.valid=true;out.wrist=wristPosition;
        out.palm=palm;out.radius=radius;return finite(out.wrist)&&finite(out.palm);
    }
};
using contact_runtime::axisToBladePanel;
// A sword may be pressed between the measured chest and real scenery. A
// translation alone can be cancelled at arm's length. Move the welded grasp
// along the wall and rotate it about that face, whose clearance is preserved.
// Return the shortest local wrist translation that separates the actual hilt
// fitting from the measured ribcage while staying on the free side of the wall.
// A weighted wrist/roll decision can use this displacement; the complete posed
// hand, blade, torso and swept scenery still have to accept the result.
inline bool hiltChestDisplacement(const contact_runtime::Capsule &fitting,const Part &chest,
                                  V wallNormal,V wrist,V &movement,float &depth){
    V gap{},onChest{};
    const bool round=length(fitting.halfWidth)<.00001f;
    const V chestAxis=sub(chest.b,chest.a);
    if(round){
        float onFitting=0,onBody=0;
        gap=closestLinks(fitting.a,fitting.b,chest.a,chest.b,onFitting,onBody);
        onChest=add(chest.a,mul(chestAxis,onBody));
    }else{
        Touch touch;
        if(roundedPanel(chest.a,chest.b,chest.radius+.001f,fitting.a,fitting.b,
                        fitting.halfWidth,fitting.radius,touch)!=Status::Hit)return false;
        if(!axisToBladePanel(chest.a,chest.b,fitting,gap,onChest)){
            // The axis pierces the fitting. Use the side on which the tracked
            // wrist sits, instead of inventing a left or right ejection.
            onChest=closestSegment(wrist,chest.a,chest.b);gap={};
        }
    }
    const float distance=length(gap),radius=chest.radius+fitting.radius+.0025f;
    if(!finite(gap)||!std::isfinite(radius)||radius<=0||distance>=radius-.0015f)return false;
    depth=radius-distance;
    V direction;
    const float wallDistance=dot(gap,wallNormal);
    if(wallDistance>=0&&contact_geometry::normal(gap,direction)){
        movement=mul(direction,std::min(.08f,depth));return true;
    }
    // The shortest straight-out direction crosses the wall. Solve for the
    // tangent displacement on the contact plane, including the quadratic term.
    // A first-order normal projection fails at a face-on pinch.
    const V planar=sub(gap,mul(wallNormal,wallDistance));
    if(!contact_geometry::normal(planar,direction)){
        const V wristSide=sub(wrist,onChest);
        if(!contact_geometry::normal(sub(wristSide,mul(wallNormal,dot(wristSide,wallNormal))),direction))return false;
    }
    const float tangent=std::sqrt(std::max(0.f,radius*radius-wallDistance*wallDistance))-length(planar);
    movement=mul(direction,std::clamp(tangent,0.f,.08f));return length(movement)>.00001f;
}
// Project a tracked rigid grip against the measured torso and the sampled plane
// in translation and angular displacement. Distal material has its true lever
// about the wrist. Fingers and the pommel do not acquire artificial radii.
inline bool rigidChestStep(const contact_runtime::Hand &hand,const Geometry &body,V origin,V wallPoint,V wallNormal,
                           unsigned holder,V &shift,V &spin){
    if(!hand.valid||holder>1||!unit(wallNormal)||!body.count||hand.weapons>8)return false;
    struct Constraint{V normal,angular;float amount;};
    Constraint constraints[120];unsigned used=0;bool penetrating=false;
    const auto enter=[&](V normal,V point,float amount){
        if(used<120&&unit(normal)&&finite(point)&&std::isfinite(amount)){
            constraints[used++]={normal,cross(sub(point,hand.wrist),normal),amount};
        }
    };
    const auto obstacle=[&](V a,V b,float radius,V width,const Part &part){
        const V x=add(origin,part.a),y=add(origin,part.b);
        V nearest{},onObstacle{};
        if(length(width)>.00001f){
            contact_runtime::Capsule piece{};piece.a=a;piece.b=b;piece.radius=radius;piece.halfWidth=width;
            if(!axisToBladePanel(x,y,piece,nearest,onObstacle))return;
        }else{
            float u,v;nearest=closestLinks(a,b,x,y,u,v);onObstacle=add(x,mul(sub(y,x),v));
        }
        const float gap=length(nearest);
        V normal;
        if(!contact_geometry::normal(nearest,normal))return;
        const float depth=part.radius+radius+.0025f-gap;
        if(depth<-.009f)return;
        if(depth>0)penetrating=true;
        enter(normal,add(onObstacle,nearest),depth);
    };
    const auto watchWall=[&](V point,float radius){
        const float gap=dot(sub(point,wallPoint),wallNormal)-radius;
        if(gap<.075f)enter(wallNormal,point,.0013f-gap);
    };
    for(unsigned p=0;p<hand.weapons;++p){
        const auto &item=hand.weapon[p];
        obstacle(item.a,item.b,item.radius,item.halfWidth,body.part[0]);
        if(item.gripHardware){
            for(unsigned j:{1u,5u})if(j<body.count)obstacle(item.a,item.b,item.radius,item.halfWidth,body.part[j]);
        }
        for(V station:{item.a,item.b}){
            watchWall(add(station,item.halfWidth),item.radius);watchWall(sub(station,item.halfWidth),item.radius);
        }
    }
    const auto palm=[&](V a,V b,float radius){obstacle(a,b,radius,{},body.part[0]);};
    if(hand.palmTracked){
        if(!hand.shape.count)palm(hand.palm,hand.palm,hand.radius);
        for(unsigned i=0;i<hand.shape.count;++i){
            const auto &pad=hand.shape.pads[i];const V tip=add(hand.palm,pad.offset);
            if(pad.parent>=0&&unsigned(pad.parent)<i){
                const auto &base=hand.shape.pads[pad.parent];
                palm(add(hand.palm,base.offset),tip,std::min(base.radius,pad.radius));
                if(pad.radius<=base.radius)continue;
            }
            palm(tip,tip,pad.radius);
        }
    }
    if(!penetrating||!used)return false;
    const V shoulder=add(hand.wrist,hand.reach.center);
    V inside;
    if(hand.reach.radius>0&&contact_geometry::normal(hand.reach.center,inside))
        enter(inside,hand.wrist,length(hand.reach.center)-hand.reach.radius);
    const float massRadius=std::clamp(length(sub(hand.palm,hand.wrist))+.025f,.045f,.085f);
    const float inertia=1.f/(massRadius*massRadius);
    shift={};spin={};
    for(unsigned pass=0;pass<7;++pass){
        float worst=0;
        for(unsigned j=0;j<used;++j){
            const auto &c=constraints[j];
            const float missing=c.amount-dot(shift,c.normal)-dot(spin,c.angular);
            if(missing<=.0001f)continue;
            const float impulse=missing/(1.f+inertia*dot(c.angular,c.angular));
            shift=add(shift,mul(c.normal,impulse));spin=add(spin,mul(c.angular,impulse*inertia));
            worst=std::max(worst,missing);
        }
        if(worst<.00025f)break;
    }
    const float gain=std::min({1.f,.055f/std::max(.055f,length(shift)),.12f/std::max(.12f,length(spin))});
    shift=mul(shift,gain);spin=mul(spin,gain);return finite(shift)&&finite(spin);
}
// Resolve a new pommel contact while keeping the planted material point fixed.
// The caller rechecks both moving arms, the sword and the world after applying this step.
inline bool plantedHiltStep(const contact_runtime::Hand &prior,const contact_runtime::Hand &hand,
                            const contact_runtime::Hand &open,const contact_scene::Scene &current,
                            uint64_t upper,uint64_t lower,uint64_t torso,V fixed,
                            const contact_constraints::Hit &stop,V &turn,float &bendStep){
    const V shoulder=add(open.wrist,open.reach.center);V armAxis;
    if(!contact_geometry::normal(sub(open.wrist,shoulder),armAxis))return false;
    const V elbowAxis=contact_geometry::cross(armAxis,sub(open.elbow,shoulder));
    struct Constraint {V angle;float bend,depth;};
    Constraint contacts[100];unsigned used=0;bool needed=false;
    const auto enter=[&](V moment,float bend,float need){
        if(used<100&&finite(moment)&&std::isfinite(bend)&&std::isfinite(need)){
            contacts[used++]={moment,bend,need};needed|=need>0;
        }
    };
    // Preserve the old separating plane and the new endpoint contact.
    for(const auto &ptr:current.surfaces){
        if(!ptr||!ptr->bodyHistory||(ptr->id!=upper&&ptr->id!=lower&&ptr->id!=torso))continue;
        const auto &limb=*ptr;
        for(unsigned k=0;k<hand.weapons;++k){
            auto oldPiece=prior.weapon[k],endPiece=hand.weapon[k];if(!oldPiece.gripHardware)continue;
            oldPiece.a=sub(oldPiece.a,current.origin);oldPiece.b=sub(oldPiece.b,current.origin);
            endPiece.a=sub(endPiece.a,current.origin);endPiece.b=sub(endPiece.b,current.origin);
            const auto beforeA=limb.bodyPreviousA,beforeB=limb.bodyPreviousB;
            V apart{},onPreviousBody{};float itemAt=0,bodyAt=0;
            if(length(oldPiece.halfWidth)>.00001f){
                if(!contact_avatar::axisToBladePanel(beforeA,beforeB,oldPiece,apart,onPreviousBody))continue;
            }else apart=contact_scene::closestLinks(oldPiece.a,oldPiece.b,beforeA,beforeB,itemAt,bodyAt);
            V n;if(!contact_geometry::normal(apart,n))continue;
            if(length(apart)-oldPiece.radius-limb.bodyPreviousRadius>.008f)continue;
            const V rail=mul(endPiece.halfWidth,dot(endPiece.halfWidth,n)>0?-1.f:1.f);
            const bool useA=dot(sub(endPiece.a,endPiece.b),n)<0;
            const V mat=add(useA?endPiece.a:endPiece.b,rail);
            const bool bodyA=dot(sub(limb.a,limb.b),n)>0;
            const V bone=bodyA?limb.a:limb.b;
            const float needed=.0015f+endPiece.radius+limb.radius-dot(sub(mat,bone),n);
            const bool usesElbow=(limb.id==upper&&!bodyA)||(limb.id==lower&&bodyA);
            if(needed>-.004f)
                enter(contact_geometry::cross(sub(mat,sub(fixed,current.origin)),n),usesElbow?-dot(n,elbowAxis):0.f,needed);
        }
        {
            const V x=limb.a,y=limb.b;
            for(unsigned k=0;k<hand.weapons;++k){
                auto w=hand.weapon[k];if(!w.gripHardware)continue;
                w.a=sub(w.a,current.origin);w.b=sub(w.b,current.origin);
                float along=0;V gap{},limbPoint{};
                if(length(w.halfWidth)>.00001f){
                    if(!contact_avatar::axisToBladePanel(x,y,w,gap,limbPoint))continue;
                    const V link=sub(y,x);along=std::clamp(dot(sub(limbPoint,x),link)/std::max(.00000001f,dot(link,link)),0.f,1.f);
                }else{
                    float onW;gap=contact_scene::closestLinks(w.a,w.b,x,y,onW,along);limbPoint=add(x,mul(sub(y,x),along));
                }
                V n;if(!contact_geometry::normal(gap,n))continue;
                const float miss=limb.radius+w.radius+.0015f-length(gap);
                if(miss<-.007f)continue;
                const V lever=sub(add(limbPoint,gap),sub(fixed,current.origin));
                const float motion=limb.id==upper?along:limb.id==lower?1-along:0;
                enter(contact_geometry::cross(lever,n),-motion*dot(n,elbowAxis),miss);
            }
        }
    }
    for(unsigned k=0;k<hand.weapons;++k){
        const auto &w=hand.weapon[k];
        for(V at:{w.a,w.b})for(float rail:{-1.f,1.f}){
            const auto corner=add(at,mul(w.halfWidth,rail));const float gap=dot(sub(corner,stop.point),stop.normal)-w.radius;
            if(gap<.03f)enter(contact_geometry::cross(sub(corner,fixed),stop.normal),0,.0008f-gap);
        }
    }
    if(!needed||!used)return false;
    turn={};bendStep=0;
    // Solve one angular step for the sword and one bend about the free arm.
    for(unsigned it=0;it<12;++it)for(unsigned q=0;q<used;++q){
        const auto &c=contacts[q];float deficit=c.depth-dot(c.angle,turn)-c.bend*bendStep;
        if(deficit<=.00001f)continue;
        const float size=dot(c.angle,c.angle)+4.f*c.bend*c.bend;if(size<.0000001f)continue;
        const float f=deficit/size;turn=add(turn,mul(c.angle,f));bendStep+=4.f*c.bend*f;
    }
    const float gain=std::min({1.f,.08f/std::max(.08f,length(turn)),.18f/std::max(.18f,std::fabs(bendStep))});
    turn=mul(turn,gain);bendStep*=gain;
    return length(turn)>.000001f;
}

// Derive one small rigid step from the two actual wrist reaches, torso and
// planted steel. Limits apply to the solve step, not to the measured rig.
inline bool seatedBladeStep(const contact_runtime::Hand &hand,const V wrists[2],const V shoulders[2],
                            const float reaches[2],const Part &chest,const Hit &wall,V pivot,const contact_runtime::Hand &prior,const Part *oldChest,
                            V &translation,V &rotation,float &worst,const contact_runtime::Frame *heldHands=nullptr,const fbik::Rot *orientation=nullptr,const contact_runtime::Frame *previousHands=nullptr){
    struct Constraint{V normal,moment;float missing;};
    Constraint limits[2+8*6+HandShape::capacity*8];unsigned count=0;worst=0;
    const auto keep=[&](V point,V normal,float missing){
        if(missing<=-.018f||count==std::size(limits))return;
        limits[count++]={normal,cross(sub(point,pivot),normal),missing};
        worst=std::max(worst,missing);
    };
    for(unsigned side=0;side<2;++side){
        V axis;const auto span=sub(shoulders[side],wrists[side]);
        if(normal(span,axis))keep(wrists[side],axis,length(span)-reaches[side]+.001f);
    }
    // A gripping finger may pass into the chest as the shoulder and sword move
    // together. Keep its last separating plane, then sweep the actual placed pair.
    if(heldHands&&orientation&&heldHands->holder<2){
        const auto &raw=heldHands->hand[heldHands->holder];
        const auto place=[&](V point){return add(hand.wrist,contact_runtime::BladeTurn::rotate(*orientation,sub(point,raw.wrist)));};
        for(unsigned side=0;side<2;++side){
            const auto &palm=heldHands->hand[side];
            if(!heldHands->hands||!palm.valid||!palm.palmTracked)continue;
            MovingLink links[HandShape::capacity*2];
            const unsigned used=handLinks(&palm.shape,&palm.shape,palm.palm,palm.palm,palm.radius,links);
            MovingLink previousLinks[HandShape::capacity*2];unsigned previousUsed=0;
            if(previousHands&&oldChest){
                const auto &earlier=previousHands->hand[side];
                bool matching=previousHands->hands&&earlier.valid&&earlier.palmTracked&&earlier.shape.count==palm.shape.count;
                for(unsigned i=0;matching&&i<palm.shape.count;++i){
                    const auto &current=palm.shape.pads[i],&old=earlier.shape.pads[i];
                    matching=current.parent==old.parent;
                    if(matching&&current.parent>=0&&unsigned(current.parent)<i){
                        const unsigned parent=unsigned(current.parent);
                        matching=(current.radius>palm.shape.pads[parent].radius)==(old.radius>earlier.shape.pads[parent].radius);
                    }
                }
                if(matching)previousUsed=handLinks(&earlier.shape,&earlier.shape,earlier.palm,earlier.palm,earlier.radius,previousLinks);
            }
            for(unsigned k=0;k<used;++k){
                const V start=place(links[k].a),end=place(links[k].b);float along=0,q=0;
                if(previousUsed==used&&oldChest){
                    const auto &previousLink=previousLinks[k];float u=0,v=0;
                    const V before=closestLinks(previousLink.a,previousLink.b,oldChest->a,oldChest->b,u,v);
                    V n;
                    if(normal(before,n)&&length(before)-previousLink.radius-oldChest->radius<.018f){
                        const V body=dot(sub(chest.a,chest.b),n)>0?chest.a:chest.b;
                        const V finger=dot(sub(start,end),n)<0?start:end;
                        keep(finger,n,chest.radius+links[k].radius+.003f-dot(sub(finger,body),n));
                    }
                }
                const V separation=closestLinks(start,end,chest.a,chest.b,along,q);
                const float depth=links[k].radius+chest.radius+.0025f-length(separation);
                V outward;if(depth>-.008f&&normal(separation,outward))keep(add(start,mul(sub(end,start),along)),outward,depth);
            }
        }
    }
    for(unsigned k=0;k<hand.weapons;++k){
        const auto &piece=hand.weapon[k];V away{},onChest{};
        if(oldChest&&k<prior.weapons){
            const auto &old=prior.weapon[k];V before{},point{};
            if(length(old.halfWidth)>.00001f){
                axisToBladePanel(oldChest->a,oldChest->b,old,before,point);
            }else{
                float u=0,v=0;before=closestLinks(old.a,old.b,oldChest->a,oldChest->b,u,v);
            }
            V n;
            if(normal(before,n)&&length(before)-old.radius-oldChest->radius<.018f){
                const V body=dot(sub(chest.a,chest.b),n)>0?chest.a:chest.b;
                const V cap=dot(sub(piece.a,piece.b),n)<0?piece.a:piece.b;
                const V corner=add(cap,mul(piece.halfWidth,dot(piece.halfWidth,n)>0?-1.f:1.f));
                keep(corner,n,chest.radius+piece.radius+.003f-dot(sub(corner,body),n));
            }
        }
        if(length(piece.halfWidth)>.00001f){
            if(!axisToBladePanel(chest.a,chest.b,piece,away,onChest))return false;
        }else{
            float onBlade=0,along=0;
            away=closestLinks(piece.a,piece.b,chest.a,chest.b,onBlade,along);
            onChest=add(chest.a,mul(sub(chest.b,chest.a),along));
        }
        V normalToBody;
        if(normal(away,normalToBody))keep(add(onChest,away),normalToBody,chest.radius+piece.radius+.0025f-length(away));
        for(V end:{piece.a,piece.b})for(float side:{-1.f,1.f}){
            const V corner=add(end,mul(piece.halfWidth,side));
            keep(corner,wall.normal,.002f+piece.radius-dot(sub(corner,wall.point),wall.normal));
        }
    }
    translation={};rotation={};
    for(unsigned iteration=0;iteration<15;++iteration)for(unsigned k=0;k<count;++k){
        const auto &c=limits[k];const float error=c.missing-dot(c.normal,translation)-dot(c.moment,rotation);
        if(error<=.00001f)continue;
        const float step=error/(dot(c.normal,c.normal)+10.f*dot(c.moment,c.moment));
        translation=add(translation,mul(c.normal,step));rotation=add(rotation,mul(c.moment,10.f*step));
    }
    const float gain=std::min({1.f,.20f/std::max(.20f,length(rotation)),.06f/std::max(.06f,length(translation))});
    translation=mul(translation,gain);rotation=mul(rotation,gain);
    return finite(translation)&&finite(rotation);
}

// Translate a rigid grasp out of Jin's current ribcage using the actual
// palmar points and the links between finger pads. A free hand stays separate.
inline bool graspChestRelief(const contact_runtime::Frame &grip,const Part &chest,V &shift){
    shift={};
    if(grip.holder>1||!finite(chest.a)||!finite(chest.b)||!std::isfinite(chest.radius)||chest.radius<=.001f)return false;
    float worst=.0001f;
    contact_scene::MovingLink links[contact_scene::HandShape::capacity*2];
    for(unsigned h=0;h<2;++h){
        if(h!=grip.holder&&!grip.support)continue;
        const auto &hand=grip.hand[h];
        if(!hand.valid||!hand.palmTracked||hand.shape.count>std::size(hand.shape.pads))continue;
        const auto count=contact_scene::handLinks(&hand.shape,&hand.shape,hand.palm,hand.palm,hand.radius,links);
        for(unsigned i=0;i<count;++i){
            const auto &link=links[i];
            float onHand,onChest;
            const V gap=closestLinks(link.a,link.b,chest.a,chest.b,onHand,onChest);
            const float depth=chest.radius+link.radius+.0025f-length(gap);
            V outside;
            if(depth>worst&&contact_geometry::normal(gap,outside)){
                shift=mul(outside,std::min(.08f,depth));worst=depth;
            }
        }
    }
    return worst>.0001f;
}

inline bool bladeChestRelief(const contact_runtime::Hand &hand,const Part &chest,V wallNormal,V &movement,float &angle,bool includeHilt=false,bool includeHandSkin=false){
    movement={};angle=0;
    if(!hand.valid||hand.weapons>8||!finite(chest.a)||!finite(chest.b)||
       !std::isfinite(chest.radius)||chest.radius<=0||!unit(wallNormal))return false;
    float worst=.0001f;
    contact_constraints::Plane constraints[60];unsigned occupied=0;
    const auto observe=[&](V push,float depth){
        V normal;
        if(depth<=.0001f||!contact_geometry::normal(push,normal))return;
        if(occupied<59)constraints[occupied++]={normal,length(push)};
        if(depth>worst){movement=push;angle=0;worst=depth;}
    };
    for(unsigned i=0;i<hand.weapons;++i){
        const auto &blade=hand.weapon[i];
        if(blade.gripHardware){
            if(includeHilt){
                V push{};float depth=0;
                if(hiltChestDisplacement(blade,chest,wallNormal,hand.wrist,push,depth))observe(push,depth);
            }
            continue;
        }
        if(length(blade.halfWidth)<.00001f)continue;
        Touch touch;
        if(roundedPanel(chest.a,chest.b,chest.radius+.001f,blade.a,blade.b,blade.halfWidth,blade.radius,touch)!=Status::Hit)continue;
        V separation{},axisPoint{},outward;
        if(!axisToBladePanel(chest.a,chest.b,blade,separation,axisPoint)||!contact_geometry::normal(separation,outward))continue;
        const float depth=chest.radius+blade.radius+.0025f-length(separation);
        if(depth<=worst)continue;
        V free=sub(outward,mul(wallNormal,std::min(0.f,dot(outward,wallNormal))));
        if(!contact_geometry::normal(free,free))continue;
        const float efficiency=dot(free,outward);if(efficiency<.1f)continue;
        movement=mul(free,std::min(.08f,depth/efficiency));
        const V lever=sub(add(separation,axisPoint),hand.wrist);
        const float angularGain=dot(outward,cross(wallNormal,lever));
        angle=std::abs(angularGain)>.003f?std::clamp(depth/angularGain,-.25f,.25f):0.f;
        worst=depth;
    }
    if(includeHandSkin&&hand.palmTracked){
        const auto padRelief=[&](V a,V b,float radius){
            contact_runtime::Capsule shape{};shape.a=a;shape.b=b;shape.radius=radius;
            V push{};float depth=0;
            if(hiltChestDisplacement(shape,chest,wallNormal,hand.wrist,push,depth))observe(push,depth);
        };
        if(!hand.shape.count)padRelief(hand.palm,hand.palm,hand.radius);
        for(unsigned i=0;i<hand.shape.count;++i){
            const auto &pad=hand.shape.pads[i];const V tip=add(hand.palm,pad.offset);
            if(pad.parent>=0&&unsigned(pad.parent)<i){
                const auto &base=hand.shape.pads[pad.parent];
                padRelief(add(hand.palm,base.offset),tip,std::min(base.radius,pad.radius));
                if(pad.radius<=base.radius)continue;
            }
            padRelief(tip,tip,pad.radius);
        }
    }
    if(occupied>1&&includeHilt){
        constraints[occupied++]={wallNormal,0};V common{};
        if(contact_constraints::project(common,constraints,occupied)&&length(common)<.12f){
            movement=common;angle=0;
        }
    }
    return worst>.0001f;
}
inline bool geometry(const Rig &r,Geometry &out){
    out={};contact_pose::Basis basis;
    if(!r.owner||r.owner>0x0000ffffffffffffull||!r.epoch||!r.time||!r.pose||!r.node||
       !r.parents||!r.arms||!r.legs||r.count<=0||r.count>fbik::MAXJ||!finite(r.originNative)||
       (r.kind!=Kind::Player&&r.kind!=Kind::Living&&r.kind!=Kind::Other)||
       !fbik::parentsOk(r.parents,r.count)||!basis.set(r.node,r.units))return false;
    V shoulder[2]{},elbow[2]{},wrist[2]{},hip[2]{},knee[2]{},ankle[2]{};
    bool upperArm[2]{},lowerArm[2]{},thigh[2]{},shin[2]{};
    const auto point=[&](int j,V &p){
        if(j<0||j>=r.count)return false;
        const auto m=r.pose+size_t(j)*16;
        for(unsigned k=0;k<16;++k)if(!std::isfinite(m[k]))return false;
        // Bone positions are still useful when a skin joint is collapsed, but
        // a collapsed limb cannot establish a body-only chain by itself.
        if(!fbik::shownJ(r.pose,j))return false;
        p=worldPoint({m[12],m[13],m[14]},r.node,r.originNative,r.units);return finite(p);
    };
    for(unsigned h=0;h<2;++h){
        const auto &a=r.arms[h];const auto &l=r.legs[h];
        if(!ancestor(r.parents,r.count,a.clav,a.sh)||!point(a.sh,shoulder[h])||!point(l.hip,hip[h]))return false;
        upperArm[h]=(r.trackedHands&(1u<<h))&&ancestor(r.parents,r.count,a.sh,a.el)&&point(a.el,elbow[h]);
        lowerArm[h]=upperArm[h]&&ancestor(r.parents,r.count,a.el,a.hand)&&point(a.hand,wrist[h]);
        thigh[h]=ancestor(r.parents,r.count,l.hip,l.knee)&&point(l.knee,knee[h]);
        shin[h]=thigh[h]&&ancestor(r.parents,r.count,l.knee,l.foot)&&point(l.foot,ankle[h]);
        if(!r.independentLimbs&&(!lowerArm[h]||!shin[h]))return false;
    }
    // One actor's left/right chains cannot be aliases or descendants of each
    // other. Reject a wrong rig map rather than accidentally enclosing its gear.
    if(r.arms[0].sh==r.arms[1].sh||r.legs[0].hip==r.legs[1].hip||
       ancestor(r.parents,r.count,r.arms[0].sh,r.arms[1].sh)||
       ancestor(r.parents,r.count,r.arms[1].sh,r.arms[0].sh)||
       ancestor(r.parents,r.count,r.legs[0].hip,r.legs[1].hip)||
       ancestor(r.parents,r.count,r.legs[1].hip,r.legs[0].hip))return false;
    const auto middle=[](V a,V b){return mul(add(a,b),.5f);};
    const float width=length(sub(shoulder[0],shoulder[1]));
    const V pelvis=middle(hip[0],hip[1]),chest=middle(shoulder[0],shoulder[1]);
    const float torso=length(sub(chest,pelvis));
    if(width<.08f||width>1.5f||torso<.12f||torso>2.f)return false;
    // Deliberately bounded body proxies, scaled from this rig's dimensions.
    // These are collision volumes, not a claim of exact cloth/skin geometry.
    Geometry candidate;candidate.part[candidate.count++]={pelvis,chest,width*.42f,3};
    const auto limb=[&](bool measured,V a,V b,float ratio,unsigned mask){
        const float extent=length(sub(a,b));
        if(!measured||extent<.05f||extent>1.5f){
            if(!r.independentLimbs)return false;
            candidate.part[candidate.count++]={{},{},0,0};return true;
        }
        candidate.part[candidate.count++]={a,b,extent*ratio,mask};return true;
    };
    for(unsigned h=0;h<2;++h){
        const unsigned armsMask=r.kind==Kind::Player&&!r.independentLimbs?2u:3u;
        if(!limb(upperArm[h],shoulder[h],elbow[h],.18f,armsMask)||
           !limb(lowerArm[h],elbow[h],wrist[h],forearmRadiusRatio,armsMask)||
           !limb(thigh[h],hip[h],knee[h],.19f,3)||!limb(shin[h],knee[h],ankle[h],.13f,3))return false;
    }
    if(r.head){
        const auto &h=*r.head;contact_pose::Basis neckBasis;
        if(h.count!=r.count||!ancestor(r.parents,r.count,h.neck,h.head)||
           !neckBasis.set(r.pose+size_t(h.neck)*16,1))return false;
        // The head is deliberately collapsed before final IK. Reconstruct only
        // its collision proxy from a pre-hide, neck-relative sample; never unhide
        // or modify a skin joint. The final neck carries body motion and scale.
        const auto neck=r.pose+size_t(h.neck)*16;
        const V n=worldPoint(worldPoint(h.baseLocal,neck,{},1),r.node,r.originNative,r.units);
        const V top=worldPoint(worldPoint(h.local,neck,{},1),r.node,r.originNative,r.units);
        const V extent=sub(top,n);const float height=length(extent);
        if(!finite(n)||!finite(top)||height<.08f||height>.5f)return false;
        candidate.part[candidate.count++]={add(n,mul(extent,.4f)),add(n,mul(extent,.6f)),height*.4f,3};
    }
    out=candidate;return true;
}
inline bool frame(const Part &part,contact_motion::Frame &out){
    V axis;if(!normal(sub(part.b,part.a),axis))return false;
    V crossAxis=std::fabs(axis.z)<.9f?V{0,0,1}:V{0,1,0};
    V right;if(!normal(cross(crossAxis,axis),right))return false;
    out.origin=mul(add(part.a,part.b),.5f);out.axis[0]=mul(right,part.radius);
    out.axis[1]=mul(cross(axis,right),part.radius);out.axis[2]=mul(sub(part.b,part.a),.5f);return true;
}
// A forearm swivel keeps both endpoints of the arm fixed. Check the swept
// upper and lower arm before committing its new bend near scenery.
inline bool clearElbowPath(const Rig &rig,const float *before,unsigned side,float angle,
                           const Scene &scene,SweptBounds *tested,
                           const contact_runtime::Hand &oldHand,const contact_runtime::Hand &newHand){
    if(side>=2 || !before || !rig.pose || !rig.arms || !rig.node ||
       !std::isfinite(angle) || !std::isfinite(rig.units) || rig.units<=0)return false;
    const auto &arm=rig.arms[side];
    for(int j:{arm.sh,arm.el,arm.hand})if(j<0||j>=rig.count)return false;
    const auto joint=[&](const float *pose,int j){
        const float *p=fbik::P(pose,j);
        return worldPoint({p[0],p[1],p[2]},rig.node,{},rig.units);
    };
    const V old=joint(before,arm.el),now=joint(rig.pose,arm.el);
    const float sagitta=.5f*length(sub(now,old))*std::tan(.25f*std::fabs(angle));
    QueryContext context{&scene,rig.epoch,rig.time,true,false};
    context.externalOnly=true;context.handMask=1u<<side;
    context.observedSurfacesOnly=true;context.tested=tested;
    Sweep paths[19]{};Hit hits[19]{};unsigned count=0;
    for(unsigned part=0;part<2;++part){
        const V fixed=joint(before,part?arm.hand:arm.sh);
        const V a=sub(old,fixed),b=sub(now,fixed);
        const float span=std::max(length(a),length(b));
        if(!std::isfinite(span)||span<.05f||span>1.5f)return false;
        const float radius=span*(part?forearmRadiusRatio:.18f);
        // Nine samples cover the segment. Include the half-spacing and the
        // elbow's arc outside its chord so a thin edge cannot slip between them.
        const float cover=std::sqrt(radius*radius+span*span/256.f);
        for(unsigned i=0;i<=8;++i){
            const float t=float(i)/8;
            paths[count++]={add(fixed,mul(a,t)),add(fixed,mul(b,t)),cover+t*sagitta,
                            contact_constraints::Part::Hand,rig.time,rig.time};
        }
    }
    // The wrist and finger subtree are fixed by the swivel. The fallback
    // palm, however, follows the forearm when finger tracking is unavailable.
    if(oldHand.palmTracked && newHand.palmTracked && length(sub(oldHand.palm,newHand.palm))>.00001f){
        paths[count++]={oldHand.palm,newHand.palm,std::max(oldHand.radius,newHand.radius)+sagitta,
                        contact_constraints::Part::Hand,rig.time,rig.time};
    }
    if(!query(&context,paths,count,hits))return false;
    for(unsigned i=0;i<count;++i)if(hits[i].touching)return false;
    return true;
}
// Rotating the fingers at a planted wrist traces an arc. Keep the rounded
// skin outside scenery across the entire turn, including between endpoints.
inline bool clearWristArc(const Rig &rig,unsigned side,float angle,const Scene &scene,SweptBounds *tested,
                          const contact_runtime::Hand &from,const contact_runtime::Hand &to){
    if(side>1||!rig.time||!std::isfinite(angle)||from.shape.count!=to.shape.count)return false;
    auto old=from.shape,now=to.shape;
    const float reach=length(sub(from.palm,from.wrist))+std::max(old.bound,now.bound);
    const float sagitta=reach*(1.f-std::cos(.5f*std::abs(angle)));
    for(unsigned i=0;i<old.count;++i){old.pads[i].radius+=sagitta;now.pads[i].radius+=sagitta;}
    old.bound+=sagitta;now.bound+=sagitta;
    QueryContext context{&scene,rig.epoch,rig.time,true,false};
    context.externalOnly=true;context.handMask=1u<<side;context.tested=tested;
    context.observedSurfacesOnly=true;context.setWorldHand(&now,&old);
    Point origin{},end{};origin.skin=from.radius+sagitta;end.skin=to.radius+sagitta;
    const Sweep paths{from.palm,to.palm,std::max(origin.skin,end.skin),contact_constraints::Part::Hand,
                      rig.time-1,rig.time,&origin,&end};
    Hit hit{};
    return query(&context,&paths,1,&hit)&&!hit.touching;
}
// The solver queried the original arm, but IK changes its shape. Validate all
// enabled final hand/item volumes against the resulting body before committing
// that pose. This has no builder/history side effects and no native pointers.
// A free hand can be approaching a hilt whose holding arm has already
// stopped against scenery. Measure the articulated fingers and the actual
// opposite forearm to keep the free hand on its last displayed side. The
// result is a candidate displacement; normal whole-body and swept-scene
// validation still runs on the resulting pose.
inline bool freePalmForearmCorrection(const contact_runtime::Frame &previous,
                                     const contact_runtime::Frame &candidate,unsigned free,V &correction){
    correction={};
    if(free>1||candidate.holder!=1-free||previous.holder!=candidate.holder||
       previous.support||candidate.support||!previous.playerBlade||!candidate.playerBlade||
       !previous.epoch||previous.epoch!=candidate.epoch||previous.time>=candidate.time||
       candidate.time-previous.time>100000000ull||
       !previous.hand[candidate.holder].item||previous.hand[candidate.holder].item!=candidate.hand[candidate.holder].item)return false;
    float deepest=.00025f;
    for(unsigned side=0;side<2;++side){
        const auto &skin=candidate.hand[side],&fore=candidate.hand[1-side];
        const auto &oldSkin=previous.hand[side],&oldFore=previous.hand[1-side];
        if(!skin.valid||!skin.palmTracked||!fore.elbowTracked||!skin.shape.count||
           oldSkin.shape.count!=skin.shape.count||!oldFore.elbowTracked)continue;
        const float limbRadius=forearmRadiusRatio*length(sub(fore.wrist,fore.elbow));
        const auto separate=[&](V base,V tip,V oldBase,V oldTip,float radius){
            float u,v,priorU,priorV;
            const V delta=closestLinks(base,tip,fore.elbow,fore.wrist,u,v);
            V outward;
            if(!contact_geometry::normal(delta,outward))return;
            const float required=limbRadius+radius+.0003f;
            float depth=required-length(delta);
            // Near the previously drawn skin keep the same two material
            // points on their original sides, even if their nearest points
            // have switched sides between samples.
            const V priorDelta=closestLinks(oldBase,oldTip,oldFore.elbow,oldFore.wrist,priorU,priorV);
            V priorNormal;
            if(length(priorDelta)<required+.045f&&contact_geometry::normal(priorDelta,priorNormal)){
                const V onArm=add(fore.elbow,mul(sub(fore.wrist,fore.elbow),priorV));
                const V onSkin=add(base,mul(sub(tip,base),priorU));
                const float crossed=required-dot(sub(onSkin,onArm),priorNormal);
                if(crossed>depth){outward=priorNormal;depth=crossed;v=priorV;}
            }
            // Moving a wrist barely moves its proximal forearm. Only that
            // free wrist may move, regardless of which hand owns the pad.
            if(depth<=deepest||(side!=free&&v<.35f))return;
            deepest=depth;
            correction=mul(outward,side==free?depth:-depth/std::max(.4f,v));
        };
        for(unsigned j=0;j<skin.shape.count;++j){
            const auto &pad=skin.shape.pads[j],&was=oldSkin.shape.pads[j];
            const V tip=add(skin.palm,pad.offset),oldTip=add(oldSkin.palm,was.offset);
            if(pad.parent>=0&&unsigned(pad.parent)<j&&pad.parent==was.parent){
                const auto &parent=skin.shape.pads[pad.parent];
                separate(add(skin.palm,parent.offset),tip,
                         add(oldSkin.palm,oldSkin.shape.pads[was.parent].offset),oldTip,
                         std::min(pad.radius,parent.radius));
                if(pad.radius<=parent.radius)continue;
            }
            separate(tip,tip,oldTip,oldTip,pad.radius);
        }
    }
    return deepest>.00025f;
}
// Joined finger geometry can already touch the other wrist in the authored
// sword seat. Preserve only that same finger/forearm overlap, within the
// half-millimetre tolerance used by the rest of the final body check.
inline bool seatedFingerContact(const contact_runtime::Frame &source,const contact_runtime::Frame &target,
                                unsigned hand,int pad,bool link,V a,V b,const Part &limb,float radius,bool openingGrip=false,bool supportArm=false){
    if(!source.support||(!target.support&&!openingGrip)||!source.playerBlade||!target.playerBlade||source.epoch!=target.epoch||
       source.holder!=target.holder||target.holder>1||hand>1||(hand==target.holder)!=supportArm||pad<0||
       (supportArm&&!target.support))return false;
    const auto &raw=source.hand[hand],&holder=source.hand[1-hand],&current=target.hand[hand];
    const auto item=source.hand[source.holder].item;
    if(!raw.valid||!raw.palmTracked||!holder.elbowTracked||!item||item!=target.hand[target.holder].item||
       raw.shape.count!=current.shape.count||unsigned(pad)>=raw.shape.count)return false;
    const auto &finger=raw.shape.pads[pad];
    if(link&&(finger.parent<0||unsigned(finger.parent)>=unsigned(pad)||
              finger.parent!=current.shape.pads[pad].parent))return false;
    const V tip=add(raw.palm,finger.offset);
    const V base=link?add(raw.palm,raw.shape.pads[finger.parent].offset):tip;
    float u,v,priorU,priorV;
    const V delta=closestLinks(a,b,limb.a,limb.b,u,v);
    const V priorDelta=closestLinks(base,tip,holder.elbow,holder.wrist,priorU,priorV);
    const float actual=length(delta),authored=length(priorDelta);
    if(!target.support&&(dot(priorDelta,delta)<=0.f||actual+.0001f<authored))return false;
    const float span=length(sub(limb.a,limb.b)),priorSpan=length(sub(holder.elbow,holder.wrist));
    // A close two-hand seat can put either hand's wrapped fingers against
    // the other wrist. Bound this exception to the measured, authored seat.
    // An opening hand retains the original, tighter wrist and direction checks.
    const float spacing=length(sub(raw.wrist,holder.wrist));
    const float seat=target.support&&spacing>.04f&&spacing<.16f?
        std::min(.45f*std::min(span,priorSpan),std::max(2.f*limb.radius,spacing+radius)):2.f*limb.radius;
    // Re-fitting the elbows can swing a forearm capsule across fingers that
    // have not moved relative to the opposite wrist. Only allow this at a
    // joined grip, with the same tight seat before and after the fit.
    // A second wrist can be offset by its wrap around the handle. At a
    // 16 cm longitudinal hand separation and 7 cm palm offset the true
    // spacing is 17.5 cm. Only a positively held two-hand seat gets that
    // extra room. Release blends and independent hands retain their limits.
    const bool paired=source.gripTaken[0]&&source.gripTaken[1]&&target.gripTaken[0]&&target.gripTaken[1];
    if(target.support && spacing>=.065f && spacing<=(paired?.195f:.16f)){
        const float fitted=length(sub(current.wrist,target.hand[1-hand].wrist));
        const contact_runtime::BladeTurn fittedTurn(source.hand[source.holder],target.hand[target.holder]);
        const auto transported=[&](V p){
            const V relative=sub(p,holder.wrist);
            return fittedTurn.measured ? contact_runtime::BladeTurn::rotate(fittedTurn.rotation,relative) : relative;
        };
        const V before=transported(tip),after=sub(b,limb.b);
        const float reach=std::min((paired?.66f:.45f)*std::min(span,priorSpan),spacing+(paired?.08f:.06f));
        if((1-v)*span<=reach && (1-priorV)*priorSpan<=reach &&
           std::fabs(fitted-spacing)<.002f && length(sub(before,after))<.003f &&
           length(after)<=reach+.015f && (!link||length(sub(transported(base),sub(a,limb.b)))<.003f))
            return true;
    }
    return (1-v)*span<=seat && (1-priorV)*priorSpan<=seat &&
           authored<=radius+limb.radius && actual+.0005f>=authored;
}
// A support hand seated on the hilt can touch the holder's forearm after
// the shoulders move. Measure that skin contact around the holder's wrist.
// The caller validates the full resulting motion and both calibrated sockets.
inline bool supportedHandTurn(const Rig &rig,const contact_runtime::Frame &grip,unsigned forearmIndex,fbik::Rot &turn){
    Geometry body;
    if(!grip.playerBlade||!grip.support||grip.holder>1||forearmIndex!=2u+4u*grip.holder||
       !geometry(rig,body)||forearmIndex>=body.count)return false;
    const auto &part=body.part[forearmIndex];const auto origin=mul(rig.originNative,1.f/rig.units);
    const V elbow=add(origin,part.a),wrist=add(origin,part.b);
    const auto &support=grip.hand[1-grip.holder],&holder=grip.hand[grip.holder];
    MovingLink fingers[HandShape::capacity*2];
    const unsigned count=handLinks(&support.shape,&support.shape,support.palm,support.palm,support.radius,fingers);
    V angle{};
    for(unsigned i=0;i<count;++i){
        const auto &finger=fingers[i];float alongFinger=0,alongArm=0;
        const V separation=closestLinks(finger.a,finger.b,elbow,wrist,alongFinger,alongArm);
        const float depth=finger.radius+part.radius+.002f-length(separation);
        V outward;if(depth<=0||!normal(separation,outward))continue;
        const V skin=add(finger.a,mul(sub(finger.b,finger.a),alongFinger));
        const V moment=cross(sub(skin,holder.wrist),outward);
        const float gain=dot(moment,moment),remaining=depth-dot(moment,angle);
        if(gain>.00001f&&remaining>0)angle=add(angle,mul(moment,remaining/gain));
    }
    V axis;const float amount=std::min(.22f,length(angle));
    if(amount<=.0001f||!normal(angle,axis))return false;
    turn=fbik::axisAngle(&axis.x,amount);
    return true;
}


inline bool slideClavicleAlongFace(std::vector<float> &palette,const Rig &rig,unsigned side,V normal,
                                   const contact_runtime::Hand &prior,const contact_runtime::Hand &tracked,
                                   const contact_runtime::Hand &shown,const contact_runtime::Hand &current,float incoming){
    if(side>1||!unit(normal))return false;
    const auto &bone=rig.arms[side];contact_pose::Basis model;
    if(bone.clav<0||bone.clav>=rig.count||bone.sh<0||bone.sh>=rig.count||bone.nSub[0]<=0||
       bone.nSub[0]>fbik::MAXSUB||!model.set(rig.node,rig.units))return false;
    bool hasShoulder=false;
    for(int i=0;i<bone.nSub[0];++i){
        const unsigned joint=bone.sub[0][i];
        if(joint>=unsigned(rig.count)||int(joint)==rig.arms[1-side].sh)return false;
        hasShoulder|=int(joint)==bone.sh;
    }
    if(!hasShoulder)return false;
    const auto shoulder=[](const contact_runtime::Hand &h){return add(h.wrist,h.reach.center);};
    const V old=shoulder(shown),raw=shoulder(tracked),now=shoulder(current);
    const V motion=sub(raw,shoulder(prior));
    // Carry the previous solved shoulder along the surface tangent. Its native
    // clavicle can rotate a small amount while the player's torso keeps moving.
    const V desired=add(old,add(motion,mul(normal,std::max(0.f,-dot(motion,normal)))));
    const auto joint=[&](int j){const float *p=rig.pose+size_t(j)*16+12;return V{p[0],p[1],p[2]};};
    const V clav=joint(bone.clav),radial=sub(joint(bone.sh),clav);const float radius=length(radial);
    V unitArm{};
    if(radius<.002f||!contact_geometry::normal(add(radial,model.modelVector(sub(desired,now))),unitArm))return false;
    const V preserved=mul(unitArm,radius),finalShoulder=add(now,model.worldVector(sub(preserved,radial)));
    if(length(sub(finalShoulder,raw))>model.metres(radius)*.145f+.0001f ||
       length(sub(finalShoulder,old))>length(motion)+incoming+.0001f)return false;
    palette.assign(rig.pose,rig.pose+size_t(rig.count)*16);
    fbik::moveSet(palette.data(),bone.sub[0],bone.nSub[0],fbik::arc(&radial.x,&preserved.x),&clav.x);
    return true;
}

inline bool sweepArmOutside(const contact_runtime::Frame &from,const contact_runtime::Frame &to,unsigned side,
                            const contact_scene::Scene &world,contact_scene::SweptBounds &tested,
                            unsigned divisions,Hit &first,V &movement){
    if(side>1||!divisions||divisions>48)return false;
    const auto &a=from.hand[side],&b=to.hand[side];
    if(!a.elbowTracked||!b.elbowTracked)return false;
    const V was[]={add(a.wrist,a.reach.center),a.elbow,a.wrist};
    const V now[]={add(b.wrist,b.reach.center),b.elbow,b.wrist};
    contact_scene::QueryContext ctx{&world,to.epoch,to.time,true,false};
    ctx.externalOnly=true;ctx.handMask=1u<<side;ctx.tested=&tested;first={};
    for(unsigned link=0;link<2;++link){
        const V old=sub(was[link+1],was[link]),fresh=sub(now[link+1],now[link]);
        V u{},v{};
        if(!contact_geometry::normal(old,u)||!contact_geometry::normal(fresh,v))return false;
        const float len=std::max(length(old),length(fresh));
        const float sag=len*(1.f-std::sqrt(std::clamp((1.f+dot(u,v))*.5f,0.f,1.f)));
        const float radius=std::hypot(len*(link?forearmRadiusRatio:.18f),len/(2*divisions))+sag;
        Sweep samples[49];Hit hits[49];
        for(unsigned j=0;j<=divisions;++j){
            const float t=float(j)/divisions;
            samples[j]={add(was[link],mul(old,t)),add(now[link],mul(fresh,t)),radius,contact_constraints::Part::Hand,from.time,to.time};
        }
        if(!contact_scene::query(&ctx,samples,divisions+1,hits))return false;
        for(unsigned j=0;j<=divisions;++j)if(hits[j].touching){
            first=hits[j];movement=sub(samples[j].to,samples[j].from);return false;
        }
    }
    return true;
}

struct BlockedSkin{unsigned hand=2,body=32;contact_constraints::Part part=contact_constraints::Part::Hand;bool hardware=false;};
inline bool clearFinal(const Rig &rig,const contact_runtime::Frame &targets,const contact_runtime::Output &solved,int *blockedArm=nullptr,BlockedSkin *skin=nullptr){
    if(blockedArm)*blockedArm=-1;
    Geometry body;if(!geometry(rig,body))return false;
    const auto origin=mul(rig.originNative,1/rig.units);
    for(unsigned h=0;h<2;++h){
        const auto &hand=targets.hand[h];
        if(!hand.valid){
            if(targets.support||hand.weapons||(targets.weapons&&h==targets.holder))return false;
            continue;
        }
        if(hand.weapons>8||!finite(solved.translation[h]))return false;
        if(!solved.valid[h]){
            // An independent off hand can lack a clear seed. It stays where the
            // game put it; its actual arm still participates in the blade check.
            if(targets.support||hand.weapons)return false;
            continue;
        }
        const auto clear=[&](V a,V b,float radius,contact_constraints::Part part,bool gripHardware=false,V width=V{},bool markObstruction=true,int usedPad=-1,bool link=false,bool heldHandle=false){
            if(!finite(a)||!finite(b)||!std::isfinite(radius)||radius<=.0005f)return false;
            a=sub(add(a,solved.translation[h]),origin);b=sub(add(b,solved.translation[h]),origin);
            for(unsigned j=0;j<body.count;++j){
                const auto &bodyPart=body.part[j];
                if(part==contact_constraints::Part::Hand&&rig.kind==Kind::Player){
                    const unsigned arm=(j==1||j==2)?1u:(j==5||j==6)?2u:0u;
                    if(arm==(1u<<h))continue;
                }
                if(!(bodyPart.mask&(part==contact_constraints::Part::Hand?1u:2u))||
                   !accepts(part,rig.kind,targets.hands,targets.weapons))continue;
                // A sphere swept along the item's axis is the exact static
                // capsule/capsule overlap. The conservative continuous-sweep
                // sample balls are deliberately larger; validating those here
                // falsely rejects native grips by sub-millimetre overlaps.
                V end=bodyPart.b;
                const bool grippingWrist=j==2u+4u*h||(targets.support&&(j==2||j==6));
                if(gripHardware&&rig.kind==Kind::Player&&grippingWrist){
                    // The wrist and the handle rotate as one. Rejecting a pommel
                    // against its gripping forearm here, after the sweep excluded
                    // that same pair, pins the entire grip during a fast turn.
                    if(heldHandle&&targets.swinging&&j==2u+4u*h)continue;
                    // The wrapped hand and the rounded end of its forearm
                    // share a volume. Exclude that grasp from handle hardware
                    // only. The cutting edge still checks the complete forearm.
                    const auto &grip=targets.hand[j==2?0:1];
                    const V forearm=sub(end,bodyPart.a);const float span=length(forearm);
                    if(span>0){
                        const float palmExtent=length(sub(grip.palm,grip.wrist))+grip.radius;
                        // The forearm is a round-ended capsule. Trimming its
                        // centreline at the wrist still leaves the round cap
                        // sticking into the grip by the sum of the two radii.
                        float grasp=std::min(span*.5f,std::max(palmExtent+bodyPart.radius+radius,
                                                                     2.f*bodyPart.radius+radius));
                        // Validate a second hand actually seated on this hilt.
                        // The wrapped section may share the supporting wrist
                        // pocket. Leave the elbow side of the arm, guard,
                        // cutting edge and every independent limb solid.
                        if(heldHandle&&targets.support&&rig.seatedGrip&&
                           targets.gripTaken[0]&&targets.gripTaken[1]&&
                           length(sub(targets.hand[0].wrist,targets.hand[1].wrist))<=.195f&&
                           length(sub(end,closestSegment(end,a,b)))<=.10f){
                            grasp=std::max(grasp,std::min(span*.66f,
                                std::max(length(sub(end,a)),length(sub(end,b)))+bodyPart.radius+radius));
                        }
                        end=sub(end,mul(forearm,grasp/span));
                    }
                }
                Status status;
                if(part==contact_constraints::Part::Hand&&a.x==b.x&&a.y==b.y&&a.z==b.z){
                    // TsushimaVR SelfTouch measures the actual pad against the
                    // posed limb. Its units are centimetres.
                    const float point[3]={100*a.x,100*a.y,100*a.z};
                    const tsushimavr_self_geometry::Capsule limb{
                        {100*bodyPart.a.x,100*bodyPart.a.y,100*bodyPart.a.z},
                        {100*end.x,100*end.y,100*end.z},100*bodyPart.radius};
                    float outward[3];
                    status=tsushimavr_self_geometry::Apart(point,100*radius,limb,outward)<-.05f?Status::Hit:Status::Miss;
                }else{
                    Touch hit;
                    status=dot(width,width)>0?roundedPanel(bodyPart.a,end,bodyPart.radius,a,b,width,radius-.0005f,hit):
                                              capsule(a,b,radius-.0005f,bodyPart.a,end,bodyPart.radius,hit);
                }
                if(status==Status::Hit && usedPad>=0 && rig.seatedGrip && rig.kind==Kind::Player &&
                   j==2u+4u*(1-h) && seatedFingerContact(*rig.seatedGrip,targets,h,usedPad,link,a,b,bodyPart,radius,rig.openingGrip,h==targets.holder))continue;
                if(status!=Status::Miss){
                    if(markObstruction&&skin&&status==Status::Hit)*skin={h,j,part,gripHardware};
                    if(markObstruction&&blockedArm&&status==Status::Hit&&
                       (part==contact_constraints::Part::Weapon||targets.support)&&rig.kind==Kind::Player){
                        if(j==1||j==2)*blockedArm=0;
                        if(j==5||j==6)*blockedArm=1;
                    }
#ifdef CONTACT_VALIDATION_TRACE
                    fprintf(stderr,"final body: hand %u part %d body %u overlap status %d\n",h,int(part),j,int(status));
#endif
                    return false;
                }
            }
            return true;
        };
        if(targets.hands&&hand.palmTracked){
            // The final arm solve must use the same contact skin as the initial
            // query. A clear finger can sit well inside the bind-pose envelope.
            if(!hand.shape.count){
                if(!clear(hand.palm,hand.palm,hand.radius,contact_constraints::Part::Hand))return false;
            }else if(!clear(hand.palm,hand.palm,hand.shape.bound,contact_constraints::Part::Hand,false,{},false)){
                for(unsigned i=0;i<hand.shape.count;++i){
                    const auto &pad=hand.shape.pads[i];
                    const V at=add(hand.palm,pad.offset);
                    if(pad.parent>=0&&unsigned(pad.parent)<i){
                        const auto &base=hand.shape.pads[pad.parent];
                        const V start=add(hand.palm,base.offset);
                        if(!clear(start,at,std::min(base.radius,pad.radius),contact_constraints::Part::Hand,false,{},true,int(i),true))return false;
                        if(pad.radius<=base.radius)continue;
                    }
                    if(!clear(at,at,pad.radius,contact_constraints::Part::Hand,false,{},true,int(i)))return false;
                }
            }
        }
        // Both sword publishers emit the handle first among the fittings,
        // followed by any guard strips. Keep the guard, blade and free arm solid.
        bool handlePending=targets.playerBlade&&targets.holder==h;
        if(targets.weapons)for(unsigned i=0;i<hand.weapons;++i){const auto &w=hand.weapon[i];
            const bool handle=handlePending&&w.gripHardware;
            if(handle)handlePending=false;
            if(!clear(w.a,w.b,w.radius,contact_constraints::Part::Weapon,w.gripHardware,w.halfWidth,true,-1,false,handle))return false;}
    }
    return true;
}
// A jointly corrected blade and free wrist must sweep against the arms that
// were actually displayed. The input scene contains the unconstrained arms.
inline bool withPosedArms(const Rig &rig,const contact_runtime::Frame &old,const contact_runtime::Frame &shown,
                          const contact_scene::Scene &scene,contact_scene::Scene &actual,bool allowPlayerOnly=false){
    using namespace contact_constraints;
    if(!rig.owner||old.epoch!=rig.epoch||shown.epoch!=rig.epoch||scene.epoch!=rig.epoch||
       old.time>=shown.time||shown.time-old.time>100000000ull||!scene.queryReady()||
       (scene.playerOnly&&!allowPlayerOnly))return false;
    actual=scene;
    unsigned halves=0;
    for(auto &entry:actual.surfaces){
        if(!entry||entry->kind!=Kind::Player||entry->form!=contact_scene::Form::Capsule||!entry->bodyHistory)continue;
        const unsigned mask=entry->attachedHandMask;
        if(mask!=1&&mask!=2)continue;
        const unsigned side=mask==2;
        const auto &a=old.hand[side],&b=shown.hand[side];
        const unsigned index=unsigned(entry->id&31);
        if(entry->id!=((1ull<<63)|(uint64_t(rig.owner)<<5)|index))continue;
        const bool upper=index==(side?5u:1u);
        if(!upper&&index!=(side?6u:2u))return false;
        if(!a.valid||!b.valid||!a.elbowTracked||!b.elbowTracked||
           !std::isfinite(a.reach.radius)||!std::isfinite(b.reach.radius)||a.reach.radius<=0||b.reach.radius<=0)return false;
        const unsigned limb=1u<<(2*side+unsigned(!upper));
        if(halves&limb)return false;
        auto part=std::make_shared<contact_scene::Surface>(*entry);
        const auto write=[&](const contact_runtime::Hand &h,V &x,V &y){
            x=sub(upper?add(h.wrist,h.reach.center):h.elbow,scene.origin);
            y=sub(upper?h.elbow:h.wrist,scene.origin);
            return finite(x)&&finite(y);
        };
        if(!write(a,part->bodyPreviousA,part->bodyPreviousB)||!write(b,part->a,part->b))return false;
        part->bodyTime=shown.time;part->bodyPreviousTime=old.time;
        entry=std::move(part);halves|=limb;
    }
    return halves==15;
}

// The coarse stations of a round fitting can overlap an arm even when
// the physical capsule is clear. Verify every section against both measured
// segments of that arm before substituting this test for its broad sweep.
inline bool clearGraspArm(const Rig &rig,const contact_runtime::Frame &from,const contact_runtime::Frame &to,
                          const Scene &posed,unsigned side){
    using contact_runtime::BladeTurn;
    if(side>1||from.support||from.holder==side||from.holder>1||from.holder!=to.holder||from.support!=to.support||
       from.time>=to.time||from.epoch!=to.epoch||posed.epoch!=to.epoch)return false;
    const auto &old=from.hand[from.holder],&next=to.hand[to.holder];
    if(!old.valid||!next.valid||!old.weapons||old.weapons!=next.weapons||old.weapons>8||
       old.item!=next.item||!old.item||from.hand[1-from.holder].weapons||to.hand[1-to.holder].weapons)return false;
    const BladeTurn turn(old,next);
    if(!turn.measured)return false;
    const auto &m=turn.rotation.m;
    const float radians=std::acos(std::clamp(.5f*(m[0]+m[4]+m[8]-1.f),-1.f,1.f));
    const auto mix=[](V a,V b,float t){return add(a,mul(sub(b,a),t));};
    const unsigned mask=1u<<side;
    unsigned seen=0;
    for(const auto &ptr:posed.surfaces){
        if(!ptr||!(ptr->attachedHandMask&mask))continue;
        const auto &s=*ptr;
        const unsigned bone=unsigned(s.id&31u);
        if(s.kind!=Kind::Player||s.form!=Form::Capsule||!s.bodyHistory||s.attachedHandMask!=mask||
           s.bodyPreviousTime!=from.time||s.bodyTime!=to.time||s.id!=((1ull<<63)|(uint64_t(rig.owner)<<5)|bone)||
           (bone!=1+4*side&&bone!=2+4*side))return false;
        if(seen&(1u<<(bone&1)))return false;
        seen|=1u<<(bone&1);
        for(unsigned k=0;k<old.weapons;++k){
            const auto &a=old.weapon[k],&b=next.weapon[k];
            if(a.gripHardware!=b.gripHardware)return false;
            const float radius=std::max(a.radius,b.radius)+std::max(s.radius,s.bodyPreviousRadius)-.00047f;
            const float extent=std::max(length(sub(a.a,old.wrist)),length(sub(a.b,old.wrist)))+length(a.halfWidth);
            if(!(radius>0.f&&extent>0.f&&std::isfinite(radians)))return false;
            struct Shape{contact_runtime::Capsule tool;V p,q;};
            const auto at=[&](float t){
                const auto rot=fbik::scaled(turn.rotation,t);
                const auto axis=[&](V x,V y){return add(BladeTurn::rotate(rot,x),mul(sub(y,BladeTurn::rotate(turn.rotation,x)),t));};
                const auto w=sub(mix(old.wrist,next.wrist,t),posed.origin);
                const auto point=[&](V x,V y){return add(w,axis(sub(x,old.wrist),sub(y,next.wrist)));};
                Shape x{};x.tool.a=point(a.a,b.a);x.tool.b=point(a.b,b.b);x.tool.halfWidth=axis(a.halfWidth,b.halfWidth);
                x.p=mix(s.bodyPreviousA,s.a,t);x.q=mix(s.bodyPreviousB,s.b,t);
                return x;
            };
            // The separating plane at the midpoint must separate the two
            // entire swept hulls, including the rotation's maximum chord error.
            const auto certify=[&](auto &self,const Shape &l,const Shape &r,float lo,float hi,int depth)->bool{
                const auto half=.5f*(lo+hi);const auto mid=at(half);
                V delta{},ax{},normal{};
                if(length(mid.tool.halfWidth)>.000001f){
                    if(!contact_runtime::axisToBladePanel(mid.p,mid.q,mid.tool,delta,ax))return false;
                }else{
                    float u,v;delta=closestLinks(mid.tool.a,mid.tool.b,mid.p,mid.q,u,v);
                }
                if(length(delta)<radius||!contact_geometry::normal(delta,normal))return false;
                const float arc=radians*(hi-lo),required=radius+extent*arc*arc*.125f;
                const auto separate=[&](const Shape &x){
                    const auto &tool=x.tool;
                    return std::min(dot(sub(tool.a,x.p),normal),dot(sub(tool.b,x.p),normal))-
                           std::max(0.f,dot(sub(x.q,x.p),normal))-std::fabs(dot(tool.halfWidth,normal))>=required;
                };
                if(separate(l)&&separate(r))return true;
                return depth>0&&self(self,l,mid,lo,half,depth-1)&&self(self,mid,r,half,hi,depth-1);
            };
            if(!certify(certify,at(0.f),at(1.f),0.f,1.f,6))return false;
        }
    }
    return seen==3;
}

// Reconstruct the elbow on its measured two-link circle while the hilt turns.
// Both arms are reconstructed against the shoulder position at the actual time.
// Independent fingers follow their own sampled wrist and finger movements.
struct GripTurnArms {
    const contact_avatar::Rig &rig;
    const contact_runtime::Frame &from,&to;
    const contact_scene::Scene &scene;
    contact_scene::SweptBounds &tested;
    using V=contact_constraints::V;
    static V mix(V a,V b,float t){return add(a,mul(sub(b,a),t));}
    static bool readElbow(const contact_runtime::Hand &old,const contact_runtime::Hand &end,
                          contact_runtime::Hand &sample,float t){
        if(!old.elbowTracked||!end.elbowTracked||!old.valid||!end.valid)return false;
        const V oldShoulder=add(old.wrist,old.reach.center),newShoulder=add(end.wrist,end.reach.center);
        const V shoulder=mix(oldShoulder,newShoulder,t),arm=sub(sample.wrist,shoulder);
        const float span=length(arm);
        const float beforeUpper=length(sub(old.elbow,oldShoulder)),finishUpper=length(sub(end.elbow,newShoulder));
        const float beforeLower=length(sub(old.elbow,old.wrist)),finishLower=length(sub(end.elbow,end.wrist));
        const float upper=beforeUpper+(finishUpper-beforeUpper)*t,lower=beforeLower+(finishLower-beforeLower)*t;
        if(!(span>.001f&&upper>.02f&&lower>.02f)||span>upper+lower+.0001f||span<std::fabs(upper-lower)-.0001f||
           std::fabs(beforeUpper-finishUpper)>.001f||std::fabs(beforeLower-finishLower)>.001f)return false;
        const float along=std::clamp((upper*upper-lower*lower+span*span)/(2.f*span),-upper,upper);
        const float radius=std::sqrt(std::max(0.f,upper*upper-along*along));
        const V axis=mul(arm,1.f/span),line=add(shoulder,mul(axis,along));
        const V bend=sub(mix(old.elbow,end.elbow,t),shoulder);
        V lateral{};
        if(radius>.00001f&&!contact_geometry::normal(sub(bend,mul(axis,dot(axis,bend))),lateral))return false;
        sample.elbow=add(line,mul(lateral,radius));sample.reach.center=sub(shoulder,sample.wrist);
        return finite(sample.elbow);
    }
    bool clearArmTravel(const contact_scene::Scene &posed,const contact_runtime::Frame &previous,const contact_runtime::Frame &next)const{
        contact_scene::QueryContext view{&posed,to.epoch,to.time,true,false};view.externalOnly=true;
        view.tested=&tested;
        // Adjacent spheres enclose each measured limb capsule, including the
        // maximum angular sagitta between the two sampled directions.
        const uint64_t owner=(1ull<<63)|(uint64_t(rig.owner)<<5);
        for(const auto &ptr:posed.surfaces){
            if(!ptr||!ptr->bodyHistory||ptr->kind!=Kind::Player||(ptr->id&~31ull)!=owner)continue;
            const unsigned bone=unsigned(ptr->id&31u);
            if(bone!=1&&bone!=2&&bone!=5&&bone!=6)continue;
            const auto &arm=*ptr;const unsigned side=bone>=5;view.handMask=1u<<side;
            const V oldAxis=sub(arm.bodyPreviousB,arm.bodyPreviousA),newAxis=sub(arm.b,arm.a);
            const float extent=std::max(length(oldAxis),length(newAxis));
            if(extent<.02f||extent>1.5f)return false;
            const float cosine=std::clamp(dot(oldAxis,newAxis)/std::max(.00001f,length(oldAxis)*length(newAxis)),-1.f,1.f);
            const float arc=extent*(1.f-std::sqrt((1.f+cosine)*.5f));
            constexpr unsigned intervals=8;
            const float radius=std::hypot(std::max(arm.bodyPreviousRadius,arm.radius),extent/(2*intervals))+arc+.00005f;
            Sweep paths[intervals+1];Hit hits[intervals+1];
            for(unsigned j=0;j<=intervals;++j){
                const float f=float(j)/intervals;
                paths[j]={add(posed.origin,add(arm.bodyPreviousA,mul(oldAxis,f))),add(posed.origin,add(arm.a,mul(newAxis,f))),radius,contact_constraints::Part::Hand,previous.time,next.time};
            }
            if(!contact_scene::query(&view,paths,intervals+1,hits))return false;
            for(const auto &hit:hits)if(hit.touching)return false;
        }
        return true;
    }
    static bool run(void *opaque,const contact_runtime::Frame &previous,contact_runtime::Frame &next,float clock){
        auto &state=*static_cast<GripTurnArms*>(opaque);
        if(clock<1.f){
            for(unsigned side=0;side<2;++side){
                const auto &old=state.from.hand[side],&end=state.to.hand[side];auto &now=next.hand[side];
                if(side!=next.holder&&!next.support){
                    if(old.shape.count!=end.shape.count||old.weapons||end.weapons)return false;
                    now.wrist=mix(old.wrist,end.wrist,clock);now.palm=mix(old.palm,end.palm,clock);
                    for(unsigned k=0;k<now.shape.count;++k)now.shape.pads[k].offset=mix(old.shape.pads[k].offset,end.shape.pads[k].offset,clock);
                }
                if(!readElbow(old,end,now,clock))return false;
            }
        }
        contact_scene::Scene arms;
        if(!contact_avatar::withPosedArms(state.rig,previous,next,state.scene,arms))return false;
        return state.clearArmTravel(arms,previous,next)&&
               contact_runtime::clearGripPath(previous,next,arms,&state.tested,true,false,0,false,state.to.time,0,nullptr,nullptr,true);
    }
};

// When the game has drawn another palette between controller ticks, the blade
// starts at that palette's time. Its chest moved with that same submission.
// Replace only the start of the current torso history with the matching measured
// capsule. The ending body and all other actor/world surfaces remain current.
inline bool useDisplayedTorso(contact_scene::Scene &sweep,const contact_scene::Scene &previous,
                              uintptr_t owner,uint64_t from,uint64_t to){
    if(!owner||!from||from>=to||to-from>100000000ull||sweep.epoch!=previous.epoch||
       !sweep.complete||!previous.complete||!finite(sweep.origin)||!finite(previous.origin))return false;
    const uint64_t id=(1ull<<63)|(uint64_t(owner)<<5);
    const contact_scene::Surface *source=nullptr;
    for(const auto &entry:previous.surfaces){
        if(!entry||entry->id!=id)continue;
        if(source||entry->kind!=Kind::Player||entry->form!=contact_scene::Form::Capsule||
           !entry->bodyHistory||entry->bodyTime!=from||!finite(entry->a)||!finite(entry->b)||
           !std::isfinite(entry->radius)||entry->radius<=0)return false;
        source=entry.get();
    }
    if(!source)return false;
    std::shared_ptr<const contact_scene::Surface> *destination=nullptr;
    for(auto &entry:sweep.surfaces){
        if(!entry||entry->id!=id)continue;
        if(destination||entry->kind!=Kind::Player||entry->form!=contact_scene::Form::Capsule||
           !entry->bodyHistory||entry->bodyTime!=to)return false;
        destination=&entry;
    }
    if(!destination)return false;
    const V change=sub(previous.origin,sweep.origin);
    auto adjusted=std::make_shared<contact_scene::Surface>(**destination);
    adjusted->bodyPreviousA=add(source->a,change);
    adjusted->bodyPreviousB=add(source->b,change);
    adjusted->bodyPreviousRadius=source->radius;
    adjusted->bodyPreviousTime=from;
    *destination=std::move(adjusted);
    return true;
}
class Builder {
    Geometry previous{};uintptr_t owner=0;uint64_t epoch=0,time=0;Kind kind=Kind::Other;
    V origin{};float units=0;
public:
    void reset(){previous={};owner=epoch=time=0;units=0;}
    bool append(const Rig &rig,Scene &scene,unsigned deferredArms=0){
        Geometry current;
        if(deferredArms>3||!scene.queryReady()||scene.epoch!=rig.epoch||rig.time<scene.time||
           rig.time-scene.time>100000000ull||!geometry(rig,current)) {reset();return false;}
        const auto requestedOrigin=mul(rig.originNative,1/rig.units);
        if(length(sub(scene.origin,requestedOrigin))>.0001f||
           (!scene.motion.empty()&&scene.motion.size()!=scene.surfaces.size())){reset();return false;}
        const bool continuous=owner==rig.owner&&epoch==rig.epoch&&kind==rig.kind&&units==rig.units&&
            origin.x==rig.originNative.x&&origin.y==rig.originNative.y&&origin.z==rig.originNative.z&&
            previous.count==current.count&&rig.time>time&&rig.time-time<=100000000ull;
        if(scene.motion.empty())scene.motion.resize(scene.surfaces.size(),contact_motion::Sample::stationary());
        for(unsigned i=0;i<current.count;++i){
            const auto &p=current.part[i];if(!p.mask)continue;
            auto surface=std::make_shared<Surface>();
            surface->id=(1ull<<63)|(uint64_t(rig.owner)<<5)|i;
            surface->kind=rig.kind;surface->form=Form::Capsule;surface->parts=p.mask;
            // A moved hand also moves this arm. Solving against its OLD shape
            // can demand an offset opposite the wall and make the constraints
            // impossible. Only these driven arms defer to mandatory clearFinal;
            // the torso, legs and stationary arm remain in the initial solve.
            const unsigned arm=(i==1||i==2)?1u:(i==5||i==6)?2u:0u;
            if(rig.kind==Kind::Player){
                surface->attachedHandMask=arm;
                if(deferredArms&arm)surface->parts&=~2u;
            }
            surface->a=p.a;surface->b=p.b;surface->radius=p.radius;
            surface->bodyHistory=true;surface->bodyTime=rig.time;
            if(continuous&&previous.part[i].mask==p.mask){surface->bodyPreviousTime=time;surface->bodyPreviousA=previous.part[i].a;
                surface->bodyPreviousB=previous.part[i].b;surface->bodyPreviousRadius=previous.part[i].radius;}
            contact_motion::Sample motion;contact_motion::Frame a,b;
            if(continuous&&previous.part[i].mask==p.mask&&frame(previous.part[i],a)&&frame(p,b))
                motion=contact_motion::between(a,b,rig.time-time);
            scene.surfaces.push_back(std::move(surface));scene.motion.push_back(motion);
        }
        previous=current;owner=rig.owner;epoch=rig.epoch;time=rig.time;units=rig.units;
        kind=rig.kind;origin=rig.originNative;return true;
    }
};
}

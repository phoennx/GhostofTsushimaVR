#pragma once
#include "fbik.h"
#include "contact_runtime.h"
#include "contact_blade_drive.h"
#include <vector>
#include <utility>

// Apply an accepted contact translation to a FINAL model-space arm pose.
// Tracking, camera, native locomotion and combat targets are never inputs to a
// write here. The hand (including fingers) and its held item keep their exact
// rotation/scale and relative placement. Only the shoulder/elbow bend changes.
// This is transactional: an unreachable target or a bad ownership set leaves
// the original pose byte-identical and must not generate impact feedback.
namespace contact_pose {
using contact_constraints::V;
using contact_constraints::finite;
using contact_constraints::length;
using contact_constraints::sub;
using contact_constraints::mul;
using contact_constraints::dot;
struct Held {
    // Explicit extra joints of the held item, after their normal placement.
    // Descendants of the hand already follow it and must not appear here.
    const uint16_t *joints=nullptr;unsigned count=0;
};
struct Result {bool accepted=false,moved[2]{};};
using Validate=bool(*)(void*,const float*,int);
struct Basis {
    V row[3]{};float square=0,units=0;
    bool set(const float *m,float nativeUnits){
        if(!m||!std::isfinite(nativeUnits)||nativeUnits<=0||nativeUnits>10000)return false;
        for(unsigned i=0;i<16;++i)if(!std::isfinite(m[i]))return false;
        if(m[3]!=0||m[7]!=0||m[11]!=0||m[15]!=1)return false;
        for(unsigned i=0;i<3;++i)row[i]={m[i*4],m[i*4+1],m[i*4+2]};
        square=dot(row[0],row[0]);units=nativeUnits;
        if(square<.0001f||square>10000)return false;
        for(unsigned i=0;i<3;++i){
            if(fabsf(dot(row[i],row[i])-square)>square*.0001f)return false;
            for(unsigned j=i+1;j<3;++j)if(fabsf(dot(row[i],row[j]))>square*.0001f)return false;
        }
        return dot(contact_geometry::cross(row[0],row[1]),row[2])>0;
    }
    V modelVector(V metres)const{return {dot(row[0],metres)*units/square,
        dot(row[1],metres)*units/square,dot(row[2],metres)*units/square};}
    V worldVector(V model)const{return mul(contact_constraints::add(contact_constraints::add(
        mul(row[0],model.x),mul(row[1],model.y)),mul(row[2],model.z)),1/units);}
    float metres(float modelLength)const{return modelLength*std::sqrt(square)/units;}
};
class Workspace {
    std::vector<float> scratch;
    std::vector<uint8_t> member,armOwner,rigidOwner;
    static V point(const float *pose,int j){const auto p=fbik::P(pose,j);return {p[0],p[1],p[2]};}
    bool subtree(const int16_t *parents,int count,int root,const uint16_t *set,int size){
        if(root<0||root>=count||size<=0||size>fbik::MAXSUB)return false;
        member.assign(count,0);
        for(int i=0;i<size;++i){if(set[i]>=count||member[set[i]])return false;member[set[i]]=1;}
        if(!member[root])return false;
        for(int j=0;j<count;++j)if(j!=root){
            const bool descendant=parents[j]>=0&&member[parents[j]];
            if(bool(member[j])!=descendant)return false;
        }
        return true;
    }
public:
    // Re-anchor a previously clear grasp to the current shoulders. Only the
    // driven arm subtrees and their positively owned item joints may change.
    bool retainGrasp(std::vector<float> &out,const float *pose,const std::vector<float> &shown,
                     int count,const int16_t *parents,const fbik::Arm arms[2],const Held held[2],
                     unsigned holder,bool support,const float *node,float units){
        Basis basis;
        if(holder>1||!pose||count<1||count>fbik::MAXJ||shown.size()!=size_t(count)*16||
           !fbik::parentsOk(parents,count)||!basis.set(node,units))return false;
        out.assign(pose,pose+size_t(count)*16);
        V anchor{};
        for(unsigned step=0;step<(support?2u:1u);++step){
            const unsigned h=step?1-holder:holder;const auto &arm=arms[h];
            if(!subtree(parents,count,arm.sh,arm.sub[1],arm.nSub[1])||arm.el<0||arm.el>=count||
               arm.hand<0||arm.hand>=count||!member[arm.el]||!member[arm.hand]||
               held[h].count>fbik::MAXSUB||(held[h].count&&!held[h].joints))return false;
            V shift=sub(point(pose,arm.sh),point(shown.data(),arm.sh));
            if(!finite(shift)||(step&&basis.metres(length(sub(shift,anchor)))>.0005f))return false;
            if(!step)anchor=shift;
            for(const auto pair : {std::pair<int,int>{arm.sh,arm.el},{arm.el,arm.hand}}){
                const float a=length(sub(point(pose,pair.first),point(pose,pair.second)));
                const float b=length(sub(point(shown.data(),pair.first),point(shown.data(),pair.second)));
                if(!std::isfinite(b)||!std::isfinite(a)||basis.metres(std::fabs(a-b))>.0005f)return false;
            }
            const auto copy=[&](unsigned joint){
                if(joint>=unsigned(count))return false;
                auto *m=out.data()+size_t(joint)*16;std::memcpy(m,shown.data()+size_t(joint)*16,64);
                m[12]+=anchor.x;m[13]+=anchor.y;m[14]+=anchor.z;return true;
            };
            for(int i=0;i<arm.nSub[1];++i)if(!copy(arm.sub[1][i]))return false;
            for(unsigned i=0;i<held[h].count;++i)if(!copy(held[h].joints[i]))return false;
        }
        return true;
    }
    // The wrist and attached items stay fixed as the elbow turns about the
    // shoulder-to-wrist line. Only the owned proximal joints need restoring
    // for a second angle, even on a rig with several thousand joints.
    struct ElbowBend {
        uint16_t joints[fbik::MAXSUB];int count=0;
        float pivot[3]{},axis[3]{};
        void setAngle(float *pose,const float *reference,float angle)const{
            for(int i=0;i<count;++i){
                const size_t offset=size_t(joints[i])*16;
                std::memcpy(pose+offset,reference+offset,16*sizeof(float));
            }
            fbik::moveSet(pose,joints,count,fbik::axisAngle(axis,angle),pivot);
        }
    };
    bool prepareBend(const float *pose,int count,const int16_t *parents,const fbik::Arm &arm,ElbowBend &bend){
        if(!pose||count<1||count>fbik::MAXJ||!fbik::parentsOk(parents,count)||
           !subtree(parents,count,arm.sh,arm.sub[1],arm.nSub[1])||arm.el<0||arm.el>=count||!member[arm.el]||
           arm.hand<0||arm.hand>=count||!member[arm.hand]||!subtree(parents,count,arm.hand,arm.sub[3],arm.nSub[3]))return false;
        const V shoulder=point(pose,arm.sh),direction=sub(point(pose,arm.hand),shoulder);
        const float span=length(direction);
        if(!finite(shoulder)||!std::isfinite(span)||span<.001f)return false;
        for(unsigned k=0;k<3;++k){bend.pivot[k]=shoulder[k];bend.axis[k]=direction[k]/span;}
        bend.count=0;
        for(int i=0;i<arm.nSub[1];++i){
            const uint16_t joint=arm.sub[1][i];
            if(!member[joint])bend.joints[bend.count++]=joint;
        }
        return bend.count>0;
    }
    // Fit the current elbows to the last displayed world grip when following
    // the shoulders would pull a blocked weapon through the world or Jin.
    bool retainWorldGrasp(std::vector<float> &out,const float *pose,const std::vector<float> &shown,
                          int count,const int16_t *parents,const fbik::Arm arms[2],const Held held[2],
                          unsigned holder,bool support,const float *node,const float *oldNode,float units,float yaw,const V *wallNormal=nullptr){
        Basis before,now;
        if(holder>1||!pose||count<1||count>fbik::MAXJ||shown.size()!=size_t(count)*16||
           !fbik::parentsOk(parents,count)||!before.set(oldNode,units)||!now.set(node,units)||
           std::fabs(before.square-now.square)>now.square*.0001f)return false;
        const V originDelta{(oldNode[12]-node[12])/units,(oldNode[13]-node[13])/units,(oldNode[14]-node[14])/units};
        V slide{};
        const auto modelPoint=[&](V old){return now.modelVector(contact_constraints::add(slide,
            contact_constraints::add(originDelta,before.worldVector(old))));};
        contact_runtime::Output targets{};contact_constraints::ArmReach reachable[2];
        for(unsigned h=0;h<2;++h){
            if(h!=holder&&!support)continue;
            const auto &arm=arms[h];
            if(!subtree(parents,count,arm.sh,arm.sub[1],arm.nSub[1])||arm.hand<0||arm.hand>=count||
               !member[arm.hand]||!subtree(parents,count,arm.hand,arm.sub[3],arm.nSub[3])||
               held[h].count>fbik::MAXSUB||(held[h].count&&!held[h].joints))return false;
            targets.valid[h]=true;
            const V wrist=point(pose,arm.hand),wanted=modelPoint(point(shown.data(),arm.hand));
            targets.translation[h]=now.worldVector(sub(wanted,wrist));
            if(wallNormal){
                if(arm.sh<0||arm.sh>=count||arm.el<0||arm.el>=count)return false;
                const V shoulder=point(pose,arm.sh),elbow=point(pose,arm.el);
                reachable[h]={now.worldVector(sub(shoulder,wanted)),now.metres(length(sub(shoulder,elbow))+length(sub(wrist,elbow)))*.998f};
            }
        }
        if(wallNormal){
            const contact_constraints::Plane wall{*wallNormal,0};
            if(!contact_constraints::fitReach(slide,&wall,1,reachable)||length(slide)>.35f)return false;
            // TrackWrist transports the last grasp into the new body frame
            // before steering it. One wrist can be >75 cm from the *old*
            // grip in a fast sweep even when the next pose is quite close.
            // Project the common seed into both wrists' correction bounds.
            // Never loosen apply(), move a wall anchor, or publish this seed:
            // the fitted candidate still has to clear the full swept path.
            if(support && oldNode==node && dot(*wallNormal,*wallNormal)==0.f){
                for(unsigned pass=0;pass<8;++pass){
                    bool adjusted=false;
                    for(unsigned h=0;h<2;++h)if(targets.valid[h]){
                        const V delta=contact_constraints::add(targets.translation[h],slide);
                        const float span=length(delta);
                        if(!(span>.75f))continue;
                        slide=sub(slide,mul(delta,(span-.749f)/span));
                        adjusted=true;
                    }
                    if(!adjusted)break;
                    if(!contact_constraints::fitReach(slide,&wall,1,reachable)||length(slide)>.35f)return false;
                }
            }
            for(unsigned h=0;h<2;++h)if(targets.valid[h])targets.translation[h]=contact_constraints::add(targets.translation[h],slide);
        }
        out.assign(pose,pose+size_t(count)*16);
        // The two elbows can need different displacements to reach their last
        // wrists. Restoring both hand subtrees keeps the shared grasp rigid.
        if(!apply(out.data(),count,parents,arms,held,node,units,yaw,targets,false).accepted)return false;
        const auto restore=[&](unsigned joint){
            if(joint>=unsigned(count))return false;
            const float *old=shown.data()+size_t(joint)*16;float *m=out.data()+size_t(joint)*16;
            for(unsigned i=0;i<4;++i){
                V v{old[i*4],old[i*4+1],old[i*4+2]};
                v=i==3?modelPoint(v):now.modelVector(before.worldVector(v));
                if(!finite(v))return false;
                m[i*4]=v.x;m[i*4+1]=v.y;m[i*4+2]=v.z;m[i*4+3]=old[i*4+3];
            }
            return true;
        };
        for(unsigned h=0;h<2;++h)if(targets.valid[h]){
            for(int i=0;i<arms[h].nSub[3];++i)if(!restore(arms[h].sub[3][i]))return false;
            for(unsigned i=0;i<held[h].count;++i)if(!restore(held[h].joints[i]))return false;
        }
        return true;
    }
    // Pivot an obstructed visual weapon at the gripping wrist. Drive the
    // support elbow to its rotated wrist and transform both hand subtrees
    // and their positively owned equipment as one rigid grasp.
    bool pivotGrasp(std::vector<float> &out,const float *pose,int count,const int16_t *parents,
                    const fbik::Arm arms[2],const Held held[2],unsigned holder,bool support,
                    const float *node,float units,float yaw,const fbik::Rot &worldTurn,V contactNormal,float relief,
                    const V *anchor=nullptr){
        Basis basis;
        if(holder>1||count<=0||count>fbik::MAXJ||!pose||!fbik::parentsOk(parents,count)||!basis.set(node,units))return false;
        if(arms[holder].hand<0||arms[holder].hand>=count)return false;
        const V pivot=point(pose,arms[holder].hand);
        const auto turn=[&](V v){return basis.modelVector(contact_runtime::BladeTurn::rotate(worldTurn,basis.worldVector(v)));};
        out.assign(pose,pose+size_t(count)*16);
        // On a new support grip, its current seat on the hilt follows the old
        // blade into contact. Fit both arms to that pose in the same solve.
        V gripShift=anchor?sub(*anchor,contact_scene::worldPoint(pivot,node,{},units)):mul(contactNormal,relief);
        if(support||relief>0||anchor){
            // Rotating the second wrist can exhaust its reach. Move the rigid
            // grasp the minimum both elbows require, along or out of the wall.
            contact_constraints::ArmReach reach[2];contact_runtime::Output target;
            for(unsigned side=0;side<2;++side)if(side==holder||support){
                const auto &arm=arms[side];
                if(arm.hand<0||arm.hand>=count||arm.el<0||arm.el>=count||arm.sh<0||arm.sh>=count)return false;
                const V wrist=point(pose,arm.hand),elbow=point(pose,arm.el),shoulder=point(pose,arm.sh);
                const V offset=sub(wrist,pivot),wanted=contact_constraints::add(pivot,turn(offset));
                target.valid[side]=true;target.translation[side]=basis.worldVector(sub(wanted,wrist));
                reach[side]={basis.worldVector(sub(shoulder,wanted)),basis.metres(length(sub(shoulder,elbow))+length(sub(elbow,wrist)))*.998f};
            }
            const contact_constraints::Plane wall{contactNormal,anchor?contact_constraints::dot(gripShift,contactNormal):relief};
            if(!contact_constraints::fitReach(gripShift,&wall,1,reach)||length(gripShift)>(anchor?.75f:.35f))return false;
            for(auto &v:target.translation)v=contact_constraints::add(v,gripShift);
            if(!apply(out.data(),count,parents,arms,held,node,units,yaw,target,false).accepted)return false;
        }
        const V shiftedPivot=contact_constraints::add(pivot,basis.modelVector(gripShift));
        for(unsigned side=0;side<2;++side)if(side==holder||support){
            const auto &arm=arms[side];
            if(!subtree(parents,count,arm.hand,arm.sub[3],arm.nSub[3])||
               held[side].count>fbik::MAXSUB||(held[side].count&&!held[side].joints))return false;
            const auto transform=[&](unsigned j){
                if(j>=unsigned(count))return false;
                const float *old=pose+size_t(j)*16;float *next=out.data()+size_t(j)*16;
                for(unsigned row=0;row<4;++row){
                    const V v{old[row*4],old[row*4+1],old[row*4+2]};
                    const V q=row==3?contact_constraints::add(shiftedPivot,turn(sub(v,pivot))):turn(v);
                    if(!finite(q))return false;
                    next[row*4]=q.x;next[row*4+1]=q.y;next[row*4+2]=q.z;
                }
                return true;
            };
            for(int i=0;i<arm.nSub[3];++i)if(!transform(arm.sub[3][i]))return false;
            for(unsigned i=0;i<held[side].count;++i)if(!transform(held[side].joints[i]))return false;
        }
        return true;
    }
    Result apply(float *pose,int count,const int16_t *parents,const fbik::Arm arms[2],
                 const Held held[2],const float *node,float units,float bodyYaw,
                 const contact_runtime::Output &contact,bool support,
                 Validate validate=nullptr,void *context=nullptr){
        Result result;bool active[2]{};
        for(unsigned h=0;h<2;++h){
            if(!contact.valid[h])continue;
            if(!finite(contact.translation[h])||length(contact.translation[h])>.75f)return result;
            active[h]=length(contact.translation[h])>1e-7f;
        }
        // The disabled/clear path does not even inspect or copy an arm pose.
        if(!active[0]&&!active[1]){result.accepted=!validate||validate(context,pose,count);return result;}
        if(support&&(!contact.valid[0]||!contact.valid[1]||
           length(sub(contact.translation[0],contact.translation[1]))>1e-7f))return result;
        Basis basis;
        if(!pose||!parents||!arms||!held||count<=0||count>fbik::MAXJ||
           !fbik::parentsOk(parents,count)||!std::isfinite(bodyYaw)||!basis.set(node,units))return result;
        armOwner.assign(count,0);rigidOwner.assign(count,0);
        for(unsigned h=0;h<2;++h)if(active[h]){
            const auto &a=arms[h];const int roots[3]={a.sh,a.el,a.hand};
            if(a.clav<0||a.clav>=count)return result;
            for(unsigned part=0;part<3;++part){
                if(!subtree(parents,count,roots[part],a.sub[part+1],a.nSub[part+1]))return result;
                if(part==0){
                    if(a.el<0||a.el>=count||!member[a.el]||a.hand<0||a.hand>=count||!member[a.hand])return result;
                    for(int j=0;j<count;++j)if(member[j]){
                        if(armOwner[j])return result;armOwner[j]=h+1;
                    }
                }
                if(part==1&&!member[a.hand])return result;
                if(part==2)for(int j=0;j<count;++j)if(member[j])rigidOwner[j]=h+1;
            }
            if(held[h].count>fbik::MAXSUB||(held[h].count&&!held[h].joints))return result;
        }
        // Extra item sets may not alias a hand, arm or one another. Their native
        // ownership must already be established by the caller; a joint number
        // alone is not permission to move a sheath, bow or training sword.
        for(unsigned h=0;h<2;++h)if(active[h])for(unsigned i=0;i<held[h].count;++i){
            const unsigned j=held[h].joints[i];
            if(j>=unsigned(count)||armOwner[j]||rigidOwner[j])return result;
            rigidOwner[j]=h+1;
        }
        scratch.assign(pose,pose+size_t(count)*16);
        V delta[2]{};
        for(unsigned h=0;h<2;++h)if(active[h]){
            delta[h]=basis.modelVector(contact.translation[h]);
            auto a=arms[h];a.nSub[0]=0;a.nTw=0; // no second shrug or twist pass
            fbik::Target target{};const auto p=point(pose,a.hand);
            target.pos[0]=p.x+delta[h].x;target.pos[1]=p.y+delta[h].y;target.pos[2]=p.z+delta[h].z;
            target.orient=false; // restore exact complete hand subtree below
            fbik::Params parameters;parameters.bodyYaw=bodyYaw;parameters.clavMaxDeg=0;
            parameters.stretch=0;parameters.twist=0;
            const float stretchBefore=fbik::lastStretchCm[h],twistBefore=fbik::lastTwistDeg[h];
            fbik::solveArm(scratch.data(),a,h,target,1,parameters);
            fbik::lastStretchCm[h]=stretchBefore;fbik::lastTwistDeg[h]=twistBefore;
            const V wanted{target.pos[0],target.pos[1],target.pos[2]};
            if(basis.metres(length(sub(point(scratch.data(),a.hand),wanted)))>.0005f)return result;
            const int pair[3]={a.sh,a.el,a.hand};
            for(unsigned k=0;k<2;++k){
                const float before=length(sub(point(pose,pair[k]),point(pose,pair[k+1])));
                // The rigid hand is written at the requested position below.
                // Verify length at that final wrist even at the reach limit.
                const V distal=k==1?wanted:point(scratch.data(),pair[k+1]);
                const float after=length(sub(point(scratch.data(),pair[k]),distal));
                if(!std::isfinite(after)||fabsf(before-after)>std::max(.0001f,before*.0001f))return result;
            }
        }
        for(int j=0;j<count;++j){
            auto out=scratch.data()+size_t(j)*16;
            if(rigidOwner[j]){
                const auto d=delta[rigidOwner[j]-1];memcpy(out,pose+size_t(j)*16,64);
                out[12]+=d.x;out[13]+=d.y;out[14]+=d.z;
            }
            for(unsigned k=0;k<16;++k)if(!std::isfinite(out[k]))return result;
        }
        // A weapon has changed the arm it must not intersect. Validate against
        // the resulting skeleton BEFORE publishing any pose or contact rumble.
        if(validate&&!validate(context,scratch.data(),count))return result;
        memcpy(pose,scratch.data(),size_t(count)*64);result.accepted=true;
        result.moved[0]=active[0];result.moved[1]=active[1];return result;
    }
};
}

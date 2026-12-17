#pragma once
#include "avatar_rig.h"
#include "headwear_pose.h"
#include <cmath>
#include <cstring>

// One shot per simulated frame. An activity starts before the external
// camera, and the camera may return to Jin between verses.
namespace haiku_body {
struct View {
    avatar_rig::Owner owner{};
    uint64_t simulation=0;
    uint32_t stage=0,epoch=0,origin=0;
    bool show=false;
    bool owns(const avatar_rig::Owner& rig,uint64_t tick,uint32_t scene,uint32_t local)const{
        return stage && simulation==tick && epoch==scene && origin==local && owner.matches(rig);
    }
    void set(const avatar_rig::Owner& rig,uint64_t tick,uint32_t scene,uint32_t local,uint32_t key,
             const float *camera,const float *head,float units){
        const bool keep=show && key==stage && simulation+1==tick &&
            epoch==scene && origin==local && owner.matches(rig);
        *this={};
        if(!key || !rig.valid() || !head || !camera || !(units>0) || !std::isfinite(units))return;
        float d2=0;
        for(int j=0;j<3;j++){const float d=camera[j]-head[j];d2+=d*d;}
        if(!std::isfinite(d2))return;
        owner=rig;simulation=tick;stage=key;epoch=scene;origin=local;
        // Keep a little clearance for hats. Crossing either side must not
        // toggle visibility on alternating eye renders or small head bobs.
        const float clearance=(keep?.40f:.50f)*units;
        show=d2>=clearance*clearance;
    }
};

// Most animation jobs produce a complete head. Occasionally a job copies
// the mod-collapsed pose into the other slot. Restore ONLY our zeroed rows,
// on the same rig/buffer pair, never a naturally hidden gear slot. Never
// write to the other pose slot, world transforms or an unrelated draw.
struct NativeRows {
    avatar_rig::Owner owner{};
    uint32_t epoch=0;
    uint64_t last=0;
    const float *slots[2]{};
    int head=-1,target=-1,selectionSize=0,anchorId=-1;
    uint16_t selection[headwear_pose::capacity]{};
    float collapsed[3]{};
    static constexpr unsigned cap=headwear_pose::capacity;
    uint8_t saved[cap]{};
    float original[cap][16]{};
    int parent=-1;
    fing::Aff inverse{};
    bool match(const float *m)const{
        for(int i=0;i<12;i++)if(m[i]!=0.f)return false;
        return std::memcmp(m+12,collapsed,12)==0;
    }
    void invalidate(){owner={};}
    bool prepare(const avatar_rig::Owner& rig,uint64_t tick,uint32_t scene,
                 const float *first,const float *second,float *pose,int h,int destination,
                 int anchor,const uint16_t *indices,int count,bool copied,bool show){
        if(!rig.valid() || rig.joints>int(cap) || h<0 || h>=rig.joints ||
           destination<0 || destination>=rig.joints || !indices || count<=0 || count>rig.joints ||
           !pose || (pose!=first && pose!=second)){
            invalidate();return false;
        }
        if(copied){
            const bool same=owner.matches(rig) && epoch==scene && tick-last<=1 &&
                head==h && target==destination && anchorId==anchor && slots[0]==first && slots[1]==second &&
                count==selectionSize && std::memcmp(indices,selection,count*sizeof *indices)==0;
            if(!same || !saved[h] || !match(pose+h*16)){invalidate();return false;}
            last=tick;
            // A copied head may still have a newly hidden or replaced
            // accessory. Retire its old row BEFORE updating the signature.
            for(int i=0;i<count;++i){
                const unsigned j=indices[i];
                if(j<cap && saved[j] && !match(pose+j*16))saved[j]=0;
            }
            if(!show)return true;
            fing::Aff delta{};
            if(parent>=0){
                const float *m=pose+parent*16;
                if(!headwear_pose::finitePose(m) || fbik::len3f(m)<.01f)return false;
                delta=fing::mul(fing::fromPose(m),inverse);
            }
            for(int j=0;j<rig.joints;++j){
                float *m=pose+j*16;
                if(!saved[j] || !match(m))continue;
                if(parent>=0)fing::toPose(fing::mul(delta,fing::fromPose(original[j])),m);
                else std::memcpy(m,original[j],64);
            }
            return true;
        }
        // A visible authored pose is already complete. Never treat the
        // collapsed exit tween as something written to this render buffer.
        invalidate();
        if(show)return false;
        owner=rig;epoch=scene;last=tick;slots[0]=first;slots[1]=second;
        head=h;target=destination;parent=-1;anchorId=anchor;
        selectionSize=count;
        std::memcpy(selection,indices,count*sizeof *indices);
        if(anchor>=0 && anchor<rig.joints && headwear_pose::finitePose(pose+anchor*16) &&
           fing::inv(fing::fromPose(pose+anchor*16),inverse))parent=anchor;
        std::memset(saved,0,rig.joints);
        return true;
    }
    void remember(int j,const float *m){
        if(owner.valid() && j>=0 && j<owner.joints && fbik::len3f(m)>=.01f && headwear_pose::finitePose(m)){
            saved[j]=1;std::memcpy(original[j],m,64);
        }
    }
};
} // namespace haiku_body

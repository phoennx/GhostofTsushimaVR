// Read-only, game thread. The native equipped-item check walks the
// combat component's short list (+40, +48) and tests the current mode
// (+5e8, flags +50). An inventory entry alone includes stowed weapons.
#pragma once
#include "melee.h"
#include "fragment_data.h"

namespace shield_gadget {
using death_fx::Memory;
using death_fx::Address;
using melee::V3;
using melee::Shield;
using BoundModel=Address (*)(const Memory&,Address);

// Alternate rigs can put the forearm four or six joints behind r_hand.
// Validate the exact hand and read only the preceding eight names on
// this model. A shared palette size does not identify a skeleton.
inline int rightForearm(const Memory& m,Address def,int count,int hand) {
    if(!def || hand<8 || hand>=count || count>4096)return -1;
    const auto skel=m.pointer(def+0x190);
    const auto rig=skel?m.pointer(skel+0x18):0;
    if(!rig || m.number(rig+0x18)!=count)return -1;
    const auto names=m.pointer(rig+0x20);
    uint64_t nearHand[9]{};
    if(!names || !m.read(names+8*(hand-8),nearHand,sizeof nearHand) ||
       nearHand[8]!=death_fx::name("r_hand"))return -1;
    int result=-1;
    for(int i=0;i<8;++i)if(nearHand[i]==death_fx::name("r_forearm")){
        if(result!=-1)return -1;
        result=hand-8+i;
    }
    return result;
}

inline bool handSocket(const Memory& m,Address definition,int count,int joint,bool left=true) {
    // Same skeleton layout as death_fx::Rig. Read the one mounted joint.
    const auto skeleton=definition?m.pointer(definition+0x190):0;
    const auto rig=skeleton?m.pointer(skeleton+0x18):0;
    if(!rig || m.number(rig+0x18)!=count-1)return false;
    const auto names=m.pointer(rig+0x20);
    // Mounted item sockets are c_prop_1 (right) and c_prop_2 (left).
    // r_hand_ik measures pose. It is not the mounted weapon's socket.
    const uint64_t socket=left?0x26124d93678d90ull:0x26124d93678d8full;
    return names && m.get<uint64_t>(names+8*joint)==socket;
}

inline Shield held(const Memory& m,Address actor,Address combat,Address item,
                   Address definition,int slot,BoundModel bound) {
    if(m.pointer(item+0x5a8)!=combat || m.pointer(item+0x38)!=actor ||
       !m.get<uint8_t>(item+0xf4) || (m.get<uint8_t>(item+0xe2)&5)!=4)return {};
    const auto modes=m.pointer(definition+0x350),current=m.pointer(item+0x5e8);
    const int n=m.number(definition+0x358);
    if(!modes || n<1 || n>64 || current<modes || (current-modes)%0xe0 ||
       (current-modes)/0xe0>=unsigned(n) || !(m.get<uint8_t>(current+0x50)&3) ||
       m.number(current+0x54)!=1)return {};

    const int joint=m.number(item+0xf0),count=m.number(actor+0x280);
    const auto palette=m.pointer(actor+0x278);
    if(!palette || count<2 || count>1025 || joint<0 || joint>=count-1 ||
       (!handSocket(m,m.pointer(actor+0x28),count,joint) &&
        !(bound && handSocket(m,bound(m,actor),count,joint))))return {};
    float bounds[8],pose[16];
    V3 socket,root;
    if(!m.read(definition+0x290,bounds,sizeof bounds) || !m.read(item+0x150,pose,sizeof pose) ||
       !m.read(palette+64*(joint+1)+48,&socket,sizeof socket) || !m.read(actor+0x180,&root,sizeof root))return {};
    for(float v:pose)if(!std::isfinite(v))return {};
    for(float v:bounds)if(!std::isfinite(v))return {};
    const V3 origin{pose[12],pose[13],pose[14]};
    if(!(melee::len(sub(origin,socket))<30.f && melee::len(sub(origin,root))<320.f))return {};

    Shield s{};
    s.item=item;s.definition=definition;s.slot=slot;s.center=origin;
    // Native local bounds: X through the boss, Y/Z along the plate.
    // Round variants with a spike extend well beyond the wooden face.
    if(slot==17 && bounds[4]>20.f){
        s.spike=bounds[4]-14.f;
        bounds[4]=14.f;
    }
    float radii[3];
    for(int k=0;k<3;++k){
        const V3 row{pose[4*k],pose[4*k+1],pose[4*k+2]};
        const float scale=len(row);
        if(!(scale>.65f && scale<1.6f && fabsf(bounds[k]+bounds[k+4])<27.f))return {};
        s.axis[k]=mul(row,1.f/scale);
        for(int j=0;j<k;++j)if(fabsf(dot(s.axis[k],s.axis[j]))>.025f)return {};
        s.center=add(s.center,mul(row,.5f*(bounds[k]+bounds[k+4])));
        radii[k]=.5f*(bounds[k+4]-bounds[k])*scale;
        if(!k)s.spike*=scale;
    }
    s.radius={radii[0],radii[1],radii[2]};
    if(!(radii[0]>1 && radii[0]<26 && radii[1]>5 && radii[1]<106 &&
         radii[2]>7 && radii[2]<70 && s.spike<25.f))return {};
    if(m.pointer(item+0x5e8)!=current || m.pointer(item+0x28)!=definition ||
       m.pointer(item+0x38)!=actor || m.number(item+0xf0)!=joint)return {};
    return s;
}

// Separate blades and a polearm can put both hands on the same line.
// Use only a live equipped mode on this actor. An inventory entry (or
// the presence of a second hand near an axis) is not evidence of grip.
enum Grip { Unknown=0, Separate=1, Pole=2 };
struct PoleLine {
    V3 grip{},tip{};
    int slot=0;
    bool right=false;
    Address owner=0;
    uint64_t attack=0;
    Address second=0;
    V3 leftGrip{},leftTip{};
};
// The hand's prop socket and the shaft are different frames. In the
// slot-48 thrusts the item runs along local +Z to 141.7 cm. The attacking
// hand can slide along the shaft and the other hand can come off entirely.
// Use the currently mounted item, excluding the butt behind the grip.
inline PoleLine mountedPole(const Memory& m,Address actor,Address item,Address definition,
                            int slot,int joint) {
    const auto palette=m.pointer(actor+0x278);
    float box[8],pose[16];
    V3 socket,root;
    if(!palette || !m.read(definition+0x290,box,sizeof box) ||
       !m.read(item+0x150,pose,sizeof pose) ||
       !m.read(palette+64*(joint+1)+48,&socket,sizeof socket) ||
       !m.read(actor+0x180,&root,sizeof root))return {};
    for(float v:pose)if(!std::isfinite(v))return {};
    for(float v:box)if(!std::isfinite(v))return {};
    // One slot-48 variant also bounds a separate effect beyond the
    // point. Its first part is the same steel as the two plain spears.
    const float butt=box[2];
    if(slot==48 && box[6]>200.f){
        const auto parts=m.pointer(definition+0x2b0);
        if(!parts || m.get<uint16_t>(definition+0x2ba)!=4 ||
           !m.read(parts,box,sizeof box))return {};
    }
    if(!(box[0]<0 && box[4]>0 && box[4]-box[0]<30 &&
         box[1]<0 && box[5]>0 && box[5]-box[1]<60 &&
         butt<0 && butt>-150 && box[2]<1 && box[2]>-150))return {};
    const bool blade=slot==7 || slot==8 || slot==49 || slot==9;
    if(blade){
        // Active paired swords span -27..-12 to +62..108 along gadget Z.
        // The duelist's normal katana is also +Z, approximately -22..+85.
        if(!(butt>-35 && butt<-5 && box[6]>60 && box[6]<115))return {};
    }else if(!(box[6]>85 && box[6]<155))return {};
    V3 axis[3];float scale[3];
    for(int i=0;i<3;++i){
        const V3 row{pose[4*i],pose[4*i+1],pose[4*i+2]};
        scale[i]=len(row);
        if(!(scale[i]>.65f && scale[i]<1.6f))return {};
        axis[i]=mul(row,1.f/scale[i]);
        for(int j=0;j<i;++j)if(fabsf(dot(axis[i],axis[j]))>.025f)return {};
    }
    const V3 origin{pose[12],pose[13],pose[14]},delta=sub(socket,origin);
    const float along=dot(delta,axis[2]),end=box[6]*scale[2];
    const auto grip=add(origin,mul(axis[2],along));
    if(!(len(sub(grip,socket))<18.f && len(sub(socket,root))<320.f &&
         along>=butt*scale[2]-5.f && end-along>25.f && end-along<295.f))return {};
    if(blade && !(len(delta)<30.f && end-along<130.f))return {};
    if(m.pointer(actor+0x278)!=palette)return {};
    return {grip,add(origin,mul(axis[2],end)),slot};
}
inline int grip(const Memory& m,Address actor,Address combat,Address item,
                Address definition,int slot,BoundModel bound,PoleLine *line=nullptr) {
    const bool offhand=slot==9, pole=slot==15 || slot==16 || slot==48;
    if(!offhand && !pole && slot!=7 && slot!=8 && slot!=49)return Unknown;
    if(m.pointer(item+0x5a8)!=combat || m.pointer(item+0x38)!=actor ||
       !m.get<uint8_t>(item+0xf4) || (m.get<uint8_t>(item+0xe2)&5)!=4)return Unknown;
    const auto modes=m.pointer(definition+0x350),current=m.pointer(item+0x5e8);
    const int n=m.number(definition+0x358);
    if(!modes || n<1 || n>192 || current<modes || (current-modes)%0xe0 ||
       (current-modes)/0xe0>=unsigned(n))return Unknown;
    // A pole can switch hands. Some slot-16 modes use hand 1 and bit 2.
    // Stowed modes can also set a hand bit, so require the actual mount.
    const int hand=m.number(current+0x54);
    const bool left=hand==1;
    if((hand!=0 && hand!=1) || (!pole && left!=offhand) ||
       !(m.get<uint8_t>(current+0x50)&(left?2:1)))return Unknown;
    const int joint=m.number(item+0xf0),count=m.number(actor+0x280);
    if(count<2 || count>1025 || joint<0 || joint>=count-1 || !m.pointer(actor+0x278))return Unknown;
    if(!handSocket(m,m.pointer(actor+0x28),count,joint,left) &&
       !(bound && handSocket(m,bound(m,actor),count,joint,left)))return Unknown;
    const auto measured=pole && line?mountedPole(m,actor,item,definition,slot,joint):PoleLine{};
    if(m.pointer(item+0x5e8)!=current || m.pointer(item+0x28)!=definition ||
       m.pointer(item+0x38)!=actor || m.number(item+0xf0)!=joint)return Unknown;
    if(line){
        *line=measured;
        if(measured.slot)line->right=!left;
    }
    return pole?Pole:Separate;
}

inline Shield equipped(const Memory& m,Address actor,Address gadgetVtable,BoundModel bound=nullptr,
                       int *role=nullptr,PoleLine *line=nullptr) {
    if(role)*role=Unknown;
    if(line)*line={};
    if(!Memory::address(actor) || !Memory::address(gadgetVtable))return {};
    const auto combat=m.pointer(actor+0x9c8);
    if(!combat || m.pointer(combat+0x28)!=actor)return {};
    const int count=m.number(combat+0x48);
    const auto list=m.pointer(combat+0x40);
    Address entries[32];
    if(!list || count<1 || count>32 || !m.read(list,entries,count*sizeof(Address)))return {};
    Shield result{};
    bool separate=false,pole=false,ambiguous=false;
    Address poleItem=0,main=0,off=0,mainDef=0,offDef=0;
    int mainSlot=0,mainIndex=0,offIndex=0;
    bool mixed=false;
    PoleLine resolved{};
    for(int i=0;i<count;++i){
        const auto item=entries[i];
        if(!Memory::address(item) || (item&7) || m.pointer(item)!=gadgetVtable)continue;
        const auto definition=m.pointer(item+0x28);
        if(!definition)continue;
        const int slot=m.number(definition+0x330);
        if(slot!=17 && slot!=18 && slot!=56){
            if(role){
                PoleLine measured{};
                const int g=grip(m,actor,combat,item,definition,slot,bound,line?&measured:nullptr);
                if(g && m.pointer(list+sizeof(Address)*i)==item){
                    // Keep the pre-existing role for an inactive, ambiguous
                    // or unmeasurable slot 7. Publish it with the line only.
                    separate|=g==Separate && (slot!=7 || !line);
                    if(line && g==Separate){
                        if(slot==9){
                            mixed|=off && off!=item;
                            off=item;offIndex=i;offDef=definition;
                        }else{
                            mixed|=main && main!=item;
                            main=item;mainDef=definition;mainSlot=slot;mainIndex=i;
                        }
                    }
                    if(g==Pole){
                        if(poleItem && poleItem!=item)ambiguous=true;
                        pole=true;poleItem=item;resolved=measured;
                    }
                }
            }
            continue;
        }
        const auto s=held(m,actor,combat,item,definition,slot,bound);
        if(!s.item)continue;
        if(result.item && result.item!=item)return {}; // Ambiguous handoff.
        if(m.pointer(list+sizeof(Address)*i)!=item)return {};
        result=s;
    }
    if((result.item || separate || pole) &&
       (m.pointer(actor+0x9c8)!=combat || m.pointer(combat+0x40)!=list ||
        m.number(combat+0x48)!=count || m.pointer(combat+0x28)!=actor))return {};
    // An equipped shield rules out guessing a long grip from two
    // hands. It does not replace the measured pole in the other hand.
    // Require a valid independent mount for each, with no other blade.
    const bool measured=pole && !separate && !ambiguous && resolved.slot &&
        (!result.item || resolved.right);
    if(role)*role=measured ? Pole : result.item ? Separate :
        (pole==separate || ambiguous ? Unknown : pole ? Pole : Separate);
    if(line && measured)*line=resolved;
    // A paired-sword combo can drive a blade across its owner's torso:
    // the old "axis away from the body" can then point at the pommel.
    // The attack owner carries the combo modes. A second mount is only
    // a candidate for a measured inward strike, never a guard by itself.
    // Slot 7 is a single katana. These modes carry their own sword even
    // when both hands hold it. Require the attack owner and the live right
    // mount. Do not let an inventory sword introduce a second attack line.
    const bool katana=mainSlot==7;
    if(line && main && (katana ? !off : !!off) && !mixed && !pole && !result.item &&
       m.pointer(combat+0x570)==main){
        const auto mode=m.pointer(main+0x5e8);
        const auto id=mode?m.get<uint64_t>(mode):0;
        if(id && id!=~uint64_t(0) && grip(m,actor,combat,main,mainDef,mainSlot,bound)==Separate){
            const int joint=m.number(main+0xf0);
            if(joint<0 || joint>=1024)return result;
            auto blade=mountedPole(m,actor,main,mainDef,mainSlot,joint);
            if(blade.slot && m.pointer(main+0x5e8)==mode && m.pointer(main+0x38)==actor &&
               m.pointer(main+0x28)==mainDef && m.number(main+0xf0)==joint &&
               m.pointer(combat+0x570)==main && m.pointer(actor+0x9c8)==combat &&
               m.pointer(list+sizeof(Address)*mainIndex)==main &&
               (!off || m.pointer(list+sizeof(Address)*offIndex)==off)){
                blade.right=true;blade.owner=main;blade.attack=id;
                const auto offMode=off?m.pointer(off+0x5e8):0;
                const int left=off?m.number(off+0xf0):-1;
                if(offMode && left>=0 && left<1024 &&
                   grip(m,actor,combat,off,offDef,9,bound)==Separate){
                    const auto other=mountedPole(m,actor,off,offDef,9,left);
                    if(other.slot && m.pointer(off+0x5e8)==offMode &&
                       m.pointer(off+0x38)==actor && m.pointer(off+0x28)==offDef &&
                       m.number(off+0xf0)==left){
                        blade.second=off;blade.leftGrip=other.grip;blade.leftTip=other.tip;
                    }
                }
                if(m.pointer(main+0x5e8)==mode && m.pointer(combat+0x570)==main){
                    *line=blade;
                    if(katana && role)*role=Separate;
                }
            }
        }
    }
    return result;
}
} // namespace shield_gadget

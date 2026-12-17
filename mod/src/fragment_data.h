// Read-only view of the native part tables in core_common. The game owns
// both the actor definitions and every resource passed to the spawn worker.
#pragma once
#include <cstddef>
#include <initializer_list>
#include "dismemberment.h"
#include <cstdint>

namespace death_fx {
using Address=uintptr_t;
using Hash=uint64_t;
constexpr Hash name(const char* text) {
    Hash h=0;
    for (; *text; ++text)h=h*101+static_cast<unsigned char>(*text);
    return h;
}
constexpr Hash leftKey=0x218bef2e38174589ull, rightKey=0x3d1db7463d0b575cull, headKey=0x0f7fd04893972489ull;
constexpr Hash neckGroup=name("mongols_neck_stump_grp");
constexpr Hash helmet=name("mongols_warlord_leader_helmet_grp");
constexpr Hash leaderHead=name("mongols_06_head_grp");

struct Memory {
    bool (*copy)(void*,const void*,size_t);
    bool (*resident)(Address,Address);
    static bool address(Address a) {return a>=65536 && a<=0x00007fffffffffffULL;}
    bool read(Address from,void *dst,size_t bytes) const {
        return address(from) && address(from+bytes) && copy(dst,reinterpret_cast<const void*>(from),bytes);
    }
    template<class T> T get(Address p,T fallback={}) const {
        T result;
        return read(p,&result,sizeof(result))?result:fallback;
    }
    Address pointer(Address a,unsigned alignment=8) const {
        const auto p=get<Address>(a);
        return address(p) && !(p&(alignment-1))?p:0;
    }
    int number(Address p) const {return get<int>(p,-1);}
    // The native presentation path tests show_blood against zero. Fail
    // closed on unreadable memory and never cache the value before load.
    bool bloodOn(Address p) const {return get<uint8_t>(p,0)!=0;}
};

struct Groups {
    static constexpr int maxGroups=192;
    Address base=0;
    int count=0,meshes=0;
    Hash names[maxGroups]{};
    uint64_t hidden[maxGroups/64]{};
    bool load(const Memory& m, Address def, Address object=0) {
        count=m.number(def+0x98);
        base=m.pointer(def+0x90);
        meshes=m.number(def+0xa8);
        if (!base || count<1 || count>maxGroups || meshes<1 || meshes>4096)return false;
        struct Item { Hash hash; Address group; };
        Item lookup[maxGroups];
        if (!m.read(base+64*count,lookup,count*sizeof(Item)))return false;
        for (int i=0;i<count;++i)names[i]=0;
        for(int i=0;i<count;++i) {
            const Address offset=lookup[i].group-base;
            if (!lookup[i].hash || (offset&63) || offset>=64u*count || names[offset/64])return false;
            names[offset/64]=lookup[i].hash;
        }
        return !object || refresh(m,object);
    }
    bool refresh(const Memory& m,Address object) {
        const Address bits=m.pointer(object+0x4f0);
        return bits && m.read(bits,hidden,8*((count+63)/64));
    }
    int locate(Hash h) const {
        for (int i=0;i<count;++i)if (names[i]==h)return i;
        return -1;
    }
    bool contains(int index) const {return index>=0 && index<count;}
    bool off(int i) const {return contains(i) && ((hidden[i/64]>>(i%64))&1)!=0;}
    Address record(int index) const {return contains(index)?base+64*index:0;}
    bool compatible(const Memory& m,int index) const {
        uint16_t ranges[12]{};
        if (!contains(index) || !m.read(record(index),ranges,sizeof ranges))return false;
        if (ranges[6]!=index || ranges[7]!=index+1 || ranges[1]>meshes)return false;
        for (int k=0;k<12;k+=2)if (ranges[k]>ranges[k+1])return false;
        return true;
    }
};
struct Resources {
    Address owner=0, left=0,right=0,head=0;
    bool load(const Memory& m,Address def) {
        struct Entry {Hash key; Address data;};
        Entry items[3];
        const int n=m.number(def+0x3a0);
        owner=m.pointer(def+0x30);
        if (!owner || m.pointer(owner+8)!=def || m.get<Hash>(def+0x18)!=name("c_root") ||
            (n!=2 && n!=3) || !m.read(m.pointer(def+0x398),items,n*sizeof(Entry)))return false;
        for(int i=0;i<n;++i) {
            const auto& e=items[i];
            if (!Memory::address(e.data) || (e.data&7))return false;
            if (e.key==leftKey) left=e.data;
            else if(e.key==rightKey)right=e.data;
            else if(e.key==headKey)head=e.data;
            else return false;
        }
        return left && right && (n==2 || head);
    }
};

struct NativeRow {
    static constexpr unsigned capacity=8;
    Address data=0,fragment=0;
    uint16_t hide[capacity]{},enable[capacity]{},cap=0;
    int joint=-1,count=0;
    bool decode(const Memory& m,Address row,Address owner,Hash key,const Groups& source,Groups& dest) {
        data=row;
        if (!owner || !data || m.number(data+0x18)!=1 || m.number(data+0x28)!=1 ||
            m.pointer(m.pointer(data+0x10))!=owner)return false;
        const Address cell=m.pointer(m.pointer(data+0x20));
        if (cell<owner+16 || cell>owner+32)return false;
        fragment=m.pointer(cell);
        if (!fragment || m.number(fragment+0x10)!=0x2ea ||
            m.get<Hash>(fragment+0x18)!=key || m.pointer(fragment+0x30)!=owner)return false;
        joint=m.number(fragment+0x50);
        count=m.number(fragment+0x338);
        if (joint<0 || count<=0 || count>int(capacity) || m.number(fragment+0x348)!=1 ||
            m.number(fragment+0x358)!=count || !dest.load(m,fragment) || dest.count!=count ||
            !m.read(m.pointer(fragment+0x330,2),hide,count*2) ||
            !m.read(m.pointer(fragment+0x340,2),&cap,2) ||
            !m.read(m.pointer(fragment+0x350,2),enable,count*2) || !source.compatible(m,cap))return false;
        for(int k=0;k<count;++k) {
            if (!source.compatible(m,hide[k]) || !dest.compatible(m,enable[k]) ||
                source.names[hide[k]]!=dest.names[enable[k]] || hide[k]==cap)return false;
            for(int j=0;j<k;++j)if(hide[k]==hide[j] || enable[k]==enable[j])return false;
        }
        return true;
    }
};

// Both the row list and the independent definition reference list must
// converge on the same loaded package. Never cache a pointer across ticks.
// No substitution into the actor's stock slots, no generated rows and no
// reliance on the other actor's face/helmet group numbers.
inline bool commonHead(const Memory& m,const Resources& source,NativeRow& row,Groups& child) {
    struct Layout { Hash tag; int fromLeft,fromRight,fromOwner; };
    // Relative indices in the stock core_common resource and binding arrays.
    static constexpr Layout layouts[]={
        {0x1e2619b6adc0be76ull,-49, 34, 158},
        {0x150ff0ded14df3a1ull,-26,-59,   0},
        {0x1b1eb6c40eefd02full, 30, 27, 108},
        {0x181753d1701ee1e8ull, 21,  2,  65},
        {0x4786a8ee38bd9bf8ull,-14, -9,-139},
        {0x4177e308fb1bbf6aull,-48,-11,-216},
        {0x4a8e0be0d78e8a3full,-30,-27,-104},
        {0x447f45fb99ecadb1ull, -8, -4,-176},
        {0x12088dec327d055aull,-68,-71, -41},
        {0x212d7ca94c91acbdull, 36, 37, 194},
        {0x4d956ed3765f7886ull,-67,-72, -74},
    };
    if (!source.owner || !source.left || !source.right || !m.resident)return false;
    const Hash tag=m.get<Hash>(source.left);
    if (tag!=m.get<Hash>(source.right))return false;
    for(const auto& l:layouts)if (l.tag==tag) {
        const Address head=source.left+224*l.fromLeft,owner=source.owner+8*l.fromOwner;
        if (head!=source.right+224*l.fromRight || !m.resident(source.left,head) ||
            !m.resident(source.owner,owner) || !m.resident(owner,head) ||
            m.get<Hash>(head)!=0x150ff0ded14df3a1ull ||
            m.get<Hash>(m.pointer(owner)+0x18)!=0x78a043246a565ff3ull)return false;
        const Address actorDef=m.pointer(owner+8);
        Resources rows{};
        Groups parent{};
        return actorDef && rows.load(m,actorDef) && rows.owner==owner && rows.head==head &&
               parent.load(m,actorDef) && row.decode(m,head,owner,headKey,parent,child) &&
               m.resident(actorDef,row.fragment) && m.resident(head,row.fragment) &&
               parent.names[row.cap]==neckGroup && child.names[0]==leaderHead &&
               child.count==2 && child.names[1]==helmet;
    }
    return false;
}

inline bool face(Hash h) {
    return h==name("mongols_01_head_grp") || h==name("mongols_02_head_grp") ||
           h==name("mongols_03_head_grp") || h==name("mongols_04_head_grp") ||
           h==name("mongols_05_head_grp") || h==leaderHead;
}
inline bool extra(Hash h) {
    // Verified against the local group tables. The accessory classifications
    // also use the TsushimaVR head-group research (third_party/tsushimavr/LICENSE).
    static constexpr Hash hashes[]={
        name("mongols_head_hair_long_grp"),name("mongols_hair_pigtails_grp"),
        name("mongols_eyebrows_delrosarioxingu_grp"),name("mongols_eyebrows_chenandrew_grp"),
        name("mongols_eyebrows_hanjosh_grp"),name("mongols_eyebrows_lieukane_grp"),
        name("mongols_eyebrows_parktim_grp"),name("mongols_eyebrows_yeedavid_grp"),
        name("mongols_facial_hair_v1_grp"),name("mongols_facial_hair_v2_grp"),
        name("mongols_facial_hair_v3_grp"),name("mongols_facial_hair_v4_grp"),
        name("mongols_facial_hair_v5_grp"),name("mongols_grenadier_helmets_grp"),
        name("mongols_melee_oni_mask_01_grp"),name("mongols_ranged_oni_mask_01_grp"),
        name("mongols_proto_helmet_basic_grp"),name("mongols_proto_helmet_grenader_grp"),
        name("mongols_proto_helmet_warlord_grp"),name("mongols_ranged_tribe_05_costume_shaman_helmet_grp"),
        helmet,0x01ea76f7b779c63full,0x08139884e7b8bd32ull,0x2135c60fb996a15eull,
        0x2dc698f9ee7f3d9cull,0x30635305b8041623ull,0x30653a929a9cde60ull,
        0x30672fb4a8cb3579ull,0x33efba871ebe348full,0x550e0d02ce86c3f3ull,
        0x5fcbdc8955c3abecull,0x8ba7fe8b8cc92349ull,0x9770cf5601e907aeull,
        0xa73513f3f01944fdull,0xb662a0e9ee86b9c2ull,0xb664888f370610feull,
        0xb6667d98df4dd918ull,0xd60e54f580744ee2ull
    };
    for (Hash accessory:hashes)if (h==accessory)return true;
    return false;
}

struct Plan {
    static constexpr int maxHidden=20;
    int hide[maxHidden]{},n=0,show[8]{},count=0,stump=-1;
    int joint=-1;
    NativeRow row{};
    Groups child{};
    bool arrange(const Memory& m,const Groups& body,const Resources& resources,Part part,int index) {
        const bool isHead=part==Part::Head;
        if (!nativePart(part) || index<0 || index>=1024)return false;
        const Hash key=isHead?headKey:part==Part::Right?rightKey:leftKey;
        const Address entry=isHead?resources.head:part==Part::Right?resources.right:resources.left;
        if (!entry) {
            if (!isHead || body.locate(neckGroup)<0 || !commonHead(m,resources,row,child))return false;
        } else if (!row.decode(m,entry,resources.owner,key,body,child))return false;
        if (row.joint!=index)return false;
        joint=index;
        stump=isHead?body.locate(neckGroup):int(row.cap);
        if (!body.compatible(m,stump) || !body.off(stump))return false;
        if (!isHead) {
            for(int k=0;k<row.count;++k)if (!body.off(row.hide[k])) {
                hide[n++]=row.hide[k];
                show[count++]=row.enable[k];
            }
            return count>0;
        }
        if (child.count!=2 || child.names[0]!=leaderHead || child.names[1]!=helmet)return false;
        int faces=0;
        show[count++]=0;
        for (int i=0;i<body.count;++i) {
            if (body.off(i))continue;
            const auto id=body.names[i];
            if (face(id))++faces;
            else if (!extra(id))continue;
            if (n>=maxHidden || !body.compatible(m,i))return false;
            if (id==helmet) {
                if(count!=1)return false;
                show[count++]=1;
            }
            hide[n++]=i;
        }
        return faces==1;
    }
};

constexpr Hash jointName(Part part) {
    switch(part) {
    case Part::Left:return name("l_forearm");
    case Part::Right:return name("r_forearm");
    case Part::Head:return name("c_head");
    case Part::LeftArm:return name("l_arm");
    case Part::RightArm:return name("r_arm");
    case Part::LeftHand:return name("l_hand");
    case Part::RightHand:return name("r_hand");
    case Part::LeftThigh:return name("l_upleg");
    case Part::RightThigh:return name("r_upleg");
    case Part::LeftShin:return name("l_leg");
    case Part::RightShin:return name("r_leg");
    case Part::LeftFoot:return name("l_foot");
    case Part::RightFoot:return name("r_foot");
    default:return 0;
    }
}
struct Rig {
    Address pose=0;
    int count=0;
    Hash hashes[1024]{};
    bool load(const Memory& m,Address def,Address object) {
        const Address skeleton=m.pointer(def+0x190);
        if (!skeleton)return false;
        const Address rig=m.pointer(skeleton+0x18);
        if (!rig)return false;
        count=m.number(rig+0x18);
        pose=m.pointer(object+0x278);
        return pose && count>=64 && count<=1024 && m.number(object+0x280)==count+1 &&
            m.read(m.pointer(rig+0x20),hashes,sizeof(Hash)*count);
    }
    int find(Hash h) const {
        for (int j=0;j<count;++j)if (hashes[j]==h)return j;
        return -1;
    }
    bool point(const Memory& m,int index,V3& p) const {
        return index>=0 && index<count && m.read(pose+64*(index+1)+48,&p,sizeof p) && valid(p);
    }
    // The old native-only selection remains available if the optional
    // renderer is disabled. Use actual knuckles and forefoot, never a
    // hard-coded model axis. A missing joint only removes its own segment.
    Targets snapshot(const Memory& m,bool extended=false) const {
        Targets points;
        V3 neck{},head{};
        if (point(m,find(name("c_neck")),neck) && point(m,find(name("c_head")),head))
            points.add(Part::Head,neck,head);
        for (const bool left:{true,false}) {
            V3 shoulder{},elbow{},hand{},knuckle{},hip{},knee{},foot{},ball{};
            const auto arm=left?Part::LeftArm:Part::RightArm;
            const auto forearm=left?Part::Left:Part::Right;
            const auto wrist=left?Part::LeftHand:Part::RightHand;
            if (point(m,find(jointName(arm)),shoulder) &&
                point(m,find(jointName(forearm)),elbow) && point(m,find(jointName(wrist)),hand)) {
                const V3 split=along(shoulder,elbow,.70f);
                // Preserve the authored elbow capture zone.
                points.add(forearm,split,elbow);
                points.add(forearm,elbow,hand);
                if (extended) {
                    points.add(arm,shoulder,split);
                    if(point(m,find(left?name("l_handmiddle1"):name("r_handmiddle1")),knuckle))
                        points.add(wrist,hand,knuckle);
                }
            }
            if (!extended)continue;
            const auto thigh=left?Part::LeftThigh:Part::RightThigh;
            const auto shin=left?Part::LeftShin:Part::RightShin;
            const auto ankle=left?Part::LeftFoot:Part::RightFoot;
            if (point(m,find(jointName(thigh)),hip) && point(m,find(jointName(shin)),knee) &&
                point(m,find(jointName(ankle)),foot)) {
                points.add(thigh,hip,knee);
                points.add(shin,knee,foot);
                if (point(m,find(left?name("l_ball"):name("r_ball")),ball))
                    points.add(ankle,foot,ball);
            }
        }
        return points;
    }
};
}

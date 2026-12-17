#pragma once
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include "fragment_data.h"
#include "fragment_layout.h"

namespace death_fx {
// All offsets are relative to one of the supported, fingerprinted game images.
// Validate exact code and RIP references before permitting any optional calls.
inline bool verify(const Memory& m,Address base,const Layout& r,bool& spray,bool& decal) {
    auto exact=[&](NativeTarget w) {
        unsigned char code[32];
        return m.read(base+w.offset,code,sizeof code) && signature32(code)==w.signature;
    };
    auto target=[&](uint32_t end,uint32_t expected) {
        return static_cast<uint32_t>(end+m.get<int32_t>(base+end-4))==expected;
    };
    auto call=[&](uint32_t site,NativeTarget w) {
        return exact(w) && m.get<uint8_t>(base+site)==0xe8 && target(site+5,w.offset);
    };
    const uint32_t x=r.worker;
    const auto blood=r.preferenceRead;
    const auto manager=r.worker==november.worker?0x657665u:0x657565u;
    const auto source=r.worker==november.worker?0x6374fdu:0x6373fdu;
    const auto script=r.worker==november.worker?0xcef336u:0xceee46u;
    spray=target(manager+7,r.bloodManager) && call(source,r.bloodMake) &&
        call(source+0x14,r.detach) && call(source+0x21,r.bloodStart) && call(x+0x3ef,r.attach);
    decal=call(script,r.decals);
    return m.get<uint32_t>(base+blood)==0x05b60f44u && target(blood+8,r.preference) &&
        m.get<Hash>(base+blood+15+m.get<int32_t>(base+blood+11))==0x6f6c625f776f6873ull &&
        call(x+0xf8,r.groups) && call(x+0x172,r.removeGroup) && call(x+0x26d,r.addGroup) &&
        call(x+0x308,r.spawn) && call(x+0x319,r.root) && call(x+0x38d,r.material) &&
        call(x+0x3bd,r.visualState) && call(x+0x3d6,r.joint) && call(x+0x42d,r.detach) &&
        call(x+0x43e,r.simulate) && exact(r.linear) && exact(r.angular) &&
        m.pointer(base+r.fragmentVt+0x178)==base+r.linear.offset &&
        m.pointer(base+r.fragmentVt+0x180)==base+r.angular.offset &&
        target(x+0x6a4,r.clock) && target(x+0x6b8,r.ticks) && m.get<double>(base+r.ticks)==1440.0 &&
        m.pointer(base+r.expiryVt)==base+r.update.offset && exact(r.update) &&
        target(r.update.offset+0x2f,r.clock) && call(r.update.offset+0x14e,r.destroy);
}

// The ordinary wrapper looks up a character joint. Rigid children don't
// have that skeleton. Both game versions use -1 for the root, then tail
// call this entry to transform a world-space stamp into object space.
inline bool verifiedRootPaint(const Memory& m,Address base,const Layout& r) {
    const auto a=r.decals.offset+0x87, b=r.indexedPaint.offset;
    const bool updated=r.worker==november.worker;
    const auto dispatch=updated?0x5874d0u:0x587370u;
    const auto layer=updated?0x9d6b30u:0x9d6640u;
    unsigned char code[32];
    const auto branch=[&](uint32_t site,uint32_t dest,uint8_t opcode) {
        return m.get<uint8_t>(base+site)==opcode &&
            site+5+m.get<int32_t>(base+site+1)==dest;
    };
    return m.read(base+b,code,sizeof code) && signature32(code)==r.indexedPaint.signature &&
        m.get<uint32_t>(base+r.decals.offset+0x55)==0xffffffffu &&
        branch(a,b,0xe9) && branch(b+0x2a5,dispatch,0xe8) &&
        branch(dispatch+0x17,layer,0xe8);
}

struct Calls {
    using GroupChange=void(*)(Address,Address);
    using Attach=void(*)(Address,Address,int,int);
    using Make=Address(*)(Address,Hash,int,int,Address,Hash,Address,Address,Address,int,const float*,Address);
    using Velocity=void(*)(Address,const float*);
    using Paint=void(*)(Address,float,Hash,const float*,float,const float*,float,float,float,bool,float);
    Make spawn;
    Address (*root)(Address);
    Address (*groups)(Address);
    GroupChange removeGroup,addGroup;
    int (*joint)(Address,Hash);
    void (*detach)(Address,Address,int);
    void (*simulate)(Address,int);
    Velocity linear,angular;
    void (*destroy)(Address);
    void (*material)(Address,Address,Address,Address,int);
    void (*visualState)(Address,Address);
    Address (*bloodMake)(Address,int,Address);
    Attach attach;
    void (*bloodStart)(Address,int);
    Paint decals;
    using RootPaint=void(*)(Address,float,int,const float*,float,const float*,float,float,float,bool,float);
    RootPaint indexedPaint=nullptr;
    static Calls bind(Address base,const Layout& r) {
        return {
            reinterpret_cast<Make>(base+r.spawn.offset),
            reinterpret_cast<decltype(root)>(base+r.root.offset),
            reinterpret_cast<decltype(groups)>(base+r.groups.offset),
            reinterpret_cast<GroupChange>(base+r.removeGroup.offset),
            reinterpret_cast<GroupChange>(base+r.addGroup.offset),
            reinterpret_cast<decltype(joint)>(base+r.joint.offset),
            reinterpret_cast<decltype(detach)>(base+r.detach.offset),
            reinterpret_cast<decltype(simulate)>(base+r.simulate.offset),
            reinterpret_cast<Velocity>(base+r.linear.offset),
            reinterpret_cast<Velocity>(base+r.angular.offset),
            reinterpret_cast<decltype(destroy)>(base+r.destroy.offset),
            reinterpret_cast<decltype(material)>(base+r.material.offset),
            reinterpret_cast<decltype(visualState)>(base+r.visualState.offset),
            reinterpret_cast<decltype(bloodMake)>(base+r.bloodMake.offset),
            reinterpret_cast<Attach>(base+r.attach.offset),
            reinterpret_cast<decltype(bloodStart)>(base+r.bloodStart.offset),
            reinterpret_cast<Paint>(base+r.decals.offset),
            reinterpret_cast<RootPaint>(base+r.indexedPaint.offset)
        };
    }
};

// The low-pose collision capsule includes clothing and equipment. Use only
// named body spans for blood, and keep the position along the span so an
// early contact follows the same skin when the death reaction moves it.
struct WoundMark {
    Victim victim{};
    Address model=0;
    unsigned scene=0;
    Hash site=0;
    int index=-1,other=-1;
    float fraction=0,bias=0;
    V3 direction{};
    bool current(const Victim& v,Address owner,unsigned serial)const{
        return site && model && model==owner && scene==serial && victim.same(v);
    }
    static WoundMark locate(const Memory& m,const Rig& rig,V3 at,V3 motion,float limit) {
        struct Node { Hash key; int parent; };
        static constexpr Node nodes[]={
            {name("c_hips"),-1},{name("c_spine"),0},{name("c_spine1"),1},
            {name("c_spine2"),2},{name("c_spine3"),3},{name("c_neck"),4},{name("c_head"),5},
            {name("l_shoulder"),4},{name("l_arm"),7},{name("l_forearm"),8},{name("l_hand"),9},
            {name("r_shoulder"),4},{name("r_arm"),11},{name("r_forearm"),12},{name("r_hand"),13},
            {name("l_upleg"),0},{name("l_leg"),15},{name("l_foot"),16},
            {name("r_upleg"),0},{name("r_leg"),18},{name("r_foot"),19}
        };
        constexpr int n=sizeof(nodes)/sizeof(nodes[0]);
        if(!valid(at) || !(limit>0.f && std::isfinite(limit)))return {};
        int indices[n];
        V3 points[n]{};
        WoundMark best{};
        float d2=limit*limit;
        for(int i=0;i<n;++i) {
            indices[i]=rig.find(nodes[i].key);
            if(!rig.point(m,indices[i],points[i])){indices[i]=-1;continue;}
            const int j=nodes[i].parent;
            if(j<0 || indices[j]<0)continue;
            const V3 axis=sub(points[i],points[j]);
            const float size=dot(axis,axis);
            if(!(size>1.f && size<65.f*65.f))continue;
            const float t=fmaxf(0.f,fminf(1.f,dot(sub(at,points[j]),axis)/size));
            const V3 delta=sub(along(points[j],points[i],t),at);
            const float dist=dot(delta,delta);
            if(!(dist<=d2))continue;
            d2=dist;
            const int nearEnd=t<.5f?j:i;
            best.site=nodes[nearEnd].key;
            best.index=indices[nearEnd];best.other=indices[nearEnd==i?j:i];
            best.fraction=fminf(t,1.f-t);
            best.direction=delta;
        }
        if(!best.site)return {};
        // Pull the centre toward the touched side, keeping the 16 cm
        // projection over the surface even at the capsule's outer edge.
        if(d2<.01f)best.direction=motion;
        const float length=len(best.direction);
        if(!(length>.001f && std::isfinite(length)))return {};
        best.direction=mul(best.direction,1.f/length);
        best.bias=fminf(8.f,sqrtf(d2));
        return best;
    }
};

// The character remains owned by the game's lethal-hit and ragdoll path. The
// separate fragment uses the game's renderer, rigid body, LOD and cleanup.
// No pointer to an object or asset is kept after apply() completes.
struct Presentation {
    const Memory& m;
    const Calls& game;
    const Layout& layout;
    Address base,actor,definition,model;
    bool spray,decal;
    enum Result : int { Unavailable, NoJointHit, NoPiece, SpawnFailed, Rejected, Shown };
    Match hit{};
    bool spawned=false,painted=false,emitted=false,committed=false;
    Address piece=0;
    int cap=-1,removed=0;
    Groups body{};
    Plan plan{};
    Hash jointKey=0;
    bool piecePainted=false,stampQueued=false;
    static bool point(const Memory& m,Address owner,int slot,V3& result) {
        if(!owner || slot < -1 || slot>=1024)return false;
        const auto pose=m.pointer(owner+0x278,16);
        const auto count=m.number(owner+0x280);
        return pose && slot+1<count && count<=1025 &&
            m.read(pose+64*(slot+1)+48,&result,sizeof result) && valid(result);
    }
    // Called once under its own exception boundary after visibility has
    // committed. Never execute inventory or skeleton lookup on a rigid child.
    void paintPiece() {
        if(!committed || !piece || piecePainted || !decal || !game.indexedPaint ||
           !eligible() || !compatibleChild() || m.pointer(piece+0x38) ||
           m.get<Address>(plan.row.fragment+0x190,1)!=0)return;
        const auto renderer=m.pointer(piece+0x2e8);
        const auto info=m.pointer(renderer+0x48);
        if(!info || !(m.get<uint8_t>(info+0xe1)&4) || !m.pointer(info+0xd0) ||
           m.pointer(renderer+0x68)!=piece || !valid(hit.direction))return;
        V3 anchor{},seam{};
        if(!point(m,piece,-1,anchor) ||
           !point(m,model,plan.joint,seam) || !(len(sub(seam,anchor))<60.f))return;
        // Use the actual cut face, never the dead character's old hit point.
        if(hit.part==Part::Head){
            V3 neck{};
            const int index=game.joint(actor,name("c_neck"));
            if(index>=0 && point(m,model,index,neck) && len(sub(neck,anchor))<32.f)
                seam=along(neck,seam,.35f);
        }
        alignas(16) const float at[4]={seam.x,seam.y,seam.z,1};
        alignas(16) const float dir[4]={hit.direction.x,hit.direction.y,hit.direction.z,0};
        const auto oldState=m.pointer(renderer+0xa8);
        const int before=oldState?m.number(oldState+0x700):0;
        if(before<0 || before>=16)return;
        game.indexedPaint(piece,1.f,-1,at,16.f,dir,1.f,1.f,1.f,true,-1.f/255.f);
        piecePainted=true;
        const auto state=m.pointer(renderer+0xa8);
        const int n=state?m.number(state+0x700):0;
        stampQueued=n>before && n<=16 &&
            m.get<float>(state+0x70*(n-1)+0x58)>0.f;
    }

    bool eligible() const {
        const float hp=m.get<float>(actor+0x1974,1.f);
        return m.bloodOn(base+layout.preference) && m.pointer(actor+0x28)==definition &&
            m.number(actor+0x3dfc)==3 && hp<=0 && std::isfinite(hp) &&
            !(m.get<uint8_t>(actor+0xe2,8)&8);
    }
    static bool fits(Address p) {return Memory::address(p) && !(p&7);}
    bool inCode(Address p) const {return p>base+4096 && p<base+0x1100000;}
    bool effectExists(Address entry) const {
        const Address table=m.pointer(entry);
        return table>base+0x10b0000 && table<base+0x1500000 && inCode(m.get<Address>(table+0x1c0));
    }
    void woundBlood(const WoundMark& mark) {
        if((!spray && !decal) || painted || emitted || !mark.site ||
           mark.index<0 || mark.other<0 || mark.model!=model ||
           mark.victim.actor!=actor || mark.victim.definition!=definition ||
           !eligible() || game.joint(actor,mark.site)!=mark.index)return;
        V3 a{},b{};
        if(!point(m,model,mark.index,a) || !point(m,model,mark.other,b))return;
        const float size=len(sub(b,a));
        if(!(size>1.f && size<65.f))return;
        const auto at=sub(along(a,b,mark.fraction),mul(mark.direction,mark.bias));
        if(valid(at))bloodAt(mark.site,mark.index,at,mark.direction);
    }
    void blood() {
        // Use the same show_blood switch for the fragment, decal and particles.
        if (!eligible())return;
        const Hash site=hit.part==Part::Head?name("c_neck"):jointKey;
        const int index=game.joint(actor,site);
        if(index<0 || index>=1024)return;
        V3 seam=hit.at;
        if (decal) {
            // A moving ragdoll may already be far from hit.at. For split
            // surfaces both draws sample this renderer, so centre the stamp
            // across the seam with a small bias to the separating side.
            if(!point(m,model,index,seam))seam=hit.at;
            if(!piece && valid(hit.at)){
                const auto delta=sub(hit.at,seam);
                const float dist=len(delta);
                if(dist>1.f && dist<95.f)seam=add(seam,mul(delta,fminf(.35f,4.f/dist)));
            }
        }
        bloodAt(site,index,seam,hit.direction);
    }
    void bloodAt(Hash site,int index,V3 seam,V3 dir) {
        if(decal) {
            alignas(16) const float at[4]={seam.x,seam.y,seam.z,1};
            alignas(16) const float direction[4]={dir.x,dir.y,dir.z,0};
            game.decals(actor,1.f,site,at,piece?12.f:16.f,direction,1.f,1.f,1.f,true,-1.f/255.f);
            painted=true;
        }
        if (!spray)return;
        for(int i=0;i<9;++i) {
            const Address resource=m.pointer(base+layout.bloodManager+0x88+8*i);
            if (!resource || !effectExists(resource))continue;
            const Address emitter=game.bloodMake(resource,0x102,0);
            if (fits(emitter)) {
                game.attach(emitter,actor,index,0x13);
                game.bloodStart(emitter,-1);
                emitted=true;
            }
            break;
        }
    }
    // Match stock clothing variants by material ID. Never copy an unrelated
    // helmet, face or accessory into a child slot.
    void materials(Address original,Address child) const {
        const auto flags=m.get<uint8_t>(original+0x38);
        const Address dst=m.pointer(child+0x70),src=m.pointer(original+0x70);
        const Address childInfo=m.pointer(child+0x48);
        if ((flags&0x40) && dst && src && plan.child.meshes<=128) {
            struct Pair {Address key,value;};
            Pair overrides[8]{};
            int found=0;
            for(int k=0;k<plan.n && found<8;++k) {
                uint16_t bounds[2]{};
                if (!m.read(body.record(plan.hide[k]),bounds,4) || bounds[1]>body.meshes)continue;
                for(int i=bounds[0];i<bounds[1] && found<8;++i) {
                    const Address a=m.pointer(src+32*i);
                    const Address current=m.pointer(src+32*i+8);
                    if (!a || !current)continue;
                    const Address key=m.pointer(a+16);
                    if (!key || key==current)continue;
                    int j=0;while(j<found && overrides[j].key!=key)++j;
                    if(j==found)overrides[found++]={key,current};
                }
            }
            const int meshes=childInfo?m.number(childInfo+8):-1;
            if(meshes==plan.child.meshes)for(int i=0;i<meshes && found;++i) {
                const Address record=dst+32*i,key=m.pointer(record+8);
                for(int k=0;k<found;++k)if (overrides[k].key==key) {
                    const Address hash=m.get<Address>(key+0x18);
                    if (hash)game.material(child,record,hash,overrides[k].value,1);
                    break;
                }
            }
        }
        // Both retail calls pass the destination renderer and the original
        // renderer. The game consults the variation table of each object.
        if ((flags&0x20) && childInfo && m.pointer(childInfo+0xc0) && m.pointer(original+0x48))
            game.visualState(child,original);
    }
    // Called under a separate narrow SEH guard on errors. Ignore actors already
    // reclaimed by the engine. Never remove a fragment that has been committed.
    void rollback() {
        if (committed)return;
        // Reverse only group changes that actually took effect. Even if the
        // actor went away, a separate uncommitted child must be retired.
        if ((removed || cap>=0) && m.pointer(actor+0x28)==definition &&
            !(m.get<uint8_t>(actor+0xe2,8)&8) && m.pointer(actor+0x2e8) &&
            m.pointer(game.groups(actor))==body.base && body.refresh(m,actor)) {
            if(cap>=0 && !body.off(cap))game.removeGroup(actor,body.record(cap));
            while(removed>0) {
                const int index=plan.hide[--removed];
                if(body.off(index))game.addGroup(actor,body.record(index));
            }
            cap=-1;
        }
        if (piece && m.pointer(piece)==base+layout.fragmentVt &&
            m.pointer(piece+0x28)==plan.row.fragment && !(m.get<uint8_t>(piece+0xe2,8)&8))
            game.destroy(piece);
        piece=0;
    }
    bool compatibleChild() {
        if (m.pointer(piece)!=base+layout.fragmentVt ||
            m.pointer(piece+0x590)!=base+layout.expiryVt ||
            m.pointer(piece+0x28)!=plan.row.fragment ||
            !m.pointer(piece+0x2e8) || !m.pointer(piece+0x4f0) ||
            m.pointer(game.groups(piece))!=plan.child.base ||
            (m.get<uint8_t>(piece+0xe2,8)&8))return false;
        return true;
    }
    bool spawnFragment(Address renderer) {
        // Mirror the 12-argument stock call with the original asset, identity
        // local transform and victim joint. Spawn before editing the victim so
        // resource failure cannot invisibly remove a body part.
        alignas(16) static constexpr float identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
        const Address parent=m.pointer(actor+0x30);
        const int now=m.number(base+layout.clock);
        const Address context=parent?m.get<Address>(parent+0x38,1):1;
        if (!parent || (context && !fits(context)) || now<0 || now>0x7fffffff-14400 || !eligible())return false;
        const Address instance=game.spawn(plan.row.data,~Hash(0),0,0,0,name("c_root"),
                                          actor,parent,actor,plan.joint,identity,0);
        if (!fits(instance))return false;
        spawned=true;
        if (!m.pointer(instance+0x50))return false;
        piece=game.root(instance);
        if (!fits(piece) || piece==actor || m.pointer(piece)!=base+layout.fragmentVt) {
            piece=0;
            return false;
        }
        if (!compatibleChild())return false;
        // Schedule native cleanup immediately, even if later validation fails.
        *reinterpret_cast<int*>(piece+0x5c8)=now+14400;
        materials(renderer,m.pointer(piece+0x2e8));
        game.detach(piece,0,0x13);
        if (!compatibleChild() || m.pointer(piece+0x38))return false;
        game.simulate(piece+0x300,2);
        // The stock call uses two aligned 4-float vectors. Keep the impulse
        // modest and derived from this hit, without touching the actor's velocity.
        const float speed=fminf(175.f,45.f+hit.speed*6.f);
        const auto d=hit.direction;
        alignas(16) const float translation[4]={d.x*speed,d.y*speed,d.z*speed+45.f,0};
        alignas(16) const float spin[4]={-.09f*d.y,.09f*d.x,.04f*d.z,0};
        game.linear(piece,translation);
        game.angular(piece,spin);
        *reinterpret_cast<int*>(piece+0x5c8)=now+14400;
        // A stock instance can start with visible variants. Reconcile both
        // directions, so a bare actor does not gain a spare helmet or sleeve.
        if (!plan.child.refresh(m,piece))return false;
        bool visible[NativeRow::capacity]{};
        for (int i=0;i<plan.count;++i)visible[plan.show[i]]=true;
        for (int i=0;i<plan.child.count;++i) {
            if (visible[i] && plan.child.off(i))game.addGroup(piece,plan.child.record(i));
            if (!visible[i] && !plan.child.off(i))game.removeGroup(piece,plan.child.record(i));
        }
        if(!plan.child.refresh(m,piece))return false;
        for(int i=0;i<plan.child.count;++i)if(plan.child.off(i)==visible[i])return false;
        return true;
    }
    int apply(const Match& selected,bool paintNow=true) {
        if (!eligible() || !model || !definition || !actor || !m.pointer(actor+0x4f0))return Unavailable;
        const Address renderer=m.pointer(actor+0x2e8);
        if (!renderer || !m.pointer(renderer+0x48) || !m.pointer(actor+0x30))return Unavailable;
        if (selected.part==Part::None)return NoJointHit;
        if (!nativePart(selected.part))return NoPiece;
        Resources source{};
        if (!source.load(m,definition))return Unavailable;
        const Address table=game.groups(actor);
        if(!fits(table) || !body.load(m,table-0x90,actor))return Unavailable;
        Rig rig{};
        if(!rig.load(m,table-0x90,model))return Unavailable;
        hit=selected;
        if (hit.part==Part::None)return NoJointHit;
        jointKey=jointName(hit.part);
        const int index=rig.find(jointKey);
        if (index<0 || game.joint(actor,jointKey)!=index || !plan.arrange(m,body,source,hit.part,index))return NoPiece;
        // Stock actors pre-arm the row references when they spawn. They are
        // resources, not evidence that an effect has already played.
        const Address own[3]={source.left,source.right,source.head};
        for (int k=0;k<3;++k) {
            const Address current=m.get<Address>(actor+0x4028+8*k,1);
            if(current && current!=own[k])return NoPiece;
        }
        if (!spawnFragment(renderer))return SpawnFailed;
        if(!eligible() || m.pointer(actor+0x2e8)!=renderer || game.groups(actor)!=table ||
           !body.refresh(m,actor) || !body.off(plan.stump))return Rejected;
        for(int k=0;k<plan.n;++k)if(body.off(plan.hide[k]))return Rejected;
        for(int k=0;k<plan.n;++k) {
            ++removed;
            game.removeGroup(actor,body.record(plan.hide[k]));
        }
        cap=plan.stump;
        game.addGroup(actor,body.record(cap));
        if (!body.refresh(m,actor) || body.off(cap))return Rejected;
        for (int k=0;k<plan.n;++k)if(!body.off(plan.hide[k]))return Rejected;
        committed=true;
        if(paintNow)blood();
        return Shown;
    }
};
}

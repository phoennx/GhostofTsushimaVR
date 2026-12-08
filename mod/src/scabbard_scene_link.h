#pragma once
#include "avatar_rig.h"
#include "contact_control.h"

// The input worker asks for the physical space occupied by a carried sheath
// or loose blade. Only the pose job owns the native collision acquisition;
// it publishes immutable geometry for that same rig after adding Jin's body.
namespace scabbard_scene_link {
using contact_constraints::V;
struct Snapshot {
    contact_service::Service::Snapshot world;
    contact_service::Request request;
    std::shared_ptr<const contact_scene::Scene> scene;
    std::shared_ptr<const contact_scene::Scene> withSteel;
    uint64_t serial=0;
    bool freeHand=false;
    V playerRoot{};bool havePlayerRoot=false;
    uint64_t posedAt=0; // immutable skin time, independent of the earlier physics capture
    float turnDegrees=0;
    bool currentBody(uint64_t now)const{
        return scene && posedAt && now>=posedAt && now-posedAt<=100000000ull;
    }
};
// The pose worker publishes Jin's colliders on top of an immutable world
// capture. A newer, already prepared world can arrive before the next skin
// job. Carry the measured player suffix into that revision, in the same
// local basis. The requested path is subsequently swept through both.
inline bool refreshWorld(Snapshot& snapshot){
    auto &service=contact_control::service;
    auto fresh=snapshot.world;
    if(!service.refreshForPreview(snapshot.request,fresh))return false;
    if(fresh.publication==snapshot.world.publication)return true;
    const auto &old=snapshot.world.scene;
    auto replace=[&](const std::shared_ptr<const contact_scene::Scene>& combined,
                     std::shared_ptr<const contact_scene::Scene>& out){
        if(!combined){out.reset();return true;}
        const size_t prefix=old->surfaces.size(),n=combined->surfaces.size();
        if(n<prefix||!std::equal(old->surfaces.begin(),old->surfaces.end(),combined->surfaces.begin())||
           (!combined->motion.empty()&&combined->motion.size()!=n))return false;
        if(n==prefix){out=fresh.scene;return true;}
        auto scene=std::make_shared<contact_scene::Scene>(*fresh.scene);
        if(scene->motion.empty())scene->motion.resize(scene->surfaces.size(),contact_motion::Sample::firstObservation());
        for(size_t i=prefix;i<n;++i){
            const auto &s=combined->surfaces[i];
            if(!s||s->kind!=contact_constraints::Kind::Player)return false;
            scene->surfaces.push_back(s);
            scene->motion.push_back(combined->motion.empty()?contact_motion::Sample::firstObservation():combined->motion[i]);
        }
        out=std::move(scene);return true;
    };
    decltype(snapshot.scene) scene,withSteel;
    if(!replace(snapshot.scene,scene)||!replace(snapshot.withSteel,withSteel))return false;
    snapshot.scene=std::move(scene);snapshot.withSteel=std::move(withSteel);snapshot.world=std::move(fresh);return true;
}
class Link {
    std::mutex lock;
    std::atomic<uint64_t> until{0};
    avatar_rig::Owner owner{};
    struct Area {uint64_t time=0;V low{},high{};};
    Area areas[2]{}; // independent when the left hand and the loose blade coexist
    Snapshot latest{};
public:
    bool needed(uint64_t now)const{return now && now<=until.load(std::memory_order_acquire);}
    std::shared_ptr<const contact_scene::Scene> previousPair(const avatar_rig::Owner& rig,uint64_t serial,bool freeHand){
        std::unique_lock<std::mutex> guard(lock,std::try_to_lock);
        if(!guard.owns_lock()||!owner.matches(rig)||!serial||latest.serial!=serial||latest.freeHand!=freeHand)return {};
        return latest.withSteel;
    }
    bool neededNow(){
        auto end=until.load(std::memory_order_acquire);
        if(!end)return false;
        if(contact_control::nowNs()<=end)return true;
        until.compare_exchange_strong(end,0,std::memory_order_acq_rel);
        return false;
    }
    bool demand(const avatar_rig::Owner& rig,uint64_t now,V a,V b,Snapshot &out,bool loose=false){
        using namespace contact_constraints;
        if(!rig.valid()||rig.joints!=655||!now||!finite(a)||!finite(b))return false;
        std::unique_lock<std::mutex> guard(lock,std::try_to_lock);
        if(!guard.owns_lock())return false;
        if(!owner.matches(rig)||!needed(now)){latest={};areas[0]=areas[1]={};}
        auto &area=areas[loose?1:0];
        if(area.time&&now<area.time)return false;
        for(unsigned i=0;i<3;++i){
            if(a[i]>b[i]||b[i]-a[i]>10)return false;
        }
        area={now,a,b};owner=rig;until.store(now+100000000ull,std::memory_order_release);
        // A 30 Hz game tick can use terrain sampled 60-95 ms before the
        // player pose. Let the caller merge that fresh pose with the latest
        // world. No expired world is accepted by query or validAtCommit.
        if(!latest.currentBody(now)||latest.request.model!=rig.model||now<latest.scene->time)return false;
        out=latest;out.request.time=now;
        return true;
    }
    bool bounds(const avatar_rig::Owner& rig,uint64_t now,V& a,V& b,bool existing){
        if(!needed(now))return false;
        std::unique_lock<std::mutex> guard(lock,std::try_to_lock);
        if(!guard.owns_lock()||!owner.matches(rig)||!needed(now))return false;
        bool added=false;
        for(const auto& area:areas){
            if(!area.time||(now>=area.time&&now-area.time>100000000ull))continue;
            V lo=area.low,hi=area.high;
            if(existing)for(unsigned i=0;i<3;++i){lo[i]=std::min(a[i],lo[i]);hi[i]=std::max(b[i],hi[i]);}
            // A sword left far behind cannot invalidate the primary pose
            // job's 12 m native acquisition or steal its hand coverage.
            if(hi.x-lo.x>11.99f||hi.y-lo.y>11.99f||hi.z-lo.z>11.99f)continue;
            a=lo;b=hi;existing=added=true;
        }
        return added;
    }
    void publish(const avatar_rig::Owner& rig,const contact_service::Request& request,
                 const contact_service::Service::Snapshot& world,const std::shared_ptr<const contact_scene::Scene>& scene,
                 const std::shared_ptr<const contact_scene::Scene>& withSteel={},uint64_t serial=0,bool freeHand=false,
                 const V* playerRoot=nullptr,float turnDegrees=0){
        if(!needed(request.time)||!world.scene||!scene||!scene->complete||scene->playerOnly)return;
        std::unique_lock<std::mutex> guard(lock,std::try_to_lock);
        if(guard.owns_lock()&&owner.matches(rig)&&needed(request.time))
            latest={world,request,scene,withSteel,serial,freeHand,playerRoot?*playerRoot:V{},playerRoot!=nullptr,request.time,turnDegrees};
    }
};
inline Link link;
}

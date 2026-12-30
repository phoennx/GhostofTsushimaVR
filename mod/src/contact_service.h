#pragma once
#include "contact_cache.h"
#include "contact_runtime.h"
#include <atomic>

// Three boundaries: the body job asks for coverage, the verified native physics
// phase copies geometry, and a worker prepares owned geometry. The body never
// invokes the engine query and never waits for a mesh build. One pending copy
// bounds the queue; a late result from an old rig/load cannot become current.
namespace contact_service {
using contact_constraints::V;
using contact_constraints::finite;
using contact_constraints::sub;
struct Request {
    uint64_t epoch=0,time=0,serial=0;
    uintptr_t player=0,model=0;
    float units=0;
    V origin{},minimum{},maximum{}; // native coordinates, same origin for this epoch
    bool valid()const{
        if(!epoch||!time||!player||!model||!std::isfinite(units)||units<=0||
           !finite(origin)||!finite(minimum)||!finite(maximum))return false;
        const V extent=sub(maximum,minimum);
        return extent.x>0&&extent.y>0&&extent.z>0&&
            extent.x/units<=12&&extent.y/units<=12&&extent.z/units<=12;
    }
};
class Service {
    struct Copy {Request request;uint64_t time=0,revision=0;std::shared_ptr<contact_capture::Batch> batch;};
    std::mutex lock,workerLock;
    Request latest{},claimed{},lastBasis{},lastPrepared{};
    Copy pending{};
    bool busy=false,available=false;
    uint64_t serial=0,lastEpoch=0,lastSubmitted=0,lastTaken=0,published=0,minimumSerial=0;
    // A pose job must be able to revoke an old scene even when the capture
    // worker owns lock. This is a validity token, never a geometry timestamp.
    std::atomic<uint64_t> revision{1};
    std::atomic<uint64_t> publication{0};
    uint64_t latestRevision=1,claimedRevision=0,sceneRevision=0,cacheRevision=0;
    static_assert(std::atomic<uint64_t>::is_always_lock_free,"contact invalidation must not wait");
    contact_cache::Cache cache;
    contact_runtime::Exchange exchange;
    static bool same(V a,V b){return a.x==b.x&&a.y==b.y&&a.z==b.z;}
    static bool basis(const Request &a,const Request &b){
        return a.epoch==b.epoch&&a.player==b.player&&a.model==b.model&&a.units==b.units&&same(a.origin,b.origin);
    }
    // Keep approximately the old acquisition rate at rest. Renew earlier if
    // motion has consumed a substantial part of the 85 cm scene margin.
    bool stillCovered(uint64_t now)const{
        if(!available || !basis(lastPrepared,latest) || now<lastPrepared.time ||
           now-lastPrepared.time>=40000000ull)return false;
        const float slack=latest.units*.35f;
        for(unsigned axis=0;axis<3;++axis)
            if(latest.minimum[axis]<lastPrepared.minimum[axis]-slack ||
               latest.maximum[axis]>lastPrepared.maximum[axis]+slack)return false;
        return true;
    }
    void synchronize(){
        const auto current=revision.load(std::memory_order_acquire);
        if(current==latestRevision)return;
        latestRevision=current;latest={};pending={};available=false;minimumSerial=serial+1;
    }
    void invalidateLocked(){revision.fetch_add(1,std::memory_order_acq_rel);synchronize();}
    bool submitLocked(Request request){
        synchronize();
        if(request.epoch<lastEpoch||(request.epoch==lastEpoch&&request.time<lastSubmitted))return false;
        // A different owner, units or fixed origin requires an explicit new
        // epoch. Refuse a torn producer instead of reusing its old correction.
        if(lastBasis.valid()&&request.epoch==lastBasis.epoch&&!basis(request,lastBasis)){
            invalidateLocked();return false;
        }
        if(request.epoch!=lastEpoch)invalidateLocked();
        lastEpoch=request.epoch;lastSubmitted=request.time;request.serial=++serial;
        latest=lastBasis=request;return true;
    }
    std::shared_ptr<const contact_scene::Scene> readLocked(uint64_t epoch,uint64_t now){
        synchronize();
        if(!available||!latest.valid()||latest.epoch!=epoch||now<latest.time||
           now-latest.time>100000000ull||sceneRevision!=latestRevision)return {};
        return exchange.read(epoch,now);
    }
public:
    // Updated by the worker once per prepared world, read by the existing 5s log.
    std::atomic<uint64_t> preparedCount{0},rejectedGeometry{0},supersededCount{0},boundedGaps{0};
    uint64_t publications()const{return publication.load(std::memory_order_relaxed);}
    struct Snapshot {
        std::shared_ptr<const contact_scene::Scene> scene;
        Request request{};uint64_t revision=0,publication=0;
    };
    enum class Access {Rejected,Busy,Missing,Ready};
private:
    bool owned(const Snapshot &snapshot,const Request &request,bool requireFresh=true)const{
        const auto &scene=snapshot.scene;
        return request.valid()&&scene&&scene->complete&&!scene->playerOnly&&scene->epoch==request.epoch&&
            scene->time&&request.time>=scene->time&&request.time>=snapshot.request.time&&
            (!requireFresh||request.time-scene->time<=100000000ull)&&
            basis(snapshot.request,request)&&snapshot.revision&&
            snapshot.revision==revision.load(std::memory_order_acquire)&&snapshot.publication;
    }
    bool confirmed(const Snapshot &snapshot,const Request &request,const contact_scene::SweptBounds *tested){
        if(!owned(snapshot,request))return false;
        const auto current=publication.load(std::memory_order_acquire);
        if(snapshot.publication==current)return true;
        // A physics publication racing the arm solve can confirm unchanged
        // geometry for this exact pose. The original sample keeps its age.
        return current-snapshot.publication==1&&exchange.confirms(*snapshot.scene,tested,request.time)&&
            current==publication.load(std::memory_order_acquire)&&snapshot.revision==revision.load(std::memory_order_acquire);
    }
public:
    bool unchangedForHeldContact(const Snapshot &snapshot,const Request &request)const{
        return owned(snapshot,request,false)&&snapshot.publication==publication.load(std::memory_order_acquire)&&
               snapshot.revision==revision.load(std::memory_order_acquire);
    }
    bool replacedSinceHeldContact(const Snapshot &snapshot,const Request &request)const{
        return owned(snapshot,request,false)&&publication.load(std::memory_order_acquire)>snapshot.publication;
    }
    bool valid(const Snapshot &snapshot,const Request &request)const{
        return owned(snapshot,request)&&snapshot.publication==publication.load(std::memory_order_acquire);
    }
    bool validAtCommit(const Snapshot &snapshot,const Request &request,const contact_scene::SweptBounds &tested){
        return confirmed(snapshot,request,&tested);
    }
    // A grip preview may reuse a newer prepared scene for the same owner. It
    // has no authority to request physics, change coverage or advance its clock.
    bool refreshForPreview(const Request& request,Snapshot& snapshot){
        if(!owned(snapshot,request,false))return false;
        if(valid(snapshot,request))return true;
        std::unique_lock<std::mutex> guard(lock,std::try_to_lock);
        if(!guard.owns_lock())return false;
        auto scene=readLocked(request.epoch,request.time);
        if(!scene||!basis(request,latest)||snapshot.revision!=sceneRevision)return false;
        Snapshot next{std::move(scene),request,sceneRevision,publication.load(std::memory_order_acquire)};
        if(!valid(next,request))return false;
        snapshot=std::move(next);return true;
    }
    bool submit(Request request){
        if(!request.valid()){
            // Disable/cut is immediate; an in-flight copy cannot republish the
            // old generation even if this try-lock cannot clear its queue yet.
            revision.fetch_add(1,std::memory_order_acq_rel);
            std::unique_lock<std::mutex> guard(lock,std::try_to_lock);
            if(guard.owns_lock())synchronize();return false;
        }
        std::unique_lock<std::mutex> guard(lock,std::try_to_lock);if(!guard.owns_lock())return false;
        return submitLocked(request);
    }
    Access acquire(Request request,Snapshot &snapshot){
        if(!request.valid()){submit(request);snapshot={};return Access::Rejected;}
        std::unique_lock<std::mutex> guard(lock,std::try_to_lock);
        if(!guard.owns_lock()){
            // An unchanged replacement can provisionally supply the old snapshot.
            // Commit still needs coverage of every sweep in both acquisitions.
            if(!confirmed(snapshot,request,nullptr))snapshot={};
            return Access::Busy;
        }
        if(!submitLocked(request)){snapshot={};return Access::Rejected;}
        auto scene=readLocked(request.epoch,request.time);
        if(!scene){
            // A new physics sample can be just ahead of this pose's timestamp.
            // Its unchanged geometry may certify the older sample; we never
            // advance the pose clock or use future motion for the impact.
            if(snapshot.publication!=publication.load(std::memory_order_acquire)&&confirmed(snapshot,request,nullptr))
                return Access::Ready;
            snapshot={};return Access::Missing;
        }
        snapshot={std::move(scene),request,sceneRevision,publication.load(std::memory_order_acquire)};
        if(!valid(snapshot,request)){snapshot={};return Access::Missing;}
        return Access::Ready;
    }
    bool begin(uint64_t now,Request &request,bool paceCaptures=false){
        request={};std::unique_lock<std::mutex> guard(lock,std::try_to_lock);
        if(!guard.owns_lock())return false;synchronize();
        if(busy||pending.batch||!latest.valid()||latest.serial==lastTaken||
           now<latest.time||now-latest.time>100000000ull)return false;
        if(paceCaptures&&stillCovered(now))return false;
        busy=true;claimed=latest;claimedRevision=latestRevision;lastTaken=latest.serial;request=claimed;return true;
    }
    bool finish(const Request &request,uint64_t now,std::shared_ptr<contact_capture::Batch> batch){
        std::lock_guard<std::mutex> guard(lock);
        if(!busy||claimed.serial!=request.serial||!basis(claimed,request))return false;
        const auto captureRevision=claimedRevision;busy=false;claimed={};claimedRevision=0;synchronize();
        if(!latest.valid()||request.serial<minimumSerial||!basis(request,latest)||
           captureRevision!=latestRevision)return false;
        if(now<request.time||now-request.time>100000000ull||!batch){invalidateLocked();return false;}
        // Even an unsuccessful acquisition is published as invalid, so the
        // reader cannot keep colliding with a disappeared/partially copied world.
        if(batch->units!=request.units||!same(batch->originNative,request.origin)||
           !same(batch->minimumNative,request.minimum)||!same(batch->maximumNative,request.maximum)){
            batch->complete=false;batch->status=contact_capture::Status::Changed;
        }
        batch->source={}; // no reader, manager or stack context survives this boundary
        if(!batch->complete||batch->status!=contact_capture::Status::Ok){
            published=request.serial;invalidateLocked();return true;
        }
        pending={request,now,captureRevision,std::move(batch)};return true;
    }
    bool prepare(){
        std::unique_lock<std::mutex> worker(workerLock,std::try_to_lock);if(!worker.owns_lock())return false;
        Copy copy;
        {std::lock_guard<std::mutex> guard(lock);synchronize();if(!pending.batch)return false;copy=std::move(pending);pending={};}
        if(cacheRevision!=copy.revision){cache.reset();cacheRevision=copy.revision;}
        auto scene=cache.prepare(*copy.batch,copy.request.epoch,copy.time);
        preparedCount.fetch_add(1,std::memory_order_relaxed);
        if(!scene)rejectedGeometry.fetch_add(1,std::memory_order_relaxed);
        else if(!scene->unavailable.empty())boundedGaps.fetch_add(1,std::memory_order_relaxed);
        std::lock_guard<std::mutex> guard(lock);synchronize();
        if(!latest.valid()||!basis(copy.request,latest)||copy.request.serial<published||
           copy.request.serial<minimumSerial||copy.revision!=latestRevision){
            supersededCount.fetch_add(1,std::memory_order_relaxed);return false;
        }
        published=copy.request.serial;
        available=exchange.publish(copy.request.epoch,copy.time,std::move(scene));
        if(!available){invalidateLocked();return false;}
        // A newer complete scene can remove a collider too. Do not let a busy
        // reader revive the prior geometry after that replacement is known.
        lastPrepared=copy.request;
        lastPrepared.time=copy.time;
        sceneRevision=copy.revision;publication.fetch_add(1,std::memory_order_acq_rel);return true;
    }
    // Cosmetic debris may borrow an already published scene. Never submit a
    // pose, advance any validity token, synchronize the worker or wait for it.
    Snapshot effectSnapshot(uintptr_t player,uintptr_t model,float units,uint64_t now){
        std::unique_lock<std::mutex> guard(lock,std::try_to_lock);
        if(!guard.owns_lock() || !available || !latest.valid() || !basis(lastPrepared,latest) ||
           latest.player!=player || latest.model!=model || latest.units!=units ||
           now<latest.time || now-latest.time>100000000ull ||
           sceneRevision!=revision.load(std::memory_order_acquire))return {};
        return {exchange.read(latest.epoch,now),lastPrepared,sceneRevision,publication.load(std::memory_order_relaxed)};
    }
    std::shared_ptr<const contact_scene::Scene> read(uint64_t epoch,uint64_t now){
        std::unique_lock<std::mutex> guard(lock,std::try_to_lock);
        if(!guard.owns_lock())return {};return readLocked(epoch,now);
    }
};

// The body can outpace the physics worker while a sword is pressed into a wall.
// Remember only the fixed surfaces and parts that made an accepted contact.
// A newer physics publication, an invalidation or losing the grip retires them.
class HeldWorld {
    Service::Snapshot source;
    struct Touch {uint64_t id=0;unsigned mask=0;};
    Touch touches[32]{};
    unsigned count=0;
    uint64_t item[2]{};
    bool support=false,hands=false,weapons=false;
public:
    void reset(){source={};count=0;}
    bool current(const Service &service,const Request &request)const{
        return count&&service.unchangedForHeldContact(source,request);
    }
    bool replaced(const Service &service,const Request &request)const{
        return count&&service.replacedSinceHeldContact(source,request);
    }
    void remember(const Service::Snapshot *live,const contact_runtime::Frame &frame,const contact_runtime::Output &out){
        count=0;
        if(!live&&!source.scene)return;
        for(unsigned h=0;h<2;++h){
            const auto &r=out.contact[h];
            if(!out.valid[h]||!r.constrained)continue;
            for(unsigned i=0;i<r.count;++i){
                if(!r.worldParts[i])continue;
                unsigned k=0;while(k<count&&touches[k].id!=r.contacts[i].surface)++k;
                if(k==count)touches[count++]={r.contacts[i].surface,0};
                touches[k].mask|=unsigned(r.worldParts[i])<<(h*2);
            }
        }
        if(!count){reset();return;}
        if(live)source=*live;
        item[0]=frame.hand[0].item;item[1]=frame.hand[1].item;
        support=frame.support;hands=frame.hands;weapons=frame.weapons;
    }
    bool append(const Service &service,const Request &request,const contact_runtime::Frame &frame,
                contact_scene::Scene &local){
        if(!current(service,request)||item[0]!=frame.hand[0].item||item[1]!=frame.hand[1].item||
           support!=frame.support||hands!=frame.hands||weapons!=frame.weapons){reset();return false;}
        const auto &prior=*source.scene;
        if(!local.playerOnly||!local.surfaces.empty()||prior.motion.size()!=prior.surfaces.size())return false;
        const auto zero=[](V v){return v.x==0&&v.y==0&&v.z==0;};
        for(unsigned k=0;k<count;++k){
            for(size_t i=0;i<prior.surfaces.size();++i){
                const auto &s=prior.surfaces[i];const auto &m=prior.motion[i];
                if(!s||s->id!=touches[k].id||s->kind!=contact_constraints::Kind::World||
                   s->moving||(!m.known&&!m.stationaryFaces)||!zero(m.atOrigin)||!zero(m.gradient[0])||!zero(m.gradient[1])||!zero(m.gradient[2]))continue;
                local.surfaces.push_back(s);local.motion.push_back(m);
                local.retainedMasks.push_back(static_cast<unsigned char>(touches[k].mask));
                break;
            }
        }
        if(local.retainedMasks.empty()){reset();return false;}
        local.retainedFrom=source.scene;
        return true;
    }
};
}

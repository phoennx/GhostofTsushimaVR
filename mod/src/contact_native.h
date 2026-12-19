#pragma once
#include "game_layout.h"
#include "contact_control.h"
#include "contact_settings.h"
#include "contact_owner.h"

// This is the sole owner of the native segment-query hook. The diagnostic
// observer shares it instead of trying to detour the same function twice.
// Feature requests come from the body adapter; no request means no acquisition.
namespace contact_native {
using Fn=int (*)(u8 *,unsigned,unsigned,const float *,const void *,u8 **,unsigned,u8 *);
static Fn original=nullptr;
static std::atomic<Fn> observer{nullptr};
using WorldRay=bool (*)(void *,const float *,const float *,const void *,float *,float *,void **,int *,float *);
static WorldRay originalWorldRay=nullptr;
static std::atomic<u32> primaryFrame{0};
static std::atomic<bool> sawPrimary{false};
static std::atomic<u64> worldRayCaptures{0};
static auto &service=contact_control::service;
static auto &enabled=contact_control::enabled;
static HANDLE batchReady=nullptr;
static thread_local uintptr_t callerAddress=0;
static thread_local bool acquiring=false;
static std::atomic<u64> captures{0},failed{0},wrongPhase{0};
static std::atomic<unsigned> lastWorldShapes{0},lastTerrainShapes{0};
static uint64_t nowNs(){return contact_control::nowNs();}
static uintptr_t caller(){return callerAddress;}
static bool copy(void *,uintptr_t p,void *out,size_t bytes){
    if(!p||!out||!bytes||!readable((const void*)p,bytes))return false;
    memcpy(out,(const void*)p,bytes);return true;
}
static std::atomic<unsigned> cutBatches{0},cutRays{0},cutWorld{0},cutClassRaw{0},cutClassSeen{0},cutDoorHits{0},cutBlocked{0},cutQueued{0},cutErrors{0};
static std::atomic<unsigned> cutDelivered{0},cutSubmitted{0},cutAdvanced{0},cutUnchanged{0};
static bool cutRead(uintptr_t p,void *out,size_t size){return copy(nullptr,p,out,size);}
static uintptr_t cutActorTable(uintptr_t actor,uintptr_t hero){
    if(!actor||actor==hero||!hero||!g_base||!game_layout::updated)return 0;
    uintptr_t table=0,instance=0;
    if(!cutRead(actor,&table,sizeof table)||!cutRead(actor+0x478,&instance,sizeof instance)||!instance)return 0;
    const auto dos=(const IMAGE_DOS_HEADER*)g_base;
    const auto nt=(const IMAGE_NT_HEADERS64*)(g_base+dos->e_lfanew);
    const auto bytes=nt->OptionalHeader.SizeOfImage;
    const auto base=(uintptr_t)g_base;
    if(!scenery_recipient::stockTable(cutRead,table,base,bytes))return 0;
    if(table==base+scenery_recipient::doorTableRva)return table;
    contact_owner::Source source{copy,nullptr,base,bytes,hero,base+GV_RVA(0x11f6c90)};
    contact_owner::Result owner;
    if(contact_owner::resolve(source,actor,owner)!=contact_owner::Status::Ok ||
       owner.kind!=contact_owner::Kind::World||owner.actor)return 0;
    return table;
}
static bool cutTarget(uintptr_t collider,uintptr_t hero,scenery_recipient::Target &target,bool shell=false){
    uintptr_t binding=0,actor=0;
    if(!cutRead(collider+0x10,&binding,sizeof binding)||!binding||!cutRead(binding+0x10,&actor,sizeof actor))return false;
    const auto table=cutActorTable(actor,hero);
    return table&&(shell?scenery_recipient::member(cutRead,collider,table,target):
        scenery_recipient::find(cutRead,collider,table,target,table==(uintptr_t)g_base+scenery_recipient::doorTableRva));
}
struct CutFilter {
    uintptr_t hero=0;bool receiversOnly=false,sawReceiver=false,unreadable=false,sawClass=false;
    struct Seen {uintptr_t collider=0;unsigned role=0;} seen[96]{};
};
static unsigned cutRole(CutFilter &f,uintptr_t collider){
    uintptr_t shape=0,binding=0,actor=0,vt=0;
    if(!cutRead(collider,&shape,sizeof shape)||!shape||!cutRead(collider+0x10,&binding,sizeof binding)||
       (binding&&!cutRead(binding+0x10,&actor,sizeof actor))){f.unreadable=true;return 0;}
    if((vt=cutActorTable(actor,f.hero))){
        f.sawClass=true;
        scenery_recipient::Target target;
        if(scenery_recipient::find(cutRead,collider,vt,target,vt==(uintptr_t)g_base+scenery_recipient::doorTableRva))return 2;
    }
    if(actor==f.hero)return 0;
    if(actor){
        uintptr_t parent=0;
        if(cutRead(actor+0x38,&parent,sizeof parent)&&parent==f.hero)return 0;
    }
    uint32_t flags=0;
    if(!cutRead(shape+0x68,&flags,sizeof flags)){f.unreadable=true;return 0;}
    return (flags&0xa)!=0;
}
static bool cutFilter(void *context,const void *candidate){
    auto &f=*static_cast<CutFilter*>(context);
    const auto id=(uintptr_t)candidate;
    auto &cached=f.seen[(id>>3)%96];
    if(!id||cached.collider!=id)cached={id,cutRole(f,id)};
    if(cached.role==2)f.sawReceiver=true;
    return f.receiversOnly?cached.role==2:cached.role!=0;
}
// Called after completion of the game's own synchronous physics query on
// its tick thread. No geometry access or native calls from an animation job.
static void cutAfterWorldQuery(u8 *manager){
    if(!fp::contacts::probeAvailable.load(std::memory_order_acquire)||!original||acquiring||!game_layout::updated||
       manager!=g_base+GV_RVA(0x1eddcc0)||GetCurrentThreadId()!=t_tick.load(std::memory_order_relaxed))return;
    scenery_probe::Batch batch;const auto now=GetTickCount64();
    if(!fp::contacts::popSceneryProbe(now,batch))return;
    const auto hero=(uintptr_t)fp::heroPtr();
    if(!hero||g_playFlat||!g_vrKatanaDrawn.load()||fp::rigKind.load()!=655)return;
    ++cutBatches;cutRays+=batch.count;
    segment_query::Ray rays[scenery_probe::Batch::capacity];
    segment_query::Hit physical[scenery_probe::Batch::capacity],damageable[scenery_probe::Batch::capacity];
    for(unsigned i=0;i<batch.count;++i)rays[i]=batch.paths[i].ray;
    static thread_local segment_query::Scratch scratch;
    CutFilter f{hero};acquiring=true;
    const auto view=segment_query::closest((segment_query::Function)original,manager,rays,batch.count,{cutFilter,&f},scratch,physical);
    auto damage=segment_query::Status::Ok;
    unsigned used=0,indices[scenery_probe::Batch::capacity]{};
    if(view==segment_query::Status::Ok){
        for(unsigned i=0;i<batch.count;++i)if(physical[i].touching){
            indices[used]=i;rays[used++]=batch.paths[i].ray;
        }
    }
    if(used){
        // The closest solid can prune the damage face before its filter is
        // called. An independent receiver pass starts with a clear hit buffer.
        f.receiversOnly=true;
        segment_query::Hit matches[scenery_probe::Batch::capacity];
        damage=segment_query::closest((segment_query::Function)original,manager,rays,used,{cutFilter,&f},scratch,matches);
        if(damage==segment_query::Status::Ok)for(unsigned i=0;i<used;++i)damageable[indices[i]]=matches[i];
    }
    acquiring=false;
    if(f.sawClass)++cutClassRaw;
    if(f.sawReceiver)++cutClassSeen;
    if(view!=segment_query::Status::Ok||damage!=segment_query::Status::Ok||f.unreadable){++cutErrors;return;}
    bool world=false,door=false;scenery_probe::Selection selected;
    for(unsigned i=0;i<batch.count;++i){
        world|=physical[i].touching;
        if(!f.sawReceiver)continue;
        door|=damageable[i].touching;
        bool sameDoor=false;
        if(damageable[i].touching&&physical[i].touching&&damageable[i].collider!=physical[i].collider&&
           damageable[i].fraction>physical[i].fraction){
            scenery_recipient::Target shell,receiver;
            sameDoor=cutTarget(physical[i].collider,hero,shell,true)&&
                     cutTarget(damageable[i].collider,hero,receiver)&&shell.actor==receiver.actor;
        }
        scenery_probe::consider(selected,batch.paths[i],i,physical[i],damageable[i],batch.units,sameDoor);
    }
    if(world)++cutWorld;
    if(door)++cutDoorHits;
    if(!selected.found){if(door)++cutBlocked;return;}
    const auto &h=damageable[selected.path];scenery_recipient::Target recipient;
    if(!cutTarget(h.collider,hero,recipient))return;
    scenery_strike::Hit contact{recipient.actor,batch.rig,batch.stroke,batch.continuity,now,
        {h.point[0]/batch.units,h.point[1]/batch.units,h.point[2]/batch.units}};
    contact.collider=recipient.member;contact.shape=recipient.shape;contact.row=recipient.row;
    const auto &motion=batch.paths[selected.path];const contact_constraints::V normal{h.normal[0],h.normal[1],h.normal[2]};
    scenery_strike::TrialContacts verified;
    verified.add(contact,-contact_constraints::dot(motion.worldVelocity,normal),-contact_constraints::dot(motion.relativeVelocity,normal));
    ++cutQueued;fp::contacts::commitSceneryContacts(verified);
}
static bool capturePending(u8 *manager,bool *claimed=nullptr){
    const auto start=nowNs();
    contact_service::Request request;if(!service.begin(start,request,batchReady!=nullptr))return false;
    if(claimed)*claimed=true;
    auto batch=std::make_shared<contact_capture::Batch>();
    batch->units=request.units;batch->originNative=request.origin;
    batch->minimumNative=request.minimum;batch->maximumNative=request.maximum;
    const auto hero=fp::heroPtr();
    if(!hero||request.player!=(uintptr_t)hero||!readable(hero,0x40)||g_playFlat){
        batch->status=contact_capture::Status::Changed;
        service.finish(request,nowNs(),std::move(batch));++failed;
        contact_control::copyDuration.recordSince(start);return false;
    }
    uintptr_t terrain=0;copy(nullptr,(uintptr_t)g_base+GV_RVA(0x339bcc0),&terrain,sizeof terrain);
    const auto dos=(const IMAGE_DOS_HEADER*)g_base;
    const auto nt=(const IMAGE_NT_HEADERS64*)(g_base+dos->e_lfanew);
    contact_owner::Source owners{copy,nullptr,(uintptr_t)g_base,nt->OptionalHeader.SizeOfImage,request.player,
        (uintptr_t)g_base+GV_RVA(0x11f6c90)};
    batch->source={copy,nullptr,contact_owner::classify,&owners,terrain,
        {(uintptr_t)g_base+GV_RVA(0x339c040),(uintptr_t)g_base+GV_RVA(0x339c038),(uintptr_t)g_base+GV_RVA(0x112a468)},0x8,0x2};
    static thread_local segment_query::Scratch scratch;
    acquiring=true;
    batch->acquire((segment_query::Function)original,manager,scratch);
    acquiring=false;
    uintptr_t after=0;
    if(!copy(nullptr,(uintptr_t)g_base+GV_RVA(0x339bcc0),&after,sizeof after)||after!=terrain||fp::heroPtr()!=hero){
        batch->complete=false;batch->status=contact_capture::Status::Changed;
    }
    if(batch->complete){
        unsigned world=0,terrainShapes=0;
        for(const auto &shape:batch->shapes)if(shape.kind==contact_constraints::Kind::World){
            ++world;if(shape.type==3)++terrainShapes;
        }
        lastWorldShapes.store(world,std::memory_order_relaxed);
        lastTerrainShapes.store(terrainShapes,std::memory_order_relaxed);++captures;
    }else ++failed;
    const bool complete=batch->complete;
    const bool queued=service.finish(request,nowNs(),std::move(batch)) && complete;
    if(queued && batchReady)SetEvent(batchReady);
    contact_control::copyDuration.recordSince(start);
    return queued;
}
// A single claim can build scenery in a given fallback frame. An ordinary
// query earlier that frame may have run before the animation submitted its pose.
static thread_local bool fallbackClaimed=false;
static thread_local u32 fallbackFrame=0;
static void refreshAfterWorldQuery(u8 *world){
    if(acquiring||(!enabled.load(std::memory_order_relaxed)&&!scabbard_scene_link::link.neededNow())||world!=g_base+GV_RVA(0x1eddcc0)||
       GetCurrentThreadId()!=t_tick.load(std::memory_order_relaxed))return;
    cutAfterWorldQuery(world);
    const u32 frame=frameCtr();
    if(sawPrimary.load(std::memory_order_relaxed)&&
       frame-primaryFrame.load(std::memory_order_relaxed)<=1)return;
    static thread_local u64 lastPose=0;
    static thread_local bool checked=false;
    const u64 pose=contact_control::requests.load(std::memory_order_relaxed);
    if(checked&&frame==fallbackFrame&&(fallbackClaimed||lastPose==pose))return;
    fallbackFrame=frame;lastPose=pose;checked=true;fallbackClaimed=false;
    if(capturePending(world,&fallbackClaimed))++worldRayCaptures;
}
static bool returnedFromWorldBatch(uintptr_t address){
    const uintptr_t base=(uintptr_t)g_base;
    if(address<=base||address-base<5||address-base==GV_RVA(0x5944c1))return false; // asynchronous dispatcher
    const auto dos=(const IMAGE_DOS_HEADER*)g_base;
    const auto nt=(const IMAGE_NT_HEADERS64*)(g_base+dos->e_lfanew);
    if(address-base>=nt->OptionalHeader.SizeOfImage)return false;
    const auto call=(const u8*)(address-5);
    if(call[0]!=0xe8)return false;
    int32_t displacement=0;memcpy(&displacement,call+1,sizeof displacement);
    return address-base+displacement==GV_RVA(0x593cf0);
}
static void acquire(u8 *manager,unsigned flags,unsigned count,const void *filter,unsigned capacity,int result){
    if(acquiring||!original||(!enabled.load(std::memory_order_relaxed)&&!scabbard_scene_link::link.neededNow()))return;
    const uintptr_t base=(uintptr_t)g_base;
    if(!count||result<0||unsigned(result)>capacity){++wrongPhase;return;}
    if(callerAddress-base==GV_RVA(0x66b0ae)){
        if(flags!=0||count>256||capacity!=256||!filter||!readable(filter,16)){
            ++wrongPhase;return;
        }
        uintptr_t callback=0;memcpy(&callback,filter,sizeof callback);
        // Both native filters were observed here on the same thread. The
        // game's count is dynamic. Our private copy supplies its own filters.
        const bool measured=callback==base+GV_RVA(0x66e430)&&count==4;
        if((callback!=base+GV_RVA(0x66e430)&&callback!=base+GV_RVA(0x66e440))||
           (!measured&&(manager!=g_base+GV_RVA(0x1eddcc0)||GetCurrentThreadId()!=t_tick.load(std::memory_order_relaxed)))){
            ++wrongPhase;return;
        }
        cutAfterWorldQuery(manager);
        if(fallbackClaimed&&fallbackFrame==frameCtr())return;
        if(capturePending(manager)){
            primaryFrame.store(frameCtr(),std::memory_order_relaxed);
            sawPrimary.store(true,std::memory_order_relaxed);
        }
        return;
    }
    // Only reuse a completed native call to this exact world entry on the
    // engine tick thread. Its result/filter can describe another activity.
    if(manager==g_base+GV_RVA(0x1eddcc0)&&GetCurrentThreadId()==t_tick.load(std::memory_order_relaxed)&&
       returnedFromWorldBatch(callerAddress))refreshAfterWorldQuery(manager);
    else ++wrongPhase;
}
static bool worldRay(void *world,const float *from,const float *to,const void *filter,
                     float *hit,float *normal,void **object,int *part,float *fraction){
    static thread_local unsigned depth=0;
    ++depth;
    const bool found=originalWorldRay(world,from,to,filter,hit,normal,object,part,fraction);
    if(!--depth){refreshAfterWorldQuery(static_cast<u8*>(world));grapple_game::afterWorldQuery(static_cast<u8*>(world));}
    return found;
}
static int hook(u8 *manager,unsigned flags,unsigned count,const float *rays,
                const void *filter,u8 **heads,unsigned capacity,u8 *storage){
    const auto saved=callerAddress;callerAddress=(uintptr_t)__builtin_return_address(0);
    const Fn observe=observer.load(std::memory_order_acquire);
    const Fn next=observe&&!acquiring?observe:original;
    const int result=next(manager,flags,count,rays,filter,heads,capacity,storage);
    acquire(manager,flags,count,filter,capacity,result);
    if(result>=0)grapple_game::afterWorldQuery(manager);
    callerAddress=saved;return result;
}
static bool install(){
    if(original)return true;
    static const u8 signature[]={0x48,0x8b,0xc4,0x48,0x89,0x58,0x08,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57};
    if(memcmp(g_base+GV_RVA(0x593cf0),signature,sizeof signature)){
        logf("CONTACT: unsupported native query signature; feature and observer inactive");return false;
    }
    const auto status=MH_CreateHook(g_base+GV_RVA(0x593cf0),(void*)hook,(void**)&original);
    logf("CONTACT: shared native query hook %s; no acquisition without an enabled body request",MH_StatusToString(status));
    if(status!=MH_OK)original=nullptr;return original!=nullptr;
}
static void installWorldRay(){
    if(originalWorldRay)return;
    const u8 prefix[]={0x4c,0x8b,0xdc,0x55,0x53,0x57,0x41,0x55,0x49,0x8d,0xab,0xa8,0xfe,0xff,0xff};
    const u8 sharedQuery[]={0xe8,0x64,0x12,0x00,0x00};
    if(!readable(g_base+GV_RVA(0x594f80),sizeof prefix)||!readable(g_base+GV_RVA(0x5950e7),sizeof sharedQuery)||
       memcmp(g_base+GV_RVA(0x594f80),prefix,sizeof prefix)||memcmp(g_base+GV_RVA(0x5950e7),sharedQuery,sizeof sharedQuery))return;
    const auto status=MH_CreateHook(g_base+GV_RVA(0x594f80),(void*)worldRay,(void**)&originalWorldRay);
    logf("CONTACT: main-thread world ray %s",MH_StatusToString(status));
}
static void init(){
    wchar_t ini[MAX_PATH];swprintf(ini,MAX_PATH,L"%ls\\gotvr.ini",g_dir);
    const bool requested=contact_settings::environment(ini);
    const bool worldAvailable=!g_playFlat&&g_cfg.xr==4&&install();
    const bool available=requested&&worldAvailable;
    contact_control::hands=available;
    contact_control::weapons=available;
    // This event has the same process lifetime as the contact service.
    if(worldAvailable)batchReady=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    contact_sound::bladeVolume=std::clamp(float(GetPrivateProfileIntW(L"gotvr",L"sword_collision_volume_percent",100,ini))*.01f,0.f,1.f);
    if (available) contact_sound::start(g_self);
    enabled=available;
    if(worldAvailable)installWorldRay();
    if(requested)logf("CONTACT: environment collisions %s",
        available?"ready for both hands and the sword":"inactive in this mode or unsupported native query");
}
static void preparePending(){
    const auto start=nowNs();
    const bool prepared=service.prepare();
    contact_control::workerDuration.recordSince(start);
    if (prepared) contact_sound::geometryReady();
}
// Reuse the existing worker. A ready copy wakes geometry preparation without
// advancing unrelated hotkeys or diagnostics, or waiting for the next 50 ms poll.
static void waitForWork(DWORD intervalMs){
    if(!batchReady){Sleep(intervalMs);return;}
    const uint64_t deadline=nowNs()+uint64_t(intervalMs)*1000000ull;
    for(;;){
        const uint64_t now=nowNs();
        if(now>=deadline)return;
        const auto remaining=DWORD((deadline-now+999999ull)/1000000ull);
        const DWORD result=WaitForSingleObject(batchReady,remaining);
        if(result==WAIT_TIMEOUT)return;
        if(result!=WAIT_OBJECT_0){Sleep(remaining);return;}
        preparePending();
    }
}
static void poll(){ // worker only
    if(!enabled.load(std::memory_order_relaxed)){
        if(scabbard_scene_link::link.neededNow())preparePending();
        return;
    }
    preparePending();static u64 at=0;const u64 now=GetTickCount64();
    if(now-at<5000)return;at=now;
    static unsigned previousBonks=0,previousQueries=0,previousDeliveries=0;
    static u64 previousWorld=~u64(0);
    const unsigned bonks=fp::contacts::probeBonks.load(),queries=cutBatches.load();
    const u64 world=contact_control::worldWeapon.load();
    const unsigned deliveries=cutDelivered.load();
    if(previousBonks!=bonks||queries!=previousQueries||previousWorld!=world||previousDeliveries!=deliveries){
        previousDeliveries=deliveries;
        previousWorld=world;
        previousBonks=bonks;previousQueries=queries;
        logf("SCENERY/5s totals: sword contact poses %u, slow/displaced %u, batches offered %u expired/full %u, native batches %u rays %u, hit solid %u, door class in broadphase %u matched member %u intersected %u, occluded/glancing %u, queued %u, query errors %u, receipts including mesh %u eligible %u verified stage advances %u unchanged %u",
             bonks,fp::contacts::probeNoMotion.load(),fp::contacts::probeCreated.load(),fp::contacts::probeReplaced.load(),
             queries,cutRays.load(),cutWorld.load(),cutClassRaw.load(),cutClassSeen.load(),cutDoorHits.load(),cutBlocked.load(),cutQueued.load(),cutErrors.load(),
             deliveries,cutSubmitted.load(),cutAdvanced.load(),cutUnchanged.load());
    }
    const auto poseCost=contact_control::poseDuration.total.take();
    logf("CONTACT/5s: stage %u requests %llu captured %llu failed %llu missing %llu solved %llu moved %llu refused %llu | accepted world blade %llu hand %llu | latest source world %u incl terrain %u (ordinary ray refreshes %llu) | worker prepared %llu published %llu invalid %llu superseded %llu bounded gaps %llu | paths through unresolved bounds %llu missing both hand solutions %llu missing blade solution %llu rejected rig %llu | peak us pose %llu world copy %llu worker %llu | pose calls %u mean %.1f us total %.2f ms",
        contact_control::stage.load(),(unsigned long long)contact_control::requests.load(),
        (unsigned long long)captures.load(),(unsigned long long)failed.load(),
        (unsigned long long)contact_control::missing.load(),(unsigned long long)contact_control::solved.load(),
        (unsigned long long)contact_control::moved.load(),(unsigned long long)contact_control::refused.load(),
        (unsigned long long)contact_control::worldWeapon.load(),(unsigned long long)contact_control::worldHand.load(),lastWorldShapes.load(),lastTerrainShapes.load(),(unsigned long long)worldRayCaptures.load(),
        (unsigned long long)service.preparedCount.load(),(unsigned long long)service.publications(),
        (unsigned long long)service.rejectedGeometry.load(),(unsigned long long)service.supersededCount.load(),
        (unsigned long long)service.boundedGaps.load(),(unsigned long long)contact_control::partialQueries.load(),
        (unsigned long long)contact_control::invalidHands.load(),(unsigned long long)contact_control::invalidBlade.load(),
        (unsigned long long)contact_control::rejectedRig.load(),contact_control::poseDuration.takeMicroseconds(),
        contact_control::copyDuration.takeMicroseconds(),contact_control::workerDuration.takeMicroseconds(),
        poseCost.count,poseCost.meanUs(),poseCost.ms());
}
}

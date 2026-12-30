// In cbt::gtr::r6. A valid shield witness is carried with the contact rather
// than rebuilt from a sword or enemy that has moved since the collision.
static void noteShieldSound(u32 event,u32 playing){
    // PostEvent can run on a worker. Only an accepted sound called from
    // this guard's actual native record can stand in for its impact. A
    // later attack on Jin must remain free to make its own parry sound.
    const auto key=spawningGuard;
    if(!key.actor || !playing || !event)return;
    AcquireSRWLockExclusive(&guardEffectsLock);
    if(auto *r=guardEffects.find(key)){
        r->plateSound=playing;
    }
    ReleaseSRWLockExclusive(&guardEffectsLock);
}
// The game thread owns these value copies, one per existing guard
// receipt. No extra damage, animation or haptic request is retained.
struct DeferredPlate {
    blade_clash::GuardKey key{};
    shield_impact::Witness hit{};
    u64 queued=0;
    bool spark=false,audio=false;
};
static struct {
    DeferredPlate slots[sizeof(guardEffects.slots)/sizeof(guardEffects.slots[0])]{};
    bool active=false,batch=false;
} deferredShield;
static u64 publishShieldSpark(const shield_impact::Witness& hit,u64 now,bool idleOnly=false,
                              const blade_clash::GuardKey *block=nullptr,u64 retryAt=0,bool *wait=nullptr){
    if(wait)*wait=false;
    if(!S || !g_bfxOn || !g_parryImpact)return 0;
    // The pose worker shares this mailbox. Never wait for its lock.
    std::unique_lock lock(fp::contacts::worldSparkMutex,std::try_to_lock);
    if(hit.epoch!=g_renderEpoch.load() || hit.origin!=g_consumedLocalOrigin.load())return 0;
    if(!lock.owns_lock()){
        if(wait && !retryAt)*wait=true;
        return 0;
    }
    static blade_clash::GuardKey last{};
    static u64 serial=0,lastId=0,lastFrame=0;
    const bool otherGuard=block && last.actor && last.actor!=block->actor && block->stroke &&
        last.scene==block->scene && lastId==S->worldSpark.id;
    // Keep one display opportunity for each actor. The first completed
    // host frame may already have read its inputs. The 32 ms cap also
    // covers a stalled counter without extending the impact's lifetime.
    const auto frame=u64(S->hostFrames);
    if(idleOnly && block && S->worldSpark.issuedMs>now)return 0;
    if(otherGuard && frame>=lastFrame && frame-lastFrame<2 &&
       blade_clash::recent(now,S->worldSpark.issuedMs,31)){
        if(wait)*wait=true;
        return 0;
    }
    if((idleOnly || (retryAt && !otherGuard && S->worldSpark.issuedMs>retryAt)) &&
       world_spark_event::live(S->worldSpark,now,hit.epoch,hit.origin))return 0;
    const auto event=hit.event(now,0x8000000000000000ull|++serial);
    gvPublishWorldSpark(S,event,hit.origin);
    fp::contacts::worldSparkPosted=false;
    if(block){last=*block;lastId=event.id;lastFrame=frame;}
    return event.id;
}
// Recheck each channel separately. A native particle is not a sound
// receipt, and an immediately accepted cue is never posted a second time.
static void finishShieldFeedback(u64 now,bool idleOnly=false){
    if(!deferredShield.active)return;
    deferredShield.active=deferredShield.batch=false;
    bool tried=false;
    for(auto &p:deferredShield.slots){
        if(!p.key.actor)continue;
        if(idleOnly && (tried || !p.spark)){deferredShield.active=true;continue;}
        const auto key=p.key;
        if(g_playFlat || g_cfg.xr!=4 || vrin::manualThird() || fp::rigKind.load()!=655 ||
           key.scene!=fp::rigEpoch.load() || activityBody() ||
           !p.hit.current(key,p.hit.slot,now,g_renderEpoch.load(),g_consumedLocalOrigin.load())){
            p={};continue;
        }
        bool valid=false;
        for(int i=0;i<NR;++i)if(reg[i]==key.actor && regGen[i]==key.generation){valid=true;break;}
        if(!valid){p={};continue;}
        AcquireSRWLockShared(&guardEffectsLock);
        const auto *r=guardEffects.find(key);
        const bool owned=r && r->confirmed && r->plateHandled;
        const bool busy=owned && r->nativeInFlight;
        p.spark=p.spark && owned && !r->plateSpark && !r->native;
        p.audio=p.audio && owned && !r->plateSound;
        ReleaseSRWLockShared(&guardEffectsLock);
        if(!p.spark && !p.audio){p={};continue;}
        if(busy || (!idleOnly && now<=p.queued)){deferredShield.active=true;continue;}
        u64 id=0;
        if(p.spark && idleOnly){
            // At most one opportunistic publication. A refusal must leave
            // the regular next-tick retry and its original deadline intact.
            tried=true;
            id=publishShieldSpark(p.hit,now,true,&key,p.queued);
            if(id)p.spark=false;
        }else if(p.spark)id=publishShieldSpark(p.hit,now,false,&key,p.queued,&p.spark);
        u32 cue=0,playing=0;
        if(!idleOnly && p.audio && now-key.at>=32){
            p.audio=false;
            playing=ksnd::playShieldClash(key,p.hit.at,cue);
        }
        if(id || playing){
            AcquireSRWLockExclusive(&guardEffectsLock);
            if(auto *receipt=guardEffects.find(key)){
                if(id)receipt->plateSpark=true;
                if(playing)receipt->plateSound=playing;
            }
            ReleaseSRWLockExclusive(&guardEffectsLock);
            if(bfxLogOn())logf("SHIELD FEEDBACK: deferred actor %p generation %u slot %d stroke %llu age %llu ms, spark %llu cue 0x%08x playing %u",
                key.actor,key.generation,p.hit.slot,(unsigned long long)key.stroke,
                (unsigned long long)(now-key.at),(unsigned long long)id,cue,playing);
        }
        if(p.spark || p.audio)deferredShield.active=true;
        else p={};
    }
}
struct ShieldFeedback {
    blade_clash::GuardKey key;
    const shield_impact::Witness *plate;
    int slot;
    ~ShieldFeedback(){
        if(!plate || !key.actor || g_playFlat || g_cfg.xr!=4 || vrin::manualThird() ||
           fp::rigKind.load()!=655 || activityBody())return;
        const auto now=GetTickCount64();
        if(key.scene!=fp::rigEpoch.load() ||
           !plate->current(key,slot,now,g_renderEpoch.load(),g_consumedLocalOrigin.load()))return;
        AcquireSRWLockExclusive(&guardEffectsLock);
        auto *receipt=guardEffects.find(key);
        if(!receipt || !receipt->confirmed || receipt->plateHandled){
            ReleaseSRWLockExclusive(&guardEffectsLock);return;
        }
        receipt->plateHandled=true;
        const auto accepted=receipt->plateSound;
        const bool pendingNative=!receipt->native && receipt->nativeInFlight;
        const bool native=receipt->native || pendingNative;
        ReleaseSRWLockExclusive(&guardEffectsLock);

        // A guard can interrupt a clip or be superseded by an attack. The
        // plate contact still gets one timely cue and the normal impact
        // haptics above, without driving the actor or retrying an animation.
        // An outstanding particle call may still return null. A native
        // success cancels visualPending and therefore the spare attempt.
        bool wait=pendingNative && S && g_bfxOn && g_parryImpact;
        const u64 published=native ? 0 : publishShieldSpark(*plate,now,false,&key,0,&wait);
        u32 cue=0;
        const u32 playing=accepted ? accepted : ksnd::playShieldClash(key,plate->at,cue);
        AcquireSRWLockExclusive(&guardEffectsLock);
        if(auto *r=guardEffects.find(key)){
            // The positional metal flecks and the authored blade clash
            // have separate sinks. A mailbox write cannot acknowledge a
            // native effect. Keep the regular short native observation.
            if(published)r->plateSpark=true;
            if(playing)r->plateSound=playing;
            // A nonzero cue with no playing ID is a failed post. Disabled
            // sound and missing emitters with no attempted post stay quiet.
            const bool refused=cue && !r->plateSound;
            if(wait || refused){
                deferredShield.slots[r-guardEffects.slots]={key,*plate,now,wait,refused};
                deferredShield.active=true;
                if(wait && !pendingNative)deferredShield.batch=true;
            }
        }
        ReleaseSRWLockExclusive(&guardEffectsLock);
        static unsigned reports=0;
        if((++reports<=48 || reports%64==0 || !playing) && bfxLogOn())
            logf("SHIELD FEEDBACK: actor %p generation %u slot %d stroke %llu age %llu ms, point %.1f %.1f %.1f, spark %s %llu, cue 0x%08x playing %u%s",
                 key.actor,key.generation,slot,(unsigned long long)key.stroke,(unsigned long long)(now-key.at),
                 plate->at[0],plate->at[1],plate->at[2],published?"published":native?"native or pending":"unpublished",
                 (unsigned long long)published,cue,playing,accepted?" (native)":"");
    }
};

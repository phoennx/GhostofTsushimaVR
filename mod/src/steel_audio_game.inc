// Game thread only. Keep the Wwise object independent of the game's hidden
// katana, whose emitter is deliberately parked 10 km away during put-away.
static void copyWeaponAudioContext(u64 source,u64 target);
namespace steel {
using Key=blade_clash::GuardKey;
struct Contact {
    Key key{};
    u64 attack=0;
    int outcome=0;
    bool finished=false,pole=false,positioned=false;
    float point[3]{};
    unsigned failures=0;
};
static Contact pending[32]{};
static unsigned next=0,readIndex=0;
static u64 nativeIndex=0;
static constexpr u64 expires=160;
static bool valid(const Key &k){
    const int i=cbt::regIdx((const u8*)k.actor);
    return i>=0 && k.scene==fp::rigEpoch.load() && k.generation==cbt::regGen[i] && k.at>=cbt::regBornAt[i];
}
static bool location(float *point,const float *requested,u64 now){
    float head[16];
    const u64 stamp=aud::headMs.load();
    const bool listener=stamp && now>=stamp && now-stamp<=250 && aud::read(head);
    const float units=g_cfg.unitsPerM;
    auto usable=[&](){
        if(!std::isfinite(point[0]+point[1]+point[2]))return false;
        if(!listener)return true;
        float d2=0;
        for(unsigned k=0;k<3;++k){const float d=point[k]-head[12+k];d2+=d*d;}
        return d2<=16.f*units*units;
    };
    if(requested){
        memcpy(point,requested,3*sizeof(float));
        if(usable())return true;
    }
    const u64 sample=rigidst::bladeAt.load();
    if(sample && g_simTicks.load()-sample<=2){
        for(unsigned k=0;k<3;++k)point[k]=.5f*(rigidst::guard[k]+rigidst::tip[k]);
        if(usable())return true;
    }
    if(!listener)return false;
    for(unsigned k=0;k<3;++k)point[k]=head[12+k]+head[k]*units*.35f;
    return usable();
}
static void add(Key k,u64 attack,int outcome,const float *point,u64 now){
    if(!k.actor || !k.at || now<k.at || now-k.at>expires || outcome<9 || outcome>11)return;
    for(auto &r:pending)if(r.key.same(k) && r.attack==attack){
        r.outcome=std::max(r.outcome,outcome); // a promoted result is still one physical contact
        return;
    }
    if(!valid(k))return;
    auto &r=pending[next++%32];r={};r.key=k;r.attack=attack;r.outcome=outcome;
    r.pole=cbt::enemyGripRole((u8*)k.actor,false)==shield_gadget::Pole;
    r.positioned=location(r.point,point,now);
}
static void collect(u64 now,bool active){
    using History=combat_contact::DefenseHistory;
    History::Event entries[History::capacity];
    unsigned n=0;
    // Copy only. Never resolve gear, position, log or post while locked.
    if(cbt::steelHead.load()!=readIndex){
        cbt::AttackBookGuard lock;
        const auto &h=cbt::steelResults;
        if(h.head-readIndex>History::capacity)readIndex=h.head-History::capacity;
        while(readIndex!=h.head)entries[n++]=h.events[readIndex++%History::capacity];
    }
    if(!active)return;
    for(unsigned i=0;i<n;++i){
        const auto &e=entries[i];
        if(e.first && e.attack && e.first<=e.at)
            add({e.actor,e.scene,e.first,e.at,e.generation},e.attack,e.outcome,nullptr,now);
    }
    using namespace cbt::gtr::r6;
    if(now>guardWatchUntil.load()+expires-blade_clash::maxContactAge)return;
    blade_clash::GuardReceipt guards[16];
    n=0;
    AcquireSRWLockShared(&guardEffectsLock);
    for(const auto &r:guardEffects.slots){
        // native, made and visualPending are particle flags. nativeAudio
        // is an animation prediction. None proves Wwise played a sound.
        if(r.confirmed && !r.plateHandled && !r.plateSound && r.key.at && now>=r.key.at &&
           now-r.key.at<=expires)guards[n++]=r;
    }
    ReleaseSRWLockShared(&guardEffectsLock);
    for(unsigned i=0;i<n;++i){
        const auto &r=guards[i];
        add(r.key,0,9,r.hasPoint?r.point:nullptr,now);
    }
}
static unsigned emitterCursor=0;
static bool ready[steelObjects]{};
static u32 emit(const Contact& r,u32 cue,u64 &obj){
    static constexpr const char *names[steelObjects]={"gotvr_steel0","gotvr_steel1","gotvr_steel2","gotvr_steel3",
        "gotvr_steel4","gotvr_steel5","gotvr_steel6","gotvr_steel7"};
    const unsigned i=emitterCursor++%steelObjects;
    obj=OBJ_STEEL+i;
    for(int attempt=0;attempt<2;++attempt){
        if(!ready[i] && pReg)ready[i]=pReg(obj,names[i])==1;
        if(ready[i] && place(obj,r.point)){
            if(resetSwingListeners)resetSwingListeners(obj);
            if(const auto source=jinWeaponObj())copyWeaponAudioContext(source,obj);
            if(pVol)pVol(obj,~0ull,std::min(1.f,cbt::eg::vol/.6f));
            const auto playing=postRaw(cue,obj);
            if(!playing)ready[i]=false;
            return playing;
        }
        ready[i]=false;
    }
    return 0;
}
// Each accepted native event can cover only one contact. Retain a short
// publication lead because the game may post just before the hit callback.
static SteelVoices::Voice voices[SteelVoices::capacity]{};
static bool consume(u64 now){
    const u64 end=steelVoices.written.load();
    if(end-nativeIndex>SteelVoices::capacity)nativeIndex=end-SteelVoices::capacity;
    while(nativeIndex!=end){
        const auto serial=nativeIndex+1;
        if(!steelVoices.read(serial,voices[serial%SteelVoices::capacity]))return false;
        nativeIndex=serial;
    }
    for(auto &v:voices)if(v.at){
        if(now>=v.at && now-v.at>expires){v={};continue;}
        Contact *match=nullptr;u64 distance=expires+1;
        for(auto &r:pending){
            const u64 at=r.key.at;
            if(!at || r.finished || v.scene!=r.key.scene || (v.at<at && at-v.at>32))continue;
            const u64 gap=v.at>at?v.at-at:at-v.at;
            if(gap<distance){distance=gap;match=&r;}
        }
        if(match){
            match->finished=true;
            logf("STEEL AUDIO: %s guard actor %p key %llu result %d native %08x playing %u at %llu",
                 match->attack?"Jin":"enemy",match->key.actor,(unsigned long long)match->key.stroke,
                 match->outcome,v.cue,v.playing,(unsigned long long)v.at);
            v={};
        }
    }
    return !steelVoices.posting.load() && nativeIndex==steelVoices.written.load();
}
}
static void steelTick(u64 now){
    using namespace steel;
    const bool active=on && ok && oPost && !g_playFlat && g_cfg.xr==4 && !g_flatRender.load() &&
        !vrin::manualThird() && !activityBody() && fp::rigKind.load()==655 && fp::heroPtr() &&
        cbt::g_parryImpact && cbt::eg::vol>0;
    collect(now,active);
    if(!active){
        for(auto &r:pending)r.finished=true;
        nativeIndex=steelVoices.written.load();
        for(auto &v:voices)v={};
        return;
    }
    if(!consume(now))return;
    for(auto &r:pending){
        const auto &k=r.key;
        if(!k.at || r.finished)continue;
        // At 24 Hz the first incoming post may be due at +125 and retry at +167.
        if(now<k.at || now-k.at>(r.failures?190u:expires) || !valid(k)){r.finished=true;continue;}
        // Native incoming cues on .266 arrived as late as +78 ms.
        if(now-k.at<(r.attack?90u:32u))continue;
        if(!r.attack){
            using namespace cbt::gtr::r6;
            AcquireSRWLockShared(&guardEffectsLock);
            const auto *held=guardEffects.find(k);
            const bool silent=held && held->confirmed && !held->plateHandled && !held->plateSound;
            ReleaseSRWLockShared(&guardEffectsLock);
            if(!silent){r.finished=true;continue;}
        }
        if(!r.positioned && !(r.positioned=location(r.point,nullptr,now)))continue;
        if(steelVoices.posting.load() || nativeIndex!=steelVoices.written.load())return;
        // Common sound bank 48b737ab, katana block and katana block spear.
        // A break still makes one contact. Never synthesize a second effect.
        const u32 cue=r.pole?0x25b59548u:0x02862143u;
        u64 obj=0;
        const u32 played=emit(r,cue,obj);
        r.finished=played || ++r.failures>=2;
        logf("STEEL AUDIO: %s guard actor %p key %llu result %d age %llu ms cue %08x object %llx playing %u at %.0f %.0f %.0f",
             r.attack?"Jin":"enemy",k.actor,(unsigned long long)k.stroke,r.outcome,(unsigned long long)(now-k.at),
             cue,(unsigned long long)obj,played,r.point[0],r.point[1],r.point[2]);
    }
}

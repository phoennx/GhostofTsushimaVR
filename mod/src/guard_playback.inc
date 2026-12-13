// VR only. These are engine-registered weak handles, one stable slot per
// active playback. Never put a native AI action in a replay slot.
struct OwnedBlock {
    u8 *handle=nullptr;
    std::atomic<u8*> running{nullptr};
    blade_clash::GuardKey owner{};
    u64 started=0, clip=0;
    bool releasing=false, starting=false;
    void release(bool stop){
        u8 *a=handle;
        if(!a || releasing || starting)return;
        releasing=true;
        u8 *active=running.exchange(nullptr);
        // Stop can synchronously retire a. Keep its handle registered and
        // read it again before detaching. Never stop a reused actor's action.
        if(stop && a==active && owner.scene==fp::rigEpoch.load()){
            const int slot=regIdx(static_cast<const u8*>(owner.actor));
            if(slot>=0 && regGen[slot]==owner.generation && readable(a+0x38,8) &&
               *(u8 **)(a+0x38)==owner.actor && handle==a)
                (oStopH?oStopH:pStop)(a);
        }
        if(handle)pHUnreg(handle+0x10,&handle);
        handle=nullptr; releasing=false;
    }
};
static OwnedBlock ownedBlocks[12];
static void replayStopped(u8 *a) {
    if(!a)return;
    for(auto &slot:ownedBlocks)if(slot.running.load(std::memory_order_relaxed)==a){
        u8 *expected=a; slot.running.compare_exchange_strong(expected,nullptr);
    }
}
static void releaseFinishedBlocks(u64 now) {
    for(auto &slot:ownedBlocks)if(slot.handle && (!slot.running.load() || now<slot.started ||
          now-slot.started>1500 || slot.owner.scene!=fp::rigEpoch.load()))
        slot.release(now>=slot.started && now-slot.started>1500);
}
static OwnedBlock *reserveBlock(){
    for(auto &slot:ownedBlocks)if(!slot.handle && !slot.releasing && !slot.starting)return &slot;
    return nullptr;
}
static bool startPhysicalBlock(OwnedBlock &next,u8 *act,const blade_clash::GuardKey &key,u64 clip){
    const u64 now=GetTickCount64();
    // Creation and Stop can call back into playback before Launch returns.
    // Keep a slot reserved even if the engine clears its weak handle.
    if(!act || next.handle || next.starting || next.releasing)return false;
    for(auto &slot:ownedBlocks)if(slot.starting && slot.owner.actor==key.actor)return false;
    next.starting=true;
    next.owner=key;next.started=now;next.clip=clip;next.running=act;
    next.handle=act;pHReg(act+0x10,&next.handle);
    for(auto &slot:ownedBlocks){
        if(&slot==&next || !slot.handle || slot.owner.actor!=key.actor ||
           slot.owner.scene!=key.scene || slot.owner.generation!=key.generation ||
           slot.owner.stroke==key.stroke || slot.clip!=clip)continue;
        // A second guard by the same enemy can restart our own earlier clip.
        // Another enemy, an unrelated native action and the hero are untouched.
        slot.release(slot.handle!=act && blade_clash::recent(now,slot.started,1500));
    }
    const int id=regIdx(static_cast<const u8*>(key.actor));
    if(next.handle!=act || next.running.load()!=act || id<0 || regGen[id]!=key.generation ||
       fp::rigEpoch.load()!=key.scene || !readable(act+0x38,8) || *(u8 **)(act+0x38)!=key.actor){
        next.starting=false; next.release(false); return false;
    }
    pLaunch(act);
    next.starting=false;
    return next.handle==act && next.running.load()==act;
}

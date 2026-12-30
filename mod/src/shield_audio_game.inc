// In ksnd. This branch only runs for a confirmed physical plate, never a
// guard prediction. The shield event has five actions in the common bank.
static u32 playShieldClash(const blade_clash::GuardKey& key,const float *world,u32 &cue){
    if(!on || !ok || !oPost || !world || !key.actor || cbt::eg::vol<=0 ||
       key.scene!=fp::rigEpoch.load() || !fp::heroPtr())return 0;
    const float guardGain=std::min(1.f,cbt::eg::vol/.6f);
    const float volume=cbt::sfx::vol>0 ? std::min(guardGain,cbt::sfx::vol) : guardGain;
    // A retry must stay on its own source. Rotating again can move
    // another actor's already accepted sound to the refused contact.
    static constexpr unsigned count=shield_impact::emitterCount;
    static constexpr const char *names[count]={"gotvr_plate0","gotvr_plate1","gotvr_plate2","gotvr_plate3"};
    static bool ready[count]{};
    static blade_clash::GuardKey owner[count]{};
    static unsigned next=0;
    unsigned index=0;
    for(;index<count;++index)if(owner[index].same(key) && owner[index].at==key.at)break;
    if(index==count){index=next++%count;owner[index]=key;}
    const u64 object=OBJ_SHIELD+index;
    // The sound engine can retire our object between scenes. Recover
    // the same emitter once, before the first post, leaving the other
    // actor's recent clang and the game's native emitter untouched.
    const auto position=[&](){
        if(!ready[index] && pReg)ready[index]=pReg(object,names[index])==1;
        if(ready[index] && place(object,world))return true;
        ready[index]=false;
        return false;
    };
    // Registration can succeed before the first SetPosition is accepted.
    // Only retry positioning, never a successful sound.
    const bool placed=position();
    if(placed || (!ready[index] && pReg && position())){
        if(pVol)pVol(object,~0ull,volume);
        cue=0xe0c92435u;
        if(const u32 playing=postRaw(cue,object))return playing;
        // Let the scoped shield retry handle a refused event. Do not
        // substitute the unrelated katana-block sound.
        ready[index]=false;
        return 0;
    }
    ready[index]=false;
    // A refused request has no playing ID. Only then try the known
    // weapon fallback, without altering a native object's gain.
    const u64 weapon=volume>=1.f ? jinWeaponObj() : 0;
    if(!weapon || (GetTickCount64()<g_muteJinUntil.load() && !ourSndAudible(weapon,GetTickCount64())))return 0;
    cue=0xe0c92435u;
    return postRaw(cue,weapon);
}

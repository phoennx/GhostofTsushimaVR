// A physical pass can be released from the deflect queue several frames later.
// Capture whose action this was at contact. Never infer it again from a timer.
static u32 windupMsFor(u64 atk);
static windup_cut::Receipt windupReceipts[NR]{};
static gtr::Ph attackSnapshot(u8 *enemy){
    gtr::Ph p{};
    AcquireSRWLockShared(&gtr::phLock);
    for(const auto &row:gtr::ph)if(row.own==enemy){p=row;break;}
    ReleaseSRWLockShared(&gtr::phLock);
    return p;
}
static bool activeOpening(const gtr::Ph &p,u64 at){
    return p.own && (p.st==1 || p.st==2) && p.occurrence && p.blowStart &&
        p.start==p.blowStart && !p.parryEnd && p.landAt<p.blowStart &&
        p.blowStart<=p.at && p.at<=at && at-p.at<3000;
}
static windup_cut::Stamp cutWindow(int slot,u64 at){
    u8 *enemy=reg[slot];
    const auto p=attackSnapshot(enemy);
    if(!activeOpening(p,at) || guard_focus::offTarget(guardFocus(enemy,true)))return {};
    gtr::AK a{};
    AcquireSRWLockShared(&gtr::akLock);
    for(const auto &k:gtr::ak)if(k.own==enemy && k.at>=p.blowStart && k.at<=at){a=k;break;}
    ReleaseSRWLockShared(&gtr::akLock);
    // classify() only records supported outcomes when the attack targets
    // Jin. An older attack or a bow/throw interaction is not evidence.
    const bool classified=a.at && a.at>=regBornAt[slot] && a.atk && (a.sup&0xE00u);
    if((p.blowStart<regBornAt[slot] || !gtr::isMeleeDef(p.def)) && !classified)return {};
    const int observed=gtr::reachMs(p.def);
    const u32 reach=observed>0 ? u32(observed) : windupMsFor(a.atk);
    return {enemy,fp::rigEpoch.load(),p.occurrence,p.blowStart,at,regGen[slot],reach,p.st==2};
}
static bool keepAttacking(const windup_cut::Stamp &s,u8 *enemy){
    if(!s.actor || s.allowReaction())return false;
    const auto live=attackSnapshot(enemy);
    return live.occurrence==s.occurrence && live.blowStart==s.start &&
        activeOpening(live,GetTickCount64());
}
static bool recordOpening(int i,const windup_cut::Stamp &s,u8 *enemy,float before,float after,
                          bool steady,bool suppressed,u64 pass){
    if(!s.actor || reg[i]!=enemy || regGen[i]!=s.generation || fp::rigEpoch.load()!=s.scene)return false;
    const bool paid=windupReceipts[i].landed(s,before,after);
    logf("WINDUP CUT: %s attack %llu pass %llu, +%llu/%u ms strike %d, HP %.2f -> %.2f, spent %d, native reaction chance %.1f%%, %s",
        enemyLabel(enemy),(unsigned long long)s.occurrence,(unsigned long long)pass,
        (unsigned long long)(s.touch-s.start),s.reach,int(s.striking),before,after,int(paid),100.f*s.chance(),
        suppressed ? "reaction suppressed" : steady ? "no matching nonlethal reaction" : "native response");
    return paid && pass && steady && suppressed && after>0.f && after<before-.01f;
}

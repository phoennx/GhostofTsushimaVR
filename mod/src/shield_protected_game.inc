// cbt, game thread. Only the invulnerable part of an enemy attack can
// get here. This is one spare cosmetic slot, never an attack request.
namespace protected_plate {
struct Contact {
    blade_clash::GuardKey key{};
    shield_impact::Witness plate{};
    int owner=-1;
};
static Contact pending;
static blade_clash::GuardKey last;
static void clear(){pending={};last={};}
static bool enabled(){
    return g_deflectFeedback && g_shieldBox && g_cfg.xr==4 && !g_playFlat &&
           !g_flatRender.load() && !vrin::manualThird() && fp::rigKind.load()==655 &&
           !activityBody() && !g_cineCur.load() && !g_gameCamView.load() &&
           !g_mythNoHits.load() && !g_mythStandoff.load() && !g_ghOn.load() &&
           GetCurrentThreadId()==t_tick.load();
}
static bool otherResponse(int i,u64 now){
    const auto fresh=[now](u64 at){return blade_clash::recent(now,at,blade_clash::maxContactAge);};
    auto *en=reg[i];
    // Do not layer a second clang over an incoming contact, guard, or
    // the player's earned opening. Also check again after the game tick.
    return fresh(clashAt) || fresh(defAt) || fresh(g_defLast.load()) ||
           fresh(g_mode16At.load()) || fresh(ctFor(en)) ||
           gtr::r6::guardWatchUntil.load()>=now || dodgeProtected(now) ||
           resolvedParryOpen(en,now) || eg::perfectOpen(en,now) ||
           gdg::parOpen(g_parOpen,en,now,g_parOpenMs,g_parOpenHits) ||
           gdg::parOpen(g_parOpenOld,en,now,g_parOpenMs,g_parOpenHits) ||
           lastNativeParry(en,now,pcPostDefMs>0?pcPostDefMs:0) || adultDefenseBlocks(en,now);
}
static void offer(int i,const melee::Hit &hit,const melee::Target *targets,int n,
                  const melee::V3 &guard,u64 tracker,u64 at){
    if(pending.key.actor || i<0 || i>=NR || !reg[i] || !enabled() ||
       !hit.stroke || hit.stroke!=physicalPass.id || physicalPass.rearmed ||
       hit.target!=melee::bodyOwnerId(i,regGen[i]) || bladeStepActive() ||
       bladeClaimed(i,hit.stroke))return;
    const blade_clash::GuardKey key{reg[i],fp::rigEpoch.load(),hit.stroke,at,regGen[i]};
    if(last.same(key) || otherResponse(i,at))return;
    // Never let locomotion, a stationary overlap or the enemy closing
    // the distance supply the player's side of a strike.
    const auto motion=strike_motion::measure(intent,tracker,hit.stroke);
    if(!motion.contact(acfg) || motion.speed<hitHandMin ||
       shareRefuses(motion.speed,hit.speed,hitHandShare,swingLungeMinSpeed))return;
    for(int j=0;j<n;++j){
        const auto &target=targets[j];
        if(target.id!=hit.target || target.shieldPending || target.stroke!=hit.stroke)continue;
        const auto plate=shield_impact::sample(hit,target.shield,guard,g_cfg.unitsPerM,
            key.scene,g_renderEpoch.load(),g_consumedLocalOrigin.load());
        if(plate.slot)pending={key,plate,i};
        return;
    }
}
static void drain(bool busy){
    if(!pending.key.actor)return;
    const auto hit=pending;
    pending={};
    const auto &key=hit.key;
    if(last.same(key))return;
    last=key; // one attempt even when the real action owns this tick
    const int i=hit.owner;
    if(busy || !enabled() || reg[i]!=key.actor || regGen[i]!=key.generation ||
       key.scene!=fp::rigEpoch.load() || !alive(reg[i]) || bladeClaimed(i,key.stroke))return;
    const u64 now=GetTickCount64();
    if(!hit.plate.current(key,hit.plate.slot,now,g_renderEpoch.load(),g_consumedLocalOrigin.load()) ||
       otherResponse(i,now) || gtr::r6::guardedWeaponPass(i,key.stroke))return;
    // Never reserve a gameplay guard receipt, delay the cue, or overwrite
    // scenery/guard effects. Only the spare positional burst gets audio.
    if(!gtr::r6::publishShieldSpark(hit.plate,now,true))return;
    u32 cue=0;
    const u32 playing=ksnd::playShieldClash(key,hit.plate.at,cue);
    if(gtr::r6::bfxLogOn())logf("SHIELD FEEDBACK: protected plate %p generation %u slot %d stroke %llu, spark published, cue 0x%08x playing %u",
        key.actor,key.generation,hit.plate.slot,(unsigned long long)key.stroke,cue,playing);
}
} // namespace protected_plate

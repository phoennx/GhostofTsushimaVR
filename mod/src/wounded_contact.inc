// Included in cbt, after bodyLow and the ordinary VR strike adapters.
// In HandleHit, the health <= 0 branch checks message bit 22, then selects
// the character's next state at +0x3DFC (November image 694B0D..694C51).
// 2 is wounded with a timeout, 3 is terminal. Neither root motion nor the
// old 0x2000 hit-message bit identifies a crawling character.
namespace wounded_contact {
struct Pass { u64 stroke=0, swing=0, epoch=0; };
struct Contact {
    Pass pass;
    u8 *hero, *actor;
    int slot;
    u32 generation;
    u64 touched;
    melee::V3 at;
    bool two;
};
static Contact pending[4]{};
static int count=0;
static void clear(){count=0;}
static bool touched(u64 stroke) {
    for(int i=0;i<count;++i)if(pending[i].pass.stroke==stroke)return true;
    return false;
}

static bool active() {
    return !g_playFlat && fp::rigKind.load()==655 && hitOn && strikeOk &&
        g_vrKatanaDrawn.load() && !vrin::manualThird() && !g_mythStandoff.load() && !g_mythNoHits.load() &&
        !activityBody() && shade::gameplayNow();
}
static Pass begin(bool lesson) {
    const u64 stroke=physicalStroke.load();
    if(lesson || !stroke || !physicalPass.recognizedPass || physicalPass.id!=stroke) return {};
    const u64 swing=g_lastSwingAt.load(), tick=GetTickCount64();
    if(!swing || tick<swing || tick-swing>400 || !active())return {};
    return {stroke,swing,fp::rigEpoch.load()};
}
static bool wounded(int slot,u8 *actor) {
    // Never let sword_hit_any (a debug aid) authorize zero-health friendly NPCs.
    return actor && reg[slot]==actor && clsOf(actor)==14 &&
        readable(actor+0x1970,8) && rdF(actor+0x1970)>0 && rdF(actor+0x1974)==0 &&
        readable(actor+0x3DFC,4) && *(const int *)(actor+0x3DFC)==2 &&
        (regHostile[slot] || attitude(actor,fp::heroPtr())==2);
}
static void sample(Pass pass,int slot,u64 now,const float *heroAt,melee::V3 guard,melee::V3 tip,bool two) {
    u8 *actor=reg[slot];
    if(count>=4 || !wounded(slot,actor) || bladeClaimed(slot,pass.stroke))return;
    for(int k=0;k<count;++k)if(pending[k].slot==slot && pending[k].generation==regGen[slot])return;
    float root[3],a[3],b[3];
    if(!rdF3(actor,root))return;
    const float dx=root[0]-heroAt[0],dy=root[1]-heroAt[1],reach=(float)reachCm;
    if(!(dx*dx+dy*dy<=reach*reach) || !bodyLow(actor,root,a,b,nullptr,true))return;
    melee::Target target;
    target.id=melee::bodyOwnerId(slot,regGen[slot]);
    target.a=melee::v3(a[0],a[1],a[2]);target.b=melee::v3(b[0],b[1],b[2]);
    target.r=45.f;target.stroke=pass.stroke;target.swingAt=pass.swing;
    if(!(melee::len(melee::sub(target.a,target.b))>1.f))return;

    // Reuse the same measured, body-relative path and thresholds as a live
    // contact. A private probe cannot evict live targets or reserve a guard.
    melee::Core probe{};
    const auto body=melee::v3(heroAt[0],heroAt[1],heroAt[2]);
    for(int k=0;k<core.hn;k++)if(core.hbOk[k] && core.hms[k]<now)
        probe.seed(core.hms[k],core.hg[k],core.ht[k],mcfg,&core.hb[k]);
    melee::Hit hit;
    if(!probe.step(now,guard,tip,&target,1,mcfg,&hit,1,{},&body) ||
       !std::isfinite(hit.travel+hit.speed) || deflectDrop(GetTickCount64(),actor,ctTab,8,pass.swing))return;
    pending[count++]={pass,fp::heroPtr(),actor,slot,regGen[slot],GetTickCount64(),hit.at,two};
    noteBladeContact(pass.stroke,now,slot);
}
static void drain() {
    if(!count)return;
    const int n=count;count=0;
    if(!active() || !pPool || !pCtor || !pSetH || !pDeliver || !deliverOn || injecting ||
       !t_tick.load() || t_tick.load()!=GetCurrentThreadId() || nOffTick.load())return;
    for(int k=0;k<n;++k) {
        const Contact c=pending[k];
        const u64 tick=GetTickCount64();
        if(tick<c.touched || tick-c.touched>200 || c.pass.epoch!=fp::rigEpoch.load() ||
           !c.hero || c.hero!=fp::heroPtr() || regGen[c.slot]!=c.generation ||
           !wounded(c.slot,c.actor) || !hasHandleHit(c.actor) || bladeClaimed(c.slot,c.pass.stroke) ||
           deflectDrop(c.touched,c.actor,ctTab,8,c.pass.swing))continue;
        fp::SwordPub held;
        if(fp::swordSnapshot(held)<0 || held.state!=sword::S_DRAWN)continue;
        u8 *msg=pPool();
        if(!msg)continue;
        pCtor(msg,c.actor);
        ++*(int *)(msg+8);
        pSetH((u8 **)(msg+0x48),c.hero);
        // A new minimal ordinary kill message, without an attack plan, paired
        // action, input injection, copied reaction pointers or direct state write.
        *(u64 *)(msg+0x38)=0x07222524ull;
        *(u32 *)(msg+0x90)=0x00400001u;
        *(float *)(msg+0x94)=-FLT_MAX;
        *(u32 *)(msg+0x28)=2;
        BladeDelivery delivery(c.pass.stroke);
        settleBlade(c.slot);
        injecting=true;pDeliver(msg);injecting=false;
        if(--*(int *)(msg+8)==0)(*(void (**)(u8 *,u64))(*(u8 **)msg+0x10))(msg,1);
        // The weak handle can be nulled by the game's callback.
        const int result=regGen[c.slot]==c.generation && reg[c.slot]==c.actor &&
            readable(c.actor+0x3DFC,4) ? *(const int *)(c.actor+0x3DFC) : -1;
        logf("CRAWL: VR contact on wounded actor %p, state 2 -> %d (3 dead, -1 released), no attack input",(void*)c.actor,result);
        if(result!=3)continue;
        ++nStrikes;++nKills;
        g_ourHitAt=tick;
        const float point[6]={c.at.x,c.at.y,c.at.z,0,0,0};
        ksnd::hitPlay(point);
        vrin::pulseHeld(1,fminf(1.f,rumble),2u*(u32)rumbleMs);
        if(c.two)vrin::pulseHeld(0,fminf(1.f,.8f*rumble),2u*(u32)rumbleMs);
    }
}
} // namespace wounded_contact

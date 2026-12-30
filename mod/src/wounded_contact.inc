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
    death_fx::WoundMark mark{};
};
static Contact pending[4]{};
static int count=0;
// The controller can cross a wounded target before there is enough
// tracked travel to recognize a swing. Remember only a contact actually
// measured against a wounded actor then, never retest old steel against
// a newly fallen target. No contact, assist or feedback is committed yet.
struct Early {
    Contact contact{};
    u64 at=0;
    melee::Edge::Source source=melee::Edge::Physical;
};
static Early early[4]{};
static int ne=0;
// Diagnostics only. A terminal state alone does not establish that the
// movement controller reacted. Sample root and a few stable joint indices
// twice, on the game thread, without keeping an engine reference or retrying.
struct Pose {
    float root[3]{}, joints[6][3]{};
    u8 *model=nullptr;
    int size=0;
    unsigned valid=0;
    bool placed=false;
};
struct Follow {
    Contact contact;
    Pose pose;
    bool later=false;
};
static Follow following[4]{};
static int nf=0;
static void clear(){count=ne=nf=0;}
static Pose poseOf(u8 *actor) {
    Pose p{};
    p.placed=rdF3(actor,p.root)!=0;
    p.model=fp::modelOf(actor);
    const float *world=nullptr;
    if(!p.model || !safeCopy(&world,p.model+0x278,sizeof world) || !world ||
       !safeCopy(&p.size,p.model+0x280,sizeof p.size) || p.size<21 || p.size>fp::JOINT_CAP+1 ||
       !readable(world,(size_t)p.size*64))return p;
    for(int j=0;j<6;++j){
        const int index=1+(p.size-2)*j/5;
        auto &v=p.joints[j];
        if(safeCopy(v,world+16*index+12,sizeof v) && std::isfinite(v[0]+v[1]+v[2]))p.valid|=1u<<j;
    }
    return p;
}
static void followUp() {
    if(!nf)return;
    const u64 now=GetTickCount64();
    int keep=0;
    for(int i=0;i<nf;++i){
        auto &f=following[i];
        const auto &c=f.contact;
        if(now<c.touched || now-c.touched>3000 || fp::rigEpoch.load()!=c.pass.epoch ||
           fp::heroPtr()!=c.hero)continue;
        const auto ms=now-c.touched;
        if(ms<(f.later?1250u:350u)){following[keep++]=f;continue;}
        int life=0;
        if(regGen[c.slot]!=c.generation || reg[c.slot]!=c.actor ||
           !safeCopy(&life,c.actor+0x3DFC,sizeof life)){
            logf("CRAWL: E%03d.%u no longer available at +%llu ms",c.slot+1,c.generation,(unsigned long long)ms);
            continue;
        }
        const Pose next=poseOf(c.actor);
        const auto distance=[](const float *a,const float *b){
            const float x=a[0]-b[0],y=a[1]-b[1],z=a[2]-b[2];
            return sqrtf(x*x+y*y+z*z);
        };
        const float root=next.placed && f.pose.placed ? distance(f.pose.root,next.root):-1.f;
        float motion=-1.f;
        if(f.pose.model==next.model && f.pose.size==next.size)
            for(int j=0;j<6;++j)if(f.pose.valid & next.valid & (1u<<j))
                motion=fmaxf(motion,distance(f.pose.joints[j],next.joints[j]));
        logf("CRAWL: E%03d.%u +%llu ms state %d, root %.1f cm, max joint %.1f cm since %s (-1 unavailable)",
             c.slot+1,c.generation,(unsigned long long)ms,life,root,motion,f.later?"last sample":"contact");
        if(!f.later && ms<1250){f.pose=next;f.later=true;following[keep++]=f;}
    }
    nf=keep;
}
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
// A missed pass used to be completely silent. Limit this to one report per
// target and stroke. Success, if a later sample touches, is logged by drain.
static void miss(Pass pass,int slot,const char* reason,const melee::Core* probe=nullptr) {
    static u64 strokes[NR]{};
    static u32 generation[NR]{};
    if(!pass.swing)return;
    if(strokes[slot]==pass.stroke && generation[slot]==regGen[slot])return;
    strokes[slot]=pass.stroke;generation[slot]=regGen[slot];
    const float distance=probe && probe->nearMissCm<1e6f ? probe->nearMissCm : -1.f;
    logf("CRAWL: E%03d.%u pass %llu first sample %s (history %d, speed %.2f m/s, gap %.1f cm, -1 unavailable)",
         slot+1,regGen[slot],(unsigned long long)pass.stroke,reason,core.hn,probe?probe->peakSpeed:0.f,distance);
}
static void sample(Pass pass,int slot,u64 now,const float *heroAt,melee::V3 guard,melee::V3 tip,bool two,
                   const melee::Cfg &rules=mcfg,const melee::Edge *edge=nullptr) {
    u8 *actor=reg[slot];
    if(count>=4 || !wounded(slot,actor) || bladeClaimed(slot,pass.stroke))return;
    for(int k=0;k<count;++k)if(pending[k].slot==slot && pending[k].generation==regGen[slot])return;
    float root[3],a[3],b[3];
    if(!rdF3(actor,root))return;
    const float dx=root[0]-heroAt[0],dy=root[1]-heroAt[1],reach=(float)reachCm;
    if(!(dx*dx+dy*dy<=reach*reach))return;
    if(!bodyLow(actor,root,a,b,nullptr,true)){miss(pass,slot,"no low pose");return;}
    melee::Target target;
    target.id=melee::bodyOwnerId(slot,regGen[slot]);
    target.a=melee::v3(a[0],a[1],a[2]);target.b=melee::v3(b[0],b[1],b[2]);
    target.r=45.f;target.stroke=pass.stroke;target.swingAt=pass.swing;
    if(!(melee::len(melee::sub(target.a,target.b))>1.f))return;

    // Reuse the same measured, body-relative path and thresholds as a live
    // contact. A private probe cannot evict live targets or reserve a guard.
    melee::Core probe{};
    const auto body=melee::v3(heroAt[0],heroAt[1],heroAt[2]);
    // Keep the original edge source on every sample. Re-seeding rebuilt
    // the path from the controller alone and lost wall stops and the inner
    // part of the displayed blade. Never sweep across a source transition.
    target.reeval=target.reevalPass=true;
    for(int k=0;k<core.hn;k++) {
        if(!core.hbOk[k] || core.hms[k]>=now){probe.breakPath();continue;}
        probe.seed(core.hms[k],core.hg[k],core.ht[k],rules,&core.hb[k]);
        probe.edges[probe.hn-1]=core.edges[k];
    }
    if(probe.hn==melee::HIST)probe.older=core.older;
    melee::Hit hit;
    if(!probe.step(now,guard,tip,&target,1,rules,&hit,1,{},&body,0,edge)) {
        miss(pass,slot,probe.tooSlow?"speed":probe.tooShort?"travel":probe.noHistory?"history":"outside",&probe);
        return;
    }
    const u64 touchedAt=GetTickCount64();
    if(!std::isfinite(hit.travel+hit.speed) || dodgeProtected(touchedAt) ||
       ordinaryParryProtected(slot,touchedAt,pass.stroke,"wounded contact") ||
       deflectDrop(touchedAt,actor,ctTab,8,pass.swing)){
        miss(pass,slot,"defense",&probe);return;
    }
    if(!pass.swing && (!edge || edge->limited))return;
    const Contact contact{pass,fp::heroPtr(),actor,slot,regGen[slot],touchedAt,hit.at,two,
                          fragments::woundMark(slot,hit,probe,target.r+rules.contactCm)};
    if(!pass.swing){
        int k=0;
        while(k<ne&&early[k].contact.slot!=slot)++k;
        if(k==4)return;
        early[k]={contact,now,edge->source};
        if(k==ne)++ne;
        return;
    }
    pending[count++]=contact;
    noteBladeContact(pass.stroke,now,slot);
}
// Independent of the 16 living target slots. This is only called for a
// validated adult query, once per simulated tick, before live hit delivery.
static void scan(u64 now,melee::V3 body,melee::V3 guard,melee::V3 tip,bool two,
                 const melee::Cfg &rules,const melee::Edge *edge) {
    const u64 motion=physicalStroke.load();
    // Keep any legitimate, already adjudicated contact. Do not bank a
    // refused pass as a pre-recognition touch on a crawling actor.
    if(contactSamples.rhythm.active(now) || contactSamples.rhythm.rejected(motion)){
        ne=0;return;
    }
    auto pass=begin(false);
    const bool tracing=edge&&rules.rigidArc&&rules.sweepMs>0&&motion&&physicalPass.id==motion&&
        !physicalPass.rearmed&&now>=motion&&now-motion<=150&&intent.motionAt==motion&&
        intent.n>=2&&intent.lastNow<=now&&now-intent.lastNow<=100;
    if(!pass.stroke){
        if(!tracing||physicalPass.recognizedPass||!active()){ne=0;return;}
        pass={motion,0,fp::rigEpoch.load()};
    }
    // now, motion and the geometry history use QPC. The swing receipt,
    // delivery deadline and the defense ledger use GetTickCount64.
    if(ne){
        int keep=0;
        const bool continuous=tracing&&!edge->limited&&core.hn>0&&core.hms[core.hn-1]<now&&
            now-core.hms[core.hn-1]<=(u64)rules.maxGapMs&&core.edges[core.hn-1].source==edge->source;
        for(int i=0;continuous&&i<ne;++i){
            const auto &e=early[i];auto c=e.contact;
            if(e.at<motion||e.at>now||now-e.at>100||e.source!=edge->source||c.two!=two||
               c.pass.stroke!=motion||c.pass.epoch!=pass.epoch||c.hero!=fp::heroPtr()||
               regGen[c.slot]!=c.generation||reg[c.slot]!=c.actor||!wounded(c.slot,c.actor)||
               bladeClaimed(c.slot,motion)||deflectDrop(c.touched,c.actor,ctTab,8,pass.swing))continue;
            if(!pass.swing){early[keep++]=e;continue;}
            if(count>=4||g_lastSwingBeganAt.load()!=motion)continue;
            c.pass=pass;pending[count++]=c;noteBladeContact(motion,now,c.slot);
            logf("CRAWL: E%03d.%u contact verified %llu ms before swing recognition",
                 c.slot+1,c.generation,(unsigned long long)(now-e.at));
        }
        ne=keep;
    }
    const float heroAt[]={body.x,body.y,body.z};
    for(int i=0;i<NR && count<4;++i) {
        u8 *actor=reg[i];
        if(!actor || !readable(actor+0x1974,4) || rdF(actor+0x1974)!=0)continue;
        sample(pass,i,now,heroAt,guard,tip,two,rules,edge);
    }
}
// A confirmed perfect counter is already charged to the original
// stroke. The terminal message must not consume it again, start a paired
// animation, award another kill or send a second hit cue.
static int deliverWound(int slot,u32 generation,u8* actor,u8* hero,u64 stroke,bool alreadySettled) {
    // A separate physical contact on an already wounded NPC needs the
    // game's bleed-out reaction. A perfect counter already sent an attack.
    // Keep that separate settlement exactly as before.
    float forward[4]{};
    if(!alreadySettled){
        if(!pTags || !safeCopy(forward,actor+0x150,sizeof forward))return -2;
        for(float f:forward)if(!std::isfinite(f))return -2;
    }
    u8 *msg=pPool();
    if(!msg)return -2;
    pCtor(msg,actor);
    ++*(int *)(msg+8);
    pSetH((u8 **)(msg+0x48),hero);
    *(u64 *)(msg+0x38)=0x07222524ull;
    if(alreadySettled){
        *(u32 *)(msg+0x90)=0x00400001u;
    }else{
        // Native wound timeout (Nov 8515D7..85162E, Jun 851167..8511BE).
        // Bit 22 alone changes the life state but the NPC listener returns
        // without a reaction. Bit 12 selects category 1 and requires the
        // victim's full forward vector. The tag is copied into game storage
        // for authored reaction conditions. No paired move or object pointer.
        static constexpr u64 woundTag=0xC4D8AF20A0D3B3AAull;
        struct Tags { const u64 *data; int count,pad; };
        const Tags tags{&woundTag,1,0};
        pTags(msg+0x58,&tags);
        memcpy(msg+0xD0,forward,sizeof forward);
        *(u32 *)(msg+0x90)=0x00401001u;
    }
    *(float *)(msg+0x94)=-FLT_MAX;
    *(u32 *)(msg+0x28)=2;
    BladeDelivery delivery(stroke);
    if(!alreadySettled)settleBlade(slot);
    injecting=true;pDeliver(msg);injecting=false;
    if(--*(int *)(msg+8)==0)(*(void (**)(u8 *,u64))(*(u8 **)msg+0x10))(msg,1);
    // The weak handle can be nulled by the game's callback.
    return regGen[slot]==generation && reg[slot]==actor &&
        readable(actor+0x3DFC,4) ? *(const int *)(actor+0x3DFC) : -1;
}
static int finishCounter(int slot,u32 generation,u8* actor,u8* hero,u64 epoch,u64 stroke) {
    if(slot<0 || slot>=NR || !generation || !stroke || !hero || hero==actor ||
       !active() || !pPool || !pCtor || !pSetH || !pDeliver || !deliverOn || injecting ||
       !t_tick.load() || t_tick.load()!=GetCurrentThreadId() || nOffTick.load() ||
       fp::rigEpoch.load()!=epoch || fp::heroPtr()!=hero || regGen[slot]!=generation ||
       !wounded(slot,actor) || !hasHandleHit(actor) || !bladeClaimed(slot,stroke))return -2;
    return deliverWound(slot,generation,actor,hero,stroke,true);
}
static void drain() {
    if(nf && !injecting && t_tick.load()==GetCurrentThreadId() && !nOffTick.load())followUp();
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
           dodgeProtected(c.touched) || ordinaryParryProtected(c.slot,c.touched,c.pass.stroke,"wounded delivery") ||
           deflectDrop(c.touched,c.actor,ctTab,8,c.pass.swing))continue;
        fp::SwordPub held;
        if(fp::swordSnapshot(held)<0 || held.state!=sword::S_DRAWN)continue;
        const Pose before=poseOf(c.actor);
        const int result=deliverWound(c.slot,c.generation,c.actor,c.hero,c.pass.stroke,false);
        if(result==-2){
            logf("CRAWL: E%03d.%u no message, missing pose, tags or pool",c.slot+1,c.generation);
            continue;
        }
        logf("CRAWL: E%03d.%u VR contact on wounded actor %p, state 2 -> %d (3 terminal, -1 released), native reaction requested, no attack input",
             c.slot+1,c.generation,(void*)c.actor,result);
        if(result!=3)continue;
        // Only this independently measured finish owns blood. The perfect
        // counter has its own presentation and never comes through here.
        fragments::showWound(c.slot,c.mark);
        if(nf<4){following[nf]={c,before,false};following[nf++].contact.touched=tick;}
        ++nStrikes;++nKills;
        g_ourHitAt=tick;
        const float point[6]={c.at.x,c.at.y,c.at.z,0,0,0};
        ksnd::hitPlay(point);
        vrin::pulseHeld(1,fminf(1.f,rumble),2u*(u32)rumbleMs);
        if(c.two)vrin::pulseHeld(0,fminf(1.f,.8f*rumble),2u*(u32)rumbleMs);
    }
}
} // namespace wounded_contact

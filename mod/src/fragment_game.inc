// Included in cbt. No new game hooks. The final native hit receipt is the
// sole source of lethal events, never the controller or a guessed damage value.
namespace wounded_contact {
static int finishCounter(int slot,u32 generation,u8* actor,u8* hero,u64 epoch,u64 stroke);
}
namespace fragments {
using death_fx::Address;
using death_fx::Receipt;
using death_fx::Victim;
using death_fx::Presentation;
using death_fx::Memory;
using death_fx::Budget;

static const death_fx::Layout& layout=game_layout::updated?death_fx::november:death_fx::june;
static bool ready=false,spray=false,paint=false,piecePaint=false,woundReady=false;
static std::atomic<bool> enabled{false};
static bool commonAllocation(Address a,Address b) {
    MEMORY_BASIC_INFORMATION one{},two{};
    if(!Memory::address(a) || !Memory::address(b) ||
       !VirtualQuery(reinterpret_cast<const void*>(a),&one,sizeof one) ||
       !VirtualQuery(reinterpret_cast<const void*>(b),&two,sizeof two))return false;
    return one.State==MEM_COMMIT && two.State==MEM_COMMIT && one.AllocationBase &&
        one.AllocationBase==two.AllocationBase && !(one.Protect&(PAGE_GUARD|PAGE_NOACCESS)) &&
        !(two.Protect&(PAGE_GUARD|PAGE_NOACCESS));
}
static const Memory mem{safeCopy,commonAllocation};
static void configure(bool on) {
    enabled.store(false);
    ready=spray=paint=piecePaint=woundReady=false;
    if (g_playFlat || !g_base){part_view::reset();return;}
    // A wounded NPC can receive ordinary actor blood without any cuts.
    // Keep all native calls gated by the same verified game image.
    ready=death_fx::verify(mem,(Address)g_base,layout,spray,paint);
    // Only use the paired world-space fallback without an active native spray.
    // It still requires the verified joint lookup and blood preference.
    woundReady=ready;
    if(!on){
        part_view::reset();
        logf("CRAWL: cuts off, native spray %d paint %d, blood checked at contact",
             int(ready && spray),int(ready && paint));
        return;
    }
    piecePaint=ready && paint && death_fx::verifiedRootPaint(mem,(Address)g_base,layout);
    logf("PART FX: optional VR killing cuts %s, native spray %d, paint %d root %d, blood checked at contact",
        ready?"ready":"disabled (game layout mismatch)",int(spray),int(paint),int(piecePaint));
    enabled.store(ready);
}

struct Pending {
    Receipt receipt{};
    int index=-1;
    u64 confirmed=0;
    u64 frame=0;
    death_fx::Match match{};
    bool finishSent=false;
};
static SRWLOCK lock=SRWLOCK_INIT;
static Receipt sample[NR]{};
// Keep the four ordinary entries. Reserve one extra for a confirmed
// riposte so a burst of ordinary pending effects can't crowd it out.
static Pending pending[5]{};
static Budget budget{};
// The native receiver can be nested. It only copies a bounded notification.
// No model reads, spawning, or extra damage calls inside the receiver.
struct StandoffEvent {
    Victim victim{};
    u64 at=0;
    unsigned scene=0;
    u32 id=0;
    int slot=-1;
};
static StandoffEvent events[4]{};
static std::atomic<unsigned> eventCount{0};
// Pending items belong exclusively to the simulation thread. A scene or
// controller reset may be delivered from another thread during a native call.
static int count=0;
static std::atomic<unsigned> cancelled{0};
static unsigned consumed=0;
static const char* exclusion(bool standoff=false) {
    if(!enabled.load() || g_playFlat || g_flatRender.load() || g_cfg.xr!=4)return "not VR gameplay";
    if(fp::rigKind.load()!=655 || !hitOn || !strikeOk || vrin::manualThird())return "player mode";
    if(g_ghOn.load() || (!standoff && (g_mythStandoff.load() || g_mythNoHits.load())))return "special action";
    if(activityBody() || fp::ridingNow.load() || !shade::gameplayNow())return "scripted/camera";
    if(duel_pouch::active(g_base))return "duel";
    return mem.bloodOn(Address(g_base)+layout.preference)?nullptr:"game blood off/unreadable";
}
static bool allowed(bool standoff=false){return !exclusion(standoff);}
static int bloodNow() {
    uint8_t value=0;
    return mem.read(Address(g_base)+layout.preference,&value,sizeof value)?int(value):-1;
}
static void outcome(int i,u32 gen,u64 pass,const char* why,const Receipt& r,const death_fx::Match& m,int state=-1) {
    // One disposition per lethal VR contact. A missing setting at startup
    // neither changes the game nor tells us what the loaded save uses.
    logf("PART FX: E%03u.%u stroke %llu %s | blood %d life %d rig %d spans %u extended %d path %s intervals %u closing %.1f nearest %.1f cm cross %.2f angle %.2f part %u stop %s | pose %s tick %.2f ms input %.2f ms hand %.1f cm tip %.1f cm reach delta %.1f cm trim %d seed %d standoff %d | nearest %s limit %.1f cm offset %.1f cm check %s inset %.1f cm chosen %s perfect %d",
         unsigned(i+1),unsigned(gen),(unsigned long long)pass,why,bloodNow(),state,r.joints,
         r.targets.count,int(r.extended),r.route,r.segments,r.closing,
         m.closest>=1e6f?-1.f:sqrtf(m.closest),m.bestCross,m.bestAngle,unsigned(m.part),r.stop,
         r.trace.reason,r.trace.tickMs,r.trace.poseMs,r.trace.hand,r.trace.tip,r.trace.reachDelta,
         int(r.trace.commonReach),int(r.seedOnly),int(r.standoff),
         death_fx::regionName(m.nearest),m.nearestLimit,m.nearestOffset,m.nearestCheck,
         r.body.depth,death_fx::regionName(m.part),int(r.perfectCounter));
}
// Game-thread only. The native path commits once. Split meshes wait for a
// real submitted child draw. Nothing runs per eye, speculative cut or corpse.
struct Accent {
    Victim victim{};
    u64 pass=0,at=0;
    Address model=0,emitter=0;
    int slot=-1;
    death_fx::Part part=death_fx::Part::None;
    bool standoff=false,burst=false;
    unsigned hands=0;
    long seq[2]{};
    u64 tapAt=0;
    static constexpr u64 maxLead=280,gap=54,tolerance=52;
};
static Accent accents[4]{};
static unsigned nAccents=0;
static void consumeResets() {
    const unsigned id=cancelled.load();
    if(id==consumed)return;
    for(int i=0;i<count;++i) {
        const auto& p=pending[i];
        outcome(p.index,p.receipt.victim.generation,p.receipt.stroke,"scene reset",p.receipt,p.match);
    }
    count=0;
    nAccents=0;
    consumed=id;
}
static Victim identity(int i) {
    const Address actor=i>=0 && i<NR?(Address)reg[i]:0;
    if (!actor)return {};
    return {actor,mem.pointer(actor+0x28),(Address)fp::heroPtr(),fp::rigEpoch.load(),regGen[i]};
}
static void snapshot(Receipt& r,int i,u32 generation) {
    if(!regHostile[i] && attitude(reg[i],fp::heroPtr())!=2){r.rejection="not hostile";return;}
    if(!r.victim.definition || r.victim.generation!=generation){r.rejection="actor changed";return;}
    if(!mem.bloodOn(Address(g_base)+layout.preference)){r.rejection="blood off at contact";return;}
    // Capture the skeleton once. Do not use the new pose after hit reaction.
    death_fx::Rig rig{};
    const Address model=(Address)fp::modelOf(reg[i]);
    const Address owner=model?model:r.victim.actor;
    const Address bound=part_view::installed.load()?part_view::effectiveDefinition(mem,owner):0;
    const bool loaded=bound && rig.load(mem,bound,owner);
    if(!loaded && !rig.load(mem,r.victim.definition,owner)){r.rejection="skeleton";return;}
    r.joints=rig.count;
    r.extended=loaded && death_fx::identify(mem,bound,rig);
    r.targets=rig.snapshot(mem,r.extended);
    if(!r.targets.count || !r.victim.same(identity(i)))r.rejection="no valid poses";
}
static void capture(int i,u32 generation,const melee::Hit& hit,const melee::Core& path,u64 now,
                    const melee::Target* target=nullptr,float padding=0.f) {
    if(!enabled.load() || i<0 || i>=NR || !hit.stroke || regGen[i]!=generation ||
       !reg[i] || fp::rigKind.load()!=655 || g_playFlat)return;
    activity_sample::Measure timer(part_view::timing::hits);
    const unsigned scene=cancelled.load();
    Receipt r{};
    r.when=now;r.stroke=hit.stroke;r.victim=identity(i);
    r.standoff=g_mythStandoff.load()!=0;
    r.closing=hit.speed;
    r.sweep.contact=hit.at;
    if(r.capturePath(path,hit)) {
        if(target && !r.standoff && r.recorded && r.trace.tracked &&
           !r.trace.commonReach && !r.trace.motionOutlier &&
           r.evidence[0].b.poseNs==path.edges[path.hn-1].poseNs &&
           !r.evidence[0].a.limited && !r.evidence[0].b.limited)
            r.body.capture(hit,*target,melee::bodyOwnerId(i,generation),padding);
        snapshot(r,i,generation);
    }
    if(!r.rejection && r.extended && r.targets.count)part_view::prime();
    AcquireSRWLockExclusive(&lock);
    if(scene==cancelled.load())sample[i]=r;
    ReleaseSRWLockExclusive(&lock);
}
// Called before the native hit, after the same-actor perfect defense has
// been confirmed. Preserve pre-impact geometry even when the assisted
// counter has no contact or the stroke is too short for an ordinary cut.
static bool prepareCounter(int i,u32 generation,u64 pass,const float* contact,u64 at) {
    if(!enabled.load() || !pass || i<0 || i>=NR || regGen[i]!=generation ||
       !reg[i] || t_tick.load()!=GetCurrentThreadId() || clsOf(reg[i])!=14 || exclusion())return false;
    const unsigned scene=cancelled.load();
    const auto v=identity(i);
    if(!v.actor || !v.definition || !v.hero || v.actor==v.hero || (!regHostile[i] && attitude(reg[i],fp::heroPtr())!=2))return false;
    AcquireSRWLockShared(&lock);
    Receipt r=sample[i];
    ReleaseSRWLockShared(&lock);
    const bool measured=r.stroke==pass && !r.standoff && r.victim.same(v) &&
                        at>=r.when && at-r.when<=180;
    if(!measured || !r.accepts(v,pass,at) || !r.targets.count) {
        // Rebuild from THIS target before the callback. Never bless stale
        // pose history, mixed actors, or an old blood/visibility decision.
        const auto point=r.sweep.contact;
        r={};r.when=at;r.stroke=pass;r.victim=v;
        if(measured)r.sweep.contact=point;
        snapshot(r,i,generation);
    }
    // Missing visual data is not a reason to leave a verified zero-HP
    // counter wounded. Recheck the non-visual gates independently.
    if(!r.victim.same(identity(i)) || exclusion() ||
       (!regHostile[i] && attitude(reg[i],fp::heroPtr())!=2))return false;
    if(!measured && contact)r.sweep.contact={contact[0],contact[1],contact[2]};
    if(!measured && !contact){
        float origin[3]{};
        if(!rdF3(fp::heroPtr(),origin))r.rejection="no assisted origin";
        r.sweep.contact={origin[0],origin[1],origin[2]};
        r.assisted=true;
    }
    if(!death_fx::valid(r.sweep.contact))r.rejection="invalid counter contact";
    r.perfectCounter=true;
    if(r.extended)part_view::prime();
    AcquireSRWLockExclusive(&lock);
    const bool accepted=scene==cancelled.load();
    if(accepted)sample[i]=r;
    ReleaseSRWLockExclusive(&lock);
    return accepted;
}
static void landed(int i,u8* actor,u32 generation,u64 pass,const char* src,
                   bool other,float before,float after,bool thrust,bool prepared) {
    if(!enabled.load() || !pass || !death_fx::lethal(before,after) ||
       !src || (strcmp(src,"katana") && strcmp(src,"katana (perfect-parry counter)")) ||
       i<0 || i>=NR || !actor || t_tick.load()!=GetCurrentThreadId())return;
    consumeResets();
    const u64 at=GetTickCount64();
    AcquireSRWLockExclusive(&lock);
    Receipt r=sample[i];
    if(r.stroke==pass && r.victim.actor==Address(actor) && r.victim.generation==generation)sample[i]={};
    ReleaseSRWLockExclusive(&lock);
    const auto reject=[&](const char* why){outcome(i,generation,pass,why,r,{});};
    const bool counter=!strcmp(src,"katana (perfect-parry counter)");
    if(other || (thrust && !counter)){reject("non-cut action");return;}
    if(counter!=r.perfectCounter || counter!=prepared){reject("counter proof mismatch");return;}
    if(reg[i]!=actor || regGen[i]!=generation){reject("enemy changed");return;}
    if(r.stroke!=pass){reject("no matching pose");return;}
    if(r.rejection && !counter){reject(r.rejection);return;}
    if(r.standoff){reject("standoff contact reserved for native result");return;}
    if(const auto* why=exclusion()){reject(why);return;}
    const auto v=identity(i);
    if(!(counter?r.current(v,pass,at):r.accepts(v,pass,at))){reject("stale pose");return;}
    if(clsOf(actor)!=14){reject("not humanoid");return;}
    if(count>=5 || (!counter && (count>=4 || !budget.available(at)))){reject("effect budget");return;}
    for(int k=0;k<count;++k)if(pending[k].receipt.victim.same(v)){reject("duplicate");return;}
    death_fx::Match match{};
    if(!r.rejection) {
        r.lead(match);
        if(counter && !r.counterMatch(match,r.sweep.contact,!r.assisted))
            r.rejection="no perfect counter attachment";
    }
    pending[count++]={r,i,at,g_simTicks.load(),match};
    if(counter && count>1)std::swap(pending[0],pending[count-1]);
}
static void nativeDeath(u8* actor,u8* hero,u32 flags,u32 id,bool active,u64 ms) {
    if(!enabled.load() || !hero || actor==hero || !actor)return;
    if(!death_fx::standoffStrike(active,flags)) {
        logf("PART FX: native death %p id %u flags %08x excluded (%s)",(void*)actor,id,flags,
             active?"other standoff damage":"outside standoff");
        return;
    }
    const unsigned scene=cancelled.load();
    if(!mem.bloodOn(Address(g_base)+layout.preference)){
        logf("PART FX: standoff hit %u blood off at contact",id);return;
    }
    // Registration is performed by noteHit before the original receiver.
    // Outside the simulation thread use only the published slot identity,
    // then require the live weak handle AND generation in the drain.
    int slot=-1;u32 gen=0;
    if(t_tick.load()==GetCurrentThreadId()){
        slot=regIdx(actor);
        if(slot>=0)gen=regGen[slot];
    }else for(int i=0;i<NR;++i){
        const auto& entry=enemyLog[i];
        if(entry.actor.load()!=Address(actor))continue;
        const auto stamp=entry.generation.load();
        if(entry.actor.load()==Address(actor) && entry.generation.load()==stamp){
            slot=i;gen=stamp;break;
        }
    }
    const Victim victim{Address(actor),mem.pointer(Address(actor)+0x28),Address(hero),fp::rigEpoch.load(),gen};
    if(slot<0 || !victim.definition || !gen){
        logf("PART FX: standoff hit %u no stable actor identity",id);return;
    }
    const char* why=nullptr;
    AcquireSRWLockExclusive(&lock);
    const auto n=eventCount.load(std::memory_order_relaxed);
    if(scene!=cancelled.load())why="scene changed";
    else if(n>=4)why="queue full";
    else {
        events[n]={victim,ms,scene,id,slot};
        eventCount.store(n+1,std::memory_order_release);
    }
    ReleaseSRWLockExclusive(&lock);
    if(why)logf("PART FX: standoff hit %u %s",id,why);
}
static void acceptStandoff(const StandoffEvent& event) {
    const int i=event.slot;
    const auto v=event.victim;
    const u64 ms=GetTickCount64();
    Receipt r{};
    r.victim=v;r.when=event.at;r.stroke=event.id?event.id:event.at;
    r.standoff=true;r.route="standoff-native";
    const auto reject=[&](const char* why){outcome(i,v.generation,r.stroke,why,r,{});};
    if(event.scene!=consumed || event.scene!=cancelled.load() || ms<event.at || ms-event.at>180 ||
       !v.same(identity(i))){reject("stale standoff");return;}
    if(const char* why=exclusion(true)){reject(why);return;}
    if(clsOf(reg[i])!=14 || !hasHandleHit(reg[i])){reject("actor class");return;}
    if(!budget.available(ms)||count>=4){reject("effect budget");return;}
    for(int k=0;k<count;++k)if(pending[k].receipt.victim.same(v)){reject("duplicate");return;}
    AcquireSRWLockExclusive(&lock);
    Receipt observed=sample[i];
    if(observed.standoff && observed.victim.same(v))sample[i]={};
    ReleaseSRWLockExclusive(&lock);
    death_fx::Match match{};
    if(observed.standoff && observed.accepts(v,observed.stroke,event.at) && observed.targets.count){
        r=observed;
        if(r.lead(match) || r.finishEvidence(match))r.route="standoff-contact";
    }
    if(match.part==death_fx::Part::None) {
        r.route="standoff-native";
        if(!r.targets.count)snapshot(r,i,v.generation);
        if(r.rejection){reject(r.rejection);return;}
        float origin[3]{};
        if(!rdF3(fp::heroPtr(),origin) ||
           !death_fx::authoredContact(r.targets,{origin[0],origin[1],origin[2]},match)){
            reject("no standoff attachment");return;
        }
    }
    if(r.extended)part_view::prime();
    pending[count++]={r,i,event.at,g_simTicks.load(),match};
}
static void receiveStandoffs() {
    if(!eventCount.load(std::memory_order_acquire))return;
    StandoffEvent batch[4]{};
    AcquireSRWLockExclusive(&lock);
    const auto n=eventCount.exchange(0);
    for(unsigned i=0;i<n;++i)batch[i]=events[i];
    ReleaseSRWLockExclusive(&lock);
    for(unsigned i=0;i<n;++i)acceptStandoff(batch[i]);
}
struct Context { Presentation* fx; const death_fx::Match* chosen; };
static int emit(void *p) {
    Context& state=*static_cast<Context*>(p);
    return state.fx->apply(*state.chosen,false);
}
static int cleanup(void *p) {
    static_cast<Presentation*>(p)->rollback();
    return 0;
}
static void clear() {
    AcquireSRWLockExclusive(&lock);
    cancelled.fetch_add(1);
    eventCount.store(0);
    for(auto& r:sample)r.stroke=0;
    ReleaseSRWLockExclusive(&lock);
    part_view::reset();
}
static int paintOnly(void* context) {
    static_cast<Presentation*>(context)->blood();
    return 0;
}
// Capture only after the low-pose probe has measured a real contact.
// The visual never authorizes a hit or occupies a fragment queue slot.
static death_fx::WoundMark woundMark(int i,const melee::Hit& hit,const melee::Core& probe,float limit) {
    if(!woundReady || g_playFlat || g_flatRender.load() || g_cfg.xr!=4 ||
       !mem.bloodOn(Address(g_base)+layout.preference))return {};
    const unsigned scene=cancelled.load();
    const auto v=identity(i);
    if(!v.actor || !v.definition)return {};
    const Address model=Address(fp::modelOf(reg[i]));
    if(!model)return {};
    death_fx::Rig rig{};
    const Address bound=part_view::effectiveDefinition(mem,model);
    if(!(bound && rig.load(mem,bound,model)) && !rig.load(mem,v.definition,model))return {};
    melee::V3 motion{};
    const int k=probe.hn-1;
    if(k>0 && probe.hbOk[k] && probe.hbOk[k-1] &&
       probe.edges[k].source==probe.edges[k-1].source){
        // A wrist turn has a different velocity at the guard and tip.
        // Use the struck blade section, excluding locomotion.
        const auto& a=probe.edges[k-1];
        const auto& b=probe.edges[k];
        const auto axis=melee::sub(b.tip,b.guard);
        const float size=melee::dot(axis,axis);
        if(size>1.f){
            const auto delta=melee::sub(hit.at,b.guard);
            const float t=fminf(1.f,fmaxf(0.f,melee::dot(delta,axis)/size));
            motion=melee::sub(melee::sub(death_fx::along(b.guard,b.tip,t),death_fx::along(a.guard,a.tip,t)),
                              melee::sub(probe.hb[k],probe.hb[k-1]));
        }
    }
    auto mark=death_fx::WoundMark::locate(mem,rig,hit.at,motion,limit);
    mark.victim=v;mark.model=model;mark.scene=scene;
    return mark;
}
struct WoundCall { Presentation* fx; const death_fx::WoundMark* mark; };
static int paintWound(void* context) {
    auto& call=*static_cast<WoundCall*>(context);
    call.fx->woundBlood(*call.mark);
    return 0;
}
static void showWound(int i,const death_fx::WoundMark& mark) {
    if(!woundReady || g_playFlat || g_flatRender.load() || g_cfg.xr!=4)return;
    const auto v=identity(i);
    if(!mark.site || !v.actor || !mark.current(v,Address(fp::modelOf(reg[i])),cancelled.load())){
        logf("CRAWL: E%03d blood skipped, preference %d, %s",i+1,bloodNow(),
             mark.site?"owner changed":"no contact site");
        return;
    }
    const auto api=death_fx::Calls::bind(Address(g_base),layout);
    Presentation fx{mem,api,layout,Address(g_base),v.actor,v.definition,mark.model,spray,paint};
    WoundCall call{&fx,&mark};
    if(gotvr_fragment_call(paintWound,&call)<0)woundReady=false;
    // Native callbacks may release the actor or change the scene. The
    // world burst owns no game pointers and never invokes another hit.
    u64 burst=0;
    if(!fx.authorSpray && fx.woundLocated && woundReady && !g_playFlat && !g_flatRender.load() && g_cfg.xr==4 &&
       v.same(identity(i)) && mark.current(v,Address(fp::modelOf(reg[i])),cancelled.load()) &&
       fx.eligible())burst=fp::publishCombatBlood(fx.woundPoint,fx.woundAway,false);
    logf("CRAWL: E%03d.%u blood %d joint %d spray %d paint %d bound %d channel %d actor stamp %d world burst %llu%s anim %016llx cleanup %d active %d",
         i+1,v.generation,bloodNow(),mark.index,int(fx.emitted),int(fx.painted),int(fx.sprayBound),
         int(fx.sprayChannel),int(fx.actorStampQueued),(unsigned long long)burst,woundReady?"":" native call disabled",
         (unsigned long long)fx.sprayEvent,int(fx.sprayCleanup),int(fx.authorSpray));
}
static int paintChild(void* context) {
    static_cast<Presentation*>(context)->paintPiece();
    return 0;
}
static int extraSpray(void* context){
    auto& fx=*static_cast<Presentation*>(context);
    fx.afterSpray(fx.firstEmitter);
    return 0;
}
static bool cutRumbleOn(){
    unsigned active=0;
    return S && rumble>0 && rumbleMs>0 &&
           gvRead(&S->inSeq,[&]{active=S->inActive;}) && active;
}
static void accent(const Victim& v,int slot,u64 pass,Address model,death_fx::Part part,
                   Address emitter,bool standoff){
    if(!pass || !allowed(standoff) || !v.same(identity(slot)) || consumed!=cancelled.load())return;
    const u64 now=GetTickCount64();
    for(unsigned j=0;j<nAccents;++j)
        if(accents[j].victim.same(v) && accents[j].pass==pass)return;
    if(nAccents>=4)return;
    auto& x=accents[nAccents++];
    x={v,pass,now,model,emitter,slot,part,standoff};
    if(cutRumbleOn()){
        // Physical contact often has a full-strength 140-280 ms hold.
        // Use that impact as the lead. Extending it blurs the two beats.
        const float gain=fminf(1.f,1.16f*rumble);
        x.hands=swd::swingStab(0)?3u:2u;
        u64 lead=0;
        for(int h=1;h>=0;--h)if(x.hands&(1u<<h)){
            const auto t=vrin::nowMs();
            if(vrin::holdUntil[h]<=t){
                const u32 cap=h?62u:48u;
                const u32 ms=u32(rumbleMs)<cap?u32(rumbleMs):cap;
                vrin::pulseHeld(h,h?gain:.84f*gain,ms,nullptr,true);
            }
            x.seq[h]=S->hapPulseSeq[h];
            const auto until=vrin::holdUntil[h];
            if(until>t && until-t>lead)lead=until-t;
        }
        // Synchronize both motors after the longer hold, in game time.
        // The gap also allows a pad poll and an XR frame to release it.
        if(lead<=Accent::maxLead)x.tapAt=now+lead+Accent::gap;
        else x.hands=0;
    }
}
static bool cutHandAvailable(const Accent& x,int h,float gain){
    const auto t=vrin::nowMs(),until=vrin::holdUntil[h];
    // An intervening weapon brush, heartbeat or scrape can use the same
    // mailbox during the gap. Only let a weaker, short, unconfirmed cue
    // yield. Keep confirmed hits and stronger or longer requests in control.
    auto& stamp=S->pulseClock[h];
    u32 flags=0,ms=0;
    float level=0.f;
    long seq=0;
    if(!gvRead(&stamp.sequence,[&]{
        flags=u32(stamp.sequence);
        seq=S->hapPulseSeq[h];ms=S->hapPulseMs[h];level=S->hapPulseAmp[h];
    }))return false;
    if(seq==x.seq[h])return until<=t;
    if((flags&0x40000000u) || !ms || ms>70 ||
       !(level>0.f && level<=.70f && level<gain))return false;
    return until<=t || (until-t<=70 && vrin::holdAmp[h]<=.70f && vrin::holdAmp[h]<gain);
}
static void cutTap(const Accent& x){
    // Reject a late simulation frame. For a fresh tap the XR host already
    // deducts transport time. Let it play the full second impact.
    const auto now=GetTickCount64();
    if(now<x.tapAt || now-x.tapAt>Accent::tolerance || consumed!=cancelled.load() ||
       !x.victim.same(identity(x.slot)) || !allowed(x.standoff))return;
    auto* model=fp::modelOf(reg[x.slot]);
    if(Address(model?model:reg[x.slot])!=x.model)return;
    const float gain=fminf(1.f,1.3f*rumble);
    // Scale down for shorter configured hits. Cap the second beat even
    // when a long duration is selected for normal combat.
    const u32 span=rumbleMs<70?u32(rumbleMs):70u;
    u32 sent[2]{};
    for(int h=1;h>=0;--h){
        const float level=h?gain:.94f*gain;
        if(!(x.hands&(1u<<h)) || !cutHandAvailable(x,h,level))continue;
        const u32 duration=(span*(h?90u:80u)+35u)/70u;
        bool published=false;
        vrin::pulseHeld(h,level,duration,&published,true);
        if(published)sent[h]=duration;
    }
    logf("PART HAPTIC: E%03u.%u stroke %llu +%llu ms, hands %u, right %u ms request %ld, left %u ms request %ld",
         unsigned(x.slot+1),x.victim.generation,(unsigned long long)x.pass,
         (unsigned long long)(now-x.at),x.hands,sent[1],sent[1]?(long)S->hapPulseSeq[1]:0L,
         sent[0],sent[0]?(long)S->hapPulseSeq[0]:0L);
}
static void pollAccent(){
    if(!nAccents)return;
    const u64 now=GetTickCount64();
    for(unsigned i=0;i<nAccents;){
        auto& x=accents[i];
        if(now<x.at || now-x.at>Accent::maxLead+Accent::gap+Accent::tolerance || consumed!=cancelled.load() ||
           !allowed(x.standoff) || !x.victim.same(identity(x.slot))){
            x=accents[--nAccents];continue;
        }
        const u64 age=now-x.at;
        // An effect call may itself destroy or replace its actor. All
        // references are revalidated immediately before the follow-up.
        if(!x.burst && age>=62){
            x.burst=true;
            if(age<=117 && x.emitter && spray){
                auto* model=fp::modelOf(reg[x.slot]);
                if(Address(model?model:reg[x.slot])!=x.model){
                    x=accents[--nAccents];continue;
                }
                const auto api=death_fx::Calls::bind(Address(g_base),layout);
                Presentation fx{mem,api,layout,Address(g_base),x.victim.actor,x.victim.definition,x.model,true,false};
                fx.hit.part=x.part;fx.jointKey=death_fx::jointName(x.part);fx.firstEmitter=x.emitter;
                static bool supported=true;
                if(supported && gotvr_fragment_call(extraSpray,&fx)<0)supported=false;
                logf("PART FX: E%03u.%u stroke %llu follow-up spray %d, +%llu ms, hands %u, bound %d channel %d anim %016llx cleanup %d active %d",
                     unsigned(x.slot+1),x.victim.generation,(unsigned long long)x.pass,
                     int(fx.emitted),(unsigned long long)age,x.hands,int(fx.sprayBound),int(fx.sprayChannel),
                     (unsigned long long)fx.sprayEvent,int(fx.sprayCleanup),int(fx.authorSpray));
            }
        }
        if(x.hands && !cutRumbleOn())x.hands=0;
        if((x.hands&1u) && !swd::swingStab(0))x.hands&=~1u;
        if(x.hands && now>=x.tapAt){
            cutTap(x);
            x.hands=0;
        }
        if(!x.hands && x.burst){x=accents[--nAccents];continue;}
        ++i;
    }
}
static void advance() {
    if(!part_view::pendingViews.load(std::memory_order_relaxed))return;
    if(!enabled.load()||g_playFlat||g_cfg.xr!=4||g_flatRender.load()||
       !mem.bloodOn(Address(g_base)+layout.preference)){part_view::reset();return;}
    const auto ms=GetTickCount64();
    const int now=mem.number(Address(g_base)+layout.clock);
    for(unsigned i=0;i<part_view::maxActors;++i){
        const auto task=part_view::lookup(i);
        if(!task)continue;
        auto& job=*task;
        const auto& mark=job.marker;
        const auto& v=mark.victim;
        const auto state=job.state.load(std::memory_order_acquire);
        // The mod's weak actor slot is cleared on destruction. Do not let
        // a recycled model inherit a previous occupant's presentation.
        if(!v.same(identity(mark.slot))||!job.live(mem)||now<mark.clock||
           (state!=part_view::Job::Published&&ms-job.created>2000)){
            if(!job.reported)logf("PART FX: E%03u.%u stroke %llu mesh cancelled before confirmation | state %u age %llu blood %d owner %d live %d clock %d",
                unsigned(mark.slot+1),v.generation,(unsigned long long)job.stroke,unsigned(state),
                (unsigned long long)(ms-job.created),bloodNow(),int(v.same(identity(mark.slot))),int(job.live(mem)),now);
            part_view::release(i,task);continue;
        }
        if(state==part_view::Job::Failed) {
            logf("PART FX: %s part %d unavailable (%s), examined %u unsupported %u, native body preserved",
                 job.family->label,int(mark.part),job.failure,job.data.read,job.data.unsupported);
            part_view::release(i,task);continue;
        }
        if(state==part_view::Job::Published){
            if(!job.accented && job.firstDrawMs.load()!=part_view::invalid){
                job.accented=true;
                if(ms>=job.shown && ms-job.shown<=160 && ms-job.created<=320){
                    // Emit only after this piece has actually drawn, from
                    // the same refreshed joint pivot as its first palette.
                    death_fx::CutSpray cut{};
                    const auto pivot=job.snap.frozen.flight.anchor;
                    const auto distal=death_fx::len(death_fx::sub(mark.bend,mark.at))>1.f?mark.bend:mark.tip;
                    if(!job.authorSpray && allowed(job.standoff) && consumed==cancelled.load() && !job.cancelled.load() &&
                       cut.make(pivot,mark.direction,distal)){
                        const u64 id=fp::publishCombatBlood(cut.start,cut.away,true);
                        logf("PART FX: E%03u.%u stroke %llu mesh burst %llu, first draw %u ms",
                             unsigned(mark.slot+1),v.generation,(unsigned long long)job.stroke,
                             (unsigned long long)id,unsigned(job.firstDrawMs.load()));
                    }
                    accent(v,mark.slot,job.stroke,mark.model,mark.part,job.seamEmitter,job.standoff);
                }
            }
            if(!job.reported&&ms-job.shown>=1250){
                job.reported=true;
                logf("PART FX: %s part %d bound %u drawn %u rejected %u last %u first draw %d ms",
                     job.family->label,int(mark.part),job.binds.load(),job.draws.load(),
                     job.miss.load(),job.lastReason.load(),int(job.firstDrawMs.load()));
            }
            continue;
        }
        if(state!=part_view::Job::Prepared)continue;
        if(!allowed(job.standoff)){part_view::release(i,task);continue;}
        // A renderer can briefly be between palettes while switching to
        // ragdoll. Keep the whole original visible until the pose is valid.
        // Snapshot fixed, recently observed world geometry once. This
        // optional visual path never invokes a game physics query.
        part_view::Landing patch;
        {
            auto& world=contact_control::service;
            auto shot=world.effectSnapshot(v.hero,uintptr_t(fp::node),
                                           g_cfg.unitsPerM,contact_control::nowNs());
            if(shot.scene){
                part_view::landingGeometry(patch,mark,shot);
                if(!world.valid(shot,shot.request))patch.count=0;
            }
        }
        const bool refreshed=job.refresh(mem,patch.count?&patch:nullptr);
        if(!refreshed && !job.poseRetryUntil)job.poseRetryUntil=ms+75;
        if(!refreshed && ms<job.poseRetryUntil)continue;
        if(!refreshed || !part_view::publish(i,task,now)){
            logf("PART FX: E%03u.%u stroke %llu scene or pose changed before display",
                unsigned(mark.slot+1),v.generation,(unsigned long long)job.stroke);
            part_view::release(i,task);continue;
        }
        const auto api=death_fx::Calls::bind(Address(g_base),layout);
        Presentation fx{mem,api,layout,Address(g_base),v.actor,v.definition,mark.model,spray,paint};
        fx.hit=job.match;fx.jointKey=death_fx::jointName(mark.part);
        if(gotvr_fragment_call(paintOnly,&fx)<0){spray=paint=false;}
        if(fx.emitted)job.seamEmitter=fx.firstEmitter;
        job.authorSpray=fx.authorSpray;
        logf("PART FX: %s part %d prepared %u of %u surfaces, %u capped, %u unsupported, %llu ms, spray %d paint %d terrain %u/%u, bound %d channel %d actor stamp %d anim %016llx cleanup %d active %d",
             job.family->label,int(mark.part),unsigned(job.data.sections.size()),job.data.read,job.data.sealed,
             job.data.unsupported,(unsigned long long)(ms-job.created),int(fx.emitted),int(fx.painted),
            patch.count,job.snap.frozen.flight.contacts,
            int(fx.sprayBound),int(fx.sprayChannel),int(fx.actorStampQueued),
            (unsigned long long)fx.sprayEvent,int(fx.sprayCleanup),int(fx.authorSpray));
    }
}
static int make(Pending& p) {
    auto* const enemy=reg[p.index];
    u8* model=fp::modelOf(enemy);
    if(!model)model=enemy;
    const auto& v=p.receipt.victim;
    const auto api=death_fx::Calls::bind((Address)g_base,layout);
    Presentation fx{mem,api,layout,(Address)g_base,v.actor,v.definition,(Address)model,spray,paint};
    Context call{&fx,&p.match};
    int result=death_fx::nativePart(p.match.part)?gotvr_fragment_call(emit,&call):Presentation::NoPiece;
    // Native models with authored pieces keep their original ragdoll.
    // Never retry a partially spawned or modified body with a second system.
    const char* why=result<0?"native exception":result==Presentation::Rejected?"native rollback":
        result==Presentation::Shown?"native shown":result==Presentation::SpawnFailed?"native spawn":"no drawable model";
    if((result==Presentation::NoPiece||result==Presentation::Unavailable||
        (result==Presentation::SpawnFailed && !fx.spawned))&&
       !fx.piece&&!fx.spawned&&!fx.committed&&part_view::installed.load()){
        if(part_view::queue(mem,Address(model),p.index,v,p.match,p.receipt.stroke,why,p.receipt.standoff)){
            outcome(p.index,v.generation,p.receipt.stroke,"mesh queued",p.receipt,p.match,3);
            budget.used(GetTickCount64());
            return Presentation::Shown;
        }
        fx.hit=p.match;
    }
    if(!fx.committed && fx.piece && gotvr_fragment_call(cleanup,&fx)<0)result=-1;
    if(fx.spawned)budget.used(GetTickCount64());
    u64 burst=0;
    if(result==Presentation::Shown && fx.committed){
        // Cosmetic failures cannot roll back a committed piece or repeat
        // the spawn. The two renderers have separate blood resources.
        if(gotvr_fragment_call(paintOnly,&fx)<0)spray=paint=false;
        if(piecePaint && gotvr_fragment_call(paintChild,&fx)<0)piecePaint=false;
        if(!fx.authorSpray && fx.cutLocated && consumed==cancelled.load() && v.same(identity(p.index)) &&
           fx.eligible() && allowed(p.receipt.standoff))
            burst=fp::publishCombatBlood(fx.cut.start,fx.cut.away,true);
        accent(v,p.index,p.receipt.stroke,Address(model),p.match.part,
               fx.emitted?fx.firstEmitter:0,p.receipt.standoff);
    }
    if(result<0) {
        enabled.store(false);
        logf("PART FX: native effect unavailable (%d), disabled for session",result);
    }
    outcome(p.index,v.generation,p.receipt.stroke,why,p.receipt,p.match,3);
    if(fx.spawned || result<0)
        logf("PART FX: native stroke %llu result %d committed %d spray %d paint %d child %d queued %d, bound %d channel %d actor stamp %d burst %llu anim %016llx cleanup %d active %d",
             (unsigned long long)p.receipt.stroke,result,int(fx.committed),int(fx.emitted),int(fx.painted),int(fx.piecePainted),int(fx.stampQueued),
             int(fx.sprayBound),int(fx.sprayChannel),int(fx.actorStampQueued),(unsigned long long)burst,
             (unsigned long long)fx.sprayEvent,int(fx.sprayCleanup),int(fx.authorSpray));
    return result;
}
// Attempt at most one visible change per simulation tick. Require both
// the original damage receipt and an independently confirmed terminal state.
static void drain(const melee::Core& path,u64 pass) {
    if(t_tick.load()!=GetCurrentThreadId())return;
    activity_sample::Measure timer(part_view::timing::simulation);
    fp::maintainCombatBlood();
    consumeResets();
    // A first hit can already be lethal. Give the directory worker the
    // time between drawing the blade and reaching an enemy as well.
    receiveStandoffs();
    const bool inStandoff=g_mythStandoff.load()!=0;
    if(enabled.load(std::memory_order_relaxed) && (fp::gameDrawn.load() || inStandoff) &&
       part_view::needsPrime() && allowed(inStandoff))part_view::prime();
    pollAccent();
    advance();
    if(!count)return;
    const u64 ms=GetTickCount64();
    const u64 tick=g_simTicks.load();
    for(int k=0;k<count;) {
        Pending& p=pending[k];
        auto& r=p.receipt;
        const auto drop=[&](){pending[k]=pending[--count];};
        const auto reject=[&](const char* reason,int state=-1) {
            outcome(p.index,r.victim.generation,r.stroke,reason,r,p.match,state);
            drop();
        };
        const auto why=exclusion(r.standoff);
        if(why || (!r.perfectCounter && !budget.available(ms))){reject(why?why:"effect budget");continue;}
        const Victim v=identity(p.index);
        if(!r.victim.same(v) || tick<p.frame){reject("enemy or scene changed");continue;}
        int state=mem.number(v.actor+0x3dfc);
        auto action=death_fx::decide(r.victim,v,p.confirmed,ms,
            mem.get<float>(v.actor+0x1974,1),state,r.perfectCounter && !r.standoff);
        if(action==death_fx::Decision::FinishCounter) {
            // Only state 2 with exactly zero HP on this verified counter.
            // A native delivery can release the actor or switch scenes.
            // Never run a second time if the state change is delayed.
            if(!p.finishSent) {
                if(consumed!=cancelled.load()){consumeResets();return;}
                p.finishSent=true;
                const int result=wounded_contact::finishCounter(p.index,v.generation,
                    reinterpret_cast<u8*>(v.actor),reinterpret_cast<u8*>(v.hero),v.epoch,r.stroke);
                logf("PART FX: E%03u.%u perfect counter stroke %llu wounded -> %d (3 dead, -1 released, -2 unavailable)",
                    unsigned(p.index+1),unsigned(v.generation),(unsigned long long)r.stroke,result);
                if(consumed!=cancelled.load()){consumeResets();return;}
                if(result<0 || !v.same(identity(p.index)) || !allowed()){
                    reject("counter finish unavailable or actor changed");continue;
                }
                state=mem.number(v.actor+0x3dfc);
                action=death_fx::decide(r.victim,v,p.confirmed,GetTickCount64(),
                    mem.get<float>(v.actor+0x1974,1),state,true);
            }
            if(action==death_fx::Decision::FinishCounter){++k;continue;}
        }
        if(action==death_fx::Decision::Reject){reject(state==2?"wounded":"unconfirmed death",state);continue;}
        if(r.perfectCounter && action==death_fx::Decision::Wait){++k;continue;}
        if(r.rejection){reject(r.rejection,state);continue;}
        // If follow-through ends, only use evidence already recorded on
        // this kill. Never sample a later swing or bypass death validation.
        if(p.match.part==death_fx::Part::None && !r.follow(path,pass,ms,p.match) &&
           !r.finishEvidence(p.match)){
            reject(!r.segments && !r.impact.seconds?"no measured motion":p.match.closest>=1e6f?"no usable spans":
                   p.match.bestCross==0?"outside region":p.match.bestAngle==0?"not transverse":"angle",state);
            continue;
        }
        if(action!=death_fx::Decision::Wait)r.settled(p.match);
        if(action==death_fx::Decision::Wait || p.match.part==death_fx::Part::None){++k;continue;}
        if(clsOf(reg[p.index])!=14 || !hasHandleHit(reg[p.index])){reject("actor class",state);continue;}
        if(consumed!=cancelled.load()){consumeResets();return;}
        const int status=make(p);
        drop();
        if(status<0){count=0;return;}
        if(status>=Presentation::SpawnFailed)return;
    }
}
} // namespace fragments

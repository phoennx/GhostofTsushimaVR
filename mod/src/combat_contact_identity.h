#pragma once
#include <cstdint>

namespace combat_contact {
using Time = std::uint64_t;

// Turning the stick rotates world poses. It cannot change the tracked tip
// relative to the headset. Keep that local history alive while circling an
// opponent, but don't turn this into permission for an assisted step or
// an untargeted attack. Snap turns and draws still suppress recognition.
struct SwingGate {
    bool observe, assist;
    bool localOnly() const { return observe && !assist; }
};
inline SwingGate swingGate(Time now, Time draw, Time turn, bool smooth, bool adultTracked) {
    const bool drawn=now>=draw && now-draw>=600;
    const bool steady=now>=turn && now-turn>=350;
    return {drawn && (steady || (smooth && adultTracked)), drawn && steady};
}

// The detector may revise a motion onset while it gathers enough travel to
// recognize a swing. Keep the physical contact identity through that revision.
struct BladePass {
    Time id=0, quietFrom=0;
    std::uint32_t turns=0;
    bool rearmed=false, recognizedPass=false;
    // The contact solver keeps id through rest to prevent duplicate damage.
    // Only an actively tracked stroke can take ownership of a new parry.
    Time movingId(Time motionAt,bool recognized) const {
        return !rearmed && (motionAt || recognized) ? id : 0;
    }
    Time sample(Time now,Time motionAt,Time recognizedAt,bool recognized,bool armed,
                bool slow,std::uint32_t directionChanges,Time rearmMs) {
        const bool reversed=turns!=directionChanges;
        turns=directionChanges;
        if (!motionAt) {
            if (!quietFrom || now<quietFrom) quietFrom=now;
            if (armed && slow && (recognizedPass || now-quietFrom>=rearmMs)) rearmed=true;
        } else {
            quietFrom=0;
        }
        const Time onset=motionAt ? motionAt : (recognized ? recognizedAt : 0);
        if (onset && (!id || reversed || rearmed)) {
            id=onset;
            rearmed=false;
            recognizedPass=false;
        }
        if (recognized) recognizedPass=true;
        return id;
    }
};

// Contact may precede recognition. An overlapping recognition cannot start a
// second attack animation or move Jin, even if it selects a different enemy.
struct ContactMotion {
    Time stroke=0, at=0;
    const void *enemy=nullptr;
    std::uint32_t generation=0;
    Time scene=0;
    void touch(Time blade,Time when,const void *target=nullptr,std::uint32_t gen=0,Time epoch=0) {
        stroke=blade; at=when; enemy=target; generation=gen; scene=epoch;
    }
    bool otherTarget(const void *target,std::uint32_t gen,Time epoch,Time now,Time window) const {
        return enemy && scene==epoch && now>=at && now-at<window &&
               (enemy!=target || generation!=gen);
    }
    bool overlaps(Time blade,Time began,Time now,Time rearm) const {
        if (!at || now<at) return false;
        return (blade && blade==stroke) || (began && began<=at) || now-at<rearm;
    }
};
inline bool stickAfterParry(Time stick,Time parry,Time now) {
    return parry && stick>parry && now>=stick && now-stick<300;
}
inline bool advancingGrip(float forward,float travelSquared) {
    return forward>=6.f && forward*forward>=0.0625f*travelSquared;
}
inline bool freshCounter(Time began,Time recognized,Time parry,Time now,Time protectedMs) {
    return parry && began>parry && recognized>=began && now>=recognized &&
        now-recognized<400 && now>=parry && now-parry>=protectedMs;
}
// The physical blade, its assist and delayed guard decisions all use the
// original stroke. A different character has its own receipt, even in one tick.
struct StrokeReceipts {
    std::uint32_t generation = 0;
    Time settled[32]{}, delivering[8]{};
    unsigned next = 0;
    bool contains(std::uint32_t gen, Time stroke) const {
        if (!stroke || gen != generation) return false;
        for (Time previous : settled) if (previous == stroke) return true;
        return false;
    }
    bool claimed(std::uint32_t gen, Time stroke) const {
        if (!stroke || generation!=gen) return false;
        if (contains(gen,stroke)) return true;
        for (Time active : delivering) if (active==stroke) return true;
        return false;
    }
    bool begin(std::uint32_t gen, Time stroke) {
        if (!stroke || claimed(gen,stroke)) return false;
        if (generation!=gen) { *this={}; generation=gen; }
        for (auto &active : delivering) if (!active) { active=stroke; return true; }
        return false;
    }
    void finish(std::uint32_t gen, Time stroke, bool accepted) {
        if (!stroke || generation!=gen) return;
        for (auto &active : delivering) if (active==stroke) {
            active=0;
            if (accepted) settle(gen,stroke);
            return;
        }
    }
    // Recognition can follow a contact on the way into a reversal. A later
    // helper must not start another action for an already settled blade pass.
    bool overlapsGuard(std::uint32_t gen, Time requested, Time prior,
                       Time contactAt, Time now, bool needsExit,
                       Time rearmMs, Time cooldownMs) const {
        if (!requested || !contactAt || now < contactAt || !contains(gen, prior)) return false;
        const Time age = now - contactAt;
        return requested == prior || requested <= contactAt || age < rearmMs ||
               (needsExit && age < cooldownMs);
    }
    void settle(std::uint32_t gen, Time stroke) {
        if (!stroke || contains(gen, stroke)) return;
        if (generation != gen) { *this = {}; generation = gen; }
        settled[next++ % 32] = stroke;
    }
};

// One native question per outstanding block on a character. A new scene,
 // character generation or earned opening has its own answer.
struct GuardRequest {
    const void *actor=nullptr;
    Time scene=0, due=0, stroke=0, sent=0;
    std::uint32_t generation=0;
    bool pending(const void *enemy,std::uint32_t gen,Time epoch,Time owed,Time swing,
                 Time now,Time window) const {
        if (enemy!=actor || gen!=generation || epoch!=scene || !sent || now<sent) return false;
        return (swing && swing==stroke) || (owed && owed==due && now-sent<window);
    }
    static bool beforeNextHit(Time now,Time hit,Time cooldown,Time pressDuration) {
        if (!hit || now<hit || now-hit>=cooldown) return false;
        return pressDuration < cooldown-(now-hit);
    }
};

struct Reaction { int type, outcome; };
inline bool allowsHelperOutcome(int outcome,bool defenseOnly) {
    // Deflection, bind, dodge, block and reversal remain native choices.
    return defenseOnly ? outcome>=5 && outcome<=11 : outcome!=2;
}
// Preserve every real block/dodge and the game's ordering. Only the fallback
// used for a rejected Kill prefers the target's supported Block or Damage.
inline int nonlethalReactions(const Reaction *source,int count,bool guard,Reaction *out,bool defenseOnly=false) {
    int used=0, preferred=-1;
    for(int i=0;i<count;++i) {
        if(!allowsHelperOutcome(source[i].outcome,defenseOnly))continue;
        out[used]=source[i];
        if(preferred<0 && source[i].outcome==(guard?9:0))preferred=used;
        ++used;
    }
    if(preferred>0) {
        const Reaction first=out[preferred];
        for(int i=preferred;i>0;--i)out[i]=out[i-1];
        out[0]=first;
    }
    return used;
}

// Some native queries precede the first wind-up callback. A reused actor
// address, authored move or timing window alone cannot identify a receipt.
struct AttackOwner {
    const void *component=nullptr;
    Time scene=0,occurrence=0;
    std::uint32_t world=0,generation=0,instance=0;
    bool accepts(const AttackOwner& next)const{
        return component==next.component && scene==next.scene && world==next.world &&
               generation==next.generation && instance==next.instance &&
               (!occurrence || occurrence==next.occurrence);
    }
};
struct EnemyAttack {
    const void *actor = nullptr;
    Time attack = 0, first = 0, last = 0, windup = 0, plain = 0;
    Time nativeBlock = 0, nativeParry = 0, nativePerfect = 0, learned = 0;
    bool nextWindup = false;
    // plain is the first 10, while the contact record keeps the highest
    // proposal. Neither identifies what this attack was offered most recently.
    Time latestPlain = 0;
    AttackOwner owner{};
    // These times describe this native attack only. A crossing may veto
    // damage in a short ambiguous pass, but it cannot grant a defense.
    Time lastDefense=0, crossAt=0, crossPass=0;
    void crossed(Time now,Time pass) {
        if(!pass || !activeAt(now) || last>now || now-last>65 || learned ||
           nativeBlock || nativePerfect || nativeParry)return;
        if(crossPass && crossAt && latestCrossAt && latestCrossAt<=now &&
           now-latestCrossAt<=150 && (latestCrossAt!=now || crossPass!=pass)){
            priorCrossings[insert]={crossPass,latestCrossAt};
            insert=(insert+1)%historySize;
        }
        if(crossPass!=pass || !crossAt || now<crossAt || now-crossAt>63)
            crossAt=now;
        crossPass=pass;
        latestCrossAt=now;
    }
    // A moving defense and the resulting body sweep can straddle both
    // the attacker's phase callback and our swing recognizer. Bind the
    // controller pass at the actual intercept. A held answer must never
    // claim a later stroke. Only compare pass IDs, never subtract a QPC
    // value from a GetTickCount64 timestamp.
    Time defensePass=0, interceptedAt=0;
    Time laterPass=0,laterAt=0;
    // Keep the original first sample for the earlier contact gates.
    // A delayed delivery can see a newer crossing, even a new stroke.
    // Preserve actual samples, never interpolate across the touch. One
    // adult scan per 16 ms, max queued lifetime 150 ms (10 samples).
    Time latestCrossAt=0;
    static constexpr unsigned historySize=9;
    struct Crossing { Time pass=0, at=0; };
    Crossing priorCrossings[historySize]{};
    unsigned insert=0;
    // Keep the live caller of the most recent query separate from
    // the release 0.4 clock. Only the short outgoing lift reads it.
    AttackOwner liftOwner{};
    // This is only an offer. It can identify a later receipt only with
    // a separate physical weapon crossing on this attack and pass.
    Time liftOfferPass=0;
    bool matchesIntercept(Time stroke,Time touched,Time leadMs) const {
        if(!stroke || !interceptedAt || !activeAt(touched) || nativeBlock || nativeParry ||
           nativePerfect || learned || lastDefense>touched || touched-lastDefense>63)return false;
        if(stroke==defensePass)
            return first<=interceptedAt && interceptedAt<=touched &&
                touched-interceptedAt<=leadMs && lastDefense>=interceptedAt;
        // Repeated polls can keep an old offer alive after its motion
        // expired. A second pass needs both a new measured intercept and
        // this very weapon crossing, in either callback order.
        return stroke==laterPass && stroke==crossPass && laterAt>interceptedAt &&
               laterAt-interceptedAt>leadMs && laterAt<=touched && touched-laterAt<=leadMs &&
               crossAt>=first && crossAt<=touched && touched-crossAt<=63 &&
               lastDefense>=laterAt;
    }
    void offer(int outcome,Time when,Time defendingPass=0) {
        if(!activeAt(when)) return;
        const bool expired=lastDefense && when>=lastDefense && when-lastDefense>150;
        if(outcome==9 || outcome==10 || outcome==11)lastDefense=when;
        // A moving intercept may legally have only a block candidate.
        // A stationary hold never supplies a pass. It cannot veto a fresh swing.
        if((outcome==9 || outcome==10 || outcome==11) && defendingPass && !nativeBlock && !nativeParry &&
           !nativePerfect && !learned) {
            if(!defensePass || (expired && defendingPass!=defensePass)) {
                defensePass=defendingPass;
                interceptedAt=when;
                laterPass=laterAt=0;
            } else if(defendingPass!=defensePass && defendingPass!=laterPass) {
                laterPass=defendingPass;
                laterAt=when;
            }
        }
        if(outcome==10 && !plain) plain=when;
        latestPlain=outcome==10 ? when : 0;
    }
    // A committed slash that was already recognized before the enemy
    // even started this attack is offense, not a late defensive sweep.
    // An actual matching weapon crossing can still stop it.
    bool interceptsLight(Time stroke,Time touched,Time leadMs,
                         bool recognizedPass,Time recognized) const {
        if(!matchesIntercept(stroke,touched,leadMs))return false;
        if(recognizedPass && recognized && recognized<first &&
           (!windup || recognized<windup))
            return crossPass==stroke && crossAt>=first && crossAt<=touched && touched-crossAt<=63;
        return true;
    }
    void query(Time key, Time now,AttackOwner source={}) {
        if (!first || key != attack || nextWindup || now < last || now-last >= 600 || !owner.accepts(source)) {
            const Time start = nextWindup ? windup : 0;
            const void *owner = actor;
            *this = {}; actor = owner; attack = key; first = now; windup = start;
        }
        owner=source;last = now;
    }
    void startWindup(Time now) {
        if (!first || windup || nativeBlock || nativeParry || nativePerfect || learned || now < last || now-last >= 600)
            nextWindup = true;
        windup = now;
    }
    bool activeAt(Time when) const {
        return first && !nextWindup && when >= first && (when <= last || when-last <= 150);
    }
};

// Only for an adult attack that was offered a perfect parry. Its result
// can still be pending or resolve as a normal parry/block. Keep the same
// defensive pass out of the ordinary damage path in those cases, too.
// Every time is on GetTickCount64, never a raw QPC stroke ID.
inline bool perfectFollowThrough(const EnemyAttack &a, const void *actor, Time attack,
                                 Time first, Time touched, Time began, Time recognized,
                                 Time protectedMs, Time stepMinMs, Time freeMs,
                                 Time offered=0, Time lastOffer=0, Time reaction=0) {
    if (!actor || !attack || !first || a.actor!=actor || a.attack!=attack ||
        a.first!=first || a.nextWindup) return false;
    const Time committed=a.nativePerfect?a.nativePerfect:offered?(a.nativeParry?a.nativeParry:a.nativeBlock):0;
    const Time anchor=committed?committed:offered && reaction>=offered?reaction:offered;
    if (!anchor || anchor<first || touched<anchor) return false;
    const Time since=touched-anchor;
    if (since<protectedMs) return true;
    if (since>=stepMinMs || (freeMs && since>=freeMs)) return false;
    // While the decision is provisional, only a still-overlapping offer can
    // reject a brush. It never refreshes the first offer's outer window.
    if (!committed && anchor==offered) {
        if (!a.activeAt(touched) || lastOffer<offered || lastOffer>touched ||
            touched-lastOffer>=protectedMs) return false;
        return began<=lastOffer || began-lastOffer<protectedMs;
    }
    // A fresh stroke outside the existing perfect protection interval is
    // allowed immediately, including fast counters before a step is possible.
    return began<=anchor || began-anchor<protectedMs || recognized<began || recognized>touched;
}

// Incoming melee only. A body's closing speed can reflect the enemy's
// movement even while a defensive hand is still being raised. Look at
// the stroke at contact, never a swing recognized after this touch.
// Stroke IDs use the tracking clock. Only the age uses the game clock.
inline bool defensiveBrush(const EnemyAttack &incoming, const void *actor, Time attack,
                           Time first, Time defenseAt, int outcome, Time now,
                           const BladePass &pass, Time stroke, Time recognizedAt,
                           float trackedSpeed, float clearSwingSpeed) {
    if (!actor || !attack || !first || incoming.actor!=actor || incoming.attack!=attack ||
        incoming.first!=first || !incoming.activeAt(now) || incoming.last>now ||
        incoming.nativeBlock || incoming.nativeParry || incoming.nativePerfect || incoming.learned ||
        (outcome!=9 && outcome!=10) || defenseAt<first || defenseAt>now || now-defenseAt>=150)
        return false;
    // Match the existing vrBlade fresh-swing test. Preserve a fast early
    // cut even if recognition needs one more tracking sample.
    if (stroke && stroke==pass.id && pass.recognizedPass && !pass.rearmed &&
        recognizedAt && now>=recognizedAt && now-recognizedAt<400) return false;
    return trackedSpeed>=0.f && trackedSpeed<clearSwingSpeed;
}

// A late, still-pending incoming parry can be confused with a light cut
// when the opponent supplies most of the closing speed. This is a reason
// to wait briefly for a receipt, never proof on its own. Only the matching
// native outcome can turn that touch into defense. All times are game ms.
struct LateIntercept {
    const void *actor=nullptr;
    Time attack=0, first=0;
    bool ordinaryOffer=false,alsoSlow=false,early=false;
    Time movingPass=0;
    AttackOwner source{};
    bool offensiveFirst=false;
    // Capture motion at the hit, before another physical pass can take
    // over the input globals while a contact waits for the game thread.
    Time beganAtTouch=0,recognizedAtTouch=0;
    static constexpr Time waitMs=63, liftWaitMs=95;
    // Only for a still-unresolved, outward-moving first contact. The
    // existing near-steel, ordinary and perfect rules retain their limits.
    Time approachWait=0;
    bool incomingFast=false;
    bool requireCrossing=false;
    // An incoming sword also covers distance. An unresolved, translating
    // guard may wait for a physical crossing even outside the tip estimate.
    bool guardProbe=false;
    // A current lift on an older query clock can qualify for the same
    // bounded proof interval as an inside intercept. Retain the original
    // reach test and the original decision on a normal query clock.
    bool risingProbe=false;
    // A weakly recognized diagonal lift on a late blue attack may enter
    // the body first. Resolve it only with this attack and hand pass.
    bool blueProbe=false;
    // When Jin was hit first, that hit itself is not proof of defensive
    // intent. Wait only for a physical crossing on the exact recorded pass.
    bool requireSteel=false;
    bool needsExactPass() const { return risingProbe || blueProbe; }
    Time proofLimit() const { return movingPass && approachWait ? approachWait : waitMs; }
    enum class Decision { Pending, Defended, Deliver };

    static LateIntercept candidate(const EnemyAttack &a,const void *actor,Time attack,Time first,
                                   Time defenseAt,int outcome,Time now,const BladePass &pass,
                                   Time stroke,Time recognizedAt,float trackedSpeed,
                                   float closingSpeed,float clearSwingSpeed) {
        if (!actor || !attack || !first || a.actor!=actor || a.attack!=attack ||
            a.first!=first || !a.activeAt(now) || a.last>now || outcome!=10 ||
            !a.plain || a.plain>defenseAt || defenseAt<first || defenseAt>now ||
            now-defenseAt>waitMs || !stroke || stroke!=pass.id || pass.rearmed ||
            !pass.recognizedPass || !recognizedAt || recognizedAt<first || recognizedAt>now ||
            now-recognizedAt>100 || a.nativeBlock || a.nativeParry || a.nativePerfect || a.learned ||
            !(trackedSpeed>0 && trackedSpeed<clearSwingSpeed && closingSpeed>2.f*trackedSpeed))
            return {};
        return {actor,attack,first};
    }
    // Defensive movement can be faster than a cut. An earlier 11 can
    // remain latched when the actual incoming query has switched to 10.
    // Only the live ordinary proposal is eligible to wait for a receipt.
    static LateIntercept overlap(const EnemyAttack &a,const void *actor,Time attack,Time first,
                                 Time offered,Time touched,Time stroke) {
        if(!actor || !attack || !first || !stroke || a.actor!=actor || a.attack!=attack ||
           a.first!=first || !a.activeAt(touched) || a.last>touched ||
           !offered || a.latestPlain!=offered || offered<first || offered>touched ||
           touched-offered>waitMs || a.nativeBlock || a.nativeParry || a.nativePerfect || a.learned)
            return {};
        LateIntercept q{actor,attack,first,true};
        q.source=a.owner;
        return q;
    }
    // The blade can enter the opponent's body before the first animation
    // phase is published. The game already accepted a timed parry for this
    // exact motion. A new cut, an unanswered query or a perfect cannot inherit it.
    bool sameDefensivePass(const EnemyAttack &a,const BladePass &pass,Time stroke,
                           Time recognized,Time touched,Time lead) const {
        return actor && ordinaryOffer && actor==a.actor && attack==a.attack && first==a.first &&
            a.activeAt(touched) && !a.nativeParry && !a.nativeBlock && !a.nativePerfect && !a.learned &&
            stroke && pass.id==stroke && pass.recognizedPass && !pass.rearmed && lead &&
            recognized>=first && recognized<=a.plain && a.plain-recognized<=waitMs &&
            a.plain<=a.latestPlain && a.latestPlain>=a.last && a.latestPlain<=touched &&
            touched-a.latestPlain<=waitMs && touched-recognized<=lead;
    }
    bool overdue(Time touched,Time windup,Time grace) const {
        return actor && windup && touched>=first && touched-first>windup+grace;
    }
    // Reuse the original adult damage test if this exact attack is STILL
    // offering an ordinary parry when damage would be delivered. A queue
    // timeout, an unanswered poll or a stored high score is not a new offer.
    Time refreshed(const EnemyAttack &a,Time touched,Time now) const {
        if (!early || !ordinaryOffer || !actor || a.actor!=actor || !attack || a.attack!=attack ||
            (source.component && !source.accepts(a.owner)) ||
            !first || a.first!=first || touched<first || !a.activeAt(now) || a.last>now ||
            a.nativeBlock || a.nativeParry || a.nativePerfect || a.learned ||
            a.latestPlain<=touched || a.latestPlain<a.last || a.latestPlain>now ||
            now-a.latestPlain>=150) return 0;
        // A slow drain can observe a response outside the actual wait.
        // Never extend the bound by one game frame, even at low rates.
        return a.latestPlain-touched<=waitMs ? a.latestPlain : 0;
    }
    // During a live melee query the damage capsule can lead the weapon
    // contact by a few samples. Resolve only that pass against that swing.
    // A distinct deliberate cut away from the incoming steel is immediate.
    static LateIntercept approaching(const EnemyAttack &a,const void *actor,Time attack,
                                    Time touched,const BladePass &pass,Time stroke,Time recognized,
                                    float fromGuardCm,float weaponGapCm,float trackedMps,
                                    float deliberateMps,float steelCm,bool &brushed) {
        brushed=false;
        if(!actor || a.actor!=actor || !attack || a.attack!=attack || !a.owner.component ||
           !a.first || !a.activeAt(touched) || a.last>touched || touched-a.last>65 ||
           !stroke || stroke!=pass.id || a.nativePerfect || a.nativeParry || a.nativeBlock ||
           a.learned || !(trackedMps>=0.f && trackedMps<=100.f) || !(fromGuardCm>=0.f))return {};
        const bool independent=pass.recognizedPass && !pass.rearmed && recognized &&
                               recognized<=touched && touched-recognized<=400;
        // A quiet movement at the guard is not a new cut while this foe is
        // attacking. A fresh close-range swing may still qualify on speed.
        const bool heel=fromGuardCm<=23.f && !independent;
        brushed=heel && deliberateMps>0.f && trackedMps<deliberateMps;
        if(brushed)return {};
        const float travel=trackedMps<10.f?trackedMps*3.f:30.f;
        const bool nearSteel=weaponGapCm>=0.f && weaponGapCm<=steelCm+travel;
        Time farther=0;
        if(!nearSteel && !heel){
            // The body capsule can lead the actual steel. In the Dec 19
            // traces a 4.9 m/s hand met a body with a 47 cm gap, then
            // crossed the weapon 47-63 ms later. Consider the full proof
            // interval and, on the inside half of the blade, allow the
            // incoming weapon one contact radius of travel as well.
            if(pass.rearmed || !(steelCm>0.f && weaponGapCm>=0.f) ||
               !(trackedMps>=deliberateMps && deliberateMps>0.f) ||
               (independent && recognized<a.first && (!a.windup || recognized<a.windup)))return {};
            const bool inside=fromGuardCm<=38.f;
            const float reach=trackedMps*float(waitMs)*.1f+(inside?steelCm:0.f);
            if(weaponGapCm>steelCm+reach || weaponGapCm>66.f)return {};
            if(independent && touched-recognized>waitMs)return {};
            // A very close, freshly lifted blade sometimes crosses the
            // opponent's steel at +94 ms. Never add this extra interval
            // to routine cuts or broaden the actual parry award.
            farther=fromGuardCm<=23.f && independent ? 95 : waitMs;
        }
        LateIntercept q{actor,attack,a.first};
        q.movingPass=stroke;q.source=a.owner;q.approachWait=farther;
        q.offensiveFirst=independent && recognized<a.first && (!a.windup || recognized<a.windup);
        return q;
    }
    Decision decide(const EnemyAttack *a,Time touched,Time now) const {
        if(!actor || !a || a->actor!=actor || a->attack!=attack || a->first!=first ||
           now<touched || touched<first || (source.component && !source.accepts(a->owner))) return Decision::Deliver;
        // Inspect proof before the timeout. A slow tick may see an on-time
        // receipt only after the deadline. Ignore an unrelated next wind-up.
        auto within=[&](Time at){return at && at>=touched && at<=now && at-touched<=proofLimit();};
        if(movingPass) {
            if(!source.accepts(a->owner))return Decision::Deliver;
            if((!requireCrossing && !offensiveFirst && a->defensePass==movingPass && within(a->interceptedAt)) ||
               (a->crossPass==movingPass && (within(a->crossAt) || within(a->latestCrossAt))))
                return Decision::Defended;
            for(const auto &c:a->priorCrossings)
                if(c.pass==movingPass && within(c.at))return Decision::Defended;
        }
        if(ordinaryOffer && (a->nativePerfect || a->nativeBlock)) return Decision::Deliver;
        if(within(a->nativeParry) || within(a->nativeBlock) || within(a->nativePerfect))
            return Decision::Defended;
        return !a->nextWindup && now-touched<proofLimit() ? Decision::Pending : Decision::Deliver;
    }
};

// Use the same counter timing for real-time and delayed decisions.
inline bool perfectCounterTiming(Time now, Time first, Time began, Time recognized,
                                 Time open, Time protectedMs) {
    return first && now>=first && now-first<open && now-first>=protectedMs &&
           began>first && recognized>first+20 && now>=recognized && now-recognized<500;
}
// All delivery stages must judge the motion that owned the contact.
struct DeferredTouch {
    const void *actor=nullptr;
    Time attack=0,first=0,stroke=0,touched=0,epoch=0;
    bool early=false;
    Time began=0,recognized=0;
    std::uint32_t generation=0;
    AttackOwner source{};
    // A released longer-reach probe remembers exactly which enemy blow
    // it was checking. Zero leaves the original decision unchanged.
    Time probedOccurrence=0;
    // Only an expired diagonal probe with no proof for its stroke may
    // ignore a different, later movement. A contact that was already
    // defended at touch time still obeys the normal protection windows.
    bool resolvedLift=false;
    bool beforeDefense(const void* enemy,Time pass,Time at,Time scene,std::uint32_t gen,Time defense) const {
        return resolvedLift && generation && generation==gen && at && defense>at &&
               matches(enemy,pass,at,scene);
    }
    bool motionAt(const void *enemy,Time pass,Time at,Time scene,std::uint32_t gen) const {
        return matches(enemy,pass,at,scene) && generation && generation==gen && began &&
               recognized>=began && recognized<=at;
    }
    bool matches(const void *enemy,Time pass,Time at,Time scene) const {
        return actor && actor==enemy && stroke && stroke==pass && touched==at && epoch==scene;
    }
    DeferredTouch forPass(const void *enemy,Time pass,Time at,Time scene) const {
        return matches(enemy,pass,at,scene) ? *this : DeferredTouch{};
    }
};
struct DeferredScope {
    DeferredTouch &slot, previous;
    DeferredScope(DeferredTouch &to,const DeferredTouch &value) : slot(to),previous(to) { slot=value; }
    ~DeferredScope() { slot=previous; }
    DeferredScope(const DeferredScope&)=delete;
    DeferredScope& operator=(const DeferredScope&)=delete;
};

// A fallback guard is requested inside the damage callback. Accept only
// the matching zero-damage guard the game actually returned, before the
// legacy HP correction. An unrelated event cannot certify a block.
struct SignalGuard {
    const void *actor=nullptr;
    bool seen=false,rejected=false;
    // A single synchronous HitProc may dispatch several unrelated messages.
    // Only its own verified composer output can be the late lethal guard.
    const void *record=nullptr,*victim=nullptr,*composed=nullptr;
    Time damageKey=0,scene=0;
    bool corrected=false;
    void bind(const void* rec,const void* hero,Time key,Time epoch) {
        record=rec;victim=hero;damageKey=key;scene=epoch;
    }
    void composedFor(const void *rec,const void *msg) {
        if(rec && rec==record && !composed)composed=msg;
    }
    bool lethalGuard(const void* msg,const void* target,const void* from,Time epoch,
                     unsigned flags,float delta,float health)const {
        return actor && actor==from && record && damageKey && scene==epoch && victim==target &&
               target && composed && composed==msg && !seen && !rejected && !corrected &&
               flags==0x03800001u && delta==-3.402823466e+38f && health>0.f && health<=1.f;
    }
    void observe(const void *from,unsigned flags,float damage){
        if(!actor || from!=actor)return;
        if(flags==0x03800000u && damage==0.f)seen=true;
        else rejected=true;
    }
    bool confirms(float before,float after)const{
        return actor && seen && !rejected && before>0.f && before<1.e8f && before==after;
    }
};

// Native defense is a separate event from an AI asking for a response.
// The next query may replace the attack while a VR touch is still queued.
// Keep a short, allocation-free history solely for outgoing damage. These
// entries cannot start a turn, finish a combo, grant a riposte or change AI.
struct DefenseHistory {
    struct Event {
        const void *actor=nullptr,*component=nullptr;
        Time scene=0,attack=0,first=0,at=0,occurrence=0;
        std::uint32_t generation=0,instance=0;
        int outcome=0;
    };
    static constexpr unsigned capacity=32;
    Event events[capacity]{};
    unsigned head=0;
    void record(Event e) {
        if(!e.actor || !e.at || e.outcome<9 || e.outcome>11)return;
        // A result may be observed by multiple hooks. A promotion (9 to 10
        // or 10 to 11) has its own impact time. Repeated callbacks never renew
        // the same result. An authored attack alone is not an occurrence.
        for(unsigned k=0;k<capacity;++k){
            const auto &p=events[(head-1-k)%capacity];
            if(!p.actor)break;
            if(p.actor!=e.actor || p.scene!=e.scene || p.generation!=e.generation ||
               p.component!=e.component || p.instance!=e.instance || p.at>e.at)continue;
            if(e.first && p.first && (e.first!=p.first || e.attack!=p.attack ||
               (e.occurrence && p.occurrence && e.occurrence!=p.occurrence)))continue;
            if(!e.first || !p.first) {
                if(!e.component || !e.instance) { if(e.at-p.at>63)continue; }
                else if(e.at-p.at>=4000)continue;
            }
            if(p.outcome>=e.outcome)return;
            break;
        }
        events[head++%capacity]=e;
    }
    // The game may commit a block or perfect instead of the proposed
    // ordinary parry, then replace the query before delivery. Only a
    // matching deferred contact inside the existing wait can use it.
    bool settledOffer(const DeferredTouch &d,Time now)const{
        const auto &s=d.source;
        if(!d.actor || !d.first || !d.attack || !d.stroke || !d.touched || d.first>d.touched ||
           !s.component || !s.instance || !s.generation || s.generation!=d.generation || s.scene!=d.epoch)
            return false;
        for(const auto& e:events){
            if(e.actor==d.actor && e.scene==s.scene && e.attack==d.attack && e.first==d.first &&
               e.generation==d.generation && e.instance==s.instance && e.component==s.component &&
               e.occurrence==s.occurrence && e.at>=d.touched && e.at<=now &&
               e.at-d.touched<=LateIntercept::waitMs && (e.outcome==9 || e.outcome==11))return true;
        }
        return false;
    }
    Event latest(const void *actor,Time scene,std::uint32_t generation,Time born,Time through)const{
        Event found{};
        for(unsigned k=0;k<capacity;++k) {
            const auto &p=events[(head-1-k)%capacity];
            if(!p.actor)break;
            if(p.actor!=actor || p.scene!=scene || (p.generation && generation!=p.generation) ||
               p.at<born || p.at>through || p.at<=found.at)continue;
            found=p;
        }
        return found;
    }
};

// Actual HP loss and measured weapon crossings can bracket a body
// contact. Keep just the short evidence needed by that particular pass.
// These receipts never offer a block or change an enemy's attack clock.
struct ContactReceipts {
    struct Entry {
        const void* actor=nullptr;
        Time scene=0,occurrence=0,stroke=0,at=0,windup=0;
        std::uint32_t world=0,generation=0;
        bool hurt=false;
        Time attack=0,first=0;
        const void* component=nullptr;
        std::uint32_t instance=0;
        bool blue=false;
        Time guardDraw=0,guardSample=0;
        bool identifies(const void* enemy,Time key,Time start,const AttackOwner& o) const {
            return actor==enemy && attack==key && first==start && component==o.component &&
                   instance==o.instance && scene==o.scene && world==o.world &&
                   generation==o.generation && occurrence==o.occurrence;
        }
        bool matches(const void* enemy,Time epoch,std::uint32_t map,std::uint32_t gen,
                     Time swing,Time pass) const {
            return actor==enemy && scene==epoch && world==map && generation==gen &&
                   occurrence==swing && stroke==pass && at!=0;
        }
    };
    Entry recent[32]{};
    unsigned next=0;
    void note(const Entry& e) {
        if(!e.actor || !e.stroke || !e.at || !e.occurrence || !e.generation ||
           !e.attack || !e.first || !e.component)return;
        recent[next++%32]=e;
    }
    const Entry* previous(const void* actor,Time scene,std::uint32_t world,
                          std::uint32_t gen,Time occurrence,Time stroke,Time now,Time uprightDraw=0) const {
        for(unsigned n=1;n<=32;++n){
            const auto& e=recent[(next-n)%32];
            const bool straddles=uprightDraw && e.guardDraw==uprightDraw && e.guardSample &&
                e.guardSample==stroke && e.stroke<stroke;
            if(e.hurt && e.matches(actor,scene,world,gen,occurrence,straddles?e.stroke:stroke) &&
               e.at<=now && now-e.at<=(uprightDraw && e.guardDraw==uprightDraw ?
                    LateIntercept::liftWaitMs : LateIntercept::waitMs))return &e;
        }
        return nullptr;
    }
    // If the blow cleared the attack phase, a moving crossing can still
    // belong to that exact injury. No broad "recent clash" or proposed
    // guard is sufficient. This check can only reject outgoing damage.
    bool metBlue(const Entry& hurt,const AttackOwner& owner,Time seen,Time now) const {
        if(!hurt.blue || !hurt.hurt || !seen || seen<hurt.windup || seen>hurt.at ||
           hurt.at-seen>LateIntercept::waitMs || now<hurt.at || now-hurt.at>LateIntercept::waitMs)
            return false;
        for(const auto& e:recent)
            if(!e.hurt && e.stroke==hurt.stroke && e.at>=seen && e.at<=now &&
               e.identifies(hurt.actor,hurt.attack,hurt.first,owner))return true;
        return false;
    }
    bool intercepted(const LateIntercept& q,Time touched,Time now) const {
        if(!q.guardProbe || !q.movingPass || now<touched)return false;
        const auto& o=q.source;
        for(const auto& e:recent) {
            if((!(q.risingProbe || q.requireSteel) || !e.hurt) && e.stroke==q.movingPass && e.identifies(q.actor,q.attack,q.first,o) &&
               e.at>=touched && e.at<=now && e.at-touched<=q.proofLimit())return true;
        }
        return false;
    }
    // A reversal can fall between the measured intercept and the native
    // callback. An offer alone never transfers that callback to an older
    // stroke. A subsequent crossing, even on a tied timestamp, wins.
    Time resultStroke(const EnemyAttack& a,const AttackOwner& o,Time active,Time now)const {
        const Time offered=a.liftOfferPass;
        if(!active || !offered || offered==active || !a.lastDefense || a.lastDefense<a.first ||
           now<a.lastDefense || now-a.lastDefense>LateIntercept::liftWaitMs)return active;
        Time matched=0,other=0;
        for(const auto& e:recent){
            if(e.hurt || !e.at || e.at<a.first || e.at>now ||
               !e.identifies(a.actor,a.attack,a.first,o))continue;
            if(e.stroke!=offered){if(e.at>other)other=e.at;continue;}
            const Time gap=e.at>a.lastDefense ? e.at-a.lastDefense : a.lastDefense-e.at;
            if(gap<=LateIntercept::waitMs && e.at>matched)matched=e.at;
        }
        return matched>other?offered:active;
    }
};

struct AttackBook {
    ContactReceipts contact{};
    // Native confirmations can turn over before the blade queue drains.
    // Keep their stroke ownership separate from damage and weapon contact.
    ContactReceipts liftResults{};
    DefenseHistory committed{};
    EnemyAttack rows[32]{};
    // Last steel samples whose native phase was already closed. Consult
    // only when matching actual player HP loss, never for guard/parry.
    ContactReceipts closedSteel{};
    EnemyAttack &forActor(const void *actor) {
        EnemyAttack *oldest = rows;
        for (auto &r : rows) {
            if (r.actor == actor) return r;
            if (!r.actor || r.last < oldest->last) oldest = &r;
        }
        *oldest = {}; oldest->actor = actor; return *oldest;
    }
    const EnemyAttack *unique(Time when) const {
        const EnemyAttack *found = nullptr;
        for (const auto &r : rows) if (r.actor && r.activeAt(when)) {
            if (found) return nullptr;
            found = &r;
        }
        return found;
    }
};
}

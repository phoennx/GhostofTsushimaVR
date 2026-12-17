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

struct EnemyAttack {
    const void *actor = nullptr;
    Time attack = 0, first = 0, last = 0, windup = 0, plain = 0;
    Time nativeBlock = 0, nativeParry = 0, nativePerfect = 0, learned = 0;
    bool nextWindup = false;
    // plain is the first 10, while the contact record keeps the highest
    // proposal. Neither identifies what this attack was offered most recently.
    Time latestPlain = 0;
    void offer(int outcome,Time when) {
        if(!activeAt(when)) return;
        if(outcome==10 && !plain) plain=when;
        latestPlain=outcome==10 ? when : 0;
    }
    void query(Time key, Time now) {
        if (!first || key != attack || nextWindup || now < last || now-last >= 600) {
            const Time start = nextWindup ? windup : 0;
            const void *owner = actor;
            *this = {}; actor = owner; attack = key; first = now; windup = start;
        }
        last = now;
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
    static constexpr Time waitMs=63;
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
        return {actor,attack,first,true};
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
            !first || a.first!=first || touched<first || !a.activeAt(now) || a.last>now ||
            a.nativeBlock || a.nativeParry || a.nativePerfect || a.learned ||
            a.latestPlain<=touched || a.latestPlain<a.last || a.latestPlain>now ||
            now-a.latestPlain>=150) return 0;
        // A slow drain can observe a response outside the actual wait.
        // Never extend the bound by one game frame, even at low rates.
        return a.latestPlain-touched<=waitMs ? a.latestPlain : 0;
    }
    Decision decide(const EnemyAttack *a,Time touched,Time now) const {
        if(!actor || !a || a->actor!=actor || a->attack!=attack || a->first!=first ||
           now<touched || touched<first) return Decision::Deliver;
        // Inspect proof before the timeout. A slow tick may see an on-time
        // receipt only after the deadline. Ignore an unrelated next wind-up.
        auto within=[&](Time at){return at && at>=touched && at<=now && at-touched<=waitMs;};
        if(ordinaryOffer && (a->nativePerfect || a->nativeBlock)) return Decision::Deliver;
        if(within(a->nativeParry) || within(a->nativeBlock) || within(a->nativePerfect))
            return Decision::Defended;
        return !a->nextWindup && now-touched<waitMs ? Decision::Pending : Decision::Deliver;
    }
};

// Preserve the original identity only for ordinary contacts returned to
// judgment after waiting for a receipt. No global change to parry timing.
struct DeferredTouch {
    const void *actor=nullptr;
    Time attack=0,first=0,stroke=0,touched=0,epoch=0;
    bool early=false;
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

struct AttackBook {
    EnemyAttack rows[32]{};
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

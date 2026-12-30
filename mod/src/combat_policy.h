// GPTHANDOFF: policies independent of game memory, exercised by combat_policy_test.cpp.
#pragma once
#include <cmath>
#include <cstdint>
namespace combat_policy {
// 23 Nov (owner: "Dont totally get rid of it but shorten it by 2/3rds of that windup time"): the game asks about an enemy's attack from the start of
// its wind-up; until its blow really reaches the blade nothing has been defended. firstAsk = the game's first ask about this attack, windupMs = how long
// that attack takes from the first ask to the blow (learned; a default until then). true = still in the first two thirds: a touch is NOT dropped for
// "having defended". The last third, and everything from the blow on, is the after-defence rule's as before.
inline bool windupOpen(unsigned long long now, unsigned long long firstAsk, unsigned windupMs) {
    return firstAsk && now >= firstAsk && windupMs && (now - firstAsk) * 3 < (unsigned long long)windupMs * 2; }
// 29 Nov 23:49 (owner: "DONT MAKE IT A SIXTH OF THE WINDUP MAKE IT 1/4th and .2 seconds"). The protected part of a wind-up is its last 1/div:
// div 3 = the last third (windupOpen above, as it was), 4 = the last quarter. div under 2 counts as 2.
inline bool windupOpenLast(unsigned long long now, unsigned long long firstAsk, unsigned windupMs, unsigned div) {
    if (div < 2) div = 2;
    return firstAsk && now >= firstAsk && windupMs && (now - firstAsk) * div < (unsigned long long)windupMs * (div - 1); }
using Time = uint64_t;
// A failed parry may degrade to a block only for this contact's verified
// normal attack. A cached classification from an earlier attack is insufficient.
inline bool blockFallback(int requested, int parryCandidates, int contactKind) {
    return (requested==1 || (requested==2 && parryCandidates==0)) && contactKind==0;
}
inline bool recent(Time now, Time at, Time limit) { return at && now >= at && now - at < limit; }
// Checked at delivery as well as contact. A later queued hit cannot escape
// defense protection, and another enemy's defense cannot replace this record.
inline bool defendedTouch(Time now, Time first, Time last, int outcome,
                          Time swingBegan, Time swingRecognized, Time ordinaryMs, Time perfectMs) {
    if (!first || !last || now < first || now < last) return false;
    if (outcome == 11) {
        if (now - first < perfectMs) return true;
        return recent(now, last, 600) && !(swingBegan > first && swingRecognized > first + 20 && recent(now, swingRecognized, 500));
    }
    // A parried attack keeps touching the blade while the enemy stumbles (over a second): a parry counts from its first
    // contact, a block from its last (the blocked attack is still coming).
    if (outcome == 10) return now - first < ordinaryMs || (recent(now, first, 600) && swingBegan <= first);
    return outcome == 9 &&
        (now - first < ordinaryMs || now - last < ordinaryMs ||
         (recent(now, last, 600) && swingBegan <= first));
}
// Ordinary enemies: a wind-up estimate may open a NEW offensive stroke, never
// the stroke already used to defend. Native outcome queries can precede impact;
// require the actual wind-up phase at the caller, not an elapsed-time guess.
// A parry's trailing queries cannot extend the short unconditional window, but
// a stumbling enemy still cannot take damage from the original defensive stroke.
// Perfect parries and the child's physical-defense clock keep their own rules.
// 27 Nov (owner; tester's log of 27 Nov 23:40: nine touches 1.06 - 1.91 s after a parry dropped, eight of them 15 - 234 ms
// after a newly recognised stroke): the fresh test needs the stroke's start on the SAME clock as the defence and the
// recognition (GetTickCount64). swingBeganTick is that; swingBegan (the tracker's own clock) still goes, unchanged, to the
// perfect-parry and block rules below. stumbleMs is the freshness window (parry_fresh_window_ms, 1000).
// 29 Nov 23:51 (owner: "FOR A PERFECT PARRY ONLY, DROP THE NEW STROKE RULE AFTER .2 SECONDS POST PERFECT PARRY"). His 23:0x run: 0.77 s after his first
// perfect parry the cut on that enemy was refused ("defense outcome 11, 765 ms since its first contact; no eligible fresh stroke") with the block's clang -
// he saw the enemy block after a perfect parry. From this long after a perfect parry any touch on that enemy lands, whatever stroke it is (adult Jin;
// the lesson's own rule, defendedTouch, is not changed). parry_perfect_stroke_free_ms (gotvr.ini, read only, 200; 0 = as before).
// 30 Nov (checked against the earlier work before installing): "post perfect parry" is counted from the GAME's own reaction - his blow meeting the
// blade - and only once there is one. The mod answers "perfect" from its first contact, up to 0.8 s before the blow arrives; counted from there the
// parrying stroke could have cut him while his blow was still coming (owner, 29 Nov: "I DONT FUCKING WANT THE BODY TO BE CUT"; his 18:26 run: the
// parry's follow-through killed the enemy 31 ms after the blow). Before the game has reacted the rule is exactly the one before (freeMs 0).
inline Time perfectStrokeFreeMs = 200;
inline bool freshStroke(Time now, Time first, Time swingBeganTick, Time swingRecognized) {
    return swingBeganTick > first && swingRecognized >= swingBeganTick && recent(now,swingRecognized,500);
}
inline bool adultDefendedTouchEx(Time now, Time first, Time last, int outcome,
                              Time swingBegan, Time swingRecognized, Time ordinaryMs,
                              Time perfectMs, Time stumbleMs, bool earlyWindup, Time swingBeganTick, Time perfectFreeMs) {
    if (!first || !last || now < first || now < last) return false;
    // 29 Nov evening (owner: "fix the clock for perfect parries"; his run 18:26 - the parrying stroke's own follow-through killed the enemy it had
    // perfect-parried, 31 ms after the blow, as a x2.5 counter): the "same stroke" test read the stroke's start on the swing tracker's clock against
    // a contact on GetTickCount64's - 24.9 s apart on his PC, so "begun after the contact" was always true. It reads swingBeganTick now, as the plain
    // parry has since 27 Nov. The perfect parry's own times (perfectMs, 600 ms after the last contact) are unchanged.
    if (outcome == 11) {
        if (now - first < perfectMs) return true;
        if (perfectFreeMs && now - first >= perfectFreeMs) return false;   // 29 Nov 23:51: only the first 0.2 s after the game's reaction ask for a new stroke
        return recent(now, last, 600) && !(swingBeganTick > first && swingRecognized > first + 20 && recent(now, swingRecognized, 500));
    }
    const bool fresh = freshStroke(now,first,swingBeganTick,swingRecognized);
    if (earlyWindup && fresh) return false;
    if (outcome == 10)
        return now-first < ordinaryMs || (recent(now,first,stumbleMs) && !fresh);
    return defendedTouch(now,first,last,outcome,swingBegan,swingRecognized,ordinaryMs,perfectMs);
}
// the rule as every caller but the perfect parry's own (adultDroppedTouch) has it: no free time
inline bool adultDefendedTouch(Time now, Time first, Time last, int outcome,
                              Time swingBegan, Time swingRecognized, Time ordinaryMs,
                              Time perfectMs, Time stumbleMs, bool earlyWindup, Time swingBeganTick) {
    return adultDefendedTouchEx(now,first,last,outcome,swingBegan,swingRecognized,ordinaryMs,perfectMs,stumbleMs,earlyWindup,swingBeganTick,0);
}
// 29 Nov (owner; tester's run of 28 Nov 04:01 - 13 touches dropped "after a defence", 9 of them with no blow of that enemy having
// reached the blade: it came 0.95 - 1.05 s later in two, never in seven). The game asks about an attack from the start of its
// wind-up and keeps the first answer, so the mod answers "parry" at once - that answer is not a parry. Until the game itself
// reacts to the attack (impactAt: Jin's own parry / block animation) nothing has been defended:
//   - a touch in the first two thirds of the wind-up lands (the owner's rule of 23 Nov, now on time alone);
//   - in the last third, until the blow is overdue (blowDue below), it is held back - but only while the game is still asking
//     about that attack (asking); an attack the game stops asking about without a blow, or whose blow never comes, protects
//     nobody (in that run the same enemy's asks went on 1.6 s with no blow: without the end, the kill at 1.66 s would be lost).
// From the real blow on, the rules are the ones above, unchanged, counted from that blow: ordinaryMs with no damage, then a
// fresh stroke inside freshMs. A perfect parry (11) keeps its own rule.
// The blow is due: from two thirds of the wind-up - or from graceMs before the blow should land, whichever comes first, so the stroke that is about
// to meet a quick blow can never cut the body on its way (owner, 29 Nov: "I don't want the body to be cut") - until graceMs after that moment
// (firstAsk + windupMs is when it should land).
// 29 Nov 23:49 (owner: "MAKE IT 1/4th and .2 seconds"): div 4 = from three quarters of the wind-up instead of two thirds; the caller passes
// graceMs 200 instead of 300.
inline bool blowDue(Time now, Time firstAsk, unsigned windupMs, Time graceMs, unsigned div = 3) {
    if (!firstAsk || now < firstAsk || !windupMs) return false;
    const Time into = now - firstAsk, D = windupMs;
    const bool lastThird = !windupOpenLast(now, firstAsk, windupMs, div), lastMoments = into + graceMs >= D;
    return (lastThird || lastMoments) && into <= D + graceMs; }
inline bool adultDroppedTouch(Time now, Time first, Time last, int outcome,
                              Time swingBegan, Time swingRecognized, Time ordinaryMs, Time perfectMs, Time freshMs,
                              bool due, Time swingBeganTick, Time impactAt, bool asking) {
    // A perfect parry (11): its own rule, counted from the real blow once the game has reacted (as a plain parry is) - the stroke already moving
    // when his blow met the blade cannot cut him; a stroke begun after it is the counter. Before the game's reaction: from the first ask, as before.
    if (outcome == 11) { const bool reacted = impactAt && now >= impactAt; const Time from = reacted && impactAt > first ? impactAt : first;
        return adultDefendedTouchEx(now,from,last > from ? last : from,outcome,swingBegan,swingRecognized,ordinaryMs,perfectMs,freshMs,false,swingBeganTick, reacted ? perfectStrokeFreeMs : 0); }
    if (!first || !last || now < first || now < last) return false;
    if (!impactAt || now < impactAt) return asking && due;
    const Time from = first > impactAt ? first : impactAt;
    return adultDefendedTouch(now,from,last > from ? last : from,outcome,swingBegan,swingRecognized,ordinaryMs,perfectMs,freshMs,false,swingBeganTick);
}
// Accept only the outcome committed by the game for an incoming attack on Jin.
inline bool turnForNativeParry(int committedOutcome, bool predictedPerfect, bool turnOnGamePlain) {
    return committedOutcome == 10 && (!predictedPerfect || turnOnGamePlain);
}
inline bool otherThreat(bool other, bool hostile, bool alive, int phase, float distanceCm, float heightCm) {
    // Until an attack-target field is proven, conservatively treat a nearby hostile wind-up as a threat.
    return other && hostile && alive && (phase == 1 || phase == 2) &&
        std::isfinite(distanceCm) && distanceCm >= 0 && distanceCm <= 400 &&
        std::isfinite(heightCm) && std::fabs(heightCm) <= 200;
}
inline bool idleForHiddenSword(float speed, float stick) {
    return std::isfinite(speed) && std::isfinite(stick) && speed < 0.15f && std::fabs(stick) < 0.1f;
}
inline bool movingPhysicalDraw(Time now, Time request, Time launch, Time stickAt, float stick) {
    return recent(now, request, 400) && launch >= request && recent(now, launch, 100)
        && recent(now, stickAt, 150) && std::isfinite(stick) && stick >= 0.25f;
}
// Ownership is decided when the physical draw starts, before the user may
// press the stick. Requiring movement here permanently loses the consumer
// for a draw that begins at rest. The consumer still validates each input.
inline bool physicalDraw(Time now, Time request, Time launch) {
    return recent(now,request,400) && launch>=request && recent(now,launch,100);
}
inline bool physicalSheath(Time now, Time request, Time launch, bool adult, bool gameplay) {
    // Only the owner's physical put-away may retain movement. Native scene,
    // traversal and training actions must retain their normal ownership.
    return adult && gameplay && physicalDraw(now,request,launch);
}
inline bool walkingMotionState(int state) {
    // Native idle (1) owns the same movement controller before a stationary draw.
    // Retain it too so later stick input can transition to walking.
    return state == 1 || state == 2 || state == 6 || state == 7;
}
inline float retainedDrawSpeedScale(float cachedSpeed, float walkingSpeed) {
    if (!(cachedSpeed >= 100.f && walkingSpeed > cachedSpeed && walkingSpeed <= 210.f)) return 1.f;
    return std::fmin(walkingSpeed / cachedSpeed, 1.35f);
}
// The controller's current planar movement request (after the engine's own constraints),
// handed to the retained walking consumer during a physical draw. The consumer runs before
// the producer in a tick, so a sample one frame old is the normal handoff; anything older,
// from another hero, or not finite is dropped and the caller keeps its previous behaviour.
struct MoveRequest { uintptr_t hero = 0; uint32_t frame = 0; Time ms = 0; float magnitude = 0, heading = 0; };
inline MoveRequest moveRequest(uintptr_t hero, uint32_t frame, Time ms, float x, float y) {
    const float magnitude = std::hypot(x, y), heading = std::atan2(y, x);
    if (!hero || !ms || !std::isfinite(magnitude) || magnitude > 1.001f || !std::isfinite(heading)) return {};
    return {hero, frame, ms, magnitude, heading};
}
inline bool moveRequestLive(const MoveRequest& r, uintptr_t hero, uint32_t frame, Time now) {
    return hero && r.hero == hero && uint32_t(frame - r.frame) <= 1u && recent(now, r.ms, 100)
        && std::isfinite(r.magnitude) && r.magnitude >= 0.f && r.magnitude <= 1.001f && std::isfinite(r.heading);
}
// What the walking descriptor is given for one consume. Exactly one owner writes each field:
// a live native request owns magnitude and heading; otherwise the older VR substitutions apply.
struct DrawInput { float magnitude, heading, fallback; bool native, steered, restoreMagnitude, restoreHeading; };
inline DrawInput drawInput(float nativeMagnitude, float nativeHeading, float nativeFallback, bool live, const MoveRequest& r,
                           bool steer, float turnDeg, bool release, bool curve) {
    DrawInput d{nativeMagnitude, nativeHeading, nativeFallback, false, false, false, false};
    if (live) {
        d.native = true; d.magnitude = r.magnitude;
        // No intent has no direction: keep the heading the descriptor already has.
        if (r.magnitude > 0.0001f) d.heading = d.fallback = r.heading;
    } else {
        if (steer) { d.steered = true; d.heading = d.fallback = std::remainder(nativeHeading + turnDeg * 0.01745329252f, 6.28318530718f); }
        if (release) d.magnitude = 0.f; else if (curve) d.magnitude = 1.f;
    }
    d.restoreMagnitude = live || release || curve; d.restoreHeading = live || steer;
    return d;
}
// A draw, stow or bow gesture keeps the walking object alive. The action can end (Stop, a new
// action, its time limit) before the game leaves mode 16 or deactivates that object, and the
// object still holds the request from before the action. What one consume of that leftover may do:
// Pass = leave it to the game, Neutral = nobody is asking to walk, Live = the current request.
enum class KeptWalk { Pass, Neutral, Live };
struct KeptWalkInput {
    float kept = 0;                 // the request the object still holds
    bool sampled = false;           // a controller sample of the last 100 ms
    bool lost = false;              // no controller sample for 250 ms or more
    float stick = 0;                // your stick in the last sample
    bool padMoving = false;         // the mod passes a left stick to the game
    bool assisted = false;          // room-scale walking or an assisted step
    bool live = false;              // the game's own current request is known
    float liveMagnitude = 0;
    bool handoff = false;           // the first moments of normal walking: only a proven neutral counts
};
inline KeptWalk keptWalk(const KeptWalkInput& n) {
    if (!(n.kept > 0.05f && n.kept <= 1.001f)) return KeptWalk::Pass;   // never adds a walk to a standing Jin
    const bool neutral = n.sampled && n.stick <= 0.03f && !n.padMoving && !n.assisted;
    if (neutral) return KeptWalk::Neutral;
    if (n.handoff) return KeptWalk::Pass;
    if (n.live && n.liveMagnitude > 0.05f) return KeptWalk::Live;
    // A held stick, an assisted step and a short gap are not a release.
    return n.lost && !n.assisted ? KeptWalk::Neutral : KeptWalk::Pass;
}
// The action-root speed boost belongs to the old frozen-magnitude path only; with the live
// request in charge the engine's own acceleration already carries the speed.
inline bool drawRootBoostAllowed(bool eligible, bool nativeInputEnabled, int afterMs, Time now, Time retained) {
    return eligible && !nativeInputEnabled && afterMs > 0 && now >= retained && now - retained >= Time(afterMs);
}
// Owner 2026-11-12 17:36: "Shorten the after-blow protection by half" - 700 -> 350 ms after a combo blow is over.
constexpr Time comboAfterBlowMs = 350;
// 0.22.234 (owner 2026-11-15: "yes for lunging during an enemy's first wind up, but we want it to be an intentional swing, not just going for a parry").
// What an enemy near you does to the swing's step: 0 = nothing (not attacking), 1 = it is in the FIRST wind-up of a new attack - the step is allowed for an
// intentional cut only, 2 = no step (its blow is striking, a combo's blow, or the allowance is off).
inline int lungeGate(int phase, bool combo, bool windupAllowed) {
    if (phase == 0) return 0;
    return (windupAllowed && phase == 1 && !combo) ? 1 : 2; }
// An intentional cut for that case: the blade not raised (a parry / block raise) past the stricter wind-up limit and not pulled back from the enemy.
inline bool lungeIntentCut(float riseCm, float towardCm, float maxRiseCm, float minTowardCm) { return riseCm <= maxRiseCm && towardCm >= minTowardCm; }
// 30 Nov 14:39 (owner: "when I put my sword away (released grip), it seemed to think I was attacking and caused a lunge"; his 13:35 run, 64622015: a
// swing recognised from the hand's move as he let go - "swing step 121 cm toward the enemy you face (271 cm away)" - and 94 ms later "right hand let
// go ... back in the sheath", grip 0.10). Two rules, both only about the step toward an enemy (the swing, its sound and its blade contact are as
// they were):
//  - GripTrend: a hand that is opening does not step. The right grip's highest value in the last windowMs against its value now: a fall of `drop`
//    or more is a hand letting go (a hand that holds the hilt keeps its squeeze through a cut).
//  - stepStopsAtSheath: a step begun less than withinMs before the katana went back by letting go was that same move - it is stopped where it is.
struct GripTrend { float v[12] = {}; Time t[12] = {}; int n = 0;
    void note(Time now, float grip) { v[n % 12] = grip; t[n % 12] = now; n++; }
    bool opening(Time now, float grip, Time windowMs, float drop) const { if (!(drop > 0.0f)) return false; float mx = grip;
        for (int i = 0; i < 12 && i < n; i++) if (t[i] && now >= t[i] && now - t[i] <= windowMs && v[i] > mx) mx = v[i];
        return mx - grip >= drop; } };
inline bool stepStopsAtSheath(Time now, Time stepBegan, Time withinMs) { return stepBegan && now >= stepBegan && now - stepBegan < withinMs; }
// 29 Nov, 22:40 (owner: "End combo protection when the blow lands or is blocked"; his 22:13 run: 8 cuts dropped "in its combo", 4 of them
// 30 - 500 ms AFTER that blow had hit him or his blade, with no attack running - the protection also covered the attack's end states and
// 350 ms after its recovery). A combo's next blow protects its enemy only while it is winding up or striking (phase 1 / 2), and only until
// that blow has reached Jin or his blade: landedAt is the last time a blow of this enemy did (hit, blocked or parried), attackStart when the
// blow it is in began. Its end, its recovery and the time after it are open. The first attack, a parried combo and a stale state: as before.
// The after-defence rules (the 0.3 s, the same stroke, the stumble) are separate and untouched.
inline bool comboLive(bool combo, int phase, Time now, Time phaseAt, Time landedAt, Time attackStart) {
    if (!combo || (phase != 1 && phase != 2) || !recent(now, phaseAt, 3000)) return false;
    return !(landedAt && attackStart && landedAt >= attackStart && landedAt <= now);
}
// 30 Nov 13:57 (owner, after a fight he flailed through on purpose: "I KEPT RANDOMLY TURNING TO ENEMIES, PARRYING ENEMIES WHO ATTACKED FROM BEHIND ME,
// ATTACKS WERE RANDOMLY DROPPED, CLEARLY WINDUP PROTECTION ISNT WORKING BECAUSE MY ATTACKS KEPT GETTING BLOCKED LONG BEFORE THEIR ATTACKS HIT ME ...
// WE NEED TO MAKE SURE ENEMY INVULNERABILITY IS PER-ENEMY, NOT JUST GENERALLY"). Three faults read in the code against his log (r_owner10):
// 1. A parry answer the game has taken is kept for that ATTACK (0.19.28 / 0.19.62). The key was (enemy, attack id): the same enemy's NEXT attack of the
//    same kind, begun within 0.6 s, was answered with the old one - whatever the view rule said (64599640: an enemy 136 deg behind him parried, and he
//    was turned to it). The answer now carries the enemy's attack count (one per wind-up) and is only for that one. 0 on either side = not known: as before.
inline bool latchSameAttack(unsigned long long latched, unsigned long long now) { return !latched || !now || latched == now; }
// 2. "His blow reached your blade" was read as Jin's own reaction (his mode 16) beginning inside the time the game asked about an attack - for EVERY
//    enemy it was asking about just then. The reaction belongs to one of them: of those whose answer the game took in the 200 ms before it, the one
//    striking; of several, the nearest. n = how many, striking[i] / cm[i] theirs. -1 = none (the old test is used).
inline int impactOwner(int n, const bool *striking, const float *cm) {
    int best = -1; for (int i = 0; i < n; i++) { if (best < 0) { best = i; continue; }
        if (striking[i] != striking[best]) { if (striking[i]) best = i; continue; }
        if (cm[i] >= 0.0f && (cm[best] < 0.0f || cm[i] < cm[best])) best = i; }
    return best; }
// 3. "His blow is about to land" (blowDue: the last quarter of the wind-up and 0.2 s, his numbers of 29 Nov 23:49) had two shortcuts of mine beside
//    the clock, read from the enemy's own state ("winding up" / "striking"). Removed on 30 Nov 14:39 (owner: "WHY ARE THEY THERE THEY CLEARLY KEEP
//    FUCKING UP"): that state begins about a second before the blow on common attacks, so it dropped touches 0.4 - 1.2 s early in two of his runs.
//    Nothing but the clock decides now (blowDue). Do not bring a state test back into this rule.
}

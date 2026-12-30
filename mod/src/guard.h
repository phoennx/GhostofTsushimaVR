// guard.h - GoTVR 0.22.119: enemies guard, block and dodge YOUR blows by the game's own decision (docs/ENEMY_GUARD_BLOCK_PLAN.md, revised by the
// flat research of 0.22.117-0.22.118) - pure, self-tested.
// What the research found (flat, 2026-11-03):
//  - Jin's blows on enemies never pass the contact decision Contact 0x870570 / Outcomes 0x86EC80 (3416 contacts of enemies on Jin, none of Jin's): the
//    outcome of JIN'S attack is planned when his attack STARTS - 0xB150C0 (attacker combat object, ..., result) picks it from the attack step's
//    reaction table and the victim's defence state and writes it with 0xC7E2F0 ResultSetOutcome(result, code) from 0xB154DD; the enemy's reaction
//    (block / dodge / flinch) is a paired animation timed to Jin's swing. (Static RE; 0.19.86-0.19.88 saw the same in the logs.)
//  - R3 (Ctrl+Shift+Y): Jin's own hit records zeroed at HitProc - the enemies still raised their guard and BLOCKED, no damage (4 of 4 health kept).
// The owner's policy (2026-11-03 10:36 / 11:34): the game's block plays only when the enemy is NOT attacking and AFTER our dodge that follows a parry;
// while it attacks, our wind-up protection and the parry / block decision; after a parry / block your next 1-2 blows land, it dodges (the mod's roll),
// and then the game decides again. The light attack is launched only when an enemy is around, and its outcome is read only in those conditions.
// So: at a recognised swing toward an enemy in reach that the game may judge, the game's light attack is pressed (the telegraph - the AI sees an attack
// start); its own hit records are zeroed (R3); when your blade meets that enemy, the outcome the game planned decides: Blocked / Deflected = the enemy's
// own block (no damage), Miss = it dodged, a hit = your blow lands as it does today; an enemy parry (10 / 11) is never Jin's stagger - a block if its
// guard is up, else a hit. Anything else (no telegraph, stale, another enemy, no plan) = today's behaviour.
#pragma once
#include <cstdint>
#include <cmath>
#include <initializer_list>

namespace gdg {
typedef unsigned long long u64;
// The guard animation can remain active at zero posture. Trust a native
// guarded strike on this actor and generation, within the existing opening.
struct GuardMeterHit {
    const void *enemy=nullptr;
    uint32_t generation=0;
    u64 at=0;
    float maximum=0;
    bool broken=false;

    static bool validBefore(float maximum,float value) {
        return std::isfinite(maximum) && std::isfinite(value) && maximum>1.f && value>0.f && value<=maximum;
    }
    bool current(const void *who,uint32_t gen,u64 now,int openMs) const {
        return enemy && enemy==who && gen==generation && now>=at && openMs>0 && now-at<(u64)openMs;
    }
    bool depleted(float sameMax,float currentValue) const {
        return maximum>1.f && sameMax==maximum && currentValue==0.f;
    }
};
enum Mode { M_OFF = 0, M_GAME = 1 };
enum Verdict { V_TODAY = 0, V_HOLD, V_BLOCK, V_MISS, V_HIT };
struct Cfg { int mode = M_OFF; float rangeCm = 350.0f, deg = 60.0f, noTelHp = 160.0f; int windowMs = 900, waitMs = 0, pressMs = 60, cooldownMs = 450, postDefMs = 4000, defBusyMs = 800, launchGraceMs = 250; };

// the per-enemy part of the policy: after your block / parry of its attack the game does not judge your blows until our dodge has played (or the
// opening has run out: postDefMs, as the mod's own "open after a block / parry" window)
struct Gate { u64 defAt = 0, dodgedAt = 0; };
static inline bool gameMayJudge(const Gate &g, u64 now, int postDefMs) {
    if (!g.defAt) return true;
    if (g.dodgedAt >= g.defAt) return true;
    return now >= g.defAt && now - g.defAt >= (u64)postDefMs; }

// the telegraph: one light attack per recognised swing, only toward an enemy around you that the game may judge and that is not attacking
struct TelIn { u64 now = 0; bool swing = false, allowed = false, rising = false; int target = -1; bool targetAttacking = false, targetGate = false; u64 defendedAt = 0; float targetHp = -1.0f; };
struct Tel { u64 at = 0, last = 0; int target = -1; };
static inline bool telegraph(Tel &s, const TelIn &in, const Cfg &c) {   // true = press the game's light attack now
    if (c.mode < M_GAME || !in.swing || !in.allowed || in.rising || in.target < 0) return false;
    if (in.targetAttacking || !in.targetGate) return false;
    if (in.targetHp >= 0.0f && in.targetHp <= c.noTelHp) return false;   // 0.22.121 an enemy one light attack could kill: the game would play its finisher - your own hit instead
    if (in.defendedAt && in.now >= in.defendedAt && in.now - in.defendedAt < (u64)c.defBusyMs) return false;   // you are defending
    if (s.last && in.now - s.last < (u64)c.cooldownMs) return false;
    s.at = in.now; s.last = in.now; s.target = in.target; return true; }
// the telegraph's own hit records are zeroed while its attack runs - never another attack's: an action Jin launched later than launchGraceMs after the
// press (a stance move, a throw, a new attack of the game's) is not the telegraph, and its hits are kept
static inline bool dropWindow(const Tel &s, u64 now, const Cfg &c, u64 lastLaunchAt) {
    if (c.mode < M_GAME || !s.at || now < s.at || now - s.at >= (u64)c.windowMs) return false;
    return !(lastLaunchAt && lastLaunchAt > s.at + (u64)c.launchGraceMs); }

// the game's outcome codes (0 Damage, 1 Break, 2 Kill, 3 Stun, 4 NoReaction, 5 Deflected, 6 Bound, 7 Miss, 8 PerfectMiss, 9 Blocked, 10 Reversed,
// 11 PerfectReversed) -> what your blow does
// 0.22.121 the game's decision read from the telegraph attack's own hit record (+0x90 flags, +0x94 damage, +0x98 posture): the guarded family
// 0x0380xxxx with no health damage = Blocked (9); a killing blow (-FLT_MAX or <= -1e30) = Kill (2); any other = Damage (0)
static inline int codeFromRecord(unsigned flags, float dmg, float posture) {
    if (dmg <= -1.0e30f) return 2;
    if ((flags & 0x00400000u) == 0 && (flags & 0x03800000u) == 0x03800000u && dmg > -0.01f) return 9;
    (void)posture; return 0; }
static inline int fromCode(int code, int guardUp, bool *rewritten = nullptr) {
    if (rewritten) *rewritten = false;
    switch (code) {
    case 9: case 5: return V_BLOCK;
    case 7: case 8: return V_MISS;
    case 10: case 11: if (rewritten) *rewritten = true; return guardUp == 1 ? V_BLOCK : V_HIT;   // enemies never parry Jin
    case 0: case 1: case 2: case 3: case 4: case 6: return V_HIT;
    default: return V_TODAY; } }
// at your blade's contact on enemy `target` (contactAt: when it first met it; a held blow is asked again each tick)
struct At { u64 now = 0, contactAt = 0; int target = -1; bool attacking = false, gate = false; int planCode = -1; u64 planAt = 0; int guardUp = -1; };
static inline int verdict(const Tel &s, const At &a, const Cfg &c, bool *rewritten = nullptr) {
    if (rewritten) *rewritten = false;
    if (c.mode < M_GAME || !s.at || a.target < 0 || a.target != s.target) return V_TODAY;
    if (a.attacking || !a.gate) return V_TODAY;   // the owner's conditions: not while it attacks, not before our dodge after a parry
    if (a.now < s.at || a.now - s.at >= (u64)c.windowMs) return V_TODAY;   // the telegraph is over
    if (!a.planAt || a.planAt < s.at) return a.now < a.contactAt + (u64)c.waitMs ? V_HOLD : V_TODAY;   // its plan not made yet: wait a little
    return fromCode(a.planCode, a.guardUp, rewritten); }

static inline bool selfTestGate() {
    bool ok = true; Gate g;
    ok &= gameMayJudge(g, 1000, 4000);                       // never defended: the game judges
    g.defAt = 1000; ok &= !gameMayJudge(g, 2000, 4000);      // just parried: our open blows, not the game's guard
    g.dodgedAt = 2500; ok &= gameMayJudge(g, 2600, 4000);    // our dodge played: the game again
    g.defAt = 3000; ok &= !gameMayJudge(g, 3100, 4000);      // parried again after the dodge: closed again
    ok &= gameMayJudge(g, 7000, 4000);                       // the opening ran out with no dodge
    ok &= !gameMayJudge(g, 6999, 4000);
    return ok; }
static inline bool selfTestTelegraph() {
    bool ok = true; Cfg c; c.mode = M_GAME; Tel s; TelIn in; in.now = 10000; in.swing = true; in.allowed = true; in.target = 3; in.targetGate = true;
    ok &= telegraph(s, in, c) && s.at == 10000 && s.target == 3;
    in.now = 10200; ok &= !telegraph(s, in, c);                          // one per swing (cooldown)
    in.now = 10500; ok &= telegraph(s, in, c) && s.at == 10500;
    Tel t; TelIn n = in; n.now = 20000;
    { TelIn x = n; x.target = -1; ok &= !telegraph(t, x, c); }           // no enemy around: never launched
    { TelIn x = n; x.targetAttacking = true; ok &= !telegraph(t, x, c); } // it attacks: our wind-up protection, not the game's guard
    { TelIn x = n; x.targetGate = false; ok &= !telegraph(t, x, c); }    // after a parry, before our dodge
    { TelIn x = n; x.swing = false; ok &= !telegraph(t, x, c); }
    { TelIn x = n; x.allowed = false; ok &= !telegraph(t, x, c); }
    { TelIn x = n; x.rising = true; ok &= !telegraph(t, x, c); }         // a parry raise is no attack
    { TelIn x = n; x.defendedAt = 19500; ok &= !telegraph(t, x, c); }    // defending 500 ms ago
    { TelIn x = n; x.defendedAt = 19000; Tel u; ok &= telegraph(u, x, c); }
    { TelIn x = n; x.targetHp = 120.0f; Tel u; ok &= !telegraph(u, x, c); x.targetHp = 160.0f; ok &= !telegraph(u, x, c); x.targetHp = 161.0f; ok &= telegraph(u, x, c); }   // low health: no finisher
    { Cfg o; Tel u; ok &= !telegraph(u, n, o); }                         // mode 0: never
    ok &= t.at == 0;
    // the drop window: only the telegraph's attack, never a stance move launched after it
    Tel d; d.at = 5000; ok &= dropWindow(d, 5000, c, 0) && dropWindow(d, 5899, c, 0) && !dropWindow(d, 5900, c, 0) && !dropWindow(d, 4999, c, 0);
    ok &= !dropWindow(d, 5300, c, 5251) && dropWindow(d, 5300, c, 5250) && dropWindow(d, 5300, c, 5010) && dropWindow(d, 5300, c, 4000);   // its own launch at the press; a later one is not it
    { Cfg o; ok &= !dropWindow(d, 5100, o, 0); Tel z; ok &= !dropWindow(z, 5100, c, 0); }
    return ok; }
static inline bool selfTestRecord() {   // the flat research's records (0.22.118 GRES HIT): 0x03c00041 -75 hit, 0x03800041 -0 / -45 blocked, 0x03c00001 -FLT_MAX kill
    bool ok = true;
    ok &= codeFromRecord(0x03c00041u, -75.0f, 0.0f) == 0 && codeFromRecord(0x03800041u, -0.0f, -45.0f) == 9 && codeFromRecord(0x03800041u, 0.0f, -22.5f) == 9;
    ok &= codeFromRecord(0x03c00001u, -3.4e38f, 0.0f) == 2 && codeFromRecord(0x11c00841u, -75.0f, 0.0f) == 0 && codeFromRecord(0x03800041u, -75.0f, 0.0f) == 0;
    return ok; }
static inline bool selfTestVerdict() {
    bool ok = true; Cfg c; c.mode = M_GAME; c.waitMs = 250; Tel s; s.at = 1000; s.target = 2;
    At a; a.now = 1200; a.contactAt = 1200; a.target = 2; a.gate = true; a.planAt = 1050; bool rw = false;
    a.planCode = 9; ok &= verdict(s, a, c) == V_BLOCK;
    a.planCode = 5; ok &= verdict(s, a, c) == V_BLOCK;
    a.planCode = 7; ok &= verdict(s, a, c) == V_MISS;  a.planCode = 8; ok &= verdict(s, a, c) == V_MISS;
    for (int k : {0, 1, 2, 3, 4, 6}) { a.planCode = k; ok &= verdict(s, a, c) == V_HIT; }
    a.planCode = 10; a.guardUp = 1; ok &= verdict(s, a, c, &rw) == V_BLOCK && rw;
    a.planCode = 11; a.guardUp = 0; ok &= verdict(s, a, c, &rw) == V_HIT && rw;
    a.planCode = 11; a.guardUp = -1; ok &= verdict(s, a, c) == V_HIT;      // unknown guard: never a parry, never a block
    a.planCode = 12; ok &= verdict(s, a, c) == V_TODAY; a.planCode = -1; ok &= verdict(s, a, c) == V_TODAY;
    a.planCode = 9;
    { At x = a; x.target = 3; ok &= verdict(s, x, c) == V_TODAY; }           // another enemy than the telegraph's
    { At x = a; x.attacking = true; ok &= verdict(s, x, c) == V_TODAY; }      // it attacks: not read
    { At x = a; x.gate = false; ok &= verdict(s, x, c) == V_TODAY; }          // before our dodge after a parry: not read
    { At x = a; x.now = 1900; ok &= verdict(s, x, c) == V_TODAY; x.now = 1899; ok &= verdict(s, x, c) == V_BLOCK; }   // the window
    { At x = a; x.planAt = 900; ok &= verdict(s, x, c) == V_HOLD; x.now = 1449; ok &= verdict(s, x, c) == V_HOLD; x.now = 1450; ok &= verdict(s, x, c) == V_TODAY; }   // an old plan: wait, then today's
    { At x = a; x.planAt = 0; ok &= verdict(s, x, c) == V_HOLD; }
    { At x = a; x.planAt = 1000; ok &= verdict(s, x, c) == V_BLOCK; }        // planned the same ms as the press
    { Tel z; ok &= verdict(z, a, c) == V_TODAY; Cfg o; ok &= verdict(s, a, o) == V_TODAY; }
    return ok; }

// 0.22.174 (owner: "Only ignore the enemy's block for the enemy the player just parried UNTIL they hit them twice, or 4 seconds have passed"; "OF COURSE A PLAIN
// BLOCK SHOULD NOT OPEN IT"): one record - the enemy whose attack you last PLAIN-parried (outcome 10). Its later contacts of the same attack (within 2 s) do not
// restart it. A block opens nothing; a perfect parry keeps its own rules (not here)
struct ParOpen { const void *en = nullptr; u64 at = 0, atk = 0; int hits = 0; u64 lastSeen = 0, lastHit = 0, occurrence = 0; unsigned generation = 0; bool guardDue = false;
    u64 scene = 0, query = 0; // Only native-confirmed adult openings carry a query.
};
static inline void parNote(ParOpen &o, const void *en, u64 atk, u64 now, u64 occurrence = 0) {
    if (!en) return;
    const u64 last = o.lastSeen ? o.lastSeen : o.at;
    if (o.en == en && o.atk == atk && o.occurrence == occurrence && last && now >= last && now - last < 2000) { o.lastSeen = now; return; }
    o = ParOpen{}; o.en = en; o.atk = atk; o.occurrence = occurrence; o.at = o.lastSeen = now;
}
static inline bool parOpen(const ParOpen &o, const void *en, u64 now, int ms, int maxHits) { return en && o.en == en && o.at && now >= o.at && now - o.at < (u64)ms && o.hits < maxHits; }
static inline bool parHit(ParOpen &o, const void *en, u64 hit = 0) {
    if (!en || o.en != en || (hit && hit == o.lastHit)) return false;
    o.hits++; o.lastHit = hit; return true;
}

// 0.22.174 (owner: "Do not do the anti-stun-lock on enemies who will die"): your next blow would kill it - its health at most the blow's damage (the biggest
// plain katana blow seen on that enemy, else on any enemy, else a fallback), with a margin
static inline bool wouldDie(float hp, float estDmg, float margin = 1.15f) { return hp > 0.0f && estDmg > 0.0f && hp <= estDmg * margin; }
// 23 Nov (owner: "the enemies would sometimes cause Jin to play a finisher animation when I used to have that rule on for the guard when guard is up
// regardless of health - we need to not have that happen"). The game plays a finisher only when ITS OWN attack kills (its plan "Kill": flat, 22 Nov -
// every kill was the light attack's 25 meeting 20 health; 0.22.173 - a telegraph at 9.2 health). The blade's blow is another number (51 - 82 at the
// castle), so "your next blow would kill it" says nothing about the game's attack. A telegraph at an enemy your blow would kill is safe from a finisher
// only when the game's own light attack cannot kill it: gameDmg = what the telegraph's own hit records carried this session (0 = none seen yet - then
// only an enemy at its FULL health counts as safe).
static inline bool telNoFinisher(float hp, float fullHp, float gameDmg, float margin = 1.25f) {
    if (!(hp > 0.0f)) return false; if (gameDmg > 0.0f) return hp > gameDmg * margin; return fullHp > 0.0f && hp >= fullHp - 0.5f; }

// 0.22.174 (owner: "we need enemies to be protected during combo attacks"; "NOT windup - just during their combo, and RIGHT before their attack lands on me";
// "make sure they are still invulnerable during combos/right before attack"): your blade does NO damage to an enemy (nothing else changes - no deflect, no parry,
// no clang) while its MELEE attack is striking, during a combo's next blow (a wind-up that follows its last attack - the attack flash's combo test), or in the last
// lead ms of a wind-up whose reach time is learned. The first wind-up of an attack is open (trade hits). The perfect-parry counter and an attack you parried
// (its own rule) are not protected
enum Prot { P_NONE = 0, P_STRIKE = 1, P_COMBO = 2, P_LANDING = 3 };
struct ProtIn { int phase = 0; bool melee = false, combo = false, counter = false, parriedOpen = false, ppWindow = false; u64 wuMs = 0; int reachMs = 0, leadMs = 120, floorMs = 300;
    bool imminentOnly = false; u64 strikeAgeMs = ~u64(0);
};
// 0.22.197 (owner 2026-11-06 12:33: "no windup protection, just combo protection, which isn't even working because I can hit enemies during combo";
// "I keep missing after a perfect parry"): ONLY a combo is protected - every blow of an enemy's combo after its first (its wind-up, its strike, its end /
// recovery) and the gap of up to 700 ms after such a blow (combo = caller's gtr::inCombo). No strike protection, no "right before it lands" (P_STRIKE /
// P_LANDING are no longer returned). The enemy you perfect-parried is never protected by this rule inside the perfect parry's own window
// (parry_perfect_open_ms) - the perfect parry keeps only its own rules
// 0.22.198 (owner 12:51: "I WANT THEM TO BE INVULNERABLE RIGHT BEFORE THEY STRIKE AND THEN THROUGH THE COMBO, JUST NOT INVULNERABLE DURING THE
// WINDUP"): the wind-up is open until the last lead ms before it lands (P_LANDING, reach learned), then protected through the strike (P_STRIKE), and
// through a combo - every later blow, its recovery and up to 700 ms between blows (P_COMBO). 0.22.197's perfect-parry exemption stays
// 0.22.199 (owner 13:02: "Just leave it at 0.22.197 and comment out the changes you just made, I might return to them later"): 0.22.198 below, off
// static inline int protect(const ProtIn &p) {
//     if (!p.melee || p.counter || p.parriedOpen || p.ppWindow) return P_NONE;
//     if (p.combo) return P_COMBO;
//     if (p.phase == 2) return P_STRIKE;
//     if (p.phase == 1 && p.reachMs > 0) { int from = p.reachMs - p.leadMs; if (from < p.floorMs) from = p.floorMs; if (p.wuMs >= (u64)from) return P_LANDING; }
//     return P_NONE; }
static inline int protect(const ProtIn &p) {   // 0.22.197
    if (!p.melee || p.counter || p.parriedOpen || p.ppWindow) return P_NONE;
    // Khotun's explicit exception: only a bounded interval around the strike,
    // even on a combo blow. Never protect the full combo/recovery or a stale phase.
    if (p.imminentOnly) {
        if (p.leadMs <= 0) return P_NONE;
        if (p.phase == 2 && p.strikeAgeMs < (u64)p.leadMs) return P_STRIKE;
        const u64 reach = p.reachMs > 0 ? (u64)p.reachMs : 0;
        const u64 lead = (u64)p.leadMs;
        if (p.phase == 1 && reach && p.wuMs >= (reach > lead ? reach-lead : 0) && p.wuMs < reach+lead) return P_LANDING;
        return P_NONE;
    }
    if (p.combo) return P_COMBO;
    return P_NONE; }
// a wind-up is a combo's next blow when its previous ATTACK state (wind-up / strike) was within chainMs, or its end / recovery within gapMs
// 0.22.226 (owner 2026-11-12 17:43: "shorten the 'previous attack never reported ended and was within the last 2 s' window to 0.5 seconds"; 17:36 / 17:44: the
// 0.7 s ones halved): chainMs 2000 -> 500; the caller's gapMs 700 -> 350. The attack flash keeps its own test (aflash::judge), unchanged.
static const u64 comboChainMs = 500, comboGapMs = 350;
static inline bool comboNext(bool seen, int prevSt, u64 prevAt, u64 t, u64 gapMs, u64 chainMs = comboChainMs) { return seen && prevAt && t >= prevAt && ((prevSt == 1 || prevSt == 2) ? t - prevAt < chainMs : t - prevAt < gapMs); }
// 0.22.226 (owner: "make sure a parry/perfect parry ends a combo in the mod"): the first wind-up after you parried that enemy is a NEW attack, however soon it comes
static inline bool comboLink(bool endedByParry, bool next) { return !endedByParry && next; }

static inline bool selfTest174() {
    bool ok = true;
    { ParOpen o; const int a = 1, b = 2; ok &= !parOpen(o, &a, 1000, 4000, 2);
      parNote(o, &a, 77, 1000); ok &= parOpen(o, &a, 1000, 4000, 2) && !parOpen(o, &b, 1000, 4000, 2);   // only the parried enemy
      parHit(o, &a); ok &= parOpen(o, &a, 1500, 4000, 2); parHit(o, &a); ok &= !parOpen(o, &a, 1600, 4000, 2);   // two hits close it
      parNote(o, &a, 77, 1800); ok &= !parOpen(o, &a, 1900, 4000, 2);                                            // the same attack's later contact: no new opening
      parNote(o, &a, 78, 3000); ok &= parOpen(o, &a, 3000, 4000, 2) && parOpen(o, &a, 6999, 4000, 2) && !parOpen(o, &a, 7000, 4000, 2);   // a new parry; 4 s
      parNote(o, &b, 90, 7100); ok &= !parOpen(o, &a, 7200, 4000, 2) && parOpen(o, &b, 7200, 4000, 2); }      // another enemy parried: only it
    ok &= wouldDie(9.2f, 80.0f) && wouldDie(90.0f, 80.0f) && !wouldDie(100.0f, 80.0f) && !wouldDie(0.0f, 80.0f) && !wouldDie(50.0f, 0.0f);
    ok &= telNoFinisher(70.0f, 70.0f, 25.0f) && telNoFinisher(45.0f, 70.0f, 25.0f) && !telNoFinisher(20.0f, 70.0f, 25.0f) && !telNoFinisher(9.2f, 300.0f, 25.0f);   // 23 Nov the game's 25: 70 / 45 safe, 20 / 9.2 a finisher
    ok &= telNoFinisher(70.0f, 70.0f, 0.0f) && !telNoFinisher(45.0f, 70.0f, 0.0f) && !telNoFinisher(0.0f, 70.0f, 0.0f) && !telNoFinisher(70.0f, 0.0f, 0.0f);   // the game's damage not seen yet: full health only
    { ProtIn p; p.melee = true; ok &= protect(p) == P_NONE;
      p.phase = 2; ok &= protect(p) == P_NONE;                                  // 0.22.197 a first blow's strike: open
      p.phase = 1; ok &= protect(p) == P_NONE;                                  // a first wind-up: open
      p.reachMs = 1000; p.leadMs = 120; p.wuMs = 990; ok &= protect(p) == P_NONE; p.reachMs = 0; p.wuMs = 0;   // 0.22.197 no "right before it lands"
      p.combo = true; ok &= protect(p) == P_COMBO;                              // a combo's blow: protected (wind-up)
      p.phase = 2; ok &= protect(p) == P_COMBO; p.phase = 0; ok &= protect(p) == P_COMBO;   // its strike and the gap after it
      p.counter = true; ok &= protect(p) == P_NONE; p.counter = false;          // the perfect-parry counter: untouched
      p.phase = 2; p.ppWindow = true; ok &= protect(p) == P_NONE; p.ppWindow = false; p.phase = 0;   // the perfect-parried enemy striking: not protected
      p.ppWindow = true; ok &= protect(p) == P_NONE; p.ppWindow = false;        // the perfect-parried enemy inside its window: never protected
      p.parriedOpen = true; ok &= protect(p) == P_NONE; p.parriedOpen = false;
      p.melee = false; ok &= protect(p) == P_NONE; }                             // a bow / throw: trade hits
    ok &= comboNext(true, 2, 1000, 1499, comboGapMs) && !comboNext(true, 2, 1000, 1500, comboGapMs) && comboNext(true, 1, 1000, 1499, comboGapMs) && comboNext(true, 5, 1000, 1349, comboGapMs) && !comboNext(true, 5, 1000, 1350, comboGapMs) && !comboNext(false, 2, 1000, 1100, comboGapMs);   // 0.22.226: 0.5 s out of a wind-up / swing, 0.35 s after its end
    ok &= comboNext(true, 2, 1000, 2999, 700, 2000) && !comboNext(true, 2, 1000, 3000, 700, 2000);   // the old numbers still compute as they did when passed
    ok &= comboLink(false, true) && !comboLink(true, true) && !comboLink(false, false) && !comboLink(true, false);   // a parry ends the combo
    return ok; }
} // namespace gdg

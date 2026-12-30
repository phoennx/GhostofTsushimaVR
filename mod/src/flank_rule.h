#pragma once
// 22 Nov (owner: "there was one time I was fighting a spearmen, dodged behind him, yet when I attacked nothing happened; put in a rule
// where if the player dodges an attack and then goes to attack an enemy (NOT FROM THEIR FRONT), the attacking invulnerability is gone").
// The rule: for windowMs after the player's dodge press, a blade touch on an enemy he is NOT in front of ignores that enemy's
// attack invulnerability (its strike, its combo, the moment before its attack lands). In front of it, and without a dodge, nothing
// changes. dodge_flank 1 / dodge_flank_ms 3000 / dodge_flank_deg 60 (gotvr.ini, read only).
#include <cmath>
#include <cstdint>
namespace flank_rule {
// degrees between the enemy's level forward and the level line from it to the player: 0 = straight in front of it, 180 = behind it.
// m = the enemy's world matrix (rows forward, left, up, position; Z up). Not a number when there is no level direction.
inline float offFrontDeg(const float *m, const float *player) {
    if (!m || !player) return NAN; const float fx = m[0], fy = m[1], dx = player[0] - m[12], dy = player[1] - m[13];
    const float fl = std::sqrt(fx * fx + fy * fy), dl = std::sqrt(dx * dx + dy * dy);
    if (!std::isfinite(fl) || !std::isfinite(dl) || fl < 1.0e-4f || dl < 1.0e-4f) return NAN;
    float c = (fx * dx + fy * dy) / (fl * dl); c = c > 1.0f ? 1.0f : c < -1.0f ? -1.0f : c; return std::acos(c) * 57.2957795f; }
inline bool open(bool on, uint64_t dodgeAt, uint64_t now, uint32_t windowMs, float offFront, float minDeg) {
    return on && dodgeAt && now >= dodgeAt && now - dodgeAt <= windowMs && std::isfinite(offFront) && offFront >= minDeg; }
// 23 Nov (owner: "The dodge needs to be specific TO THE ENEMY ATTACKING JIN. ALSO MAKE SURE THAT DURING THE DODGE THE ENEMY DOESNT GET
// HIT BY THE SWORD BY ACCIDENT (IN THIS SPECIFIC CASE)"). The rule is now about ONE kind of enemy: one that was attacking the player
// when he dodged (marked in the first markMs after the dodge press). For such an enemy only:
//  - while the dodge itself plays (busyMs after the press) a blade touch on it is not delivered at all (no accidental hit in the dodge);
//  - after that, until windowMs after the press, a touch from its side or behind ignores its attack invulnerability.
// Every other enemy, and every touch without a dodge, is exactly as before. dodge_mark_ms 400 / dodge_no_hit_ms 400 (gotvr.ini, read only).
inline bool marks(uint64_t dodgeAt, uint64_t now, uint32_t markMs, bool attackingPlayer) {
    return dodgeAt && now >= dodgeAt && now - dodgeAt <= markMs && attackingPlayer; }
// 23 Nov 02:06 (owner: "WHY WERE THE FOUR TOUCHES AFTER DODGING DROPPED I TOLD YOU TO FUCKING HAVE IT KILL"): the "no hit in the dodge" part is for the
// blade being carried through the enemy by the dodge itself. realSwing = the touch comes from a swing of the player's own hand: it is never dropped
// here, and the flank part holds for it from the dodge press on (it does not wait for busyMs).
inline bool dropDuring(bool on, bool marked, uint64_t dodgeAt, uint64_t now, uint32_t busyMs, bool realSwing = false) {
    return !realSwing && on && marked && dodgeAt && now >= dodgeAt && now - dodgeAt < busyMs; }
inline bool openFor(bool on, bool marked, uint64_t dodgeAt, uint64_t now, uint32_t busyMs, uint32_t windowMs, float offFront, float minDeg, bool realSwing = false) {
    return marked && dodgeAt && now >= dodgeAt && (realSwing || now - dodgeAt >= busyMs) && open(on, dodgeAt, now, windowMs, offFront, minDeg); }
}

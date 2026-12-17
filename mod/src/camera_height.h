#pragma once
#include <cmath>
#include <cstdint>

// Animation-only height adjustment. Inputs are centimetres above the native
// player root, before any comfort correction. Tracking and root/world movement
// are deliberately outside this policy. The caller owns native action detection.
namespace camera_height {
// The mod collapses the head basis when it hides an already processed pose.
// Its retained translation can be the neck or roll-held body position, not a
// native animation observation. Never feed that output back into the filter.
inline bool nativePoseHeight(const float *head, const float *root, float unitsPerM, float &cm) {
    if (!head || !root || !std::isfinite(unitsPerM) || unitsPerM <= 0) return false;
    const float headLength2=head[0]*head[0]+head[1]*head[1]+head[2]*head[2];
    const float rootLength2=root[8]*root[8]+root[9]*root[9]+root[10]*root[10];
    if (!std::isfinite(headLength2) || headLength2 < .0001f
        || !std::isfinite(rootLength2) || rootLength2 <= 0) return false;
    const float value=head[14]*std::sqrt(rootLength2)*100.f/unitsPerM;
    if (!std::isfinite(value)) return false;
    cm=value;
    return true;
}
// Authored centimetres above the same root, before tracking scale.
// The adult armed idle sits at 145-155 cm. A genuine crouch is much
// lower and can still be held against a matching crouched reference.
inline bool stanceMatches(float raw,float saved,bool fromFoot) {
    if(!std::isfinite(raw) || !std::isfinite(saved))return false;
    if(raw>=143.f && raw<=185.f)
        return fromFoot && saved>=160.f && saved<=185.f && std::fabs(raw-saved)<=26.f;
    return std::fabs(raw-saved)<=20.f && (raw>=143.f || saved<143.f);
}
// Jin's standing head joint is about 169 authored centimetres above his root.
// Manual height shifts the normal view by the difference from that reference.
// Zero leaves the current camera, headset tracking and calibration alone.
constexpr float playerOffsetCm(float heightCm, float worldScale = 1.f) {
    // Express both the requested view height and authored standing reference
    // in physical centimetres. Scaling the world also scales that reference.
    const float scale = worldScale >= .5f && worldScale <= 2.f ? worldScale : 1.f;
    return heightCm > 0.0f && heightCm <= 230.0f ? heightCm - 169.0f * scale : 0.0f;
}

enum class Motion { Unknown, Standing, Running, Rolling, Recovery, Defense };
// Aimed items hold the pose while the running/idle corrections can still
// change. Keep the corrected posture relative to the root, before player
// offsets and tracking. A sprint can start the hold below the masked torso:
// follow that pose back up, bounded by the standing reference at acquisition.
// Never promote a crouched grab merely because movement starts during aim.
struct AimHeight {
    uint64_t rig=0;
    uint32_t scene=0,frame=0;
    float units=0,eye=0,ceiling=0,releaseFrom=0,release=0;
    bool valid=false,held=false;
    float step(uint64_t nextRig,uint32_t epoch,uint32_t tick,float scale,float dt,
               bool aim,float posture,float runningStand,float maskedHead) {
        if(!std::isfinite(posture) || !std::isfinite(scale) || !(scale>0)) {
            *this={};return posture;
        }
        if(!valid || nextRig!=rig || epoch!=scene || scale!=units || tick-frame>8u) {
            *this={};rig=nextRig;scene=epoch;units=scale;frame=tick;valid=true;eye=posture;
        }
        const float elapsed=tick!=frame && dt>0.f && std::isfinite(dt)?dt:0.f;
        frame=tick;
        if(aim) {
            if(!held) {held=true;release=0;}
            if(maskedHead>eye && ceiling>eye && std::isfinite(maskedHead))
                eye+=(std::fmin(maskedHead,ceiling)-eye)*(-std::expm1(-elapsed/.06f));
            return eye;
        }
        ceiling=runningStand;
        if(held) {held=false;release=eye>posture?1.f:0.f;releaseFrom=eye;}
        else release=std::fmax(0.f,release-elapsed/.15f);
        // Let the ordinary filter catch up to the shown body after put-back.
        // Never feed the held eye back into the animation or learned height.
        const float weight=release*release*(3.f-2.f*release);
        return eye=posture+weight*std::fmax(0.f,releaseFrom-posture);
    }
};
// The wounded adult's upright-idle correction is not an avatar height scaler.
// A new rig/incarnation drops its old correction immediately, including a child
// loading into a standing action while the adult correction was fully applied.
struct IdleLift {
    uint64_t epoch=0,at=0;
    float amount=0;
    float step(uint64_t nextEpoch,uint64_t now,bool adult,bool standingOrDefense,
               int mode,float speedMs,float eyeCm) {
        if(epoch!=nextEpoch){*this={};epoch=nextEpoch;}
        float want=0;
        if(adult && standingOrDefense && mode==1 && speedMs<.3f &&
           std::isfinite(eyeCm) && eyeCm>120.f && eyeCm<169.f)
            want=std::fmin(10.f,169.f-eyeCm);
        const float dt=at && now>=at?std::fmin(.1f,(now-at)*.001f):0.f;
        at=now;
        amount+=(want-amount)*(-std::expm1(-dt/.3f));
        return amount>.05f?amount:0.f;
    }
};
// Defense: the native reaction to a contact the player blocked or parried. The game's
// block / parry animation dips Jin's head; the player defended with a real blade and did
// not duck (owner, 2026-11-12: "parrying some attacks caused my height to drop (following
// the regular game's animation) which I don't want - keep the height consistent when
// parrying"). The eyes keep the level they had on the tick before the reaction began.
// outcome: the game's contact outcome (9 block, 10 parry, 11 perfect parry - its slow motion
// stretches the reaction in real time).
inline uint32_t defenseWindowMs(int outcome, uint32_t baseMs) {
    return outcome == 11 ? baseMs * 2u : outcome == 9 ? baseMs * 2u / 3u : baseMs;
}
inline bool defenseActive(uint64_t nowMs, uint64_t contactMs, int outcome, uint32_t baseMs) {
    return baseMs && contactMs && nowMs >= contactMs && nowMs - contactMs < defenseWindowMs(outcome, baseMs);
}
// Calibration belongs to the skeleton/scale, not the current camera
// filter. Menus can reset the latter while the same player resumes mid-run.
struct Reference {
    uintptr_t owner=0; float units=0,cm=0; bool valid=false;
    void bind(uintptr_t nextOwner,float nextUnits) {
        if(owner!=nextOwner || units!=nextUnits) {
            *this={};owner=nextOwner;units=nextUnits;
        }
    }
    void remember(float value,Motion motion) {
        if(owner && motion==Motion::Standing && std::isfinite(value)) {cm=value;valid=true;}
    }
    const float* get()const{return valid?&cm:nullptr;}
};
struct Config {
    float runScale = 1.f / 3.f;
    float rollScale = 1.f / 3.f;
    float transitionSeconds = .15f;
    // Running: the posture (mean) drop is scaled, the gait bob around it is kept 1:1.
    // The bob is the filtered height minus a short low-pass of it, LIMITED to the size a
    // stride really has in this signal (live traces: 1.0-1.5 cm peak to peak after the
    // camera's own vertical smoothing). Anything larger is posture and is scaled at once.
    // An unbounded low-pass posture lagged the sprint's 35 cm rise out of its start crouch
    // by up to 12 cm and lifted the view back to walking height while the body was still
    // down (armed-run-height-1.log) - the owner's "running raises my headset".
    float gaitSeconds = .25f;       // low-pass that separates a stride from posture
    float gaitLimitCm = 2.5f;       // excursions from the low-pass at or beyond this are posture, not a stride
    // A correction whose observations stopped fades out over these camera frames
    // (after a short grace) instead of staying applied forever.
    uint32_t staleGraceFrames = 2, staleFadeFrames = 18;
    // Defense: the share of the reaction's dip that is still shown (0 = none: the eye level
    // is held), how quickly a held level is let go once the reaction is over, and the most
    // that is ever held (a knock-down inside the window is not hidden).
    float defenseScale = 0.f, defenseReleaseSeconds = .35f, defenseMaxLiftCm = 45.f;
};
struct State {
    bool haveReference = false, haveFrame = false;
    uint32_t frame = 0, epoch = 0;
    float referenceCm = 0, amount = 0;
    float continuityGain = 1;
    float previousFilteredCm = 0, rollEntryOffsetCm = 0;
    // postureOffsetCm = (posture estimate) - (filtered height) at the last tick: the part of
    // the filtered signal that is gait bob, NOT posture. Zero outside running (after a fade).
    float postureOffsetCm = 0, stageCm = 0, runSeconds = 0;
    Motion previousMotion = Motion::Unknown;
    // Defense hold: the eye level on the tick before the reaction, and the lift that keeps it.
    float defenseHoldCm = 0, defenseLiftCm = 0;

    static float unit(float x) { return std::fmax(0.f, std::fmin(1.f, x)); }
    static float blend(float dt, float seconds) {
        return seconds > 0 ? -std::expm1(-dt / seconds) : 1.f;
    }
    // Exactly one advance per accepted native pose tick, not per camera read.
    // A missing/unknown pose cannot establish a standing reference.
    void observe(uint32_t nextFrame, uint32_t nextEpoch, float dt,
                 float nativeCm, float filteredCm, Motion motion, const Config& config,
                 const float* standingReference=nullptr) {
        if (!std::isfinite(nativeCm) || !std::isfinite(filteredCm) || !std::isfinite(dt) || dt < 0) return;
        if (haveFrame && epoch == nextEpoch && frame == nextFrame) return;
        const bool sameEpoch = haveFrame && epoch == nextEpoch;
        const bool continuous = sameEpoch && uint32_t(nextFrame-frame) <= 8u;
        const uint32_t gap = nextFrame-frame;
        if(sameEpoch && gap>config.staleGraceFrames && gap<0x80000000u && standingReference) {
            const uint32_t over=gap-config.staleGraceFrames;
            const float retained=config.staleFadeFrames && over<config.staleFadeFrames
                ? 1.f-float(over)/float(config.staleFadeFrames) : 0.f;
            continuityGain*=retained;
        }
        const float previousEyeCm = previousFilteredCm + lift(previousFilteredCm);
        if (!continuous) {
            haveReference = false;
            amount = 0;
            rollEntryOffsetCm = 0;
            postureOffsetCm = 0; runSeconds = 0;
            previousMotion = Motion::Unknown;
            defenseLiftCm = 0;
        }
        haveFrame = true; frame = nextFrame; epoch = nextEpoch;
        dt = std::fmin(dt, .2f);
        if(!sameEpoch)continuityGain=1;
        else continuityGain+=(1-continuityGain)*blend(dt,config.transitionSeconds);
        if(!haveReference && standingReference && std::isfinite(*standingReference)) {
            referenceCm=*standingReference;haveReference=true;
        }
        if (motion == Motion::Standing) {
            if (!haveReference) { referenceCm = nativeCm; haveReference = true; }
            else referenceCm += (nativeCm-referenceCm)*blend(dt, 2.f);
        }
        // Posture versus gait. Only a running gait has a bob to keep; every other motion
        // lets the remembered bob offset fade so nothing steps at the transition.
        if (!continuous) stageCm = filteredCm;
        else stageCm += (filteredCm - stageCm) * blend(dt, config.gaitSeconds);
        if (motion == Motion::Running && haveReference) {
            if (!continuous || previousMotion != Motion::Running) runSeconds = 0;
            runSeconds += dt;
            // A stride-sized excursion passes; it is windowed to nothing as it approaches the
            // limit, so a real posture change (sprint start, stopping) is all posture - no lag.
            const float limit = config.gaitLimitCm, excursion = filteredCm - stageCm;
            const float ratio = limit > 0 ? excursion / limit : 2.f;
            postureOffsetCm = std::fabs(ratio) < 1.f ? -excursion * (1.f - ratio * ratio) : 0.f;
        } else {
            postureOffsetCm *= 1.f - blend(dt, config.transitionSeconds);
            runSeconds = 0;
        }
        float desired = 0;
        if (haveReference && motion == Motion::Running) desired = 1.f-unit(config.runScale);
        if (haveReference && motion == Motion::Rolling) desired = 1.f-unit(config.rollScale);
        if (motion == Motion::Running || motion == Motion::Rolling) {
            // Follow the native drop immediately. The roll-entry guard below
            // handles the separate case where the preceding dodge already lowered the view.
            amount = desired;
        } else if (motion == Motion::Recovery || motion == Motion::Standing) {
            // Keep an existing correction through the native stopping pose.
            // Recovery alone must never enable it for an ordinary walk.
            if (motion == Motion::Standing && filteredCm >= referenceCm) amount = 0;
        } else {
            amount += (0-amount)*blend(dt, config.transitionSeconds);
        }

        if (amount == 0) {
            rollEntryOffsetCm = 0;
        } else if (continuous && ((motion == Motion::Rolling
                   && (previousMotion != Motion::Rolling || (rollEntryOffsetCm > 0 && filteredCm <= previousFilteredCm)))
                   // Entering a run from a walk: switching the correction on must not step the view up.
                   || (motion == Motion::Running && previousMotion != Motion::Running))) {
            // A confirmed roll can begin partway down from an ordinary dodge.
            // Do not add an upward step at entry. The target catches up as the
            // animation drops, while any existing upward motion can continue.
            const float limit = previousEyeCm + std::fmax(0.f, filteredCm - previousFilteredCm);
            rollEntryOffsetCm = std::fmax(0.f, filteredCm + requestedLift(filteredCm) - limit);
        } else {
            rollEntryOffsetCm *= 1.f - blend(dt, config.transitionSeconds);
        }
        if (motion == Motion::Defense) {
            // The level to keep is what the eyes showed one tick earlier - whatever lift was
            // already applied (a run that ends in a parry) is part of it, so nothing steps.
            if (!continuous || previousMotion != Motion::Defense) defenseHoldCm = continuous ? previousEyeCm : filteredCm;
            const float wanted = std::fmax(0.f, defenseHoldCm - filteredCm) * (1.f - unit(config.defenseScale));
            defenseLiftCm = std::fmin(wanted, std::fmax(0.f, config.defenseMaxLiftCm));
        } else {
            defenseLiftCm *= 1.f - blend(dt, config.defenseReleaseSeconds);
            if (defenseLiftCm < .01f) defenseLiftCm = 0;
        }
        previousFilteredCm = filteredCm;
        previousMotion = motion;
    }

    float requestedLift(float filteredCm) const {
        return std::fmax(0.f, referenceCm - (filteredCm + postureOffsetCm)) * amount * continuityGain;
    }
    // Pure output channel: never feed this lift into nativeCm, the existing
    // animation filter, standing calibration, or stand-tall/leg IK.
    float lift(float uncorrectedFilteredCm) const {
        if (!std::isfinite(uncorrectedFilteredCm)) return 0;
        // The Defense hold needs no standing reference: it keeps a level the eyes already had.
        const float held = defenseLiftCm * continuityGain;
        if (!haveReference) return held;
        return std::fmax(held, std::fmax(0.f, requestedLift(uncorrectedFilteredCm) - rollEntryOffsetCm));
    }
    // The camera's read: the same lift while observations are fresh; once they stop (the
    // observer lost its node / frame match, a load, another epoch) the lift fades over
    // staleFadeFrames and is zero in another epoch. Pure: it changes no state.
    float lift(float uncorrectedFilteredCm, uint32_t cameraFrame, uint32_t cameraEpoch, const Config& config) const {
        if (!haveFrame || cameraEpoch != epoch) return 0;
        const uint32_t age = cameraFrame - frame;
        if (age > 0x80000000u) return lift(uncorrectedFilteredCm);   // a camera read older than the tick: not stale
        if (age <= config.staleGraceFrames) return lift(uncorrectedFilteredCm);
        const uint32_t over = age - config.staleGraceFrames;
        if (config.staleFadeFrames == 0 || over >= config.staleFadeFrames) return 0;
        return lift(uncorrectedFilteredCm) * (1.f - float(over) / float(config.staleFadeFrames));
    }
};
}

// Run the same gesture and hip-rail calculations as the mod at both full and paired cadence.
#include "flame.h"
#include "sword.h"
#include <cstdio>
#include <initializer_list>

static int failed = 0;
static void check(bool ok, const char* what) {
    if (!ok && ++failed <= 10) std::printf("FAIL %s\n", what);
}
static flm::In sample(float along, float away, float grip, unsigned ms) {
    flm::In in{};
    const float towardHilt[3] = {0.f, 0.f, -1.f};
    in.guard[2] = 50.f;
    flm::bladeTip(in.tip, in.guard, towardHilt, 72.f);
    in.hand[2] = in.guard[2] + along;
    in.hand[0] = away;
    in.grip = grip;
    in.handOk = in.drawnInRight = in.available = true;
    in.t = ms;
    return in;
}

static void gesture(int stepMs) {
    flm::Cfg cfg{};
    flm::Out out{};
    flm::Sys sys{};
    auto tick = [&](flm::In in) { sys.step(in, cfg, out); };
    // The two successful drags, the distal part, and a reverse pass.
    for (bool reverse : {false, true}) {
        for (bool second : {false, true}) {
            const float along = reverse ? 62.f : second ? 15.4f : 8.8f;
            const float offset = reverse ? 7.7f : second ? 4.2f : 5.4f;
            tick(sample(along, offset, 0.f, 0));
            tick(sample(along, offset, .52f, 1));
            check(out.reserve && !out.onRail, "blade has priority during a nearby squeeze");
            tick(sample(along, offset, .85f, 2));
            check(out.reserve && out.onRail && !out.ignite, "fresh squeeze takes the blade");
            int lit = 0;
            for (int ms = stepMs; ms <= 900; ms += stepMs) {
                const float drag = fminf(1.f, float(ms) / (second ? 375.f : 485.f)) * (second ? 33.3f : 33.f);
                tick(sample(along + (reverse ? -drag : drag), second ? 6.5f : 13.8f, 1.f, ms+2));
                if (out.ignite) {
                    ++lit;
                    check(drag >= 24.999f && out.reserve && out.released, "only light after full travel");
                }
            }
            check(lit == 1 && !out.reserve, "one activation per grip");
        }
    }
    for (int variant = 0; variant < 14; ++variant) {
        sys = {};
        flm::In in = sample(18, 10, 1, 1000);
        if (variant == 1) in.hand[2] = 46.f;  // hilt
        if (variant == 2) in.hand[2] = 118.f; // tip exclusion
        if (variant == 3) in.hand[0] = 14.f; // too far
        if (variant == 4) in.available = false;
        if (variant == 5) in.onSheathRail = true;
        if (variant == 6) in.twoHand = true;
        if (variant == 7) in.onWipeRail = true;
        if (variant == 8) in.riding = true;
        if (variant == 9) in.drawnInRight = false;
        if (variant == 10) in.lit = true;
        tick(in);
        check(!out.onRail && !out.reserve && !out.bladeHeld, "rejected outside press reserves nothing");
        if (variant == 11) sys.cancel();
        if (variant == 12) { in.handOk = false; tick(in); }
        tick(sample(18, 7.9f, 1, 1000 + (variant == 13 ? 121 : stepMs * 2)));
        check(!out.onRail && !out.reserve && !out.bladeHeld, "a rejected press cannot catch on subsequent entry");
    }
    sys = {};
    tick(sample(22, 10, 1, 1000));
    tick(sample(22, 7, .2f, 1010));
    check(!out.reserve && !out.onRail, "release leaves the hand free");
    tick(sample(22, 7, 1, 1020));
    check(out.onRail, "fresh grip after release");
    tick(sample(57, 50, 1, 1050));
    check(!out.reserve && !out.ignite && out.released, "slip cannot light");
}

static void rails(int hz, bool alt) {
    const float D = 3.14159265f / 180.f;
    auto catchAt = [&](float y, float angle, float speed, float inward, bool combat, bool held, bool reserve) {
        sword::Sys sys{};
        sword::In in{};
        sword::Cfg cfg{};
        sword::Out out{};
        sys.state = sword::S_DRAWN;
        sys.onHilt = in.valid[0] = in.valid[1] = in.bladeOk = true;
        sys.s = cfg.bladeCm;
        in.grip[1] = 1.f;
        in.noSheath = in.leftBusy = reserve;
        in.unitsPerCm = 1.f;
        in.dt = 1.f / hz;
        cfg.sheathTipCm = 36.f;
        cfg.sheathDeg = 80.f;
        cfg.sheathOutCm = 24.f;
        cfg.mouthAx = 0.f;
        in.unassistedTipCm = 12.f;
        in.combatBaseDeg = combat ? 55.f : 0.f;
        in.axis[0] = in.axis2[0] = 1.f;
        in.axis[2] = in.axis2[2] = 0.f;
        in.alt = alt;
        in.mouth2[1] = 150.f;
        in.hand[1][0] = 90.f;
        sys.onSheath = held;
        in.grip[0] = held || reserve ? 1.f : 0.f;
        in.hand[0][0] = cfg.leftAx;
        in.dir[0] = cosf(angle*D);
        in.dir[1] = sinf(angle*D);
        in.dir[2] = 0.f;
        for (float delta : {2.f*speed*100.f*in.dt, 0.f}) {
            in.tip[0] = 3.f + delta*cosf(inward*D);
            in.tip[1] = (alt ? 150.f : 0.f) + y + delta*sinf(inward*D);
            sys.step(in, cfg, out);
        }
        const auto &t = alt ? sys.tipB : sys.tipA;
        check(fabsf(t.spd - speed*100.f) < .02f && fabsf(t.deg-angle) < .02f, "replay speed and angle");
        if (reserve) check(!sys.onSheath, "a blade grip cannot also take the case");
        return sys.state == sword::S_SHEATHING;
    };
    // The old radii must admit the two logged cases, or this is not a useful regression.
    check(catchAt(35.8f,71,.9f,9,false,false,false), "first baseline");
    check(catchAt(34,78,1,14,false,false,false), "second baseline");
    check(!catchAt(35.5f,70.5f,.9f,9,true,false,false), "first off-axis graze");
    check(!catchAt(33.5f,77.5f,1,14,true,false,false), "second off-axis graze");
    check(catchAt(35.8f,54,1,14,true,false,false), "aligned combat assistance remains");
    check(catchAt(31,78,1,14,true,false,false), "most of the extra reach remains at steep angles");
    check(catchAt(11,37,2.2f,34,true,true,false), "deliberate held return");
    check(catchAt(35.8f,78,1,14,true,true,false), "full held assistance");
    check(!catchAt(9,30,1,14,true,false,true), "no automatic return on flame grip");
}
int main() {
    check(flm::selfTest(), "existing flame tests");
    for (int hz : {20,30,36,40,45,50,60,72,80,90,100,120,144,165}) {
        gesture((1000+hz/2)/hz);
        rails(hz, false);
        rails(hz, true);
    }
    std::printf("Way of the Flame and assisted sheath replay, 14 cadences, both rails: %d failures\n", failed);
    return failed ? 1 : 0;
}

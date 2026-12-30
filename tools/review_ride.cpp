// ride_grip_reins / ride_charge_gesture: the reins in either hand or both, beside the items and the charge they share the grips with.
// Built like bow_reach_test.cpp (C++17, no game, no headset). The pickup edge, the bow, the horse charge, the reins and the rein placement are the real
// headers. Rig::poll repeats the ORDER of vrinput.h build() by hand (it is not extracted from it), mounted_charge_test.py keeps driving the real block.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "../mod/src/bow.h"
#include "../mod/src/input_context.h"
#include "../mod/src/rein_follow.h"
#include "../mod/src/ride_grip_reins.h"
#include "../mod/src/sword.h"

static int failed = 0, checks = 0;
static void expect(bool ok, const char *what, int line) { checks++; if (!ok) { failed++; std::printf("FAIL line %d: %s\n", line, what); } }
#define CHECK(x) expect((x), #x, __LINE__)
enum { L = 0, R = 1, None = 0, Left = 1, Right = 2, Both = 3 };

struct Hand { unsigned poseValid = 21; float squeeze = 0, p[3] = {0, 0, 0}; };
struct Rig {
    bool on = true, gesture = false;                    // the two settings
    bool lbBound = false, allowed[2] = {true, true};    // left_grip=lb (none otherwise); a grip bound to something else takes no reins
    bool menu = false, thrown[2] = {false, false}, sheath = false;   // a menu is open, a throwable is in that hand, the sheath offers itself
    bool drawn = false, onHilt = false;                 // the katana is out, or the right hand is on its hilt
    float hiltCm = 10.0f;                               // the hilt's reach now (it grows with speed); its own is 10 cm
    bool seen = true;                                   // the pose job says that the reins can be reached
    int mode = 15; std::uint64_t now = 100000; float rest[3] = {0.0f, 0.95f, -0.35f}, hilt[3] = {-0.15f, 0.95f, -0.18f};
    Hand hd[2]; grab_zone::Pad pad; bow::Cfg cfg; bow::In bi{}; bow::Sys bows; bool bowHeld = false; float hiltGrip = 0; int starts = 0;
    input_context::HorseCharge horse; ride_reins::Reins reins; int held = None;   // held: what the pose jobs see, one poll old
    Rig(bool reinsOn, bool gestureOn = false) : on(reinsOn), gesture(gestureOn) {
        bi.head[1] = 1.7f; bi.headQ[3] = 1.0f; bi.allowed = bi.haveBow = true; bi.arrows = 20; bi.dt = 0.011f; away(L); away(R); }
    void at(int h, float x, float y, float z) { hd[h].p[0] = x; hd[h].p[1] = y; hd[h].p[2] = z; }
    void away(int h) { at(h, h ? 0.35f : -0.35f, 1.2f, -0.45f); }
    void saddle(int h) { at(h, rest[0] + (h ? -0.05f : 0.05f), rest[1], rest[2]); }
    void shoulder() { float s[3]; bow::shoulder(bi, cfg, 0, s); at(L, s[0], s[1], s[2]); }
    // One pad poll with both grips. other: another control holds LB. Returns whether the game sees LB.
    bool poll(float gripL, float gripR, bool other = false) {
        now += 11; hd[L].squeeze = gripL; hd[R].squeeze = gripR; bool lb = other;
        const unsigned press = pad.read(hd, true, true, now, cfg.gripOn, cfg.gripOff);
        const bool riding = mode == 15;
        if (!riding || menu) horse = {};
        if (on && menu) reins.drop();
        if (menu) { held = reins.held(); return lb; }
        if (gripL > 0.6f && !(on && reins.grip[L].used) && lbBound && !riding) lb = true;
        for (int k = 0; k < 3; k++) bi.hand[0][k] = hd[L].p[k];
        bi.valid[0] = (hd[L].poseValid & 1u) != 0; bi.grip[0] = gripL; bi.permitPress[0] = (press & 1u) != 0; if (drawn || onHilt) bi.permitPress[0] = false;
        bow::Out bo; bows.step(bi, cfg, bo); bowHeld = bo.aimHold;
        // the pose job: how near each drawn hand is to the reins, at rest or in the other hand
        auto model = [](const float p[3], float out[3]) { out[0] = -p[2]; out[1] = -p[0]; out[2] = p[1]; };
        float cm[2], wrists[2][3], saddle[3]; model(rest, saddle);
        for (int h : {L, R}) model(hd[h].p, wrists[h]);
        const bool pair = allowed[L] && allowed[R] && (hd[L].poseValid & hd[R].poseValid & 5u) == 5u;
        ride_reins::pickupCm(wrists, saddle, held, .01f, pair, cm);
        // the game thread: direct hilt pickup or reins, without a speed bonus in the overlap
        const float toHilt = ride_reins::reinsCm(hd[R].p, hilt, nullptr, 0.01f); const bool reinsNear = on && allowed[R] && seen && ride_reins::Seat::riding(mode) && !drawn && !onHilt && ride_reins::reinsFirst(cm[R], toHilt, 10.0f), hover = toHilt < hiltCm;
        if (!onHilt && !drawn && hover && !reinsNear && (press & 2u)) onHilt = true;
        if (onHilt && !drawn && gripR < cfg.gripOff) onHilt = false;
        bool charge = false;
        if (on) {
            ride_reins::In ri; ri.tick = now; ri.mode = mode; ri.seen = seen; ri.bowReach = bi.valid[0] && bow::bowReach(bi, cfg); ri.gesture = gesture; ri.off = cfg.gripOff; ri.headY = bi.head[1]; ri.side[0] = 1; ri.room = 1;
            for (int h = 0; h < 2; h++) { ride_reins::HandIn &i = ri.hand[h]; i.allowed = allowed[h]; i.tracked = (hd[h].poseValid & 5u) == 5u; i.press = (press & (1u << h)) != 0;
                i.reach = seen && cm[h] <= ride_reins::ReachCm; i.itemReach = h ? hover && !reinsNear : ri.bowReach || (i.press && sheath);
                i.otherOwner = bowHeld || thrown[h] || (h && (onHilt || drawn)); i.squeeze = hd[h].squeeze; i.ns = (std::int64_t)now * 1000000; for (int k = 0; k < 3; k++) i.pos[k] = hd[h].p[k]; }
            const auto ro = reins.step(ri); starts += ro.started;
            if (ro.ownsGrip) horse = {};
            charge = ro.charge; }
        if (riding) {
            const bool reserved = !bi.valid[0] || bow::bowReach(bi, cfg) || bowHeld;
            if (reserved) lb = false;
            if (horse.step(!reserved && !thrown[L], gripL, cfg.gripOn, cfg.gripOff)) lb = true; }
        if (charge) lb = true;
        held = reins.held(); return lb; }
    bool poll1(int h, float grip, bool other = false) { return h ? poll(hd[L].squeeze, grip, other) : poll(grip, hd[R].squeeze, other); }
    // Open the hands of `with`, bring them to the saddle and close them there.
    bool take(int with) { for (int h = 0; h < 2; h++) if (with & (1 << h)) { saddle(h); poll1(h, 0); poll1(h, 1); } return (held & with) == with; }
    // One slap: from rest 25 cm down at 2.5 m/s and still, then slowly up again. Returns the number of polls with LB from the stroke on.
    int slap(int h, int still) { const float y = hd[h].p[1]; int n = 0; for (int i = 0; i < 2; i++) poll(hd[L].squeeze, hd[R].squeeze);
        for (int i = 1; i <= 9; i++) { hd[h].p[1] = y - 0.0275f * (float)i; n += poll(hd[L].squeeze, hd[R].squeeze); }
        for (int i = 0; i < still; i++) n += poll(hd[L].squeeze, hd[R].squeeze);
        while (hd[h].p[1] < y - 0.001f) { hd[h].p[1] = std::fmin(y, hd[h].p[1] + 0.005f); n += poll(hd[L].squeeze, hd[R].squeeze); }
        return n; }
    // The gallop motion: the hands of `with` pump 20 cm down and up twice a second, then rest for `still` polls. Returns the number of polls with LB; gaps
    // counts how often it went away while they were pumping.
    int gaps = 0;
    int gallop(int with, int pumps, int still) { float y[2] = {hd[L].p[1], hd[R].p[1]}; int n = 0; bool was = false; gaps = 0;
        for (int i = 0; i <= 45 * pumps; i++) { for (int h = 0; h < 2; h++) if (with & (1 << h)) hd[h].p[1] = y[h] - 0.1f * (1.0f - std::cos(6.2831853f * (float)i / 45.0f));
            const bool lb = poll(hd[L].squeeze, hd[R].squeeze); n += lb; gaps += was && !lb; was = lb; }
        for (int i = 0; i < still; i++) n += poll(hd[L].squeeze, hd[R].squeeze);
        return n; }
};

static void off() {   // ride_grip_reins=0: the charge as it was, also beside the reins, and nothing is ever held
    Rig r(false); r.saddle(L); CHECK(!r.poll(1, 0)); CHECK(!r.poll(0, 0)); CHECK(r.poll(0.9f, 0)); CHECK(r.poll(0.45f, 0)); CHECK(!r.poll(0.1f, 0)); CHECK(!r.held);
    r.away(L); CHECK(r.poll(1, 0)); r.shoulder(); CHECK(!r.poll(1, 0, true)); r.away(L); CHECK(!r.poll(1, 0)); CHECK(!r.poll(0, 0)); CHECK(r.poll(1, 0));
    r.lbBound = true; r.mode = 2; CHECK(r.poll(1, 0)); r.mode = 1; CHECK(r.poll(1, 0)); CHECK(!r.poll(0, 0));   // left_grip=lb off the horse
    CHECK(!r.reins.grip[L].used && !r.reins.last);
    Rig s(false, true); s.saddle(R); s.poll(0, 0); CHECK(!s.poll(0, 1)); CHECK(!s.held && s.slap(L, 40) == 0 && s.gallop(Both, 4, 40) == 0); s.away(L); CHECK(s.poll(1, 1)); }   // the gesture without the reins option: the grip as before

static void taking() {
    for (int h = 0; h < 2; h++) { const int mine = 1 << h; Rig r(true); r.saddle(h); r.hd[h].squeeze = 1;
        for (int i = 0; i < 50; i++) { CHECK(!r.poll1(h, 1)); CHECK(!r.held); }   // mounted with the grip closed: the reins stay loose
        r.poll1(h, 0); r.away(h); CHECK(r.poll1(h, 1) == (h == L)); CHECK(!r.held);   // away from the saddle the left grip still asks for the charge, the right one never did
        r.saddle(h); CHECK(r.poll1(h, 1) == (h == L)); CHECK(!r.held); CHECK(!r.poll1(h, 0));   // and carrying it to the reins does not take them
        CHECK(!r.poll1(h, 1)); CHECK(r.held == mine); for (int i = 0; i < 500; i++) CHECK(!r.poll1(h, 1));
        CHECK(r.poll1(h, 1, true)); r.away(h); CHECK(!r.poll1(h, 0.5f)); CHECK(r.held == mine);     // LB from another control is its own
        if (h == L) { r.shoulder(); CHECK(!r.poll1(h, 1, true)); CHECK(r.held == mine && !r.bowHeld); }   // held reins passing the shoulder do not become the bow
        r.away(h); CHECK(!r.poll1(h, 1)); CHECK(!r.poll1(h, 0)); CHECK(!r.held); CHECK(r.poll1(h, 1) == (h == L)); CHECK(!r.held); }
    // the right hand alone keeps the left grip's old charge while the gesture is off, and never charges itself
    Rig r(true); CHECK(r.take(Right)); r.away(L); CHECK(!r.poll(0, 1)); CHECK(r.poll(1, 1)); CHECK(r.held == Right); CHECK(!r.poll(0, 1)); }

static void bothHands() {
    for (int a = 0; a < 2; a++) { const int b = 1 - a; Rig r(true);
        CHECK(r.take(1 << a)); CHECK(r.held == 1 << a); CHECK(r.take(1 << b)); CHECK(r.held == Both); for (int i = 0; i < 50; i++) CHECK(!r.poll(1, 1));
        r.away(a); r.away(b); CHECK(!r.poll(1, 1)); CHECK(r.held == Both);                         // both carried off
        CHECK(!r.poll1(a, 0)); CHECK(r.held == 1 << b); CHECK(!r.poll1(b, 0)); CHECK(!r.held);      // each lets go on its own, either first
        // from hand to hand away from the saddle: the free hand takes them out of the one that holds them
        CHECK(r.take(1 << a)); r.at(a, 0.1f, 1.4f, -0.5f); r.poll1(b, 0); r.at(b, 0.2f, 1.4f, -0.5f); CHECK(!r.poll1(b, 1)); CHECK(r.held == Both); CHECK(!r.poll1(a, 0)); CHECK(r.held == 1 << b);
        r.poll1(b, 0); CHECK(!r.held); r.poll1(b, 1); CHECK(!r.held); r.poll1(b, 0);                   // nobody holds them up there any more: they are back at the saddle
        r.away(b); r.at(a, 0.1f, 1.4f, -0.5f); r.poll1(a, 1); CHECK(!r.held); }
    Rig r(true); r.saddle(L); r.saddle(R); r.poll(0, 0); CHECK(!r.poll(1, 1)); CHECK(r.held == Both); CHECK(!r.poll(0, 0)); CHECK(!r.held);   // both at once
    for (int with : {Left, Right, Both}) { Rig t(true); CHECK(t.take(with)); t.mode = 1; t.poll(t.hd[L].squeeze, t.hd[R].squeeze); CHECK(!t.held); t.mode = 15;   // off and on again: always loose
        for (int i = 0; i < 30; i++) { CHECK(!t.poll(t.hd[L].squeeze, t.hd[R].squeeze)); CHECK(!t.held); } CHECK(t.take(with)); }
    Rig k(true); k.allowed[L] = false; CHECK(!k.take(Left)); CHECK(!k.held); CHECK(k.take(Right)); CHECK(k.held == Right);   // a grip with another job
    Rig m(true); m.allowed[R] = false; CHECK(!m.take(Right)); CHECK(m.take(Left)); CHECK(m.held == Left); }

// The headset hands are in LOCAL metres (right, up, back). Test with open
// hands astride the saddle, not two wrists almost on top of the same point.
static void spreadHands() {
    auto spread = [](Rig &r, float halfSpan, float lift) {
        for (int h : {L, R}) r.at(h, h ? halfSpan : -halfSpan, r.rest[1] + lift, r.rest[2]);
    };
    for (int first : {L, R}) {
        Rig r(true, true); spread(r, .24f, .12f); r.poll(0, 0);
        CHECK(!r.poll1(first, 1) && r.held == (1 << first));
        CHECK(!r.poll1(1-first, 1) && r.held == Both);
        CHECK(!r.poll1(first, 0) && r.held == (1 << (1-first)));
        CHECK(!r.poll1(1-first, 0) && r.held == None);
        // The first fist is raised well clear of the saddle. Its partner
        // joins on its own side of the horse at the height of that fist.
        CHECK(r.take(1 << first)); spread(r, .19f, .32f); r.poll1(first, 1);
        CHECK(!r.poll1(1-first, 1) && r.held == Both);
        CHECK(!r.poll1(first, 0) && r.held == (1 << (1-first)));
        CHECK(!r.poll(0, 0) && !r.held);
        // Carrying a squeeze in from outside the reach is never a pickup.
        CHECK(r.take(1 << first)); r.away(1-first); r.poll1(1-first, 1);
        spread(r, .19f, .32f); r.poll(1, 1); CHECK(r.held == (1 << first));
        r.poll1(1-first, 0); r.allowed[1-first] = false;
        CHECK(!r.poll1(1-first, 1) && r.held == (1 << first));
    }
    Rig pair(true, true); spread(pair, .24f, .12f); pair.poll(0, 0);
    CHECK(!pair.poll(1, 1) && pair.held == Both && !pair.starts);
    CHECK(!pair.poll(0, 0) && !pair.held);
    spread(pair, .42f, 0); pair.poll(1, 1); CHECK(!pair.held);
    Rig lone(true, true); lone.at(L, -.24f, lone.rest[1]+.12f, lone.rest[2]);
    lone.poll(0, 0); lone.poll(1, 0); CHECK(!lone.held);
}

static void jumping() {
    for (int with : {Left, Right, Both}) { const float l = with & Left ? 1.0f : 0.0f, q = with & Right ? 1.0f : 0.0f; const int one = with & Left ? L : R;
        Rig r(true); r.lbBound = true; CHECK(r.take(with));
        for (int m : {2, 3, 15}) { r.mode = m; for (int i = 0; i < 40; i++) { CHECK(!r.poll(l, q)); CHECK(r.held == with); } }   // 15 -> 2 -> 3 -> 15
        r.mode = 1; for (int i = 0; i < 40; i++) CHECK(!r.poll(l, q)); CHECK(!r.held);   // off the horse: let go, and that squeeze is not LB on foot
        CHECK(!r.poll(0, 0)); CHECK(r.poll(l, q) == (l > 0)); r.poll(0, 0);               // the next one is
        r.saddle(one); r.poll(l, q); CHECK(!r.held); r.mode = 15; r.poll(l, q); CHECK(!r.held); r.poll(0, 0);   // pressed on foot, then mounted
        CHECK(r.take(with)); r.mode = 2; for (int i = 0; i < 240; i++) r.poll(l, q); CHECK(!r.held);   // 2.6 s away from the saddle is no jump
        for (int m : {6, 8, 10}) { r.mode = 15; CHECK(r.take(with)); r.mode = m; r.poll(l, q); CHECK(!r.held); } } }

static void tracking() {
    for (int h = 0; h < 2; h++) for (unsigned lost : {16u, 17u}) { const int mine = 1 << h;   // no pose at all; a pose the runtime only guesses
        Rig r(true); CHECK(r.take(mine)); r.hd[h].poseValid = lost; for (int i = 0; i < 60; i++) CHECK(!r.poll1(h, 1)); CHECK(r.held == mine);
        r.hd[h].poseValid = 21; CHECK(!r.poll1(h, 1)); CHECK(r.held == mine); r.hd[h].poseValid = lost; r.poll1(h, 0); CHECK(!r.held);
        r.poll1(h, 1); CHECK(!r.held); r.hd[h].poseValid = 21; r.poll1(h, 1); CHECK(!r.held);   // closed while it was not tracked
        CHECK(r.take(mine)); r.now += 600; r.poll1(h, 1); CHECK(!r.held); }                    // no polls for 0.6 s
    Rig r(true, true); r.hd[L].poseValid = 0; CHECK(r.take(Right)); CHECK(r.held == Right && r.gallop(Right, 3, 40) > 0);   // the left controller off: the right hand rides and charges alone
    // two hands pump, one is lost: the other one carries the charge on; both lost: over at once
    Rig b(true, true); CHECK(b.take(Both)); CHECK(b.gallop(Both, 3, 1) > 0); b.hd[L].poseValid = 17; CHECK(b.poll(1, 1)); CHECK(b.gallop(Right, 4, 1) > 150 && !b.gaps); b.hd[R].poseValid = 17; CHECK(!b.poll(1, 1)); CHECK(b.held == Both); }

static void items() {
    for (int kind = 0; kind < 4; kind++) {   // the half and the long bow, at the built-in and at a calibrated shoulder
        Rig r(true); r.bi.longbow = (kind & 1) != 0; if (kind & 2) r.cfg.zone[0] = grab_zone::Zone{-17.0f, -8.0f, -10.0f, 22.0f};
        r.poll(0, 0); r.shoulder(); CHECK(!r.poll(1, 0, true)); CHECK(r.bowHeld && !r.held); r.saddle(L); CHECK(!r.poll(1, 0)); CHECK(r.bowHeld && !r.held);
        r.saddle(R); r.poll(1, 1); CHECK(!r.held); r.poll(1, 0);                          // the bow is up: the right hand is the arrow's
        CHECK(!r.poll(0, 0)); CHECK(!r.bowHeld); CHECK(!r.poll(1, 0)); CHECK(r.held == Left && !r.bowHeld);
        // the bow's reach comes first where the two overlap, also while the bow is still locked
        Rig b(true); b.cfg = r.cfg; b.bi.longbow = r.bi.longbow; b.shoulder(); for (int k = 0; k < 3; k++) b.rest[k] = b.hd[L].p[k];
        b.poll(0, 0); b.poll(1, 0); CHECK(b.bowHeld && !b.held); b.poll(0, 0); b.bi.haveBow = false; CHECK(!b.poll(1, 0)); CHECK(!b.bowHeld && !b.held);
        // riding with the right hand, the bow taken with the left: both ends go back over the saddle, and nothing charges
        Rig g(true, true); g.cfg = r.cfg; CHECK(g.take(Right)); CHECK(g.gallop(Right, 3, 1) > 0); g.shoulder(); CHECK(!g.poll(0, 1)); CHECK(!g.poll(1, 1)); CHECK(g.bowHeld && !g.held); g.saddle(L); CHECK(!g.poll(1, 1)); }
    for (int h = 0; h < 2; h++) { Rig r(true); CHECK(r.take(Both)); r.thrown[h] = true; CHECK(!r.poll(1, 1)); CHECK(r.held == 1 << (1 - h)); r.thrown[h] = false; CHECK(!r.poll(1, 1)); CHECK(r.held == 1 << (1 - h)); }   // only the hand that took something
    Rig r(true); CHECK(r.take(Left)); r.thrown[L] = true; CHECK(!r.poll(1, 0)); CHECK(!r.held); r.thrown[L] = false; CHECK(!r.poll(1, 0)); CHECK(!r.held);
    r.poll(0, 0); r.away(L); CHECK(r.poll(1, 0)); r.poll(0, 0);                       // the charge is there again with the next press
    r.saddle(L); r.sheath = true; r.poll(1, 0); CHECK(!r.held); r.sheath = false; r.poll(1, 0); CHECK(!r.held); CHECK(r.take(Left));
    for (int with : {Left, Right, Both}) { Rig m(true); CHECK(m.take(with)); const float a = m.hd[L].squeeze, b = m.hd[R].squeeze; m.menu = true; m.poll(a, b); CHECK(!m.held); m.menu = false; CHECK(!m.poll(a, b)); CHECK(!m.held); CHECK(m.take(with)); } }

// Drive the production hilt segment, grip edge, and pad consumer in both
// orders. The old rig above approximates the sword as a single point.
static void mountedOverlap() {
    using namespace ride_reins;
    for (int hz : {30,45,60,72,80,90,120,144}) for (int mode : {11,15})
    for (bool padFirst : {false,true}) for (bool custom : {false,true}) {
        sword::Sys blade; sword::Cfg c; sword::In in{}; sword::Out out{};
        c.hiltGrabCm=30.f; c.guardCm=16.f; c.hiltCm=29.f; // full running assist
        if (custom) c.hiltZone.radiusCm=30.f;
        in.valid[R]=true; in.axis[0]=1.f; in.unitsPerCm=1.f; in.dt=1.f/hz; in.hand[R][0]=24;
        RightPress edge; Reins rider; In ri{}; ri.mode=mode; ri.tick=1000;
        HandIn &hand=ri.hand[R]; hand.allowed=true; hand.tracked=true; hand.fromHiltCheck=true;
        int64_t ns=1000000000, offer=0; int takes=0;
        auto frame=[&](float grip,float hilt,float rein) {
            ns+=1000000000/hz; ri.tick+=1000/hz;
            in.grip[R]=hand.squeeze=grip; in.hand[R][1]=custom ? 60.f : hilt; in.roomHiltCm=hilt;
            in.hiltPriorityCm=hiltLimitCm(wristCm(wristSample(ri.tick,rein),ri.tick),custom?30.f:10.f);
            auto poll=[&]() {
                edge.observe(true,grip,ns,ri.tick);
                hand.press=hand.reach=edge.take(offer,ns,ri.tick);
                hand.otherOwner=blade.onHilt || blade.state!=sword::S_SHEATHED;
                if (rider.step(ri).event[R]==Grip::Took) ++takes;
            };
            if (padFirst) poll();
            blade.step(in,c,out);
            if (out.yieldedGrip) offer=ns;
            poll();
            CHECK(!blade.onHilt || !(rider.held() & Right));
        };
        // Previous frame at the hilt, now moving through the overlap.
        // The logged rein distance was 17.6 cm. Test multiple hilt distances.
        for (float hilt : {9.f,12.f,17.f,21.f,29.f,40.f}) {
            frame(0,1,25); int before=takes;
            frame(.53f,hilt,17.6f);
            CHECK(!blade.onHilt && !out.pulseHand[R] && rider.held()==Right);
            frame(.7f,1,26); frame(1,1,45);
            CHECK(!blade.onHilt && rider.held()==Right && takes==before+1);
        }
        // Direct grip wins even if the previous frame was far from the hilt.
        frame(0,36,0); frame(.7f,5,17.6f); CHECK(blade.onHilt && !rider.held());
        frame(1,12,4); CHECK(blade.onHilt && !rider.held());
        frame(0,12,4); frame(.7f,6,3); CHECK(!blade.onHilt && rider.held()==Right);
        // No reduction to the original range outside the pickup.
        frame(0,5,5); frame(.7f,28,22.1f); CHECK(blade.onHilt && !rider.held());
        // A closed fist starting away from both cannot attach later.
        frame(0,60,50); frame(.7f,60,50); frame(1,25,6); frame(1,2,30);
        CHECK(!blade.onHilt && !rider.held());
        // A held left rein must stay put when the right hand comes and goes.
        auto &left=ri.hand[L]; left.squeeze=1; left.tracked=left.press=left.reach=left.allowed=true;
        frame(0,20,6); left.press=false; frame(.7f,18,7); CHECK(rider.held()==Both);
        frame(0,3,9); frame(.7f,3,9); CHECK(rider.held()==Left && blade.onHilt);
        in.hand[R][0]+=55; frame(1,1,2); CHECK(blade.state==sword::S_DRAWN && rider.held()==Left);
    }
    RightPress edge;
    edge.observe(true,0,100,1000); edge.observe(true,.7f,110,1010);
    CHECK(!edge.take(100,110,1010) && !edge.take(120,110,1010));
    CHECK(edge.take(110,115,1012) && !edge.take(110,115,1012));
    edge.observe(true,0,130,1020); edge.observe(true,.7f,140,1030);
    CHECK(!edge.take(110,140,1030) && !edge.take(140,140,1280));
    edge.observe(false,0,141,1031); edge.observe(true,.7f,150,1040);
    CHECK(!edge.take(150,150,1040));
}

static void katana() {
    for (float reach : {10.0f, 30.0f}) { Rig r(true); r.hiltCm = reach;               // standing, and at a gallop, where the hilt's reach covers the reins
        r.poll(0, 0); r.at(R, r.hilt[0], r.hilt[1], r.hilt[2]); r.poll(0, 1); CHECK(r.onHilt && !r.held);   // at the hilt: the katana
        r.saddle(R); r.poll(0, 1); CHECK(r.onHilt && !r.held); r.poll(0, 0); CHECK(!r.onHilt); r.poll(0, 1); CHECK(r.held == Right && !r.onHilt);   // at the reins: the reins
        r.at(R, r.hilt[0], r.hilt[1], r.hilt[2]); r.poll(0, 1); CHECK(r.held == Right && !r.onHilt); }       // held reins passing the hilt do not become the katana
    Rig e(true); e.hiltCm = 30; e.poll(0, 0); e.at(R, e.hilt[0] + 0.05f, e.hilt[1], e.hilt[2] - 0.05f); e.poll(0, 1); CHECK(e.onHilt && !e.held);   // between the two, nearer to the hilt
    Rig r(true, true); CHECK(r.take(Both)); r.drawn = true; CHECK(!r.poll(1, 1)); CHECK(r.held == Left);     // the katana in the right hand: the left one keeps them
    r.away(R); CHECK(r.slap(R, 40) == 0 && r.gallop(Right, 6, 40) == 0 && !r.starts);  // cuts are no gallop
    CHECK(r.gallop(Left, 3, 40) > 0); CHECK(!r.poll(0, 1)); CHECK(!r.held); r.saddle(R); r.poll(0, 0); r.poll(0, 1); CHECK(!r.held); }

static void gesture() {
    Rig r(true, true); r.poll(0, 0); CHECK(!r.poll(1, 0)); CHECK(r.gallop(Left, 6, 20) == 0 && r.gallop(Right, 6, 20) == 0);   // the motion replaces the plain grip, and needs the reins
    for (int i = 0; i < 100; i++) CHECK(!r.poll(1, 1)); CHECK(!r.held);                    // closing both grips away from the reins never charges either
    for (int with : {Left, Right, Both}) for (int by : {Left, Right, Both}) { const float a = with & Left ? 1.0f : 0.0f, b = with & Right ? 1.0f : 0.0f;
        Rig s(true, true); CHECK(s.take(with)); for (int h = 0; h < 2; h++) if (!(with & (1 << h))) s.away(h);
        for (int i = 0; i < 100; i++) CHECK(!s.poll(a, b));                                 // holding them, however long: no charge
        for (int h = 0; h < 2; h++) if (by & (1 << h)) CHECK(s.slap(h, 40) == 0);            // nor one slap, with a hand on the reins or a free one
        for (int i = 0; i < 100; i++) s.poll(a, b); CHECK(s.gallop(by, 1, 100) == 0 && !s.starts);   // nor one pump
        if (!(with & by)) { CHECK(s.gallop(by, 8, 100) == 0 && !s.starts && s.held == with); continue; }   // a free hand pumps no reins
        const int n = s.gallop(by, 8, 100); CHECK(s.starts == 1 && !s.gaps); CHECK(n > 270 + 60 && n < 330 + 90);   // eight pumps are 4 s: from the second one on, and about 0.9 s after the last
        CHECK(!s.poll(a, b)); CHECK(s.held == with);
        CHECK(s.gallop(by, 3, 1) > 0); CHECK(!s.poll(0, 0)); CHECK(!s.poll(a, b));           // letting go ends it
        CHECK(s.take(with)); for (int h = 0; h < 2; h++) if (!(with & (1 << h))) s.away(h); CHECK(s.gallop(by, 3, 1) > 0); s.mode = 2; CHECK(!s.poll(a, b)); s.mode = 15; CHECK(!s.poll(a, b)); CHECK(s.held == with); }
    Rig d(true, true); CHECK(d.take(Both)); CHECK(d.gallop(Both, 3, 1) > 0 && d.starts == 1); d.poll(0, 1); CHECK(d.held == Right); CHECK(d.poll(0, 1)); d.poll(0, 0); CHECK(!d.poll(0, 0));   // both hands are one motion; one of them lets go: still asked for
    { Rig o(true, true); CHECK(o.take(Left)); CHECK(o.gallop(Left, 3, 1) > 0); o.menu = true; CHECK(!o.poll(1, 0)); o.menu = false; CHECK(!o.poll(1, 0)); CHECK(!o.held); }   // a menu ends it
    { Rig o(true, true); CHECK(o.take(Left)); CHECK(o.gallop(Left, 3, 1) > 0); o.now += 700; CHECK(!o.poll(1, 0)); CHECK(!o.held); }                                    // so does a pause in the polls
    Rig f(true, true); f.seen = false; f.poll(0, 0); CHECK(f.poll(1, 0)); CHECK(!f.held);   // no reins to be found on this ride: the grip keeps the charge
    Rig g(true); CHECK(g.take(Both)); CHECK(g.slap(L, 20) == 0 && g.slap(R, 20) == 0 && g.gallop(Both, 6, 20) == 0);   // the gesture not chosen
    // the free hand reaches down for the reins or the hilt as fast as it would slap
    Rig q(true, true); CHECK(q.take(Left)); q.away(R); const float from = q.rest[1] + 0.25f; q.at(R, q.rest[0] - 0.05f, from, q.rest[2]); q.poll(1, 0); q.poll(1, 0); int lb = 0;
    for (int i = 1; i <= 9; i++) { q.hd[R].p[1] = from - 0.0275f * (float)i; lb += q.poll(1, 0); } for (int i = 0; i < 100; i++) lb += q.poll(1, i > 3 ? 1.0f : 0.0f);
    CHECK(lb == 0 && q.held == Both && !q.starts); }

static void nativePair() {
    using namespace rein_follow;
    const float up[3] = {0, 0, -1}, ff[3] = {1, 0, 0}, toLeft[3] = {0, 1, 0}, toRight[3] = {0, -1, 0};
    const float rows[9] = {1,0,0, 0,1,0, 0,0,1}, rest[3] = {35,0,95};
    for (int src : {L, R}) {
        float wrist[2][3] = {{40,24,100}, {40,-24,100}}, pose[13][3]{};
        for (auto &joint : pose) joint[0] = 300;
        Track track; uint16_t j[MaxEnt]; uint8_t side[MaxEnt]; Hold hold[MaxEnt]; Frame frame[2];
        auto see = [&](uint64_t now) {
            return track.see(pose[0], 13, wrist, now, 1, j, side, MaxEnt, nullptr, 13, 20, 15, 10, NativePair::Mask);
        };
        // Like the captured ride, both ends follow one wrist. Link 2 moves
        // just as far as the actual ends but must never be repositioned.
        for (int step : {0, 1}) {
            wrist[src][0] += step * 18.f;
            for (int link : {2, 3, 9}) {
                pose[link][0] = wrist[src][0] + 6;
                pose[link][1] = wrist[src][1] + (src ? 3.f : -3.f);
                pose[link][2] = wrist[src][2] - 2;
            }
            CHECK(see(1000 + step * 16) == 2 && !track.find(2));
        }
        CHECK(makeFrame(wrist[L], toRight, up, ff, frame[L]) && makeFrame(wrist[R], toLeft, up, ff, frame[R]));
        for (int i : {0, 1}) {
            CHECK(j[i] == (i ? 9 : 3) && side[i] == src);
            hold[i].learn(frame[src], pose[j[i]], rows);
        }
        track.pair.observe(j, side, hold, 2, 48, 1016);
        CHECK(!track.pair.learned && track.pair.left == 3);
        for (int missed : {0, 1}) {
            uint16_t recovered = 0; uint8_t source = 7; Hold last;
            CHECK(track.pair.recover(1100, j[1-missed], recovered, source, last));
            CHECK(recovered == j[missed] && source == src);
            float out[3], axes[9];
            CHECK(placeAt(last, source, missed, frame[L], frame[R], rest, out, axes, true));
            CHECK(std::fabs(out[0]-wrist[missed][0]-6) < .001f && std::fabs(out[1]-(missed ? -21 : 21)) < .001f && std::fabs(out[2]-98) < .001f);
            CHECK(std::fabs(axes[0]*axes[4]*axes[8]-1) < .001f);
            CHECK(!track.pair.recover(1016 + NativePair::GraceMs, j[1-missed], recovered, source, last));
            CHECK(!track.pair.recover(1020, 2, recovered, source, last));
        }
        const uint8_t split[2] = {R, L}, swapped[2] = {L, R};
        track.pair.observe(j, split, hold, 2, 8, 1020); CHECK(!track.pair.learned);
        track.pair.observe(j, split, hold, 2, 48, 1030); CHECK(track.pair.learned && track.pair.left == 9);
        track.pair.observe(j, swapped, hold, 2, 8, 1040); CHECK(track.pair.left == 9);
        CHECK(see(1800) == 2 && !track.pair.learned && !track.pair.saved[0].at);
    }
}

static void placement() {   // what the pose job does with the plan: rest unless a hand holds (gotvr.cpp rein::other)
    using namespace rein_follow; Frame FR, FL, FL2, FR2; const float rest[3] = {75, 0, 105}, wr[3] = {40, -20, 100}, wl[3] = {40, 20, 100}, wl2[3] = {10, 35, 120}, wr2[3] = {20, -45, 90};
    const float lf[3] = {0, 1, 0}, rt[3] = {0, -1, 0}, dn[3] = {0, 0, -1}, ff[3] = {1, 0, 0}, rows[9] = {2, 0, 0, 0, 2, 0, 0, 0, 2}, pr[3] = {46, -17, 98}, pl[3] = {46, 17, 98};
    CHECK(makeFrame(wr, lf, dn, ff, FR) && makeFrame(wl, rt, dn, ff, FL) && makeFrame(wl2, dn, lf, ff, FL2) && makeFrame(wr2, dn, rt, ff, FR2));
    Hold hr, hl; hr.learn(FR, pr, rows); hl.learn(FL, pl, rows); float a[3], b[3], ax[9];
    const uint16_t joints[2] = {3, 9}; const uint8_t own[2] = {0, 1}, inLeft[2] = {0, 0}; Sides known; known.learn(joints, own, 2);
    auto where = [&](int plan, int end, const uint8_t *side) { return destination(end, joints, side, 2, (plan & 1) != 0, (plan & ride_reins::RightHolds) != 0, known); };
    for (int owner : {1, 3}) {
        for (int end = 0; end < 2; end++) { const Hold &h = end ? hr : hl;
            CHECK(where(ride_reins::plan(owner, false, None, true), end, own) == InLeft);                 // the option off: the left hand, as before
            for (int held = 0; held < 4; held++) { const int plan = ride_reins::plan(owner, true, held, true), to = where(plan, end, own);
                CHECK(to == (held == None ? Rest : held == Left ? InLeft : held == Right ? InRight : end ? InRight : InLeft));
                CHECK(where(plan, end, inLeft) == to);                                                    // the game's own one-handed riding changes nothing
                if (to == Rest) { CHECK(placeAt(h, end, to, FL, FR, rest, a, ax) && placeAt(h, end, to, FL2, FR2, rest, b, ax));   // loose: at the saddle wherever the hands are
                    for (int k = 0; k < 3; k++) CHECK(std::fabs(a[k] - b[k]) < 1e-3f && std::fabs(a[k] - rest[k]) < 15.0f); }
                else CHECK(placeAt(h, end, to, FL, FR, rest, a, ax) == (to != end)); } }
        CHECK(placeAt(hr, 1, InLeft, FL, FR, rest, a, ax) && std::fabs(a[0] - 46) < 1e-3f && std::fabs(a[1] - 17) < 1e-3f && std::fabs(a[2] - 98) < 1e-3f);    // taken with the left hand
        CHECK(placeAt(hl, 0, InRight, FL, FR, rest, a, ax) && std::fabs(a[0] - 46) < 1e-3f && std::fabs(a[1] + 17) < 1e-3f && std::fabs(a[2] - 98) < 1e-3f);   // with the right one
        CHECK(!placeHeld(hl, 0, false, FL, rest, a, ax) && placeHeld(hr, 1, false, FL, rest, a, ax)); }
    for (int held = 0; held < 4; held++) for (int owner : {4, 8}) CHECK(ride_reins::plan(owner, true, held, true) == owner);   // the bow, fp_ride_rein_left_only 0: as before
    for (int held = 0; held < 4; held++) CHECK(ride_reins::plan(0, true, held, true) == (held & Right ? ride_reins::RightHolds : 0) && ride_reins::plan(0, true, held, false) == 0); }   // a busy left hand; both busy

int main() {
    CHECK(ride_reins::selfTest()); CHECK(rein_follow::selfTest());
    off(); taking(); bothHands(); spreadHands(); jumping(); tracking(); items(); katana(); mountedOverlap(); gesture(); nativePair(); placement();
    std::printf("%s ride: %d checks, %d failed (off = the old charge; left, right, both, hand to hand; mounting, jump, dismount; lost tracking; both bows, throwable, sheath, katana, menu; gallop motion; spread fists; 13-joint model and handoff placement)\n", failed ? "FAIL" : "PASS", checks, failed);
    return failed ? 1 : 0; }

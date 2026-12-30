// VR bow handling, draw-dependent zero and optional fatigue. Standalone, bow.h and bowprop.h only:
//   g++ -std=c++17 -static tools/review_bow.cpp -o review_bow.exe
// Rig is a small model of the end of vrinput.h's bow block (state machine -> CancelGate -> the two triggers) and of the game's rule: its draw button
// going up while its aim is held is a shot. It does not compile vrinput.h itself.
#include "../mod/src/bow.h"
#include "../mod/src/bow_samples.h"
#include "../mod/src/bowprop.h"
#include <cstdio>
#include <cstring>

static int checks = 0, failed = 0;
static void check(bool ok, const char *name) { ++checks; if (!ok) { ++failed; printf("FAIL bow: %s\n", name); } }

struct Rig {
    bow::Cfg c; bow::Sys s; bow::In in{}; bow::Out o; bow::CancelGate gate;
    float phys[2][3] = {}, seen[2][3] = {};
    double clock = 100000.0;                     // ms
    bool lt = false, rt = false, sent = false;   // the pad as last sent; sent: aim + draw both down for the bow
    bool idle = false;                           // the game is not drawing although it was asked to
    int shots = 0, fired = 0, cancels = 0, starts = 0, unnocks = 0, returned = 0;
    int wrong = 0, together = 0;                 // a shot nobody made; aim and draw let go in the same poll
    Rig(bool handling, bool fatigue, bool longbow = false) {
        c.vrHandling = handling; c.fatigue = fatigue; in.longbow = longbow;
        in.head[1] = 1.6f; in.headQ[3] = 1; in.allowed = in.haveBow = true; in.arrows = 5; in.valid[0] = in.valid[1] = true;
        in.bowFwd[2] = -1; in.fwdOk = true; in.bowUp[1] = 1; in.upOk = true; }
    void place(int h, float x, float y, float z) { phys[h][0] = x; phys[h][1] = y; phys[h][2] = z; }
    void pull(float m) { place(1, 0, 1.4f, -0.4f + m); }   // this far past where the arrow was nocked
    void begin() {   // the bow up, an arrow just nocked 10 cm behind it
        s = bow::Sys{}; s.bowSt = bow::B_HELD; s.arrow = bow::A_NOCKED; s.restD = 0.10f; s.gripWas[0] = s.gripWas[1] = true;
        in.grip[0] = in.grip[1] = 1; in.valid[0] = in.valid[1] = true; in.allowed = true; in.stow = false; place(0, 0, 1.4f, -0.5f); pull(0); }
    void tick(float dt = 1.0f / 90.0f) {
        clock += dt * 1000.0; in.dt = dt; const unsigned long long now = (unsigned long long)clock;
        for (int h = 0; h < 2; h++) for (int k = 0; k < 3; k++) {   // xrinput.h: a lost hand is at the origin; vrinput.h: guarded() keeps its last place
            if (in.valid[h]) seen[h][k] = phys[h][k];
            in.hand[h][k] = in.valid[h] ? phys[h][k] : c.guarded() ? seen[h][k] : 0.0f; }
        in.gameDrawing = sent && !idle; const bool drew = o.drawHold;
        s.step(in, c, o);
        unnocks += o.unnocked;
        returned += bow::has(o.ev, "arrow returned");
        starts += o.drawHold && !drew; if (o.fired && !sent) o.fired = false; fired += o.fired; cancels += o.cancelDraw;
        const int g = c.guarded() ? gate.step(now, sent, o.cancelDraw, o.aimHold) : (int)bow::CancelGate::Idle;
        bool L = o.aimHold, R = o.aimHold && o.drawHold && !in.stow;
        if (g == bow::CancelGate::AimOff) { L = false; R = true; } else if (g == bow::CancelGate::BothOff) L = R = false; else if (g) R = false;
        if (lt && rt && !R) { if (L) { ++shots; if (!o.fired) ++wrong; } else ++together; }
        lt = L; rt = R; sent = o.aimHold && L && R; }
    void run(double s_, float dt = 1.0f / 90.0f) { const double end = clock + s_ * 1000.0; while (clock < end) tick(dt); }
    void drawn() { begin(); tick(); pull(0.70f); run(1.5); }   // 1.5 s: both bows are at their full draw
    void seat(float dt, float side = 0, float height = 0, float depth = .16f) {
        begin(); s.arrow = bow::A_HAND;
        place(1, side, 1.4f + height, -.5f + depth); tick(dt);
        check(s.arrow == bow::A_NOCKED && !o.drawHold && o.draw == 0, "caught the held arrow at rest");
    }
    void quiver() {
        float point[3]; bow::shoulder(in,c,1,point);
        place(1,point[0],point[1],point[2]);
    }
    bool clean() const { return !wrong && !together; }
};

static void normalShots() {
    for (int opt = 0; opt < 4; opt++) for (int lb = 0; lb < 2; lb++) {
        Rig r((opt & 1) != 0, (opt & 2) != 0, lb != 0); r.drawn(); check(r.o.draw > 0.99f && r.lt && r.rt && !r.shots, "a full draw is held, nothing shot");
        r.in.grip[1] = 0; r.tick(); check(r.shots == 1 && r.fired == 1 && !r.wrong && r.s.arrow == bow::A_NONE, "letting go shoots at once, with or without the options");
        r.run(1.0); check(r.shots == 1 && !r.cancels && r.lt && !r.rt, "one arrow, one shot, the bow still up"); }
    {   // the whole way by hand, all options on
        Rig r(true, true); float ls[3], rs[3]; bow::shoulder(r.in, r.c, 0, ls); bow::shoulder(r.in, r.c, 1, rs);
        r.place(0, ls[0], ls[1], ls[2]); r.tick(); r.in.grip[0] = 1; r.tick(); check(r.s.bowSt == bow::B_HELD, "the bow from over the left shoulder");
        r.place(0, 0, 1.4f, -0.5f); r.place(1, rs[0], rs[1], rs[2]); r.tick(); r.in.grip[1] = 1; r.tick(); check(r.s.arrow == bow::A_HAND, "an arrow from over the right shoulder");
        r.place(1, 0, 1.4f, -0.3f); r.tick(); check(r.s.arrow == bow::A_NOCKED && !r.o.drawHold && r.o.draw == 0.0f, "nocked, not drawn");
        r.place(1, 0, 1.4f, 0.4f); r.run(1.5); r.in.grip[1] = 0; r.tick(); check(r.shots == 1 && r.clean(), "drawn and shot"); }
}

static void easing() {
    for (int lb = 0; lb < 2; lb++) for (int on = 0; on < 2; on++) {   // 2 cm a second with 3 mm of shake, out and back
        Rig r(on != 0, false, lb != 0); r.begin(); r.tick(); const double t0 = r.clock; int i = 0;
        while (r.clock - t0 < 20000.0) { const float t = (float)((r.clock - t0) * 0.001), p = 0.02f * (t < 10.0f ? t : 20.0f - t); r.pull(p + (i++ & 1 ? 0.003f : -0.003f)); r.tick(); }
        r.pull(0); r.run(0.5); check(r.starts == 1 && !r.shots, "a slow, shaky draw presses the game's draw once");
        check(r.cancels == on && r.o.drawHold == !on && r.s.arrow == bow::A_NOCKED, on ? "eased off: cancelled once, the arrow stays on the string" : "option off: the draw stays latched as before");
        r.in.grip[1] = 0; r.run(0.5); check(r.shots == !on && r.clean(), on ? "letting go after easing off shoots nothing" : "option off: letting go after easing off shoots as before"); }
    {   Rig r(true, false); r.drawn(); r.pull(0); r.tick(); r.in.grip[1] = 0; r.tick(); r.run(1.0);   // let in and let go faster than the 50 ms
        check(!r.shots && r.cancels == 1 && r.clean() && r.s.arrow == bow::A_NONE && r.lt && !r.rt, "eased off and let go at once: no shot, the aim comes back"); }
    for (double wait : {0.1, 1.0}) {   // drawn again, also while the last draw is still being undone
        Rig r(true, false); r.drawn(); r.pull(0); r.run(wait); r.pull(0.70f); r.run(1.5); check(!r.shots && r.cancels == 1 && r.lt && r.rt, "the same arrow drawn again");
        r.in.grip[1] = 0; r.tick(); check(r.shots == 1 && r.clean(), "and shot"); }
}

static void lostHands() {
    for (int opt = 1; opt < 4; opt++) for (int lb = 0; lb < 2; lb++) for (int hand = 0; hand < 3; hand++) for (int grip = 0; grip < 2; grip++) {
        const bool hit[2] = {hand != 1, hand != 0};   // the bow hand, the arrow hand, both
        auto lose = [&](Rig &r) { for (int h = 0; h < 2; h++) if (hit[h]) { r.in.valid[h] = false; r.in.grip[h] = (float)grip; } };
        auto find = [&](Rig &r, float g) { for (int h = 0; h < 2; h++) if (hit[h]) { r.in.valid[h] = true; r.in.grip[h] = g; } };
        for (double gone : {0.1, 1.0}) {
            Rig r((opt & 1) != 0, (opt & 2) != 0, lb != 0); r.drawn(); lose(r); r.run(gone); check(r.o.drawHold && r.o.draw > 0.99f && r.lt && r.rt && !r.shots, "a lost hand holds the draw");
            find(r, 1); r.run(0.2); check(r.o.drawHold && !r.shots && !r.cancels && r.clean(), "found closed: it goes on");
            r.in.grip[1] = 0; r.tick(); check(r.shots == 1 && r.clean(), "and a real release still shoots"); }
        {   Rig r((opt & 1) != 0, (opt & 2) != 0, lb != 0); r.drawn(); lose(r); r.run(3.0);
            check(!r.shots && r.clean() && r.s.arrow == bow::A_NONE && !r.rt && (r.s.bowSt == bow::B_HELD) == !hit[0], "lost for longer than 2 s: dropped, never shot"); }
        {   Rig r((opt & 1) != 0, (opt & 2) != 0, lb != 0); r.drawn(); lose(r); r.run(0.5); find(r, 0); r.run(0.04); check(r.o.drawHold && !r.shots, "one open reading after a loss is not a release");
            r.run(0.5); check(!r.shots && r.clean() && r.s.arrow == bow::A_NONE, "found open: dropped, never shot"); } }
    {   Rig r(false, false); r.drawn(); r.in.valid[1] = false; r.in.grip[1] = 0; r.tick(); check(r.shots == 1, "options off: a lost arrow hand still lets go, as before"); }
}

static void putAway() {
    for (int opt = 1; opt < 4; opt++) for (int how = 0; how < 3; how++) {
        Rig r((opt & 1) != 0, (opt & 2) != 0); r.drawn(); if (how == 0) r.in.grip[0] = 0; else if (how == 1) r.in.allowed = false; else r.in.stow = true;
        r.tick(); check(!r.lt && r.rt, "the aim goes before the draw button"); r.run(1.0);
        check(!r.shots && r.clean() && r.s.arrow == bow::A_NONE && !r.rt && r.lt == (how == 2), how == 0 ? "the left grip opened in a draw: no shot" : how == 1 ? "the katana or a scene in a draw: no shot" : "the blowgun in a draw: no shot, aimed again"); }
    {   Rig r(true, true); r.begin(); r.tick(); r.in.yBtn = true; r.tick(); check(!r.o.tapSwitch && bow::has(r.o.ev, "refused"), "Y is refused with an arrow on the string"); }
    for (unsigned step : {4u, 11u, 33u, 120u, 300u}) {   // every step is sent, in order, at any poll rate
        bow::CancelGate g; unsigned long long now = 5000; int last = g.step(now, true, true, true), order = last; bool atOnce = last == bow::CancelGate::AimOff; unsigned long long from = now, total = 0;
        for (int i = 0; i < 400 && last; i++) { now += step; const int p = g.step(now, false, false, true); if (p != last) { atOnce &= p == (last + 1) % 4 && now - from >= (last == bow::CancelGate::Settle ? 250u : 60u); order = order * 10 + p; last = p; from = now; total++; } }
        check(atOnce && order == 1230 && total == 3, "aim off, both off, aim alone, done"); }
}

static bool nocks(bool handling, float headX, float x, float y, float z, bool fwd = true, bool tracked = true) {
    Rig r(handling, false); r.begin(); r.s.arrow = bow::A_HAND; r.in.head[0] = headX; r.in.head[2] = -0.4f; r.in.fwdOk = r.in.upOk = fwd;
    r.place(1, 0, 1.4f, -1.1f); r.tick(); if (r.s.arrow != bow::A_HAND) return true;   // far in front first: never on the string
    r.place(1, x, y, z); if (!tracked) memcpy(r.seen[1], r.phys[1], sizeof r.seen[1]); r.in.valid[1] = tracked; r.tick();
    return r.s.arrow == bow::A_NOCKED; }
static void nocking() {
    for (float side : {-0.35f, 0.35f}) {   // your head beside the bow's line: the string point (toward your head) is off to that side
        check(!nocks(false, side, 0, 1.4f, -0.30f), "option off: the zone is where it was");
        check(nocks(true, side, 0, 1.4f, -0.30f), "20 cm behind the grip, on the bow's own line");
        check(nocks(true, side, 0, 1.55f, -0.30f) && nocks(true, side, 0, 1.25f, -0.30f), "15 cm higher or lower on the string");
        check(!nocks(true, side, 0, 1.75f, -0.30f), "35 cm up: no");
        check(!nocks(true, side, 0.10f, 1.4f, -0.30f) && !nocks(true, side, -0.10f, 1.4f, -0.30f), "10 cm out to a side: no");
        check(!nocks(true, side, 0, 1.4f, -0.60f) && !nocks(true, side, 0, 1.4f, -0.40f), "in front, or short of the string: no");
        check(!nocks(true, side, 0, 1.4f, -0.30f, false), "the bow's line unknown: nothing added");
        check(!nocks(true, side, 0, 1.4f, -0.30f, true, false), "an untracked hand never nocks"); }
}

static void handlingAt(float dt, bool longbow) {
    for (bool canted : {false, true}) for (float sign : {-1.f, 1.f}) {
        Rig r(true, true, longbow);
        if (canted) { r.in.bowUp[0] = 1; r.in.bowUp[1] = 0; }
        const float x = canted ? .19f : 0, y = canted ? 0 : .19f;
        r.seat(dt, x, y);
        r.in.arrows = 0; // a payment while in hand cannot make it a new acquisition
        r.place(1, x + (canted ? 0 : sign * .25f), 1.4f + y + (canted ? sign * .25f : 0), -.34f);
        r.run(.04,dt);
        for (int i = 0; i < 200; ++i) r.tick(0); // duplicate XInput polls
        check(!r.starts && !r.unnocks && r.s.arrow == bow::A_NOCKED && r.o.draw == 0,
              "a short sideways sweep is neither a pull nor an unnock");
        r.run(.16,dt);
        check(r.unnocks == 1 && r.s.arrow == bow::A_HAND && !r.s.armed && !r.s.latched &&
              !r.starts && !r.shots && r.o.aimHold && r.o.draw == 0 && !r.s.tiredS,
              "a sustained peel keeps the same arrow with no native draw, even canted or high");
        r.run(.32,dt);
        check(r.s.arrow == bow::A_HAND && r.unnocks == 1 && !r.o.ev && r.o.pulseHand < 0,
              "held clear stays carried with no repeating cue");
        r.place(1,0,1.4f,-.34f); r.tick(dt);
        check(r.s.arrow == bow::A_NOCKED && !r.starts && !r.s.armed && !r.o.draw, "return to the string catches afresh at zero");
        r.pull(.72f); r.run(1.5,dt); r.in.grip[1] = 0; r.tick(dt);
        check(r.fired == 1 && r.shots == 1 && r.starts == 1 && r.clean(), "the same arrow fires once after a real draw");
    }
    {
        Rig r(true,true,longbow); r.seat(dt);
        for (float t = dt; t <= .18f; t += dt) {
            const float x = t / .18f;
            r.place(1,.24f*x,1.4f,-.34f+.055f*x); r.tick(dt);
        }
        r.place(1,.24f,1.4f,-.285f); r.run(.2,dt);
        check(r.unnocks == 1 && !r.starts && !r.fired && !r.shots && !r.s.armed,
              "a mainly sideways peel with a little rearward drift cannot arm a shot");
    }
    {
        Rig r(true,true,longbow); r.seat(dt,0,.19f);
        r.place(1,0,1.59f,-.49f); r.run(.45,dt); // still inside the tall head-side catch
        check(r.s.arrow == bow::A_HAND && r.unnocks == 1 && !r.starts,
              "an unnock near the grip cannot recatch repeatedly inside the tall zone");
        r.place(1,.25f,1.4f,-.34f); r.tick(dt); r.place(1,0,1.4f,-.34f); r.tick(dt);
        check(r.s.arrow == bow::A_NOCKED && !r.s.armed && !r.o.draw, "a clear exit and new approach re-nock exactly once");
    }
    {
        Rig r(true,true,longbow); r.seat(dt);
        r.place(1,.16f,1.4f,-.34f); r.run(.22,dt);
        r.in.fwdOk = r.in.upOk = false; r.run(.12,dt);
        check(r.s.arrow == bow::A_HAND && r.unnocks == 1 && !r.starts, "losing the calibrated bow direction cannot re-catch a detached arrow");
        r.in.fwdOk = r.in.upOk = true; r.place(1,0,1.4f,-.34f); r.tick(dt);
        check(r.s.arrow == bow::A_NOCKED && !r.o.draw, "a new tracked approach still nocks after an orientation gap");
    }
    // Vary the catch, keeping the actual gesture identical. Taking up an
    // angled draw must not depend on how far back or high the arrow seated.
    for (float depth : {.13f,.31f}) for (float side : {-.04f,.04f}) for (bool drawing : {true,false}) {
        Rig r(true,true,longbow); r.seat(dt,side,.14f,depth);
        const float angle = (drawing ? 60.f : 70.f) * .017453293f;
        for (float t = dt; t < .55f; t += dt) {
            const float travel = .42f * fminf(1,t/.25f);
            r.place(1,side + travel*sinf(angle),1.54f,-.5f + depth + travel*cosf(angle));
            r.tick(dt);
        }
        r.in.grip[1] = 0; r.tick(dt);
        check(r.starts == (int)drawing && r.shots == (int)drawing && r.unnocks == (int)!drawing && r.clean(),
              "angle from the actual catch distinguishes an oblique draw from a peel");
    }
    for (bool front : {false,true}) for (bool loaded : {false,true}) {
        Rig r(true, true, longbow); r.seat(dt);
        if (loaded) { r.pull(.72f); r.run(1.5,dt); }
        if (front) r.place(1,0,1.4f,-.43f); // seven cm behind the grip, without passing through it
        else r.place(1,.20f,1.4f,-.34f);
        r.run(.15,dt);
        check(r.unnocks == 1 && r.s.arrow == bow::A_HAND && !r.s.tiredS && !r.s.armed && !r.o.tremor &&
              r.cancels == (int)loaded && !r.shots && r.clean(), "ease toward the riser or sideways, cancelling a live draw only once");
        r.in.grip[1] = 0; r.run(.50,dt);
        check(!r.shots && !r.fired && r.lt && !r.rt && r.clean() && r.s.arrow == bow::A_NONE,
              "release after an unnock drops the arrow without firing");
    }
    {
        Rig r(true, false, longbow); r.seat(dt);
        r.place(1,.24f,1.4f,-.34f); r.run(.04,dt);
        r.place(1,.32f,1.52f,.04f); r.run(.45,dt);
        check(r.s.armed && r.o.drawHold && r.o.draw > .4f && !r.unnocks, "quick sweep into angled pull can draw");
        r.place(1,.62f,1.4f,-.53f); r.run(.3,dt);
        check(r.o.drawHold && r.s.armed && !r.unnocks && !r.cancels, "wide aimed sweep crossing the original plane holds the draw");
        r.place(1,.32f,1.52f,.04f); r.tick(dt); r.in.grip[1] = 0; r.tick(dt);
        check(r.shots == 1 && r.fired == 1 && r.clean(), "normal angled release still fires at once");
    }
    {
        Rig r(true,true,longbow); r.seat(dt); r.pull(.72f); r.run(1.5,dt);
        r.place(1,.52f,1.4f,-.65f); r.in.grip[1] = 0; r.run(.5,dt);
        check(!r.shots && !r.fired && r.cancels == 1 && r.clean(), "opening with the arrow hand across the front cannot launch the old sight line");
    }
    {
        Rig r(true,true,longbow); r.seat(dt); r.pull(.72f); r.run(1.5,dt);
        r.place(1,.52f,1.4f,-.65f); r.run(8,dt);
        check(!r.shots && !r.fired && r.cancels == 1 && r.clean(), "fatigue with crossed hands cannot launch the old sight line");
    }
    {
        Rig r(true, true, longbow); r.seat(dt);
        r.place(1,.23f,1.4f,-.34f); r.run(.04,dt); r.in.valid[1] = false; r.run(.25,dt);
        r.in.valid[1] = true; r.run(.04,dt);
        check(!r.unnocks && !r.starts && r.s.arrow == bow::A_NOCKED, "no peel across a tracking gap");
        r.run(.12,dt); check(r.unnocks == 1 && !r.starts && !r.shots, "fresh continuous hand travel can unseat again");
    }
    {
        Rig r(true, false, longbow); r.seat(dt);
        for (int i = 0; i < 2 / dt; ++i) {
            float m = i * dt;
            r.in.head[0] = m; r.in.head[2] = 2 * m;
            r.place(0,m,1.4f,-.5f+2*m); r.place(1,m,1.4f,-.34f+2*m); r.tick(dt);
        }
        check(r.s.arrow == bow::A_NOCKED && !r.starts && !r.unnocks, "common motion cannot pull or unseat an arrow");
    }
}

static void releaseAt(float dt, bool longbow) {
    const float full = longbow ? bow::Cfg{}.drawLongM : bow::Cfg{}.drawM;
    for (float minimum : {.03f, .10f, .25f}) for (float relative : {.50f, .70f, .99f, 1.02f})
    for (bool sameFrame : {false, true}) {
        Rig r(true, true, longbow); r.c.fireMin = minimum;
        r.seat(dt); r.pull(.72f); r.run(1.50,dt);
        r.place(1,0,1.4f,-.34f + relative * minimum * full);
        if (!sameFrame) r.tick(dt);
        r.in.grip[1] = 0; r.tick(dt);
        bool valid = relative >= 1;
        check(r.shots == (int)valid && r.fired == (int)valid && r.cancels == (int)!valid && r.clean(),
              "check configured minimum on both held and released poses, including same-frame let-down");
        r.run(.60,dt);
        check(r.clean() && r.lt && !r.rt && r.shots == (int)valid, "native cancellation completes with no late shot");
    }
    {
        Rig r(true,false,longbow); r.seat(dt); r.pull(.72f); r.run(1.5,dt);
        for (float d : {.09f,.06f,.07f,.05f}) { r.place(1,0,1.4f,-.34f + d * full); r.run(.20,dt); }
        r.in.grip[1] = 0; r.tick(dt);
        check(!r.shots && !r.fired && r.cancels == 1 && r.clean(), "a prolonged 9%, 6%, 7%, 5% let-down cannot release a shot");
    }
    {
        Rig r(true,true,longbow); r.seat(dt); r.pull(.72f); r.run(1.5,dt);
        r.in.valid[0] = false; r.in.grip[1] = 0; r.run(.60,dt);
        check(!r.shots && !r.fired && r.cancels == 1 && r.clean(), "a release while the bow hand is missing cancels");
    }
}

static void returnAt(float dt) {
    for (bool custom : {false,true}) {
        Rig r(true,false);
        if (custom) r.c.zone[1] = {32,-44,16,9};
        r.begin(); r.s.arrow = bow::A_NONE; r.in.grip[1] = 0; r.quiver(); r.tick(dt);
        r.in.grip[1] = 1; r.run(.45,dt);
        check(r.s.arrow == bow::A_HAND && !r.returned, "lingering after an initial pickup never returns it");
        r.place(1,.39f,1.35f,-.45f); r.tick(dt);
        r.quiver(); r.run(.08,dt); for (int i = 0; i < 200; ++i) r.tick(0);
        check(!r.returned && r.s.arrow == bow::A_HAND, "brief quiver contact and duplicate polls cannot stow it");
        r.in.valid[1] = false; r.run(.2,dt); r.in.valid[1] = true; r.run(.08,dt);
        check(!r.returned && r.s.arrow == bow::A_HAND, "return needs a continuous tracked dwell");
        r.run(.5,dt);
        check(r.returned == 1 && r.s.arrow == bow::A_NONE && !r.starts && !r.shots, "a held arrow goes back to its configured quiver exactly once");
        r.in.grip[1] = 0; r.tick(dt); r.in.grip[1] = 1; r.tick(dt);
        check(r.s.arrow == bow::A_HAND, "only a fresh squeeze can take another arrow");
    }
    Rig r(true,true); r.seat(dt); r.quiver(); r.run(.60,dt);
    check(r.s.arrow == bow::A_NOCKED && r.o.drawHold && !r.returned, "drawing behind the cheek cannot return a nocked arrow");
    r.place(1,0,1.4f,-.34f); r.run(.15,dt); r.place(1,.26f,1.4f,-.34f); r.run(.25,dt);
    r.quiver(); r.run(.50,dt);
    check(r.unnocks == 1 && r.returned == 1 && r.cancels == 1 && !r.shots && r.clean(), "let down, peel free and put back without paying for a shot");
}

static void unnocking() {
    for (float hz : {30.f,60.f,72.f,90.f,120.f,144.f}) {
        for (bool longbow : {false,true}) {
            handlingAt(1.f / hz,longbow);
            releaseAt(1.f / hz,longbow);
        }
        returnAt(1.f / hz);
    }
}

// seconds from the pull to the slip; from..to: 1 the arrow hand lost, 2 the bow hand lost, 3 the game not drawing
static double slip(bool handling, bool longbow, float dt, int what = 0, double from = 0, double to = 0) {
    Rig r(handling, true, longbow); r.begin(); r.tick(dt); r.pull(0.70f); const double t0 = r.clock; float shake = 0; bool grew = true;
    while (!r.fired && r.clock - t0 < 30000.0) { const double t = (r.clock - t0) * 0.001; const bool now = what && t >= from && t < to;
        r.in.valid[1] = !(now && what == 1); r.in.valid[0] = !(now && what == 2); r.idle = now && what == 3; r.tick(dt);
        if (!r.fired && !now) { grew &= r.o.tremor >= shake; shake = r.o.tremor; if (t < 3.0 && !longbow) grew &= shake == 0.0f; } }
    const double at = (r.clock - t0) * 0.001; check(grew && shake > 0.8f, "steady at first, then a shake that only grows"); check(r.s.tiredS == 0.0f, "the next arrow starts rested");
    r.run(3.0); check(r.shots == 1 && r.fired == 1 && r.clean() && r.s.arrow == bow::A_NONE, "the string slips once, the grip still closed"); return at; }
static bool within(double a, double b, double by) { return a > b - by && a < b + by; }
static void fatigue() {
    for (int on = 0; on < 2; on++) { Rig r(on != 0, false); r.begin(); r.tick(); r.pull(0.70f); bool shook = false; for (int i = 0; i < 2700; i++) { r.tick(); shook |= r.o.tremor != 0.0f; } check(!shook && !r.shots && r.o.drawHold && r.s.tiredS == 0.0f, "fatigue off: 30 s at full draw, nothing"); }
    const double half = slip(false, false, 1.0f / 90.0f), lng = slip(false, true, 1.0f / 90.0f);
    check(within(half, 5.3, 0.25), "the half bow: 5 s and its draw"); check(within(lng, 4.45, 0.3) && lng < half, "the long bow: sooner");
    for (float hz : {30.0f, 72.0f, 120.0f}) check(within(slip(false, false, 1.0f / hz), half, 0.12), "seconds, not frames");
    check(within(slip(true, false, 1.0f / 90.0f), half, 0.05), "the same with bow_vr_handling");
    for (int hand = 1; hand < 3; hand++) check(within(slip(false, false, 1.0f / 90.0f, hand, 2.0, 3.5), half + 1.5, 0.1), "a lost hand does not tire you");
    check(within(slip(false, false, 1.0f / 90.0f, 3, 2.0, 4.0), half + 2.0, 0.1), "nor a draw the game is not holding");
    {   Rig r(false, true); r.begin(); r.tick(); r.pull(0.70f); r.run(3.5); const float tired = r.s.tiredS; r.pull(0); r.run(0.5); check(tired > 2.8f && within(r.s.tiredS, tired - 1.0, 0.1), "the string let in: rests twice as fast");
        r.run(2.0); check(r.s.tiredS == 0.0f && !r.shots, "rested"); }
}

static void shake() {
    const float dirs[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}, {0, 1, 0}, {0.48f, 0.6f, -0.64f}}; bool unit = true, alike = true, small = true, still = true;
    for (int i = 0; i < 100; i++) { float first = 0; for (int d = 0; d < 6; d++) { float v[3]; bow::tremble(dirs[d], 1.0f, i * 0.01f, v);
            const float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), off = bow::dist(v, dirs[d]); if (!d) first = off; unit &= fabsf(l - 1.0f) < 1e-4f; alike &= fabsf(off - first) < 1e-4f; small &= off < 0.0175f;
            bow::tremble(dirs[d], 0.0f, i * 0.01f, v); still &= bow::dist(v, dirs[d]) < 1e-5f; } }
    check(unit && alike && small && still, "the shake: a direction, the same facing any way, under a degree, none at 0");
    float a[3], b[3]; bow::tremble(dirs[3], 1.0f, 0.9999f, a); bow::tremble(dirs[3], 1.0f, 0.0f, b); check(bow::dist(a, b) < 5e-4f, "no jump where its phase wraps");
}

static void zeroing() {
    float last = 0; bool rises = true; for (int i = 0; i <= 100; i++) { const float z = bow::zeroForDraw(25.0f, i * 0.01f, true); rises &= z >= last && z >= 3.0f && z <= 25.0f; last = z; } check(rises && last == 25.0f, "3 m to bow_zero_m, growing with the draw");
    check(bow::zeroForDraw(25.0f, 0.2f, false) == 25.0f && bow::zeroForDraw(0.0f, 0.2f, true) == 0.0f && bow::zeroForDraw(25.0f, NAN, true) == 25.0f, "off, bow_zero_m 0 or no reading: untouched");
    check(bow::ownDrawShot(1100, 1000, 300, false) && !bow::ownDrawShot(1100, 1000, 900, false) && !bow::ownDrawShot(900, 1000, 0, false), "your own shot only");
}

static bool same(const bow::Out &a, const bow::Out &b) { return a.aimHold == b.aimHold && a.drawHold == b.drawHold && a.tapConcentrate == b.tapConcentrate && a.tapSwitch == b.tapSwitch && a.fired == b.fired && a.pulseBoth == b.pulseBoth &&
    a.pulseHand == b.pulseHand && a.pulseAmp == b.pulseAmp && a.pulseMs == b.pulseMs && a.ev == b.ev && a.draw == b.draw && a.cancelDraw == b.cancelDraw && a.unnocked == b.unnocked && a.tremor == b.tremor; }
static void anyOrder() {   // draws, easing, lost hands, releases, the blowgun and scenes in any order, at any rate
    unsigned seed = 283; auto rnd = [&](int n) { seed = seed * 1103515245u + 12345u; return (int)((seed >> 16) % (unsigned)n); };
    for (int opt = 0; opt < 4; opt++) {
        Rig r((opt & 1) != 0, (opt & 2) != 0); bow::Sys twin; bow::Out to; bool alike = true, quiet = true;
        for (int episode = 0; episode < 300; episode++) {
            r.in.longbow = rnd(2) != 0; r.begin(); twin = r.s;
            const float dts[5] = {1.0f / 120.0f, 1.0f / 90.0f, 1.0f / 72.0f, 1.0f / 30.0f, 0.3f};
            auto step = [&](float dt) { r.tick(dt); if (!opt) { bow::In other = r.in; other.stow = !other.stow; other.gameDrawing = !other.gameDrawing; twin.step(other, r.c, to); bow::Out mine = r.o; mine.fired = to.fired; alike &= same(mine, to); quiet &= !to.cancelDraw && to.tremor == 0.0f; } };
            for (int part = 0; part < 14; part++) {
                switch (rnd(12)) {
                case 0: case 1: case 2: case 3: r.pull(rnd(76) * 0.01f); break;
                case 4: r.pull(0); break;
                case 5: r.in.valid[1] = false; r.in.grip[1] = (float)rnd(2); break;
                case 6: r.in.valid[0] = false; r.in.grip[0] = (float)rnd(2); break;
                case 7: r.in.valid[0] = r.in.valid[1] = true; r.in.grip[0] = r.in.grip[1] = 1; break;
                case 8: r.in.grip[1] = 0; break;
                case 9: if (opt) r.in.stow = !r.in.stow; break;
                case 10: if (!rnd(3)) r.in.allowed = !r.in.allowed; break;
                default: break; }
                const int n = 1 + rnd(40), rate = rnd(4); for (int i = 0; i < n; i++) step(rnd(60) ? dts[rate] : dts[4]); }
            r.in.valid[0] = r.in.valid[1] = r.in.allowed = true; r.in.stow = false; r.in.grip[0] = r.in.grip[1] = 0; for (int i = 0; i < 90; i++) step(dts[1]); }
        if (opt) check(r.clean() && r.shots == r.fired && r.shots > 0 && r.cancels > 0, "whatever happens in a draw, only a real release (or the slip) shoots");
        else check(alike && quiet && !r.cancels, "options off: the new inputs change nothing"); }
}

static void inputClock() {
    for (int hz : {30,45,60,72,80,90,100,120,144,165,240}) {
        bow::SampleClock s;
        double elapsed=0;
        bool duplicate=false;
        for (int n=0;n<=hz;++n) {
            auto ns=1000000000ll+n*1000000000ll/hz;
            auto ms=1000ull+n*1000ull/hz;
            elapsed+=s.step(true,true,ns,ms);
            for(int r=1;r<=10;++r)duplicate|=s.step(true,false,ns,ms+r)>0;
        }
        check(!duplicate && std::fabs(elapsed-1)<.00001, "one second of draw per second at every poll cadence");
        check(!s.step(true,true,2000000000ll,2001) && !s.interrupted, "identical XR time contributes zero");
        check(!s.step(true,true,1000000000ll,2005) && s.interrupted, "time reset does not charge");
        check(!s.step(true,true,1110000000ll,2115) && s.interrupted, "hitch cannot finish a gesture");
        s.step(false,true,0,2116);
        check(!s.step(true,true,0,2300) && s.interrupted, "first refocused sample is a new baseline");
        check(std::fabs(s.step(true,true,0,2311)-.011f)<1.e-6f, "legacy runtime uses fresh wall intervals");
    }
    float p[3]={.2f,1.f,-.45f};
    check(bow::trackedGrip(21,p,.8f,true), "tracked grip accepted");
    for (unsigned flags : {0u,1u,5u,17u,20u}) check(!bow::trackedGrip(flags,p,.8f,true), "invalid squeeze or tracking cannot shoot");
    check(!bow::trackedGrip(31,p,.8f,false), "mixed head sample cannot fire");
    p[0]=NAN;
    check(!bow::trackedGrip(31,p,.8f,true), "bad coordinates cannot charge");
}

int main() {
    inputClock();
    check(bow::selfTest(), "bow::selfTest"); check(bow::selfTestGates(), "bow::selfTestGates"); check(bow::selfTestOptions(), "bow::selfTestOptions");
    check(bow::selfTestDrawReady(), "bow::selfTestDrawReady"); check(bow::selfTestAimLine(), "bow::selfTestAimLine");
    check(bowprop::selfTest(), "bowprop::selfTest"); check(bowprop::seatEaseTest(), "bowprop::seatEaseTest"); check(bowprop::gripHoldTest(), "bowprop::gripHoldTest");
    normalShots(); easing(); lostHands(); putAway(); nocking(); unnocking(); fatigue(); shake(); zeroing(); anyOrder();
    printf("%s bow: handling, zeroing and fatigue - %d checks, %d failed\n", failed ? "FAIL" : "PASS", checks, failed);
    return failed ? 1 : 0;
}

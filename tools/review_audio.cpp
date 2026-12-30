// bow_vr_audio.h against a recording sound engine, at the headset's tick rates.
//   clang++ -std=c++17 -O2 -static -fno-exceptions -fno-rtti -I mod/src tools/review_audio.cpp -o review_audio.exe
#include "bow_vr_audio.h"
#include <cmath>
#include <cstdio>
#include <thread>
#include <vector>
using namespace bow_vr_audio;
static int fails = 0, checks = 0;
static void check(bool ok, const char *what) { ++checks; if (!ok) { ++fails; std::printf("FAIL: %s\n", what); } }

struct Engine {
    struct V { std::uint32_t id, event; int cue; bool ended, paused; int stopFade; };
    std::vector<V> all;                       // the mod's plays (cue 0..2) and the game's voices (cue -1)
    std::vector<std::uint64_t> jin;           // Jin's own sound objects
    bool refuse[CueCount]{};
    std::uint32_t newest[CueCount]{}, next = 100;
    unsigned unknown = 0, asked = 0;          // actions on an ID nobody ever had; plays asked for
    V *find(std::uint32_t id) { for (V &v : all) if (v.id == id) return &v; return nullptr; }
    std::uint32_t add(int cue, std::uint32_t event) { all.push_back({next, event, cue, false, false, -1}); return next++; }
    std::uint32_t play(int cue, std::uint32_t event) { ++asked; if (refuse[cue]) { newest[cue] = 0; return 0; } return newest[cue] = add(cue, event); }
    bool alive(int cue) { const V *v = find(newest[cue]); return v && !v->ended; }
    void stop(std::uint32_t id, int ms) { if (V *v = find(id)) { v->ended = true; v->paused = false; v->stopFade = ms; } else ++unknown; }
    void pause(std::uint32_t id, int) { if (V *v = find(id)) v->paused = true; else ++unknown; }
    void resume(std::uint32_t id, int) { if (V *v = find(id)) v->paused = false; else ++unknown; }
    bool owned(std::uint64_t object) const { for (std::uint64_t o : jin) if (o == object) return true; return false; }
    int count(int cue) const { int n = 0; for (const V &v : all) n += v.cue == cue; return n; }
    bool heard(int cue) { if (!newest[cue]) return false; const V *v = find(newest[cue]); return v && !v->ended && !v->paused; }
    int modPlaying() const { int n = 0; for (const V &v : all) n += v.cue >= 0 && !v.ended; return n; }
    int gamePaused() const { int n = 0; for (const V &v : all) n += v.cue < 0 && v.paused; return n; }
};
struct Rig {
    Engine e; Player p; In in; double ms = 100000, tick;
    explicit Rig(int hz = 90) : tick(1000.0 / hz) { in.now = 100000; in.scene = 5; in.live = false; step(); in.live = true; step(); }
    void step() { ms += tick; in.now = static_cast<std::uint64_t>(ms); p.step(in, e); }
    void wait(double forMs) { for (double end = ms + forMs; ms < end;) step(); }
    void hand() { in.nocked = false; in.inHand = true; in.draw = 0; step(); }
    void nock() { in.nocked = in.inHand = true; in.draw = 0; step(); }
    void away() { in.nocked = in.inHand = false; in.draw = 0; step(); }
    void loose() { in.shotAt = in.now; away(); }
    // the draw moved to `to` over `overMs`; the share of that time the tension was heard
    double pull(float to, double overMs) {
        const float from = in.draw; const double start = ms; int on = 0, n = 0;
        while (ms < start + overMs) { const double u = std::fmin(1.0, (ms + tick - start) / overMs); in.draw = from + float((to - from) * u); step(); ++n; on += e.heard(Tension); }
        return n ? double(on) / n : 0; }
    std::uint32_t burn(std::uint64_t object, std::uint32_t event = fireLoop) {   // the game starts a burning arrow's voice
        const std::uint32_t id = e.add(-1, event); Loop l; l.id = id; l.object = object; l.at = in.now; p.track(l, e); return id; }
    bool paused(std::uint32_t id) { return e.find(id)->paused; }
};

static void cues() {
    check(cueOf(0x607f5e32u) == Nock && cueOf(0xad3bbd4fu) == Tension && cueOf(0x7b482fdau) == Tension && cueOf(0x9140c4c7u) == Creak && cueOf(0xa635986cu) == Creak, "the five events the mod can stand in for");
    // sword, guard, hit, the bow's grab, arrow stop events, the burning loops: none of them may ever be left out
    for (std::uint32_t ev : {0u, 0x8481183bu, 0xdd32780eu, 0x02862143u, 0xe0c92435u, 0x1458ee95u, 0xaaeb6211u, 0x8e1ac032u, 0x05fc0af6u, 0xc0e7d483u, 0xdedca21bu, fireLoop, explosiveLoop})
        check(cueOf(ev) == -1, "every other event is the game's own");
    check(arrowLoop(fireLoop) && arrowLoop(explosiveLoop) && !arrowLoop(nockEvent) && !arrowLoop(0xc0e7d483u), "the two burning-arrow loops only");
}
static void nocks() {
    for (int hz : {30, 45, 72, 90, 120}) { Rig r(hz);
        check(r.e.asked == 0 && r.p.covers() == 0, "the bow up alone: nothing played, nothing of the game's left out");
        for (int i = 1; i <= 20; ++i) { r.hand(); r.wait(120); check(r.e.count(Nock) == i - 1, "an arrow in the hand makes no nock");
            r.nock(); check(r.e.count(Nock) == i, "one nock as the arrow seats"); r.wait(200); check(r.e.count(Nock) == i, "and only one"); r.loose(); r.wait(60); }
        check(r.e.count(Tension) == 0 && r.e.count(Creak) == 0, "no pull: no tension, no creak");
        check(r.e.modPlaying() == 1, "one nock voice at most, however fast you nock"); r.in.live = false; r.step(); check(r.e.modPlaying() == 0, "so the way out reaches it"); }
}
static void draws() {
    for (int hz : {30, 45, 72, 90, 120}) for (bool longbow : {false, true}) for (double over : {500.0, 1500.0, 4000.0, 10000.0}) {
        Rig r(hz); r.in.longbow = longbow; r.hand(); r.nock();
        const double share = r.pull(1.0f, over);
        check(share > .85, "the tension is heard through the whole pull, however slow, at every tick rate");
        check(r.e.count(Tension) == 1 && r.e.count(Creak) == 1, "one tension voice and one creak for one draw");
        check(r.e.find(r.e.newest[Tension])->event == (longbow ? tensionLong : tensionHalf) && r.e.find(r.e.newest[Creak])->event == (longbow ? creakLong : creakHalf), "each bow has its own");
        r.wait(220); check(!r.e.heard(Tension) && r.e.alive(Tension), "held still: quiet");
        r.wait(3000); check(!r.e.heard(Tension) && r.e.count(Tension) == 1 && r.e.count(Creak) == 1, "a long steady hold stays quiet");
        r.loose(); check(r.e.modPlaying() == 1 && r.e.alive(Nock), "loosed: tension and creak stopped (the nock rings out)");
        r.wait(2000); check(r.e.count(Tension) == 1, "nothing starts without an arrow"); }
    {   Rig r; r.hand(); r.nock(); r.pull(.5f, 400); r.wait(300); check(!r.e.heard(Tension), "half drawn and held");
        const auto voice = r.e.newest[Tension];
        check(r.pull(.7f, 300) > .8 && r.e.newest[Tension] == voice, "pulled on: the same voice goes on");
        r.pull(.3f, 2500); check(!r.e.alive(Tension), "let back slowly: stopped"); r.wait(300);
        check(r.pull(.6f, 400) > .8 && r.e.newest[Tension] != voice, "pulled again: heard again"); r.away(); check(!r.e.alive(Tension), "the arrow let go: stopped"); }
    {   Rig r; r.hand(); r.nock(); r.pull(.9f, 700); r.wait(300); int on = 0;   // a hand that trembles by 4 mm at the hold
        for (int i = 0; i < 400; ++i) { r.in.draw = .9f + .004f * std::sin(i * .7f); r.step(); on += r.e.heard(Tension); }
        check(on < 40 && r.e.count(Tension) == 1, "a trembling hold is still a hold"); }
    {   Rig r; r.hand(); r.nock(); r.pull(.9f, 600);
        for (int i = 0; i < 50; ++i) { r.in.draw = i % 2 ? .82f : .76f; r.step(); }
        check(r.e.count(Creak) == 1, "round the creak's edge: one creak");
        r.pull(.6f, 200); check(!r.e.alive(Creak), "let back: the creak stops"); r.pull(.9f, 300); check(r.e.count(Creak) == 2, "drawn full again: creaks again"); }
    {   Rig r; r.hand(); r.nock(); r.pull(.3f, 300); r.e.find(r.e.newest[Tension])->ended = true;   // a tension sound shorter than the draw
        check(r.pull(.9f, 2000) > .8 && r.e.count(Tension) == 2, "a sound that ended on its own is started again while you still pull"); }
    {   Rig r; r.hand(); r.nock(); r.in.draw = NAN; for (int i = 0; i < 20; ++i) r.step(); r.in.draw = 7.0f; r.step(); r.wait(50);
        check(r.p.anchor >= 0 && r.p.anchor <= 1, "a draw that is no number does no harm"); }
}
static void exits() {   // a menu, a scene, a hit, the bow away, third person, a load - from every state
    for (int state = 0; state < 6; ++state) for (bool load : {false, true}) {
        Rig r; r.e.jin = {637}; const auto burning = r.burn(637);
        r.step(); check(r.paused(burning), "no arrow in the hand: its burning is not heard");
        if (state >= 1) { r.hand(); check(!r.paused(burning), "the arrow taken: heard"); }
        if (state >= 2) r.nock();
        if (state >= 3) r.pull(.4f, 300);
        if (state >= 4) r.pull(1.0f, 500);
        if (state >= 5) r.wait(400);
        if (load) ++r.in.scene; else r.in.live = false;
        r.step();
        check(r.e.modPlaying() == 0, "every way out stops the mod's sounds at once");
        check(r.e.gamePaused() == 0, "and gives the game's voice back");
        check(r.p.covers() == 0, "and leaves none of the game's own out");
        const unsigned asked = r.e.asked; r.in.live = false; r.wait(500); check(r.e.asked == asked && r.e.gamePaused() == 0, "nothing plays or is held out there");
        r.in.live = true; r.step(); r.wait(300);
        check(r.e.count(Nock) == (state >= 2 ? 1 : 0), "back in play with the arrow still on the string: no second nock"); }
}
static void refusals() {
    Rig r; r.e.refuse[Nock] = r.e.refuse[Tension] = r.e.refuse[Creak] = true;
    r.hand(); r.nock(); r.pull(1.0f, 1000);
    check(r.p.covers() == 0 && r.e.modPlaying() == 0, "all refused: none of the game's own is left out");
    check(r.p.totals.refused[Nock] == 1 && r.p.totals.refused[Creak] == 1 && r.p.totals.refused[Tension] >= 2 && r.p.totals.refused[Tension] <= 5, "refused sounds are not hammered");
    r.loose(); r.e.refuse[Nock] = false; r.hand(); r.nock();
    check(r.p.covers() == (1u << Nock), "the nock works again: only the nock is covered");
    r.loose(); r.wait(100); check(r.p.covers() == (1u << Nock), "still covered while the bow is up (the game's own nock after a shot is not yours)");
    r.e.refuse[Tension] = r.e.refuse[Creak] = false; r.hand(); r.nock(); r.pull(1.0f, 600); check(r.p.covers() == 7u, "all accepted: all covered");
    r.loose(); r.e.refuse[Nock] = true; r.hand(); r.nock(); check((r.p.covers() & (1u << Nock)) == 0, "refused once: the game's own is back at once");
}
static void burning() {
    {   Rig r; const auto other = r.burn(9000); r.wait(3000); r.hand(); r.away(); r.wait(50);
        check(!r.paused(other) && r.p.totals.held == 0, "an archer's burning arrow is never touched");
        bool kept = false; for (const Loop &l : r.p.loops) kept |= l.id == other; check(!kept, "and forgotten"); }
    {   Rig r; const auto late = r.burn(637); r.step(); check(!r.paused(late), "an object not known yet is left alone");
        r.e.jin = {637}; r.step(); check(r.paused(late), "known as Jin's a moment later: held"); r.hand(); check(!r.paused(late), "heard with the arrow in the hand");
        r.away(); check(r.paused(late), "the arrow let go, not shot: held again"); }
    {   Rig r; r.e.jin = {637}; const auto shot = r.burn(637, explosiveLoop); r.hand(); r.nock(); r.pull(.8f, 500); r.loose(); r.wait(100);
        const auto same = r.burn(637); r.wait(900);
        check(!r.paused(shot) && !r.paused(same), "the arrow that was shot burns on in flight");
        const auto nextOne = r.burn(637); r.step(); check(r.paused(nextOne) && !r.paused(shot), "the game's next arrow is not in your hand yet"); r.hand(); check(!r.paused(nextOne), "now it is"); }
    {   Rig r; r.e.jin = {637, 652};   // arrow types switched 40 times with no arrow in the hand
        std::vector<std::uint32_t> ids; for (int i = 0; i < 40; ++i) { ids.push_back(r.burn(i % 2 ? 637 : 652, i % 3 ? fireLoop : explosiveLoop)); r.wait(150); }
        check(r.paused(ids.back()) && r.e.gamePaused() <= int(Player::maxLoops), "a voice that has to be forgotten is given back first");
        r.in.live = false; r.step(); check(r.e.gamePaused() == 0, "the bow put away: not one is left paused");
        check(r.p.totals.held == r.p.totals.returned, "each one held was given back once"); }
    {   Rig r; const auto id = r.burn(637); r.p.loops[0].at = r.in.now + 40; r.step(); r.e.jin = {637}; r.step(); check(r.paused(id), "a post stamped just after the tick's own time is no stale one"); }
    {   Rig r; r.e.jin = {637}; const auto id = r.burn(637); Loop l; l.id = id; l.object = 637; l.at = r.in.now; r.p.track(l, r.e); int kept = 0; for (const Loop &q : r.p.loops) kept += q.id == id; check(kept == 1, "the same voice is kept once"); }
}
static void inbox() {
    static Inbox box; Loop l; check(!box.take(l), "empty");
    box.publish(7, 637, 1000); check(box.take(l) && l.id == 7 && l.object == 637 && l.at == 1000 && !l.jins && !l.paused && !box.take(l), "one in, one out");
    for (std::uint32_t i = 1; i <= 50; ++i) box.publish(i, i, i);
    unsigned n = 0; std::uint32_t last = 0; bool rising = true; while (box.take(l)) { ++n; rising &= l.id > last; last = l.id; }
    check(n == Inbox::capacity && last == 50 && rising, "too many: the newest are kept, in order");
    {   static Inbox half; half.writing = true; check(!half.publish(9, 9, 9) && !half.take(l), "a post while another thread writes is dropped, never mixed in");
        half.writing = false; check(half.publish(3, 4, 5) && half.take(l) && l.id == 3 && !half.take(l), "and the next one arrives whole"); }
    static Inbox busy; std::atomic<bool> done{false}; bool whole = true; unsigned got = 0;
    std::thread a([] { for (std::uint32_t i = 1; i <= 100000; ++i) busy.publish(i, i * 3ull, i * 7ull); }), b([] { for (std::uint32_t i = 200001; i <= 300000; ++i) busy.publish(i, i * 3ull, i * 7ull); });
    std::thread c([&] { Loop q; while (!done) while (busy.take(q)) { ++got; whole &= q.object == q.id * 3ull && q.at == q.id * 7ull; } });
    a.join(); b.join(); done = true; c.join(); check(whole, "two threads posting: never a mixed one"); std::printf("inbox: %u of 200000 read under load\n", got);
}
static void soak() {   // random play: after every step out nothing is left behind, and no action ever names an unknown voice
    std::uint32_t seed = 12345; auto rnd = [&](unsigned n) { seed = seed * 1664525u + 1013904223u; return (seed >> 8) % n; };
    for (int run = 0; run < 60; ++run) { static const int hz[] = {30, 45, 72, 90, 120}; Rig r(hz[run % 5]); r.e.jin = {637};
        for (int i = 0; i < 400; ++i) { for (int c = 0; c < CueCount; ++c) r.e.refuse[c] = rnd(12) == 0;
            switch (rnd(9)) { case 0: r.hand(); break; case 1: r.nock(); break; case 2: r.away(); break; case 3: r.loose(); break; case 4: if (r.in.nocked) r.pull(rnd(100) * .01f, 20 + rnd(400)); break;
                case 5: r.burn(rnd(3) ? 637 : 9000); break; case 6: r.in.live = !r.in.live; break; case 7: if (rnd(6) == 0) ++r.in.scene; break; default: r.wait(rnd(300)); }
            r.step(); if (!r.p.live) check(r.e.modPlaying() == 0 && r.e.gamePaused() == 0 && r.p.covers() == 0, "random play: out means out");
            if (r.p.live && r.in.inHand) check(r.e.gamePaused() == 0, "random play: with an arrow in the hand nothing is held"); }
        r.in.live = false; r.step(); check(r.e.unknown == 0 && r.p.totals.held == r.p.totals.returned, "random play: the books balance"); }
}
int main() {
    cues(); nocks(); draws(); exits(); refusals(); burning(); inbox(); soak();
    std::printf("review_audio: %d checks, %d failure(s)\n", checks, fails); return fails ? 1 : 0;
}

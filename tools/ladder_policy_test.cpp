#include "../mod/src/ladder_policy.h"
#include "../mod/src/traversal.h"
#include <cassert>
#include <cstdio>

// Mirror the body tick's hero/action check, including the ordinary classifier
// after landing. The position of the head already includes previous turns.
struct WallJump {
    ladder_policy::Actions actions;
    traversal::State state;
    float applied = 0;
    float tick(uint64_t now, int mode, float yaw, float head, float dt, bool valid=true, uintptr_t actor=1) {
        using namespace traversal;
        const uint64_t launch = mode == 2 ? actions.ledge(actor, now) : 0;
        const bool ledge = state.ledgeEntry(now, mode, launch, actor);
        const Kind k = ledge ? Climb : classify(mode, false, state.kind);
        const float d = state.step(now, k, yaw, valid, wrap180(head + applied), dt, 20.f, false, ledge);
        assert(std::isfinite(d));
        assert(std::fabs(d) <= dt * 270.f / state.ladderSecPer180 + .001f);
        applied += d;
        return d;
    }
};

static void ledgeTurn(int hz, float angle) {
    using namespace traversal;
    WallJump jump;
    jump.actions.launch(1, 10, 0, ladder_policy::ledgeAction, 1000);
    const float dt = 1.f / hz, head = angle > 0 ? 151.f : -151.f;
    // Stand aligned at takeoff beyond the old settle deadline, then turn
    // through the wrap. The user can look around during and after the jump.
    for (int i = 0; i < 2*hz; ++i) {
        const uint64_t now = 1000 + i*1000/hz;
        const float sec = i*dt;
        const float progress = std::fmin(1.f, std::fmax(0.f, (sec-.32f)/.40f));
        const float yaw = wrap180(head + angle * progress);
        if (i == hz/2) jump.actions.launch(1, 11, 0, 0xa1d1449af2a95cf1ULL, now);
        if (i == hz) jump.actions.stop(10);
        const int mode = sec < 1.3f ? 2 : sec < 1.36f ? 3 : sec < 1.6f ? 4 : 20;
        const float d = jump.tick(now, mode, yaw, head + (sec > .5f ? 71.f : 0.f), dt);
        assert(d*angle >= -.01f);
        if (progress == 0.f) assert(!jump.state.turns && !d);
        if (sec > .49f && sec < .70f) assert(jump.applied * angle > 0.f && mode == 2);
        if (sec > .85f) assert(std::fabs(jump.applied-angle) < .01f);
    }
    assert(jump.state.entries == 1 && jump.state.turns == 1 && !jump.state.turning);
    assert(!jump.tick(3100, 4, 67.f, -121.f, dt)); // no re-aim after wall contact
    assert(!jump.tick(3200, 2, 67.f, -121.f, dt) && jump.state.kind == None);
}

static void wallHandoff(int hz, float airborne, float wall, float rate) {
    using namespace traversal;
    WallJump jump;
    jump.actions.launch(1, 10, 0, ladder_policy::ledgeAction, 1000);
    jump.state.ladderSecPer180 = rate;
    const float dt = 1.f/hz, head = wall < 0 ? -153.f : 153.f;
    // The first grab frame is still at the airborne heading. Jin can finish
    // rotating across the 4 -> 20 switch. The headset moves independently.
    for (int i = 0; i < 3*hz; ++i) {
        const uint64_t now = 1000 + 1000*i/hz;
        const float after = (i-hz)*dt;
        if (i == hz-1) jump.actions.stop(10);
        const int mode = i < hz-1 ? 2 : i == hz-1 ? 3 : after < .055f ? 4 : 20;
        const float progress = std::fmin(1.f, std::fmax(0.f, (after-.025f)/.09f));
        float offset = airborne + (wall-airborne)*progress;
        if (after > .35f) offset += 72.f; // unrelated motion after settlement
        const float look = head + (i > hz/2 ? -86.f : 0.f);
        const float d = jump.tick(now, mode, wrap180(head+offset), look, dt);
        assert(d*wall >= -.01f);
        if (i == hz) {
            if (std::fabs(airborne) < 20.f) assert(!jump.applied && !jump.state.turns);
            else assert(jump.applied*airborne > 0.f && jump.state.turns == 1);
        }
    }
    const bool shouldTurn = std::fabs(wall) >= 20.f;
    assert(jump.state.entries == 1 && jump.state.turns == (shouldTurn ? 1u : 0u));
    assert(!jump.state.pending && !jump.state.turning);
    assert(std::fabs(jump.applied - (shouldTurn ? wall : 0.f)) < .01f);
}

static void ledgeGates() {
    using namespace ladder_policy;
    using namespace traversal;
    Actions a;
    a.launch(1, 10, 0, ledgeAction, 1000);
    assert(!a.active(1) && !a.ledge(0,1000) && !a.ledge(2,1000));
    assert(!a.ledge(1,999) && a.ledge(1,1000)==1000);
    a.launch(1, 10, 0, 1, 1010);
    assert(!a.ledge(1,1010)); // pooled object
    a.launch(1, 10, animationClass, ledgeAction, 1020);
    assert(a.active(1) && !a.ledge(1,1020));
    a.launch(1, 11, 0, ledgeAction, 1030);
    a.reset();
    assert(!a.ledge(1,1040) && !a.active(1));

    // Normal jumps, airborne beam approaches and jumps to ladders must not
    // steer. A raised hand or a large heading alone is insufficient.
    const uint64_t other[] = {0, 0x4febc9b4f7c0810bULL, 0xd7886b31fb35e378ULL,
                              0x8b90d50610b40d06ULL, 0xa1d1449af2a95cf1ULL};
    for (uint64_t id : other) {
        WallJump ordinary;
        ordinary.actions.launch(1, 20, 0, id, 1000);
        for (int i=0; i<150; ++i)
            assert(!ordinary.tick(1000+i*10, i < 100 ? 2 : i < 105 ? 3 : 4, 151, 0, .01f));
        assert(!ordinary.state.entries);
    }
    State gate;
    assert(!gate.ledgeEntry(1000,1,1000,1) && !gate.ledgeEntry(1000,3,1000,1));
    assert(!gate.ledgeEntry(1300,2,1000,1) && !gate.ledgeEntry(1000,2,1001,1));
    assert(gate.ledgeEntry(1000,2,1000,1) && !gate.ledgeEntry(1010,2,1000,2));
    assert(!gate.ledgeEntry(1601,2,0,1) && !gate.ledgeEntry(3001,2,1000,1));

    WallJump abort;
    abort.actions.launch(1, 10, 0, ledgeAction, 1000);
    assert(abort.tick(1000, 2, 172, 0, .01f)>0);
    assert(!abort.tick(1010, 1, 172, 0, .01f));
    assert(!abort.tick(1020, 2, 172, 0, .01f)); // same launch cannot rearm
    assert(abort.state.kind == None && !abort.state.turning);
    abort.actions.launch(1, 10, 0, ledgeAction, 1040);
    assert(abort.tick(1040, 2, -112, 0, .01f)<0);
    assert(!abort.tick(1050, 2, -135, 0, .01f, false));
    assert(!abort.tick(1060, 2, -135, 0, .01f));

    WallJump stop;
    stop.actions.launch(1, 10, 0, ledgeAction, 1000);
    assert(stop.tick(1000, 2, 170, 0, .01f)>0);
    stop.actions.stop(10);
    assert(!stop.tick(1010, 2, 110, 0, .01f)); // Stop cannot drive an aborted turn
    assert(!stop.tick(1020, 1, 110, 0, .01f));

    WallJump wrap;
    wrap.actions.launch(1, 10, 0, ledgeAction, 1000);
    for (int i=0;i<70;++i)
        assert(wrap.tick(1000+i*10, i<60 ? 2 : 4, i<25 ? 179.f : -179.f, 0, .01f)>=0);
    assert(std::fabs(wrap.applied-181.f)<.01f && wrap.state.turns==1);

    WallJump still;
    still.actions.launch(1, 10, 0, ledgeAction, 1000);
    assert(!still.tick(1000, 2, 10, 0, .01f));
    assert(!still.tick(1100, 2, 10, 100, .01f));
    still.actions.stop(10);
    assert(!still.tick(1200, 2, 160, 100, .01f));
    assert(!still.tick(1400, 4, 10, 100, .01f) && !still.state.turns);

    WallJump late;
    late.state.ladderSecPer180 = .60f;
    late.actions.launch(1, 10, 0, ledgeAction, 1000);
    for (int i=0;i<120;++i)
        late.tick(1000+i*10, i < 30 ? 2 : 4, i<25 ? 22.f : i<30 ? 155.f : 172.f, 0, .01f);
    assert(std::fabs(late.applied-172.f)<.01f && late.state.turns==1 && !late.state.turning);

    // A continually changing wall facing must release at the 250 ms deadline.
    WallJump moving;
    moving.actions.launch(1, 10, 0, ledgeAction, 1000);
    for (int i=0; i<120; ++i)
        moving.tick(1000+i*10, i<40 ? 2 : 4, i<40 ? 0.f : 2.f*(i-40), 0, .01f);
    assert(std::fabs(moving.applied-50.f)<.01f && moving.state.turns==1 && !moving.state.turning);
}

// The wall path goes through classify(), unlike a native ladder. Test both
// from the same heading, including transitions between a grab and a mantle.
static void wallEntry(int hz, float angle, float secondsPerHalfTurn, bool mantleFirst) {
    using namespace traversal;
    State wall, ladder;
    wall.ladderSecPer180 = ladder.ladderSecPer180 = secondsPerHalfTurn;
    const float dt = 1.f / hz;
    const float yaw = angle < 0 ? 170.f : -170.f;
    const float head = wrap180(yaw - angle);
    float total = 0.f;
    for (int frame = 0; frame < 2 * hz; ++frame) {
        const uint64_t now = 1000 + frame * 1000 / hz;
        const int mode = frame == 0 ? (mantleFirst ? 20 : 4) : (frame / 3 % 2 ? 20 : 4);
        const Kind kind = classify(mode, frame == 0 && !mantleFirst, wall.kind);
        assert(kind == Climb);
        // Looking away after entry must never retarget or restart the turn.
        const float look = wall.turns ? wrap180(head + 90.f) : head;
        const float expected = ladder.step(now, Ladder, yaw, true, look, dt, 20.f);
        const float applied = wall.step(now, kind, yaw, true, look, dt, 20.f);
        assert(std::fabs(applied - expected) < .0001f);
        assert(std::isfinite(applied) && applied * angle >= 0.f);
        total += applied;
    }
    assert(wall.entries == 1 && wall.turns == 1 && !wall.turning && !wall.pending);
    assert(std::fabs(total - angle) < .01f);
    assert(std::fabs(wall.duration - std::fmax(.12f, std::fabs(angle) * secondsPerHalfTurn / 180.f)) < .0001f);
}

static void traversalTiming() {
    using namespace traversal;
    // Recorded wall entry angles, the short-turn floor, and a saved custom rate.
    const int rates[] = {30, 60, 72, 80, 90, 100, 120, 144, 165};
    for (int hz : rates) {
        wallHandoff(hz, 0.f, 0.f, .25f);
        wallHandoff(hz, 8.f, 14.f, .60f);
        wallHandoff(hz, 0.f, 172.f, .25f);
        wallHandoff(hz, -12.f, -112.f, .60f);
        wallHandoff(hz, 64.f, 151.f, .60f);
        wallHandoff(hz, -38.f, -98.f, .25f);
        ledgeTurn(hz, 172.f);
        ledgeTurn(hz, 112.f);
        ledgeTurn(hz, -151.f);
        ledgeTurn(hz, -98.f);
        wallEntry(hz, 128.f, .25f, false);
        wallEntry(hz, -151.f, .25f, false);
        wallEntry(hz, -98.f, .25f, false);
        wallEntry(hz, 25.f, .25f, true);
        wallEntry(hz, -179.f, .60f, true);
    }
    // A moving facing hits the same settle deadline on either kind of climb.
    State wall;
    for (int i = 0; i <= 25; ++i) {
        wall.step(1000 + 10*i, Climb, 60.f + i, true, 0.f, .01f, 20.f);
        assert(wall.turns == (i == 25 ? 1u : 0u));
    }
    State beam;
    for (int i = 0; i < 100; ++i)
        assert(beam.step(1000 + 10*i, classify(4, false, beam.kind), 120, true, 0, .01f, 20) == 0.f);
    assert(!beam.entries && !beam.turns);
    const Kind other[] = {Grapple, Crawl};
    for (Kind kind : other) {
        State s;
        for (int i = 0; i < 10; ++i)
            assert(s.step(1000 + 10*i, kind, 120, true, 0, .01f, 20) == 0.f);
        for (int i = 10; i < 20; ++i)
            s.step(1000 + 10*i, kind, 120, true, 0, .01f, 20);
        assert(s.turning && s.turns == 1 && std::fabs(s.duration - 1.5f) < .0001f);
    }
}

int main(){
    ledgeGates();
    traversalTiming();
    ladder_policy::Actions actions;
    actions.launch(1,101,304);assert(actions.active(1)&&!actions.active(2));
    actions.launch(1,102,304);actions.stop(101);assert(actions.active(1));
    actions.stop(102);assert(!actions.active(1));
    actions.launch(1,103,304);actions.launch(1,103,303);assert(!actions.active(1));
    actions.launch(2,104,304);assert(!actions.active(1));actions.reset();assert(!actions.active(2));
    for(uintptr_t i=0;i<9;++i)actions.launch(1,200+i,304);
    assert(!actions.active(1)); // overflow refuses incomplete lifetime tracking
    assert(!ladder_policy::blockMovement(true,true));
    assert(ladder_policy::blockMovement(true,false));
    assert(!ladder_policy::blockMovement(false,false));
    const float headings[]={-130.f,130.f};
    for(float initial:headings) {
        traversal::State turn;float sum=0;unsigned completedAt=0;
        for(unsigned i=0;i<350;++i){const float d=turn.step(1000+i*10,traversal::Ladder,15,true,initial,.01f,20);
            assert(std::isfinite(d)&&std::fabs(d)<=11.0f);sum+=d;   // 23 Nov (owner: "Turning for ladders still takes too long"): 0.25 s per 180 deg - at most 11 deg in a 10 ms tick (was 3.61: 0.6 s for 145 deg)
            if(!completedAt&&turn.turns&&!turn.turning)completedAt=i*10;}
        assert(completedAt>0&&completedAt<=400);   // 23 Nov: settled and turned inside 0.4 s (was 0.9)
        assert(std::fabs(sum-traversal::wrap180(15-initial))<.01f&&turn.turns==1);
        for(unsigned i=0;i<100;++i)assert(turn.step(4500+i*10,traversal::Ladder,15,true,-45,.01f,20)==0);
        assert(turn.step(5600,traversal::None,15,true,-45,.01f,20)==0&&!turn.turning);
    }
    assert(traversal::selfTest());
    std::puts("PASS airborne wall entry, native ladder lifetime and input, wall and mantle turns, other traversal timing");
}

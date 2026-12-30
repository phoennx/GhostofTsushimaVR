// Standalone production math and calibrated pose replay. No engine or runtime.
#include "../mod/src/first_steps_equipment.h"
#include <cstdio>
#include <cstring>

using namespace first_steps;
namespace {
int checks = 0, failures = 0;
void check(bool ok, const char *label) {
    ++checks;
    if (!ok && ++failures <= 8) std::fprintf(stderr, "FAIL %s\n", label);
}
float angle(Point a, Point b) {
    return 114.59156f * std::asinf(fminf(1.f, .5f * distance(unit(a), unit(b))));
}
Point axis(const bowprop::A &pose, const float *v) {
    return {bowprop::dot(pose.R, v), bowprop::dot(pose.R+3, v), bowprop::dot(pose.R+6, v)};
}

float worstCatch = 0, worstStep = 0;
void play(int hz, float height, bool heavy, bool shoot, bool weighted) {
    Equipment e;
    const bowprop::Ax axes{{0,1,0}, {1,0,0}, {-7.1f,3.5f,-3.9f}, 1, true};
    e.bowAxes(axes, -65, -10, -30);
    e.bowWeight = weighted ? (heavy ? .08f : .03f) : 0.f;
    e.steadyBow = weighted;
    e.archery.bowSt = bow::B_HELD;
    e.archery.arrow = bow::A_HAND;
    e.archery.gripWas[0] = e.archery.gripWas[1] = true;
    Sample sample{};
    auto &left = sample.h[0], &right = sample.h[1];
    left.valid = right.valid = left.grip = right.grip = true;
    left.p = {-.20f, -.12f, -.50f};
    left.rotation = {0, .38268343f, 0, .92387953f};
    const Point f = rotate(left.aim(), e.bowForward), u = rotate(left.aim(), e.bowUp);
    const Point lateral = add(mul(cross(f,u), .04f), mul(u, height));
    const float dt = 1.f / hz;
    bow::Out out;
    auto tick = [&](float depth) {
        right.p = add(subtract(left.p, mul(f, depth)), lateral);
        bow::In in{};
        e.bowInput(sample, dt, in);
        in.longbow = heavy;
        e.archery.step(in, e.bowConfig, out);
        e.bowAim.update(e.archery, e.bowConfig, in, out.fired, e.bowWeight, e.steadyBow, .14f, 6, 45);
        bowprop::A model{};
        check(e.heldBowModel(left, model), "valid grip transform");
        const Point direction = unit(axis(model, axes.shoot));
        check(distance(add(point(model.t),axis(model,axes.grip)), left.p)<1e-5f, "authored grip stays in the fist");
        check(distance(direction, point(e.bowAim.direction)) < 1e-5f, "visible line equals weighted aim");
        check(std::fabs(dot(axis(model,axes.limb),axis(model,axes.limb))-.0001f)<1e-8f,
              "pivot retains model scale");
        return direction;
    };
    const Point before = tick(-.20f);
    check(e.archery.arrow == bow::A_HAND, "approach");
    Point prior = tick(.18f);
    check(e.archery.arrow == bow::A_NOCKED && !e.archery.armed && !out.draw, "high catch without a draw");
    worstCatch = fmaxf(worstCatch, angle(prior,before));
    check(distance(before,prior)<1e-6f && !e.bowAim.pivot(), "seating alone cannot turn the bow");
    for (int i=0; i<20; ++i) check(distance(tick(.18f),before)<1e-6f, "no delayed turn on slack");
    auto sweep = [&](int mm) {
        const Point next = tick(.18f + .0005f*mm);
        worstStep = fmaxf(worstStep, angle(next,prior));
        check(angle(next,prior)<1.5f, "continuous half-millimetre draw and let-down");
        prior = next;
    };
    for (int i=1; i<=180; ++i) sweep(i);
    check(e.archery.armed && e.bowAim.steering, "two-hand aim after a pull");
    if (shoot) {
        for (int i=0; i<2*hz; ++i) prior = tick(.68f);
        check(distance(prior,unit(subtract(left.p,right.p))) < 1e-4f, "settled two-hand trajectory");
        right.grip=false;
        const Rotation turn{0,0,.258819f,.9659258f};
        left.rotation = multiply(turn,left.rotation);
        const Point released = tick(.68f);
        check(out.fired && distance(released,rotate(turn,prior))<1e-5f, "release preserves wrist-relative swing");
    } else {
        for (int i=179; i>=0; --i) sweep(i);
        check(!out.fired, "no shot on let-down");
    }
    for (int i=0; i<hz/3; ++i) prior = tick(.18f);
    check(!e.bowAim.pivot() && distance(prior,rotate(left.aim(),e.bowForward))<1e-5f, "settles onto the live wrist");
}

// A high catch can snap back to slack in one packet. A millimetre of
// renewed tension in the next packet must not throw away the return.
void reengage() {
    bow::Sys s; bow::Cfg c; bow::In in{}; bow::BowAim a;
    in.bowFwd[2] = -1; in.bowUp[1] = 1; in.dt = .005f;
    in.fwdOk = in.upOk = in.valid[0] = in.valid[1] = true;
    s.arrow = bow::A_NOCKED; s.armed = true; s.pullM = .08f; s.restD = .24f;
    in.hand[1][0] = .04f; in.hand[1][1] = .15f; in.hand[1][2] = .26f;
    a.update(s,c,in,false,0,false,.14f,6,45);
    s.armed = false;
    for (int i = 0; i < 40; ++i) {
        const Point prior = point(a.direction);
        s.pullM = (i>0 && i<10) ? .001f : 0.f;
        in.hand[1][2] = .18f + s.pullM;
        a.update(s,c,in,false,0,false,.14f,6,45);
        check(angle(prior,point(a.direction)) < 4.f, "tiny re-engagement during a let-down");
    }
    check(!a.pivot(), "a repeated slack sample cannot perpetuate a return");
}

void boundaries() {
    bow::Sys s; bow::Cfg c; bow::In in{}; bow::BowAim a;
    in.fwdOk = in.upOk = in.valid[0] = in.valid[1] = true;
    in.bowFwd[2] = -1; in.bowUp[1] = 1; in.dt = .011f;
    s.arrow = bow::A_NOCKED; s.armed = true;
    float line[3];
    for(float z : {-.1f, .0f, .003f, .0499f, .05f}){
        in.hand[1][2] = z;
        check(bow::aimLine(s,c,in,line)==0 && point(line).z==-1, "crossed or short lever cannot flip");
    }
    in.hand[1][0] = .32f; in.hand[1][2] = .0001f;
    check(bow::aimLine(s,c,in,line)<.001f && point(line).z<-.9999f, "no jump when crossing the grip plane");
    in.hand[1][2] = .45f;
    a.update(s,c,in,false,.03f,true,.14f,6,45);
    const auto prev = a;
    in.dt = 0; in.hand[1][0] = -.7f;
    for(int i=0;i<300;++i)a.update(s,c,in,false,.03f,true,.14f,6,45);
    check(!std::memcmp(a.direction,prev.direction,sizeof a.direction) && a.turn==prev.turn, "duplicates cannot advance lag or shake");
    c.fireMin=.05f; c.drawM=.2f;
    s.armed=false; s.pullM=.01f;
    check(bow::aimLine(s,c,in,line)>.9999f,"custom draw reaches the full line at its own threshold");
}
}
int main() {
    check(bow::selfTestAimLine(), "built-in aim tests");
    boundaries();
    reengage();
    for(int hz:{72,90,120}) for(float height:{-.15f,0.f,.15f,.20f})
        for(bool heavy:{false,true}) for(bool shot:{false,true}) for(bool weighted:{false,true})
            play(hz,height,heavy,shot,weighted);
    std::printf("%s bow aim: %d checks, %d failures, worst seat %.5f deg, worst 0.5 mm step %.4f deg\n",
                failures?"FAIL":"PASS",checks,failures,worstCatch,worstStep);
    return failures ? 1 : 0;
}

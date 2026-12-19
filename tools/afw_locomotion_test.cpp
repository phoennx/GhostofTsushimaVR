#include "../mod/src/afw_locomotion.h"
#include <cassert>
#include <cmath>
#include <cstdio>

// The world anchor of a player who walks at v (m/s, world X/Y at the start, turning with the body as a stick walk does) and turns at
// w (deg/s) about the head, t seconds in: a constant screw. World +Z is up; LOCAL x right, y up, -z forward; 100 world units per
// metre, the origin far from zero as in the game.
static afwm::Anc anchorAt(double t, const double v[2], double w, const double head[3]) {
    const double yaw = w * t / 57.29577951308232, c = std::cos(yaw), s = std::sin(yaw);
    const double B[3][3] = {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}};   // LOCAL axes in the world at yaw 0
    const double o0[3] = {312000.0, -241000.0, 1500.0};
    double L[3][3];
    for (int col = 0; col < 3; col++) {
        L[0][col] = 100 * (c * B[0][col] - s * B[1][col]);
        L[1][col] = 100 * (s * B[0][col] + c * B[1][col]);
        L[2][col] = 100 * B[2][col];
    }
    // The head (a LOCAL point) is the pivot: its world position only walks.
    double hw0[3]; for (int r = 0; r < 3; r++) hw0[r] = o0[r] + 100 * (B[r][0] * head[0] + B[r][1] * head[1] + B[r][2] * head[2]);
    // The integral of the turning walk: (R(w t) - I) J^-1 / w, or v t without a turn.
    const double wr = w / 57.29577951308232;
    const double I[2][2] = {{wr ? s / wr : t, wr ? (c - 1) / wr : 0}, {wr ? (1 - c) / wr : 0, wr ? s / wr : t}};
    const double hw[3] = {hw0[0] + 100 * (I[0][0] * v[0] + I[0][1] * v[1]), hw0[1] + 100 * (I[1][0] * v[0] + I[1][1] * v[1]), hw0[2]};
    afwm::Anc a{}; a.ok = true;
    for (int r = 0; r < 3; r++) {
        a.o[r] = float(hw[r] - (L[r][0] * head[0] + L[r][1] * head[1] + L[r][2] * head[2]));
        for (int col = 0; col < 3; col++) a.L[r * 3 + col] = float(L[r][col]);
    }
    return a;
}
static uint32_t usAt(double t) { return uint32_t(int64_t(t * 1e6) + 4294962296ll); }   // the 32-bit stamp wraps 5 ms in
static afw_locomotion::Tick tick(uint32_t frame, double t, const double v[2], double w, const double head[3]) {
    return {frame, usAt(t), anchorAt(t, v, w, head), true};
}
static void expectMoved(const GvPose &moved, const GvPose &truth, float mm, float deg) {
    double d2 = 0; for (int i = 0; i < 3; i++) d2 += double(moved.p[i] - truth.p[i]) * (moved.p[i] - truth.p[i]);
    const float angle = afwm::qAngDeg(moved.q, truth.q);   // the chord: acos reads ~0.03 deg for float-identical rotations
    if (!(std::sqrt(d2) * 1000 <= mm && angle <= deg)) {
        std::printf("off by %.3f mm, %.4f deg\n", std::sqrt(d2) * 1000, angle); std::fflush(stdout);
        assert(false);
    }
}

int main() {
    using namespace afw_locomotion;
    const double head[3] = {0.8, 1.6, -0.4}, step = 0.0133, refresh = 1.0 / 90;
    const int64_t display0 = 7000000000000ll;
    GvPose eye{}; eye.q[1] = 0.2588190f; eye.q[3] = 0.9659258f; eye.p[0] = 0.83f; eye.p[1] = 1.6f; eye.p[2] = -0.4f;
    const struct { double v[2], w; } cases[] = {{{4.8, 1.2}, 0}, {{0, 0}, 150}, {{3.0, -2.0}, -220}, {{0, 0}, 0}};
    for (const auto &c : cases) {
        State s; Move m;
        s.note(7, 1, tick(100, 0, c.v, c.w, head));
        assert(s.correction(100, display0, m) == kNoRate);
        s.note(7, 1, tick(101, step, c.v, c.w, head));
        // The first present of a tick learns the usual delay and moves nothing.
        const int64_t first = display0 + int64_t(step * 1e9);
        assert(s.correction(101, first, m) == kMoved && metres(m) < 1e-6f && angleDeg(m) < 1e-4f);
        // Shown one and two refreshes later (a repeat): the room moved on by that much.
        for (int n = 1; n <= 2; n++) {
            double ahead = 0;
            assert(s.correction(101, first + int64_t(n * refresh * 1e9), m, &ahead) == kMoved);
            assert(std::fabs(ahead - n * refresh * 1e3) < 1e-6);
            GvPose moved = eye; pose(m, moved);
            afwm::Pose in{}, truth{}; float C[3][3];
            for (int i = 0; i < 4; i++) in.q[i] = eye.q[i];
            for (int i = 0; i < 3; i++) in.p[i] = eye.p[i];
            assert(afwm::rebase(in, anchorAt(step, c.v, c.w, head), anchorAt(step + n * refresh, c.v, c.w, head), truth, C, true));
            GvPose want{}; for (int i = 0; i < 4; i++) want.q[i] = truth.q[i]; for (int i = 0; i < 3; i++) want.p[i] = truth.p[i];
            expectMoved(moved, want, 0.5f, 0.01f);
            // A world UI point follows the same move.
            float p[3] = {eye.p[0], eye.p[1], eye.p[2]}; point(m, p);
            for (int i = 0; i < 3; i++) assert(std::fabs(p[i] - moved.p[i]) < 1e-6f);
        }
        // An image older than the newest tick is still known; an unknown frame is declared unchanged.
        assert(s.correction(100, first, m) == kMoved);
        assert(s.correction(55, first, m) == kOtherFrame && metres(m) == 0);
        // A hitch holds at the 45 ms move rather than snapping back; a pause (beyond 250 ms) is declared unchanged.
        Move hold, at45;
        assert(s.correction(101, first + 60000000, hold) == kMoved && s.correction(101, first + 45000000, at45) == kMoved);
        assert(std::fabs(metres(hold) - metres(at45)) < 1e-6f && std::fabs(angleDeg(hold) - angleDeg(at45)) < 1e-4f);
        assert(s.correction(101, first + 300000000, m) == kLate && metres(m) == 0);
        // The next tick re-learns the delay from its own first present: on time again, no move.
        s.note(7, 1, tick(102, 2 * step, c.v, c.w, head));
        assert(s.correction(102, display0 + int64_t(2 * step * 1e9), m) == kMoved && metres(m) < 1e-5f);
    }
    {   // Without the DLL's re-base each image stays in its own room, one tick behind the newest: the same move from its own tick time.
        const double v[2] = {3.0, -2.0}, w = -220; State s; Move m;
        s.note(3, 1, tick(200, 0, v, w, head)); s.note(3, 1, tick(201, step, v, w, head));
        assert(s.correction(200, display0, m) == kMoved && metres(m) < 1e-6f);
        s.note(3, 1, tick(202, 2 * step, v, w, head));
        const int64_t first = display0 + int64_t(step * 1e9), repeat = first + int64_t(refresh * 1e9);
        assert(s.correction(201, first, m) == kMoved && metres(m) < 1e-5f);
        assert(s.correction(201, repeat, m) == kMoved);
        GvPose moved = eye; pose(m, moved);
        afwm::Pose in{}, truth{}; float C[3][3];
        for (int i = 0; i < 4; i++) in.q[i] = eye.q[i];
        for (int i = 0; i < 3; i++) in.p[i] = eye.p[i];
        assert(afwm::rebase(in, anchorAt(step, v, w, head), anchorAt(step + refresh, v, w, head), truth, C, true));
        GvPose want{}; for (int i = 0; i < 4; i++) want.q[i] = truth.q[i]; for (int i = 0; i < 3; i++) want.p[i] = truth.p[i];
        expectMoved(moved, want, 0.5f, 0.01f);
    }
    {   // A cut (the camera jumps 3 m in one tick) is not motion; a new epoch forgets everything.
        const double still[2] = {0, 0}; State s; Move m;
        s.note(1, 1, tick(10, 0, still, 0, head));
        afw_locomotion::Tick jump = tick(11, step, still, 0, head); jump.anc.o[0] += 300;
        s.note(1, 1, jump);
        s.correction(11, display0, m);
        assert(s.correction(11, display0 + 11000000, m) == kNoRate && metres(m) == 0);
        s.note(2, 1, tick(12, 2 * step, still, 0, head));
        assert(!s.prev.ok && s.cur.frame == 12 && s.correction(12, display0, m) == kNoRate);
        // An older image read after a newer one does not step back.
        s.note(2, 1, tick(13, 3 * step, still, 0, head));
        s.note(2, 1, tick(12, 2 * step, still, 0, head));
        assert(s.cur.frame == 13 && s.prev.frame == 12);
    }
    {   // Screw power: m^1 is m, m^0 is identity, m^2 is m twice.
        Move m{}; const float h = 0.3f; m.q[1] = std::sin(h); m.q[3] = std::cos(h); m.t[0] = 0.4f; m.t[1] = 0.1f; m.t[2] = -0.2f;
        Move one, zero, two; power(m, 1, one); power(m, 0, zero); power(m, 2, two);
        GvPose a{}, b{}, c{}; a.q[3] = b.q[3] = c.q[3] = 1; a.p[0] = b.p[0] = c.p[0] = 1.5f;
        pose(one, a); pose(m, b); expectMoved(a, b, 0.001f, 0.001f);
        a = GvPose{}; a.q[3] = 1; a.p[0] = 1.5f; pose(zero, a); assert(metres(zero) < 1e-6f && std::fabs(a.p[0] - 1.5f) < 1e-6f);
        pose(two, c); a = GvPose{}; a.q[3] = 1; a.p[0] = 1.5f; pose(m, a); pose(m, a); expectMoved(c, a, 0.001f, 0.001f);
    }
    std::puts("AFW locomotion: walking, turning, both, still, repeats, own-room images, wrap, unknown frames, stalls, cuts, epochs, screw power PASS");
}

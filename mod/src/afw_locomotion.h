// AFW locomotion compensation (afw_locomotion, default 1). Pure C++: GoTVRHost includes it, tools/afw_locomotion_test.cpp checks it.
// Owner report: stutter "when moving around characters", "not only an FPS problem". The game makes ~70-85 AFW images a second for
// a 90 Hz headset, so some refreshes repeat an image and others show one later than usual. Every image is declared in the room of
// the newest published tick (the DLL re-bases older poses into it). The runtime then corrects head motion only: stick walking and
// smooth turning move that room in the world, so the world stopped for a refresh and then jumped. The jump is v * dt / distance:
// ~2 deg on a character 1.5 m away at a run, nothing on distant scenery.
// Here the room motion between the two newest ticks (their world anchors and camera-tick times) is extrapolated to each present's
// display time, and the declared poses move through it, as the DLL's re-base moves older images. Display time maps to camera-tick
// time with the usual delay (a running mean over each tick's first present), so a late or repeated image is moved by how much
// later it is shown than usual. The runtime's reprojection then corrects the rest: turning exactly, walking through the depth layer.
#pragma once
#include <cmath>
#include <cstdint>
#include "afwmotion.h"
#include "gotvr_shared.h"

namespace afw_locomotion {
// A published AFW image: the raw frame its anchor belongs to, its camera-tick time (low 32 bits of QPC microseconds) and the anchor.
struct Tick { uint32_t frame = 0, us = 0; afwm::Anc anc{}; bool ok = false; };
// A rigid motion of OpenXR LOCAL space (metres): x -> R x + t, R as quaternion x y z w.
struct Move { float q[4] = {0, 0, 0, 1}; float t[3] = {}; };

inline void rotate(const float q[4], const float v[3], float out[3]) {
    const float u[3] = {q[0], q[1], q[2]}, w = q[3];
    const float c[3] = {2 * (u[1] * v[2] - u[2] * v[1]), 2 * (u[2] * v[0] - u[0] * v[2]), 2 * (u[0] * v[1] - u[1] * v[0])};
    out[0] = v[0] + w * c[0] + (u[1] * c[2] - u[2] * c[1]);
    out[1] = v[1] + w * c[1] + (u[2] * c[0] - u[0] * c[2]);
    out[2] = v[2] + w * c[2] + (u[0] * c[1] - u[1] * c[0]);
}
inline void point(const Move &m, float p[3]) { float r[3]; rotate(m.q, p, r); for (int i = 0; i < 3; i++) p[i] = r[i] + m.t[i]; }
inline void pose(const Move &m, GvPose &p) {
    point(m, p.p);
    const float *a = m.q, *b = p.q;
    const float q[4] = {a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
                        a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
    for (int i = 0; i < 4; i++) p.q[i] = q[i];
}
inline float angleDeg(const Move &m) {
    const float v = std::sqrt(m.q[0] * m.q[0] + m.q[1] * m.q[1] + m.q[2] * m.q[2]);
    return 2 * std::atan2(v, std::fabs(m.q[3])) * 57.2957795f;
}
inline float metres(const Move &m) { return std::sqrt(m.t[0] * m.t[0] + m.t[1] * m.t[1] + m.t[2] * m.t[2]); }
// The room motion from an older anchor to a newer one: where a world point's LOCAL coordinates move (afwm::rebase of each point).
inline bool between(const afwm::Anc &older, const afwm::Anc &newer, Move &m) {
    afwm::Pose id{}, out{}; id.q[3] = 1; float C[3][3];
    if (!afwm::rebase(id, older, newer, out, C, true)) return false;
    float n = 0; for (float v : out.q) n += v * v;
    if (!(n > 0.5f && n < 1.5f)) return false;
    n = 1 / std::sqrt(n); for (int i = 0; i < 4; i++) m.q[i] = out.q[i] * n;
    for (int i = 0; i < 3; i++) m.t[i] = out.p[i];
    return true;
}
// m^f for a constant-velocity screw: the angle scales by f about the same axis; the translation along the axis scales by f, across it
// (I - R^f)(I - R)^-1 = sin(f a / 2) / sin(a / 2) times a turn by (f - 1) a / 2 about the axis.
inline void power(const Move &m, double f, Move &out) {
    double q[4] = {m.q[0], m.q[1], m.q[2], m.q[3]}; if (q[3] < 0) for (double &v : q) v = -v;
    const double s = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]), a = 2 * std::atan2(s, q[3]);
    if (s < 1e-9) {
        out = Move{};
        for (int i = 0; i < 3; i++) out.t[i] = float(f * m.t[i]);
        return;
    }
    const double n[3] = {q[0] / s, q[1] / s, q[2] / s};
    const double along = n[0] * m.t[0] + n[1] * m.t[1] + n[2] * m.t[2];
    const double k = std::sin(f * a / 2) / std::sin(a / 2), h = (f - 1) * a / 4;
    const float turn[4] = {float(n[0] * std::sin(h)), float(n[1] * std::sin(h)), float(n[2] * std::sin(h)), float(std::cos(h))};
    float across[3]; for (int i = 0; i < 3; i++) across[i] = float(m.t[i] - along * n[i]);
    float turned[3]; rotate(turn, across, turned);
    for (int i = 0; i < 3; i++) { out.t[i] = float(f * along * n[i] + k * turned[i]); out.q[i] = float(n[i] * std::sin(f * a / 2)); }
    out.q[3] = float(std::cos(f * a / 2));
}

enum : int { kMoved, kNoTick, kOtherFrame, kNoRate, kLate, kLimit, kReasons };
static const char *const kReasonName[kReasons] = {"moved", "no tick", "other frame", "no rate", "paused", "beyond the move limits"};

struct State {
    // Limits: a tick step of 2-100 ms, at most 40 m/s and 540 deg/s (a cut or a teleport is not motion); a present moved by at most
    // 25 ms earlier / 45 ms later than usual (a longer hitch holds there rather than snapping back), none beyond 100 / 250 ms (a pause);
    // a correction of at most 0.5 m and 20 deg.
    static constexpr double kMinStepUs = 2000, kMaxStepUs = 100000, kMaxSpeed = 40, kMaxTurn = 540;
    static constexpr double kEarlyNs = 25e6, kLateNs = 45e6, kPauseEarlyNs = 100e6, kPauseLateNs = 250e6, kLatencyJumpNs = 50e6;
    static constexpr float kMaxMetres = 0.5f, kMaxDeg = 20;
    uint32_t epoch = 0, origin = 0;
    Tick prev{}, cur{};
    int64_t prevUs = 0, curUs = 0;   // camera-tick times unwrapped from the 32-bit stamps
    bool rate = false; Move step{}; double stepUs = 0;
    bool latOk = false; double lat = 0; int64_t latUs = 0;   // usual delay: display time (ns) - camera-tick time (us * 1000)
    // The newest published image this present. A new render epoch or LOCAL origin starts over.
    void note(uint32_t imageEpoch, uint32_t localOrigin, const Tick &t) {
        if (imageEpoch != epoch || localOrigin != origin) { *this = State{}; epoch = imageEpoch; origin = localOrigin; }
        if (!t.ok || !t.us || !t.anc.ok) return;
        if (!cur.ok) { cur = t; curUs = t.us; return; }
        if (t.frame == cur.frame) return;
        const int32_t d = int32_t(t.us - cur.us);
        if (d <= 0) return;   // an older image read after a newer one
        prev = cur; prevUs = curUs; cur = t; curUs += d;
        rate = d >= kMinStepUs && d <= kMaxStepUs && between(prev.anc, cur.anc, step) &&
               metres(step) <= kMaxSpeed * d * 1e-6 && angleDeg(step) <= kMaxTurn * d * 1e-6;
        stepUs = d;
    }
    // The move for poses declared in `frame`'s room, shown at `displayNs`. kMoved = apply `out`; anything else declares them unchanged.
    int correction(uint32_t frame, int64_t displayNs, Move &out, double *aheadMs = nullptr) {
        out = Move{}; if (aheadMs) *aheadMs = 0;
        if (!cur.ok) return kNoTick;
        int64_t us;
        if (frame == cur.frame) us = curUs;
        else if (prev.ok && frame == prev.frame) us = prevUs;
        else return kOtherFrame;
        // The first present declared in a newer tick teaches the usual delay (later presents of the same tick are what it corrects).
        const double x = double(displayNs - us * 1000);
        if (!latOk || us > latUs) {
            if (!latOk || std::fabs(x - lat) > kLatencyJumpNs) lat = x;
            else lat += (x - lat) / 16;
            latOk = true; latUs = us;
        }
        if (!latOk) return kNoTick;
        const double ahead = x - lat;
        if (aheadMs) *aheadMs = ahead * 1e-6;
        if (ahead < -kPauseEarlyNs || ahead > kPauseLateNs) return kLate;
        if (!rate) return kNoRate;
        power(step, std::fmax(-kEarlyNs, std::fmin(kLateNs, ahead)) / (stepUs * 1000), out);
        if (!(metres(out) <= kMaxMetres && angleDeg(out) <= kMaxDeg)) { out = Move{}; return kLimit; }
        return kMoved;
    }
};
}

// 0.19.62 the bow (and the nocked arrow) in Jin's VR hands. Owner, v65: "The bow is all wrong - it is not in the player's hand (neither is
// the arrow), but rather kind of far below me. It gets more in my hand when I move". The bow is a prop joint of Jin's skeleton under the
// root (like the game's sword 637), placed by the game's AIM animation where the animated left hand is - the VR arms move the hand, not
// the prop. So: find the root-child prop the animation holds at the animated hand (confirmed over several poses), then carry it by the
// hand's own change (IK hand o animated hand^-1 o animated prop) - it keeps the grip the game's animation gave it.
// Pure (self-tested): poses are row-vector 4x4 per joint (rows 0..2 the axes, row 3 the position), model space.
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <cmath>
#include "pose_blend.h"
namespace bowprop {
static inline float d3(const float *a, const float *b) { const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return sqrtf(x * x + y * y + z * z); }
// is j in the subtree of r (by walking up the parents)
static inline bool under(const int16_t *parents, int cnt, int j, int r) { for (int g = 0; g < 64 && j >= 0 && j < cnt; g++) { if (j == r) return true; j = parents[j]; } return false; }
// the prop nearest the animated hand: a child of the root (0) that is not an ancestor of the hand / head / other hand, within maxD (units);
// excl1 / excl2 left out (the game's sword, the other prop). -1 if none.
static inline int nearest(const int16_t *parents, int cnt, const float *anim, int hand, int head, int other, int excl1, int excl2, float maxD, float *dOut = nullptr) {
    if (hand < 0 || hand >= cnt) return -1; const float *H = anim + (size_t)hand * 16 + 12; int best = -1; float bd = maxD;
    for (int j = 1; j < cnt; j++) { if (parents[j] != 0 || j == excl1 || j == excl2) continue;
        if (under(parents, cnt, hand, j) || (head >= 0 && under(parents, cnt, head, j)) || (other >= 0 && under(parents, cnt, other, j))) continue;   // the body's own chains
        const float d = d3(anim + (size_t)j * 16 + 12, H); if (d < bd) { bd = d; best = j; } }
    if (dOut) *dOut = bd; return best; }
// 0.19.63b every such prop within maxD of the animated hand (the bow can be more than one joint - v67 found 639 and 644 both at the hand)
static inline int nearAll(const int16_t *parents, int cnt, const float *anim, int hand, int head, int other, int excl1, int excl2, float maxD, int *out, int maxN) {
    if (hand < 0 || hand >= cnt) return 0; const float *H = anim + (size_t)hand * 16 + 12; int n = 0;
    for (int j = 1; j < cnt && n < maxN; j++) { if (parents[j] != 0 || j == excl1 || j == excl2) continue;
        if (under(parents, cnt, hand, j) || (head >= 0 && under(parents, cnt, head, j)) || (other >= 0 && under(parents, cnt, other, j))) continue;
        if (d3(anim + (size_t)j * 16 + 12, H) < maxD) out[n++] = j; }
    return n; }
// a candidate is taken once it was the nearest for need poses in a row
struct Find { int cand = -1, n = 0, got = -1;
    bool step(int c, int need) { if (got >= 0) return false; if (c < 0) { cand = -1; n = 0; return false; } if (c == cand) n++; else { cand = c; n = 1; } if (n >= need) { got = c; return true; } return false; } };
// the 3x3 + t of a pose row-matrix (column-vector form, as fing::Aff)
struct A { float R[9], t[3]; };
static inline A fromPose(const float *m) { A a; for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) a.R[c * 3 + r] = m[4 * r + c]; a.t[0] = m[12]; a.t[1] = m[13]; a.t[2] = m[14]; return a; }
static inline void toPose(const A &a, float *m) { for (int r = 0; r < 3; r++) { for (int c = 0; c < 3; c++) m[4 * r + c] = a.R[c * 3 + r]; m[4 * r + 3] = 0.0f; } m[12] = a.t[0]; m[13] = a.t[1]; m[14] = a.t[2]; m[15] = 1.0f; }
// 0.19.71 R = Rz(z) Ry(y) Rx(x), degrees, row-major (R[r * 3 + c]), column vectors - the turn about the bow's own axes
static inline void rotXYZ(float xd, float yd, float zd, float *R) {
    const float x = xd / 57.2957795f, y = yd / 57.2957795f, z = zd / 57.2957795f, cx = cosf(x), sx = sinf(x), cy = cosf(y), sy = sinf(y), cz = cosf(z), sz = sinf(z);
    R[0] = cz * cy; R[1] = cz * sy * sx - sz * cx; R[2] = cz * sy * cx + sz * sx;
    R[3] = sz * cy; R[4] = sz * sy * sx + cz * cx; R[5] = sz * sy * cx - cz * sx;
    R[6] = -sy;     R[7] = cy * sx;                R[8] = cy * cx; }
static inline A mul(const A &a, const A &b) { A o; for (int i = 0; i < 3; i++) { for (int j = 0; j < 3; j++) o.R[i * 3 + j] = a.R[i * 3] * b.R[j] + a.R[i * 3 + 1] * b.R[3 + j] + a.R[i * 3 + 2] * b.R[6 + j];
        o.t[i] = a.R[i * 3] * b.t[0] + a.R[i * 3 + 1] * b.t[1] + a.R[i * 3 + 2] * b.t[2] + a.t[i]; } return o; }
static inline bool inv(const A &a, A &o) { const float *m = a.R; const float d = m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6]) + m[2] * (m[3] * m[7] - m[4] * m[6]);
    if (!(fabsf(d) > 1e-8f) || !(d == d)) return false; const float k = 1.0f / d;
    o.R[0] = (m[4] * m[8] - m[5] * m[7]) * k; o.R[1] = (m[2] * m[7] - m[1] * m[8]) * k; o.R[2] = (m[1] * m[5] - m[2] * m[4]) * k;
    o.R[3] = (m[5] * m[6] - m[3] * m[8]) * k; o.R[4] = (m[0] * m[8] - m[2] * m[6]) * k; o.R[5] = (m[2] * m[3] - m[0] * m[5]) * k;
    o.R[6] = (m[3] * m[7] - m[4] * m[6]) * k; o.R[7] = (m[1] * m[6] - m[0] * m[7]) * k; o.R[8] = (m[0] * m[4] - m[1] * m[3]) * k;
    for (int i = 0; i < 3; i++) o.t[i] = -(o.R[i * 3] * a.t[0] + o.R[i * 3 + 1] * a.t[1] + o.R[i * 3 + 2] * a.t[2]); return true; }
// carry prop (and its subtree) by the hand: pose[s] = pose[hand] o anim[hand]^-1 o anim[s]. Only while the animation holds it in the
// hand (within holdD of the animated hand) - drawn from / put on the back it is left alone. Returns the joints moved.
static inline int carry(const int16_t *parents, int cnt, const float *anim, float *pose, int hand, int prop, float holdD) {
    if (hand < 0 || hand >= cnt || prop <= 0 || prop >= cnt) return 0;
    if (d3(anim + (size_t)prop * 16 + 12, anim + (size_t)hand * 16 + 12) > holdD) return 0;
    A Ah = fromPose(anim + (size_t)hand * 16), Ai; if (!inv(Ah, Ai)) return 0; const A D = mul(fromPose(pose + (size_t)hand * 16), Ai);
    int n = 0; for (int s = 1; s < cnt; s++) { if (!under(parents, cnt, s, prop)) continue; toPose(mul(D, fromPose(anim + (size_t)s * 16)), pose + (size_t)s * 16); n++; }
    return n; }
// 0.19.63 (owner, v66: "the reticle isn't lined up where the bow is pointing", "the grip isn't right" - photo: the bow across the fist):
// the bow is no longer only carried by the hand's change - it is turned to YOUR aim line. Its own axes are learned once from the game's
// aim pose: the limb (the bow-local axis nearest the model's up) and the shooting axis (of the other two, the one nearest the animated
// head -> bow hand line), both snapped to the bow's own axes; the grip is the animated hand in the bow's frame.
struct Ax { float limb[3], shoot[3], grip[3], s; bool ok = false; };
static inline void col(const A &a, int c, float *o) { o[0] = a.R[c]; o[1] = a.R[3 + c]; o[2] = a.R[6 + c]; }
static inline float dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static inline bool unit(float *v) { const float l = sqrtf(dot(v, v)); if (!(l > 1e-6f)) return false; for (int k = 0; k < 3; k++) v[k] /= l; return true; }
static inline void crossv(const float *a, const float *b, float *o) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }
// 0.22.26 a frame on a line: origin o, x along f, z = x cross w (w: an up hint, e.g. the bow's limb), y = z cross x. False if f / w are degenerate
static inline bool lineFrame(const float *o, const float *f, const float *w, A &F) {
    float x[3] = {f[0], f[1], f[2]}; if (!unit(x)) return false; float z[3]; crossv(x, w, z); if (!unit(z)) return false; float y[3]; crossv(z, x, y);
    for (int r = 0; r < 3; r++) { F.R[r * 3] = x[r]; F.R[r * 3 + 1] = y[r]; F.R[r * 3 + 2] = z[r]; F.t[r] = o[r]; } return true; }
// 0.22.26 the turn that carries the game's arrow line onto yours: from (origin oa, along fa, up hint wa) to (ov, fv, wv) - an arrow lying on the first
// line (nock at oa, pointing along fa) lies on the second the same way. The game's own draw keeps its arrow on its line every frame; nothing is learned
static inline bool lineMap(const float *oa, const float *fa, const float *wa, const float *ov, const float *fv, const float *wv, A &D) {
    A Fa, Fv, Fai; if (!lineFrame(oa, fa, wa, Fa) || !lineFrame(ov, fv, wv, Fv) || !inv(Fa, Fai)) return false; D = mul(Fv, Fai); return true; }
// B: the prop as animated; up: the model's up; ref: the line the prop should shoot / point along (model); gripPos: the hand that holds it
static inline bool learn(const A &B, const float *up, const float *ref, const float *gripPos, Ax &o) {
    float c[3][3]; for (int k = 0; k < 3; k++) col(B, k, c[k]); const float s = sqrtf(dot(c[0], c[0])); if (!(s > 1e-6f)) return false;
    for (int k = 0; k < 3; k++) for (int i = 0; i < 3; i++) c[k][i] /= s;
    int li = 0; for (int k = 1; k < 3; k++) if (fabsf(dot(c[k], up)) > fabsf(dot(c[li], up))) li = k;
    float r[3] = {ref[0], ref[1], ref[2]}; const float ru = dot(r, c[li]); for (int k = 0; k < 3; k++) r[k] -= ru * c[li][k]; if (!unit(r)) return false;
    int si = -1; for (int k = 0; k < 3; k++) if (k != li && (si < 0 || fabsf(dot(c[k], r)) > fabsf(dot(c[si], r)))) si = k;
    for (int k = 0; k < 3; k++) { o.limb[k] = k == li ? (dot(c[li], up) >= 0 ? 1.0f : -1.0f) : 0.0f; o.shoot[k] = k == si ? (dot(c[si], r) >= 0 ? 1.0f : -1.0f) : 0.0f; }
    A Bi; if (!inv(B, Bi)) return false; for (int i = 0; i < 3; i++) o.grip[i] = Bi.R[i * 3] * gripPos[0] + Bi.R[i * 3 + 1] * gripPos[1] + Bi.R[i * 3 + 2] * gripPos[2] + Bi.t[i];
    o.s = s; o.ok = true; return true; }
// 0.19.78 the line a prop posed by aimPose(shoot = the controller's -Z, up = its +Y) and then turned by R (its own axes, about the grip) visibly
// shoots along, in the CONTROLLER's axes: aimPose maps shoot -> -Z, limb -> +Y, shoot x limb -> +X
static inline void visLocal(const Ax &x, const float *R, float o[3]) {
    float v[3]; for (int q = 0; q < 3; q++) v[q] = R[q * 3] * x.shoot[0] + R[q * 3 + 1] * x.shoot[1] + R[q * 3 + 2] * x.shoot[2];
    float e3[3]; crossv(x.shoot, x.limb, e3); o[0] = dot(v, e3); o[1] = dot(v, x.limb); o[2] = -dot(v, x.shoot); }
// 0.19.92 the same, for a line given in the prop's own frame (the arrow's real line, learned from the game's nocked arrow) instead of the snapped axis
static inline void visLocalDir(const Ax &x, const float *dir, const float *R, float o[3]) {
    float v[3]; for (int q = 0; q < 3; q++) v[q] = R[q * 3] * dir[0] + R[q * 3 + 1] * dir[1] + R[q * 3 + 2] * dir[2];
    float e3[3]; crossv(x.shoot, x.limb, e3); o[0] = dot(v, e3); o[1] = dot(v, x.limb); o[2] = -dot(v, x.shoot); }
// the prop's pose that points its shooting axis along shootT with its limb toward upT and its grip at handPos (all model space)
static inline bool aimPose(const Ax &x, const float *shootT, const float *upT, const float *handPos, A &o) {
    float f[3] = {shootT[0], shootT[1], shootT[2]}; if (!unit(f)) return false; float u[3] = {upT[0], upT[1], upT[2]}; const float d = dot(u, f); for (int k = 0; k < 3; k++) u[k] -= d * f[k]; if (!unit(u)) return false;
    float w[3]; crossv(f, u, w); float lw[3]; crossv(x.shoot, x.limb, lw);
    // R = s * T * L^T, T = [f u w], L = [shoot limb shoot x limb] (columns)
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) o.R[i * 3 + j] = x.s * (f[i] * x.shoot[j] + u[i] * x.limb[j] + w[i] * lw[j]);
    for (int i = 0; i < 3; i++) o.t[i] = handPos[i] - (o.R[i * 3] * x.grip[0] + o.R[i * 3 + 1] * x.grip[1] + o.R[i * 3 + 2] * x.grip[2]);
    return true; }
// pose[s] = T o anim[prop]^-1 o anim[s] for prop's subtree and (optionally) the hand's subtree (the hand then grips it as animated)
static inline int place(const int16_t *parents, int cnt, const float *anim, float *pose, int prop, const A &T, int hand) {
    if (prop <= 0 || prop >= cnt) return 0; A Bi; if (!inv(fromPose(anim + (size_t)prop * 16), Bi)) return 0; const A D = mul(T, Bi); int n = 0;
    for (int s = 1; s < cnt; s++) if (under(parents, cnt, s, prop) || (hand > 0 && under(parents, cnt, s, hand))) { toPose(mul(D, fromPose(anim + (size_t)s * 16)), pose + (size_t)s * 16); n++; }
    return n; }
// 0.22.27 (owner, v82: "the aiming should not be derived from the back hand, but rather where the bow is actually facing"; "when I nock the arrow, it
// needs to stay glued to the side of the bow - right now, it sort of floats around/towards it"; the arrow in hand "orientation and placement is all
// wrong"). The game's arrow hangs on Jin's joint 637 with its shaft along 637's own axis aLocal (measured on the simulator while the game held its own
// full draw: 637 -> the bow's grip = +0.99 +0.10 -0.11 in 637's axes, 68 cm) and its nock at 637. In = 637 as carried by your drawing hand.
// rotTo: the smallest turn taking unit u onto unit v (row-major R, column vectors)
static inline void rotTo(const float *u, const float *v, float *R) {
    const float c[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]}; const float d = u[0] * v[0] + u[1] * v[1] + u[2] * v[2];
    if (d < -0.9999f) {   // opposite: half a turn about any axis square to u
        float a[3] = {fabsf(u[0]) < 0.9f ? 1.0f : 0.0f, fabsf(u[0]) < 0.9f ? 0.0f : 1.0f, 0.0f}; float k[3] = {u[1] * a[2] - u[2] * a[1], u[2] * a[0] - u[0] * a[2], u[0] * a[1] - u[1] * a[0]};
        const float kl = sqrtf(k[0] * k[0] + k[1] * k[1] + k[2] * k[2]); for (auto &x : k) x /= kl;
        for (int r = 0; r < 3; r++) for (int q = 0; q < 3; q++) R[r * 3 + q] = 2.0f * k[r] * k[q] - (r == q ? 1.0f : 0.0f); return; }
    const float f = 1.0f / (1.0f + d); const float K[9] = {0, -c[2], c[1], c[2], 0, -c[0], -c[1], c[0], 0};
    for (int r = 0; r < 3; r++) for (int q = 0; q < 3; q++) { float kk = 0; for (int m = 0; m < 3; m++) kk += K[r * 3 + m] * K[m * 3 + q]; R[r * 3 + q] = (r == q ? 1.0f : 0.0f) + K[r * 3 + q] + kk * f; } }
// Aim by the shortest swing of the calibrated shooting axis, retaining
// the grip point, hand roll and model scale in both gameplay and practice.
static inline bool aimAtGrip(A &pose, const Ax &axes, const float *line) {
    float grip[3], from[3], to[3] = {line[0], line[1], line[2]};
    for (int k = 0; k < 3; ++k) {
        grip[k] = pose.t[k] + dot(pose.R + 3*k, axes.grip);
        from[k] = dot(pose.R + 3*k, axes.shoot);
    }
    if (!unit(from) || !unit(to)) return false;
    A swing{};
    rotTo(from, to, swing.R);
    pose = mul(swing, pose);
    for (int k = 0; k < 3; ++k) pose.t[k] = grip[k] - dot(pose.R + 3*k, axes.grip);
    return true;
}
static inline bool unit3(float *v) { const float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (!(l > 1e-6f)) return false; for (int k = 0; k < 3; k++) v[k] /= l; return true; }
// the arrow turned (about its nock) so its shaft runs along dir; the nock stays where it is
static inline bool arrowAlong(const A &m, const float *aLocal, const float *dir, A &out) {
    float aw[3]; for (int r = 0; r < 3; r++) aw[r] = m.R[r * 3] * aLocal[0] + m.R[r * 3 + 1] * aLocal[1] + m.R[r * 3 + 2] * aLocal[2];
    float d[3] = {dir[0], dir[1], dir[2]}; if (!unit3(aw) || !unit3(d)) return false; float Q[9]; rotTo(aw, d, Q);
    A q; memcpy(q.R, Q, sizeof Q); q.t[0] = q.t[1] = q.t[2] = 0.0f; out = mul(q, m); out.t[0] = m.t[0]; out.t[1] = m.t[1]; out.t[2] = m.t[2]; return true; }
// nocked: the game's own seat on the bow (bow joint frame Bv): 637's axes = the bow's (x the facing, y the limb), the shaft at (y, z) = seatYZ, the nock
// at the hand's depth along x (hand = where your drawing hand carries 637), never past nockMax toward the tip; scaled to 637's own scale sc (units: u per cm)
static inline bool arrowOnBow(const A &Bv, const float *hand, const float *seatYZcm, float nockMaxCm, float u, float sc, A &out, float nockBackCm = 0.0f) {   // 0.22.31 nockBackCm > 0: never further back than that (the draw's end)
    A Bvi; if (!inv(Bv, Bvi) || !(u > 0.0f) || !(sc > 0.0f)) return false; float hx = Bvi.t[0]; for (int c = 0; c < 3; c++) hx += Bvi.R[c] * hand[c];
    float nx = hx / u; if (nx > nockMaxCm) nx = nockMaxCm; if (nockBackCm > 0.0f && nx < -nockBackCm) nx = -nockBackCm; A S{}; S.R[0] = S.R[4] = S.R[8] = 1.0f; S.t[0] = nx * u; S.t[1] = seatYZcm[0] * u; S.t[2] = seatYZcm[1] * u;
    const A W = mul(Bv, S); float wl = sqrtf(W.R[0] * W.R[0] + W.R[3] * W.R[3] + W.R[6] * W.R[6]); if (!(wl > 1e-6f)) return false;
    out = W; for (int k = 0; k < 9; k++) out.R[k] = W.R[k] * (sc / wl); return true; }
// The drawing hand on the nock. The game's hand-to-arrow relation (637 against its animated right hand) is a grip only while the game really holds its
// arrow there. With 637 parked or left behind, that relation puts the drawn hand as far from the string as the game's arrow is from the game's hand.
// The left hand has the same kind of rule in bowApply (30 cm). Lost past 38 cm, held again under 30 cm, so it cannot flicker at the limit
static inline bool arrowInHand(bool was, float cm) { return std::isfinite(cm) && cm < (was ? 38.0f : 30.0f); }
// hand: your drawing hand as drawn; carried: 637 as that hand carries it; seated: 637 on the bow; fist: the centre of your drawn fist.
// held: the hand moves with the arrow it carries (the game's grip kept). Not held: your own hand, its turn kept, moved so the fist is on the nock
static inline bool handOnNock(const A &hand, const A &carried, const A &seated, bool held, const float *fist, A &out) {
    if (held) { A ci; if (!inv(carried, ci)) return false; out = mul(mul(seated, ci), hand); return true; }
    out = hand; for (int k = 0; k < 3; k++) { out.t[k] += seated.t[k] - fist[k]; if (!std::isfinite(out.t[k])) return false; }
    return true; }
// The arrow and the hand on it ease from where you held them onto the string over kMs, instead of jumping there. The weight
// comes from the time of the nock, not from the poses drawn since, so every pose of one moment (either eye, any rate) gets the same place.
struct SeatEase {
    static constexpr unsigned kMs = 120;
    A rel{}; const void *node = nullptr; unsigned long long at = 0; bool have = false;   // the arrow in your drawing hand's frame, as last held
    static bool usable(const A &a) { float s = 0; for (float v : a.R) s += v; for (float v : a.t) s += v; return std::isfinite(s); }
    void held(const void *nd, const A &hand, const A &arrow, unsigned long long now) { A hi; have = inv(hand, hi); if (!have) return; rel = mul(hi, arrow); have = usable(rel); node = nd; at = now; }
    // 0 = as held, 1 = seated. Seated at once with no nock time, for another body, or when the held place is not from just before this nock
    float weight(const void *nd, unsigned long long now, unsigned long long nockedAt) const {
        if (!have || nd != node || !nockedAt || (nockedAt > at && nockedAt - at > 500)) return 1.0f;
        if (now <= nockedAt) return 0.0f;
        const float x = (float)(now - nockedAt) / (float)kMs; return x >= 1.0f ? 1.0f : x * x * (3.0f - 2.0f * x); }
    A inHand(const A &hand) const { return mul(hand, rel); }
    static A blend(const A &from, const A &to, float w) {   // rotations on the sphere, sizes and places straight (pose_blend.h)
        if (w >= 1.0f || !usable(from)) return to;
        if (!(w > 0.0f)) return from;
        float a[16], b[16], o[16]; toPose(from, a); toPose(to, b); pose_blend::mix(a, b, w, o); const A r = fromPose(o); return usable(r) ? r : to; }
};
// The native draw, reload and brief aim cancellation can change attachment 637
// independently of both controllers. Keep one verified grip for a physical draw.
// All held poses below are local to the current wrist, arrow or bow.
// The trigger sequence is shorter than the accompanying native re-equip.
// This window covers both, while an unrelated stagger remains independent.
inline bool cancelRecovery(uint64_t now, uint64_t cancelAt) {
    return cancelAt && now >= cancelAt && now - cancelAt < 600;
}
inline bool gripAtBow(const A& bowInverse, const float* hand, const float* grip, float units) {
    float local[3];
    for (int i=0;i<3;++i) local[i]=bowInverse.t[i]+dot(bowInverse.R+3*i,hand);
    return units>0 && d3(local,grip) < 10.f*units;
}
inline bool nearFist(const float* p, const A& wrist, float units) {
    return units>0 && d3(p,wrist.t) < 16.f*units;
}
struct ArrowGrip {
    A rel{};
    bool locked=false, native=false;
    // A parked arrow may still be close to the animated hand. Its shaft must also
    // lie along the native bow, across the measured half/longbow rest area.
    void latch(const A& hand, const A& arrow, const A& bow, float units, bool ready) {
        if (locked) return;
        locked=true; native=false;
        A hi,bi,ai;
        if (!ready || !(units>0) || !SeatEase::usable(arrow) ||
            !(d3(arrow.t,hand.t) < 20.f*units) || !inv(hand,hi) || !inv(bow,bi) || !inv(arrow,ai)) return;
        const A local=mul(bi,arrow);
        float axis[3]; col(local,0,axis);
        const float scale2=dot(axis,axis);
        if (!(scale2>.25f && scale2<4.f)) return;
        if (!unit(axis) || !(axis[0]>.94f && local.t[0]<-5.f*units && local.t[0]>-115.f*units &&
              fabsf(local.t[1])<16.f*units && fabsf(local.t[2])<16.f*units)) return;
        rel=mul(hi,arrow);
        native=SeatEase::usable(rel);
    }
};
// Carry both endpoints in the unsnapped wrist frame. A quick reversal starts
// at the last visible pose, including a partially completed seat. Never reuse
// a previous draw after release, a long gap, or a change of avatar or weapon.
struct ArrowHandoff {
    SeatEase lastArrow{}, lastHand{}, startArrow{}, startHand{};
    uint64_t start=0;
    bool wasNocked=false;
    bool returning(uint64_t now) const {
        return !wasNocked && start && now>=start && now-start<SeatEase::kMs;
    }
    void apply(const void* node, bool nocked, bool enabled, uint64_t now, uint64_t nockedAt,
               const A& wrist, A& arrow, A& hand) {
        const bool recent=enabled && lastArrow.have && lastHand.have && node==lastArrow.node &&
            now>=lastArrow.at && now-lastArrow.at<=250;
        if (!recent) start=0;
        else if (wasNocked!=nocked) {
            startArrow=lastArrow; startHand=lastHand;
            start=nocked ? nockedAt : now;
        }
        const float w=startArrow.weight(node,now,start);
        if (w<1.f) {
            const A a0=startArrow.inHand(wrist), h0=startHand.inHand(wrist);
            A hi0,hi1;
            if (inv(h0,hi0) && inv(hand,hi1)) {
                const A p0=mul(hi0,a0), p1=mul(hi1,arrow);
                arrow=SeatEase::blend(a0,arrow,w);
                hand=SeatEase::blend(h0,hand,w);
                // Keep the pinch on the shaft through the arc of a wrist turn.
                float pin[3]; for (int k=0;k<3;++k) pin[k]=p0.t[k]+(p1.t[k]-p0.t[k])*w;
                for (int k=0;k<3;++k) hand.t[k]=arrow.t[k]-dot(hand.R+3*k,pin);
            }
        }
        wasNocked=nocked;
        lastArrow.held(node,wrist,arrow,now);
        lastHand.held(node,wrist,hand,now);
    }
};
// Auxiliary arrow attachments can be parked a metre from 637 during reload.
// Learn a close offset only, and move that offset with the actual arrow.
struct ArrowPart {
    A rel{};
    bool have=false;
    bool place(const A& native, const A& part, const A& arrow, float units, bool ready, A& out) {
        if (!have) {
            A ai, pi;
            if (!ready || !(units>0 && d3(part.t,native.t)<30.f*units) ||
                !inv(native,ai) || !inv(part,pi)) return false;
            rel=mul(ai,part);
            have=SeatEase::usable(rel);
        }
        if (!have) return false;
        out=mul(arrow,rel);
        return SeatEase::usable(out) && d3(out.t,arrow.t)<30.f*units;
    }
};
// The shaft rolls with the solved wrist. Keep the controller's actual pointing
// ray even if the native arrow has just been parked or collapsed.
inline bool carryFrame(const A& wrist, const float* fingers, const float* thumb, const float* dir,
                       float scale, const A* last, A& out) {
    const float x[3]={1,0,0};
    if (!(scale>0) || !SeatEase::usable(wrist)) return false;
    if (last) {
        const A kept=mul(wrist,*last);
        A turned;
        if (arrowAlong(kept,x,dir,turned)) {
            float hint[3]; col(turned,1,hint);
            if (lineFrame(kept.t,dir,hint,out) && SeatEase::usable(out)) {
                for (float& component : out.R) component*=scale;
                return true;
            }
        }
    }
    float up[3]{};
    auto transverse=[&](const float* axis) {
        for (int k=0;k<3;++k) up[k]=dot(wrist.R+3*k,axis);
        return unit(up) && fabsf(dot(up,dir))<.95f;
    };
    if (!transverse(fingers) && !transverse(thumb)) {
        col(wrist,1,up);
        if (!unit(up) || fabsf(dot(up,dir))>.95f) col(wrist,2,up);
    }
    if (!lineFrame(wrist.t,dir,up,out)) return false;
    for (float& x : out.R) x*=scale;
    return SeatEase::usable(out);
}
struct ArrowPose {
    ArrowHandoff transition{};
    ArrowGrip grip{};
    ArrowPart part[4]{};
    A inFingers{};
    bool haveFingers=false;
    float scale=0;
};
static inline bool arrowPoseTest() {
    A I{}; I.R[0]=I.R[4]=I.R[8]=1;
    A native=I; native.t[0]=-19.3f; native.t[1]=-1.6f; native.t[2]=3.6f;
    A wrist=native; wrist.t[0]-=12;
    ArrowGrip g; g.latch(wrist,native,I,1,true);
    bool ok=g.native && fabsf(g.rel.t[0]-12)<1e-4f;
    // A let-down can put 637 over a metre from the bow even after the left
    // hand is back. Never copy that animation into a continued or new draw.
    A parked=native; parked.t[0]=-79.5f; parked.t[1]=40.2f; parked.t[2]=58.3f;
    rotXYZ(0,74,-12,parked.R);
    g.latch(parked,parked,I,1,true);
    ok &= g.native && fabsf(g.rel.t[0]-12)<1e-4f;
    ArrowGrip bad;
    bad.latch(parked,parked,I,1,true); ok &= !bad.native;
    bad={}; bad.latch(wrist,native,I,1,false); ok &= !bad.native;
    bad={}; bad.latch(wrist,A{},I,1,true); ok &= !bad.native;
    A collapsed=native; for (float& v:collapsed.R) v*=.1f;
    bad={}; bad.latch(wrist,collapsed,I,1,true); ok &= !bad.native;
    bad={}; bad.latch(I,native,I,.75f,true); ok &= !bad.native;
    ok &= cancelRecovery(1100,1000) && cancelRecovery(1550,1000) && !cancelRecovery(1600,1000)
          && !cancelRecovery(800,1000) && !cancelRecovery(1,0);
    const float grip[3]={-7.1f,3.5f,-3.9f},away[3]={38,0,0},close[3]={-7,4,-4};
    ok &= gripAtBow(I,close,grip,1) && !gripAtBow(I,away,grip,1);
    ok &= nearFist(close,I,1) && !nearFist(away,I,1);
    const float finger[3]={0,1,0},thumb[3]={0,0,1},dir[3]={1,0,0};
    A carried{},turned=I;
    ok &= carryFrame(I,finger,thumb,dir,1,nullptr,carried);
    carried.t[0]=8;
    rotXYZ(0,0,90,turned.R); turned.t[0]=100;
    A held{};
    ok &= carryFrame(turned,finger,thumb,finger,1,&carried,held) &&
          fabsf(held.t[0]-100)<1e-4f && fabsf(held.t[1]-8)<1e-4f && held.R[3]>.9999f;
    ArrowPart p;
    A helper=native; helper.t[0]-=110;
    ok &= !p.place(native,helper,carried,1,true,held);
    helper.t[0]=native.t[0]-7;
    ok &= p.place(native,helper,carried,1,true,held) && fabsf(held.t[0]-1)<1e-4f;
    ok &= p.place(parked,helper,turned,1,false,held) && fabsf(held.t[0]-100)<1e-4f && fabsf(held.t[1]+7)<1e-4f;
    // Nock, peel away mid-seat, catch it again, and fully release. At every
    // sample even a 90-degree wrist turn keeps the same pinch on the arrow.
    ArrowHandoff pass;
    const int owner=1,other=2;
    A seat=turned; seat.t[0]=30;
    A seated=seat; seated.t[1]=-8;
    A arrow=carried,hand=I;
    pass.apply(&owner,false,true,980,0,I,arrow,hand);
    auto step=[&](bool docked,uint64_t now,uint64_t start) {
        arrow=docked?seat:carried; hand=docked?seated:I;
        pass.apply(&owner,docked,true,now,start,I,arrow,hand);
        A hi;
        if (!inv(hand,hi)) return false;
        return d3(mul(hi,arrow).t,carried.t)<.001f;
    };
    ok &= step(true,1000,1000) && fabsf(arrow.t[0]-8)<1e-4f;
    ok &= step(true,1060,1000) && fabsf(arrow.t[0]-19)<1e-4f;
    ok &= step(false,1070,0) && pass.returning(1070) && fabsf(arrow.t[0]-19)<1e-4f;
    ok &= step(false,1130,0) && fabsf(arrow.t[0]-13.5f)<1e-4f;
    ok &= step(true,1140,1140) && fabsf(arrow.t[0]-13.5f)<1e-4f;
    ok &= step(true,1260,1140) && !memcmp(&arrow,&seat,sizeof seat);
    ok &= step(false,1270,0) && d3(arrow.t,seat.t)<1e-4f;
    ok &= step(false,1390,0) && !pass.returning(1390) && !memcmp(&arrow,&carried,sizeof carried);
    arrow=seat; hand=seated; pass.apply(&other,true,true,1400,1400,I,arrow,hand);
    ok &= !memcmp(&arrow,&seat,sizeof seat);
    arrow=carried; hand=I; pass.apply(&other,false,true,1800,0,I,arrow,hand);
    ok &= !memcmp(&arrow,&carried,sizeof carried);
    arrow=seat; hand=seated; pass.apply(&other,true,false,1810,1810,I,arrow,hand);
    ok &= !memcmp(&arrow,&seat,sizeof seat);
    return ok;
}
static inline bool seatEaseTest() {
    bool ok = true; A hand{}, arrow{}, seat{}; hand.R[0] = hand.R[4] = hand.R[8] = 1.0f; arrow = hand; hand.t[0] = 10; arrow.t[0] = 18; arrow.t[1] = 4;
    for (float &v : arrow.R) v *= 1.5f; seat.R[1] = -1.5f; seat.R[3] = 1.5f; seat.R[8] = 1.5f; seat.t[0] = 40; seat.t[2] = 6;   // the seat: a quarter turn, the arrow's own size
    const int n0 = 0, n1 = 0; SeatEase E; ok &= E.weight(&n0, 1000, 1000) == 1.0f;   // never held: seated at once
    E.held(&n0, hand, arrow, 990); ok &= E.weight(&n0, 1000, 0) == 1.0f && E.weight(&n1, 1000, 1000) == 1.0f && E.weight(&n0, 1600, 1600) == 1.0f;   // the option off / another body / held long ago
    float last = -1; for (unsigned t = 0; t <= 130; t += 5) { const float w = E.weight(&n0, 1000 + t, 1000); ok &= w >= last && w <= 1.0f; last = w; } ok &= last == 1.0f && E.weight(&n0, 1000, 1000) == 0.0f && fabsf(E.weight(&n0, 1060, 1000) - 0.5f) < 1e-5f;
    A moved = hand; moved.t[1] += 5; const A h = E.inHand(moved); ok &= fabsf(h.t[0] - 18.0f) < 1e-4f && fabsf(h.t[1] - 9.0f) < 1e-4f;   // it goes on with the hand
    const A a = SeatEase::blend(h, seat, 0.0f), b = SeatEase::blend(h, seat, 1.0f), m = SeatEase::blend(h, seat, 0.5f); ok &= !memcmp(&a, &h, sizeof a) && !memcmp(&b, &seat, sizeof b);   // both ends exact: no jump at either
    const float size = sqrtf(m.R[0] * m.R[0] + m.R[3] * m.R[3] + m.R[6] * m.R[6]); ok &= fabsf(m.t[0] - 29.0f) < 1e-3f && fabsf(size - 1.5f) < 1e-3f && fabsf(m.R[3] - m.R[0]) < 1e-3f;   // half way: an eighth turn, not shrunk
    A bad = h; bad.t[0] = NAN; const A k = SeatEase::blend(bad, seat, 0.5f); ok &= !memcmp(&k, &seat, sizeof k);
    return ok; }
static inline bool drawHandTest() {
    bool ok = arrowInHand(true, 12.0f) && arrowInHand(true, 37.0f) && !arrowInHand(true, 39.0f) && !arrowInHand(false, 37.0f) && arrowInHand(false, 29.0f) && !arrowInHand(true, NAN);
    A hand{}, carried{}, seat{}, o{}; hand.R[0] = hand.R[4] = hand.R[8] = 1.0f; carried = hand; seat.R[1] = -1.0f; seat.R[3] = 1.0f; seat.R[8] = 1.0f;   // the seat: a quarter turn about z
    hand.t[0] = 10; hand.t[1] = 20; hand.t[2] = 30; carried.t[0] = 18; carried.t[1] = 20; carried.t[2] = 30; seat.t[0] = 50; seat.t[1] = 60; seat.t[2] = 70;
    const float fist[3] = {17, 21, 30};
    ok &= handOnNock(hand, carried, seat, true, fist, o) && fabsf(o.t[0] - 50.0f) < 1e-3f && fabsf(o.t[1] - 52.0f) < 1e-3f && fabsf(o.t[2] - 70.0f) < 1e-3f && fabsf(o.R[3] - 1.0f) < 1e-4f;   // held: 8 cm behind the nock, turned with the arrow
    carried.t[0] = 10; carried.t[1] = 20; carried.t[2] = -70;   // the game's arrow a metre from its hand
    ok &= handOnNock(hand, carried, seat, true, fist, o) && fabsf(d3(o.t, seat.t) - 100.0f) < 1e-2f;   // the fault: the drawn hand a metre from the nock
    ok &= handOnNock(hand, carried, seat, false, fist, o) && fabsf(o.t[0] - 43.0f) < 1e-3f && fabsf(o.t[1] - 59.0f) < 1e-3f && fabsf(o.t[2] - 70.0f) < 1e-3f && o.R[0] == 1.0f && o.R[1] == 0.0f;   // the fist on the nock, your wrist's turn kept
    const A none{}; ok &= !handOnNock(hand, none, seat, true, fist, o) && handOnNock(hand, none, seat, false, fist, o);   // a collapsed arrow joint
    const float badFist[3] = {NAN, 0, 0}; ok &= !handOnNock(hand, carried, seat, false, badFist, o);
    return ok; }
static inline bool selfTest2() {
    bool ok = true; const float up[3] = {0, 0, 1};
    // a bow animated with its local x along the model's up (the limb), local y pointing -model x (back toward Jin), local z = x cross y; scale 1.2
    A B; const float sc = 1.2f; const float X[3] = {0, 0, 1}, Y[3] = {-1, 0, 0}, Z[3] = {0, -1, 0};   // columns (z = x cross y = (0,0,1)x(-1,0,0) = (0,-1,0))
    for (int i = 0; i < 3; i++) { B.R[i * 3] = sc * X[i]; B.R[i * 3 + 1] = sc * Y[i]; B.R[i * 3 + 2] = sc * Z[i]; } B.t[0] = 50; B.t[1] = 10; B.t[2] = 140;
    const float head[3] = {0, 0, 170}, lh[3] = {48, 10, 140}; const float ref[3] = {lh[0] - head[0], lh[1] - head[1], lh[2] - head[2]};   // ahead along +x (and down)
    Ax x; ok &= learn(B, up, ref, lh, x) && x.limb[0] == 1.0f && x.shoot[1] == -1.0f && fabsf(x.s - sc) < 1e-4f;   // limb = +x, shoot = -y (as -y maps to +model x)
    // aim it to the model's +y with up +z, hand at (0,30,150)
    const float sh[3] = {0, 1, 0}, hp[3] = {0, 30, 150}; A T; ok &= aimPose(x, sh, up, hp, T);
    float m[3]; for (int i = 0; i < 3; i++) m[i] = T.R[i * 3] * x.shoot[0] + T.R[i * 3 + 1] * x.shoot[1] + T.R[i * 3 + 2] * x.shoot[2]; ok &= fabsf(m[1] - sc) < 1e-4f && fabsf(m[0]) < 1e-4f;   // its shooting axis along +y
    for (int i = 0; i < 3; i++) m[i] = T.R[i * 3] * x.limb[0] + T.R[i * 3 + 1] * x.limb[1] + T.R[i * 3 + 2] * x.limb[2]; ok &= fabsf(m[2] - sc) < 1e-4f;   // its limb up
    for (int i = 0; i < 3; i++) m[i] = T.R[i * 3] * x.grip[0] + T.R[i * 3 + 1] * x.grip[1] + T.R[i * 3 + 2] * x.grip[2] + T.t[i]; ok &= fabsf(m[0] - hp[0]) < 1e-3f && fabsf(m[1] - hp[1]) < 1e-3f && fabsf(m[2] - hp[2]) < 1e-3f;   // the grip on the hand
    { float d = 0; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) d += 0; float det = T.R[0] * (T.R[4] * T.R[8] - T.R[5] * T.R[7]) - T.R[1] * (T.R[3] * T.R[8] - T.R[5] * T.R[6]) + T.R[2] * (T.R[3] * T.R[7] - T.R[4] * T.R[6]); ok &= det > 0.0f; (void)d; }   // no mirror
    // a tilted up is made square to the line
    const float upT[3] = {0, 0.5f, 1}; A T2; ok &= aimPose(x, sh, upT, hp, T2); for (int i = 0; i < 3; i++) m[i] = T2.R[i * 3] * x.limb[0] + T2.R[i * 3 + 1] * x.limb[1] + T2.R[i * 3 + 2] * x.limb[2]; ok &= fabsf(m[1]) < 1e-4f;
    return ok; }
static inline bool selfTest() {
    { float R[9]; rotXYZ(0, 0, 90, R); if (!(fabsf(R[0]) < 1e-5f && fabsf(R[1] + 1) < 1e-5f && fabsf(R[3] - 1) < 1e-5f && fabsf(R[8] - 1) < 1e-5f)) return false;   // 0.19.71 z: x -> y
      rotXYZ(90, 0, 0, R); if (!(fabsf(R[4]) < 1e-5f && fabsf(R[7] - 1) < 1e-5f && fabsf(R[5] + 1) < 1e-5f)) return false;                                 // x: y -> z
      rotXYZ(0, 90, 0, R); if (!(fabsf(R[6] + 1) < 1e-5f && fabsf(R[2] - 1) < 1e-5f)) return false;                                                          // y: z -> x
      rotXYZ(30, -40, 50, R); for (int a2 = 0; a2 < 3; a2++) for (int b2 = 0; b2 < 3; b2++) { float d = 0; for (int k = 0; k < 3; k++) d += R[k * 3 + a2] * R[k * 3 + b2]; if (fabsf(d - (a2 == b2 ? 1.0f : 0.0f)) > 1e-4f) return false; } }   // orthonormal
    // root 0; pelvis 1 (root) -> spine 2 -> head 3, left hand 4, right hand 5; bow 6 (root) -> string 7; arrow 8 (root); quiver 9 (root, on the back)
    const int16_t P[10] = {-1, 0, 1, 2, 2, 2, 0, 6, 0, 0}; float an[10 * 16], po[10 * 16]; memset(an, 0, sizeof an);
    auto at = [&](float *m, int j, float x, float y, float z) { float *q = m + j * 16; memset(q, 0, 64); q[0] = q[5] = q[10] = q[15] = 1.0f; q[12] = x; q[13] = y; q[14] = z; };
    at(an, 0, 0, 0, 0); at(an, 1, 0, 0, 100); at(an, 2, 0, 0, 140); at(an, 3, 0, 0, 170); at(an, 4, 40, 30, 140); at(an, 5, 10, -20, 140);
    at(an, 6, 42, 30, 141); at(an, 7, 42, 30, 160); at(an, 8, 12, -18, 141); at(an, 9, -20, 0, 140);
    bool ok = true; float d = 0;
    const int b = nearest(P, 10, an, 4, 3, 5, -1, -1, 30.0f, &d); ok &= b == 6 && d < 3.0f;                       // the bow at the left hand (not the pelvis, not the quiver)
    const int a = nearest(P, 10, an, 5, 3, 4, b, -1, 25.0f); ok &= a == 8;                                         // the arrow at the right hand
    ok &= nearest(P, 10, an, 4, 3, 5, 6, 8, 5.0f) == -1;                                                          // nothing else that close
    Find f; for (int i = 0; i < 4; i++) ok &= !f.step(6, 5); ok &= f.step(6, 5) && f.got == 6; ok &= !f.step(8, 5) && f.got == 6;   // 5 in a row, then kept
    Find g; g.step(6, 3); g.step(6, 3); g.step(8, 3); ok &= g.got < 0 && g.n == 1;                                                     // a change restarts the count
    memcpy(po, an, sizeof po); po[4 * 16 + 12] += 10.0f; po[4 * 16 + 14] += 20.0f;                              // the VR arm moved the left hand 10 cm out, 20 cm up
    ok &= carry(P, 10, an, po, 4, 6, 40.0f) == 2;
    ok &= fabsf(po[6 * 16 + 12] - 52.0f) < 1e-3f && fabsf(po[6 * 16 + 14] - 161.0f) < 1e-3f && fabsf(po[7 * 16 + 14] - 180.0f) < 1e-3f;   // bow + string carried
    ok &= fabsf(po[9 * 16 + 12] + 20.0f) < 1e-3f;                                                                 // the quiver untouched
    { float r[10 * 16]; memcpy(r, an, sizeof r); const float c = cosf(0.5f), s = sinf(0.5f); float *h = r + 4 * 16; h[0] = c; h[1] = s; h[4] = -s; h[5] = c;   // the hand turned 0.5 rad about z
      ok &= carry(P, 10, an, r, 4, 6, 40.0f) == 2; const float ex = 40.0f + c * 2.0f - s * 0.0f, ey = 30.0f + s * 2.0f + c * 0.0f;   // the bow 2 cm along x from the hand turns with it
      ok &= fabsf(r[6 * 16 + 12] - ex) < 1e-3f && fabsf(r[6 * 16 + 13] - ey) < 1e-3f; }
    { float farP[10 * 16]; memcpy(farP, an, sizeof farP); farP[6 * 16 + 12] = -30.0f; float q[10 * 16]; memcpy(q, farP, sizeof q); q[4 * 16 + 14] += 20.0f;
      ok &= carry(P, 10, farP, q, 4, 6, 40.0f) == 0 && q[6 * 16 + 12] == -30.0f; }                                 // on the back (the animation not holding it): left alone
    {   // 0.22.26 lineMap: an arrow point 30 cm along the game's line lands 30 cm along yours; the up hint keeps its roll
        const float oa[3] = {10, 0, 0}, fa[3] = {1, 0, 0}, wa[3] = {0, 0, 1}, ov[3] = {0, 50, 100}, fv[3] = {0, 1, 0}, wv[3] = {0, 0, 1}; A D;
        ok &= lineMap(oa, fa, wa, ov, fv, wv, D); const float p[3] = {40, 0, 0}, pu[3] = {10, 0, 5}; float q[3], qu[3];
        for (int r = 0; r < 3; r++) { q[r] = D.R[r * 3] * p[0] + D.R[r * 3 + 1] * p[1] + D.R[r * 3 + 2] * p[2] + D.t[r]; qu[r] = D.R[r * 3] * pu[0] + D.R[r * 3 + 1] * pu[1] + D.R[r * 3 + 2] * pu[2] + D.t[r]; }
        ok &= fabsf(q[0]) < 1e-3f && fabsf(q[1] - 80.0f) < 1e-3f && fabsf(q[2] - 100.0f) < 1e-3f;   // along the line
        ok &= fabsf(qu[0]) < 1e-3f && fabsf(qu[1] - 50.0f) < 1e-3f && fabsf(qu[2] - 105.0f) < 1e-3f;   // 5 cm up stays 5 cm up
        A D2; ok &= !lineMap(oa, fa, fa, ov, fv, wv, D2); }   // a hint along the line: refused
    {   // 0.22.27 arrowAlong: the shaft axis lands on the target direction, the nock stays; a half turn too
        A m{}; const float th = 0.7f; m.R[0] = cosf(th); m.R[1] = -sinf(th); m.R[3] = sinf(th); m.R[4] = cosf(th); m.R[8] = 1.0f; m.t[0] = 10; m.t[1] = 20; m.t[2] = 30;
        const float aL[3] = {0.99f, 0.10f, -0.11f}; const float dir[3] = {0, 0, -1}; A o; ok &= arrowAlong(m, aL, dir, o);
        float aw[3]; for (int r = 0; r < 3; r++) aw[r] = o.R[r * 3] * aL[0] + o.R[r * 3 + 1] * aL[1] + o.R[r * 3 + 2] * aL[2]; unit3(aw);
        ok &= fabsf(aw[2] + 1.0f) < 1e-3f && o.t[0] == 10 && o.t[1] == 20 && o.t[2] == 30;
        const float back[3] = {-1, 0, 0}; float aw0[3]; for (int r = 0; r < 3; r++) aw0[r] = m.R[r * 3] * aL[0] + m.R[r * 3 + 1] * aL[1] + m.R[r * 3 + 2] * aL[2]; unit3(aw0);
        float opp[3] = {-aw0[0], -aw0[1], -aw0[2]}; ok &= arrowAlong(m, aL, opp, o); for (int r = 0; r < 3; r++) aw[r] = o.R[r * 3] * aL[0] + o.R[r * 3 + 1] * aL[1] + o.R[r * 3 + 2] * aL[2]; unit3(aw);
        ok &= fabsf(aw[0] - opp[0]) + fabsf(aw[1] - opp[1]) + fabsf(aw[2] - opp[2]) < 1e-3f; (void)back; }   // a half turn
    {   // 0.22.27 arrowOnBow: the arrow's x on the bow's x, the shaft at the seat's (y, z), the nock at the hand's depth, never past nockMax; a turned bow
        A Bv{}; const float th = 0.5f; Bv.R[0] = cosf(th); Bv.R[2] = sinf(th); Bv.R[4] = 1.0f; Bv.R[6] = -sinf(th); Bv.R[8] = cosf(th); Bv.t[0] = 100; Bv.t[1] = 50; Bv.t[2] = -20;   // about y
        const float u = 1.0f, yz[2] = {-1.6f, 3.5f}; float hl[3] = {-40.0f, 7.0f, -9.0f}, hw[3]; for (int r = 0; r < 3; r++) hw[r] = Bv.t[r] + Bv.R[r * 3] * hl[0] + Bv.R[r * 3 + 1] * hl[1] + Bv.R[r * 3 + 2] * hl[2];
        A o; ok &= arrowOnBow(Bv, hw, yz, -12.0f, u, 2.0f, o); A Bi; inv(Bv, Bi); A L = mul(Bi, o);
        ok &= fabsf(L.t[0] + 40.0f) < 1e-3f && fabsf(L.t[1] + 1.6f) < 1e-3f && fabsf(L.t[2] - 3.5f) < 1e-3f;   // nock at the hand's depth, ON the seat line (the hand was 10 cm off it)
        ok &= fabsf(L.R[0] - 2.0f) < 1e-3f && fabsf(L.R[3]) < 1e-3f && fabsf(L.R[6]) < 1e-3f && fabsf(L.R[4] - 2.0f) < 1e-3f;   // its x / y = the bow's x / y, at 637's scale
        hl[0] = 5.0f; for (int r = 0; r < 3; r++) hw[r] = Bv.t[r] + Bv.R[r * 3] * hl[0] + Bv.R[r * 3 + 1] * hl[1] + Bv.R[r * 3 + 2] * hl[2];
        ok &= arrowOnBow(Bv, hw, yz, -12.0f, u, 1.0f, o); L = mul(Bi, o); ok &= fabsf(L.t[0] + 12.0f) < 1e-3f; }   // a hand past the bow: the nock stays 12 cm back
    ok &= selfTest2();
    ok &= drawHandTest();
    ok &= seatEaseTest();
    ok &= arrowPoseTest();
    return ok; }
// 0.22.34 (owner: "shooting the longbow causes the left hand (which is holding the longbow) to play this weird animation that rotates around the bow, stop
// that animation"): the bow is posed from your controller and the hand rides on it as the GAME's animation holds it (0.22.26) - so the game's release /
// reload animation of the bow hand (the long bow's especially) turned the drawn hand around the bow. While an arrow is nocked, the hand's hold on the bow
// (every joint under the hand, in the bow's frame) is kept; from the release until the next arrow is nocked the hand keeps that hold instead of the
// animation's. A new bow (switch / taken again) starts over: nothing is held until its first nock
// The game's reload/ammo animation can put the authored wrist over a metre
// from the IK wrist. Distance is not a reason to leave that displaced hand on
// screen: translate the held hand and its props together onto the solved wrist.
static inline bool wristDelta(const float* authored,const float* solved,float unitsPerCm,float* delta,float& cm){
    if(!std::isfinite(unitsPerCm)||unitsPerCm<=0)return false;
    double sum=0;for(int i=0;i<3;i++){delta[i]=solved[i]-authored[i];if(!std::isfinite(delta[i]))return false;sum+=double(delta[i])*delta[i];}
    cm=float(std::sqrt(sum)/unitsPerCm);return std::isfinite(cm)&&cm>0.05f;
}
struct GripHold {
    static const int N = 1024; A rel[N]; bool mark[N]; const void *node = nullptr; int bowJ = -1, cnt = 0; bool have = false, active = false; bool wasNocked = false;
    void reset() { have = active = wasNocked = false; node = nullptr; bowJ = -1; cnt = 0; }
    // each pose: bowAnim = the bow joint as animated, an = the animated pose array (16 floats a joint); returns true when the hand's hold is to be used
    bool step(const void *nd, int bj, int c, bool nocked, const int16_t *parents, int hand, const float *an, const A &bowAnimInv) {
        if (nd != node || bj != bowJ || c != cnt || c > N) { reset(); node = nd; bowJ = bj; cnt = c; if (c > N) return false; }
        if (nocked) { for (int s = 1; s < c; s++) { mark[s] = under(parents, c, s, hand); if (mark[s]) rel[s] = mul(bowAnimInv, fromPose(an + (size_t)s * 16)); } have = true; active = false; wasNocked = true; return false; }
        if (wasNocked) { wasNocked = false; active = have; }
        return active; }
    // Observed adult bow helpers are two separate roots, not children of 639.
    // Capture only the helpers actually at the hand; never move an unrelated root.
    void bowExtras(const int16_t* parents,const float* an,const A& bi,int hand,float units) {
        if (!have || cnt!=655 || !wasNocked || active) return;
        for (int j=644;j<=647;++j) {
            const int root=j==644 ? 644 : 645;
            if (parents[root]!=0 || !under(parents,cnt,j,root) || (j!=root && !mark[parents[j]]) ||
                !(d3(an+16*j+12,an+16*hand+12)<30.f*units)) continue;
            rel[j]=mul(bi,fromPose(an+16*j));
            mark[j]=SeatEase::usable(rel[j]);
        }
    }
    // Blowgun: after the first settled hold, do not recapture a later reload or
    // ammo-switch pose merely because a fixed timeout elapsed.
    bool stepStable(const void *nd,int bj,int c,bool steady,const int16_t *parents,int hand,const float *an,const A &inv) {
        if(nd!=node || bj!=bowJ || c!=cnt || c>N) reset();
        if(!have) { if(!steady)return false;step(nd,bj,c,true,parents,hand,an,inv); }
        active=have;return active;
    }
    bool use(int s, const A &bowDrawn, A &out) const { if (!active || s <= 0 || s >= cnt || !mark[s]) return false; out = mul(bowDrawn, rel[s]); return true; }
};
static inline bool gripHoldTest() {   // the hold: taken while nocked, used after the release, dropped at the next nock and for a new bow
    static GripHold G; G.reset(); const int16_t par[4] = {-1, 0, 1, 0};   // 0 root, 1 hand, 2 finger under the hand, 3 the bow
    float an[64] = {}; for (int j = 0; j < 4; j++) { an[j * 16] = an[j * 16 + 5] = an[j * 16 + 10] = an[j * 16 + 15] = 1.0f; }
    an[1 * 16 + 12] = 10.0f; an[2 * 16 + 12] = 12.0f; A I; for (int k = 0; k < 9; k++) I.R[k] = (k % 4 == 0) ? 1.0f : 0.0f; I.t[0] = I.t[1] = I.t[2] = 0.0f;
    const int nd = 7; bool ok = true; A o;
    ok &= !G.step(&nd, 3, 4, false, par, 1, an, I) && !G.use(1, I, o);                 // bow up, no arrow yet: the game's hold
    ok &= !G.step(&nd, 3, 4, true, par, 1, an, I);                                      // nocked: the hold is taken, the game's still used
    an[1 * 16 + 12] = 40.0f; an[2 * 16 + 12] = 55.0f;                                   // the release animation moves the hand round the bow
    ok &= G.step(&nd, 3, 4, false, par, 1, an, I) && G.use(1, I, o) && fabsf(o.t[0] - 10.0f) < 1e-4f && G.use(2, I, o) && fabsf(o.t[0] - 12.0f) < 1e-4f && !G.use(3, I, o);
    ok &= !G.step(&nd, 3, 4, true, par, 1, an, I);                                      // the next nock: the game's hold again (and taken anew)
    ok &= G.step(&nd, 3, 4, false, par, 1, an, I) && G.use(1, I, o) && fabsf(o.t[0] - 40.0f) < 1e-4f;
    const int nd2 = 8; ok &= !G.step(&nd2, 3, 4, false, par, 1, an, I) && !G.use(1, I, o);   // another bow: nothing held until its first nock
    // Simulated native stow. Only known nearby helpers follow the retained
    // hand, including through a moving bow and an unrelated, distant root.
    static float adult[655*16]{}; static int16_t parAdult[655]{};
    parAdult[0]=-1; parAdult[646]=645; parAdult[647]=646;
    for (int j=644;j<=647;++j) toPose(I,adult+j*16);
    toPose(I,adult+16); adult[644*16+12]=42; adult[645*16+12]=2;
    G.reset(); G.step(&nd,639,655,true,parAdult,1,adult,I);
    G.bowExtras(parAdult,adult,I,1,1);
    ok &= G.step(&nd,639,655,false,parAdult,1,adult,I);
    A shifted=I; shifted.t[0]=40;
    ok &= G.use(645,shifted,o) && o.t[0]==42 && G.use(647,shifted,o) && !G.use(644,shifted,o);
    G.reset();
    return ok; }
} // namespace bowprop

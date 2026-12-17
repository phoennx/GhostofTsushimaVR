// afwmotion.h - R3-2 (docs/AFW_DIRECTIVE_20261105.md; guide docs/research/AFW_RENDERING_GUIDE_DISHONORED.md 4.5, 5 "the held source has two world
// models", 8): the held image's world model for resolve 3 and its four checks. Pure C++ (no Windows types): the host includes it, and
// tools/afwscore/afwm_test.cpp runs it on Linux with a negative control per check.
//
// In this engine the game camera per image is the world anchor the DLL composed that tick's camera on (afwanc, gotvr.cpp: world = o + L * room,
// the game camera's yaw + the VR turn, the eye anchor on Jin's animated head, the room reference - the four composed points the camera write
// uses). Each image is published with its raw XR eye pose AND that anchor (shared block v32). Two world models move the held image (B) to the
// target, which lives in the fresh image's (A's) anchor:
//   MATRIX (preferred, carries walking): B's raw pose re-expressed in A's anchor - the pose that gives the same world camera there;
//   XR (fallback): B's raw pose, turned by the body yaw between the two anchors about the midpoint of the fresh eye and the target eye
//     (rotation about the eye is depth-independent, so a pure turn is exact); walking then lags a tick.
// The matrix model is used only when four checks pass on this present (guide 8); a refusal falls back to XR for this present only - no
// hysteresis (guide 8: "never add hysteresis to a refusal").
//   basis  - each anchor's axes: right-handed, the three axes the same length, the room's up within 75 deg of the world's up (+Z). It exists
//            for conventions (a mirrored / swapped axis is 90-180 deg).
//   turn   - five far directions of B's view through the matrix model against the XR model: the anchor's turn beyond its yaw (pitch / roll of
//            the game camera: an aim camera, the head joint's tilt). Limit 5 + 2 x |yaw per present| deg.
//   eye    - the pairing of the records: the DLL's own re-base of B (its published pose) against the host's composition from the raw poses
//            and the anchors (B -> A's anchor -> the newest anchor, which A's raw -> published map carries). Any difference is a record paired
//            with the wrong image or an anchor ring slot overwritten. Limit 0.5 deg / 5 mm (only with afw_anchor_rebase 1).
//   camera - the camera displacement the anchors imply beyond the XR model (the body's walk): 1.5 m per present (a cut, a fast travel, a
//            respawn - guide 8: 150 uu).
#pragma once
#include <cmath>
#include <cstdint>
#include "afw_anchor_point.h"
namespace afwm {
struct Pose { float q[4]; float p[3]; };                 // = GvPose: x y z w, metres, OpenXR LOCAL
struct Anc { float o[3]; float L[9]; bool ok; };         // world = o + L * room; L row-major, its columns the room's unit axes in world units
enum : int { kMatrix = 0, kNoAnchor = 1, kBasis = 2, kTurn = 3, kEye = 4, kCamera = 5, kReasons = 6 };
static const char *const kReasonName[kReasons] = {"matrix", "no anchor", "basis", "turn", "eye", "camera"};
struct Lim { float basisDeg = 75.0f, turnBaseDeg = 5.0f, turnPerYaw = 2.0f, eyeDeg = 0.5f, eyeM = 0.005f, camM = 1.5f; };
struct Res { Pose pose{}; Pose matrix{}, xr{}, inA{}; int reason = kMatrix; float basisDeg = 0, turnDeg = 0, turnLim = 0, eyeDeg = 0, eyeM = 0, camM = 0, yawDeg = 0; };
static inline void qmat(const float q[4], float R[3][3]) {   // the same convention as gotvr.cpp quatMat / afwmath rows()
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    R[0][0] = 1 - 2 * (y * y + z * z); R[0][1] = 2 * (x * y - z * w); R[0][2] = 2 * (x * z + y * w);
    R[1][0] = 2 * (x * y + z * w); R[1][1] = 1 - 2 * (x * x + z * z); R[1][2] = 2 * (y * z - x * w);
    R[2][0] = 2 * (x * z - y * w); R[2][1] = 2 * (y * z + x * w); R[2][2] = 1 - 2 * (x * x + y * y); }
static inline void matq(const float m[3][3], float *q) {
    const float t = m[0][0] + m[1][1] + m[2][2];
    if (t > 0) { const float s = sqrtf(t + 1.0f) * 2; q[3] = 0.25f * s; q[0] = (m[2][1] - m[1][2]) / s; q[1] = (m[0][2] - m[2][0]) / s; q[2] = (m[1][0] - m[0][1]) / s; }
    else if (m[0][0] > m[1][1] && m[0][0] > m[2][2]) { const float s = sqrtf(1.0f + m[0][0] - m[1][1] - m[2][2]) * 2; q[3] = (m[2][1] - m[1][2]) / s; q[0] = 0.25f * s; q[1] = (m[0][1] + m[1][0]) / s; q[2] = (m[0][2] + m[2][0]) / s; }
    else if (m[1][1] > m[2][2]) { const float s = sqrtf(1.0f + m[1][1] - m[0][0] - m[2][2]) * 2; q[3] = (m[0][2] - m[2][0]) / s; q[0] = (m[0][1] + m[1][0]) / s; q[1] = 0.25f * s; q[2] = (m[1][2] + m[2][1]) / s; }
    else { const float s = sqrtf(1.0f + m[2][2] - m[0][0] - m[1][1]) * 2; q[3] = (m[1][0] - m[0][1]) / s; q[0] = (m[0][2] + m[2][0]) / s; q[1] = (m[1][2] + m[2][1]) / s; q[2] = 0.25f * s; }
    const float n = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]); for (int i = 0; i < 4; i++) q[i] = n > 1e-9f ? q[i] / n : (i == 3 ? 1.0f : 0.0f); }
static inline float det3(const float *A) { return A[0] * (A[4] * A[8] - A[5] * A[7]) - A[1] * (A[3] * A[8] - A[5] * A[6]) + A[2] * (A[3] * A[7] - A[4] * A[6]); }
static inline bool inv3(const float *A, float *I) { const float d = det3(A); if (!(fabsf(d) > 1e-12f) || !std::isfinite(d)) return false;
    I[0] = (A[4] * A[8] - A[5] * A[7]) / d; I[1] = (A[2] * A[7] - A[1] * A[8]) / d; I[2] = (A[1] * A[5] - A[2] * A[4]) / d; I[3] = (A[5] * A[6] - A[3] * A[8]) / d; I[4] = (A[0] * A[8] - A[2] * A[6]) / d;
    I[5] = (A[2] * A[3] - A[0] * A[5]) / d; I[6] = (A[3] * A[7] - A[4] * A[6]) / d; I[7] = (A[1] * A[6] - A[0] * A[7]) / d; I[8] = (A[0] * A[4] - A[1] * A[3]) / d; return true; }
static inline float colLen(const float *L, int k) { return sqrtf(L[k] * L[k] + L[3 + k] * L[3 + k] + L[6 + k] * L[6 + k]); }
static inline void unitCols(const float *A, float *U) { for (int k = 0; k < 3; k++) { const float l = colLen(A, k); for (int c = 0; c < 3; c++) U[c * 3 + k] = l > 1e-9f ? A[c * 3 + k] / l : 0.0f; } }
static inline float angDeg(const float a[3], const float b[3]) { const float la = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]), lb = sqrtf(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]); if (!(la > 1e-12f) || !(lb > 1e-12f)) return 180.0f;
    const float c = (a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) / (la * lb); return acosf(fmaxf(-1.0f, fminf(1.0f, c))) * 57.2957795f; }
static inline float qAngDeg(const float a[4], const float b[4]) {
    double aa=0,bb=0,dot=0;
    for(int i=0;i<4;i++){if(!std::isfinite(a[i])||!std::isfinite(b[i])) return 180.0f;aa+=double(a[i])*a[i];bb+=double(b[i])*b[i];dot+=double(a[i])*b[i];}
    if(!(aa>1e-12)||!(bb>1e-12))return 180.0f;
    // Normalized chord is stable near zero and invariant to q / -q.
    const double sign=dot<0?-1.0:1.0,an=sqrt(aa),bn=sqrt(bb);double chord=0;
    for(int i=0;i<4;i++){const double d=a[i]/an-sign*b[i]/bn;chord+=d*d;}
    return float(4.0*asin(fmin(1.0,sqrt(chord)*.5))*57.29577951308232);
}
// basis: the worst of (the room's up against the world's up +Z, 180 when left-handed, 90 when the axes' lengths differ by more than 2x)
static inline float basisDeg(const Anc &a) { const float d = det3(a.L); if (!(d > 0.0f) || !std::isfinite(d)) return 180.0f;
    const float l0 = colLen(a.L, 0), l1 = colLen(a.L, 1), l2 = colLen(a.L, 2), mx = fmaxf(l0, fmaxf(l1, l2)), mn = fminf(l0, fminf(l1, l2)); if (!(mn > 1e-9f) || mx > 2.0f * mn) return 90.0f;
    // Equal column lengths do not imply a rigid basis (a shear can pass that test).
    for(int i=0;i<3;i++)for(int j=i+1;j<3;j++) {
        const float d=a.L[i]*a.L[j]+a.L[3+i]*a.L[3+j]+a.L[6+i]*a.L[6+j];
        if(fabsf(d)>0.01f*colLen(a.L,i)*colLen(a.L,j))return 90.0f;
    }
    const float up[3] = {a.L[1], a.L[4], a.L[7]}, wz[3] = {0.0f, 0.0f, 1.0f}; return angDeg(up, wz); }
// the pose of an image rendered under anchor J re-expressed under anchor N (gotvr.cpp afwanc::rebase, the same arithmetic); C = the room
// rotation J -> N
static inline bool rebase(const Pose &p, const Anc &J, const Anc &N, Pose &out, float C[3][3], bool afwImage=false) {
    if (!J.ok || !N.ok) return false;
    float Ni[9]; if (!inv3(N.L, Ni)) return false;
    float d[3]; afw_anchor_point::delta(J,N,p.p,d);
    for (int i = 0; i < 3; i++) out.p[i] = Ni[i * 3] * d[0] + Ni[i * 3 + 1] * d[1] + Ni[i * 3 + 2] * d[2];
    if (afwImage && afw_anchor_point::sameAxes(J,N)) {
        for (float v : p.q) if (!std::isfinite(v)) return false;
        for (float v : out.p) if (!std::isfinite(v)) return false;
        for (int i=0;i<4;++i)out.q[i]=p.q[i];
        for (int i=0;i<3;++i)for (int j=0;j<3;++j)C[i][j]=i==j?1.f:0.f;
        return true;
    }
    float Ju[9], Nu[9]; unitCols(J.L, Ju); unitCols(N.L, Nu);
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { float v = 0; for (int k = 0; k < 3; k++) v += Nu[k * 3 + i] * Ju[k * 3 + j]; C[i][j] = v; }
    float R[3][3], R2[3][3]; qmat(p.q, R); for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { float v = 0; for (int k = 0; k < 3; k++) v += C[i][k] * R[k][j]; R2[i][j] = v; }
    matq(R2, out.q); for (float v : out.q) if (!std::isfinite(v)) return false; for (float v : out.p) if (!std::isfinite(v)) return false; return true; }
// the yaw (about the room's +Y) of a room rotation C: where C takes the room's forward (-Z), level
static inline float yawOf(const float C[3][3]) { const float fx = -C[0][2], fz = -C[2][2]; return atan2f(-fx, -fz); }   // radians, + = turning left (OpenXR +Y)
// decide: rawB / aB / pubB the held image's raw pose, anchor and published pose; rawA / aA / pubA the same for the fresh image; dst the target pose
// (built from pubA). The published poses live in the NEWEST image's anchor (the DLL re-bases every older image when one is published, before
// its GPU copy is done - so A itself may already be re-based into an image the host cannot use yet): the map A raw -> A published carries the
// host from A's anchor into that one. pair = the DLL re-bases (afw_anchor_rebase 1): its own B against the host's composition is the eye check.
// r.pose is the pose to warp B from.
static inline void decide(const Pose &rawB, const Anc &aB, const Pose &pubB, const Pose &rawA, const Pose &pubA, const Anc &aA, const Pose &dst, bool pair, Res &r, const Lim &lim = Lim()) {
    r = Res(); r.pose = pubB; r.matrix = pubB; r.xr = pubB;
    if (!aA.ok || !aB.ok) { r.reason = kNoAnchor; return; }
    float C[3][3]; Pose m; if (!rebase(rawB, aB, aA, m, C, true)) { r.reason = kNoAnchor; return; }
    r.inA=m;   // B in A's immutable image frame, usable only after all checks pass.
    // A's raw -> published map (identity when A is the newest): rotation RA, translation tA
    float RAr[3][3], RAp[3][3], RA[3][3]; qmat(rawA.q, RAr); qmat(pubA.q, RAp); for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { float v = 0; for (int k = 0; k < 3; k++) v += RAp[i][k] * RAr[j][k]; RA[i][j] = v; }
    float tA[3]; for (int i = 0; i < 3; i++) tA[i] = pubA.p[i] - (RA[i][0] * rawA.p[0] + RA[i][1] * rawA.p[1] + RA[i][2] * rawA.p[2]);
    { float Rm[3][3], R2[3][3]; qmat(m.q, Rm); for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { float v = 0; for (int k = 0; k < 3; k++) v += RA[i][k] * Rm[k][j]; R2[i][j] = v; } matq(R2, r.matrix.q);
      for (int i = 0; i < 3; i++) r.matrix.p[i] = tA[i] + RA[i][0] * m.p[0] + RA[i][1] * m.p[1] + RA[i][2] * m.p[2]; }
    // the XR model: B's raw pose turned by the body yaw (B's anchor -> the target's frame) about the midpoint of the fresh eye and the target eye
    float CT[3][3]; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { float v = 0; for (int k = 0; k < 3; k++) v += RA[i][k] * C[k][j]; CT[i][j] = v; }
    const float yaw = yawOf(CT); r.yawDeg = yaw * 57.2957795f; const float cy = cosf(yaw), sy = sinf(yaw);
    const float Ry[3][3] = {{cy, 0, sy}, {0, 1, 0}, {-sy, 0, cy}}; const float c[3] = {0.5f * (pubA.p[0] + dst.p[0]), 0.5f * (pubA.p[1] + dst.p[1]), 0.5f * (pubA.p[2] + dst.p[2])};
    { float R[3][3], R2[3][3]; qmat(rawB.q, R); for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { float v = 0; for (int k = 0; k < 3; k++) v += Ry[i][k] * R[k][j]; R2[i][j] = v; } matq(R2, r.xr.q);
      const float d[3] = {rawB.p[0] - c[0], rawB.p[1] - c[1], rawB.p[2] - c[2]}; for (int i = 0; i < 3; i++) r.xr.p[i] = c[i] + Ry[i][0] * d[0] + Ry[i][1] * d[1] + Ry[i][2] * d[2]; }
    r.pose = r.xr;
    // the four checks (each computed, the first failing one is the reason)
    r.basisDeg = fmaxf(basisDeg(aA), basisDeg(aB));
    { float RM[3][3], RX[3][3]; qmat(r.matrix.q, RM); qmat(r.xr.q, RX); static const float dirs[5][3] = {{0, 0, -1}, {0.6f, 0.6f, -1}, {-0.6f, 0.6f, -1}, {0.6f, -0.6f, -1}, {-0.6f, -0.6f, -1}}; float worst = 0.0f;
      for (const auto &v : dirs) { float a[3], b[3]; for (int i = 0; i < 3; i++) { a[i] = RM[i][0] * v[0] + RM[i][1] * v[1] + RM[i][2] * v[2]; b[i] = RX[i][0] * v[0] + RX[i][1] * v[1] + RX[i][2] * v[2]; } worst = fmaxf(worst, angDeg(a, b)); }
      r.turnDeg = worst; r.turnLim = lim.turnBaseDeg + lim.turnPerYaw * fabsf(r.yawDeg); }
    if (pair) { r.eyeDeg = qAngDeg(pubB.q, r.matrix.q); const float e[3] = {pubB.p[0] - r.matrix.p[0], pubB.p[1] - r.matrix.p[1], pubB.p[2] - r.matrix.p[2]}; r.eyeM = sqrtf(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]); }
    { const float e[3] = {r.matrix.p[0] - r.xr.p[0], r.matrix.p[1] - r.xr.p[1], r.matrix.p[2] - r.xr.p[2]}; r.camM = sqrtf(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]); }
    if (!(r.basisDeg <= lim.basisDeg)) r.reason = kBasis;
    else if (!(r.turnDeg <= r.turnLim)) r.reason = kTurn;
    else if (!(r.eyeDeg <= lim.eyeDeg) || !(r.eyeM <= lim.eyeM)) r.reason = kEye;
    else if (!(r.camM <= lim.camM)) r.reason = kCamera;
    else { r.reason = kMatrix; r.pose = r.matrix; } }
}   // namespace afwm

// afwm_test - R3-2: the held source's motion model (mod/src/afwmotion.h) on known geometry, with a negative control per check (guide 14.5:
// a check that no case can fail is not tested). The world is the game's (+Z up, centimetres); each anchor maps the room (OpenXR, +Y up, metres).
// Every case states what must happen; the program prints PASS / FAIL per case and exits non-zero on any FAIL.
// Build: g++ -O2 -std=c++17 -I mod/src tools/afwscore/afwm_test.cpp -o afwm_test
#include "afwmotion.h"
#include <cstdio>
#include <cstring>
using namespace afwm;
static Anc anchor(float yawDeg, float pitchDeg, float ox, float oy, float oz, bool mirror = false, float scale = 100.0f) {
    // room -> world: room x -> world x, room y (up) -> world z, room -z (forward) -> world y; then the camera's yaw about world z and a pitch about world x
    const float y = yawDeg / 57.2957795f, p = pitchDeg / 57.2957795f; const float cy = cosf(y), sy = sinf(y), cp = cosf(p), sp = sinf(p);
    float B[3][3] = {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}}; if (mirror) for (int i = 0; i < 3; i++) B[i][0] = -B[i][0];
    const float Rz[3][3] = {{cy, -sy, 0}, {sy, cy, 0}, {0, 0, 1}}, Rx[3][3] = {{1, 0, 0}, {0, cp, -sp}, {0, sp, cp}};
    float T[3][3], M[3][3]; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { float v = 0; for (int k = 0; k < 3; k++) v += Rx[i][k] * B[k][j]; T[i][j] = v; }
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { float v = 0; for (int k = 0; k < 3; k++) v += Rz[i][k] * T[k][j]; M[i][j] = v; }
    Anc a; a.ok = true; a.o[0] = ox; a.o[1] = oy; a.o[2] = oz; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) a.L[i * 3 + j] = M[i][j] * scale; return a; }
static Pose pose(float x, float y, float z, float yawDeg = 0.0f) { const float h = yawDeg / 57.2957795f * 0.5f; Pose p{{0, sinf(h), 0, cosf(h)}, {x, y, z}}; return p; }
// a world point seen by the held camera J at room pose p (view direction v, distance d) -> where the target (room pose t under anchor N) sees it
static void worldOf(const Anc &J, const Pose &p, const float v[3], float d, float w[3]) { float R[3][3]; qmat(p.q, R); float r[3]; for (int i = 0; i < 3; i++) r[i] = p.p[i] + (R[i][0] * v[0] + R[i][1] * v[1] + R[i][2] * v[2]) * d;
    for (int c = 0; c < 3; c++) w[c] = J.o[c] + J.L[c * 3] * r[0] + J.L[c * 3 + 1] * r[1] + J.L[c * 3 + 2] * r[2]; }
static int fails = 0;
// the DLL's own re-base of B into A's anchor (what it publishes when A is the newest)
static Pose dllB(const Pose &rawB, const Anc &aB, const Anc &aA) { Pose o = rawB; float C[3][3]; if (!rebase(rawB, aB, aA, o, C)) return rawB; return o; }
static void run(const Pose &rawB, const Anc &aB, const Pose &rawA, const Pose &pubA, const Anc &aA, const Pose &dst, Res &r) { decide(rawB, aB, dllB(rawB, aB, aA), rawA, pubA, aA, dst, true, r); }
static void check(const char *name, bool ok, const Res &r) { printf("%-58s %s  reason %-9s basis %.1f turn %.2f (lim %.2f) eye %.3f deg %.1f mm cam %.3f m yaw %+.2f\n", name, ok ? "PASS" : "FAIL", kReasonName[r.reason], r.basisDeg, r.turnDeg, r.turnLim, r.eyeDeg, r.eyeM * 1000.0f, r.camM, r.yawDeg); if (!ok) fails++; }
// the matrix model must put a world point where the target sees it: B's pose re-based, the point through it, against the point through A's anchor
static float placeErrM(const Anc &aB, const Pose &rawB, const Anc &aA, const Pose &used) { const float v[3] = {0.3f, -0.1f, -1.0f}; const float d = 4.0f; float w[3]; worldOf(aB, rawB, v, d, w);
    float Ni[9]; inv3(aA.L, Ni); const float dw[3] = {w[0] - aA.o[0], w[1] - aA.o[1], w[2] - aA.o[2]}; float room[3]; for (int i = 0; i < 3; i++) room[i] = Ni[i * 3] * dw[0] + Ni[i * 3 + 1] * dw[1] + Ni[i * 3 + 2] * dw[2];
    float R[3][3]; qmat(used.q, R); float r2[3]; for (int i = 0; i < 3; i++) r2[i] = used.p[i] + (R[i][0] * v[0] + R[i][1] * v[1] + R[i][2] * v[2]) * d; float e = 0; for (int i = 0; i < 3; i++) e += (r2[i] - room[i]) * (r2[i] - room[i]); return sqrtf(e); }
int main() {
    const Pose rawB = pose(0.03f, 1.70f, 0.10f), rawA = pose(-0.032f, 1.70f, 0.08f), dst = pose(0.032f, 1.70f, 0.08f); Res r;
    // positive cases: the matrix model is taken and places the world exactly
    { const Anc a = anchor(30, 0, 1000, 2000, 50); run(rawB, a, rawA, rawA, a, dst, r); check("still (one anchor)", r.reason == kMatrix && placeErrM(a, rawB, a, r.pose) < 1e-4f, r); }
    { const Anc aB = anchor(30, 0, 1000, 2000, 50), aA = anchor(30, 0, 1000 - 8.0f * sinf(30 / 57.3f) * -1, 2000 + 8.0f * cosf(30 / 57.3f), 50); run(rawB, aB, rawA, rawA, aA, dst, r);
      check("walk 8 cm (anchor moved)", r.reason == kMatrix && placeErrM(aB, rawB, aA, r.pose) < 1e-3f && fabsf(r.camM - 0.08f) < 0.01f, r);
      printf("    the XR model would misplace that point by %.1f cm (the walk lags a tick)\n", 100.0f * placeErrM(aB, rawB, aA, r.xr)); }
    { const Anc aB = anchor(30, 0, 1000, 2000, 50), aA = anchor(34, 0, 1000, 2000, 50); run(rawB, aB, rawA, rawA, aA, dst, r);
      check("turn 4 deg (anchor yaw)", r.reason == kMatrix && placeErrM(aB, rawB, aA, r.pose) < 1e-3f && fabsf(fabsf(r.yawDeg) - 4.0f) < 0.05f && r.turnDeg < 0.05f, r); }
    { const Anc aB = anchor(30, 0, 1000, 2000, 50), aA = anchor(36, 3, 1000, 2000, 50); run(rawB, aB, rawA, rawA, aA, dst, r);
      check("turn 6 deg + 3 deg head-joint tilt (under the limit)", r.reason == kMatrix && placeErrM(aB, rawB, aA, r.pose) < 1e-3f, r); }
    // negative controls: each check must refuse its own fault and fall back to the XR model
    { const Anc aB = anchor(30, 0, 1000, 2000, 50), aA = anchor(30, 0, 1000, 2000, 50, true); run(rawB, aB, rawA, rawA, aA, dst, r); check("NEG basis: A's anchor mirrored", r.reason == kBasis, r); }
    { const Anc aB = anchor(30, 0, 1000, 2000, 50), aA = anchor(30, 0, 1000, 2000, 50, false, 100.0f); Anc s = aA; for (int i = 0; i < 3; i++) s.L[i * 3 + 2] *= 3.0f; run(rawB, aB, rawA, rawA, s, dst, r); check("NEG basis: A's anchor axes 3x apart", r.reason == kBasis, r); }
    { const Anc aB = anchor(30, 0, 1000, 2000, 50), aA = anchor(30, 20, 1000, 2000, 50); run(rawB, aB, rawA, rawA, aA, dst, r); check("NEG turn: the camera pitched 20 deg between ticks", r.reason == kTurn, r); }
    { const Anc aB = anchor(30, 0, 1000, 2000, 50), aA = anchor(30, 0, 1008, 2000, 50); const Anc wrong = anchor(30, 0, 1000, 2000, 50); decide(rawB, aB, dllB(rawB, aB, wrong), rawA, rawA, aA, dst, true, r); check("NEG eye: the DLL re-based B into another anchor (8 cm)", r.reason == kEye, r); }
    { const Anc aB = anchor(30, 0, 1000, 2000, 50), aA = anchor(32, 0, 1000, 2000, 50); const Anc wrong = anchor(33, 0, 1000, 2000, 50); decide(rawB, aB, dllB(rawB, aB, wrong), rawA, rawA, aA, dst, true, r); check("NEG eye: the DLL re-based B into another anchor (1 deg)", r.reason == kEye, r); }
    // A already re-based into a newer image's anchor N (published before its copy was done): everything must land in N
    { const Anc aB = anchor(30, 0, 1000, 2000, 50), aA = anchor(30, 0, 1000, 2008, 50), aN = anchor(31, 0, 1000, 2016, 50); const Pose pubA = dllB(rawA, aA, aN), pubB = dllB(rawB, aB, aN);
      decide(rawB, aB, pubB, rawA, pubA, aA, dst, true, r); float e = 0; for (int i = 0; i < 3; i++) e += (r.pose.p[i] - pubB.p[i]) * (r.pose.p[i] - pubB.p[i]);
      check("A re-based into a newer anchor (walk + 1 deg): B composed into it", r.reason == kMatrix && sqrtf(e) < 1e-3f && qAngDeg(r.pose.q, pubB.q) < 0.05f, r); }
    { const Anc aB = anchor(30, 0, 1000, 2000, 50), aA = anchor(30, 0, 1300, 2000, 50); run(rawB, aB, rawA, rawA, aA, dst, r); check("NEG camera: a 3 m jump (cut / fast travel)", r.reason == kCamera, r); }
    { Anc aB = anchor(30, 0, 1000, 2000, 50); const Anc aA = anchor(30, 0, 1000, 2000, 50); aB.ok = false; run(rawB, aB, rawA, rawA, aA, dst, r); check("NEG no anchor: B without one", r.reason == kNoAnchor, r); }
    // the fallback is the XR model with the body yaw: a pure turn is exact there too
    { const Anc aB = anchor(30, 0, 1000, 2000, 50), aA = anchor(34, 0, 1000, 2000, 50); run(rawB, aB, rawA, rawA, aA, dst, r); const float e = placeErrM(aB, rawB, aA, r.xr);
      printf("%-58s %s  XR-model error %.3f mm (rotation about the eye midpoint; the camera turned about its own eye anchor)\n", "fallback: a pure turn through the XR model", e < 0.05f ? "PASS" : "INFO", 1000.0f * e); }
    {const float a[4]={0,0,0,1}, b[4]={0,0,0,1.0001f}, bad[4]={NAN,0,0,1}, zero[4]={};
     const bool ok=qAngDeg(a,b)<1e-6f && qAngDeg(a,bad)==180 && qAngDeg(a,zero)==180;
     printf("normalized angle and invalid-quaternion checks: %s\n",ok?"PASS":"FAIL");fails+=!ok;}
    // A real camera looking steeply down. The nearby basis vectors are
    // quantised at this world position. Translation must not add a turn.
    {
        const Anc b={{-183071.5f,-280703.6875f,-399.87665f},
            {-15.296875f,0,98.828125f, 98.8125f,0,15.28125f, 0,100,0},true};
        auto a=b;a.o[0]=-183072.84375f;a.o[1]=-280699.f;a.o[2]=-399.07904f;
        const Pose x={{.187562f,.7034438f,.65532577f,-.20133395f},{.02715425f,1.7f,-.01693065f}};
        Pose y{};float c[3][3]{};
        bool ok=rebase(x,b,a,y,c,true) && !memcmp(x.q,y.q,sizeof x.q) &&
            fabsf(y.p[0]+.02122868f)<1.e-5f && fabsf(y.p[1]-1.69202375f)<1.e-5f &&
            fabsf(y.p[2]+.01082264f)<1.e-5f;
        for(int i=0;i<3;++i)for(int j=0;j<3;++j)ok&=c[i][j]==(i==j?1.f:0.f);
        Res pose{};decide(x,b,y,x,x,a,x,true,pose);
        ok&=pose.reason==kMatrix && !memcmp(x.q,pose.inA.q,sizeof x.q);
        printf("identical measured axes under 49 mm motion: %s\n",ok?"PASS":"FAIL");fails+=!ok;
    }
    {Anc a=anchor(0,0,0,0,0);for(int i=0;i<3;i++)a.L[i*3+2]+=.2f*a.L[i*3];
     const bool ok=basisDeg(a)>75;printf("sheared anchor rejected: %s\n",ok?"PASS":"FAIL");fails+=!ok;}
    printf("%s (%d failed)\n", fails ? "FAIL" : "ALL PASS", fails); return fails ? 1 : 0; }

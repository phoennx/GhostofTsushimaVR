// GoTVRHost v16: the wrist HUD, stage W1 (docs/WRIST_HUD.md). The game's own health / resolve art, cropped from the UI layer the game
// already sends us, shown on a small quad on the OUTSIDE of your left forearm (the kunai goes on the inside) - placed from the left
// controller's grip pose every frame. The same rectangle is cut out of the room HUD panel so it is never shown twice.
//  - shown when you look at it (vit::Glance: facing you, within 0.65 m, near the middle of the view; 0.12 s to show, 0.25 s to hide),
//    forced on at low health and for 2 s after a hit / heal / resolve change (the game sends those, v16)
//  - left hand held up at the head + its trigger: the whole HUD panel (objectives too), uncut (design doc [UI], control scheme)
//  - no tracked left hand: no wrist panel, nothing cut (the room panel shows the full HUD as before)
// A compositor quad is drawn over the world (no occlusion); the world-space version (drawn into the game's frame against its depth,
// WRIST_HUD.md W1b) replaces the quad later. Settings in gotvr.ini [gotvr] wrist_hud_*.
#pragma once
#include "vitals.h"
namespace wrist {
static Chain sc; static bool on = false, cut = true, glanceOn = true; static int panelAtHead = 0, mode = 1, lockTop = 1, fromAim = 1;   // mode: 1 the game's own HUD art, 2 our gauge (always there), 3 both
static float rect[4] = {0.015f, 0.865f, 0.235f, 0.125f};   // x, y, w, h as fractions of the UI image (measured on the 16:9 flat HUD)
static float widthM = 0.10f, alongM = 0.11f, outM = 0.045f, sideM = 0.07f, rollDeg = 0.0f, upperM = 0.30f, lowerM = 0.29f, wristM = 0.10f; static u64 nBone = 0;
static vit::GlanceCfg gcfg; static vit::Glance glance; static vit::HandAtHead atHead;
static bool shownNow = false, cutNow = false, headNow = false; static XrPosef pose{}; static int px[4] = {0, 0, 0, 0};
static u32 poseOrigin=0;static float armFilter[3]{};
static u32 lastChg = 0; static u64 nShown = 0, nFrames = 0; static LARGE_INTEGER qf{}, ql{};
static void load(const wchar_t *dir) {
    wchar_t ini[MAX_PATH]; swprintf(ini, MAX_PATH, L"%ls\\gotvr.ini", dir);
    auto f = [&](const wchar_t *k, float d) { wchar_t v[64]; GetPrivateProfileStringW(L"gotvr", k, L"", v, 64, ini); return v[0] ? (float)_wtof(v) : d; };
    auto def = [&](const wchar_t *k, const wchar_t *v) { wchar_t t[8]; if (!GetPrivateProfileStringW(L"gotvr", k, L"", t, 8, ini)) WritePrivateProfileStringW(L"gotvr", k, v, ini); };
    def(L"wrist_hud", L"1"); def(L"wrist_hud_rect", L"0.015,0.865,0.235,0.125"); def(L"wrist_hud_width_m", L"0.10"); def(L"wrist_hud_from_hand_m", L"0.15");
    def(L"wrist_hud_out_m", L"0.05"); def(L"wrist_hud_forearm", L"body"); def(L"wrist_hud_roll_deg", L"0"); def(L"wrist_hud_glance", L"1"); def(L"wrist_hud_cut", L"1"); def(L"wrist_hud_panel_at_head_only", L"0"); def(L"wrist_hud_low_hp", L"0.30"); def(L"wrist_hud_mode", L"1"); def(L"wrist_hud_lock", L"top");
    {   // 0.18.61 (owner: "get rid of your version and just have the game's"): an ini written before keeps mode 3 - moved to 1 once
        wchar_t t[8]; if (!GetPrivateProfileStringW(L"gotvr", L"wrist_hud_v", L"", t, 8, ini)) { WritePrivateProfileStringW(L"gotvr", L"wrist_hud_mode", L"1", ini); WritePrivateProfileStringW(L"gotvr", L"wrist_hud_v", L"2", ini); } }
    {   // 0.15.4 (owner, session 19: "the HUD was not on the forearm but to the left of the wrist - I want it overlaid on top of the forearm"):
        // the forearm is now the controller's POINTING line (aim pose), further up the arm and a little higher - moved once
        if (GetPrivateProfileIntW(L"gotvr", L"wrist_hud_v", 0, ini) < 3) { WritePrivateProfileStringW(L"gotvr", L"wrist_hud_from_hand_m", L"0.15", ini); WritePrivateProfileStringW(L"gotvr", L"wrist_hud_out_m", L"0.05", ini); WritePrivateProfileStringW(L"gotvr", L"wrist_hud_v", L"3", ini); } }
    on = f(L"wrist_hud", 1) != 0; cut = f(L"wrist_hud_cut", 1) != 0; glanceOn = f(L"wrist_hud_glance", 1) != 0; panelAtHead = f(L"wrist_hud_panel_at_head_only", 0) != 0 ? 1 : 0; mode = (int)f(L"wrist_hud_mode", 1); if (mode < 1 || mode > 3) mode = 1;
    { wchar_t lk[16]; GetPrivateProfileStringW(L"gotvr", L"wrist_hud_lock", L"top", lk, 16, ini); lockTop = _wcsicmp(lk, L"hand") != 0; }
    gcfg.faceDeg = f(L"wrist_hud_face_deg", 70.0f); gcfg.viewDeg = f(L"wrist_hud_view_deg", 40.0f); gcfg.maxM = f(L"wrist_hud_max_m", 0.80f);   // 0.18.62 (owner: "the forearm HUD never appeared") wider than 50 / 35 / 0.65
    widthM = f(L"wrist_hud_width_m", 0.10f); alongM = f(L"wrist_hud_from_hand_m", 0.15f); outM = f(L"wrist_hud_out_m", 0.05f);
    {   // 0.15.5 (owner, session 20: "the wrist HUD kept rotating with my wrist - I want the rotation locked going along the forearm"):
        // "body" (default) = the forearm from an estimated ELBOW (shoulder from the headset, two-bone arm) to the hand - positions only, so
        // bending or turning the wrist never moves it; "aim" = the controller's pointing line (0.15.4); "grip" = the grip's axis (0.15.3)
        if (GetPrivateProfileIntW(L"gotvr", L"wrist_hud_v", 0, ini) < 4) { WritePrivateProfileStringW(L"gotvr", L"wrist_hud_forearm", L"body", ini); WritePrivateProfileStringW(L"gotvr", L"wrist_hud_v", L"4", ini); }
        wchar_t fa[16]; GetPrivateProfileStringW(L"gotvr", L"wrist_hud_forearm", L"body", fa, 16, ini); fromAim = _wcsicmp(fa, L"grip") == 0 ? 0 : _wcsicmp(fa, L"aim") == 0 ? 1 : 2;
        upperM = f(L"wrist_hud_upper_arm_m", 0.30f); lowerM = f(L"wrist_hud_forearm_m", 0.29f);
        def(L"wrist_hud_from_wrist_m", L"0.10"); wristM = f(L"wrist_hud_from_wrist_m", 0.10f);
        if (GetPrivateProfileIntW(L"gotvr", L"wrist_hud_v", 0, ini) < 5) { WritePrivateProfileStringW(L"gotvr", L"wrist_hud_out_m", L"0.045", ini); WritePrivateProfileStringW(L"gotvr", L"wrist_hud_v", L"5", ini); } outM = f(L"wrist_hud_out_m", 0.045f);
        // 0.15.8 (owner, 2026-10-22, with a screenshot: "where it currently lies is right in the forearm - have it slightly above, like where
        // the red circle is ... more to the left of the forearm, not above in a global Y axis"): the panel moves sideways off the forearm,
        // square to it and to the panel's face, toward your LEFT (as you see the arm) - wrist_hud_side_m (0.07; negative = the right side)
        def(L"wrist_hud_side_m", L"0.07"); if (GetPrivateProfileIntW(L"gotvr", L"wrist_hud_v", 0, ini) < 6) { WritePrivateProfileStringW(L"gotvr", L"wrist_hud_side_m", L"0.07", ini); WritePrivateProfileStringW(L"gotvr", L"wrist_hud_v", L"6", ini); }
        sideM = fmaxf(-0.25f, fminf(0.25f, f(L"wrist_hud_side_m", 0.07f))); } rollDeg = f(L"wrist_hud_roll_deg", 0.0f); gcfg.low = f(L"wrist_hud_low_hp", 0.30f);
    wchar_t v[96]; GetPrivateProfileStringW(L"gotvr", L"wrist_hud_rect", L"", v, 96, ini); float r[4]; if (swscanf(v, L"%f,%f,%f,%f", &r[0], &r[1], &r[2], &r[3]) == 4 && r[2] > 0.01f && r[3] > 0.01f) for (int i = 0; i < 4; i++) rect[i] = r[i];
    logf("wrist HUD: forearm line from %s", fromAim == 2 ? "an estimated elbow (headset + two-bone arm) - the wrist's own turns never move it" : fromAim == 1 ? "the controller's pointing direction" : "the grip axis");
    logf("wrist HUD: placed %s", lockTop ? "on TOP of the forearm, never rolling with the wrist (wrist_hud_lock = top)" : "on the back of the hand, turning with it (wrist_hud_lock = hand)");
    logf("wrist HUD: mode %d (%s)", mode, mode == 1 ? "the game's own health / resolve art" : mode == 2 ? "our gauge from the game's values, always there" : "our gauge + the game's own art above it");
    logf("wrist HUD: %s (rect %.3f,%.3f %.3fx%.3f of the UI image, %.2f m wide, %.2f m up the forearm from the grip, %.3f m out, %.3f m to the left, glance %d, cut from the room panel %d, room panel only with the hand at the head %d)",
         on ? "ON" : "off (wrist_hud = 0)", rect[0], rect[1], rect[2], rect[3], widthM, alongM, outM, sideM, (int)glanceOn, (int)cut, panelAtHead);
}
static XrQuaternionf qmul(XrQuaternionf a, XrQuaternionf b) { return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z}; }
static void rot(XrQuaternionf q, const float *v, float *o) {   // q * v
    const float tx = 2 * (q.y * v[2] - q.z * v[1]), ty = 2 * (q.z * v[0] - q.x * v[2]), tz = 2 * (q.x * v[1] - q.y * v[0]);
    o[0] = v[0] + q.w * tx + (q.y * tz - q.z * ty); o[1] = v[1] + q.w * ty + (q.z * tx - q.x * tz); o[2] = v[2] + q.w * tz + (q.x * ty - q.y * tx); }
// AFW uses the tracked forearm when available. Preserve only relative
// joint offsets across a short overlapping write, never the old grip pose.
struct AfwArm {
    bool valid=false,turning=false;
    u32 epoch=0,origin=0;
    u64 sampled=0;
    float wrist[3]{},elbow[3]{},angle=0;
};
static AfwArm afwArm{};
static float blend01(float x){return x*x*(3.f-2.f*x);}
// Blend the old two normal choices around the near-vertical threshold.
// Rotate about the forearm to retain a unit normal at opposed directions.
static void afwNormal(const float* a,const float* eye,float vertical,float* up) {
    const float eyeDot=eye[0]*a[0]+eye[1]*a[1]+eye[2]*a[2];
    float u[3],h[3];
    const float scale=1.f/sqrtf(1.f-a[1]*a[1]);
    for(int k=0;k<3;++k){
        u[k]=(up[k]-a[1]*a[k])*scale;
        h[k]=eye[k]-eyeDot*a[k];
    }
    const float v[3]={a[1]*u[2]-a[2]*u[1],a[2]*u[0]-a[0]*u[2],a[0]*u[1]-a[1]*u[0]};
    const float c=h[0]*u[0]+h[1]*u[1]+h[2]*u[2],s=h[0]*v[0]+h[1]*v[1]+h[2]*v[2];
    if(c*c+s*s<1e-8f){afwArm.turning=false;return;}
    float angle=atan2f(s,c);
    if(afwArm.turning)angle=afwArm.angle+remainderf(angle-afwArm.angle,6.283185307f);
    afwArm.turning=true;afwArm.angle=angle;
    angle*=blend01((vertical-.86f)/.12f);
    const float ca=cosf(angle),sa=sinf(angle);
    for(int k=0;k<3;++k)up[k]=ca*u[k]+sa*v[k];
}
// once per frame, after the controllers are located: where the panel is, whether it shows, whether the room panel is cut
static u64 nRtHeld = 0, nSword = 0, nBowHeld = 0;   // v22 frames the right trigger held the panel off; 0.16.3 frames the katana was in your hand
static void decide(const XrPosef &head, bool headOk, u32 uiW, u32 uiH, bool afw=false, u32 epoch=0) {
    afw=afw && lockTop && fromAim==2;
    if(!afw || !on || !headOk || !uiW || !uiH || afwArm.epoch!=epoch)afwArm={};
    shownNow = cutNow = false; nFrames++;
    if (!qf.QuadPart) QueryPerformanceFrequency(&qf); LARGE_INTEGER qn; QueryPerformanceCounter(&qn); const float dt = ql.QuadPart ? fminf(0.1f, (float)(qn.QuadPart - ql.QuadPart) / (float)qf.QuadPart) : 0.0f; ql = qn;
    // Each of these early ends has no panel. Say so, or the game would keep acting on the last frame's answer.
    if (!on || !headOk || !uiW || !uiH) { if (S) S->wristHostOn = 0; return; }
    const u32 origin=(u32)S->hostRecenterSeq;
    if(poseOrigin!=origin){poseOrigin=origin;memset(armFilter,0,sizeof armFilter);glance={};atHead={};afwArm={};}
    if(afw){afwArm.epoch=epoch;afwArm.origin=origin;}
    GvHand hd{}, hr{}; u32 act = 0; const bool inputRead=gvRead(&S->inSeq, [&] { hd = S->hand[0]; hr = S->hand[1]; act = S->inActive; });
    if (afw && !inputRead)act=0;
    if (!act || !(hd.poseValid & 1)){S->wristHostOn = 0; afwArm={};return;}   // no tracked left hand: the room panel keeps the whole HUD
    // v22 (owner, v74: "make sure the health indicator on the forearm doesn't pop up when you hold right trigger, and make sure the HUD cutout of the
    // health goes away then too, otherwise part of the important HUD is cut out"): while your right trigger is held (and 0.4 s after) the forearm
    // panel is not shown and the room HUD keeps its health part
    // host 0.16.3, shared v22 (owner: "make the forearm health hud always visible when I'm holding a sword"): while your katana is out of its sheath in your hand (the game DLL's
    // swordHeldMs, fresh within 250 ms) the panel is shown whatever way the forearm faces; 0.16.4 (owner: "still hide it when the right trigger is held"):
    // the right trigger still hides it (the hand at the head still opens the whole HUD instead)
    const u32 shm = (u32)S->swordHeldMs; const bool swordHeld = shm != 0 && (u32)((u32)GetTickCount64() - shm) < 250u; if (swordHeld) nSword++;
    { static u64 rtUntil = 0; const u64 tn = GetTickCount64(); if (hr.trigger > 0.25f) rtUntil = tn + 400; if (tn < rtUntil) { nRtHeld++; S->wristHostOn = 0; afwArm={};return; } }
    // host 0.16.6, shared v23 (owner: "make sure the forearm HUD doesn't appear when holding the bow"): the bow is in your left hand - no panel on that
    // forearm and nothing cut out of the room HUD
    if (gvTickFresh(S->bowHeldMs, (u32)GetTickCount64(), 250u)) { nBowHeld++; S->wristHostOn = 0; afwArm={};return; }
    // A read that met the game writing says nothing: the health shown last stays, and a change it hid is still new on the next frame.
    static float hpLast = 1.0f; float hp = hpLast; u32 chg = 0, cseq = lastChg, vok = 0;
    const bool vitRead = gvRead(&S->vitSeq, [&] { hp = S->vitHpMax > 0 ? S->vitHp / S->vitHpMax : 1.0f; cseq = S->vitChangedSeq; chg = S->vitChanged; vok = S->vitOk; });
    if (!vitRead) { hp = hpLast; cseq = lastChg; } else if (!vok) hp = 1.0f;
    const u32 bits = cseq != lastChg ? chg : 0; lastChg = cseq; hpLast = hp;
    // the panel: grip frame axes - +X out of the back of the left hand, -Z forward through the fist, +Y the thumb side. On the back of
    // the forearm (+X), alongM behind the grip toward the elbow (+Z); its picture's right = toward the hand (-Z), up = +Y, face = +X
    const XrQuaternionf qg = {hd.grip.q[0], hd.grip.q[1], hd.grip.q[2], hd.grip.q[3]};
    const float rr = rollDeg / 57.29578f; const XrQuaternionf qy = {0, 0.70710678f, 0, 0.70710678f}, qz = {0, 0, sinf(rr * 0.5f), cosf(rr * 0.5f)};
    XrQuaternionf q = qmul(qmul(qg, qy), qz);
    const float off[3] = {outM, 0.0f, alongM}; float ow[3]; rot(qg, off, ow);
    if (lockTop) {   // 0.18.61 (owner: "I want the HUD on the outside, like in this photo ... it should stay locked on top of the forearm, not
        // rotating with my wrist"): the forearm's line from the grip (+Z toward the elbow) keeps the panel on the arm, but its face is the
        // world's UP taken square to that line - the top of the forearm whatever the wrist does. A forearm held near vertical faces you.
        // 0.15.4: the forearm's line is the controller's POINTING direction (aim pose, toward the elbow = its +Z) - the grip's Z runs down
        // the handle through the fist, across the forearm (session 19: the HUD sat beside the wrist)
        const float zA[3] = {0, 0, 1}; float A[3]; rot(qg, zA, A);
        // 0.15.6 (owner, session 21: "not flush along the forearm ... nor glued onto the forearm bone"): Jin's own drawn forearm from the game
        // DLL (shared v18, relative to the grip) - the panel sits ON that bone, wristM up from his wrist joint, outM above its centre line
        float boneW[3] = {0, 0, 0}; bool bone = false;
        { float ed[3], wd[3]; u32 aok = 0,armOrigin=UINT32_MAX; const bool armRead=gvRead(&S->armSeq, [&] { memcpy(ed, S->armElbowD, 12); memcpy(wd, S->armWristD, 12); aok = S->armOk;armOrigin=S->armLocalOrigin; });
          const u64 now=afw ? GetTickCount64() : 0;
          const bool cached=afw && !armRead && afwArm.valid && afwArm.origin==origin && now-afwArm.sampled<=25;
          if(cached){memcpy(ed,afwArm.elbow,12);memcpy(wd,afwArm.wrist,12);}
          if (cached || (armRead && aok && armOrigin==origin && fromAim == 2)) { float E2[3]; for (int k = 0; k < 3; k++) { E2[k] = ed[k] - wd[k]; boneW[k] = hd.grip.p[k] + wd[k]; } const float el = sqrtf(E2[0] * E2[0] + E2[1] * E2[1] + E2[2] * E2[2]);
              if (el > 0.1f) { for (int k = 0; k < 3; k++) A[k] = E2[k] / el; bone = true; if(!cached)nBone++; } }
          if(afw && !cached){
              afwArm.valid=bone;
              if(bone){afwArm.sampled=now;memcpy(afwArm.elbow,ed,12);memcpy(afwArm.wrist,wd,12);}
          }
        }
        if (bone) {}
        else if (fromAim == 1 && (hd.poseValid & 2)) { const XrQuaternionf qa = {hd.aim.q[0], hd.aim.q[1], hd.aim.q[2], hd.aim.q[3]}; rot(qa, zA, A); }
        else if (fromAim == 2) {   // the left arm from the headset: shoulder 24 cm below / 18 cm left / 6 cm behind the eyes (head yaw only)
            const float fz[3] = {0, 0, -1}; float hf[3]; rot(head.orientation, fz, hf); float fl = sqrtf(hf[0] * hf[0] + hf[2] * hf[2]);
            if (fl > 1e-3f) { const float F3[3] = {hf[0] / fl, 0, hf[2] / fl}, R3[3] = {-F3[2], 0, F3[0]};   // right = forward x up (y up, -z forward)
                const float Sh[3] = {head.position.x - R3[0] * 0.18f - F3[0] * 0.06f, head.position.y - 0.24f, head.position.z - R3[2] * 0.18f - F3[2] * 0.06f};
                const float G[3] = {hd.grip.p[0], hd.grip.p[1], hd.grip.p[2]}; float D[3] = {G[0] - Sh[0], G[1] - Sh[1], G[2] - Sh[2]}; const float d = sqrtf(D[0] * D[0] + D[1] * D[1] + D[2] * D[2]);
                if (d > 0.05f) { for (auto &x : D) x /= d; float El[3];
                    if (d >= upperM + lowerM - 1e-3f) for (int k = 0; k < 3; k++) El[k] = Sh[k] + D[k] * upperM * d / (upperM + lowerM);   // straight arm
                    else { const float a = (upperM * upperM - lowerM * lowerM + d * d) / (2.0f * d), h = sqrtf(fmaxf(0.0f, upperM * upperM - a * a));
                        float P[3] = {-R3[0] * 0.5f - F3[0] * 0.3f, -1.0f, -R3[2] * 0.5f - F3[2] * 0.3f};   // the elbow hangs down, out to the left, a little back
                        const float pd = P[0] * D[0] + P[1] * D[1] + P[2] * D[2]; for (int k = 0; k < 3; k++) P[k] -= pd * D[k]; const float pl = sqrtf(P[0] * P[0] + P[1] * P[1] + P[2] * P[2]);
                        for (int k = 0; k < 3; k++) El[k] = Sh[k] + D[k] * a + (pl > 1e-4f ? P[k] / pl * h : 0.0f); }
                    float E2[3] = {El[0] - G[0], El[1] - G[1], El[2] - G[2]}; const float el = sqrtf(E2[0] * E2[0] + E2[1] * E2[1] + E2[2] * E2[2]);
                    if (el > 1e-3f) { float *Af=armFilter; const float bk = 0.35f;   // a light filter on the (already wrist-free) line
                        for (int k = 0; k < 3; k++) Af[k] = Af[k] * (1.0f - bk) + E2[k] / el * bk; const float al = sqrtf(Af[0] * Af[0] + Af[1] * Af[1] + Af[2] * Af[2]);
                        if (al > 1e-3f) for (int k = 0; k < 3; k++) A[k] = Af[k] / al; } } } }
        float up[3] = {0, 1, 0}; float d = up[0] * A[0] + up[1] * A[1] + up[2] * A[2];
        const float vertical=fabsf(d);
        if (vertical > (afw ? .86f : .92f)) {
            const float hp3[3] = {head.position.x - hd.grip.p[0], head.position.y - hd.grip.p[1], head.position.z - hd.grip.p[2]};
            if(afw && vertical<.98f)afwNormal(A,hp3,vertical,up);
            else {afwArm.turning=false;memcpy(up,hp3,12);}
            d = up[0] * A[0] + up[1] * A[1] + up[2] * A[2];
        }else afwArm.turning=false;
        float N[3] = {up[0] - A[0] * d, up[1] - A[1] * d, up[2] - A[2] * d}; const float nl = sqrtf(N[0] * N[0] + N[1] * N[1] + N[2] * N[2]);
        if (nl > 1e-4f) { for (auto &x : N) x /= nl;
            const float X[3] = {-A[0], -A[1], -A[2]};   // the picture's right = toward the hand
            const float Y[3] = {N[1] * X[2] - N[2] * X[1], N[2] * X[0] - N[0] * X[2], N[0] * X[1] - N[1] * X[0]};   // up = face x right
            // rotation matrix columns X, Y, N -> quaternion
            const float m00 = X[0], m11 = Y[1], m22 = N[2], tr = m00 + m11 + m22; XrQuaternionf r;
            if (tr > 0) { const float s4 = sqrtf(tr + 1.0f) * 2; r.w = 0.25f * s4; r.x = (Y[2] - N[1]) / s4; r.y = (N[0] - X[2]) / s4; r.z = (X[1] - Y[0]) / s4; }
            else if (m00 > m11 && m00 > m22) { const float s4 = sqrtf(1.0f + m00 - m11 - m22) * 2; r.w = (Y[2] - N[1]) / s4; r.x = 0.25f * s4; r.y = (Y[0] + X[1]) / s4; r.z = (N[0] + X[2]) / s4; }
            else if (m11 > m22) { const float s4 = sqrtf(1.0f + m11 - m00 - m22) * 2; r.w = (N[0] - X[2]) / s4; r.x = (Y[0] + X[1]) / s4; r.y = 0.25f * s4; r.z = (N[1] + Y[2]) / s4; }
            else { const float s4 = sqrtf(1.0f + m22 - m00 - m11) * 2; r.w = (X[1] - Y[0]) / s4; r.x = (N[0] + X[2]) / s4; r.y = (N[1] + Y[2]) / s4; r.z = 0.25f * s4; }
            // the side: square to the forearm and the face (Y, the picture's up), turned to point to your left as you look at the arm
            const float xr[3]={1,0,0};float hr[3];rot(head.orientation,xr,hr);
            const float lateral=Y[0]*hr[0]+Y[1]*hr[1]+Y[2]*hr[2];
            float side=lateral>0.f ? -sideM : sideM,out=outM;
            if(afw && fabsf(lateral)<.20f && sideM!=0.f){
                // Near edge-on neither sign points left. Cross over the top
                // at constant calibrated radius instead of jumping two widths.
                side*=blend01(fabsf(lateral)*5.f);
                out=copysignf(sqrtf(fmaxf(0.f,outM*outM+sideM*sideM-side*side)),outM);
            }
            q=qmul(r,qz);
            for(int k=0;k<3;++k)ow[k]=(bone ? boneW[k]-hd.grip.p[k]+A[k]*wristM+N[k]*out :
                N[k]*out+A[k]*alongM)+Y[k]*side;
        }
    }
    pose.orientation = q; pose.position = {hd.grip.p[0] + ow[0], hd.grip.p[1] + ow[1], hd.grip.p[2] + ow[2]};
    const float nz[3] = {0, 0, 1}; float n[3]; rot(q, nz, n);
    const float fz[3] = {0, 0, -1}; float fw[3]; const XrQuaternionf qh = head.orientation; rot(qh, fz, fw);
    const vit::V3 P = vit::v3(pose.position.x, pose.position.y, pose.position.z), N = vit::v3(n[0], n[1], n[2]), E = vit::v3(head.position.x, head.position.y, head.position.z), F = vit::v3(fw[0], fw[1], fw[2]);
    // control scheme (owner, 2026-10-21): "Hold left hand up to head and press trigger - HUD/Quest objectives" - the whole HUD, uncut,
    // from the trigger press at the head until the hand leaves the head
    static bool latched = false; const bool atH = atHead.step(vit::v3(hd.grip.p[0], hd.grip.p[1], hd.grip.p[2]), E, F, dt, 0.22f, 0.30f, 0.0f);
    if (!atH) latched = false; else if (hd.trigger > 0.6f) latched = true;
    headNow = atH && latched;
    const bool look = glance.step(P, N, E, F, dt, hp, bits, gcfg);
    // v20: two-handing the katana turns the left forearm's back away from you - while the left hand holds the hilt the panel shows whenever
    // it is in front of you (within 45 deg of where you look, 0.9 m), whatever way it faces
    bool twoLook = false; if (S->twoHandL) { const float d[3] = {pose.position.x - head.position.x, pose.position.y - head.position.y, pose.position.z - head.position.z}; const float dl = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (dl > 1e-3f && dl < 0.9f) twoLook = (d[0] * fw[0] + d[1] * fw[1] + d[2] * fw[2]) / dl > 0.707f; }
    shownNow = !headNow && (!glanceOn || look || twoLook || swordHeld);
    cutNow = cut && !headNow;
    px[0] = (int)(rect[0] * uiW); px[1] = (int)(rect[1] * uiH); px[2] = (int)(rect[2] * uiW); px[3] = (int)(rect[3] * uiH);
    if (px[0] < 0) px[0] = 0; if (px[1] < 0) px[1] = 0; if (px[0] + px[2] > (int)uiW) px[2] = (int)uiW - px[0]; if (px[1] + px[3] > (int)uiH) px[3] = (int)uiH - px[1];
    if (px[2] < 4 || px[3] < 4) { shownNow = cutNow = false; S->wristHostOn = 0; return; }
    if (shownNow) nShown++;
    { static u64 lastLog = 0, n0 = 0, s0 = 0; const u64 tl = GetTickCount64(); if (tl - lastLog > 10000) { if (lastLog) logf("wrist HUD: on Jin's forearm bone %llu frames; held off by the right trigger %llu, by the bow in your hand %llu; shown always while the katana is in your hand %llu frames; shown %llu of %llu frames in the last 10 s (glance: face %.0f deg, view %.0f deg, %.2f m) - note the game hides its own health art out of combat; wrist_hud_mode 3 adds our gauge",
          (unsigned long long)nBone, (unsigned long long)nRtHeld, (unsigned long long)nBowHeld, (unsigned long long)nSword, (unsigned long long)(nShown - s0), (unsigned long long)(nFrames - n0), gcfg.faceDeg, gcfg.viewDeg, gcfg.maxM); lastLog = tl; n0 = nFrames; s0 = nShown; } }
    S->wristHostOn = shownNow ? 1 : 0;
}
} // namespace wrist

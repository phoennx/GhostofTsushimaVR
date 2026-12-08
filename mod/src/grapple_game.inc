// The grappling hook, game side (grapple.h decides when it is held and fired, from the controllers).
//  - aim: each tick the right controller's ray (room -> world, wmap) is cast once with the engine's own synchronous segment query, on the
//    tick thread right after one of the game's own (contact_native's hook calls afterWorldQuery); Jin and what he carries are left out.
//  - reticle: published every tick while held (GvShared::grapple) and drawn by the host's world spark overlay: a thin line from the hand
//    (event.normal carries the hand, in metres) to the hit, a little toward you so the surface's own depth does not hide it, with a small
//    light of constant angular size on it (power 1); nothing hit within grapple_range_m = the line alone, to its end (power 0.5).
//  - pull: the trigger fired at a hit pulls Jin toward it (a little off the surface, along its normal) at grapple_speed_mps while it is held,
//    until he is within 0.5 m, stops moving (0.3 s under 5 cm), runs out of time, leaves play, or the hook is put away.
//  - inertia (owner: "letting go of the hook mid-way, Jin drops straight down and loses his forward momentum"): let go of the trigger
//    (or the hook) mid-pull and Jin keeps his level velocity while he is in the air (mode 2), fading by grapple_carry_drag per second, for
//    3 s at most; the fall itself stays the game's. Arriving (or being blocked) still stops him there.
//  - obstacles: the pull and the momentum both stop as soon as the game holds Jin back (grapple::Progress: under 40 % of the step asked,
//    three ticks running) - pushing on made him tunnel into trees.
//  - fall guard (owner: "jumping off a cliff and using the grapple, I should take no fall damage"): from a pull until Jin has been off the
//    air (mode 2) for 1 s, the landing's hit is not given to the game (absorbFall, from the HandleHit hook: flags 0x41 alone, as every
//    logged fall, or a deadly fall, 0x400001 with -FLT_MAX) - a zeroed hit still played the game's hurt reaction.
//    grapple_pull_method 1 (default) sets his velocity (+0x1E0, the float3 projectiles fly by), 2 moves his position (+0x180) by each
//    tick's step. Both are experimental: the logs (GRAPPLE ...) say what the game did with them.
namespace grapple_game {
static std::atomic<int> want{0};                  // a ray to cast in this tick (tick thread only, atomic for the hook's early-out)
static float rayFrom[3], rayTo[3];                // world, game units
static bool queried = false, hitOk = false; static float hitP[3], hitN[3];
static int hitAge = 1000;                         // ticks since the last answered query
static u64 seenFire = 0, nQueries = 0, nHits = 0, nFailed = 0, nNoQuery = 0, nLenient = 0;
static bool shown = false;
struct Pull { bool on = false; float target[3]{}, windowP[3]{}; u64 at = 0, windowAt = 0, logAt = 0; float limitS = 0; };
static Pull pull;
static std::atomic<bool> fallGuard{false}; static u64 guardGroundAt = 0, guardPullEnd = 0;
static bool absorbFall(float damage, bool deadly) {
    if (!fallGuard.load()) return false;
    if (deadly) logf("GRAPPLE: a deadly fall absorbed (the hook was used in this fall)");
    else logf("GRAPPLE: fall damage %.1f absorbed (the hook was used in this fall) - the hit not given to the game", -damage);
    return true;
}
static bool filter(void *context, const void *candidate) {   // solid world and other actors; never Jin or what he carries
    const uintptr_t hero = (uintptr_t)context, collider = (uintptr_t)candidate; uintptr_t shape = 0, binding = 0, actor = 0, parent = 0; uint32_t flags = 0;
    if (!contact_native::cutRead(collider, &shape, sizeof shape) || !shape) return false;
    if (contact_native::cutRead(collider + 0x10, &binding, sizeof binding) && binding && contact_native::cutRead(binding + 0x10, &actor, sizeof actor) && actor) {
        if (actor == hero) return false;
        if (contact_native::cutRead(actor + 0x38, &parent, sizeof parent) && parent == hero) return false; }
    return contact_native::cutRead(shape + 0x68, &flags, sizeof flags) && (flags & 0xa) != 0;
}
static void afterWorldQuery(u8 *manager) {
    if (!want.load(std::memory_order_relaxed) || contact_native::acquiring || !contact_native::original || manager != g_base + GV_RVA(0x1eddcc0)
        || GetCurrentThreadId() != t_tick.load(std::memory_order_relaxed)) return;
    want = 0;
    segment_query::Ray ray{}; memcpy(ray.from, rayFrom, 12); memcpy(ray.to, rayTo, 12);
    static thread_local segment_query::Scratch scratch; segment_query::Hit hit;
    contact_native::acquiring = true;
    const auto st = segment_query::closest((segment_query::Function)contact_native::original, manager, &ray, 1, {filter, (void *)fp::heroPtr()}, scratch, &hit);
    contact_native::acquiring = false;
    nQueries++;
    if (st == segment_query::Status::Ok) { queried = true; hitOk = hit.touching; if (hitOk) { memcpy(hitP, hit.point, 12); memcpy(hitN, hit.normal, 12); nHits++; } return; }
    // The strict check is the contact solver's (one unit-normal hit, nothing linked). A refused answer still carries this ray's nearest
    // hit for aiming: its point and fraction when sane, the normal made unit (or back along the ray). Otherwise the last hit is kept.
    nFailed++; const segment_query::NativeHit *p = scratch.heads[0];
    if (st != segment_query::Status::InvalidResult || !segment_query::owns(p, scratch) || !segment_query::finite3(p->point) || !std::isfinite(p->fraction) || p->fraction < 0 || p->fraction > 1) return;
    float n[3] = {p->normal[0], p->normal[1], p->normal[2]}; const float l = segment_query::finite3(n) ? sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) : 0.0f;
    for (int k = 0; k < 3; k++) n[k] = l > 0.1f ? n[k] / l : rayFrom[k] - rayTo[k];
    if (l <= 0.1f) { const float m = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); if (!(m > 0)) return; for (float &v : n) v /= m; }
    queried = true; hitOk = true; memcpy(hitP, p->point, 12); memcpy(hitN, n, 12); nHits++; nLenient++;
}
static void hide() { if (shown && S) { gvPublishGrapple(S, world_spark_event::Event{}); shown = false; } }
struct Carry { bool on = false; float v[2]{}; u64 at = 0; };
static Carry carry;
static grapple::Progress prog; static float progP[3], progExp = 0;   // where Jin was last tick, the step our velocity asked for (game units)
static float stepS() { const float dt = *(const float *)(g_base + GV_RVA(0x1489DF8)); return dt > 0 && dt < 0.1f ? dt : 0.0f; }
static bool held_back(const float *P, bool level, float U) {   // this tick's step against the last one asked; records this tick
    float m = 0; for (int k = 0; k < (level ? 2 : 3); k++) m += (P[k] - progP[k]) * (P[k] - progP[k]);
    m = sqrtf(m); const float asked = progExp; memcpy(progP, P, 12);
    const bool stop = prog.step(m, asked, 0.01f * U);
    if (stop) logf("GRAPPLE: held back - moved %.1f cm of the %.1f cm asked, three ticks running", 100.0f * m / U, 100.0f * asked / U);
    return stop;
}
static void stop(u8 *hero, const char *why, bool keep = false) {
    if (!pull.on) return; pull.on = false;
    if (vrin::grapMethod == 1 && hero && readable(hero + 0x1E0, 12)) {
        float *v = (float *)(hero + 0x1E0);
        if (keep) { carry.on = true; carry.v[0] = v[0]; carry.v[1] = v[1]; carry.at = GetTickCount64(); prog = {}; progExp = 0; memcpy(progP, hero + 0x180, 12); }   // let go mid-way: the momentum carries on
        else memset(v, 0, 12); }   // arrived / blocked: still there; the game's gravity takes over
    logf("GRAPPLE: pull ended - %s (%.1f s)", why, (GetTickCount64() - pull.at) * 0.001f);
}
// Before each simulated (not frozen) game tick.
static void tick() {
    u8 *hero = fp::heroPtr(); const u64 now = GetTickCount64(); const float U = g_nativeUnitsPerM;
    const bool held = vrin::grapHeld.load() != 0, play = vrin::thrAllowed.load() != 0;
    if (queried) { queried = false; hitAge = 0; } else if (hitAge < 1000) hitAge++;
    const bool aimed = held && hitOk && hitAge <= 3;
    float dir[3] = {0, 0, 0}; bool dirOk = false;
    if (held && hero) {   // this tick's ray
        const float fl[3] = {vrin::grapFrom[0].load(), vrin::grapFrom[1].load(), vrin::grapFrom[2].load()}, dl[3] = {vrin::grapDir[0].load(), vrin::grapDir[1].load(), vrin::grapDir[2].load()};
        float fw[3];
        if (wmap::toWorld(fl, fw) && wmap::dirToWorld(dl, dir)) { dirOk = true;
            for (int k = 0; k < 3; k++) { rayFrom[k] = fw[k]; rayTo[k] = fw[k] + dir[k] * vrin::grapRangeM * U; }
            if (want.exchange(1)) nNoQuery++; }   // still set: the last tick had no world query to ride on
    } else want = 0;
    if (dirOk && S && g_cfg.unitsPerM > 0) {   // the line and the reticle, the end pulled toward you so the surface's own depth does not hide it
        const float *end = aimed ? hitP : rayTo;
        const float d = sqrtf((end[0] - rayFrom[0]) * (end[0] - rayFrom[0]) + (end[1] - rayFrom[1]) * (end[1] - rayFrom[1]) + (end[2] - rayFrom[2]) * (end[2] - rayFrom[2]));
        const float back = 0.05f * U + 0.03f * d; static u64 serial = 0;
        world_spark_event::Event e{}; e.units = g_cfg.unitsPerM; e.power = aimed ? 1.0f : 0.5f; e.id = ++serial; e.issuedMs = now;
        e.epoch = g_renderEpoch.load(); e.localOrigin = g_consumedLocalOrigin.load(std::memory_order_acquire);
        for (int k = 0; k < 3; k++) { e.point[k] = (end[k] - dir[k] * back) / e.units; e.normal[k] = rayFrom[k] / e.units; }
        gvPublishGrapple(S, e); shown = true;
    } else hide();
    if (held) { static u64 told = 0; if (now - told > 1000) { told = now;
        logf("GRAPPLE/s: %s | queries %llu, hits %llu, refused by the strict check %llu (of them read anyway %llu), ticks without a world query %llu", aimed ? "aimed at a surface" : dirOk ? "nothing within reach" : "no room-to-world map yet",
             (unsigned long long)nQueries, (unsigned long long)nHits, (unsigned long long)nFailed, (unsigned long long)nLenient, (unsigned long long)nNoQuery);
        if (aimed) logf("   GRAPPLE aim: hit %.1f m away, normal %.2f %.2f %.2f", sqrtf((hitP[0] - rayFrom[0]) * (hitP[0] - rayFrom[0]) + (hitP[1] - rayFrom[1]) * (hitP[1] - rayFrom[1]) + (hitP[2] - rayFrom[2]) * (hitP[2] - rayFrom[2])) / U, hitN[0], hitN[1], hitN[2]); } }
    const u64 fs = vrin::grapFireSeq.load();
    if (fs != seenFire) { seenFire = fs;
        if (aimed && play && hero && readable(hero + 0x150, 0x100)) {
            const float *M = (const float *)(hero + 0x150); float dist = 0;
            for (int k = 0; k < 3; k++) { pull.target[k] = hitP[k] + hitN[k] * 0.3f * U; pull.windowP[k] = M[12 + k]; dist += (pull.target[k] - M[12 + k]) * (pull.target[k] - M[12 + k]); }
            dist = sqrtf(dist) / U; pull.on = true; carry.on = false; prog = {}; progExp = 0; memcpy(progP, M + 12, 12); fallGuard = true; guardGroundAt = guardPullEnd = 0; pull.at = pull.windowAt = now; pull.logAt = 0; pull.limitS = dist / vrin::grapSpeed + 1.0f;
            logf("GRAPPLE: fired - pulling Jin %.1f m toward %.0f %.0f %.0f (method %d: %s, %.0f m/s; mode %d)", dist, pull.target[0], pull.target[1], pull.target[2], vrin::grapMethod,
                 vrin::grapMethod == 1 ? "velocity" : "position", vrin::grapSpeed, g_jinMode.load());
        } else logf("GRAPPLE: fired at nothing (%s)", !held ? "not held" : !aimed ? "no surface within reach" : "not in play");
    }
    if (fallGuard.load() && !pull.on) {   // the guard ends 1 s after Jin is out of the air (15 s at most after the pull)
        if (!guardPullEnd) guardPullEnd = now;
        if (g_jinMode.load() == 2) guardGroundAt = 0; else if (!guardGroundAt) guardGroundAt = now;
        if ((guardGroundAt && now - guardGroundAt > 1000) || now - guardPullEnd > 15000) fallGuard = false; }
    if (carry.on) {   // the momentum of a pull let go mid-way, level only, while Jin is in the air
        const float t = (now - carry.at) * 0.001f;
        if (pull.on || !play || !hero || !readable(hero + 0x1E0, 12) || t > 3.0f || (t > 0.1f && g_jinMode.load() != 2)) carry.on = false;
        else if (held_back((const float *)(hero + 0x180), true, U)) { carry.on = false; float *v = (float *)(hero + 0x1E0); v[0] = v[1] = 0; logf("GRAPPLE: momentum stopped - something on the way"); }
        else { const float k = expf(-vrin::grapCarryDrag * t); float *v = (float *)(hero + 0x1E0); v[0] = carry.v[0] * k; v[1] = carry.v[1] * k;
            progExp = sqrtf(v[0] * v[0] + v[1] * v[1]) * stepS(); } }
    if (!pull.on) return;
    if (!held) { stop(hero, "the hook was put away", true); return; }
    if (!vrin::grapTrig.load()) { stop(hero, "the trigger was let go", true); return; }
    if (!play || !hero || !readable(hero + 0x150, 0x100)) { stop(hero, "Jin is not in play"); return; }
    float *M = (float *)(hero + 0x150); float to[3], left = 0;
    for (int k = 0; k < 3; k++) { to[k] = pull.target[k] - M[12 + k]; left += to[k] * to[k]; }
    left = sqrtf(left); if (!std::isfinite(left)) { stop(hero, "no position"); return; }
    float moved = 0; for (int k = 0; k < 3; k++) moved += (M[12 + k] - pull.windowP[k]) * (M[12 + k] - pull.windowP[k]);
    moved = sqrtf(moved) / U;
    if (const char *why = grapple::pullEnd(left / U, 0.5f, (now - pull.at) * 0.001f, pull.limitS, moved, (now - pull.windowAt) * 0.001f)) { stop(hero, why); return; }
    if (now - pull.windowAt >= 300) { pull.windowAt = now; memcpy(pull.windowP, M + 12, 12); }
    for (float &v : to) v /= left;
    const float *vel = (const float *)(hero + 0x1E0);
    if (now - pull.logAt >= 100) { pull.logAt = now;
        logf("   GRAPPLE pull: %.2f m to go, Jin at %.0f %.0f %.0f, mode %d, velocity +0x1E0 %.0f %.0f %.0f, +0x220 %.0f %.0f %.0f", left / U, M[12], M[13], M[14], g_jinMode.load(),
             vel[0], vel[1], vel[2], ((const float *)(hero + 0x220))[0], ((const float *)(hero + 0x220))[1], ((const float *)(hero + 0x220))[2]); }
    if (vrin::grapMethod == 1) {
        if (now - pull.at <= 150) { prog = {}; memcpy(progP, M + 12, 12); }   // its first ticks: leaving the ground
        else if (held_back(M + 12, false, U)) { stop(hero, "something on the way"); return; }
        float *v = (float *)(hero + 0x1E0); for (int k = 0; k < 3; k++) v[k] = to[k] * vrin::grapSpeed * U; progExp = vrin::grapSpeed * U * stepS(); }
    else { const float dt = *(const float *)(g_base + GV_RVA(0x1489DF8)); const float step = fminf(left, vrin::grapSpeed * U * (dt > 0 && dt < 0.1f ? dt : 0.0f));
        for (int k = 0; k < 3; k++) M[12 + k] += to[k] * step; }
}
} // namespace grapple_game

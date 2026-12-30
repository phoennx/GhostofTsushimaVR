// The optional display overlays (hud_katana_v2 / hud_ranged_v2 / hud_sight_v2): settings,
// the shared tail's layout, placement, drop marks, layer order and painting.
// g++ -std=c++17 -static -I mod/src tools/review_display.cpp -o build/review_display
#include "gotvr_shared.h"
#include "afw_hud.h"
#include "vr_display_v2.h"
#include "bow.h"
#include <cstdio>
#include <vector>
using namespace display_v2;
static int failures = 0;
static void check(bool ok, const char *what) { if (!ok) { failures++; printf("FAIL: %s\n", what); } }
static bool near3(const float a[3], const float b[3], float e) { return distance(a, b) < e; }

static_assert(GV_VERSION == 56u && sizeof(GvShared) == 17784, "the overlays must not move the shared block");
static_assert(offsetof(GvSharedBlock, base) == 0 && offsetof(GvSharedBlock, display) == 17784, "the tail follows the whole block");

static void settings() {
    const Settings none = readSettings([](const wchar_t *, int fallback) { return fallback; });
    check(!none.katana && !none.ranged && !none.sight && !none.drop && !none.any(), "absent keys: every overlay is off");
    check(none.sightSize == 100 && none.sightOpacity == 90 && none.rangedDelayMs == 250 && none.rangedOpacity == 80, "absent keys: the documented defaults");
    struct Key { const wchar_t *name; int value; };
    const auto from = [](std::vector<Key> keys) {
        return readSettings([keys](const wchar_t *name, int fallback) { for (auto &k : keys) if (!wcscmp(k.name, name)) return k.value; return fallback; }); };
    const Settings low = from({{L"hud_katana_v2", -1}, {L"hud_sight_size", 10}, {L"hud_sight_opacity", 0}, {L"hud_ranged_delay_ms", -5}, {L"hud_ranged_opacity", 3}});
    check(!low.katana && low.sightSize == 50 && low.sightOpacity == 15 && low.rangedDelayMs == 0 && low.rangedOpacity == 10, "values under the range are raised to it");
    const Settings high = from({{L"hud_katana_v2", 1}, {L"hud_ranged_v2", 1}, {L"hud_sight_v2", 1}, {L"hud_sight_drop", 1}, {L"hud_sight_size", 999},
                                {L"hud_sight_opacity", 101}, {L"hud_ranged_delay_ms", 5000}, {L"hud_ranged_opacity", 500}});
    check(high.katana && high.ranged && high.sight && high.drop && high.any(), "each overlay has its own key");
    check(high.sightSize == 200 && high.sightOpacity == 100 && high.rangedDelayMs == 2000 && high.rangedOpacity == 100, "values over the range are lowered to it");
    check(!from({{L"hud_sight_drop", 1}}).any(), "drop marks alone turn nothing on");
}
static void sharedTail() {
    GvDisplayTail t{};
    check(!gvDisplayReady(nullptr) && !gvDisplayReady(&t), "no header (every overlay off, or an older game DLL): refused");
    t.version = GV_DISPLAY_VERSION; t.bytes = sizeof t; check(!gvDisplayReady(&t), "a header that is not finished: refused");
    t.magic = GV_DISPLAY_MAGIC; check(gvDisplayReady(&t), "the matching header: accepted");
    t.version++; check(!gvDisplayReady(&t), "another version: refused"); t.version--;
    t.bytes -= 4; check(!gvDisplayReady(&t), "another size: refused");
    t.image[3].fence = 9; bool copied = false;
    check(gvRead(&t.image[3].seq, [&] { copied = t.image[3].fence == 9; }) && copied, "a finished record is read");
    gvWriteBegin(&t.image[3].seq); check(!gvRead(&t.image[3].seq, [] {}), "a record being written is not used"); gvWriteEnd(&t.image[3].seq);
}
static void blade() {
    const float guard[3] = {0, 1.2f, -.5f}, tip[3] = {.7f, 1.2f, -.5f}, eye[3] = {.2f, 1.6f, 0}, right[3] = {1, 0, 0};
    const float ex[3] = {1, 0, 0}, ey[3] = {0, 1, 0}, ez[3] = {0, 0, 1}; float x[3], y[3], z[3];
    const Quad q = bladeQuad(guard, tip, eye, 8, 1); rotate(q.q, ex, x); rotate(q.q, ey, y); rotate(q.q, ez, z);
    check(q.ok && std::fabs(q.width - .30f) < 1e-4f && std::fabs(q.height - .30f / 8) < 1e-4f, "a katana carries the full-size strip");
    check(near3(x, right, 1e-3f) && y[1] > .5f, "it reads along the blade, upright");
    float toEye[3]; sub(eye, q.center, toEye); check(dot(toEye, z) > 0 && std::fabs(dot(z, x)) < 1e-3f, "it faces the eye and lies along the steel");
    check(std::fabs(q.center[0] - (kBladeStart + .15f)) < 1e-3f, "it starts just above the guard");
    const Quad back = bladeQuad(tip, guard, eye, 8, bladeSide(tip, guard, right, 1)); rotate(back.q, ex, x);
    check(back.ok && near3(x, right, 1e-3f), "a blade pointing left still reads left to right");
    const float up[3] = {.05f, 1.9f, -.5f}, other[3] = {-.05f, 1.9f, -.5f};
    check(bladeSide(guard, up, right, 1) == 1 && bladeSide(guard, other, right, 1) == 1 && bladeSide(guard, up, right, -1) == -1, "an upright blade keeps its reading direction");
    const float at[3] = {1.6f, 1.2f, -.5f}, far3[3] = {0, 1.2f, 4}, stub[3] = {.2f, 1.2f, -.5f}, half[3] = {.35f, 1.2f, -.5f}, bad[3] = {NAN, 0, 0};
    check(!bladeQuad(guard, tip, at, 8, 1).ok, "looking down the blade: hidden");
    check(!bladeQuad(guard, tip, far3, 8, 1).ok && !bladeQuad(guard, stub, eye, 8, 1).ok && !bladeQuad(guard, bad, eye, 8, 1).ok, "too far, too short or not a number: hidden");
    check(std::fabs(bladeQuad(guard, half, eye, 8, 1).width - .25f) < 1e-4f, "a short blade gets a shorter strip");
    const float moved[3] = {.71f, 1.2f, -.5f};
    check(sameBlade(guard, tip, guard, tip) && !sameBlade(guard, tip, guard, moved), "alternate-eye images a centimetre apart get one strip per eye");
}
static void ammo() {
    Dwell d; check(!d.step(true, .2f, .25f) && d.step(true, .1f, .25f), "shown after looking for the delay");
    check(d.step(false, .2f, .25f) && !d.step(false, .2f, .25f) && !d.step(true, .1f, .25f), "a glance away does not hide it, looking away does, and the delay starts again");
    Dwell now; check(now.step(true, 0, 0), "delay 0: at once");
    const float eye[3] = {0, 1.6f, 0}, level[4] = {0, 0, 0, 1}, ahead[3] = {0, 1.6f, -.6f}, aside[3] = {.5f, 1.6f, -.5f}, behind[3] = {0, 1.6f, .6f}, away[3] = {0, 1.6f, -3};
    check(lookingAt(eye, level, ahead, 15, 1.5f) && !lookingAt(eye, level, aside, 15, 1.5f) && !lookingAt(eye, level, behind, 15, 1.5f) && !lookingAt(eye, level, away, 15, 1.5f), "only what you look at within reach");
    // As the game DLL publishes them: the throw arc's own kind 7, the reticle, the icon, the whole panel.
    GvShared::Wui e[4] = {}; int icon, panel;
    const auto set = [&](int i, uint32_t kind, int x, int y, int w, int h, float sw, float sh) { e[i].kind = kind; e[i].px[0] = x; e[i].px[1] = y; e[i].px[2] = w; e[i].px[3] = h; e[i].size[0] = sw; e[i].size[1] = sh; };
    set(0, 7, 100, 100, 300, 200, .0005f, .0003f); set(1, 4, 900, 900, 200, 200, 2, 2); set(2, 5, 1700, 1500, 100, 60, .1f, .06f); set(3, 7, 1500, 1400, 500, 300, .0005f, .0003f);
    check(ammoPanel(e, 4, icon, panel) && icon == 2 && panel == 3, "the panel that holds the ammo icon is used, not the throw arc's");
    check(!ammoPanel(e, 3, icon, panel) && !ammoPanel(e, 0, icon, panel), "no panel published: nothing");
    e[2].size[0] = 0; check(!ammoPanel(e, 4, icon, panel), "no ammo icon beside the bow: nothing");
    const float at[3] = {.1f, 1.4f, -.6f}; const Quad q = ammoQuad(at, .06f, .6f, eye); const float ey[3] = {0, 1, 0}; float y[3], down[3];
    rotate(q.q, ey, y); sub(at, q.center, down);
    check(q.ok && dot(down, y) > .5f * (.06f + q.height) && std::fabs(q.height - .6f * kAmmoWidth) < 1e-4f, "it hangs below the icon without covering it");
}
// The host reads the game's data through a read-only view: a read that writes (an interlocked one) would crash there, not here in writable memory.
static void readOnlyView() {
    HANDLE m = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(GvSharedBlock), nullptr);
    auto *game = m ? (GvSharedBlock *)MapViewOfFile(m, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(GvSharedBlock)) : nullptr;
    auto *host = m ? (GvSharedBlock *)MapViewOfFile(m, FILE_MAP_READ, 0, 0, sizeof(GvSharedBlock)) : nullptr;
    check(game && host, "two views of one block"); if (!game || !host) return;
    MEMORY_BASIC_INFORMATION info{}; check(VirtualQuery(host, &info, sizeof info) && info.Protect == PAGE_READONLY, "the host's view cannot be written");
    GvDisplayTail &t = game->display; t.version = GV_DISPLAY_VERSION; t.bytes = sizeof t; t.magic = GV_DISPLAY_MAGIC; check(gvDisplayReady(&host->display), "the header, read only");
    GvDisplayImage &to = t.image[15], &from = host->display.image[15]; GvDisplayImage v = {};
    gvWriteBegin(&to.seq); to.fence = 42; to.tip[2] = -.6f; check(!gvRead(&from.seq, [] {}), "a record being written is refused through the read-only view"); gvWriteEnd(&to.seq);
    check(gvRead(&from.seq, [&] { memcpy((void *)&v, (const void *)&from, sizeof v); }) && v.fence == 42 && v.tip[2] == -.6f, "and read once it is finished");
    gvWriteBegin(&t.status.seq); t.status.stance = 3; gvWriteEnd(&t.status.seq); int stance = -1;
    check(gvRead(&host->display.status.seq, [&] { stance = host->display.status.stance; }) && stance == 3, "the status too");
    UnmapViewOfFile(host); UnmapViewOfFile(game); CloseHandle(m); }
// The ammo panel is copied out of the HUD image, which a frame may only read while it holds it. In AFW a hidden room panel is read for its pieces alone.
static void ammoSource() {
    const int32_t whole[4] = {0, 0, 640, 480}, last[4] = {639, 479, 1, 1}, wide[4] = {1, 0, 640, 480}, tall[4] = {0, 1, 640, 480}, none[4] = {5, 5, 0, 9}, flat[4] = {5, 5, 9, 0}, left[4] = {-1, 0, 9, 9}, above[4] = {0, -1, 9, 9}, huge[4] = {INT32_MAX, 0, INT32_MAX, 9};
    check(rectInside(whole, 640, 480) && rectInside(last, 640, 480), "the whole image and its last pixel can be read");
    for (auto *r : {wide, tall, none, flat, left, above, huge}) check(!rectInside(r, 640, 480), "a rectangle that is empty or leaves the image is refused");
    check(!rectInside(whole, 0, 0), "no image: nothing");
    GvShared::Wui e[3] = {}; int icon, panel; e[0].kind = 8;   // the throw arc's dot is drawn, not copied
    e[1].kind = 5; e[1].size[0] = .1f; e[1].size[1] = .06f; e[2].kind = 7; e[2].size[0] = .0005f; e[2].size[1] = .0003f; const int32_t ip[4] = {200, 150, 40, 30}, pp[4] = {180, 140, 120, 80}; memcpy(e[1].px, ip, 16); memcpy(e[2].px, pp, 16);
    for (uint32_t flags : {uint32_t(GV_UI_HEAD | GV_UI_NOPANEL), uint32_t(GV_UI_WORLD | GV_UI_NOPANEL)}) {
        check(ammoPanel(e, 3, icon, panel) && afw_hud::hiddenRegion(flags, 640, 480, e, 3, nullptr).draw, "AFW with the room panel hidden: the pieces the ammo panel needs are reason enough to read the HUD image");
        check(!ammoPanel(e, 1, icon, panel) && !afw_hud::hiddenRegion(flags, 640, 480, e, 1, nullptr).draw, "without them the image is not read, and no ammo panel asks for it"); }
    check(afw_hud::hiddenRegion(GV_UI_WORLD, 640, 480, e, 1, nullptr).draw, "a room panel on show: always read"); }
static void sight() {
    check(std::fabs(dropSlope(25, 25, 1)) < 1e-7f && dropSlope(10, 25, 1) > 0 && dropSlope(80, 25, 1) < 0, "on the line at the sighted distance, above it before, below it after");
    check(dropSlope(40, 25, .5f) < dropSlope(40, 25, 1), "a weaker draw falls more");
    // The logged shots: raised .5 - .7 degrees for 49 m and 1.0 - 1.2 degrees for 80 m.
    const float deg49 = dropSlope(0, 49, 1) * 57.29578f, deg80 = dropSlope(0, 80, 1) * 57.29578f;
    check(deg49 > .5f && deg49 < .7f && deg80 > 1.f && deg80 < 1.2f, "the rise agrees with the logged shots");
    const float hand[3] = {-.2f, 1.4f, -.5f}, aim[3] = {0, 0, -2}, eye[3] = {.03f, 1.6f, 0}, zeroDir[3] = {0, 0, 0};
    const Sight plain = aimSight(hand, aim, eye, 25, 1, false), s = aimSight(hand, aim, eye, 25, 1, true), weak = aimSight(hand, aim, eye, 25, .5f, true);
    const float centre[3] = {-.2f, 1.4f, -25.5f};
    check(plain.ok && !plain.marks && near3(plain.center, centre, 1e-3f), "the ring is on the bow's line at the sighted distance, without marks unless asked");
    check(s.marks == 3 && weak.marks >= 1 && weak.mark[0].metres < s.mark[0].metres, "a weaker draw marks nearer distances");
    for (const Sight *v : {&s, &weak}) for (int i = 0; i < v->marks; i++) {
        const float power = v == &s ? 1.f : .5f, m = float(v->mark[i].metres); float arrow[3], drawn[3];
        for (int k = 0; k < 3; k++) { arrow[k] = hand[k] + (k == 2 ? -m : 0) + (k == 1 ? m * dropSlope(m, 25, power) : 0) - eye[k];
            drawn[k] = v->center[k] + v->x[k] * v->mark[i].x + v->y[k] * v->mark[i].y - eye[k]; }
        check(normalize(arrow) && normalize(drawn) && near3(arrow, drawn, 1e-3f), "a mark covers the place the arrow reaches, seen from the eye");
        check(v->mark[i].y < (i ? v->mark[i - 1].y : 0), "farther marks are lower"); }
    // bow_zero_by_draw: the arrow of a weak draw is sighted in nearer (bow.h zeroForDraw). The marks follow that arrow, the ring stays where bow_zero_m puts it.
    for (float draw : {.3f, .5f, .8f}) {
        const float power = draw, zero = bow::zeroForDraw(25, draw, true); const Sight byDraw = aimSight(hand, aim, eye, 25, power, true, zero), fixed = aimSight(hand, aim, eye, 25, power, true);
        check(byDraw.ok && byDraw.marks >= 1 && near3(byDraw.center, fixed.center, 1e-6f), "the ring does not move with the draw");
        for (int i = 0; i < byDraw.marks; i++) { const float m = float(byDraw.mark[i].metres); float arrow[3], drawn[3];
            for (int k = 0; k < 3; k++) { arrow[k] = hand[k] + (k == 2 ? -m : 0) + (k == 1 ? m * dropSlope(m, zero, power) : 0) - eye[k];
                drawn[k] = byDraw.center[k] + byDraw.x[k] * byDraw.mark[i].x + byDraw.y[k] * byDraw.mark[i].y - eye[k]; }
            check(normalize(arrow) && normalize(drawn) && near3(arrow, drawn, 1e-3f), "a mark covers the place that arrow reaches");
            for (int q = 0; q < fixed.marks; q++) if (fixed.mark[q].metres == byDraw.mark[i].metres) check(byDraw.mark[i].y < fixed.mark[q].y, "sighted in nearer, it is lower there"); } }
    { const Sight full = aimSight(hand, aim, eye, 25, 1, true, bow::zeroForDraw(25, 1, true)), off = aimSight(hand, aim, eye, 25, .5f, true, bow::zeroForDraw(25, .5f, false));
      check(full.marks == s.marks && off.marks == weak.marks, "a full draw, or the option off: as many marks as before");
      for (int i = 0; i < full.marks; i++) check(full.mark[i].y == s.mark[i].y, "a full draw: the same marks"); for (int i = 0; i < off.marks; i++) check(off.mark[i].y == weak.mark[i].y, "the option off: the same marks");
      const Sight odd = aimSight(hand, aim, eye, 25, .5f, true, NAN), none = aimSight(hand, aim, eye, 0, 1, true, 14); check(odd.marks == weak.marks && none.ok && !none.marks, "no such distance: bow_zero_m; the game's own distance: still no marks"); }
    check(aimSight(hand, aim, eye, 0, 1, true).ok && !aimSight(hand, aim, eye, 0, 1, true).marks, "the game's own distance (bow_zero_m 0): the ring only");
    check(!aimSight(hand, zeroDir, eye, 25, 1, true).ok && !aimSight(hand, aim, eye, -1, 1, true).ok, "no direction or no distance: nothing");
    const Quad q = sightQuad(s); const float ring[3] = {0, (.5f * kSightH - kRingY - .5f) * q.height / kSightH, 0}; float up[3], at[3]; rotate(q.q, ring, up);
    for (int k = 0; k < 3; k++) at[k] = q.center[k] + up[k];
    check(q.ok && near3(at, s.center, .03f), "the ring's pixels are on the ring's place");
    SightView v = sightView(s, 100); check(v.marks == s.marks && v.mark[0].y > 0, "marks are painted below the ring");
    check(v == sightView(s, 100) && !(v == sightView(s, 120)), "repainted only when something visible changes");
}
static void layers() {
    int scene = 0, hud = 1, wrist = 2, ours[2] = {3, 4}; const int *l[6] = {&scene, &hud, &wrist}; uint32_t n = 3;
    check(spareLayers(n, 6, 6) == 2 && spareLayers(5, 6, 6) == 0 && spareLayers(6, 6, 6) == 0 && spareLayers(3, 24, 6) == 2, "one layer stays free and the smaller limit counts");
    check(world_spark_event::placeBelowOverlays(l, n, 6, 1, (const int *)&ours[0]) && world_spark_event::placeBelowOverlays(l, n, 6, 2, (const int *)&ours[1]), "there was room");
    check(n == 5 && l[0] == &scene && l[1] == &ours[0] && l[2] == &ours[1] && l[3] == &hud && l[4] == &wrist, "above the scene, below every existing layer, nothing left out");
}
static void painting() {
    const auto premultiplied = [](const std::vector<uint32_t> &p, size_t n) { for (size_t i = 0; i < n; i++) { const uint32_t a = p[i] >> 24; if ((p[i] >> 16 & 255) > a || (p[i] >> 8 & 255) > a || (p[i] & 255) > a) return false; } return true; };
    const auto guarded = [](const std::vector<uint32_t> &p, size_t n) { for (size_t i = n; i < p.size(); i++) if (p[i] != 0xA5A5A5A5u) return false; return true; };
    const size_t bn = size_t(kBladeW) * kBladeH, sn = size_t(kSightW) * kSightH;
    std::vector<uint32_t> b(bn + 64, 0xA5A5A5A5u), s(sn + 64, 0xA5A5A5A5u); Canvas bc{b.data(), kBladeW, kBladeH}, sc{s.data(), kSightW, kSightH};
    BladeView v; check(v.empty(), "nothing known: nothing to show");
    setVitals(v, true, 50, 100, 2.5f, 5, .3f); check(v.vitals && !v.low && v.health == kHealthSteps / 2 && v.resolve == 10 && v.resolveMax == 5, "half health, two and a half resolve");
    BladeView low; setVitals(low, true, 1, 100, 0, 0, .3f); check(low.low && low.health >= 1 && !low.resolveMax, "low health; unknown resolve is left out");
    BladeView gone; setVitals(gone, false, 50, 100, 1, 5, .3f); check(gone.empty(), "no health from the game: no bar");
    setVitals(gone, true, NAN, 100, 1, 5, .3f); check(gone.empty(), "a health that is not a number: no bar");
    check(itemView(ItemSmoke, -1, -1).kind < 0 && itemView(ItemSmoke, 2, 0).kind < 0 && itemView(9, 2, 5).kind < 0, "an unknown count or a locked item is left out, never shown as 0");
    check(itemView(ItemKunai, 0, 5).count == 0 && itemView(ItemKunai, 300, 400).count == 99, "a known 0 is shown; the count stays two digits");
    for (int stance = -1; stance < 5; stance++) for (int kind = 0; kind < 6; kind++) {
        v.stance = stance; v.item[0] = itemView(kind, 88, 99); v.item[1] = itemView(5 - kind, 0, 5); paintBlade(bc, v);
        check(premultiplied(b, bn) && guarded(b, bn), "the blade's image is premultiplied and stays inside its bounds"); }
    check(!b[0] && !b[bn - 1] && b[size_t(21) * kBladeW + 70] >> 24 == 255, "clear corners, a solid health bar");
    const uint32_t full = b[size_t(21) * kBladeW + 100], rest = b[size_t(21) * kBladeW + 300];
    check((full >> 16 & 255) > 200 && (rest >> 16 & 255) < 100, "the bar ends where the health does");
    for (int size : {50, 100, 200}) for (int opacity : {15, 90, 100}) {
        SightView sv; sv.size = size; sv.marks = 3; for (int i = 0; i < 3; i++) { sv.mark[i].x = 70 * (i - 1); sv.mark[i].y = 100 + 140 * i; sv.mark[i].metres = 150; }
        paintSight(sc, sv, opacity); const uint32_t dot = s[size_t(kRingY) * kSightW + kRingX];
        check(premultiplied(s, sn) && guarded(s, sn), "the sight's image is premultiplied and stays inside its bounds");
        check(int(dot >> 24) == (255 * opacity + 50) / 100, "its opacity is the setting's"); }
    check(!s[0] && !s[sn - 1], "clear corners");
}
int main() {
    settings(); sharedTail(); readOnlyView(); blade(); ammo(); ammoSource(); sight(); layers(); painting(); check(selfTest(), "the header's own start-up test");
    if (!failures) puts("PASS optional display overlays: settings, shared tail, blade / ammo / sight placement, drop marks, layer order, painting");
    return failures ? 1 : 0;
}

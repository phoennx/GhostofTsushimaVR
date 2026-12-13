// 27 Nov 2026 - world_ui_pieces.h: one copy of every HUD pixel in the world, and the look-at canvas scale.
// g++ -std=c++17 -I mod/src tools/world_ui_pieces_test.cpp -o build/nt/world_ui_pieces_test
#include "world_ui_pieces.h"
#include <cstdio>
static int failures = 0;
static void check(bool ok, const char *what) { if (!ok) { failures++; printf("FAIL: %s\n", what); } }
using namespace world_ui_pieces;
int main() {
    // A 4096 x 4096 HUD image of the 1920 x 1080 canvas (the tester's): px = (x + 960) / 1920 * 4096, (540 - y) / 1080 * 4096.
    auto X = [](float x) { return (int)((x + 960.0f) / 1920.0f * 4096.0f); };
    auto Y = [](float y) { return (int)((540.0f - y) / 1080.0f * 4096.0f); };
    auto rc = [&](float x, float y, float w, float h) { return Rect{X(x), Y(y + h), X(x + w), Y(y)}; };   // canvas rect, y up
    const Rect ret = rc(-240, -240, 480, 480);     // world_ui_reticle_rect
    const Rect core = rc(-60, -75, 120, 135);       // the reticle's own picture

    // --- the bow (tester's video 27 Nov 23:09): the tracked objective's icon 40 px left / 35 px above the reticle ---
    { const Rect icon = rc(-40 - 40, 35 - 40, 80, 80); Rect out{};
      check(shares(icon, ret), "negative control: the icon's piece and the reticle's piece share HUD pixels (shown twice before)");
      check(!shrink(ret, core, icon, out), "an icon on the reticle itself cannot be kept apart from it - it stays in the reticle's piece"); }
    // an enemy's health bar 180 px above the middle: it keeps its place, the reticle's piece gives way
    { const Rect bar = rc(-120, 180 - 35, 240, 70); Rect out{};
      check(shares(bar, ret), "the bar's piece reaches into the reticle's piece");
      check(shrink(ret, core, bar, out), "the reticle's piece can give way to a bar that is not on the reticle");
      check(!shares(out, bar), "after it no HUD pixel belongs to both pieces");
      check(out.x0 <= core.x0 && out.y0 <= core.y0 && out.x1 >= core.x1 && out.y1 >= core.y1, "the reticle's own picture is still whole in its piece");
      check(out.x0 == ret.x0 && out.x1 == ret.x1 && out.y0 == bar.y1, "it lost only the strip above the bar's lower edge");
      float szW[2] = {2.0f, 2.0f}, sz[2], sh[2]; requad(ret, out, szW, sz, sh);
      check(std::fabs(sz[0] - 2.0f) < 1e-4f && sz[1] < 2.0f && sz[1] > 1.0f, "the smaller piece keeps its size per pixel");
      check(sh[0] == 0.0f && sh[1] < 0.0f, "its centre moves down by half of what it lost at the top (image y runs down, the quad's up is up)");
      // the canvas middle is still at the same place in the world: centre shift + (middle - new centre) = (middle - old centre)
      const float perPx = 2.0f / (float)(ret.y1 - ret.y0), midOld = ((ret.y0 + ret.y1) * 0.5f - Y(0)) * perPx, midNew = ((out.y0 + out.y1) * 0.5f - Y(0)) * perPx;
      check(std::fabs((sh[1] + midNew) - midOld) < 2.0f * perPx, "the middle of the HUD stays on the bow's line"); }
    // something far from the middle: nothing changes
    { const Rect far = rc(600, 300, 200, 100); Rect out{}; check(shrink(ret, core, far, out) && out.x0 == ret.x0 && out.y0 == ret.y0 && out.x1 == ret.x1 && out.y1 == ret.y1, "a piece that shares nothing leaves the reticle's piece as it is"); }
    // a wide marker (580 x 140, its text to the right) whose tail crosses the whole core row: it merges
    { const Rect mk = rc(-200 - 120, -70, 580, 140); Rect out{}; check(!shrink(ret, core, mk, out), "a marker whose piece crosses the reticle itself stays in the reticle's piece"); }

    // --- look-at mode (video 27 Nov 23:18): the middle piece 960 x 840 and the targets' markers ---
    const Rect look = rc(-480, -420, 960, 840); const int margin = (int)(20.0f / 1920.0f * 4096.0f);
    { const Rect mk = rc(-150 - 50, -90 - 50, 100, 100); Rect out{};
      check(resolve(mk, X(-150), Y(-90), look, margin, out) == Inside, "a look-at marker inside the middle piece is not drawn a second time"); }
    { const Rect mk = rc(700 - 120, 100 - 70, 580, 140); Rect out{};
      check(resolve(mk, X(700), Y(100), look, margin, out) == Keep, "a marker beside the middle piece is untouched"); }
    { const Rect mk = rc(520 - 120, 100 - 70, 580, 140); Rect out{};   // its point 40 px right of the piece, its left part inside
      check(resolve(mk, X(520), Y(100), look, margin, out) == Clipped, "a marker whose point is outside keeps its own piece");
      check(!shares(out, look) && holds(out, X(520), Y(100)), "... without the pixels the middle piece shows, and still with its own point"); }
    { const Rect mk = rc(470 - 50, 0 - 50, 100, 100); Rect out{};      // its point 10 px inside the edge
      check(resolve(mk, X(470), Y(0), look, margin, out) == Inside, "a marker on the edge of the middle piece counts as inside (it would be cut in two)"); }

    // --- the canvas scale: each marker against its own target ---
    { Fit fx, fy; const float F = 676.0f, Fy = 380.0f;   // a canvas that is wider than the eye's picture: sideways and up / down differ
      const float fwd[3] = {1, 0, 0}, lat[3] = {0, 1, 0}, up[3] = {0, 0, 1};
      for (int i = 0; i < 40; i++) { const float ty = -0.6f + 0.03f * (float)i, tz = 0.5f - 0.02f * (float)i; const float v[3] = {50.0f, 50.0f * ty, 50.0f * tz}; float a = 0, b = 0;
          check(tangents(v, fwd, lat, up, a, b), "a target ahead of the camera has tangents"); fx.add(F * a, a); fy.add(Fy * b, b); }
      check(fx.agreed() && std::fabs(fx.median() - F) < 1.0f, "sideways scale recovered when every marker is measured against its own target");
      check(fy.agreed() && std::fabs(fy.median() - Fy) < 1.0f, "up / down scale recovered apart from it");
      // the fault of e98cb39: four targets, every marker measured against ONE target's direction
      Fit bad; const float tOne = 0.53f; for (int i = 0; i < 40; i++) { const float tOwn = 0.20f + 0.15f * (float)(i % 4); bad.add(F * tOwn, tOne); }
      check(!bad.agreed(), "negative control: markers measured against another target's direction do not agree - that scale is not used");
      const float behind[3] = {-10, 1, 1}; float a = 0, b = 0; check(!tangents(behind, fwd, lat, up, a, b), "a target behind the camera gives no sample");
      Fit few; for (int i = 0; i < 8; i++) few.add(676.0f * 0.3f, 0.3f); check(!few.agreed(), "eight samples are not enough to believe a scale");
      Fit edge; for (int i = 0; i < 40; i++) edge.add(30.0f, 0.3f); check(edge.n == 0, "a marker at the middle of the canvas (under 60 px) gives no sample"); }
    {   // 29 Nov night: the look-at piece is cut round the target's own place on the canvas (owner: the button prompt was not world-locked)
        using world_ui_pieces::lookPiece;
        auto a = lookPiece(0, 0); check(a.shown && a.x == -700 && a.y == -270 && a.w == 1400 && a.h == 730, "marker at the middle: the same piece as before");
        check(std::fabs(a.offX) < 1e-6f && std::fabs(a.offY - 95.0f / 730.0f) < 1e-5f, "... pinned by the marker: the piece's middle 95 px above it");
        // the head turned: the game draws the marker 300 px right / 100 px up of the middle
        auto b = lookPiece(300, 100); check(b.shown && b.x == -400 && b.w == 1100 && b.y == -170 && b.h == 630, "marker 300 right / 100 up: the piece follows it and stops at the old region's edge");
        // the marker's own place inside the piece, as a fraction, puts it back on the target: middle + off must be the marker
        check(std::fabs((b.x + b.w * 0.5f) - b.offX * b.w - 300.0f) < 1e-3f && std::fabs((b.y + b.h * 0.5f) - b.offY * b.h - 100.0f) < 1e-3f, "... and the marker stays the pinned point");
        for (float mx = -600; mx <= 600; mx += 75) for (float my = -170; my <= 360; my += 53) { auto p = lookPiece(mx, my); if (!p.shown) continue;
            check(p.x >= -700 && p.x + p.w <= 700 && p.y >= -270 && p.y + p.h <= 460, "the piece never leaves the old region (subtitle strip, top strip, corners stay on the panel)");
            check(std::fabs((p.x + p.w * 0.5f) - p.offX * p.w - mx) < 1e-2f && std::fabs((p.y + p.h * 0.5f) - p.offY * p.h - my) < 1e-2f, "the marker is the pinned point wherever it is");
            check(mx - p.x >= 90 && p.x + p.w - mx >= 90 && my - p.y >= 90 && p.y + p.h - my >= 90, "the prompt's ring fits inside the piece"); }
        check(!lookPiece(950, 0).shown && !lookPiece(0, -530).shown, "a marker clamped at the canvas edge (target outside the picture): nothing is pinned");
        check(!lookPiece(650, 0).shown && !lookPiece(0, -200).shown && !lookPiece(0, 400).shown, "a marker whose ring would be cut at the region's edge: not drawn");
        check(lookPiece(600, 0).shown && lookPiece(-600, 360).shown && lookPiece(0, -180).shown, "... but drawn up to 90 px from it");
        check(!lookPiece(NAN, 0).shown, "no number, no piece"); }
    {
        using world_ui_pieces::LookChoice;
        LookChoice scan{};
        check(scan.pick() < 0, "no fresh markers: no stale steering");
        check(scoutAssist(.3f,false,false) && !scoutAssist(6.f,false,false) && scoutAssist(6.f,true,false)
              && !scoutAssist(6.f,true,true) && !scoutAssist(11.7f,true,false)
              && !scoutAssist(31.f,true,false) && !scoutAssist(60.6f,true,false),
              "a world label does not capture the camera when scouting another point");
        check(scoutFacing(179,0,-179,0) && !scoutFacing(0,0,11.7f,0) && !scoutFacing(0,0,0,11.7f)
              && !scoutFacing(0,0,NAN,0), "fresh gaze required in both axes, including across the yaw seam");
        scan.add(0, 2.3f, true, false); scan.add(1, 0.4f, false, false);
        check(scan.pick() == 1, "switch even between targets less than four degrees apart");
        scan = {}; scan.add(0, 10.0f, true, false); scan.add(1, 9.6f, false, false);
        check(scan.pick() == 0, "unconfirmed target retains lock across gaze jitter");
        scan = {}; scan.add(0, 31.0f, true, false);
        check(scan.pick() == 0, "keep November lock while inspecting the first point");
        scan = {}; scan.add(0, 6.0f, true, true);
        check(scan.pick() < 0, "after A, allow the camera to reveal other markers");
        scan = {}; scan.add(0, 2.0f, true, true); scan.add(1, 1.8f, false, false);
        check(scan.pick() == 1, "after A, no hysteresis keeps the prior point");
        scan = {}; scan.add(0, NAN, false, false); scan.add(1, 145.0f, false, false);
        check(scan.pick() < 0, "do not lock an unknown or behind-the-head point");
        scan.add(2, 0.5f, false, true);
        check(scan.pick() == 2, "a missed confirmation can be retried");
    }
    printf("world ui pieces: %d failures\n", failures);
    return failures ? 1 : 0;
}

// 27 Nov 2026 - one copy of every HUD pixel in the world, and the look-at piece's size.
//
// GoTVRHost copies each world piece's rectangle out of the same HUD image. Two pieces whose rectangles share pixels
// show those pixels twice:
//  - the bow: the tracked objective's icon (its own 80 x 80 piece, drawn at the objective) and the aim reticle (its
//    108 x 125 piece, drawn on the bow's line) when the player aims at the objective - "the reticle is doubled"
//    (tester's video of 27 Nov 23:09: one copy has the whole X, the other the X cut at the icon piece's edge);
//  - look-at mode: the middle-of-the-HUD piece and one marker piece per target (video of 27 Nov 23:18, four targets).
// The rule: while a reticle piece is out, a game element whose rectangle shares pixels with it is either
//  - INSIDE: its own point lies in the reticle's rectangle - it is not drawn on its own (it is in the reticle's piece
//    already, as on a monitor); its rectangle is still cut out of the HUD panel, or
//  - CLIPPED: its own point lies outside - its rectangle loses the shared part and keeps the largest part that still
//    holds its own point.
// Pure (no game, no D3D): tools/world_ui_pieces_test.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace world_ui_pieces {
// The world prompt may stay attached to a visible point. The camera must
// always be free to leave it, including BEFORE the first confirmation.
// A records an attempt only. The game decides whether it advanced.
inline bool scoutAssist(float degrees, bool continuing, bool pressed) {
    return degrees>=0.f && degrees <= (pressed ? 2.5f : continuing ? 7.5f : 5.f);
}
inline bool scoutFacing(float yaw, float pitch, float targetYaw, float targetPitch) {
    constexpr float rad=0.01745329252f;
    if(!std::isfinite(yaw+pitch+targetYaw+targetPitch))return false;
    // Independently reject a stale assisted direction in the input poll.
    // The game camera and eye are slightly apart even on the same frame.
    return std::sin(rad*pitch)*std::sin(rad*targetPitch)+
           std::cos(rad*pitch)*std::cos(rad*targetPitch)*std::cos(rad*(yaw-targetYaw)) >= .98480775f; // 10 deg
}
inline float scoutAxis(float error, bool assisting) {
    if(!std::isfinite(error) || std::fabs(error)<(assisting?.8f:1.5f))return 0.f;
    // Small head turns must cross the game's radial stick dead zone too.
    return std::copysign(std::min(.85f,std::max(.27f,std::fabs(error)/15.f)),error);
}
struct LookChoice {
    int nearest = -1, current = -1;
    float nearestDeg = 181.0f, currentDeg = 181.0f;
    void add(int index, float deg, bool selected, bool pressed) {
        if (!(deg >= 0.0f && deg <= 180.0f) || (pressed && deg > 5.0f)) return;
        if (selected && !pressed) { current = index; currentDeg = deg; }
        if (deg < nearestDeg) { nearest = index; nearestDeg = deg; }
    }
    int pick() const {
        if (current < 0) return nearestDeg <= 25.0f ? nearest : -1;
        const float margin = std::min(4.0f, currentDeg * 0.25f);
        return nearestDeg <= 25.0f && nearestDeg + margin < currentDeg ? nearest : current;
    }
};
struct Rect { int x0, y0, x1, y1; };   // image pixels, x1 / y1 exclusive
inline int area(const Rect &r) { return (r.x1 > r.x0 && r.y1 > r.y0) ? (r.x1 - r.x0) * (r.y1 - r.y0) : 0; }
inline bool shares(const Rect &a, const Rect &b) { return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1; }
inline bool holds(const Rect &r, int x, int y) { return x >= r.x0 && x < r.x1 && y >= r.y0 && y < r.y1; }
enum Result { Keep = 0, Inside = 1, Clipped = 2 };
// e: the element's rectangle, (ax, ay): its own point (the icon / marker itself), r: the reticle piece's rectangle.
// margin: the element counts as inside when its point is this close to r (its picture would be cut otherwise).
inline Result resolve(const Rect &e, int ax, int ay, const Rect &r, int margin, Rect &out) {
    out = e; if (!shares(e, r)) return Keep;
    const Rect grown{r.x0 - margin, r.y0 - margin, r.x1 + margin, r.y1 + margin};
    if (holds(grown, ax, ay)) return Inside;
    const Rect cand[4] = {{e.x0, e.y0, std::min(e.x1, r.x0), e.y1}, {std::max(e.x0, r.x1), e.y0, e.x1, e.y1},
                          {e.x0, e.y0, e.x1, std::min(e.y1, r.y0)}, {e.x0, std::max(e.y0, r.y1), e.x1, e.y1}};
    int best = -1, bestArea = 0;
    for (int i = 0; i < 4; i++) { const Rect &c = cand[i]; if (c.x1 - c.x0 < 4 || c.y1 - c.y0 < 4 || !holds(c, ax, ay)) continue;
        const int a = area(c); if (a > bestArea) { bestArea = a; best = i; } }
    if (best < 0) return Inside;
    out = cand[best]; return Clipped;
}
// The other way round, for the bow's reticle piece: an element that is NOT on the reticle itself keeps its place in the
// world, and the reticle's rectangle gives up the part it shared with it - the largest part that still holds the whole
// core (the reticle's own picture at the middle). false = the core cannot be kept clear of e (the caller then leaves the
// element inside the reticle's piece).
inline bool shrink(const Rect &r, const Rect &core, const Rect &e, Rect &out) {
    out = r; if (!shares(r, e)) return true; if (shares(core, e)) return false;
    const Rect cand[4] = {{r.x0, r.y0, std::min(r.x1, e.x0), r.y1}, {std::max(r.x0, e.x1), r.y0, r.x1, r.y1},
                          {r.x0, r.y0, r.x1, std::min(r.y1, e.y0)}, {r.x0, std::max(r.y0, e.y1), r.x1, r.y1}};
    int best = -1, bestArea = 0;
    for (int i = 0; i < 4; i++) { const Rect &c = cand[i]; if (c.x0 > core.x0 || c.y0 > core.y0 || c.x1 < core.x1 || c.y1 < core.y1) continue;
        const int a = area(c); if (a > bestArea) { bestArea = a; best = i; } }
    if (best < 0) return false;
    out = cand[best]; return true;
}
// The clipped piece's quad: the same metres per pixel, its centre moved with its rectangle (image y runs down, the
// quad's second axis up). shift = how far the centre moves in the quad's own plane.
inline void requad(const Rect &was, const Rect &now, const float sizeWas[2], float sizeNow[2], float shift[2]) {
    const float sx = sizeWas[0] / (float)std::max(1, was.x1 - was.x0), sy = sizeWas[1] / (float)std::max(1, was.y1 - was.y0);
    sizeNow[0] = sx * (float)(now.x1 - now.x0); sizeNow[1] = sy * (float)(now.y1 - now.y0);
    shift[0] = sx * 0.5f * (float)((now.x0 + now.x1) - (was.x0 + was.x1));
    shift[1] = -sy * 0.5f * (float)((now.y0 + now.y1) - (was.y0 + was.y1));
}

// The game's canvas scale in look-at mode: how many canvas pixels one unit of tangent is, measured from the look-at
// markers the game itself places - each against ITS OWN target (e98cb39 measured every marker against one target:
// with four targets up the same 28 deg gave 325 px and 214 px, and the scale ran between 380 and 653).
// Sideways and up / down are fitted apart (a VR eye's picture is not 16 : 9, the canvas is). A fit is believed only
// when its samples agree; otherwise the caller keeps the HUD's own scale.
struct Fit {
    enum { N = 48 }; float v[N]; int n = 0, at = 0; int pos = 0, neg = 0;
    void clear() { n = at = pos = neg = 0; }
    // px: the marker's distance from the canvas middle along this axis; tangent: the target's, from the game camera
    void add(float px, float tangent) {
        if (!std::isfinite(px) || !std::isfinite(tangent) || std::fabs(px) < 60.0f || std::fabs(tangent) < 0.03f || std::fabs(tangent) > 3.0f) return;
        const float f = px / tangent; if (!(std::fabs(f) > 100.0f && std::fabs(f) < 8000.0f)) return;
        if (f > 0) pos++; else neg++; if (pos + neg > 4 * N) { pos /= 2; neg /= 2; }
        v[at] = std::fabs(f); at = (at + 1) % N; if (n < N) n++;
    }
    float quantile(float q) const { if (n <= 0) return 0.0f; float t[N]; std::copy(v, v + n, t); std::sort(t, t + n); const int i = std::min(n - 1, std::max(0, (int)(q * (float)(n - 1) + 0.5f))); return t[i]; }
    float median() const { return quantile(0.5f); }
    float spread() const { const float m = median(); return m > 0.0f ? (quantile(0.75f) - quantile(0.25f)) / m : 9.0f; }
    // agreed: enough samples, the middle half within 12 % of the median, and nine in ten on one side of the canvas rule
    bool agreed() const { const int s = pos + neg; return n >= 16 && spread() < 0.12f && s > 0 && std::max(pos, neg) * 10 >= s * 9; }
};
// The target's tangents from the game camera: fwd / lat / up are the camera's three world axes (any length), v the
// vector from the camera to the target. false = behind the camera.
inline bool tangents(const float v[3], const float fwd[3], const float lat[3], const float up[3], float &tLat, float &tUp) {
    auto dot = [](const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    const float lf = std::sqrt(dot(fwd, fwd)), ll = std::sqrt(dot(lat, lat)), lu = std::sqrt(dot(up, up));
    if (!(lf > 1e-4f) || !(ll > 1e-4f) || !(lu > 1e-4f)) return false;
    const float a = dot(v, fwd) / lf; if (!(a > 1e-3f)) return false;
    tLat = dot(v, lat) / ll / a; tUp = dot(v, up) / lu / a; return std::isfinite(tLat) && std::isfinite(tUp);
}
// 29 Nov night (owner, his 19:17 run: "NOW THE MARKER DOESNT STAY LOCKED IN WORLD SPACE LIKE ALMOST AT ALL"). The game draws the look-at ring and its
// arcs round the TARGET'S PLACE ON ITS CANVAS - where the target is in the view the frame was drawn with, your head's - so in the HUD image they
// move whenever the head turns (tester's three HUD captures: the ring 125 px left / 135 px below the middle, then 48 px right / 76 px below, ...;
// only the small dot stays at the middle). The look-at piece was the fixed middle of the HUD image, pinned on the target: the ring slid about
// inside the pinned piece by the head's angle to the target and was cut at its edge. The piece is now cut round the chosen target's own canvas
// place each frame and pinned there by that place - the rule every other world marker has.
//  - canvas: x right, y UP, origin the middle, 1920 x 1080.
//  - The piece keeps its shape round the marker (700 px either side, 270 below, 460 above) and never leaves the region the fixed piece had
//    (-700..700, -270..460): the HUD's own corners, its top strip and the subtitle strip stay on the panel.
//  - A marker within 20 px of the canvas edge is clamped there by the game (the target is outside the view): no place to pin - not shown.
//  - The ring itself (about 80 px across its radius) must fit: the marker at least 90 px inside the piece on every side, else not shown.
// offX / offY: the piece's middle from the marker, as fractions of the piece's width / height (right / up positive).
struct LookPiece { bool shown; float x, y, w, h, offX, offY; };
inline LookPiece lookPiece(float mx, float my) {
    LookPiece o{}; const float ax0 = -700.0f, ax1 = 700.0f, ay0 = -270.0f, ay1 = 460.0f;
    if (!std::isfinite(mx) || !std::isfinite(my) || std::fabs(mx) > 940.0f || std::fabs(my) > 520.0f) return o;
    const float x0 = std::max(mx - 700.0f, ax0), x1 = std::min(mx + 700.0f, ax1), y0 = std::max(my - 270.0f, ay0), y1 = std::min(my + 460.0f, ay1);
    if (!(mx - x0 >= 90.0f && x1 - mx >= 90.0f && my - y0 >= 90.0f && y1 - my >= 90.0f)) return o;
    o.shown = true; o.x = x0; o.y = y0; o.w = x1 - x0; o.h = y1 - y0; o.offX = ((x0 + x1) * 0.5f - mx) / o.w; o.offY = ((y0 + y1) * 0.5f - my) / o.h;
    return o;
}
}

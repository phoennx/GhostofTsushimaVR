// GoT-themed item wheel for GoTVRHost overlay (ui-kit; integrated in GoTVRHost 0.18.29 - two GDI+ overloads made float-only for MinGW) (replaces the GDI wheel in xroverlay.h's draw()).
// GDI+ draws straight into the existing premultiplied 32-bit DIB (`px`), so edges are anti-aliased and alpha is real,
// instead of the old "alpha from brightness" pass. Geometry matches the preview on the interface-kit page:
// disc R 240, hub 78, ring 232, option i centred at 90 - i*360/n degrees (clockwise from the top).
//
// Install:
//   1. host.cpp / xroverlay.h: add  #include <objidl.h>  #include <gdiplus.h>  (windows.h is already included), link gdiplus.lib.
//   2. In xroverlay.h, after the text() helper and before draw(): #include "xroverlay_got.h"
//   3. First line of draw(u64 now):   if (drawGot(now)) { nDraws++; return; }
//      (falls back to the old GDI path if GDI+ or the font cannot start)
//   4. Ship fonts\ShipporiMincho-SemiBold-sub.ttf beside GoTVRHost.exe (OFL licence file alongside).
#pragma once

namespace ov {
static ULONG_PTR gpTok = 0; static bool gpTried = false, gpOk = false;
static Gdiplus::FontFamily *gpFam = nullptr;
static Gdiplus::PrivateFontCollection *gpPfc = nullptr;

static bool gpInit() {
    if (gpTried) return gpOk; gpTried = true;
    Gdiplus::GdiplusStartupInput in; if (Gdiplus::GdiplusStartup(&gpTok, &in, nullptr) != Gdiplus::Ok) { logf("overlay: GDI+ failed -> old wheel"); return false; }
    wchar_t p[MAX_PATH]; GetModuleFileNameW(nullptr, p, MAX_PATH); if (wchar_t *s = wcsrchr(p, L'\\')) *s = 0;
    wcscat_s(p, L"\\fonts\\ShipporiMincho-SemiBold-sub.ttf");
    gpPfc = new Gdiplus::PrivateFontCollection();
    if (gpPfc->AddFontFile(p) == Gdiplus::Ok && gpPfc->GetFamilyCount() > 0) { int n = 0; Gdiplus::FontFamily f[1]; gpPfc->GetFamilies(1, f, &n); if (n > 0) gpFam = f[0].Clone(); }
    if (!gpFam) {   // no shipped font: Yu Mincho (Windows 8.1+), then Georgia
        gpFam = new Gdiplus::FontFamily(L"Yu Mincho"); if (!gpFam->IsAvailable()) { delete gpFam; gpFam = new Gdiplus::FontFamily(L"Georgia"); }
        logf("overlay: mincho font not found beside the exe, using a system serif");
    }
    gpOk = true; return true;
}
static std::wstring gpW(const char *s) { wchar_t w[64]; MultiByteToWideChar(CP_UTF8, 0, s, -1, w, 64); return w; }
static void gpText(Gdiplus::Graphics &g, const char *s, float cx, float cy, float px, bool on, BYTE a = 255) {
    Gdiplus::Font f(gpFam, px, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::StringFormat sf; sf.SetAlignment(Gdiplus::StringAlignmentCenter); sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    const std::wstring w = gpW(s);
    Gdiplus::SolidBrush sh(Gdiplus::Color((BYTE)(a * 0.65f), 0, 0, 0)); g.DrawString(w.c_str(), -1, &f, Gdiplus::PointF(cx + 1.0f, cy + 2.0f), &sf, &sh);
    Gdiplus::SolidBrush br(on ? Gdiplus::Color(a, 246, 239, 220) : Gdiplus::Color(a, 185, 178, 160)); g.DrawString(w.c_str(), -1, &f, Gdiplus::PointF(cx, cy), &sf, &br);
}
// simple line glyphs in a 48x48 box, by keyword in the option name; anything else gets a diamond
static void gpIcon(Gdiplus::Graphics &g, const char *name, float x, float y, bool on) {
    char n[24]; strncpy(n, name, 23); n[23] = 0; for (char *c = n; *c; ++c) *c = (char)tolower((unsigned char)*c);
    Gdiplus::Pen pen(on ? Gdiplus::Color(255, 244, 236, 216) : Gdiplus::Color(255, 185, 178, 160), 2.6f);
    pen.SetStartCap(Gdiplus::LineCapRound); pen.SetEndCap(Gdiplus::LineCapRound); pen.SetLineJoin(Gdiplus::LineJoinRound);
    Gdiplus::SolidBrush dot(on ? Gdiplus::Color(255, 244, 236, 216) : Gdiplus::Color(255, 185, 178, 160));
    g.TranslateTransform(x - 18.0f, y - 18.0f); g.ScaleTransform(0.75f, 0.75f);
    if (strstr(n, "heal")) { g.DrawEllipse(&pen, 13, 20, 22, 22); g.DrawEllipse(&pen, 19, 9, 10, 10); g.DrawLine(&pen, 20, 9, 28, 9); }
    else if (strstr(n, "photo")) { g.DrawRectangle(&pen, 6, 14, 36, 24); g.DrawEllipse(&pen, 17, 19, 14, 14); Gdiplus::PointF t[4] = {{17, 14}, {20, 9}, {28, 9}, {31, 14}}; g.DrawLines(&pen, t, 4); }
    else if (strstr(n, "horse")) { g.DrawArc(&pen, 8, 10, 32, 32, 120, 300); for (int i = 0; i < 4; i++) { const float a = (150.0f + i * 80.0f) * 0.0174533f; g.FillEllipse(&dot, 24 + cosf(a) * 16 - 1.5f, 26 + sinf(a) * 16 - 1.5f, 3.0f, 3.0f); } }
    else if (strstr(n, "menu")) {
        for (int row=0; row<3; ++row) {
            const int line=12+row*12;
            Gdiplus::Point mark[4]={{9,line-3},{12,line},{9,line+3},{6,line}};
            g.FillPolygon(&dot,mark,4);
            g.DrawLine(&pen,17,line,41,line);
        }
    }
    else if (strstr(n, "flute")) { g.DrawLine(&pen, 8, 38, 38, 8); g.DrawLine(&pen, 12, 42, 42, 12); for (int i = 0; i < 3; i++) g.FillEllipse(&dot, 20.5f + i * 5, 25.5f - i * 5, 3.0f, 3.0f); }
    else if (strstr(n, "recenter")) { g.DrawEllipse(&pen, 14, 14, 20, 20); g.DrawLine(&pen, 24, 4, 24, 14); g.DrawLine(&pen, 24, 34, 24, 44); g.DrawLine(&pen, 4, 24, 14, 24); g.DrawLine(&pen, 34, 24, 44, 24); }
    else { Gdiplus::PointF d[4] = {{24, 8}, {36, 24}, {24, 40}, {12, 24}}; g.DrawPolygon(&pen, d, 4); }
    g.ResetTransform();
}
// annulus sector between math angles lo..hi (degrees, counter-clockwise from east, y up); GDI+ angles run clockwise on screen, so negate
static void gpSector(Gdiplus::GraphicsPath &p, float cx, float cy, float r0, float r1, float lo, float hi) {
    p.AddArc(cx - r1, cy - r1, 2 * r1, 2 * r1, -hi, hi - lo);
    p.AddArc(cx - r0, cy - r0, 2 * r0, 2 * r0, -lo, -(hi - lo));
    p.CloseFigure();
}
static bool drawGot(u64 now) {
    if (!gpInit()) return false;
    Gdiplus::Bitmap bmp((INT)W, (INT)H, (INT)W * 4, PixelFormat32bppPARGB, (BYTE *)px);
    Gdiplus::Graphics g(&bmp);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias); g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias); g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    g.Clear(Gdiplus::Color(0, 0, 0, 0));
    const float cx = 256, cy = 256, R = 240, RI = 78, RO = 232, GAP = 1.2f;
    if (cur.wheelOpen) {
        { Gdiplus::GraphicsPath disc; disc.AddEllipse(cx - R, cy - R, 2 * R, 2 * R); Gdiplus::PathGradientBrush pg(&disc);
          pg.SetCenterPoint(Gdiplus::PointF(cx, cy - 20)); pg.SetCenterColor(Gdiplus::Color(232, 26, 27, 28)); Gdiplus::Color edge(232, 11, 11, 12); int one = 1; pg.SetSurroundColors(&edge, &one);
          g.FillEllipse(&pg, cx - R, cy - R, 2 * R, 2 * R); }
        { Gdiplus::Pen gold(Gdiplus::Color(105, 201, 162, 90), 2.0f); g.DrawEllipse(&gold, cx - R + 1.5f, cy - R + 1.5f, 2 * R - 3, 2 * R - 3);
          Gdiplus::Pen faint(Gdiplus::Color(30, 232, 224, 204), 1.0f); g.DrawEllipse(&faint, cx - RO - 1, cy - RO - 1, 2 * RO + 2, 2 * RO + 2); }
        const int n = (int)(cur.n > 8 ? 8 : cur.n < 2 ? 2 : cur.n); const float step = 360.0f / (float)n;
        for (int i = 0; i < n; i++) {
            const float a = 90.0f - i * step, lo = a - step * 0.5f + GAP, hi = a + step * 0.5f - GAP; const bool on = i == cur.sel;
            Gdiplus::GraphicsPath sec; gpSector(sec, cx, cy, RI, RO, lo, hi);
            const float rad = a * 0.0174533f, ux = cosf(rad), uy = -sinf(rad);
            if (on) {   // the picked sector: crimson wash, deepest near the hub, brightest at the rim
                Gdiplus::LinearGradientBrush lb(Gdiplus::PointF(cx + ux * RI, cy + uy * RI), Gdiplus::PointF(cx + ux * RO, cy + uy * RO), Gdiplus::Color(255, 142, 35, 28), Gdiplus::Color(255, 194, 59, 46));
                lb.SetWrapMode(Gdiplus::WrapModeTileFlipXY);   // 0.18.29: the default tiling restarted the wash across a side sector (a hard seam); mirrored it runs on smoothly
                g.FillPath(&lb, &sec);
                Gdiplus::Pen edge(Gdiplus::Color(150, 244, 236, 216), 1.2f); g.DrawPath(&edge, &sec);
                const float mx = cx + ux * (RO + 2), my = cy + uy * (RO + 2); Gdiplus::SolidBrush leaf(Gdiplus::Color(255, 201, 162, 90));   // gold diamond on the rim
                Gdiplus::PointF d[4] = {{mx + ux * 9, my + uy * 9}, {mx - uy * 7, my + ux * 7}, {mx - ux * 9, my - uy * 9}, {mx + uy * 7, my - ux * 7}}; g.FillPolygon(&leaf, d, 4);
            } else { Gdiplus::SolidBrush wash(Gdiplus::Color(10, 232, 224, 204)); g.FillPath(&wash, &sec); }
            const float rt = n > 4 ? 158.0f : 150.0f, lx = cx + ux * rt, ly = cy + uy * rt;
            gpIcon(g, cur.names[i], lx, ly - 16, on);
            gpText(g, cur.names[i], lx, ly + 28, n > 4 ? 22.0f : 25.0f, on);
        }
        Gdiplus::SolidBrush hub(Gdiplus::Color(255, 19, 20, 21)); g.FillEllipse(&hub, cx - (RI - 8), cy - (RI - 8), 2 * (RI - 8), 2 * (RI - 8));
        Gdiplus::Pen hr(Gdiplus::Color(90, 232, 224, 204), 1.5f); g.DrawEllipse(&hr, cx - (RI - 8), cy - (RI - 8), 2 * (RI - 8), 2 * (RI - 8));
        Gdiplus::SolidBrush sun(Gdiplus::Color(255, 165, 39, 31)); g.FillEllipse(&sun, cx - 13, cy - 13, 26.0f, 26.0f);
        Gdiplus::Pen enso(Gdiplus::Color(140, 232, 224, 204), 3.0f); enso.SetStartCap(Gdiplus::LineCapRound); enso.SetEndCap(Gdiplus::LineCapRound); g.DrawArc(&enso, cx - 30, cy - 30, 60.0f, 60.0f, -70.0f, 300.0f);   // open ring
    }
    const float ix = (float)HALF;
    if(cur.activity){
        Gdiplus::SolidBrush ink(Gdiplus::Color(212,15,16,17));
        g.FillRectangle(&ink,10,218,492,76);
        Gdiplus::Pen gold(Gdiplus::Color(255,216,184,122),4.f);
        g.DrawLine(&gold,52,256,126,256);
        g.DrawLine(&gold,52,256,74,241);
        g.DrawLine(&gold,52,256,74,271);
        gpText(g,"RIGHT TO LEFT",302,255,36.f,true);
    }
    if (cur.dbg) {   // the head-gesture test indicator, same data, same place
        Gdiplus::SolidBrush bg(Gdiplus::Color(235, 16, 17, 18)); g.FillRectangle(&bg, ix + 16, 16.0f, (float)W - ix - 32, (float)H - 32);
        gpText(g, "HEAD GESTURES (test)", ix + 256, 60, 30, false);
        for (int h = 0; h < 2; h++) {
            const bool on = (cur.atHead >> h) & 1; Gdiplus::SolidBrush hb(on ? Gdiplus::Color(255, 40, 110, 56) : Gdiplus::Color(255, 40, 40, 42)); g.FillRectangle(&hb, ix + 40, 120.0f + h * 100, (float)W - ix - 80, 80.0f);
            gpText(g, h ? (on ? "RIGHT hand at head" : "right hand") : (on ? "LEFT hand at head" : "left hand"), ix + 256, 160.0f + h * 100, 30, on);
        }
        for (int h = 0; h < 2; h++) if (now < flashUntil[h]) { gpText(g, flashName[h], ix + 256, 400, 44, true); break; }
    }
    g.Flush(Gdiplus::FlushIntentionSync);
    if (swapRB) for (size_t i = 0, m = (size_t)W * H; i < m; i++) { const u32 p = px[i]; px[i] = (p & 0xFF00FF00u) | ((p & 0xFF) << 16) | ((p >> 16) & 0xFF); }   // GDI+ PARGB is 0xAARRGGBB, which is what the non-swapped path wants; swap R and B only when the swapchain is RGBA
    return true;
}
} // namespace ov

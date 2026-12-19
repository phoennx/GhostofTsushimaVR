// vr_fps_counter (default 0): the game's real frame rate, low in the right of the view. The host submits a headset frame on every refresh
// (the last pair shown again when the game is late), so a runtime's own overlay (Virtual Desktop, SteamVR) always reads the display rate.
// This counts the new game images reaching the host instead (pairs: two eye images a frame; AFW: one) against the headset frames shown,
// once a second - the RATE WARNING numbers, live. Painted with GDI like the wrist gauge (xrgauge.h), only when the numbers change.
#pragma once
namespace fps {
static const u32 W = 368, H = 80;   // "120 / 120 fps" is 320 px wide in the 52 px font, plus the rounded plate's margins
static Chain sc; static bool on = false, tried = false, swapRB = false, haveImage = false; static ID3D12Resource *up[3] = {}; static D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{}; static u64 upSize = 0;
static HDC dc = nullptr; static HBITMAP bmp = nullptr; static HFONT font = nullptr; static u32 *px = nullptr;
static u32 game = 0, disp = 0, drawnGame = ~0u, drawnDisp = ~0u;
static void load(const wchar_t *dir) {
    wchar_t ini[MAX_PATH]; swprintf(ini, MAX_PATH, L"%ls\\gotvr.ini", dir);
    on = GetPrivateProfileIntW(L"gotvr", L"vr_fps_counter", 0, ini) != 0;
    logf("fps counter: %s", on ? "ON (vr_fps_counter = 1): the game's frames a second / the headset's, low right in the view" : "off (vr_fps_counter = 0)");
}
static bool init() {
    if (tried) return sc.sc != XR_NULL_HANDLE; tried = true;
    if (!makeChain(sc, W, H, DXGI_FORMAT_B8G8R8A8_UNORM_SRGB)) { logf("fps counter: no swapchain -> off"); return false; }
    swapRB = typeless(sc.fmt) != DXGI_FORMAT_B8G8R8A8_TYPELESS;
    D3D12_RESOURCE_DESC td = sc.img[0]->GetDesc(); u32 rows = 0; u64 rowSize = 0; dev->GetCopyableFootprints(&td, 0, 1, 0, &fp, &rows, &rowSize, &upSize);
    D3D12_HEAP_PROPERTIES hpp{}; hpp.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC bd{}; bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; bd.Width = upSize; bd.Height = 1; bd.DepthOrArraySize = 1; bd.MipLevels = 1; bd.SampleDesc.Count = 1; bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    for (auto &u : up) if (FAILED(dev->CreateCommittedResource(&hpp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&u)))) { logf("fps counter: upload buffer failed"); return false; }
    BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = (LONG)W; bi.bmiHeader.biHeight = -(LONG)H; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    dc = CreateCompatibleDC(nullptr); bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&px, nullptr, 0);
    font = CreateFontW(-52, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    if (!dc || !bmp || !px || !font) { logf("fps counter: GDI surface failed"); return false; }
    SelectObject(dc, bmp); SelectObject(dc, font); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255)); return true;
}
// Once a host frame, after it was submitted: images = the running count of new game images (S->hostCopied, or afw::nNative under AFW).
static void tick(u64 now, u64 images, bool afw) {
    static u64 t0 = 0, i0 = 0, frames = 0; frames++;
    if (!t0 || now - t0 > 3000) { t0 = now; i0 = images; frames = 0; return; }   // first, or after a pause: start a fresh second
    if (now - t0 < 1000) return;
    const double sec = (double)(now - t0) / 1000.0, img = (double)(images - i0);
    game = (u32)((afw ? img : img * 0.5) / sec + 0.5); disp = (u32)((double)frames / sec + 0.5);
    t0 = now; i0 = images; frames = 0;
}
static bool want() { return on && disp && (game != drawnGame || disp != drawnDisp || !haveImage) && init(); }
static void draw() {
    memset(px, 0, (size_t)W * H * 4);
    wchar_t t[32]; swprintf(t, 32, L"%u / %u fps", game, disp); RECT r{0, 0, (LONG)W, (LONG)H}; DrawTextW(dc, t, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    const float k = (float)game / (float)disp;   // green at the headset's rate, amber from 75 %, red under it
    const u32 tr = k >= 0.95f ? 120 : k >= 0.75f ? 250 : 240, tg = k >= 0.95f ? 230 : k >= 0.75f ? 200 : 90, tb = k >= 0.95f ? 120 : k >= 0.75f ? 80 : 80;
    const u32 plateA = 150, plate = 18;
    for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) {   // premultiplied: the text's coverage over a dark plate with rounded corners
        const int dx = (int)x < 12 ? 12 - (int)x : (int)x > (int)W - 13 ? (int)x - ((int)W - 13) : 0, dy = (int)y < 12 ? 12 - (int)y : (int)y > (int)H - 13 ? (int)y - ((int)H - 13) : 0;
        u32 &p = px[y * W + x]; if (dx * dx + dy * dy > 144) { p = 0; continue; }
        const u32 cov = p & 255, inv = 255 - cov, pa = plateA * inv / 255, base = plate * pa / 255;
        const u32 a = cov + pa, cr = (tr * cov) / 255 + base, cg = (tg * cov) / 255 + base, cb = (tb * cov) / 255 + base;
        p = swapRB ? (a << 24) | (cb << 16) | (cg << 8) | cr : (a << 24) | (cr << 16) | (cg << 8) | cb; }
    drawnGame = game; drawnDisp = disp;
}
static void record(ID3D12GraphicsCommandList *c, ID3D12Resource *img, int ring) {
    draw();
    void *m = nullptr; D3D12_RANGE rr{0, 0}; if (FAILED(up[ring]->Map(0, &rr, &m))) return;
    for (u32 y = 0; y < H; y++) memcpy((uint8_t *)m + fp.Offset + (u64)y * fp.Footprint.RowPitch, px + (size_t)y * W, (size_t)W * 4);
    up[ring]->Unmap(0, nullptr);
    D3D12_RESOURCE_BARRIER br = barrier(img, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST); c->ResourceBarrier(1, &br);
    D3D12_TEXTURE_COPY_LOCATION dst{img, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}, src{up[ring], D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, {}}; src.PlacedFootprint = fp;
    c->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    br = barrier(img, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_RENDER_TARGET); c->ResourceBarrier(1, &br);
}
} // namespace fps

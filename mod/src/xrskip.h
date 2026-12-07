// The cutscene hold-to-skip icon (cutscene_skip.h): an "A" button whose ring fills while A is held, head-locked below the
// view's centre. Painted on the CPU like the wrist gauge (xrgauge.h), only when the shown step of the ring changes.
#pragma once
namespace skipring {
static const u32 N = 128;
static Chain sc; static bool tried = false, haveImage = false; static ID3D12Resource *up[3] = {}; static D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{}; static u64 upSize = 0;
static HDC dc = nullptr; static HBITMAP bmp = nullptr; static HFONT font = nullptr; static u32 *px = nullptr; static u32 cur = 0, stepDrawn = ~0u;
static bool init() {
    if (tried) return sc.sc != XR_NULL_HANDLE && px; tried = true;
    if (!makeChain(sc, N, N, DXGI_FORMAT_B8G8R8A8_UNORM_SRGB)) { logf("skip ring: no swapchain -> no hold-to-skip icon"); return false; }
    D3D12_RESOURCE_DESC td = sc.img[0]->GetDesc(); u32 rows = 0; u64 rowSize = 0; dev->GetCopyableFootprints(&td, 0, 1, 0, &fp, &rows, &rowSize, &upSize);
    D3D12_HEAP_PROPERTIES hpp{}; hpp.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC bd{}; bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; bd.Width = upSize; bd.Height = 1; bd.DepthOrArraySize = 1; bd.MipLevels = 1; bd.SampleDesc.Count = 1; bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    for (auto &u : up) if (FAILED(dev->CreateCommittedResource(&hpp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&u)))) { logf("skip ring: upload buffer failed"); return false; }
    BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = (LONG)N; bi.bmiHeader.biHeight = -(LONG)N; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    dc = CreateCompatibleDC(nullptr); bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&px, nullptr, 0); if (!dc || !bmp || !px) { px = nullptr; logf("skip ring: GDI surface failed"); return false; }
    font = CreateFontW(-60, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
    SelectObject(dc, bmp); if (font) SelectObject(dc, font); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255));
    logf("skip ring: %ux%u swapchain format %d", N, N, (int)sc.fmt); return true;
}
// The game DLL's hold (fresh for 250 ms); true when the image must be redrawn (acquire + record this frame)
static bool want(u64 now) {
    const LONG p = S->skipHold, at = S->skipHoldAt;
    cur = p > 0 && gvTickFresh(at, (u32)now, 250) ? (p > 1000 ? 1000u : (u32)p) : 0u;
    if (!cur || !init()) return false;
    const u32 step = cur * 64 / 1000;   // 64 steps over the hold
    return step != stepDrawn || !haveImage ? (stepDrawn = step, true) : false;
}
static float cover(float v) { return v <= 0.0f ? 0.0f : v >= 1.0f ? 1.0f : v; }
static void draw() {
    memset(px, 0, (size_t)N * N * 4);
    RECT r{0, 0, (LONG)N, (LONG)N}; DrawTextW(dc, L"A", 1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE); GdiFlush();   // the letter's coverage, read back below
    const float c = (N - 1) * 0.5f, rOut = N * 0.5f - 2.0f, rIn = rOut - 11.0f, rDisc = rIn - 3.0f, fill = (float)stepDrawn / 64.0f;
    for (u32 y = 0; y < N; y++) for (u32 x = 0; x < N; x++) {
        u32 &p = px[y * N + x]; const float dx = (float)x - c, dy = (float)y - c, d = sqrtf(dx * dx + dy * dy);
        float a = 0.0f, v = 0.0f;   // premultiplied grey level and alpha
        auto over = [&](float lum, float al) { v = lum * al + v * (1.0f - al); a = al + a * (1.0f - al); };
        const float letter = (float)((p >> 8) & 255) / 255.0f;
        over(0.06f, 0.6f * cover(rDisc + 0.5f - d));   // a dark disc behind the letter
        if (letter > 0.0f) over(1.0f, letter);
        const float band = cover(d - rIn + 0.5f) * cover(rOut + 0.5f - d);
        if (band > 0.0f) {   // the ring fills clockwise from the top
            float t = atan2f(dx, -dy) / 6.2831853f; if (t < 0.0f) t += 1.0f;
            over(t <= fill ? 1.0f : 0.35f, (t <= fill ? 0.95f : 0.6f) * band);
        }
        const u32 A = (u32)(a * 255.0f + 0.5f), L = (u32)(v * 255.0f + 0.5f);
        p = (A << 24) | (L << 16) | (L << 8) | L;   // grey: the same in BGRA and RGBA
    }
}
static void record(ID3D12GraphicsCommandList *c, ID3D12Resource *img, int ring) {
    draw();
    void *m = nullptr; D3D12_RANGE rr{0, 0}; if (FAILED(up[ring]->Map(0, &rr, &m))) return;
    for (u32 y = 0; y < N; y++) memcpy((uint8_t *)m + fp.Offset + (u64)y * fp.Footprint.RowPitch, px + (size_t)y * N, (size_t)N * 4);
    up[ring]->Unmap(0, nullptr);
    D3D12_RESOURCE_BARRIER br = barrier(img, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST); c->ResourceBarrier(1, &br);
    D3D12_TEXTURE_COPY_LOCATION dst{img, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}, src{up[ring], D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, {}}; src.PlacedFootprint = fp;
    c->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    br = barrier(img, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_RENDER_TARGET); c->ResourceBarrier(1, &br);
}
} // namespace skipring

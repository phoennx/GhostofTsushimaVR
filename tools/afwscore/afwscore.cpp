// afwscore - GoTVR AFW ghost metric (docs/AFW_TEMPORAL.md, Phase 0).
//   afwscore [--png <dir>] <afwcap_N.bin>...   score every reference in the captures (the host writes them: Ctrl+Alt+F9 / GoTVR\afwcap.go)
//   afwscore --selftest                         the synthetic scene checks (no capture needed; part of every build)
// Set AFW_RESOLVE=3 and AFW_S_TRACE=ref,x,y,width,height,step for selected pixels in one stored resolve-3 reference.
// R3_PIXEL records the CPU source choice. local_error_lsb is its maximum RGB error against the captured GPU pixel.
// For each reference, T is a native image, A the other eye at the same pair tag, B an older image of T's eye.
// AFW_INPUT reports the real render and pose-ticket separation in alternating mode. A is newer than T on
// one phase and older on the other. Motion between them contributes to the score even for an exact warp.
// Use stationary captures for stereo ground truth and compare turn/arm stress cases within each phase.
// Raster phase is the signed depth lookup offset in texels. Zero can mean no applied correction. It is
// independent of head motion. No capture pose is a measurement of the physical headset at scan-out.
//   CPU   = afwref.h's warp of A (+ B) to T's pose and frustum - the shader transliterated
//   GPU   = the host's own warp of the same inputs, saved in the capture
//   agree = the share of pixels where CPU and GPU are within 3 LSB in every channel (the gate: the CPU mirror reproduces today's warp)
//   ghost = the mean |warp - T| over RGB in 8-bit steps, in (a) NEAR: T's depth < 1 m, (b) EDGE: 10 px round T's depth discontinuities
//           (3 x 3 depth range over 1.5 x), (c) ALL. Lower is better.
// Build: g++ -O2 -std=c++17 -I../src afwscore.cpp -o afwscore
#include "afwref.h"
#include "afwseed.h"   // N-AFW-2 resolve 3 (the guide's seed maps + ladder)
#include "afwcapfmt.h"
#include "../afw_capture_tail.h"
#include <cstdio>
#include <cstdlib>
#include <string>
using namespace afwref;
using afwcap::CapHdr; using afwcap::CapImg; using afwcap::CapRef;
static float h2f(uint16_t h) { const uint32_t s = (h >> 15) & 1, e = (h >> 10) & 31, m = h & 1023; float v = e == 0 ? ldexpf((float)m, -24) : e == 31 ? INFINITY : ldexpf((float)(m | 1024), (int)e - 25); return s ? -v : v; }
static uint32_t bppOf(uint32_t f) { return (f >= 9 && f <= 22) ? 8u : 4u; }
// a DXGI colour format -> RGB 0..1 as a UNORM view samples it (the host's views of the game's images are UNORM: gamma-encoded values)
static bool decode(uint32_t fmt, const uint8_t *p, size_t n, std::vector<float> &o) {
    o.resize(n * 3);
    for (size_t i = 0; i < n; i++) { float *c = &o[3 * i];
        switch (fmt) {
        case 27: case 28: case 29: case 30: c[0] = p[4 * i] / 255.0f; c[1] = p[4 * i + 1] / 255.0f; c[2] = p[4 * i + 2] / 255.0f; break;   // R8G8B8A8
        case 87: case 88: case 90: case 91: case 92: case 93: c[0] = p[4 * i + 2] / 255.0f; c[1] = p[4 * i + 1] / 255.0f; c[2] = p[4 * i] / 255.0f; break;   // B8G8R8A8 / X8
        case 23: case 24: case 25: { uint32_t w; memcpy(&w, p + 4 * i, 4); c[0] = (w & 1023) / 1023.0f; c[1] = ((w >> 10) & 1023) / 1023.0f; c[2] = ((w >> 20) & 1023) / 1023.0f; } break;
        case 9: case 10: { uint16_t h[4]; memcpy(h, p + 8 * i, 8); for (int k = 0; k < 3; k++) c[k] = h2f(h[k]); } break;
        default: return false; } }
    return true; }
static float lsbOf(uint32_t fmt) { return (fmt >= 23 && fmt <= 25) ? 1.0f / 1023.0f : (fmt == 9 || fmt == 10) ? 1.0f / 1024.0f : 1.0f / 255.0f; }
static float quant(float v, float lsb) { v = v < 0 ? 0 : v > 1 ? 1 : v; return roundf(v / lsb) * lsb; }
// ---- the metric ----
struct Score { double sum[4] = {0, 0, 0, 0}; uint64_t n[4] = {0, 0, 0, 0}; double mean(int r) const { return n[r] ? sum[r] / n[r] : 0.0; } };
enum { R_NEAR = 0, R_EDGE = 1, R_ALL = 2, R_FLOOR = 3 };   // FLOOR: beyond 1 m and outside the edge band - what even a perfect warp differs by (the two eyes' own shading, DLSS, specular): the score never reaches 0
// regions of T at the output size: near (< 1 m) and the 10 px band round its depth edges
struct Regions { int w, h; std::vector<uint8_t> nearM, edge; };
static void regions(const Dep &zT, int dW, int dH, float nearPlane, int W, int H, Regions &R, int band = 10, float ratio = 1.5f) {
    R.w = W; R.h = H; R.nearM.assign((size_t)W * H, 0); R.edge.assign((size_t)W * H, 0); std::vector<float> d((size_t)W * H); std::vector<uint8_t> e((size_t)W * H, 0);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { const int tx = std::min(x * dW / W, dW - 1), ty = std::min(y * dH / H, dH - 1); d[(size_t)y * W + x] = asF(zT.bits(tx, ty) & ~31u); }
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { const float dc = d[(size_t)y * W + x]; R.nearM[(size_t)y * W + x] = dc > 1e-7f && nearPlane / dc < 1.0f;
        float lo = 1e30f, hi = 0; for (int oy = -1; oy <= 1; oy++) for (int ox = -1; ox <= 1; ox++) { const float v = d[(size_t)clampi(y + oy, 0, H - 1) * W + clampi(x + ox, 0, W - 1)]; lo = std::min(lo, v); hi = std::max(hi, v); }
        e[(size_t)y * W + x] = hi > std::max(lo, 1e-7f) * ratio; }
    std::vector<uint8_t> t((size_t)W * H, 0);   // separable dilation (Chebyshev radius `band`)
    for (int y = 0; y < H; y++) { int last = -100000; for (int x = 0; x < W; x++) { if (e[(size_t)y * W + x]) last = x; if (x - last <= band) t[(size_t)y * W + x] = 1; } last = 100000; for (int x = W - 1; x >= 0; x--) { if (e[(size_t)y * W + x]) last = x; if (last - x <= band) t[(size_t)y * W + x] = 1; } }
    for (int x = 0; x < W; x++) { int last = -100000; for (int y = 0; y < H; y++) { if (t[(size_t)y * W + x]) last = y; if (y - last <= band) R.edge[(size_t)y * W + x] = 1; } last = 100000; for (int y = H - 1; y >= 0; y--) { if (t[(size_t)y * W + x]) last = y; if (last - y <= band) R.edge[(size_t)y * W + x] = 1; } } }
static Score score(const float *warpC, const float *truthC, const Regions &R, float lsb) {
    Score s; const size_t n = (size_t)R.w * R.h;
    for (size_t i = 0; i < n; i++) { const float e = (fabsf(quant(warpC[3 * i], lsb) - truthC[3 * i]) + fabsf(quant(warpC[3 * i + 1], lsb) - truthC[3 * i + 1]) + fabsf(quant(warpC[3 * i + 2], lsb) - truthC[3 * i + 2])) * (255.0f / 3.0f);
        s.sum[R_ALL] += e; s.n[R_ALL]++; if (R.nearM[i]) { s.sum[R_NEAR] += e; s.n[R_NEAR]++; } if (R.edge[i]) { s.sum[R_EDGE] += e; s.n[R_EDGE]++; } if (!R.edge[i] && !R.nearM[i]) { s.sum[R_FLOOR] += e; s.n[R_FLOOR]++; } }
    return s; }
// ---- PNG out (for looking at a reference) ----
static uint32_t crcT[256]; static void crcInit() { for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; crcT[i] = c; } }
static uint32_t crc(const uint8_t *p, size_t n, uint32_t c = 0xFFFFFFFFu) { for (size_t i = 0; i < n; i++) c = crcT[(c ^ p[i]) & 255] ^ (c >> 8); return c; }
static void png(const std::string &path, int w, int h, const float *rgb) {
    crcInit(); std::vector<uint8_t> raw; for (int y = 0; y < h; y++) { raw.push_back(0); for (int x = 0; x < w; x++) for (int k = 0; k < 3; k++) raw.push_back((uint8_t)lroundf(sat(rgb[3 * ((size_t)y * w + x) + k]) * 255.0f)); }
    std::vector<uint8_t> z = {0x78, 0x01}; size_t i = 0; uint32_t a = 1, b = 0; for (uint8_t v : raw) { a = (a + v) % 65521; b = (b + a) % 65521; }
    while (i < raw.size()) { const size_t n = std::min<size_t>(65535, raw.size() - i); z.push_back(i + n == raw.size()); z.push_back(n & 255); z.push_back(n >> 8); z.push_back(~n & 255); z.push_back((~n >> 8) & 255); z.insert(z.end(), raw.begin() + i, raw.begin() + i + n); i += n; }
    const uint32_t ad = (b << 16) | a; for (int k = 3; k >= 0; k--) z.push_back((ad >> (8 * k)) & 255);
    FILE *f = fopen(path.c_str(), "wb"); if (!f) return; const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10}; fwrite(sig, 1, 8, f);
    auto chunk = [&](const char *t, const std::vector<uint8_t> &d) { uint8_t L[4] = {(uint8_t)(d.size() >> 24), (uint8_t)(d.size() >> 16), (uint8_t)(d.size() >> 8), (uint8_t)d.size()}; fwrite(L, 1, 4, f); std::vector<uint8_t> c(t, t + 4); c.insert(c.end(), d.begin(), d.end()); fwrite(c.data(), 1, c.size(), f); const uint32_t r = ~crc(c.data(), c.size()); uint8_t R[4] = {(uint8_t)(r >> 24), (uint8_t)(r >> 16), (uint8_t)(r >> 8), (uint8_t)r}; fwrite(R, 1, 4, f); };
    std::vector<uint8_t> ih = {(uint8_t)(w >> 24), (uint8_t)(w >> 16), (uint8_t)(w >> 8), (uint8_t)w, (uint8_t)(h >> 24), (uint8_t)(h >> 16), (uint8_t)(h >> 8), (uint8_t)h, 8, 2, 0, 0, 0};
    chunk("IHDR", ih); chunk("IDAT", z); chunk("IEND", {}); fclose(f); }
// ---- 0.18.34 S6: the late warp's quality - this eye's own older image B moved to the pose of its newer native image T, scored against T ----
static Score lateTot[3]; static int lateRefs = 0;   // [0] B as it is (no warp), [1] the full self warp (0.18.33), [2] the cheap pair warp (0.18.34)
static void lateCam(float *k, const CapImg &m, float nearM) { const float x = m.pose.q[0], y = m.pose.q[1], z = m.pose.q[2], w = m.pose.q[3]; const float r[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)}, {2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)}, {2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)}};
    k[0] = m.pose.p[0]; k[1] = m.pose.p[1]; k[2] = m.pose.p[2]; k[3] = nearM; for (int i = 0; i < 3; i++) { for (int j = 0; j < 3; j++) k[4 + 4 * i + j] = r[i][j]; k[7 + 4 * i] = 0; } for (int i = 0; i < 4; i++) k[16 + i] = tanf(m.fov[i]); }
static void lateK(float *k, const CapImg &src, const CapImg &dst, int W, int H) {   // xrafw.h warp(self = true): the plain rules, no edge dilation, no transparents, the fringe rule negated
    memset(k, 0, 88 * 4); lateCam(k, src, src.dNear); lateCam(k + 40, dst, src.dNear); k[60] = (float)W; k[61] = (float)H; k[62] = k[64] = (float)src.dW; k[63] = k[65] = (float)src.dH;
    k[68] = 0.03f; k[71] = 128; k[74] = -1.5f; k[76] = 1.0f; k[79] = 7.0f; k[80] = 3.0f; k[81] = 1.1f; k[83] = 2.0f; k[84] = 8.0f / 15.0f; k[85] = 1.6f; k[86] = 0.12f; k[87] = 10.0f; }
// ---- a capture ----
struct Image { CapImg m; std::vector<float> c; std::vector<uint32_t> z; std::vector<float> mv; };   // mv: RG pairs (W2), empty if the capture has none
static uint32_t probeDepth(const Dep &depth, int width, int height, f2 uv) {
    if (width <= 0 || width > depth.w || height <= 0 || height > depth.h
        || !std::isfinite(uv.x) || !std::isfinite(uv.y)) return 0;
    return depth.bits(clampi(int(sat(uv.x) * width), 0, width - 1),
                      clampi(int(sat(uv.y) * height), 0, height - 1));
}

static void printPixelEvidence(const afwseed::PixelProbe &probe, const CapRef &ref, const Src &fresh,
                               const Src &held, const Image &target, const Out &cpu,
                               const std::vector<float> &gpu, size_t reference, float lsb) {
    const Dep targetDepth{int(target.m.zW), int(target.m.zH), target.z.data()};
    const Col targetColor{int(target.m.cW), int(target.m.cH), target.c.data()};
    puts("R3_PIXEL_COLUMNS,ref,x,y,rule,source_mask,held_stale,fresh_nearer,local_error_lsb,"
         "target_depth_bits,target_r,target_g,target_b,gpu_r,gpu_g,gpu_b,"
         "fresh_have,fresh_ok,fresh_fg,fresh_miss_px,fresh_candidate_u,fresh_candidate_v,fresh_candidate_depth_bits,"
         "fresh_chosen_u,fresh_chosen_v,fresh_chosen_depth_bits,"
         "held_have,held_ok,held_fg,held_miss_px,held_candidate_u,held_candidate_v,held_candidate_depth_bits,"
         "held_chosen_u,held_chosen_v,held_chosen_depth_bits,"
         "visibility_projected,visibility_center_fg,visibility_x,visibility_y,visibility_min_dx,visibility_min_dy,"
         "visibility_limit_m,visibility_center_m,visibility_min_m,cpu_r,cpu_g,cpu_b,stale_reasons,stale_coverage");
    for (const auto &pixel : probe.samples) {
        const size_t i = size_t(pixel.y) * ref.W + pixel.x;
        const f2 uv{(pixel.x + 0.5f) / ref.W, (pixel.y + 0.5f) / ref.H};
        const auto bits = probeDepth(targetDepth, target.m.dW, target.m.dH, uv);
        float error = 0;
        for (int channel = 0; channel < 3; channel++) {
            error = std::max(error, fabsf(quant(cpu.c[3*i + channel], lsb) - gpu[3*i + channel]) / lsb);
        }
        const f3 native = targetColor.sample(uv);
        printf("R3_PIXEL,%zu,%d,%d,%d,%d,%d,%d,%.3f,%08x,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f",
               reference, pixel.x, pixel.y, pixel.rule, pixel.sourceMask, pixel.heldStale,
               pixel.freshNearer, error, bits, native.x, native.y, native.z, gpu[3*i], gpu[3*i+1], gpu[3*i+2]);
        for (int side = 0; side < 2; side++) {
            const auto &candidate = side ? pixel.held : pixel.fresh;
            const auto &depth = (side ? held : fresh).d;
            const int width = int(ref.k[64 + 2*side]), height = int(ref.k[65 + 2*side]);
            const auto candidateBits = candidate.have ? probeDepth(depth, width, height, candidate.su) : 0;
            const bool chosen = (pixel.sourceMask & (1 << side)) != 0;
            const f2 choice = chosen ? pixel.chosen[side] : f2{-1, -1};
            const auto chosenBits = chosen ? probeDepth(depth, width, height, choice) : 0;
            printf(",%d,%d,%d,%.5g,%.7f,%.7f,%08x,%.7f,%.7f,%08x", candidate.have, candidate.ok,
                   candidate.fg, candidate.err, candidate.su.x, candidate.su.y, candidateBits,
                   choice.x, choice.y, chosenBits);
        }
        const auto &v = pixel.visibility;
        printf(",%d,%d,%d,%d,%d,%d,%.7g,%.7g,%.7g,%.5f,%.5f,%.5f,%u,%.6f\n",
               v.projected, v.centerFg, v.x, v.y, v.minDx, v.minDy,
               v.limit, v.center, v.nearest, cpu.c[3*i], cpu.c[3*i+1], cpu.c[3*i+2], v.reasons, v.coverage);
    }
}
static void lateRef(const Image &T, const Image &Bi, const Src &sb, float lsb, bool okAll, const char *pngDir, size_t r) {
    const Image *B = &Bi; {   // S6 (0.18.34): the full self warp against the cheap pair warp, same constants
            const int W = (int)T.m.cW, H = (int)T.m.cH; float kl[88]; lateK(kl, B->m, T.m, W, H); Regions GT; regions(Dep{(int)T.m.zW, (int)T.m.zH, T.z.data()}, (int)T.m.dW, (int)T.m.dH, T.m.dNear, W, H, GT);
            if (getenv("AFW_LATE_MOVE")) { const float mv = (float)atof(getenv("AFW_LATE_MOVE")); CapImg tm = B->m; tm.pose.p[0] += mv; const float ha = 0.002f; const float sy = sinf(ha), cy = cosf(ha), q0 = tm.pose.q[0], q1 = tm.pose.q[1], q2 = tm.pose.q[2], q3 = tm.pose.q[3]; tm.pose.q[0] = cy * q0 + sy * q2; tm.pose.q[1] = cy * q1 + sy * q3; tm.pose.q[2] = cy * q2 - sy * q0; tm.pose.q[3] = cy * q3 - sy * q1; lateK(kl, B->m, tm, W, H); }   // a synthetic move from B (no truth: the path statistics)
            g_pairStats = PairStats{}; Out of, oc; if (!getenv("AFW_LATE_MOVE")) warp(kl, sb, nullptr, of); pairWarp(kl, sb, oc);
            printf("    PAIRSTATS: %llu px - one-texel fast path %.1f %%, fixed point only %.1f %%, bounded march %.1f %% (%.1f steps avg), depth loads %.2f per px\n", (unsigned long long)g_pairStats.px, 100.0 * g_pairStats.fast / std::max<uint64_t>(1, g_pairStats.px), 100.0 * g_pairStats.fixed / std::max<uint64_t>(1, g_pairStats.px), 100.0 * g_pairStats.march / std::max<uint64_t>(1, g_pairStats.px), g_pairStats.march ? (double)g_pairStats.steps / g_pairStats.march : 0.0, (double)g_pairStats.loads / std::max<uint64_t>(1, g_pairStats.px));
            if (getenv("AFW_LATE_MOVE")) return;
            const float dx = T.m.pose.p[0] - B->m.pose.p[0], dy = T.m.pose.p[1] - B->m.pose.p[1], dz = T.m.pose.p[2] - B->m.pose.p[2]; float qd = fabsf(T.m.pose.q[0] * B->m.pose.q[0] + T.m.pose.q[1] * B->m.pose.q[1] + T.m.pose.q[2] * B->m.pose.q[2] + T.m.pose.q[3] * B->m.pose.q[3]); qd = qd > 1 ? 1 : qd;
            const Score s0 = B->m.cW == T.m.cW && B->m.cH == T.m.cH ? score(B->c.data(), T.c.data(), GT, lsb) : Score{}, s1 = score(of.c.data(), T.c.data(), GT, lsb), s2 = score(oc.c.data(), T.c.data(), GT, lsb);
            printf("    LATE (own image %u -> %u, moved %.2f mm / %.3f deg): none near %.3f edge %.3f all %.3f | full near %.3f edge %.3f all %.3f | cheap near %.3f edge %.3f all %.3f | floor %.3f / %.3f\n", B->m.frame, T.m.frame, 1000.0f * sqrtf(dx * dx + dy * dy + dz * dz), 2.0f * acosf(qd) * 57.29578f,
                s0.mean(R_NEAR), s0.mean(R_EDGE), s0.mean(R_ALL), s1.mean(R_NEAR), s1.mean(R_EDGE), s1.mean(R_ALL), s2.mean(R_NEAR), s2.mean(R_EDGE), s2.mean(R_ALL), s1.mean(R_FLOOR), s2.mean(R_FLOOR));
            if (okAll) { const Score *ss[3] = {&s0, &s1, &s2}; for (int j = 0; j < 3; j++) for (int q = 0; q < 4; q++) { lateTot[j].sum[q] += ss[j]->sum[q]; lateTot[j].n[q] += ss[j]->n[q]; } lateRefs++; }
            if (pngDir) { std::string base = std::string(pngDir) + "/" + std::to_string(r) + "_late"; png(base + "_full.png", W, H, of.c.data()); png(base + "_cheap.png", W, H, oc.c.data()); } } }
// Capture v1 stores the shared slot flags. GV_SLOT_AFW_SECOND marks the
// second render, independently of physical eye order or ticket cadence.
// Keep this offline tool portable (gotvr_shared.h includes Windows types).
static void describeAfwInput(size_t id,const CapHdr& h,const CapRef& r,const std::vector<Image>& images) {
    if(!h.afwOn || h.mode!=4) return;
    auto image=[&](int i) -> const CapImg* {
        return i>=0 && size_t(i)<images.size() && images[i].m.ok ? &images[i].m : nullptr;
    };
    const CapImg *a=image(r.imgA), *t=image(r.imgT), *b=r.hasB ? image(r.imgB) : nullptr;
    printf("  AFW_INPUT r%zu", id);
    if(!a || !t || (r.hasB && !b) || a->eye>1 || t->eye>1 || t->eye!=uint32_t(r.dstEye) ||
       a->eye==t->eye || (b && b->eye!=t->eye)) {
        puts(" unavailable (missing or inconsistent images)");
        return;
    }
    constexpr uint32_t second=256u;
    auto delta=[](uint32_t x,uint32_t y) -> long long {
        const uint32_t diff=x-y;
        return diff<0x80000000u ? (long long)diff : (long long)diff-0x100000000LL;
    };
    printf(" eye %u | pair tag A/T %u/%u",t->eye,a->frame,t->frame);
    if(a->frame==t->frame && ((a->flags^t->flags)&second)) {
        auto actual=[=](const CapImg& x){return x.frame+((x.flags&second)?1u:0u);};
        printf(" | renders A/T %u/%u A-T %+lld",actual(*a),actual(*t),delta(actual(*a),actual(*t)));
        if(b) printf(" B %u A-B %+lld",actual(*b),delta(actual(*a),actual(*b)));
    } else printf(" | renders unknown (no distinct pair phase)");
    printf(" | pose tickets A/T %u/%u",a->ticket,t->ticket);
    if(a->ticket && t->ticket) printf(" A-T %+lld",delta(a->ticket,t->ticket));
    if(b) {
        printf(" B %u",b->ticket);
        if(a->ticket && b->ticket) printf(" A-B %+lld",delta(a->ticket,b->ticket));
    }
    // Report only the constants the recorded R3 GPU warp actually used.
    if(h.hostVer>=1902 && r.reserved[0]==3u && b) {
        auto phase=[&](const char* name,const CapImg& x,int off) {
            const double dx=double(r.k[off])*x.dW,dy=double(r.k[off+4])*x.dH;
            if(x.dFrame==x.frame && x.dW && x.dH && fabs(dx)<=.7501 && fabs(dy)<=.7501)
                printf(" %s(%+.4f,%+.4f)",name,dx,dy);
            else printf(" %s(unknown)",name);
        };
        printf(" | applied depth offset px");
        phase("A",*a,11);phase("B",*b,31);
    }
    puts("");
}
static Score gTotGpu3; static int gRefs3 = 0, gChecked = 0;   // gChecked: references whose mirror is their mirror (audit 0018 note 6e)   // audit 2317 note 8: the GPU resolve 3 references summed apart
static int runFile(const char *path, const char *pngDir, int &refsOut, Score &totGpu, Score &totCpu, double &agreeMin) {
    FILE *f = fopen(path, "rb"); if (!f) { printf("%s: cannot open\n", path); return 1; }
    std::vector<uint8_t> b; int parts = 0;   // the host writes parts of at most 256 MiB: <path>, <path>.1, <path>.2 ...
    for (;; parts++) { if (parts) { f = fopen((std::string(path) + "." + std::to_string(parts)).c_str(), "rb"); if (!f) break; }
        fseek(f, 0, SEEK_END); const long sz = ftell(f); fseek(f, 0, SEEK_SET); const size_t o = b.size(); b.resize(o + (size_t)sz); if (fread(b.data() + o, 1, (size_t)sz, f) != (size_t)sz) { fclose(f); printf("%s: short read\n", path); return 1; } fclose(f); }
    size_t at = 0; auto take = [&](void *d, size_t n) { if (at + n > b.size()) return false; memcpy(d, b.data() + at, n); at += n; return true; };
    CapHdr h; if (!take(&h, sizeof h) || memcmp(h.magic, "GVAFWCAP", 8) || h.ver != 1) { printf("%s: not an AFW capture\n", path); return 1; }
    std::vector<Image> im(h.nImg); std::vector<CapRef> rf(h.nRef);
    for (auto &x : im) if (!take(&x.m, sizeof x.m)) return 1; for (auto &r : rf) if (!take(&r, sizeof r)) return 1;
    for (auto &x : im) { const size_t nc = (size_t)x.m.cW * x.m.cH; if (at + nc * bppOf(x.m.cFmt) > b.size() || !decode(x.m.cFmt, b.data() + at, nc, x.c)) { printf("%s: colour format %u not handled\n", path, x.m.cFmt); return 1; } at += nc * bppOf(x.m.cFmt);
        x.z.resize((size_t)x.m.zW * x.m.zH); if (!take(x.z.data(), x.z.size() * 4)) return 1; if (x.m.mvFmt) { const size_t nv = (size_t)x.m.mvW * x.m.mvH; if (x.m.mvFmt == 34 && x.m.mvBpp == 4 && at + nv * 4 <= b.size()) { x.mv.resize(nv * 2); const uint16_t *hp = (const uint16_t *)(b.data() + at); for (size_t i = 0; i < nv * 2; i++) x.mv[i] = h2f(hp[i]); } at += nv * x.m.mvBpp; } }
    printf("%s: host %u, %ux%u fmt %u, mode %u, afwOn %u, fixed eye %u, %u images, %u references%s\n", path, h.hostVer, h.texW, h.texH, h.texFmt, h.mode, h.afwOn, h.fixedEye, h.nImg, h.nRef, h.afwOn ? " (AFW on: A and T are one tick apart - biased)" : "");
    for (size_t i = 0; i < im.size(); i++) { printf("  img %zu: eye %u frame %u fence %llu depth %ux%u near %.3f flags %u ok %u\n", i, im[i].m.eye, im[i].m.frame, (unsigned long long)im[i].m.fence, im[i].m.dW, im[i].m.dH, im[i].m.dNear, im[i].m.flags, im[i].m.ok); printf("    pose p %.4f %.4f %.4f q %.4f %.4f %.4f %.4f mvSpan %u\n", im[i].m.pose.p[0], im[i].m.pose.p[1], im[i].m.pose.p[2], im[i].m.pose.q[0], im[i].m.pose.q[1], im[i].m.pose.q[2], im[i].m.pose.q[3], im[i].m.mvSpan); }
    { int bad = 0; for (size_t i = 0; i < im.size(); i++) if (!im[i].m.ok) bad++; if (bad) printf("  WARNING: %d of %zu images have ok 0 - their slot was overwritten while it was copied (no caphold): image and pose may not belong together; this capture cannot be scored (R3-4)\n", bad, im.size()); }
    for (size_t r = 0; r < rf.size(); r++) { const float *k = rf[r].k; auto dist = [](const float *a, const float *b) { return sqrtf((a[0]-b[0])*(a[0]-b[0]) + (a[1]-b[1])*(a[1]-b[1]) + (a[2]-b[2])*(a[2]-b[2])); }; auto ang = [](const float *a, const float *b) { float d = 0; for (int i = 0; i < 3; i++) d += a[4 + i] * b[4 + i] + a[8 + i] * b[8 + i] + a[12 + i] * b[12 + i]; return acosf(std::min(1.0f, std::max(-1.0f, (d - 1.0f) / 2.0f))) * 57.2958f; }; printf("  ref %zu: dst eye %d A img %d B img %d T img %d | A-D %.1f mm %.2f deg | B-D %.1f mm %.2f deg\n", r, rf[r].dstEye, rf[r].imgA, rf[r].imgB, rf[r].imgT, 1000.0f * dist(k, k + 40), ang(k, k + 40), 1000.0f * dist(k + 20, k + 40), ang(k + 20, k + 40)); }
    // 0.18.62 R3-5: the trailer (afwcapfmt.h CapTrailer + nRef x CapRefX) - the held source's two records, the model's reason, rule 2's grips
    using afwcap::CapRefX;
    const auto tail=afwcap::readTail(b,at,rf);
    const auto& rx=tail.records;
    if (!rx.empty()) for (size_t r = 0; r < rx.size(); r++) { const CapRefX &x = rx[r]; static const char *rn[7] = {"matrix", "XR: no anchor", "XR: basis", "XR: turn", "XR: eye", "XR: camera", "?"};
        const double dmm = 1000.0 * sqrt((x.bUsed.p[0] - x.bOwn.p[0]) * (x.bUsed.p[0] - x.bOwn.p[0]) + (x.bUsed.p[1] - x.bOwn.p[1]) * (x.bUsed.p[1] - x.bOwn.p[1]) + (x.bUsed.p[2] - x.bOwn.p[2]) * (x.bUsed.p[2] - x.bOwn.p[2]));
        double qd = 0, n1 = 0, n2 = 0; for (int i = 0; i < 4; i++) { qd += (double)x.bUsed.q[i] * x.bOwn.q[i]; n1 += (double)x.bUsed.q[i] * x.bUsed.q[i]; n2 += (double)x.bOwn.q[i] * x.bOwn.q[i]; } qd = fabs(qd) / sqrt(n1 * n2 > 0 ? n1 * n2 : 1.0);
        printf("  ref %zu records: held source used %s, %.2f mm / %.3f deg from its own published pose | rule 2 grips mask %u (reach %.1f m)\n", r, x.reason == 0xFFFFFFFFu ? "as published (resolve 1, no model)" : rn[std::min<uint32_t>(x.reason, 6)], dmm, 2.0 * acos(std::min(1.0, qd)) * 57.29578, x.gripMask, x.reach); }
    for(size_t i=0;i<rf.size();++i) describeAfwInput(i,h,rf[i],im);
    if (getenv("AFW_HDRONLY")) return 0;
    afwseed::PixelProbe probe;
    int traceReference = -1;
    if (const char *trace = getenv("AFW_S_TRACE")) {
        int used = 0;
        if (sscanf(trace, "%d,%d,%d,%d,%d,%d%n", &traceReference, &probe.x, &probe.y,
                   &probe.width, &probe.height, &probe.step, &used) != 6 || trace[used]
            || traceReference < 0 || size_t(traceReference) >= rf.size()) {
            puts("AFW_S_TRACE requires ref,x,y,width,height,step");
            return 1;
        }
        const auto &traceRef = rf[traceReference];
        const char *resolve = getenv("AFW_RESOLVE");
        if (probe.x < 0 || probe.y < 0 || probe.width <= 0 || probe.height <= 0 || probe.step <= 0
            || uint64_t(probe.x) + probe.width > traceRef.W || uint64_t(probe.y) + probe.height > traceRef.H
            || (1ull + (probe.width - 1) / probe.step) * (1ull + (probe.height - 1) / probe.step) > 4096
            || traceRef.reserved[0] != 3u || traceRef.reserved[1] || !resolve || atoi(resolve) != 3) {
            puts("AFW_S_TRACE needs AFW_RESOLVE=3, a layer-free stored resolve 3 and at most 4096 in-bounds samples");
            return 1;
        }
    }
    int rc = 0;
    for (size_t r = 0; r < rf.size(); r++) { if (getenv("AFW_K")) { const char *q = getenv("AFW_K"); int ix; float vv; int nn; while (sscanf(q, "%d=%f%n", &ix, &vv, &nn) == 2) { if (ix >= 0 && ix < 88) rf[r].k[ix] = vv; q += nn; if (*q == ',') q++; else break; } }   // research: constant overrides "idx=val,..."
        const CapRef &R = rf[r]; if (R.imgA < 0 || R.imgT < 0 || R.imgA >= (int)im.size() || R.imgT >= (int)im.size()) continue;
        const Image &A = im[R.imgA], &T = im[R.imgT]; const Image *B = R.hasB && R.imgB >= 0 ? &im[R.imgB] : nullptr;
        std::vector<float> gpu; if (at + (size_t)R.W * R.H * bppOf(R.fmt) > b.size() || !decode(R.fmt, b.data() + at, (size_t)R.W * R.H, gpu)) { printf("  ref %zu: output format %u not handled\n", r, R.fmt); return 1; } at += (size_t)R.W * R.H * bppOf(R.fmt);
        if (traceReference >= 0 && int(r) != traceReference) continue;
        const bool okAll = A.m.ok && T.m.ok && (!B || B->m.ok);
        if (getenv("AFW_LATE_ONLY")) { if (B) { Src sb2; sb2.c = {(int)B->m.cW, (int)B->m.cH, B->c.data()}; sb2.d = {(int)B->m.zW, (int)B->m.zH, B->z.data()}; lateRef(T, *B, sb2, lsbOf(R.fmt), okAll, pngDir, r); } continue; }   // S6: only the late warp's score
        Src sa; sa.c = {(int)A.m.cW, (int)A.m.cH, A.c.data()}; sa.d = {(int)A.m.zW, (int)A.m.zH, A.z.data()}; Src sb; if (B) { sb.c = {(int)B->m.cW, (int)B->m.cH, B->c.data()}; sb.d = {(int)B->m.zW, (int)B->m.zH, B->z.data()}; }
        if (getenv("AFW_KDUMP")) printf("    k: prm %.3f %.3f %.3f %.3f | prm2 %.3f %.3f %.3f %.3f | prm3 %.3f %.3f %.3f %.3f | prm4 %.3f %.3f %.3f %.3f | sz %.0f %.0f %.0f %.0f sz2 %.0f %.0f\n", R.k[68], R.k[69], R.k[70], R.k[71], R.k[72], R.k[73], R.k[74], R.k[75], R.k[76], R.k[77], R.k[78], R.k[79], R.k[80], R.k[81], R.k[82], R.k[83], R.k[60], R.k[61], R.k[62], R.k[63], R.k[64], R.k[65]);
        Out o; warp(R.k, sa, B ? &sb : nullptr, o); if (getenv("AFW_PYR")) { PyrStats ps0; pyrFill(o, ps0); } if (getenv("AFW_CAS")) casSharpen(o, (float)atof(getenv("AFW_CAS")), getenv("AFW_CASM") ? atoi(getenv("AFW_CASM")) : 3); if (getenv("AFW_SEAM")) seamFeather(o, (float)atof(getenv("AFW_SEAM"))); if (getenv("AFW_EAA")) edgeAA(o, (float)atof(getenv("AFW_EAA")));   // 0.18.36 the host's hole pyramid (captures from host 0.18.36+)
        const float lsb = lsbOf(R.fmt); uint64_t ok3 = 0, ok1 = 0; double mad = 0; uint64_t bySrc[5] = {0}, badSrc[5] = {0}; const size_t n = (size_t)R.W * R.H;
        for (size_t i = 0; i < n; i++) { float m = 0; for (int k = 0; k < 3; k++) { const float d = fabsf(quant(o.c[3 * i + k], lsb) - gpu[3 * i + k]); m = std::max(m, d); mad += d; }
            const int s = std::min<int>(o.src[i], 4); bySrc[s]++; if (m <= 3.01f * lsb) ok3++; else badSrc[s]++; if (m <= 1.01f * lsb) ok1++; }
        const unsigned gRes = R.reserved[0] ? R.reserved[0] : 1u, gLay = R.reserved[1];   // 0.18.58 R3-5: which resolve drew the stored GPU output, and whether the game's hero layer was in it (0.18.60: 2 = the layer's record changed while drawn)
        const double agree = 100.0 * ok3 / n; if (gRes == 1u && !gLay) { agreeMin = std::min(agreeMin, agree); gChecked++; }   // audit 2317 note 8: only where the resolve 1 mirror IS the mirror
        if (!okAll) printf("  INVALID REFERENCE %zu: an input image was overwritten while the capture read it (torn) - its scores below mean nothing\n", r);
        if (gLay == 2u) printf("  WARNING ref %zu: the game's hero layer was overwritten while this reference was drawn (torn) - its hero texels mean nothing\n", r);
        if (agree < 98.0 && gRes == 1u && !gLay) printf("  INVALID REFERENCE %zu: the CPU mirror reproduces the GPU warp on only %.2f %% of pixels (need >= 98 %%) - the CPU settings do not match the capturing host, or the inputs are bad\n", r, agree);
        if (gRes != 1u || gLay) printf("  ref %zu: the stored GPU output is resolve %u%s - the CPU resolve 1 mirror (no hero layer) is not its mirror (agreement %.2f %%, not a check)\n", r, gRes, gLay ? " WITH the game's hero layer" : "", agree);
        Regions G; regions(Dep{(int)T.m.zW, (int)T.m.zH, T.z.data()}, (int)T.m.dW, (int)T.m.dH, T.m.dNear, (int)R.W, (int)R.H, G);
        const Score sg = score(gpu.data(), T.c.data(), G, lsb), sc = score(o.c.data(), T.c.data(), G, lsb);
        printf("  ref %zu: eye %d from eye %u (frame %u), own image %s%s | GPU = resolve %u%s\n", r, R.dstEye, A.m.eye, A.m.frame, B ? "yes" : "none", okAll ? "" : "  [an input was overwritten while read - not counted]", gRes, gLay ? " + hero layer" : "");
        printf("    CPU vs GPU: %.3f %% of pixels within 3 LSB (%.3f %% within 1), mean |diff| %.4f LSB; mismatches by source A/B/stretch/Bunwarped/trans: %llu/%llu/%llu/%llu/%llu of %llu/%llu/%llu/%llu/%llu\n", agree, 100.0 * ok1 / n, mad / (3.0 * n) / lsb,
            (unsigned long long)badSrc[0], (unsigned long long)badSrc[1], (unsigned long long)badSrc[2], (unsigned long long)badSrc[3], (unsigned long long)badSrc[4], (unsigned long long)bySrc[0], (unsigned long long)bySrc[1], (unsigned long long)bySrc[2], (unsigned long long)bySrc[3], (unsigned long long)bySrc[4]);
        printf("    ghost GPU: near %.3f (%llu px)  edge %.3f (%llu px)  all %.3f  | floor %.3f (far, off the edges)\n", sg.mean(R_NEAR), (unsigned long long)sg.n[R_NEAR], sg.mean(R_EDGE), (unsigned long long)sg.n[R_EDGE], sg.mean(R_ALL), sg.mean(R_FLOOR));
        printf("    ghost CPU: near %.3f  edge %.3f  all %.3f  | floor %.3f\n", sc.mean(R_NEAR), sc.mean(R_EDGE), sc.mean(R_ALL), sc.mean(R_FLOOR));
        // audit 1705 note 5: NEAR / EDGE / ALL split by T's own hero texels (bit 5, when T carries the drawn mask) - the world apart from Jin's arms
        std::vector<uint8_t> heroT; const bool tHero = (T.m.flags & 16u) != 0u; if (tHero) { heroT.assign(n, 0); for (int y = 0; y < (int)R.H; y++) for (int x = 0; x < (int)R.W; x++) { const int tx = std::min(x * (int)T.m.dW / (int)R.W, (int)T.m.dW - 1), ty = std::min(y * (int)T.m.dH / (int)R.H, (int)T.m.dH - 1); heroT[(size_t)y * R.W + x] = (T.z[(size_t)ty * T.m.zW + tx] & 32u) != 0u; } }
        auto split = [&](const char *nm, const float *img) { if (!tHero) return; Regions Gw = G, Gh = G; for (size_t i = 0; i < n; i++) { if (heroT[i]) { Gw.nearM[i] = 0; Gw.edge[i] = 0; } else { Gh.nearM[i] = 0; Gh.edge[i] = 0; } }
            const Score sw = score(img, T.c.data(), Gw, lsb), sh = score(img, T.c.data(), Gh, lsb); uint64_t nh = 0; for (size_t i = 0; i < n; i++) nh += heroT[i];
            printf("    SPLIT %-10s world (T's hero texels out): near %.3f edge %.3f | hero texels only (%llu px): near %.3f edge %.3f\n", nm, sw.mean(R_NEAR), sw.mean(R_EDGE), (unsigned long long)nh, sh.mean(R_NEAR), sh.mean(R_EDGE)); };
        split("GPU", gpu.data());
        if (B && getenv("AFW_RESOLVE") && atoi(getenv("AFW_RESOLVE")) == 3) {   // N-AFW-2 (plan 0c): seed maps + the guide's ladder, CPU reference
            afwseed::SCfg scf; if (R.reserved[3]==0x50335231u) { scf.disabled=R.reserved[4]; scf.worldColorFootprint=scf.enabled(afw_live::WorldColorFootprint); } if (const char* mask=getenv("AFW_S_DISABLED")) { scf.disabled=(uint32_t)strtoul(mask,nullptr,0); scf.worldColorFootprint=scf.enabled(afw_live::WorldColorFootprint); } if (const char* v=getenv("AFW_S_WORLD_COLOR_FOOTPRINT")) scf.worldColorFootprint=atoi(v)!=0; if (!rx.empty() && r < rx.size() && rx[r].reserved[2] == 0x52333838u) { scf.grid = (int)rx[r].reserved[0]; memcpy(&scf.early, &rx[r].reserved[1], 4); }   /* 0.18.70: as the capture ran (R3-8 grid / early-out); the env below overrides */ if (getenv("AFW_S_EARLY")) scf.early = (float)atof(getenv("AFW_S_EARLY")); scf.vrs = getenv("AFW_S_VRS") != nullptr;   /* 0.18.67 R3-8 afw_r3_early_px */ if (getenv("AFW_S_GRID")) scf.grid = atoi(getenv("AFW_S_GRID")); if (getenv("AFW_S_TOL")) scf.tolMul = (float)atof(getenv("AFW_S_TOL")); if (getenv("AFW_S_STALE")) scf.staleTol = (float)atof(getenv("AFW_S_STALE"));
            if (getenv("AFW_S_NORULE2")) scf.rule2 = false; if (getenv("AFW_S_NORULE4")) scf.rule4 = false; if (getenv("AFW_S_NORULE7")) scf.rule7 = false; if (getenv("AFW_S_NORESCUE")) scf.rescue = false; if (getenv("AFW_S_FRESHFIRST")) scf.freshFirst = true; if (getenv("AFW_S_FARR")) scf.farR = atoi(getenv("AFW_S_FARR")); if (getenv("AFW_S_BLEND")) scf.blend = true; if (getenv("AFW_S_BAND")) scf.bandM = (float)atof(getenv("AFW_S_BAND")); if (getenv("AFW_S_REFINE")) scf.refine = atoi(getenv("AFW_S_REFINE")); if (getenv("AFW_S_OFF")) scf.off = atoi(getenv("AFW_S_OFF"));   /* R3-4: the negative controls on real captures (afwseed SCfg::off: bit r rule r, 512 the stale test) */
            const bool noHero = getenv("AFW_S_NOHERO") != nullptr;   // 0.18.66 audit 0214 FIX 7: the same images without their drawn mask = the 0.6 m band (band against mask on one capture)
            const bool hA = !noHero && (A.m.flags & 16u) != 0u, hB = !noHero && (B->m.flags & 16u) != 0u;   // GV_SLOT_HEROBIT (16)
            Mv VS; float fS = 0.0f; if (!B->mv.empty() && getenv("AFW_S_MV")) { VS.w = (int)B->m.mvW; VS.h = (int)B->m.mvH; VS.p = B->mv.data(); fS = ((float)(int)(T.m.frame - B->m.frame) / 2.0f) / (B->m.mvSpan ? (float)B->m.mvSpan : 1.0f); }
            afwseed::GripT gt; if (!rx.empty() && gRes == 3u && rx[r].gripMask) { const CapRefX &x = rx[r]; gt.mask = x.gripMask; gt.reach = x.reach; memcpy(gt.q, x.gq, sizeof gt.q); memcpy(gt.a, x.ga, sizeof gt.a); memcpy(gt.b, x.gb, sizeof gt.b); }   // 0.18.62 the capture's grips
            if(R.reserved[5]==afwcap::ownershipTag)scf.ownership=R.reserved[6]&15u;
            if(const char* v=getenv("AFW_S_OWNERSHIP"))scf.ownership=strtoul(v,nullptr,0)&15u;
            afw_surface::Pair material{};
            if(scf.ownership&8u) {
                if(okAll && hA && hB && (A.m.flags&8u) && (R.reserved[2]&1u) &&
                   scf.enabled(afw_live::MovingWorld) &&
                   afwcap::restoreMaterial(tail,r,R,getenv("AFW_S_AGE_MS"),material)) {
                    scf.material=&material;
                    scf.surfaceAgeMs=material.j[0].h[3];
                } else scf.ownership&=~8u;
            }
            // Older captures lack a fixed-shot decision. A raw XR pose
            // match alone cannot recover it after a camera discontinuity.
            if(!scf.ownership && R.reserved[7]==afwcap::fixedActorTag && okAll && hA && hB &&
               R.reserved[0]==3 && !R.reserved[1] && R.hasB && r<tail.material.size() &&
               r<tail.records.size() && tail.records[r].reason==0 && !tail.records[r].gripMask) {
                scf.fixedActor=true;
                scf.material=&tail.material[r];
            }
            scf.edgeRefine=h.hostVer>=1891; scf.handsStill=h.hostVer>=1890 && !rx.empty() && rx[r].reserved[3]!=0; scf.safeFill = h.hostVer >= 1889; scf.worldEdges = h.hostVer >= 1887; if(const char* v=getenv("AFW_S_WORLD_EDGES")) scf.worldEdges=atoi(v)!=0; scf.heldMoveBit = h.hostVer >= 1886 && (R.reserved[2] & 1u); Out os; afwseed::SStats ss;
            const bool traceThis = int(r) == traceReference;
            afwseed::warpS(R.k, sa, sb, hA, hB, scf, os, ss, VS.w ? &VS : nullptr, fS, gt.mask ? &gt : nullptr,
                           traceThis && okAll ? &probe : nullptr);
            if(scf.material)printf("    RESOLVE3 material age %.3f ms, relit %llu pixels\n",scf.surfaceAgeMs,(unsigned long long)ss.relit);
            const Score s3 = score(os.c.data(), T.c.data(), G, lsb);
            if (gRes == 3u && gLay && tHero) {   // audit 0018 note 6c: with the layer the hands are the layer's; the agreement over T's non-hero texels is the mirror's check there
                uint64_t k3 = 0, nn = 0; for (size_t i = 0; i < n; i++) { if (heroT[i]) continue; nn++; float m = 0; for (int q = 0; q < 3; q++) m = std::max(m, fabsf(quant(os.c[3 * i + q], lsb) - gpu[3 * i + q])); if (m <= 3.01f * lsb) k3++; }
                printf("    RESOLVE3 CPU mirror vs the stored GPU resolve 3 + layer, T's non-hero texels only: %.3f %% of %llu within 3 LSB (not a guard)\n", nn ? 100.0 * k3 / nn : 0.0, (unsigned long long)nn); }
            if (gRes == 3u && !gLay) {   // audit 2317 FIX 1: the stored GPU resolve 3 against its CPU mirror (afwseed), the same >= 98 % guard as resolve 1
                uint64_t k3 = 0; for (size_t i = 0; i < n; i++) { float m = 0; for (int q = 0; q < 3; q++) m = std::max(m, fabsf(quant(os.c[3 * i + q], lsb) - gpu[3 * i + q])); if (m <= 3.01f * lsb) k3++; }
                const double a3 = 100.0 * k3 / n; agreeMin = std::min(agreeMin, a3); gChecked++;
                if (traceThis && a3 >= 98.0 && !probe.samples.empty()) {
                    printPixelEvidence(probe, R, sa, sb, T, os, gpu, r, lsb);
                } else if (traceThis) {
                    probe.samples.clear();
                }
                printf("    RESOLVE3 CPU mirror vs the stored GPU resolve 3: %.3f %% of pixels within 3 LSB%s\n", a3, a3 < 98.0 ? " - INVALID (need >= 98 %): the mirror does not reproduce this GPU output" : ""); }
            printf("    RESOLVE3 inputs: fences A %llu B %llu T %llu (A %s T), B-T %.1f mm, held motion %s\n", (unsigned long long)A.m.fence, (unsigned long long)B->m.fence, (unsigned long long)T.m.fence, A.m.fence < T.m.fence ? "before" : "after", 1000.0 * sqrt(pow(B->m.pose.p[0] - T.m.pose.p[0], 2) + pow(B->m.pose.p[1] - T.m.pose.p[1], 2) + pow(B->m.pose.p[2] - T.m.pose.p[2], 2)), VS.w ? "poses + vectors" : "poses only");
            printf("    RESOLVE3 refinement: %.3f maps per pixel (early-out %.2f px)\n", ss.px ? (double)ss.maps / (double)ss.px : 0.0, scf.early); { const double P = ss.px ? (double)ss.px : 1.0; printf("    RESOLVE3 compose profile (per pixel): maps F main %.3f H main %.3f | rescue tried F %.3f H %.3f, its maps F %.3f H %.3f, taken F %.4f H %.4f | stale tests %.3f | mesh cells grid 4 %llu grid 2 %llu\n", ss.mapsMain[0] / P, ss.mapsMain[1] / P, ss.resTry[0] / P, ss.resTry[1] / P, ss.mapsRes[0] / P, ss.mapsRes[1] / P, ss.resWin[0] / P, ss.resWin[1] / P, ss.staleTests / P, (unsigned long long)ss.cells4, (unsigned long long)ss.cells2); } printf("    ghost RESOLVE3 (seed maps + ladder): near %.3f  edge %.3f  all %.3f  | floor %.3f   (hero bit A %d B %d; seeds F %llu H %llu, sheets %llu; rescued %llu, stale %llu)\n", s3.mean(R_NEAR), s3.mean(R_EDGE), s3.mean(R_ALL), s3.mean(R_FLOOR), (int)hA, (int)hB,
                (unsigned long long)ss.seeds[0], (unsigned long long)ss.seeds[1], (unsigned long long)ss.sheetSeeds, (unsigned long long)ss.rescued, (unsigned long long)ss.stale);
            static const char *cn[8] = {"F hand color", "H world", "F world", "H fallback", "H hand color (matched or unseen)", "fill", "near-miss", "none"}; double e3[8] = {}, e1[8] = {}; uint64_t c3[8] = {}, ce[8] = {}, tot = 0;
            auto er = [&](const float *w, size_t i) { return (fabsf(quant(w[3 * i], lsb) - T.c[3 * i]) + fabsf(quant(w[3 * i + 1], lsb) - T.c[3 * i + 1]) + fabsf(quant(w[3 * i + 2], lsb) - T.c[3 * i + 2])) * (255.0f / 3.0f); };
            for (size_t i = 0; i < n; i++) { const int q = std::min<int>(os.src[i], 7); c3[q]++; if (!G.edge[i]) continue; e3[q] += er(os.c.data(), i); e1[q] += er(o.c.data(), i); ce[q]++; tot++; }
            split("RESOLVE3", os.c.data());
            printf("    RESOLVE3 classes (share of pixels | edge px share, resolve 3 vs resolve 1 edge error there):");
            for (int q = 0; q < 8; q++) if (c3[q]) printf(" [%s] %.1f%% | %.1f%% %.2f vs %.2f;", cn[q], 100.0 * c3[q] / n, 100.0 * ce[q] / std::max<uint64_t>(1, tot), ce[q] ? e3[q] / ce[q] : 0.0, ce[q] ? e1[q] / ce[q] : 0.0);
            printf("\n");
            if (pngDir) { std::string base = std::string(pngDir) + "/" + std::to_string(r) + "_S"; png(base + ".png", R.W, R.H, os.c.data()); std::vector<float> mk((size_t)R.W * R.H * 3);
                static const float tc[8][3] = {{0, 0.8f, 0}, {0.5f, 0.5f, 0.5f}, {0.1f, 0.3f, 1}, {1, 0.1f, 0.1f}, {1, 1, 0}, {1, 0, 1}, {0, 1, 1}, {0, 0, 0}};
                for (size_t i = 0; i < n; i++) { const int q = std::min<int>(os.src[i], 7); for (int c = 0; c < 3; c++) mk[3 * i + c] = q == 1 ? os.c[3 * i + c] : 0.5f * os.c[3 * i + c] + 0.5f * tc[q][c]; } png(base + "_tint.png", R.W, R.H, mk.data()); }
        }
        if (B && !B->mv.empty()) {   // W2 (0.18.32 captures): the same CPU warp plus the temporal source (B moved forward by its own vectors)
            Mv V; V.w = (int)B->m.mvW; V.h = (int)B->m.mvH; V.p = B->mv.data(); TCfg tc; tc.span = B->m.mvSpan ? (float)B->m.mvSpan : 1.0f; tc.ticks = (float)(int)(T.m.frame - B->m.frame) / 2.0f;
            if (getenv("AFW_T_NEAR")) tc.nearM = (float)atof(getenv("AFW_T_NEAR")); if (getenv("AFW_T_IGN")) tc.ignorePx = (float)atof(getenv("AFW_T_IGN")); if (getenv("AFW_T_SCALE")) tc.ticks *= (float)atof(getenv("AFW_T_SCALE")); tc.dilMv = getenv("AFW_T_NODIL") == nullptr; tc.subTex = getenv("AFW_T_SUB") != nullptr; tc.clampT = getenv("AFW_T_CLAMP") != nullptr;
            Out ot; TStats ts; warpT(R.k, sa, sb, V, tc, ot, ts); if (getenv("AFW_PYR")) { PyrStats ps2; pyrFill(ot, ps2, atoi(getenv("AFW_PYR")), getenv("AFW_PYR_S") != nullptr); printf("    pyramid fill: %llu px\n", (unsigned long long)ps2.filled); } if (getenv("AFW_CAS")) casSharpen(ot, (float)atof(getenv("AFW_CAS")), getenv("AFW_CASM") ? atoi(getenv("AFW_CASM")) : 3); if (getenv("AFW_SEAM")) seamFeather(ot, (float)atof(getenv("AFW_SEAM"))); if (getenv("AFW_EAA")) edgeAA(ot, (float)atof(getenv("AFW_EAA"))); const Score st = score(ot.c.data(), T.c.data(), G, lsb); if (getenv("AFW_PROBE") && r == 0) { int px0, py0; if (sscanf(getenv("AFW_PROBE"), "%d,%d", &px0, &py0) == 2) for (int dy = -8; dy <= 8; dy += 8) for (int dx = -16; dx <= 16; dx += 8) { const int px = px0 + dx, py = py0 + dy; if(px<0 || py<0 || px>=(int)R.W || py>=(int)R.H) continue; const size_t i = (size_t)py * R.W + px; const float dz = ot.d[i]; const size_t ti2 = (size_t)(py * T.m.zH / R.H) * T.m.zW + (size_t)(px * T.m.zW / R.W); printf("    PROBE %d,%d src %d depth %.5f (%.2f m) truth depth %.5f (%.2f m) col %.3f %.3f %.3f truth %.3f %.3f %.3f\n", px, py, ot.src[i], dz, dz > 0 ? 0.1f / dz : 0.0f, asF(T.z[ti2]), asF(T.z[ti2]) > 0 ? T.m.dNear / asF(T.z[ti2]) : 0.0f, ot.c[3*i], ot.c[3*i+1], ot.c[3*i+2], T.c[3*i], T.c[3*i+1], T.c[3*i+2]); } } if (getenv("AFW_SRCERR")) { double es[8] = {0}; uint64_t ns[8] = {0}, ne[8] = {0}; double ee[8] = {0}; for (size_t i = 0; i < (size_t)R.W * R.H; i++) { const int sx = std::min<int>(ot.src[i], 7); const float e = (fabsf(quant(ot.c[3 * i], lsb) - T.c[3 * i]) + fabsf(quant(ot.c[3 * i + 1], lsb) - T.c[3 * i + 1]) + fabsf(quant(ot.c[3 * i + 2], lsb) - T.c[3 * i + 2])) * (255.0f / 3.0f); es[sx] += e; ns[sx]++; if (G.edge[i]) { ee[sx] += e; ne[sx]++; } }
                printf("    by source (px, mean err, share of all err | edge px, mean):"); double tot = 0; for (int q = 0; q < 8; q++) tot += es[q]; for (int q = 0; q < 8; q++) if (ns[q]) printf(" [%d] %llu %.2f %.1f%% | %llu %.2f", q, (unsigned long long)ns[q], es[q] / ns[q], 100.0 * es[q] / tot, (unsigned long long)ne[q], ne[q] ? ee[q] / ne[q] : 0.0); printf("\n"); }
            if (getenv("AFW_RESOLVE") && atoi(getenv("AFW_RESOLVE")) == 2) {   // 0.18.48 N-AFW-2: the gather resolve (afwref::warpG) on the same inputs
                GCfg gc; gc.ticks = tc.ticks; gc.span = tc.span; if (getenv("AFW_G_ITERS")) gc.iters = atoi(getenv("AFW_G_ITERS")); if (getenv("AFW_G_TOLB")) gc.tolB = (float)atof(getenv("AFW_G_TOLB")); if (getenv("AFW_G_TOLA")) gc.tolA = (float)atof(getenv("AFW_G_TOLA"));
                if (getenv("AFW_G_HOLER")) gc.holeR = atoi(getenv("AFW_G_HOLER")); if (getenv("AFW_G_STEPS")) gc.maxSteps = atoi(getenv("AFW_G_STEPS")); if (getenv("AFW_G_NOB")) gc.useB = false; if (getenv("AFW_G_NOA")) gc.useA = false; if (getenv("AFW_G_NOCHECK")) gc.checkA = false; if (getenv("AFW_G_STILL")) gc.stillPx = (float)atof(getenv("AFW_G_STILL")); if (getenv("AFW_G_PLAIN")) gc.plainBil = true; if (getenv("AFW_G_DBG")) g_gDbg = 1; if (getenv("AFW_G_ROWFILL")) gc.rowFill = true; if (getenv("AFW_G_TOLAB")) gc.tolAB = (float)atof(getenv("AFW_G_TOLAB")); if (getenv("AFW_G_KEEPPX")) gc.keepPx = (float)atof(getenv("AFW_G_KEEPPX")); if (getenv("AFW_G_MAPR")) gc.mapR = atoi(getenv("AFW_G_MAPR")); if (getenv("AFW_G_HANDM")) gc.handM = (float)atof(getenv("AFW_G_HANDM"));
                Out og; GStats gs; warpG(R.k, sa, &sb, V, gc, og, gs); const Score s2 = score(og.c.data(), T.c.data(), G, lsb);
                printf("    ghost RESOLVE2: near %.3f  edge %.3f  all %.3f  | floor %.3f   (pixels %llu: own image + vectors %llu, other eye %llu (sky %llu), row fill %llu, A at infinity %llu, stale old texels %llu; march steps %.1f / px)\n", s2.mean(R_NEAR), s2.mean(R_EDGE), s2.mean(R_ALL), s2.mean(R_FLOOR),
                    (unsigned long long)gs.px, (unsigned long long)gs.fromB, (unsigned long long)gs.fromA, (unsigned long long)gs.sky, (unsigned long long)gs.row, (unsigned long long)gs.inf, (unsigned long long)gs.stale, gs.px ? (double)gs.steps / (double)gs.px : 0.0);
                if (getenv("AFW_G_SPLIT")) {   // audit 0619 note 7: EDGE error and pixel share by where resolve 2 took the pixel, against resolve 1 (this run's CPU+temporal output) on the same pixels
                    const char *nm[11] = {"", "", "", "", "", "", "old image", "A", "hole: A bg / old static", "A at infinity", "resolve 1 (hands)"}; double e2[11] = {}, e1[11] = {}; uint64_t c[11] = {}, tot = 0;
                    auto er = [&](const float *w, size_t i) { return (fabsf(quant(w[3 * i], lsb) - T.c[3 * i]) + fabsf(quant(w[3 * i + 1], lsb) - T.c[3 * i + 1]) + fabsf(quant(w[3 * i + 2], lsb) - T.c[3 * i + 2])) * (255.0f / 3.0f); };
                    for (size_t i = 0; i < (size_t)R.W * R.H; i++) { if (!G.edge[i]) continue; const int sx = og.src[i] <= 10 ? og.src[i] : 0; e2[sx] += er(og.c.data(), i); e1[sx] += er(ot.c.data(), i); c[sx]++; tot++; }
                    for (int q = 6; q <= 10; q++) if (c[q]) printf("    RESOLVE2 EDGE split: %-26s %5.1f %% of edge px | resolve 2 %.3f vs resolve 1 %.3f (sum share of the difference %+.1f %%)\n", nm[q], 100.0 * c[q] / std::max<uint64_t>(1, tot), e2[q] / c[q], e1[q] / c[q], 100.0 * (e2[q] - e1[q]) / std::max(1.0, [&] { double t = 0; for (int z = 6; z <= 10; z++) t += e1[z]; return t; }())); }
                if (pngDir) { std::string base = std::string(pngDir) + "/" + std::to_string(r) + "_G"; png(base + ".png", R.W, R.H, og.c.data()); std::vector<float> mk((size_t)R.W * R.H * 3); for (size_t i = 0; i < (size_t)R.W * R.H; i++) { const int sx = og.src[i]; const float v[4][3] = {{0, 0.6f, 0}, {0.8f, 0.2f, 0.2f}, {1, 1, 0}, {0, 0, 1}}; const int q = sx == 6 ? 0 : sx == 7 ? 1 : sx == 8 ? 2 : 3; for (int c2 = 0; c2 < 3; c2++) mk[3 * i + c2] = v[q][c2]; } png(base + "_src.png", R.W, R.H, mk.data()); } }
            printf("    ghost CPU+temporal: near %.3f  edge %.3f  all %.3f  | floor %.3f   (ticks %.1f / span %.1f, near %.2f m; B texels splatted %llu, moved %llu; pixels taken %llu: holes %llu, near %llu)\n", st.mean(R_NEAR), st.mean(R_EDGE), st.mean(R_ALL), st.mean(R_FLOOR), tc.ticks, tc.span, tc.nearM,
                (unsigned long long)ts.splat, (unsigned long long)ts.moved, (unsigned long long)ts.used, (unsigned long long)ts.usedHole, (unsigned long long)ts.usedNear);
            split("R1+temp", ot.c.data());
            if (pngDir) { std::string base = std::string(pngDir) + "/" + std::to_string(r) + "_T"; png(base + ".png", R.W, R.H, ot.c.data()); std::vector<float> mk((size_t)R.W * R.H * 3); for (size_t i = 0; i < (size_t)R.W * R.H; i++) { const int sx = ot.src[i]; const float v[8][3] = {{0.3f,0.3f,0.3f},{0,0.5f,0},{0,0,1},{0,0,0.5f},{1,0,1},{1,1,0},{0,1,1},{1,0.5f,0}}; for (int q = 0; q < 3; q++) mk[3 * i + q] = v[std::min(sx, 7)][q]; } png(base + "_src.png", R.W, R.H, mk.data()); png(base + "_truth.png", R.W, R.H, T.c.data()); } }
        else if (B) printf("    (no motion vectors in this capture: no temporal score)\n");
        if (getenv("AFW_W3")) {   // W3 (STEREO_MASTER_PLAN): the fixed-eye path - no native previous image of this eye; the source eye's own previous image (with its vectors) instead
            const Image *P = nullptr; for (const Image &x : im) if (x.m.eye == A.m.eye && x.m.frame < A.m.frame && !x.mv.empty() && (!P || x.m.frame > P->m.frame)) P = &x;
            if (!P) printf("    W3: no earlier image of eye %u with vectors in the capture\n", A.m.eye);
            else { float k3[88]; memcpy(k3, R.k, sizeof k3); lateCam(k3 + 20, P->m, P->m.dNear); k3[66] = (float)P->m.dW; k3[67] = (float)P->m.dH; k3[70] = 1.0f;
                Src sp; sp.c = {(int)P->m.cW, (int)P->m.cH, P->c.data()}; sp.d = {(int)P->m.zW, (int)P->m.zH, P->z.data()}; Mv V; V.w = (int)P->m.mvW; V.h = (int)P->m.mvH; V.p = P->mv.data();
                TCfg tc; tc.span = P->m.mvSpan ? (float)P->m.mvSpan : 1.0f; tc.ticks = (float)(int)(A.m.frame - P->m.frame) / 2.0f; if (getenv("AFW_T_NEAR")) tc.nearM = (float)atof(getenv("AFW_T_NEAR"));
                Out on; warp(k3, sa, nullptr, on); const Score s0 = score(on.c.data(), T.c.data(), G, lsb);
                Out os; warp(k3, sa, &sp, os); const Score s1 = score(os.c.data(), T.c.data(), G, lsb);
                Out ot; TStats ts; warpT(k3, sa, sp, V, tc, ot, ts); const Score s2 = score(ot.c.data(), T.c.data(), G, lsb);
                Out orp = ot; DibrStats ds; dibrRules(K{k3}, orp, ds, getenv("AFW_W3_REACH") ? atoi(getenv("AFW_W3_REACH")) : 8, getenv("AFW_W3_FLIP") != nullptr); const Score s3 = score(orp.c.data(), T.c.data(), G, lsb);
                printf("    W3 fixed eye (B = eye %u frame %u): A only near %.3f edge %.3f all %.3f | + B spatial near %.3f edge %.3f all %.3f | + temporal near %.3f edge %.3f all %.3f | + DIBR rules near %.3f edge %.3f all %.3f  (rules: %llu stabilised, %llu repaired)\n",
                    P->m.eye, P->m.frame, s0.mean(R_NEAR), s0.mean(R_EDGE), s0.mean(R_ALL), s1.mean(R_NEAR), s1.mean(R_EDGE), s1.mean(R_ALL), s2.mean(R_NEAR), s2.mean(R_EDGE), s2.mean(R_ALL), s3.mean(R_NEAR), s3.mean(R_EDGE), s3.mean(R_ALL), (unsigned long long)ds.stab, (unsigned long long)ds.repair);
                if (pngDir) { std::string base = std::string(pngDir) + "/" + std::to_string(r) + "_W3"; png(base + "_t.png", R.W, R.H, ot.c.data()); png(base + "_dibr.png", R.W, R.H, orp.c.data()); } } }
        if (B && getenv("AFW_LATE")) lateRef(T, *B, sb, lsb, okAll, pngDir, r);
        if (okAll && gRes == 1u) { for (int k = 0; k < 4; k++) { totGpu.sum[k] += sg.sum[k]; totGpu.n[k] += sg.n[k]; totCpu.sum[k] += sc.sum[k]; totCpu.n[k] += sc.n[k]; } refsOut++; }   // audit 2317 note 8: totals per GPU resolve, the CPU mirror once per inputs
        else if (okAll) { for (int k = 0; k < 4; k++) { gTotGpu3.sum[k] += sg.sum[k]; gTotGpu3.n[k] += sg.n[k]; } gRefs3++; }
        if (pngDir) { std::string base = std::string(pngDir) + "/" + std::to_string(r) + "_"; const char *nm = strrchr(path, '/'); base += nm ? nm + 1 : path;
            png(base + "_gpu.png", R.W, R.H, gpu.data()); png(base + "_cpu.png", R.W, R.H, o.c.data()); png(base + "_truth.png", (int)T.m.cW, (int)T.m.cH, T.c.data()); png(base + "_A.png", (int)A.m.cW, (int)A.m.cH, A.c.data());
            std::vector<float> e(n * 3); for (size_t i = 0; i < n; i++) { float d = 0; for (int k = 0; k < 3; k++) d += fabsf(gpu[3 * i + k] - T.c[3 * i + k]); d = std::min(1.0f, d * 2.0f); e[3 * i] = d; e[3 * i + 1] = G.edge[i] ? 0.25f : 0; e[3 * i + 2] = G.nearM[i] ? 0.25f : 0; } png(base + "_err.png", R.W, R.H, e.data()); } }
    if (traceReference >= 0 && probe.samples.empty()) {
        puts("AFW_S_TRACE did not observe a coherent selected reference");
        return 1;
    }
    return rc; }
// ---- the synthetic checks (afwref against analytic renders: identity, stereo with / without the own image) ----
struct Cam { float q[4]; float p[3]; float fov[4]; float nearM; };
static void camK(float *k, const Cam &c) { const float x = c.q[0], y = c.q[1], z = c.q[2], w = c.q[3]; float r[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)}, {2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)}, {2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)}};
    k[0] = c.p[0]; k[1] = c.p[1]; k[2] = c.p[2]; k[3] = c.nearM; for (int i = 0; i < 3; i++) { for (int j = 0; j < 3; j++) k[4 + 4 * i + j] = r[i][j]; k[7 + 4 * i] = 0; } for (int i = 0; i < 4; i++) k[16 + i] = tanf(c.fov[i]); }
// the scene: a textured wall at z = -4 and a box face (0.5 x 0.5 m) at z = -0.6 in front of the origin (LOCAL space: -z forward)
static bool trace(const float o[3], const float d[3], float &t, float rgb[3]) {
    const float tb = (-0.6f - o[2]) / d[2]; if (tb > 0) { const float x = o[0] + d[0] * tb, y = o[1] + d[1] * tb; if (fabsf(x - 0.05f) < 0.25f && fabsf(y) < 0.25f) { t = tb; const float s = 0.5f + 0.5f * sinf(x * 40.0f) * cosf(y * 40.0f); rgb[0] = 0.85f; rgb[1] = 0.3f + 0.4f * s; rgb[2] = 0.2f; return true; } }
    const float tw = (-4.0f - o[2]) / d[2]; if (tw > 0) { const float x = o[0] + d[0] * tw, y = o[1] + d[1] * tw; const float s = 0.5f + 0.5f * sinf(x * 6.0f) * sinf(y * 6.0f); t = tw; rgb[0] = 0.2f + 0.3f * s; rgb[1] = 0.4f + 0.2f * s; rgb[2] = 0.7f - 0.3f * s; return true; }
    return false; }
static void render(const Cam &c, int W, int H, std::vector<float> &col, std::vector<uint32_t> &dep) {
    float k[20]; camK(k, c); col.assign((size_t)W * H * 3, 0); dep.assign((size_t)W * H, 0);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { const float u = (x + 0.5f) / W, v = (y + 0.5f) / H; const float e[3] = {k[16] + u * (k[17] - k[16]), k[18] - v * (k[18] - k[19]), -1.0f};
        const float w[3] = {k[4] * e[0] + k[5] * e[1] + k[6] * e[2], k[8] * e[0] + k[9] * e[1] + k[10] * e[2], k[12] * e[0] + k[13] * e[1] + k[14] * e[2]}; float t, rgb[3];
        if (trace(c.p, w, t, rgb)) { const float zv = t; /* the ray's view z is 1 per unit t (e.z = -1) */ float d = c.nearM / zv; uint32_t u32v = asU(d) & ~31u; dep[(size_t)y * W + x] = u32v; for (int i = 0; i < 3; i++) col[3 * ((size_t)y * W + x) + i] = roundf(rgb[i] * 255.0f) / 255.0f; } } }
static void fillK(float *k, const Cam &a, const Cam *b, const Cam &d, int W, int H) {
    memset(k, 0, 88 * 4); camK(k, a); if (b) camK(k + 20, *b); camK(k + 40, d); k[43] = a.nearM; k[60] = (float)W; k[61] = (float)H; k[62] = (float)W; k[63] = (float)H; k[64] = (float)W; k[65] = (float)H; k[66] = b ? (float)W : 0; k[67] = b ? (float)H : 0;
    k[68] = 0.03f; k[69] = 0; k[70] = b ? 1.0f : 0.0f; k[71] = 128; k[72] = 0; k[73] = 1.2f; k[74] = -1.5f; k[75] = 1.0f; k[76] = 1.0f; k[79] = 7.0f; k[80] = 3.0f; k[81] = 1.1f; k[82] = 1.5f; k[83] = 2.0f; k[84] = 8.0f / 15.0f; k[85] = 1.6f; k[86] = 0.12f; k[87] = 10.0f; }   // today's defaults (plain warp, plain fringe)
static int selftest() {
    const int W = 160, H = 160; int fails = 0; auto chk = [&](bool c, const char *what, double v) { printf("  %s %s (%.4f)\n", c ? "ok  " : "FAIL", what, v); if (!c) fails++; };
    Cam L{{0, 0, 0, 1}, {-0.032f, 0, 0}, {-0.7f, 0.7f, 0.7f, -0.7f}, 0.05f}, Rt = L; Rt.p[0] = 0.032f;
    std::vector<float> cL, cR; std::vector<uint32_t> zL, zR; render(L, W, H, cL, zL); render(Rt, W, H, cR, zR);
    Src A; A.c = {W, H, cL.data()}; A.d = {W, H, zL.data()}; Src B; B.c = {W, H, cR.data()}; B.d = {W, H, zR.data()};
    float k[88]; Regions G; regions(Dep{W, H, zR.data()}, W, H, Rt.nearM, W, H, G);
    { fillK(k, L, nullptr, L, W, H); Out o; warp(k, A, nullptr, o); Regions GL; regions(Dep{W, H, zL.data()}, W, H, L.nearM, W, H, GL); const Score s = score(o.c.data(), cL.data(), GL, 1.0f / 255.0f); const double flat = (s.sum[R_ALL] - s.sum[R_EDGE]) / std::max<double>(1.0, (double)(s.n[R_ALL] - s.n[R_EDGE])); chk(flat < 0.05, "identity: A warped to its own pose is A away from the edges (the fringe rule moves only edge texels)", flat); chk(s.mean(R_EDGE) < 6.0, "identity: the edge band stays close", s.mean(R_EDGE)); }
    double noB, withB, nearNoB;
    { fillK(k, L, nullptr, Rt, W, H); Out o; warp(k, A, nullptr, o); const Score s = score(o.c.data(), cR.data(), G, 1.0f / 255.0f); noB = s.mean(R_EDGE); nearNoB = s.mean(R_NEAR);
      chk(s.n[R_NEAR] > 1000 && s.n[R_EDGE] > 1000, "the box is near (< 1 m) and has edges", (double)s.n[R_NEAR]); chk(s.mean(R_NEAR) < 6.0, "stereo, no own image: the near box itself warps right (near)", s.mean(R_NEAR)); chk(noB > 1.0, "stereo, no own image: the disocclusion shows at the edges", noB); }
    { fillK(k, L, &Rt, Rt, W, H); Out o; warp(k, A, &B, o); const Score s = score(o.c.data(), cR.data(), G, 1.0f / 255.0f); withB = s.mean(R_EDGE); chk(withB < noB * 0.8, "stereo with this eye's own (static) image: the edge band improves by 20 %+", withB); chk(s.mean(R_NEAR) <= nearNoB + 0.5, "... and near gets no worse", s.mean(R_NEAR)); }
    {   // 0.18.34 S6: the cheap pair warp against the full self warp - its own image to a pose a few mm / tenths of a degree away, scored against the true render
        const float mv[4][2] = {{0.0f, 0.0f}, {0.004f, 0.0f}, {0.012f, 0.004f}, {0.03f, 0.01f}}; const float yaw[4] = {0.0f, 0.2f, 0.5f, 1.0f};
        for (int t = 0; t < 4; t++) { Cam D = L; D.p[0] += mv[t][0]; D.p[1] += mv[t][1]; const float a = yaw[t] * 0.5f * 3.14159265f / 180.0f; D.q[1] = sinf(a); D.q[3] = cosf(a);
            std::vector<float> cD; std::vector<uint32_t> zD; render(D, W, H, cD, zD); Regions GD; regions(Dep{W, H, zD.data()}, W, H, D.nearM, W, H, GD);
            fillK(k, L, nullptr, D, W, H); k[73] = 0.0f; k[75] = 0.0f; k[82] = 0.0f; Out of, oc; warp(k, A, nullptr, of); pairWarp(k, A, oc);
            const Score sf = score(of.c.data(), cD.data(), GD, 1.0f / 255.0f), sc = score(oc.c.data(), cD.data(), GD, 1.0f / 255.0f);
            char what[200]; snprintf(what, sizeof what, "pair warp %.0f mm / %.1f deg: cheap all %.3f near %.3f edge %.3f vs full all %.3f near %.3f edge %.3f - cheap no worse (+0.1)", 1000.0f * hypotf(mv[t][0], mv[t][1]), yaw[t], sc.mean(R_ALL), sc.mean(R_NEAR), sc.mean(R_EDGE), sf.mean(R_ALL), sf.mean(R_NEAR), sf.mean(R_EDGE));
            chk(sc.mean(R_ALL) <= sf.mean(R_ALL) + 0.1 && sc.mean(R_NEAR) <= sf.mean(R_NEAR) + 0.1 && sc.mean(R_EDGE) <= sf.mean(R_EDGE) + 0.1, what, sc.mean(R_ALL) - sf.mean(R_ALL)); } }
    {   // audit 0413 finding 6c: resolve 2 (warpG) on the synthetic scene - identity, stereo without / with this eye's own (static) image, and every pixel's
        // published depth on geometry (the wall fills the view: no depth 0 = no hole at infinity)
        Mv V0; V0.w = 0; V0.h = 0; V0.p = nullptr; GCfg gc; GStats gs;
        { fillK(k, L, nullptr, L, W, H); Out o; warpG(k, A, nullptr, V0, gc, o, gs); Regions GL; regions(Dep{W, H, zL.data()}, W, H, L.nearM, W, H, GL); const Score s = score(o.c.data(), cL.data(), GL, 1.0f / 255.0f);
          chk(s.mean(R_ALL) < 0.5, "resolve 2 identity: A to its own pose is A (all)", s.mean(R_ALL)); }
        double gNoB;
        { fillK(k, L, nullptr, Rt, W, H); Out o; GStats g2; warpG(k, A, nullptr, V0, gc, o, g2); const Score s = score(o.c.data(), cR.data(), G, 1.0f / 255.0f); gNoB = s.mean(R_EDGE);
          size_t z0 = 0, inf9 = 0; for (size_t q = 0; q < o.d.size(); q++) { if (o.src[q] == 9) { inf9++; continue; } if (!(o.d[q] > 0.0f)) z0++; }
          chk(s.mean(R_NEAR) < 6.0, "resolve 2 stereo, no own image: the near box warps right (near)", s.mean(R_NEAR));
          chk(z0 == 0, "resolve 2 stereo, no own image: every answered pixel publishes a depth (holes at their own depth, finding 6b; A-at-infinity pixels - outside A's view - excepted)", (double)z0); printf("       A at infinity (outside A's view): %llu px\n", (unsigned long long)inf9);
          printf("       resolve 2 no own image: near %.3f edge %.3f all %.3f | old resolve: edge %.3f | holes %llu, steps / px %.1f\n", s.mean(R_NEAR), s.mean(R_EDGE), s.mean(R_ALL), noB, (unsigned long long)g2.row, (double)g2.steps / std::max<uint64_t>(1, g2.px)); }
        { fillK(k, L, &Rt, Rt, W, H); Out o; GStats g3; warpG(k, A, &B, V0, gc, o, g3); const Score s = score(o.c.data(), cR.data(), G, 1.0f / 255.0f);
          printf("       resolve 2 own image at the same pose: near %.3f edge %.3f all %.3f (from it %llu px, stale %llu)\n", s.mean(R_NEAR), s.mean(R_EDGE), s.mean(R_ALL), (unsigned long long)g3.fromB, (unsigned long long)g3.stale);
          chk(s.mean(R_ALL) < 1.0 && s.mean(R_EDGE) < gNoB, "resolve 2 with this eye's own image at the same pose: close to that image (all < 1), edges better than without it", s.mean(R_ALL)); }
        { GCfg gk = gc; gk.keepPx = 0.25f; fillK(k, L, &Rt, Rt, W, H); Out o; GStats g5; warpG(k, A, &B, V0, gk, o, g5); const Score s = score(o.c.data(), cR.data(), G, 1.0f / 255.0f);
          printf("       resolve 2 own image at the same pose, keepPx 0.25: near %.3f edge %.3f all %.3f (from it %llu px, stale %llu)\n", s.mean(R_NEAR), s.mean(R_EDGE), s.mean(R_ALL), (unsigned long long)g5.fromB, (unsigned long long)g5.stale); }
        { GCfg gm = gc; gm.maxSteps = 12; gm.mapR = 8; gm.keepPx = 0.25f; fillK(k, L, nullptr, Rt, W, H); Out o; GStats g6; warpG(k, A, nullptr, V0, gm, o, g6); const Score s = score(o.c.data(), cR.data(), G, 1.0f / 255.0f);
          printf("       resolve 2 as the shader runs it (12 steps, start from the splat map +-8 px, keepPx 0.25): near %.3f edge %.3f all %.3f, steps / px %.1f\n", s.mean(R_NEAR), s.mean(R_EDGE), s.mean(R_ALL), (double)g6.steps / std::max<uint64_t>(1, g6.px));
          chk(s.mean(R_NEAR) < 6.0 && s.mean(R_EDGE) <= gNoB * 1.25, "resolve 2 as the shader runs it: near right, edges within 25 % of the cell-walk start", s.mean(R_EDGE)); }
        {   // audit 0619 finding 2b: ps2's hand rules (handM; the layer present) - the near box (0.6 m) plays the hands: nothing of its colour may land outside
          // its true footprint (a second box = a second pair of hands); resolve 1 on the same input as the reference count
          auto boxy = [](const float *c) { return c[0] > 0.7f && c[2] < 0.35f; };
          auto outside = [&](const Out &o) { size_t n = 0; for (size_t q = 0; q < (size_t)W * H; q++) if (boxy(&o.c[3 * q]) && !boxy(&cR[3 * q])) n++; return n; };
          for (int withB = 0; withB < 2; withB++) { if (withB) fillK(k, L, &Rt, Rt, W, H); else fillK(k, L, nullptr, Rt, W, H);
            Out o1; warp(k, A, withB ? &B : nullptr, o1); GCfg gh = gc; gh.maxSteps = 12; gh.mapR = 8; gh.keepPx = 1.0f; gh.handM = 1.0f; Out o2; GStats g7; warpG(k, A, withB ? &B : nullptr, V0, gh, o2, g7);
            GCfg g0 = gh; g0.handM = 0.0f; Out o3; GStats g8; warpG(k, A, withB ? &B : nullptr, V0, g0, o3, g8);
            const size_t n1 = outside(o1), n2 = outside(o2), n3 = outside(o3);
            printf("       box colour outside the box (%s own image): resolve 1 %zu px, resolve 2 with the hand rules %zu px (%llu px resolve 1's), without them %zu px\n", withB ? "with" : "without", n1, n2, (unsigned long long)g7.r1, n3);
            chk(n2 <= n1 + 16, withB ? "resolve 2 hand rules, own image: no second box (box colour outside the box no more than resolve 1's + 16 px)" : "resolve 2 hand rules, no own image: no second box (no more than resolve 1's + 16 px)", (double)n2); } }
        { GCfg g12 = gc; g12.maxSteps = 12; fillK(k, L, nullptr, Rt, W, H); Out o; GStats g4; warpG(k, A, nullptr, V0, g12, o, g4); const Score s = score(o.c.data(), cR.data(), G, 1.0f / 255.0f);
          chk(s.mean(R_NEAR) < 6.0, "resolve 2 with the march capped at 12 steps: the near box still right", s.mean(R_NEAR)); } }
    {   // 0.18.65 audits 0120 / 0121 FIX 1: a source point behind the destination camera maps nowhere (afwseed mapTo false, no seed) - the test sat
        // inside a comment from 0.18.61 to 0.18.64; its negative control is that line (true, a mirrored projection)
        Cam D = L; D.q[0] = 0; D.q[1] = 1; D.q[2] = 0; D.q[3] = 0;   // D looks the other way: everything in front of L is behind D
        fillK(k, L, nullptr, D, W, H); afwseed::K kk{k}; const afwseed::SrcCam S{&A, afwseed::CA_, W, H, kk.aPw(), false, 0.6f};
        f2 t; float tz; const bool ok = afwseed::mapTo(kk, S, f2{0.5f, 0.5f}, 1.0f, t, tz); chk(!ok, "resolve 3 mirror: a point behind the destination camera is not mapped (mapTo false)", ok ? 1.0 : 0.0);
        f2 t2; float tz2; const bool ok2 = afwseed::mapTo(kk, S, f2{0.5f, 0.5f}, 1.0f, t2, tz2, true); chk(!ok2, "resolve 3 mirror: the same with the held foreground path (fg)", ok2 ? 1.0 : 0.0);
        fillK(k, L, nullptr, Rt, W, H); afwseed::K kr{k}; const afwseed::SrcCam S2{&A, afwseed::CA_, W, H, kr.aPw(), false, 0.6f}; f2 t3; float tz3;
        const bool ok3 = afwseed::mapTo(kr, S2, f2{0.5f, 0.5f}, 1.0f, t3, tz3); chk(ok3 && tz3 > 0.5f, "resolve 3 mirror: a point in front of the destination camera maps (control)", ok3 ? (double)tz3 : -1.0); }
    printf("afwscore selftest: %s\n", fails ? "FAIL" : "PASS"); return fails ? 1 : 0; }
int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);   // a crash keeps what was printed
    if (argc > 1 && !strcmp(argv[1], "--selftest")) return selftest();
    if (getenv("AFW_THIN")) afwref::g_thin = atoi(getenv("AFW_THIN"));
    if (getenv("AFW_CR")) afwref::g_cr = atoi(getenv("AFW_CR"));
    if (getenv("AFW_TMODE")) afwref::g_tMode = atoi(getenv("AFW_TMODE")); if (getenv("AFW_TOWNNEAR")) afwref::g_tOwnNearM = (float)atof(getenv("AFW_TOWNNEAR")); if (getenv("AFW_TSPLATNEAR")) afwref::g_tSplatNearM = (float)atof(getenv("AFW_TSPLATNEAR")); if (getenv("AFW_TDTOL")) afwref::g_tDTol = (float)atof(getenv("AFW_TDTOL")); if (getenv("AFW_TCRACK")) afwref::g_tCrackR = atoi(getenv("AFW_TCRACK")); if (getenv("AFW_TMOVK")) afwref::g_tMovK = (float)atof(getenv("AFW_TMOVK")); if (getenv("AFW_TEDGER")) afwref::g_tEdgeR = atoi(getenv("AFW_TEDGER")); if (getenv("AFW_TMOVEIGN")) afwref::g_tMoveIgn = (float)atof(getenv("AFW_TMOVEIGN"));
    if (getenv("AFW_TRCOMP")) afwref::g_trComp = atoi(getenv("AFW_TRCOMP"));
    if (getenv("AFW_FRINGEB")) afwref::g_fringeB = atoi(getenv("AFW_FRINGEB")); if (getenv("AFW_FRINGEB_NEAR")) afwref::g_fringeBNearM = (float)atof(getenv("AFW_FRINGEB_NEAR")); if (getenv("AFW_FRINGEB_R")) afwref::g_fringeBR = atoi(getenv("AFW_FRINGEB_R"));
    if (getenv("AFW_TROCC")) afwref::g_trOcc = atoi(getenv("AFW_TROCC"));
    if (getenv("AFW_TRFIX")) afwref::g_trFix = atoi(getenv("AFW_TRFIX")); if (getenv("AFW_TRNEAR")) afwref::g_trNear = (float)atof(getenv("AFW_TRNEAR")); if (getenv("AFW_TRLIFT")) afwref::g_trLift = (float)atof(getenv("AFW_TRLIFT"));
    if (getenv("AFW_OWNST")) afwref::g_ownStatic = atoi(getenv("AFW_OWNST"));
    if (getenv("AFW_OWNSEEK")) afwref::g_ownSeek = atoi(getenv("AFW_OWNSEEK"));
    if (getenv("AFW_HANDSOWN")) afwref::g_handsOwnM = (float)atof(getenv("AFW_HANDSOWN"));   // 0.18.45 afw_hands_own_m
    if (getenv("AFW_SEEKDBG")) atexit([] { fprintf(stderr, "SEEK: holes into the own-image search %llu, filled from the pixel itself %llu, from a seed %llu\n", afwref::g_seekIn, afwref::g_seekFirst, afwref::g_seekHit); });   // 0.18.45 the hole searched in this eye's own last image from seeds beside it
    if (getenv("AFW_JIT")) sscanf(getenv("AFW_JIT"), "%f,%f", &afwref::g_jitA[0], &afwref::g_jitA[1]);
    const char *pngDir = nullptr; int first = 1; if (argc > 2 && !strcmp(argv[1], "--png")) { pngDir = argv[2]; first = 3; }
    if (first >= argc) { printf("usage: afwscore [--png dir] afwcap_N.bin ... | --selftest\n"); return 2; }
    int refs = 0, rc = 0; Score g, c; double agreeMin = 100.0;
    for (int i = first; i < argc; i++) rc |= runFile(argv[i], pngDir, refs, g, c, agreeMin);
    printf("GHOST SCORE GPU resolve 1 (%d references): GPU near %.3f edge %.3f all %.3f (floor %.3f) | CPU near %.3f edge %.3f all %.3f (floor %.3f) | CPU-GPU agreement min %s\n", refs, g.mean(R_NEAR), g.mean(R_EDGE), g.mean(R_ALL), g.mean(R_FLOOR), c.mean(R_NEAR), c.mean(R_EDGE), c.mean(R_ALL), c.mean(R_FLOOR), gChecked ? (std::to_string(agreeMin).substr(0, 7) + " %").c_str() : "none checked");
    if (gRefs3) printf("GHOST SCORE GPU resolve 3 (%d references): near %.3f edge %.3f all %.3f (floor %.3f)\n", gRefs3, gTotGpu3.mean(R_NEAR), gTotGpu3.mean(R_EDGE), gTotGpu3.mean(R_ALL), gTotGpu3.mean(R_FLOOR));
    if (lateRefs) printf("LATE SCORE (%d references): none near %.3f edge %.3f all %.3f | full near %.3f edge %.3f all %.3f floor %.3f | cheap near %.3f edge %.3f all %.3f floor %.3f\n", lateRefs, lateTot[0].mean(R_NEAR), lateTot[0].mean(R_EDGE), lateTot[0].mean(R_ALL),
        lateTot[1].mean(R_NEAR), lateTot[1].mean(R_EDGE), lateTot[1].mean(R_ALL), lateTot[1].mean(R_FLOOR), lateTot[2].mean(R_NEAR), lateTot[2].mean(R_EDGE), lateTot[2].mean(R_ALL), lateTot[2].mean(R_FLOOR));
    return rc; }

// AFW upright current-eye epipolar search, x-axis rejection invariant.
// This mirrors the shader's signed jitter and integer address, including the
// packed coverage/foreground bits retained in the positive depth value.
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>

// For every positive z, u(infinity) + slope / z can only move in
// the direction of slope. Include signed jitter before testing the raster.
static bool canSkip(bool held, float inf, float slope, float jitter) {
    const float u = inf + jitter;
    return !held && ((u < -0.0001f && slope <= 0) ||
                    (u > 1.0001f && slope >= 0));
}

static float packed(float sample, unsigned flags) {
    uint32_t word;
    std::memcpy(&word, &sample, sizeof word);
    word = (word & ~127u) | flags;
    std::memcpy(&sample, &word, sizeof word);
    return sample;
}

static void checkOutside(float uv, float offset, int width) {
    const float texel = std::floor((uv + offset) * float(width));
    assert(texel < 0 || texel >= float(width));
}

int main() {
    // A ray pointing inward is not safe to reject. Strict inequalities leave
    // the threshold untouched even for signed zero. H retains its full search.
    assert(!canSkip(true, -1, -1, 0));
    assert(!canSkip(false, -1, 1, 0));
    assert(!canSkip(false, 2, -1, 0));
    assert(!canSkip(false, -0.0001f, 0, 0));
    assert(!canSkip(false, 1.0001f, -0.0f, 0));
    assert(!canSkip(false, -0.00025f, 0, 0.00033f));
    assert(!canSkip(false, 1.00025f, 0, -0.00033f));
    assert(canSkip(false, -0.0002f, -0.0f, 0));
    assert(canSkip(false, 1.0002f, 0, 0));
    unsigned count = 0, keep = 0;
    for (int width : {1, 64, 1280, 1800, 2274, 2696, 4096, 16384}) {
        for (float px : {-0.75f, -0.5f, 0.f, 0.5f, 0.75f}) {
            const float jitter = px / float(width);
            for (float x : {-0.17f, -0.00011f, -0.0001f, -0.00009f, 0.f,
                            0.9999f, 1.f, 1.00009f, 1.0001f, 1.00011f, 1.17f}) {
                for (int dir : {-1, 0, 1}) {
                    const float u0 = x - jitter;
                    const float inf = dir ? std::nextafter(u0, float(dir) * 100.f) : u0;
                    for (float slope : {-0.23f, -0.012f, -1.e-7f, -0.f, 0.f, 1.e-7f, 0.012f, 0.23f}) {
                        if (!canSkip(false, inf, slope, jitter)) {
                            ++keep;
                            continue;
                        }
                        assert(!canSkip(true, inf, slope, jitter));
                        for (float nearZ : {0.01f, 0.1f, 1.f}) {
                            for (float base : {0.f, 1.e-7f, 1.e-5f, 0.001f, 0.25f, 0.999f}) {
                                for (unsigned flags = 0; flags < 128; ++flags) {
                                    const float d = packed(base, flags);
                                    if (!(d > 1.e-7f)) continue;
                                    const float z = nearZ / d;
                                    const float inv = 1.f / z;
                                    // Check contraction and separate arithmetic as allowed by DXC.
                                    checkOutside(inf + slope * inv, jitter, width);
                                    checkOutside(std::fma(slope, inv, inf), jitter, width);
                                    ++count;
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    assert(count > 1000000 && keep > 100);
    std::printf("AFW epipolar guard passed %u packed candidates and %u retained directions.\n", count, keep);
}

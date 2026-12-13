#pragma once
#include <dxgiformat.h>
#include <algorithm>
#include <cstdint>
#include <vector>

namespace hud_swapchain {
// OBS Mirror beta.15 derives its shared surface from each submitted layer.
// Changing channel order between the projection and a transient quad rebuilds
// that surface twice per frame. GDI and combat effects can upload either order.
inline DXGI_FORMAT overlayFormat(DXGI_FORMAT eye) {
    switch (eye) {
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
    case DXGI_FORMAT_B8G8R8A8_TYPELESS:
        return DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    default:
        // The placeholder, tutorial and converted HDR eyes all use RGBA.
        return DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    }
}

// Keep a working native path. Otherwise convert the HUD once to a color
// attachment advertised by this OpenXR session. Every candidate has alpha.
inline std::vector<DXGI_FORMAT> candidates(DXGI_FORMAT native, const std::vector<int64_t>& offered,
                                           DXGI_FORMAT eye = DXGI_FORMAT_UNKNOWN) {
    std::vector<DXGI_FORMAT> result;
    auto add = [&](DXGI_FORMAT f) {
        if (std::find(offered.begin(), offered.end(), int64_t(f)) != offered.end() &&
            std::find(result.begin(), result.end(), f) == result.end()) result.push_back(f);
    };
    // Never narrow an offered FP16 HUD to match an 8-bit projection. HDR
    // values above white cannot survive an sRGB attachment. If unavailable,
    // retain the conversion path rather than losing the HUD entirely.
    if (native == DXGI_FORMAT_R16G16B16A16_FLOAT || native == DXGI_FORMAT_R16G16B16A16_TYPELESS)
        add(DXGI_FORMAT_R16G16B16A16_FLOAT);
    // Prefer the eye's actual sRGB format for SDR. The existing conversion
    // shader is checked before opening a cross-family HUD chain.
    if (eye == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || eye == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB) add(eye);
    switch (native) {
    case DXGI_FORMAT_R8G8B8A8_TYPELESS: case DXGI_FORMAT_R8G8B8A8_UNORM: case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
        add(DXGI_FORMAT_R8G8B8A8_UNORM_SRGB); add(DXGI_FORMAT_R8G8B8A8_UNORM); break;
    case DXGI_FORMAT_B8G8R8A8_TYPELESS: case DXGI_FORMAT_B8G8R8A8_UNORM: case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
        add(DXGI_FORMAT_B8G8R8A8_UNORM_SRGB); add(DXGI_FORMAT_B8G8R8A8_UNORM); break;
    case DXGI_FORMAT_R10G10B10A2_TYPELESS: case DXGI_FORMAT_R10G10B10A2_UNORM:
        add(DXGI_FORMAT_R10G10B10A2_UNORM); break;
    case DXGI_FORMAT_R16G16B16A16_TYPELESS: case DXGI_FORMAT_R16G16B16A16_FLOAT:
        add(DXGI_FORMAT_R16G16B16A16_FLOAT); break;
    default: return {};
    }
    for (int64_t f : offered)
        if (f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB) add(DXGI_FORMAT(f));
    for (int64_t f : offered)
        if (f == DXGI_FORMAT_R16G16B16A16_FLOAT || f == DXGI_FORMAT_R8G8B8A8_UNORM ||
            f == DXGI_FORMAT_B8G8R8A8_UNORM || f == DXGI_FORMAT_R10G10B10A2_UNORM) add(DXGI_FORMAT(f));
    return result;
}
}

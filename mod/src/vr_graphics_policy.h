#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

// Verified against the retail settings table at 0x4600F0. Table kind 0 is
// a byte, 2 an integer, 3 a float (stored in the registry as thousandths).
// ApplyDisplay at 0x421ED0 synchronously copies 0x148 bytes into app+0x7A8.
// DOF is deliberately NOT a compatibility override: the player owns its quality.
namespace vr_graphics_policy {
constexpr std::size_t settingsBytes = 0x148;
struct Field { const char* name; std::size_t offset, bytes; std::uint32_t registryMax; };
inline constexpr Field off[] = {
    {"VSync",                 0x38, 4, 4},
    {"AmbientOcclusionQuality",0x60, 4, 4},
    {"MotionBlurScale",       0x64, 4, 1000},
    {"FilmGrainStrength",     0x68, 4, 1000},
    {"Vignette",              0x71, 1, 1},
    {"LensFlares",            0x81, 1, 1},
    {"ScreenEffects",         0x82, 1, 1},
    {"ScreenSpaceReflections",0x84, 4, 3},
    {"FrameGen",              0x13C,4, 2},
};
// BUG-80: the two SSAO presets share the temporal pass. The alternate
// XeGTAO path corrects the centered reconstruction for each eye.
constexpr std::uint32_t allowedAO(std::uint32_t mode) {
    return mode==4 ? mode : 0;
}
inline std::uint32_t parseAO(const wchar_t* value) {
    return value && value[0] && !value[1] && value[0]==L'4' ? 4u : 0u;
}
constexpr std::uint32_t wanted(const Field& field,std::uint32_t mode) {
    return field.offset==0x60 ? allowedAO(mode) : 0;
}
inline std::uint32_t activeMask(const void* settings,std::uint32_t mode=0) {
    const auto* b=static_cast<const unsigned char*>(settings);
    std::uint32_t mask=0;
    for(std::size_t i=0;i<sizeof(off)/sizeof(off[0]);++i) {
        std::uint32_t value=0;std::memcpy(&value,b+off[i].offset,off[i].bytes);
        if(value!=wanted(off[i],mode))mask|=1u<<i;
    }
    return mask;
}
inline std::uint32_t sanitize(void* settings,std::uint32_t mode=0) {
    const auto mask=activeMask(settings,mode);auto* b=static_cast<unsigned char*>(settings);
    for(const auto& field:off) {
        const auto target=wanted(field,mode);
        std::memcpy(b+field.offset,&target,field.bytes);
    }
    // Off screen-space shadows makes the player's arms transparent. Preserve
    // every already-enabled quality, including the owner's current setting.
    std::uint32_t shadow=0;std::memcpy(&shadow,b+0x98,4);
    if(!shadow){shadow=1;std::memcpy(b+0x98,&shadow,4);}
    return mask;
}

// Only on the engine's validated boot copy, before window creation. Fullscreen
// and ExclusiveFullscreen are adjacent byte fields in the retail descriptor.
inline void sanitizeStartup(void* settings, bool headsetSize, bool allowDynamicResolution,std::uint32_t mode=0) {
    sanitize(settings,mode);
    auto* bytes=static_cast<unsigned char*>(settings);
    if (headsetSize) { bytes[0]=0; bytes[1]=0; }
    if (!allowDynamicResolution) std::memset(bytes+0x4c,0,sizeof(std::uint32_t));
}
}

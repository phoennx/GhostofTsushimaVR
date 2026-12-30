// afwcapfmt.h - GoTVR host 0.18.28 (docs/AFW_TEMPORAL.md, Phase 0): the AFW capture file (GoTVR\afwcap_<n>.bin), written by the host (xrafwcap.h) and
// read by tools/afwscore.cpp. Pure C++ (no Windows types).
// Layout: CapHdr, nImg x CapImg, nRef x CapRef, then the data in that order - per image its colour (cW x cH x 4 bytes), its depth (zW x zH x 4) and,
// when mvFmt != 0, its motion vectors (mvW x mvH x mvBpp); per reference its output (W x H x 4: the GPU's own warp of that eye, the shader as shipped).
// Rows are tightly packed (no pitch).
#pragma once
#include <cstdint>
namespace afwcap {
struct CapPose { float q[4]; float p[3]; };
struct CapHdr {
    char magic[8];             // "GVAFWCAP"
    uint32_t ver;              // 1
    uint32_t nImg, nRef;
    uint32_t texW, texH, texFmt;
    uint32_t mode, afwOn, afwDebug, fixedEye;   // GvShared::mode (4 = same-frame pairs), afwOn, afwDebug, the host's afw_fixed_eye
    float agree;
    uint32_t outFmt;           // the eye swapchains' format (the references are rendered in it)
    CapPose view[2]; float vfov[2][4];          // the headset's views located for this frame
    uint32_t hostVer;          // e.g. 1828 = 0.18.28
    uint32_t reserved[31];
};
struct CapImg {
    uint32_t eye, buf, tex, frame; uint64_t fence;
    CapPose pose; float fov[4];
    uint32_t dW, dH, dFrame; float dNear;
    uint32_t flags, ticket;
    uint32_t ok;               // 1 = its slot still held this image after the copy (not overwritten while it was read)
    uint32_t cW, cH, cFmt;     // colour (DXGI format number)
    uint32_t zW, zH, zFmt;     // depth (the published words: reversed-Z float, cover bits 0-3, moving bit 4)
    uint32_t mvW, mvH, mvFmt, mvBpp;   // Phase 1: the corrected motion vectors published with it (0 = none)
    uint32_t mvSpan;           // ticks the vectors span (2 = an AFW eye chain)
    uint32_t reserved[7];
};
constexpr uint32_t fixedActorTag=0x46414331u;  // FAC1 in CapRef.reserved[7] only on a fixed shot
constexpr uint32_t ownershipTag=0x52434F31u;  // RCO1
struct CapRef {
    int32_t dstEye, imgA, imgB, imgT;   // indices into the images: the source (the other eye), this eye's own last image (-1 none), the native image it is scored against
    uint32_t W, H, fmt, hasB;
    float k[88];               // the warp's constants (cbuffer K) exactly as the GPU used them
    // [5]=RCO1 marks [6] as layer-free R3 ownership bits (k[127]).
    // Zero for every old capture. The trailer's both-still bool is unchanged.
    uint32_t reserved[8]; // [3]=0x50335231 (P3R1) marks [4] as exact resolve disabled-policy mask. Older captures have no policy record.
};
// 0.18.62 R3-5 (audit 2317 note 6h, 0018 note 6h): a trailer following the output images: "GVCAPRC2", nRef, then per
// reference both records of its held source - the image's own (bOwn: the pose published with it) and the one the warp used (bUsed: resolve 3's
// motion model), the model's reason (afwm::Reason; 0xFFFFFFFF = resolve 1, no model) and rule 2's grips (the mirror needs them: tp is not in k)
struct CapRefX { uint32_t reason, gripMask; float reach; float gq[2][4], ga[2][3], gb[2][3]; CapPose bOwn, bUsed; uint32_t reserved[4]; };
struct CapTrailer { char magic[8]; uint32_t nRef, ver; };   // followed by nRef x CapRefX
// Optional GVAFWS01 extension after RC2, followed by nRef x afw_surface::Pair.
struct CapMaterial { char magic[8]; uint32_t nRef, pairBytes; };
static_assert(sizeof(CapMaterial)==16, "AFW material capture header");
static_assert(sizeof(CapHdr) == 8 + 4 * 12 + 2 * 28 + 32 + 4 + 31 * 4, "CapHdr layout");
static_assert(sizeof(CapImg) % 8 == 0, "CapImg layout");
} // namespace afwcap

// GoTVRHost.exe — owns the OpenXR session OUTSIDE the game process (GoTVR 0.6).
// Why: GoTVR 0.4/0.5 ran the runtime in-process and crashed twice inside Virtual Desktop's in-process
// path (stack overflow on an NVIDIA 64 KB compile worker; use-after-free 0xDEDEDEDE in its D3D11
// compositor), in a process that also hosts the Steam overlay, Streamline and DLSS-G (docs/BUGLOG.md).
// Playbook ch09 (out-of-process helper) + ch07 (never submit zero layers; census the API layers).
//
// Usage: GoTVRHost.exe <gamePid>   (started by the game DLL; exits with the game)
#define WIN32_LEAN_AND_MEAN
#define WIDL_EXPLICIT_AGGREGATE_RETURNS
#include <windows.h>
#include <shellapi.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <cstdio>
#include <cstdarg>
#include <algorithm>
#include <cstring>
#include <cstdint>
#include <cmath>
#include <vector>
#include "uiquad.h"
#include <string>
#include <atomic>
#include <chrono>
#define XR_NO_PROTOTYPES
#define XR_USE_GRAPHICS_API_D3D12
#define XR_USE_PLATFORM_WIN32
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include "xr_swapchain_formats.h"
#include "hud_swapchain_format.h"
#include "theatre_capture.h"
#include "obs_view_guard.h"
#include "host_pipeline_startup.h"
#include "xr_turbo.h"
#include <tlhelp32.h>
#include <cwctype>
#include "xr_local_origin.h"
#include "xr_pose_validity.h"
#include "gotvr_shared.h"
#include "afw_source_view.h"
#include "afw_grid.h"
#include "afw_theatre_pair.h"
#include "aer_pair_reprojection.h"
#include "afw_history.h"
#include "afw_input.h"
#include "afw_layer_lease.h"
#include "afw_ticket_pair.h"
static afw_ticket_pair::History afwTicketPairs;
#include "afw_late_pick.h"
#include "afw_pacing.h"
#include "afw_pose_signal.h"
static afw_pacing::Lead afwLead;
static afw_pacing::Delivery afwDelivery;
#include "world_ui_frame.h"
#include "activity_ui.h"
#include "native_hud_layers.h"
#include "afw_hud.h"
#include "afw_grip_quiet.h"
#include "afw_surface.h"
#include "afwmotion.h"   // 0.18.55 R3-2 resolve 3's motion model

typedef uint64_t u64; typedef uint32_t u32;
// Measurement only. GetTickCount64's coarse tick cannot attribute individual
// refresh misses; keep the existing uptime clock for logs and policy deadlines.
static u64 hostCpuUs() {
    return (u64)std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
static xr_local_origin::Timeline localOrigin;
#define HOST_VERSION "GoTVRHost 0.18.122-GoTVRRelease-0.5 (0.18.122: AFW siQual85, siBal78, siPerf75 with Quality and Balanced common resolves. 0.18.121: AFW siQual80, siBal75, siPerf67 with Quality common depth. 0.18.120: AFW siQual74, siBal75, siPerf67 with Quality common depth. 0.18.119: Save 134 AFW siQual67, siBal66, siPerf66. 0.18.118: moving edge AFW siQual50, siBal45, siPerf45. 0.18.117: follow the active attacker in the silver rim. 0.18.116: tracked grip history for missed simulation intervals. 0.18.115: AFW presets for SDR and HDR. 0.18.114: selectable AFW presets. 0.18.113: shield effect receipts. 0.18.112: AFW depth, motion detail, HUD and pacing. 0.18.111: AFW surfaces, detail and pacing. 0.18.110: sleeve wipe tutorial. 0.18.109: scene-responsive wound fallback. 0.18.108: depth-tested combat blood. 0.18.107: AFW detail, lighting and reuse, HUD strip batching. 0.18.106: OFXR layer discovery, AFW quality and pacing. 0.18.105: AFW scene history, cinematic boundaries, occlusion and presentation. 0.18.104: AFW near surfaces and HUD timing; 0.18.103: AFW surface transport; 0.18.102: AFW matched projections, verified depth guides, stable frame and HUD transport; 0.18.77: R3-8 compose - the edge rescue only where the main candidate missed (the rescue maps 0.37 -> 0.06 per pixel; R3-8 gate PASS); 0.18.76:0.18.76: owner B by its numbers - afw_r3_grid default 3 (the mixed mesh: the hands at grid 2, the world at 4); 0.18.75:0.18.75: owner C - the other eye's transparents layer composited over resolve 3 with resolve 1's occlusion rule: not where the warped eye shows a surface nearer than the one the layer was tested against (afw_layer_occlusion 1.18, 0 = off); 0.18.74:0.18.74: owner B - afw_r3_grid 3, the mixed seed mesh: grid 2 where the foreground is (a 4-cell with a foreground point among its nine grid-2 points), 4 elsewhere, in two draws (hostlive afw_r3_grid 3); 0.18.73:0.18.73: owner A by its numbers - the exact-eye-pose angle from the quaternion chord (was acos: 0.03 deg read for identical poses, half the presents counted as misses); afw_late_warp stays 0 by default under AFW; 0.18.72: owner A - every present accounted per eye by path (PRESENTS/10s, /60s), the exact-eye-pose check (guide 4.2: declared pose = the pose its content was made for), a plain copy declared with its own image's pose and frustum (afw_copy_own_pose, default 1; was shown[]'s - last present's warp destination on a repeated image), the last 256 presents on hostlive afw_pres_dump N; 0.18.71: audit 0321 FIX 8c - afw_r3_early_px 0 runs the guide's refinement in its own constant-trip loop again; the R3 bench releases its heap on a failed buffer; 0.18.70: R3-8 step 4 by its numbers - afw_r3_grid default 4; 0.18.69: R3-8 step 4 - resolve 3's seed grid as a key (afw_r3_grid 2 = the guide's, 4 = a quarter of the triangles; hostlive); 0.18.68: R3-8 step 2 by its numbers - afw_r3_early_px default 0.5; 0.18.67: R3-8 step 2 - resolve 3's refinement stops once a step lands within afw_r3_early_px of the target (0 = the guide's 3 steps; hostlive afw_r3_early_cpx); 0.18.66: audit 0214 FIX 4 - AFW/10s logs the warp's own VRAM, host frames per s and the display rate; hostlive.txt takes afw_late_warp; 0.18.65: audits 0120 / 0121 - the CPU mirror's behind-the-camera test restored (afwseed mapTo); resolve 3 decided before the passes: lean skips the edge mask too, with the layer the temporal passes are skipped, the temporal generation advances only when they run; 0.18.64: OWNER'S ORDER (AFW directive 2026-11-05 20:10) - afw_resolve 3 is the DEFAULT (resolve 1 only the counted refusal fallback), afw_native_hands default 0, afw_anchor_rebase default 1 (as the DLL); 0.18.63: R3-7 GPU - resolve 3 without the hero layer skips resolve 1's splat and temporal source (its ladder reads neither); 0.18.62: R3-5 - the beat line accounts for every present of the warped eye (drawn + re-used + refused) and counts sources without the drawn mask; the capture runs resolve 3's motion model and rule 2's grips as live and writes both records of the held source and the grips in a trailer (afwscore mirrors them); hostVer from the version; the source-pose angle normalised; 0.18.61: R3-3 (guide 4.7 / 9.7 run 25, shared v33) - resolve 3 rule 2: the held eye's hands moved rigidly with the nearer grip from the held image's grip to the fresh one's (reach 1.2 m with the drawn mask, 30 cm without; afw_r3_grips, default 1), and kept anywhere the fresh eye cannot see them once moved (was: the edge band only); counted on the beat line; 0.18.60: audit 2317 FIX 1 - the capture draws what it labels: each source with its hero bit (the layer and resolve 3's drawn mask, as live), the layer flag set only when the layer was drawn (2 = its record changed during the capture), a resolve 3 reference with no seed draw refused; the capture header carries the host version; class 7 split on the beat line (no candidate / last resort); the late warp's move measured from the image's own pose; 0.18.59: audit 2226 FIX 1 - every warp source from its image's own record (pose, frame tag, flags) under resolve 3, and under resolve 1 with afw_src_own_record 1 (default 0); the pose each source was warped from against its own, and why B is missing, on the beat line; 0.18.58: R3-5 - the capture renders every reference through resolve 1 AND resolve 3 with the game's hero layer (GPU against GPU, as live); why this eye's own previous image is missing on the beat line; the last resort is its own class; 0.18.57: R3-3 - with the native hero layer present it is the hands: only its own texels take resolve 1's answer (no ring), rules 1 / 2 only where the layer is missing, no hand texel of either eye outside it, all counted; 0.18.56: audit 2119 FIX 1 - B's depth in the non-pixel state for resolve 3's seed vertex shader; why the held world missed rule 3 and the other eye's warp count on the beat line; 0.18.55: R3-2 - resolve 3's held world by the game camera per image (the anchors, shared v32) when four checks pass, else the XR poses + body yaw for that present (afwmotion.h), counted on the beat line; 0.18.54: R3-1 - resolve 3 restored from d4bc8c0 (AFW directive 2026-11-05), the seed draws timed in their own bucket; 0.18.53: N-AFW-2 resolve 3 behind afw_resolve 3 (seed maps + the guide's ladder, research, default 1); 0.18.52: audit 1520 FIX 1 - a warped eye declared with the flags of the image it was built from; 0.18.51: resolve 2 tint by source (afwdebug 1); 0.18.50: afw_fixed_eye works again (the stale right-eye title image no longer refuses AFW); 0.18.49: N-AFW-2 resolve 2 as a shader (afw_resolve 2, default 1); 0.18.48: afw_native_hands default 1 like the DLL (audit 0413 note 7); 0.18.47: N-AFW-1 - the hole pyramid OFF by default (afw_hole_pyramid 0); 0.18.46: afw_hands_own_m and afw_hole_own_still OFF by default again (smudging / blocks round the hands in the headset); 0.18.45: AFW - the hands, the katana and what Jin holds (within afw_hands_own_m 0.8 m) come from each eye's own render moved by its motion vectors, never warped from the other eye: no double hand, no blocky strip beside it, as in alternate-eye; a hole beside a hand and the screen edge filled from this eye's own last image where it sees the hand / arm still, not the stretch or the blocky pyramid (afw_hole_own_still 1); the native hands off by default (afw_native_hands 0); 0.18.44: the other-eye-layer log line is quiet when only the native-hands layers are sent; 0.18.43: AFW - the native hands (afw_native_hands 1, game 0.22.166): the game draws Jin's arms, the katana, the bow and anything held for the warped eye in the same tick; the warp never moves either image's hand texels and splats that eye's own hand depth instead, coloured from the other eye where it sees the same surface (afw_native_hands_tol / _search); 0.18.42: AFW - re-tested on clean captures: the motion-vector source sampled sub-texel (afw_mv_subtexel 1: hands -17..-70 %, all -6..-31 % standing / turning), texels move from 2.5 px again (afw_mv_move_px), the fringe test on the fill sources beside things within 2 m (afw_fringe_fill / afw_fringe_near_m); 0.18.41: 0.18.41: AFW - no ghost edges / double hands: the transparent composite never takes an occluder of the other eye or a surface within the hands' range (afw_trans_occlusion 1), what the game marks moving kept out of the older image (afw_mv_skip_moving 1, PureDark's moving mask), beyond the hands the older image replaces the other eye's only where it is still (afw_mv_far_static_only: walking +26 % fixed, standing as 0.18.40), the motion-vector source moves texels from 0.25 px (afw_mv_move_px); 0.18.40: 0.18.40: AFW - beyond 1 m the motion-vector source wins over the other eye's warp even where that is nearer (afw_mv_far_depth_ratio 0): no trunk-coloured fringes beside trunks; 0.18.39: AFW - the motion-vector source (W2) replaces the other eye's warp wherever it lands, every texel splatted (afw_mv_other_range_m / afw_mv_splat_range_m 1000); this eye's own static image kept beyond afw_mv_object_range_m; 0.18.38: AFW - the transparent composite tests the brightness of what it brings in, not of the plain warp there (afw_trans_gate_own): no more dark trunk stripes in fog; 0.18.37: AFW - this eye's own last image where its depth agrees and its own motion vector says static (afw_own_static), the warped silhouettes anti-aliased (afw_edge_aa), the motion-vector source on by default inside AFW (afw_temporal 1); 0.18.36: AFW - holes filled from a background-only pyramid (afw_hole_pyramid), the temporal source takes the nearest depth's motion vector; 0.18.35: afw_temporal_bench (research) prices the W2 passes; pair_late_bench (research) prices the warp in plain passes; pair_late_ab (research) times the warp's stages in four windows; the pair late warp bounded by a max-depth pyramid along each pixel's own ray (Lee et al.): most pixels skip the march; 0.18.34: the pair late warp in one pass straight into the swapchain image (a ray march through the eye's own depth, no worse than the full warp on your captures), each eye its own constant block; the W2 temporal maps generation-tagged (cleared 1 warp in 7); the edge-mask table always bound; the temporal source timed apart in AFW/10s; 0.18.33: S6 - pair_late_warp: each eye of an alternate-eye / same-frame pair reprojected through its depth to the display pose when shown again or the head moved; 0.18.32: W2 - each eye image's motion vectors opened (shared v31) and written into the AFW capture; 0.18.31: A5 - the submitted layer order logged once per change, xr_layer_order_log; 0.18.30: the theatre screen and the world-locked UI panel placed in front of you at each appearance; 0.18.29: the item wheel in the Ghost of Tsushima style - GDI+, a mincho font from fonts\\ShipporiMincho-SemiBold-sub.ttf, crimson selection; 0.18.28c: 0.18.28c: capture parts of 64 MiB; earlier captures written again in such parts at start; 0.18.28b: the capture keeps only the images its references use, written in parts of 256 MiB; 0.18.28: the AFW capture for the ghost metric - Ctrl+Alt+F9 / GoTVR\\afwcap.go -> GoTVR\\afwcap_<n>.bin, docs/AFW_TEMPORAL.md Phase 0; 0.18.27: AFW - the other eye's layer (shared block v30): the game's re-rendered transparents for the warped eye composited over the warp (afw_other_trans in the game, afw_other_trans_exposure, afw_layer_composite); was: 0.18.26: AFW - transparents only fire / sparks, from the other eye's newest image (afw_trans_src 2, the gate afw_trans_min / _margin / _lift); the speck rule not on silhouette texels (afw_speck_isolation 0 = off); the fringe rule off by default; the fixed-eye mode (afw_fixed_eye); was: 0.18.25: AFW - the other eye's plain warp puts a silhouette's edge texel on the surface it lands on, never one parallax step away: no outline ghost round hands, Jin and bodies (afw_plain_fringe); was: 0.18.24: AFW - the other eye's plain warp takes real transparents (fire, sparks) from this eye's own image again (afw_plain_trans); was: 0.18.23: AFW - the other eye's plain warp keeps a hand's edge on the hand (afw_plain_edge_dilate 1.2: no detached double outline); was: 0.18.22: AFW - each texel of the source covers its quad on the same surface (afw_splat_fill): no background rows through a near hand; was: 0.18.21: AFW - the other eye's warp with the late warp's plain rules by default (afw_plain); was: 0.18.20: AFW - the other eye's warp and the late warp have their own constant blocks (the late warp's overwrote the other eye's: the view jumping); was: 0.18.19: the world-UI layer budget - the farthest bars left out first, the bow's cut-only panels get no layer; was: 0.18.18: the world-UI element set holds 16 (shared block v29); kinds 11+ are copied like the game's own UI; was: 0.18.17: the ghost weapon's throw arc drawn (world-UI kinds 8-10, solid squares); 0.18.16: the late warp's GPU time on new and repeated images apart; 0.18.15: the late warp's identity check on one warp in 16; 0.18.14: the warp's GPU time per phase logged; the speck rule sky-safe and isolated only (afw_speck_isolation 7: a one-texel notch in a silhouette is no longer filled), the specks replaced counted; 0.18.13: AFW - what moves on its own (the game marks it in the depth) is never filled from this eye's older image (the fringe fallback, the transparency cover); the eye image size logged against the runtime's recommended per-eye size; 0.18.12: a RATE WARNING every 5 s when the game makes under 90 % of the display rate; the warp's per-texel tests in one edge-mask prepass (its slowest warp logged); transparents riding a near thing (the burning blade) attached to it (afw_trans_attach); the late warp to the display time's pose with an identity check; rubric 3.1-3.6, 3.8; shared block v28; 0.18.11: AFW - transparents (what the game's passes 45 .. 56 add: smoke, mist, sparks, glows; their cover in the depth's low bits) from this eye's own last render turned by rotation only (afw_trans_cover); the colour-based fire depth dropped; 0.18.10: AFW - fire-coloured effects take the depth of what they burn on; 0.18.9: the late warp OFF by default - it broke the stereo in the headset; 0.18.8: AFW - both eyes reprojected through their depth to this frame's pose (afw_late_warp); A's silhouette fringe texels not sampled - this eye's own image or the background beyond them instead (afw_edge_reject); the edge dilation and the history blend off by default; 0.18.7: AFW - a silhouette texel moves with the near thing beside it (afw_edge_dilate: no detached second outline of the hands, the katana and the body); the AFW frames' depth layer can be switched off live (afw_depth_layer, Ctrl+Alt+B in the game); 0.18.6: AFW black specks inside a warped hand (the background landing in its stretched splat) take the hand; a hole takes this eye's own last image only where that shows the far side, not the near thing's older copy; 0.18.5: AFW holes never black - a hole beside something near (a hand, the hilt) takes this eye's own last image instead of smearing the near thing, holes with no side found likewise, the hole search reaches 128 texels, splat cracks told from holes by their 8 neighbours; 0.18.4: AFW implies the depth layer for its own frames (vr_afw without xr_depth_layer sent none - rotation-only timewarp); shared block v27 - each pose packet numbered (poseFrame) and each eye image carries the number it was rendered with, the AFW log counts missed headset frames, timed-out waits and how old a new image is when first shown; 0.18.3: the native-depth pass wrote its constants over the warp's (a black warped eye in 0.18.2); holes the other eye cannot see found in this eye's own last image by fixed-point iteration; 0.18.2: the depth layer in AFW (the warped eye's depth from the warp, the native eye's scaled up) and the pose published as a per-frame ticket the game paces its AFW renders to; 0.18.1: AFW lighter and steadier - one splat, the other eye's newest image is the picture, this eye's own last image only fills holes (checked against its depth), the result kept and reused, its GPU time logged; 0.18.0: the AFW warp per pixel - both the other eye's newest image and this eye's own last image reprojected and splatted (nearest wins), this eye's own where the two agree; the pose lead adapts in AFW; 0.17.0: AFW - the newest eye image warped through its depth into the other eye (vr_afw); 0.16.13: the full-view cinematic UI as one quad both eyes share - no doubled UI; 0.16.12: the silver attack flash larger - from r 0.30 of the rim, further round; 0.16.11: why published world-space UI elements are not shown, counted (WUI DROP/10s); 0.16.10: the silver attack flash held at full through the enemy's wind-up (650 ms), then a 900 ms fade; 0.16.9: the silver attack flash wider, stronger and 500 ms; 0.16.8: GV_UI_NOPANEL - while the bow is up only the HUD pieces in the world are shown, not the panel; 0.16.7: shared v24 - the silver attack flash on the rim toward an enemy starting an attack off your front; 0.16.6: shared v23 - no forearm HUD while the bow is in your hand; 0.16.5: xr_runtime_json in gotvr.ini picks the OpenXR runtime for the host alone - the OpenXR Simulator without touching Virtual Desktop; 0.16.4: the right trigger still hides the forearm HUD with the katana in your hand; 0.16.3: the forearm HUD always shown while the katana is in your hand, shared block v22; 0.16.2: the forearm HUD held off and the room HUD uncut while the right trigger is held; 0.16.1: world-placed UI rectangles taken from the keyed HUD image - no black backing boxes; 0.16.0: the world-space UI: prompts, enemy health bars and awareness markers on their own quads at their world anchors, cut out of the HUD panel; shared block v21; 0.15.11: the guard-break vignette: a later block of a chain flashes a darker grey; 0.15.10: the depth layer: each eye's depth to the runtime as XrCompositionLayerDepthInfoKHR when the game sends it (xr_depth_layer = 1, shared block v19); 0.15.9: the headset refresh rates logged, xr_display_hz picks one (0 = the runtime default); 0.15.8: the wrist HUD beside the forearm, to your left as you look at it - wrist_hud_side_m 0.07; 0.15.7: the game's hit overlay found in the UI image itself - it is opaque (black middle, red streaks, an orange cross over the whole view), so it is keyed out whenever it is up, not only 1.5 s after a health drop; 0.15.6: the UI layer drawn through a small shader: opaque black UI pixels keyed out (the pickup panel's black box) and the game's own hit overlay removed for 1.5 s after a hit; the wrist HUD on Jin's drawn forearm bone; 0.15.5: combat feedback: the red damage vignette (stronger for a bigger loss, a heartbeat pulse at low health) and the block / parry rim flash, head-locked; the wrist HUD along an estimated forearm (elbow from the headset - the wrist's own turns never move it); shared block v17; 0.15.4: wrist HUD on top of the forearm along the controller's pointing line (aim pose; the grip's axis runs across the forearm), 15 cm up the arm, 5 cm out; 0.15.3: wrist HUD shown by default (wrist_hud_mode 1 migrated once), easier glance (wrist_hud_face_deg 70, wrist_hud_view_deg 40, wrist_hud_max_m 0.80), logged every 10 s while shown; 0.15.2: the wrist HUD is the game's own art only (wrist_hud_mode 1), on TOP of the left forearm and never rolling with the wrist (wrist_hud_lock top); 0.15.1: the wrist gauge (W2): health (and resolve once found) painted from the game's values, always there when you look at your forearm - wrist_hud_mode 3 = our gauge + the game's own art above it; 0.15.0: the wrist HUD (W1): the game's own health / resolve rectangle on a quad on the outside of your left forearm when you look at it, cut from the room panel, the whole panel with the left hand at the head; shared block v16; every runtime extension logged; 0.14.4: the headset's own recenter (Meta button) recentres the game view, shared block v15, thumb / trigger touch for the VR fingers, five-option item wheel, shared block v14, item wheel + gesture indicator overlay, VR controllers: canonical controller per hand for Touch / Touch Plus / Index / Vive / WMR / HP / Pico / simple, haptics, pose prediction lead = measured pipeline lag, high GPU priority, pair-atomic xr=4, theatre screen, sharp UI layer: room-fixed HUD panel from the game, full-view cinematic UI, anamorphic 16:9 UI and flat frames of the square render)"

static FILE *g_log; static wchar_t g_dir[MAX_PATH];
static SRWLOCK logLineLock=SRWLOCK_INIT;
static void logf(const char *fmt, ...) {
    if (!g_log) return;
    AcquireSRWLockExclusive(&logLineLock);
    fprintf(g_log, "[%llu] ", (unsigned long long)GetTickCount64());
    va_list ap; va_start(ap, fmt); vfprintf(g_log, fmt, ap); va_end(ap); fputc('\n', g_log); fflush(g_log);
    ReleaseSRWLockExclusive(&logLineLock);
}

#include "gpu_load.h"
static gpu_load::Sampler g_gpuLoad;
#include "stall_probe.h"
static stall_probe::Probe g_stallProbe;
#include "xr_cadence.h"
#include "wait_trace.h"
static wait_trace::Monitor copyMonitor;
// Existing XR report cadence only. No logging from acquisition or submit.
static void drainCopyHistory() {
    copyMonitor.drain([](const wait_trace::Span &s,bool open) {
        const auto &a=s.first; const auto &b=s.last;
        logf("COPY HISTORY: %s%s host ticks %llu..%llu (%.2f ms across %u observations) generation %u game frame %u..%u | eye-copy target %llu..%llu observed complete %llu..%llu | host GPU completed %llu..%llu",
            s.pending?"published-incomplete":"no-new-publication",open?" ongoing":"",
            (unsigned long long)a.tick,(unsigned long long)b.tick,s.elapsed()/1000.,s.count,a.generation,a.frame,b.frame,
            (unsigned long long)a.published,(unsigned long long)b.published,(unsigned long long)a.copyDone,(unsigned long long)b.copyDone,
            (unsigned long long)a.hostDone,(unsigned long long)b.hostDone);
    });
    if(copyMonitor.dropped) {
        logf("COPY HISTORY: %u intervals omitted",copyMonitor.dropped);copyMonitor.dropped=0;
    }
}

namespace cadence_log {
static xr_cadence::History history;
static xr_cadence::Record report;
static std::atomic<bool> pending{false};
static std::atomic<bool> samplePending{false};
static bool enabled=false;
static DWORD WINAPI publishGpu(void*){
    char line[900];
    if(g_gpuLoad.report(line,sizeof line))logf("%s",line);
    gpu_conditions::Reading last[6];g_gpuLoad.history(last);
    if(last[5].present()){last[5].format(line,sizeof line);logf("GPU CONDITIONS/5s: %s",line);}
    samplePending.store(false,std::memory_order_release);return 0;
}
static void scheduleGpu(){
    // Looking up the six busiest process names calls OpenProcess and queries
    // each image path. Keep it off the OpenXR submission thread.
    if(g_gpuLoad.state.load()!=1||samplePending.exchange(true,std::memory_order_acq_rel))return;
    if(!QueueUserWorkItem(publishGpu,nullptr,WT_EXECUTEDEFAULT))samplePending.store(false,std::memory_order_release);
}
static DWORD WINAPI publish(void*){
    const auto &r=report;
    gpu_conditions::Reading recent[6];
    g_gpuLoad.history(recent);
    for(const auto &reading:recent)if(reading.present()){
        char line[360];reading.format(line,sizeof line);logf("XR CADENCE #%u GPU: %s",r.serial,line);
    }
    logf("XR CADENCE #%u: %s at QPC %llu us, shortest runtime period %u us, %u host rows. Columns: QPC us / game publications / L / R / wait / build / end / bridge / period us / flags (1 theatre, 2 FG context, 4 FG repeat, 8 Turbo).",
        r.serial,r.reduced?"host cadence below two-thirds":"host cadence recovered",r.event,r.base,r.count);
    // Keep formatting and disk writes out of the submission loop. Small batches
    // allow unrelated urgent device errors through the regular logger.
    for(unsigned i=0;i<r.count;){
        char line[1600];size_t n=0;
        for(unsigned j=0;j<8&&i<r.count;++j,++i){
            const auto &f=r.frames[i];
            const int bytes=snprintf(line+n,sizeof(line)-n," %llu/%llu/%u/%u/%u/%u/%u/%u/%u/%u",
                f.when,f.publications,f.left,f.right,f.wait,f.build,f.end,f.control,f.period,f.flags);
            if(bytes<0||size_t(bytes)>=sizeof(line)-n)break;
            n+=size_t(bytes);
        }
        if(!n)break;
        logf("XR CADENCE #%u:%s",r.serial,line);
    }
    pending.store(false,std::memory_order_release);
    return 0;
}
static void update(const xr_cadence::Frame &row,bool valid){
    if(!enabled||!history.add(row,valid)||pending.exchange(true,std::memory_order_acq_rel))return;
    history.capture(report);
    if(!QueueUserWorkItem(publish,nullptr,WT_EXECUTEDEFAULT))pending.store(false,std::memory_order_release);
}
}
#include "render_bridge.h"
#include "native_candidate_lease.h"
#include "crash_watch.h"
static GvShared *S; static HANDLE g_game; static u32 g_pid; static bool g_gameCode = false;   // g_gameCode: the handle may read the game's exit code (crash_watch.h)
static void setState(GvHostState st, const char *msg) {
    S->hostState = st; if (msg) { strncpy(S->hostMsg, msg, sizeof S->hostMsg - 1); S->hostMsg[sizeof S->hostMsg - 1] = 0; }
    logf("state %d %s", (int)st, msg ? msg : "");
}
static bool gameAlive() { return WaitForSingleObject(g_game, 0) == WAIT_TIMEOUT; }

// ---------------- OpenXR ----------------
static HMODULE lib; static PFN_xrGetInstanceProcAddr gipa;
static XrInstance inst; static XrSystemId sys; static XrSession sess; static XrSpace local, viewSp, fgHistorySpace;
#define XRFN(n) static PFN_##n n##_
XRFN(xrCreateInstance); XRFN(xrEnumerateApiLayerProperties); XRFN(xrDestroyInstance);
XRFN(xrGetSystem); XRFN(xrGetSystemProperties); XRFN(xrCreateSession); XRFN(xrDestroySession); XRFN(xrPollEvent); XRFN(xrBeginSession); XRFN(xrEndSession);
XRFN(xrWaitFrame); XRFN(xrBeginFrame); XRFN(xrEndFrame); XRFN(xrCreateReferenceSpace); XRFN(xrEnumerateSwapchainFormats); XRFN(xrCreateSwapchain);
XRFN(xrEnumerateSwapchainImages); XRFN(xrAcquireSwapchainImage); XRFN(xrWaitSwapchainImage); XRFN(xrReleaseSwapchainImage); XRFN(xrLocateViews);
XRFN(xrEnumerateViewConfigurationViews); XRFN(xrGetD3D12GraphicsRequirementsKHR); XRFN(xrResultToString); XRFN(xrGetInstanceProperties); XRFN(xrLocateSpace);
#define LOADFN(n) gipa(inst, #n, (PFN_xrVoidFunction *)&n##_)
static bool ok(XrResult r, const char *what) {
    if (XR_SUCCEEDED(r)) return true;
    char s[XR_MAX_RESULT_STRING_SIZE] = "?"; if (xrResultToString_ && inst) xrResultToString_(inst, r, s);
    // 0.7.1: rate-limited (a lost device made xrBeginFrame fail in a tight loop: 46 MB log); back off a little
    static const char *lastWhat = nullptr; static int lastR = 0; static u64 rep = 0;
    if (what == lastWhat && (int)r == lastR) { rep++; if (rep == 10 || rep % 10000 == 0) logf("XR FAIL %s -> %d %s (repeated %llu times)", what, (int)r, s, (unsigned long long)rep); Sleep(rep > 100 ? 10 : 0); return false; }
    lastWhat = what; lastR = (int)r; rep = 0;
    logf("XR FAIL %s -> %d %s", what, (int)r, s); return false;
}

#include "first_steps_input.h"
#define GOTVR_FIRST_STEPS_HOST 1
#include "xrinput.h"
#include "afw_visibility_xr.h"
static afw::visibility::Provider afwLens;

// ---------------- D3D12 ----------------
static ID3D12Device *dev; static ID3D12CommandQueue *queue; static LUID hostLuid;
static ID3D12CommandAllocator *alloc[3]; static ID3D12GraphicsCommandList *cl; static ID3D12Fence *ownFence; static HANDLE ownEv;
static u64 ownVal[3], ownNext = 1; static int ring;
static XrViewConfigurationView vcv[2];   // 0.18.13 (defined here: openShared logs the eye size against it)
static ID3D12Resource *tex[GV_TEXCOUNT]; static ID3D12Fence *gameFence; static LONG texGen; static u32 texW, texH; static DXGI_FORMAT texFmt;

struct Chain { XrSwapchain sc = XR_NULL_HANDLE; u32 w = 0, h = 0; ID3D12Resource *img[8] = {}; u32 n = 0; ID3D12DescriptorHeap *rtv = nullptr; u32 step = 0; DXGI_FORMAT fmt = DXGI_FORMAT_UNKNOWN; bool everReleased = false; bool broken = false; };
#include "xrwrist.h"   // v16 the wrist HUD (docs/WRIST_HUD.md W1)
static bool obsCapturePresent=false;
static obs_view_guard::Config obsView{};
static std::atomic<unsigned> obsViewLogMask{0};
static theatre_capture::OpaqueAlpha theatreAlpha;
static theatre_capture::Picture obsPicture;
static bool obsHidden=false;
static u32 obsMaxLayers=0;
static u64 obsReadAt=0;
static bool g_eyeBlit = false, g_hdrEye8 = true;   // 25 Nov xreyeblit.h (vr_hdr_eye_8bit)
static Chain eyeSc[2]; static Chain uiSc;   // v7: the game UI on its own quad layer
static bool wuiLook(const GvShared::Wui *e, u32 n) { for (u32 i = 0; i < n && i < GV_WUI_N; i++) if (e[i].kind == GV_WUI_INVESTIGATE) return true; return false; }
static u32 wuiBudget(u32 limit,u32 used,bool investigating) {
    // Normally retain four layers for the wrist, wheel and effects. When all
    // four would be withheld, give one to the prompt and preserve the fade.
    if (limit>used+4) return limit-used-4;
    return investigating && limit>used+1 ? 1u : 0u;
}
static int g_uiFullShared = 1; static float g_uiFullDist = 2.0f;   /* 0.16.13 ui_full_shared / ui_full_dist_m */
static u32 g_roomMaxWidth=16384,g_roomMaxHeight=16384;
static Chain wuiSc; static u32 g_maxLayers = 16; static u64 wuiShown = 0, wuiFrames = 0, wuiCut = 0;   // v21 the world-space UI: its rectangles of the UI image, on quads at their anchors
// v19 (0.15.10) the depth layer: the game's per-eye depth (R32_FLOAT, reversed-Z, infinite far) -> a D32_FLOAT depth swapchain per eye,
// chained to each projection view as XrCompositionLayerDepthInfoKHR (nearZ = infinity at depth 0, farZ = the near plane at depth 1)
static ID3D12Resource *ltex[GV_LAYCOUNT], *lztex[GV_LAYCOUNT]; static bool layOpen = false; static float g_layExposure = 1.0f; static int g_layOn = 1; static float g_layOcc = 1.18f;   /* 0.18.75 afw_layer_occlusion */   // 0.18.27 v30 the other eye's layer (afwl; afw_other_trans_exposure, afw_layer_composite)
static ID3D12Resource *mtex[GV_TEXCOUNT];   // 0.18.32 W2 each eye image's motion vectors (shared v31, afw_temporal)
static ID3D12Resource *dtex[GV_TEXCOUNT]; static Chain depSc[2]; static bool depthUse = false, depthSame = false;   // 0.18.4 depthSame: also for non-AFW images (xr_depth_layer=1)
struct DepShown { bool valid = false; float nearM = 0.1f; }; static DepShown depShown[2];
static afw_hud::Readers afwHudReaders;
static ID3D12Resource *uiTex[GV_UITEX]; static LONG uiGenOpen = 0, uiGenFailed = 0; static u64 uiRetireFence = 0;
static u32 uiTexSerial = 0;   // counts every release of uiTex. uiGenOpen cannot tell: after destroyChains the same generation is opened again, as new objects
static u64 afwCameraSkips=0;
static u64 r3noB[10] = {};   /* 0.18.58 R3-5: [0] fixed eye, [1] Ctrl+Alt+A, [2] no depth, [3] depth of another frame, [4] no size, [5] age < 0, [6] older than 4 ticks, [7] not older than A, [8] present */
struct Shown { bool afwSyntheticOnly=false; int32_t presentationRect[4]{};bool presentationRectValid=false; native_candidate::Snapshot source{}; bool handsStill=false; u32 epoch=0,localOrigin=0; u32 mvW = 0, mvH = 0, mvFrame = 0; float guideMs = 0; float guideJitter[2]{}; bool guideJitterValid=false; u64 guideCutSerial=0; bool valid = false; u32 tex = 0; u32 frame = 0; u64 fence = 0; GvPose pose{}; float fov[4]{}; u32 flags = 0; u32 ticket = 0; u32 dW = 0, dH = 0, dFrame = 0; float dNear = 0; GvPose raw{}; float ancO[3]{}, ancL[9]{}; u32 ancOk = 0, rebFrame = 0; GvPose imgPose{}; float imgFov[4]{}; u32 imgFrame = 0, imgFlags = 0, imgTicket = 0; GvPose grip[2]{}; u32 gripOk = 0; GvSurface surface{}; };   /* 0.18.61 R3-3 (v33): the grips the image's hands were posed from */   /* 0.18.59 audit 2226 FIX 1: the image's own frame tag and flags as read - shown[e] overwrites frame / flags (and pose) with the warp's once shown */   /* 0.18.55: imgPose = the image's published pose as read - pose itself is overwritten with the warp's destination once shown (shown[e]) */   /* 0.18.55 R3-2 (v32): the raw XR pose and the world anchor */   // 0.18.4 ticket: GvSlot::ticket; 0.18.12 (v28, rubric 3.2) its depth: GvSlot::dW / dH / dFrame / dNear, read with it under the seqlock
// 0.18.55 R3-2 (docs/AFW_DIRECTIVE_20261105.md; guide 4.5, 5, 8; afwmotion.h): resolve 3's held world - B's raw pose re-based into A's anchor (the
// matrix model, carries walking) when the four checks pass, else B's raw pose turned by the body yaw (the XR model) for this present only.
// Counted per reason on the beat line with the worst value of each check; the DLL's own re-base (afw_anchor_rebase) against the host's matrix
// model as a consistency number.
namespace afw { struct Grips { bool still=false,anchored=false; u32 mask = 0,quiet=0; float q[2][4]{}, a[2][3]{}, b[2][3]{}; afw_surface::Pair material{}; }; static Grips grips; }   // 0.18.61 R3-3: rule 2's rigid move for this warp (r3m::grips -> xrafw.h tp[12..31] / hprm2.xyz when the layer is absent)
namespace r3m {
static int lastReason=-1;
static u64 n[afwm::kReasons] = {}; static float worst[5] = {}; static float walkMax = 0.0f; static double walkSum = 0.0; static u64 walkN = 0; static u64 nRebasedA = 0, nPairSkip = 0;
static afwm::Pose P(const GvPose &g) { afwm::Pose p; memcpy(p.q, g.q, 16); memcpy(p.p, g.p, 12); return p; }
static afwm::Anc An(const Shown &s) { afwm::Anc a; memcpy(a.o, s.ancO, 12); memcpy(a.L, s.ancL, 36); a.ok = s.ancOk != 0; return a; }
static bool choose(const Shown &a, const Shown &b, const GvPose &dst, bool pair, GvPose &out, int *why = nullptr, bool count = true, GvPose *inA=nullptr) {   // 0.18.62 why / count: the capture asks without counting
    afwm::Res r; afwm::decide(P(b.raw), An(b), P(b.imgPose), P(a.raw), P(a.imgPose), An(a), P(dst), pair && a.rebFrame == b.rebFrame, r); lastReason=(int)r.reason; if (why) *why = (int)r.reason;
    const bool stable=inA && pair && a.rebFrame==b.rebFrame && r.reason==afwm::kMatrix;
    if(stable){memcpy(inA->q,r.inA.q,16);memcpy(inA->p,r.inA.p,12);}
    if (!count) { memcpy(out.q, r.pose.q, 16); memcpy(out.p, r.pose.p, 12); return stable; } n[r.reason]++; if (pair && a.rebFrame != b.rebFrame) nPairSkip++;
    if (memcmp(&a.raw, &a.imgPose, sizeof a.imgPose) != 0) nRebasedA++;   // A itself re-based into an image not yet copied
    if (r.reason != afwm::kNoAnchor) { worst[0] = fmaxf(worst[0], r.basisDeg); worst[1] = fmaxf(worst[1], r.turnDeg); worst[2] = fmaxf(worst[2], r.eyeDeg); worst[3] = fmaxf(worst[3], 1000.0f * r.eyeM); worst[4] = fmaxf(worst[4], r.camM);
        walkSum += r.camM; walkN++; walkMax = fmaxf(walkMax, r.camM); }
    memcpy(out.q, r.pose.q, 16); memcpy(out.p, r.pose.p, 12); return stable; }
// 0.18.61 R3-3 (guide 4.7 / 9.7 run 25): the held eye's foreground moved RIGIDLY with the nearer grip, from the held image's grip to the fresh image's,
// both expressed in the frame the warp uses for that image (B: raw -> the pose the motion model chose; A: raw -> its published pose), R = Rb * Ra^T,
// origin a, destination b. Off (mask 0) when either image lacks a grip; counted
static u64 nGrip = 0, nNoGrip = 0; static float gripMoveMax = 0.0f; static double gripMoveSum = 0.0; static u64 gripMoveN = 0;
static void qmul(const float *a, const float *b, float *o) { o[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]; o[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1]; o[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0]; o[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3]; }
static void qrot(const float *q, const float *v, float *o) { const float t[3] = {2 * (q[1] * v[2] - q[2] * v[1]), 2 * (q[2] * v[0] - q[0] * v[2]), 2 * (q[0] * v[1] - q[1] * v[0])}; o[0] = v[0] + q[3] * t[0] + (q[1] * t[2] - q[2] * t[1]); o[1] = v[1] + q[3] * t[1] + (q[2] * t[0] - q[0] * t[2]); o[2] = v[2] + q[3] * t[2] + (q[0] * t[1] - q[1] * t[0]); }
static void qconj(const float *q, float *o) { o[0] = -q[0]; o[1] = -q[1]; o[2] = -q[2]; o[3] = q[3]; }
// the grip g (raw room) into the frame where the image's raw pose `raw` is `used`: M = used * raw^-1
static void into(const GvPose &raw, const GvPose &used, const GvPose &g, float *q, float *p) { float ri[4], m[4]; qconj(raw.q, ri); qmul(used.q, ri, m); qmul(m, g.q, q);
    const float d[3] = {g.p[0] - raw.p[0], g.p[1] - raw.p[1], g.p[2] - raw.p[2]}; float r[3]; qrot(m, d, r); for (int c = 0; c < 3; c++) p[c] = used.p[c] + r[c]; }
static void grips(const Shown &a, const GvPose &aUsed, const Shown &b, const GvPose &bUsed, afw::Grips &G, bool count = true) {
    G = {};
    // The camera timestamp belongs to each input even without a valid
    // surface solve. The shader's age lane is independent of grip validity.
    G.material.j[0].h[3]=afw_frame::elapsedMs(a.surface.renderUs,b.surface.renderUs);
    bool const nativePair=(a.surface.mask & b.surface.mask & afw_surface::NativePose)!=0;
    if (!(a.gripOk & b.gripOk & 3u)) { if (count) nNoGrip++; if(!nativePair || a.gripOk || b.gripOk)return; }
    for (int h = 0; h < 2; h++) { if (!((a.gripOk & b.gripOk) & (1u << h))) continue; float qa[4], pa[3], qb[4], pb[3]; into(b.raw, bUsed, b.grip[h], qa, pa); into(a.raw, aUsed, a.grip[h], qb, pb);
        float qai[4]; qconj(qa, qai); qmul(qb, qai, G.q[h]); for (int c = 0; c < 3; c++) { G.a[h][c] = pa[c]; G.b[h][c] = pb[c]; } G.mask |= 1u << h;
        const float mv = sqrtf((pb[0] - pa[0]) * (pb[0] - pa[0]) + (pb[1] - pa[1]) * (pb[1] - pa[1]) + (pb[2] - pa[2]) * (pb[2] - pa[2])); if (count) { gripMoveSum += mv; gripMoveN++; if (mv > gripMoveMax) gripMoveMax = mv; } }
    G.still=a.handsStill && G.mask==3;
    auto quiet=[](u32 flags) {
        return ((flags&GV_SLOT_QUIET_LEFT)?1u:0u) | ((flags&GV_SLOT_QUIET_RIGHT)?2u:0u);
    };
    G.quiet=afw_quiet::paired(quiet(a.imgFlags),quiet(b.imgFlags),G);
    // The rigid history for moving geometry elsewhere maps B to A. Here
    // inverse-map only lighting at fresh A points into the same eye B.
    const u32 mask=lastReason==afwm::kMatrix ? afw_surface::common(a,b):0;
    if(mask) {
        bool anyValid=false;
        for(int i=0;i<6;i++) {
            const bool hilt=i==3 && (mask&afw_surface::SheathedHilt);
            if(!hilt && !(mask&(1u<<i)))continue;
            if(hilt && (G.mask!=3 || !G.material.j[2].f[3] ||
                        !(G.material.j[0].h[3]>0 && G.material.j[0].h[3]<=50.f)))continue;
            float f[4],h[4],inv[4];
            afw_surface::Joint v{};
            into(a.raw,aUsed,a.surface.pose[i],f,v.f);
            into(b.raw,bUsed,b.surface.pose[i],h,v.h);
            qconj(f,inv);qmul(h,inv,v.q);
            if(!afw_surface::rotation(v.q)||!afw_surface::valid(v))continue;
            v.f[3]=hilt?0.f:1.f;
            if(i==3) {
                GvPose t=a.surface.pose[3];memcpy(t.p,a.surface.tip,12);
                float tip[3];into(a.raw,aUsed,t,f,tip);
                if(hilt) {
                    // The fresh grip and its rotation must predict the actual
                    // pommel in the older image too, across either eye's rebase.
                    t=b.surface.pose[3];memcpy(t.p,b.surface.tip,12);
                    float end[3],axis[3],predicted[3],residual[3];
                    into(b.raw,bUsed,t,h,end);
                    for(int k=0;k<3;k++)axis[k]=tip[k]-v.f[k];
                    qrot(v.q,axis,predicted);
                    for(int k=0;k<3;k++)residual[k]=end[k]-v.h[k]-predicted[k];
                    const float length2=afw_surface::dot(axis,axis);
                    // 26.26 native cm at world scales from 0.5 to 2.
                    if(!(length2>.11f*.11f && length2<.60f*.60f &&
                         afw_surface::dot(residual,residual)<.003f*.003f))continue;
                }
                memcpy(G.material.tip,tip,12);
            }
            // skin[11].w is exclusive to the paired sheathed hilt. Leave
            // skin[10].w clear to preserve the no-blade shader variant.
            v.h[3]=hilt?1.f:G.material.j[i].h[3]; // preserve joint 0's age lane
            G.material.j[i]=v;
            anyValid=true;
        }
        if(anyValid)G.material.tip[3]=float(a.surface.frame-b.surface.frame);
        if(anyValid && nativePair)G.material.j[1].h[3]=1.f;
    }
    if (count && G.mask) nGrip++; }
}   // namespace r3m
// 0.18.59 audit 2226 FIX 1: per 10 s, the pose each warp source was taken from against the image's own published pose - [0] the native eye's late
// warp A, [1] its B, [2] the other eye's warp A, [3] its B (under resolve 3 B is the motion model's: the DLL's re-base, ~0 mm)
namespace srcp { static double sMm[4] = {}, sDeg[4] = {}; static float mMm[4] = {}, mDeg[4] = {}; static u64 n[4] = {};
static void note(int k, const GvPose &used, const GvPose &own) { const double dx = used.p[0] - own.p[0], dy = used.p[1] - own.p[1], dz = used.p[2] - own.p[2]; const float mm = (float)(1000.0 * sqrt(dx * dx + dy * dy + dz * dz));
    const double nu = (double)used.q[0] * used.q[0] + (double)used.q[1] * used.q[1] + (double)used.q[2] * used.q[2] + (double)used.q[3] * used.q[3], no = (double)own.q[0] * own.q[0] + (double)own.q[1] * own.q[1] + (double)own.q[2] * own.q[2] + (double)own.q[3] * own.q[3];
    const double qd = fabs((double)used.q[0] * own.q[0] + (double)used.q[1] * own.q[1] + (double)used.q[2] * own.q[2] + (double)used.q[3] * own.q[3]) / (nu > 0 && no > 0 ? sqrt(nu * no) : 1.0); const float deg = (float)(2.0 * acos(qd > 1.0 ? 1.0 : qd) * 57.29578);   // 0.18.62 audit 0018 note 8b: normalised (the floor was 0.01 deg)
    sMm[k] += mm; sDeg[k] += deg; if (mm > mMm[k]) mMm[k] = mm; if (deg > mDeg[k]) mDeg[k] = deg; n[k]++; }
}   // namespace srcp
#include "host_image_leases.inc"
template<class Ready>
static afw_layer_lease::Pick borrowAfwLayer(const afw_layer_lease::Source& a,u32 mask,bool keep,Ready ready) {
    return afw_layer_lease::select(S,a,mask,[&](const GvLayer& layer) {
        return ltex[layer.tex] && layer.w && layer.h && layer.w<=texW && layer.h<=texH &&
            layer.nearM>0 && std::isfinite(layer.nearM) && ready(layer);
    },borrowed_images::take,borrowed_images::owns,borrowed_images::dropUnread,
        [&](unsigned image){borrowed_images::use(image,keep || borrowed_images::entries[image].keep);});
}
static Shown shown[2];   // what each eye's swapchain currently shows (declared pose/fov)

static ID3D12GraphicsCommandList *beginCl() {
    ring = (ring + 1) % 3;
    // frame() established completion before entering this frame.
    alloc[ring]->Reset(); cl->Reset(alloc[ring], nullptr); return cl;
}
static bool submitCl() {
    const HRESULT closed=cl->Close();
    ID3D12CommandList *lists[]={cl};
    queue->ExecuteCommandLists(1,lists);
    ownVal[ring]=ownNext++;
    const HRESULT signaled=queue->Signal(ownFence,ownVal[ring]);
    borrowed_images::submitted(ownVal[ring]);
    return SUCCEEDED(closed) && SUCCEEDED(signaled);
}
static D3D12_RESOURCE_BARRIER barrier(ID3D12Resource *r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b) {
    D3D12_RESOURCE_BARRIER x{}; x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; x.Transition.pResource = r;
    x.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES; x.Transition.StateBefore = a; x.Transition.StateAfter = b; return x;
}
static DXGI_FORMAT typeless(DXGI_FORMAT f) {
    switch (f) {
    case DXGI_FORMAT_R8G8B8A8_UNORM: case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: case DXGI_FORMAT_R8G8B8A8_TYPELESS: return DXGI_FORMAT_R8G8B8A8_TYPELESS;
    case DXGI_FORMAT_B8G8R8A8_UNORM: case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: case DXGI_FORMAT_B8G8R8A8_TYPELESS: return DXGI_FORMAT_B8G8R8A8_TYPELESS;
    case DXGI_FORMAT_R10G10B10A2_UNORM: case DXGI_FORMAT_R10G10B10A2_TYPELESS: return DXGI_FORMAT_R10G10B10A2_TYPELESS;
    case DXGI_FORMAT_R16G16B16A16_FLOAT: case DXGI_FORMAT_R16G16B16A16_TYPELESS: return DXGI_FORMAT_R16G16B16A16_TYPELESS;
    default: return f;
    }
}
static DXGI_FORMAT srgbOf(DXGI_FORMAT f) {
    if (f == DXGI_FORMAT_R8G8B8A8_UNORM) return DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    if (f == DXGI_FORMAT_B8G8R8A8_UNORM) return DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    return f;
}

static bool makeChain(Chain &c, u32 w, u32 h, DXGI_FORMAT want, XrSwapchainUsageFlags extraUsage = 0, u32 levels = 1) {
    std::vector<int64_t> fm;
    if (!ok(xr_swapchain_formats::read([](u32 capacity, u32 *count, int64_t *formats) { return xrEnumerateSwapchainFormats_(sess, capacity, count, formats); }, fm), "xrEnumerateSwapchainFormats")) return false;
    DXGI_FORMAT pick = DXGI_FORMAT_UNKNOWN;
    for (auto f : fm) if ((DXGI_FORMAT)f == want) { pick = want; break; }
    if (pick == DXGI_FORMAT_UNKNOWN) for (auto f : fm) if (typeless((DXGI_FORMAT)f) == typeless(want)) { pick = (DXGI_FORMAT)f; break; }
    if (pick == DXGI_FORMAT_UNKNOWN) { logf("no swapchain format compatible with %d", (int)want); return false; }
    XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    ci.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT | extraUsage;
    ci.format = pick; ci.sampleCount = 1; ci.width = w; ci.height = h; ci.faceCount = 1; ci.arraySize = 1; ci.mipCount = levels;
    if (!ok(xrCreateSwapchain_(sess, &ci, &c.sc), "xrCreateSwapchain")) return false;
    c.w = w; c.h = h; c.fmt = pick;
    XrSwapchainImageD3D12KHR im[8]; for (auto &i : im) i = {XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR};
    u32 n = 0; xrEnumerateSwapchainImages_(c.sc, 0, &n, nullptr); n = n > 8 ? 8 : n;
    if (!ok(xrEnumerateSwapchainImages_(c.sc, n, &n, (XrSwapchainImageBaseHeader *)im), "xrEnumerateSwapchainImages")) return false;
    c.n = n; for (u32 i = 0; i < n; i++) c.img[i] = im[i].texture;
    D3D12_DESCRIPTOR_HEAP_DESC hd{}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; hd.NumDescriptors = n;
    if (FAILED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&c.rtv)))) return false;
    c.step = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    D3D12_CPU_DESCRIPTOR_HANDLE hh = c.rtv->GetCPUDescriptorHandleForHeapStart();
    for (u32 i = 0; i < n; i++) { D3D12_RENDER_TARGET_VIEW_DESC rv{}; rv.Format = pick; rv.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D; dev->CreateRenderTargetView(c.img[i], &rv, {hh.ptr + (SIZE_T)i * c.step}); }
    logf("swapchain %ux%u format %d (wanted %d), %u images", w, h, (int)pick, (int)want, n);
    return true;
}
static bool makeDepthChain(Chain &c, u32 w, u32 h) {
    std::vector<int64_t> fm;
    if (!ok(xr_swapchain_formats::read([](u32 capacity, u32 *count, int64_t *formats) { return xrEnumerateSwapchainFormats_(sess, capacity, count, formats); }, fm), "xrEnumerateSwapchainFormats")) return false;
    bool have = false; for (auto f : fm) if ((DXGI_FORMAT)f == DXGI_FORMAT_D32_FLOAT) have = true;
    if (!have) { logf("depth layer: the runtime offers no D32_FLOAT swapchain -> off"); return false; }
    XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    ci.usageFlags = XR_SWAPCHAIN_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
    ci.format = DXGI_FORMAT_D32_FLOAT; ci.sampleCount = 1; ci.width = w; ci.height = h; ci.faceCount = 1; ci.arraySize = 1; ci.mipCount = 1;
    if (!ok(xrCreateSwapchain_(sess, &ci, &c.sc), "xrCreateSwapchain(depth)")) return false;
    c.w = w; c.h = h; c.fmt = DXGI_FORMAT_D32_FLOAT;
    XrSwapchainImageD3D12KHR im[8]; for (auto &i : im) i = {XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR};
    u32 n = 0; xrEnumerateSwapchainImages_(c.sc, 0, &n, nullptr); n = n > 8 ? 8 : n;
    if (!ok(xrEnumerateSwapchainImages_(c.sc, n, &n, (XrSwapchainImageBaseHeader *)im), "xrEnumerateSwapchainImages(depth)")) return false;
    c.n = n; for (u32 i = 0; i < n; i++) c.img[i] = im[i].texture;
    logf("depth swapchain %ux%u D32_FLOAT, %u images", w, h, n); return true;
}
static void killChain(Chain &c) { if (c.sc) { PFN_xrDestroySwapchain d = nullptr; gipa(inst, "xrDestroySwapchain", (PFN_xrVoidFunction *)&d); if (d) d(c.sc); } if (c.rtv) c.rtv->Release(); c = Chain{}; }
// CPU-painted layers all support both BGRA and RGBA. Use the same order as
// the projection and retain the other order for runtimes rejecting a size.
static bool makeOverlayChain(Chain &chain, u32 w, u32 h) {
    const auto preferred = hud_swapchain::overlayFormat(eyeSc[0].fmt);
    const auto alternate = preferred == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB
        ? DXGI_FORMAT_B8G8R8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    for (auto format : {preferred, alternate}) {
        if (makeChain(chain, w, h, format)) return true;
        killChain(chain);
    }
    return false;
}
#include "xrkey.h"
#include "hud_menu_mips.h"   // hud_menu_mips (1; 0 = as before): filtered smaller levels of the HUD / menu image
#include "xreyeblit.h"   // 25 Nov: a 10-bit (HDR) eye image into an 8-bit sRGB swapchain, the same light (OFXR takes 8-bit only)
static void destroyChains() {
    if(S && ownFence && afwHudReaders.pending())afwHudReaders.retire(*S,ownFence->GetCompletedValue());
    killChain(wrist::sc); killChain(wuiSc); killChain(depSc[0]); killChain(depSc[1]); depthUse = depthSame = false; depShown[0] = depShown[1] = DepShown{}; if (S) S->hostDepthOk = 0;
    if (uiSc.sc) { PFN_xrDestroySwapchain d = nullptr; gipa(inst, "xrDestroySwapchain", (PFN_xrVoidFunction *)&d); if (d) d(uiSc.sc); } if (uiSc.rtv) uiSc.rtv->Release(); uiSc = Chain{}; S->uiOk = 0;
    for (auto &t : uiTex) if (t) { t->Release(); t = nullptr; } uiGenOpen = uiGenFailed = 0; uiRetireFence = 0; key::srvGen = -1; ++uiTexSerial; hud_menu_mips::detach();
    for (auto &c : eyeSc) { if (c.sc) { PFN_xrDestroySwapchain d = nullptr; gipa(inst, "xrDestroySwapchain", (PFN_xrVoidFunction *)&d); if (d) d(c.sc); } if (c.rtv) c.rtv->Release(); c = Chain{}; shown[&c - eyeSc] = Shown{}; } }

// Open the game's shared textures when it publishes a new generation. texGen is only committed on success
// (review #3); on any failure nothing from the old generation stays usable.
static void invalidateAfwSharedViews();
static void prepareSparkProjection(DXGI_FORMAT format);
static LONG failedGen = 0;
#include "shared_open_retry.h"
static shared_open_retry::State sharedOpenRetry;
static bool dropShared() {
    // Never destroy shared views or runtime chains while submitted GPU work uses them.
    if(ownFence) for(auto value:ownVal) if(ownFence->GetCompletedValue()<value) return false;
    borrowed_images::abandon();
    invalidateAfwSharedViews();
    render_bridge::reset();
    S->imagesOk = 0;
    destroyChains();
    for (auto &t : tex) if (t) { t->Release(); t = nullptr; }
    for (auto &t : dtex) if (t) { t->Release(); t = nullptr; }
    for (auto &t : mtex) if (t) { t->Release(); t = nullptr; }   // 0.18.32
    for (auto &t : ltex) if (t) { t->Release(); t = nullptr; } for (auto &t : lztex) if (t) { t->Release(); t = nullptr; } layOpen = false;   // 0.18.27
    texGen = 0;
    return true;
}
static void openLayerImages(LONG g){
    wchar_t nm[96],sfx[32];
    if (S->layerOn) {   // 0.18.27 v30 the other eye's layer images (the game made them with this generation: afw_other_trans / afw_near_pass 1)
        bool lk = true; for (int i = 0; i < GV_LAYCOUNT && lk; i++) for (int k = 0; k < 2 && lk; k++) { _snwprintf(sfx, 32, k ? L"_g%ld_lzd%d" : L"_g%ld_lay%d", (long)g, i); sfx[31] = 0; gvName(nm, 96, g_pid, sfx); HANDLE h = nullptr; ID3D12Resource *&t = k ? lztex[i] : ltex[i];
            HRESULT hr = dev->OpenSharedHandleByName(nm, GENERIC_ALL, &h); if (SUCCEEDED(hr) && h) hr = dev->OpenSharedHandle(h, IID_PPV_ARGS(&t)); if (h) CloseHandle(h); if (FAILED(hr) || !t) { logf("layer: open %ls failed 0x%08lx -> no layer composite", nm, (unsigned long)hr); lk = false; } }
        if (!lk) { for (auto &t : ltex) if (t) { t->Release(); t = nullptr; } for (auto &t : lztex) if (t) { t->Release(); t = nullptr; } } layOpen = lk; if (lk) logf("opened the other eye's layer images gen %ld (x%d)", g, GV_LAYCOUNT); }
}
// For an AFW ring created after the eyes, wait for one coherent publication
// from this generation. A local diagnostic dump publishes no shared layer.
// This opens handles only. Normal exact-fence leases still precede sampling.
static void openDeferredLayers(){
    if(layOpen || !S->layerOn || !S->afwOn || !S->imagesOk || texGen<=0 || S->texGen!=texGen)return;
    static LONG attempted=0;static u64 retryAt=0;
    if(attempted==texGen && GetTickCount64()<retryAt)return;
    for(auto& x:S->layer){
        bool current=false;
        if(!gvRead(&x.seq,[&]{current=x.fence && x.gen==(u32)texGen;}) || !current)continue;
        if(S->texGen!=texGen || !S->layerOn)return;
        openLayerImages(texGen);
        if(!layOpen){attempted=texGen;retryAt=GetTickCount64()+2000;}
        return;
    }
}
static void openShared() {
    LONG g = S->texGen; if (g == texGen || g <= 0 || g == failedGen) return;
    if(!sharedOpenRetry.ready(g,GetTickCount64()))return;
    if(!dropShared()) return;
    if (memcmp(&S->gameLuid, &hostLuid, sizeof(LUID)) != 0) {
        logf("game GPU %08lx:%08lx differs from the headset runtime's GPU %08lx:%08lx -> cannot share images", S->gameLuid.HighPart, S->gameLuid.LowPart, hostLuid.HighPart, hostLuid.LowPart);
        setState(GV_HOST_RUNNING, "game runs on a different GPU than the headset runtime: set the game to the same GPU"); failedGen = g; return;
    }
    bool good = true, sharedOpenFailed=false; wchar_t nm[96], sfx[32];
    for (int i = 0; i < GV_TEXCOUNT && good; i++) {
        _snwprintf(sfx, 32, L"_g%ld_tex%d", (long)g, i); sfx[31] = 0; gvName(nm, 96, g_pid, sfx); HANDLE h = nullptr;
        HRESULT hr = dev->OpenSharedHandleByName(nm, GENERIC_ALL, &h);
        if (SUCCEEDED(hr) && h) hr = dev->OpenSharedHandle(h, IID_PPV_ARGS(&tex[i]));
        if (FAILED(hr) || !tex[i]) { logf("open %ls failed 0x%08lx", nm, (unsigned long)hr); good = false; sharedOpenFailed=true; }
        if (h) CloseHandle(h);
    }
    if (good && !gameFence) {
        gvName(nm, 96, g_pid, L"_fence"); HANDLE h = nullptr;
        HRESULT hr = dev->OpenSharedHandleByName(nm, GENERIC_ALL, &h);
        if (SUCCEEDED(hr) && h) hr = dev->OpenSharedHandle(h, IID_PPV_ARGS(&gameFence));
        if (FAILED(hr) || !gameFence) { logf("open fence failed 0x%08lx", (unsigned long)hr); good = false; sharedOpenFailed=true; }
        if (h) CloseHandle(h);
    }
    if (good) {
        texW = S->texW; texH = S->texH; texFmt = (DXGI_FORMAT)S->texFmt;
        if (typeless(texFmt) != DXGI_FORMAT_R8G8B8A8_TYPELESS && typeless(texFmt) != DXGI_FORMAT_B8G8R8A8_TYPELESS)
            logf("note: game image format %d is not 8-bit; colours may look washed out (turn HDR off)", (int)texFmt);
        // swapchains follow the game's image size/format (sRGB view of 8-bit UNORM: the game writes gamma-encoded values)
        // 25 Nov: a 10-bit (HDR) image goes into an 8-bit sRGB swapchain through eyeblit (xreyeblit.h) - the light the format-24 swapchain showed,
        // in a format OFXR's generator accepts. Anything failing -> the 10-bit swapchain as before.
        g_eyeBlit = false;
        const bool blitWanted = g_hdrEye8 && eyeblit::tenBit(texFmt) && eyeblit::init(DXGI_FORMAT_R8G8B8A8_UNORM_SRGB);
        for (int e = 0; e < 2 && good; e++) good = makeChain(eyeSc[e], texW, texH, blitWanted ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : srgbOf(texFmt));
        if (good && blitWanted) {
            if (eyeSc[0].fmt == eyeSc[1].fmt && typeless(eyeSc[0].fmt) == DXGI_FORMAT_R8G8B8A8_TYPELESS && eyeblit::init(eyeSc[0].fmt)) g_eyeBlit = true;
            else { logf("HDR eye image: the runtime gave format %d - the 10-bit swapchain as before", (int)eyeSc[0].fmt); killChain(eyeSc[0]); killChain(eyeSc[1]);
                for (int e = 0; e < 2 && good; e++) good = makeChain(eyeSc[e], texW, texH, srgbOf(texFmt)); }
        }
    }
    if (!good) {
        dropShared();
        if(sharedOpenFailed) {
            const auto delay=sharedOpenRetry.failed(g,GetTickCount64());
            logf("shared generation %ld not open -> retry in %u ms (attempt %u)",g,delay,sharedOpenRetry.attempts);
        } else {
            logf("shared generation %ld swapchain creation failed -> waiting for a new generation",g);
            failedGen=g;
        }
        return;
    }
    sharedOpenRetry.reset();
    openLayerImages(g);
    if (S->mode==4 && eyeblit::tenBit(texFmt)) eyeblit::readPaperWhite();
    texGen = g; S->imagesOk = 1;
    prepareSparkProjection(eyeSc[0].fmt);
    if(obsCapturePresent){
        logf("OBS Mirror: opaque theatre alpha %s (format %d)",
             theatreAlpha.prepare(dev,eyeSc[0].fmt)?"ready":"unavailable, keeping native menu",int(eyeSc[0].fmt));
        logf("OBS Mirror: fitted menu image %s",obsPicture.prepare(dev,eyeSc[1].fmt)?"ready":"using normal headset menu");
    }
    logf("opened shared eye textures gen %ld: %ux%u format %d", g, texW, texH, (int)texFmt);
    {   // 0.18.13 (docs/AFW_MASTER_PLAN.md Phase 0 / DLSS_STEREO_PLAN 3.9): the eye image against the runtime's recommended per-eye size - above ~1.2 x the extra
        // pixels are resampled away by the compositor and only cost render time (the AFW tick)
        const u32 rw = vcv[0].recommendedImageRectWidth, rh = vcv[0].recommendedImageRectHeight; const double k = rw ? (double)texW / (double)rw : 0.0;
        if (rw) logf("render_size: eye image %ux%u = %.2f x the runtime's recommended %ux%u (Phase 0 target 1.0-1.2 x)%s", texW, texH, k, rw, rh, k > 1.25 ? " - ABOVE: lower render_size" : k < 0.95 ? " - below the recommended size" : ""); }
    if (S->depthOn) {   // v19 the depth layer (the game sends it with xr_depth_layer = 1); 0.17.0 also the AFW warp's depth (vr_afw = 1)
        bool dk = true;
        for (int i = 0; i < GV_TEXCOUNT && dk; i++) { _snwprintf(sfx, 32, L"_g%ld_dep%d", (long)g, i); sfx[31] = 0; gvName(nm, 96, g_pid, sfx); HANDLE h = nullptr;
            HRESULT hr = dev->OpenSharedHandleByName(nm, GENERIC_ALL, &h); if (SUCCEEDED(hr) && h) hr = dev->OpenSharedHandle(h, IID_PPV_ARGS(&dtex[i])); if (h) CloseHandle(h);
            if (FAILED(hr) || !dtex[i]) { logf("depth layer: open %ls failed 0x%08lx -> off", nm, (unsigned long)hr); dk = false; } }
        if (!dk) { for (auto &t : dtex) if (t) { t->Release(); t = nullptr; } logf("depth images: not opened -> no depth layer, no AFW"); }
        if (dk && S->mvOn) { bool mk = true;   // 0.18.32 W2 the motion vectors beside the depth (afw_temporal in the game)
            for (int i = 0; i < GV_TEXCOUNT && mk; i++) { _snwprintf(sfx, 32, L"_g%ld_mv%d", (long)g, i); sfx[31] = 0; gvName(nm, 96, g_pid, sfx); HANDLE h = nullptr;
                HRESULT hr = dev->OpenSharedHandleByName(nm, GENERIC_ALL, &h); if (SUCCEEDED(hr) && h) hr = dev->OpenSharedHandle(h, IID_PPV_ARGS(&mtex[i])); if (h) CloseHandle(h);
                if (FAILED(hr) || !mtex[i]) { logf("AFW temporal: open %ls failed 0x%08lx -> no motion vectors", nm, (unsigned long)hr); mk = false; } }
            if (!mk) for (auto &t : mtex) if (t) { t->Release(); t = nullptr; }
            logf("AFW temporal: motion-vector images %s (format %u, span %u)", mk ? "open" : "none", S->mvFmt, S->mvSpan); }
        // 0.18.4 (docs/AFW_REVIEW_0_22_56.md 2.1): depthLayer bit 0 = xr_depth_layer (same-frame images too), bit 1 = vr_afw - AFW implies the depth
        // layer for its own frames, else the runtime's timewarp is rotation-only on AFW frames and the W1 wobble comes back with the default INI
        const LONG dl = S->depthLayer;
        bool lay = dk && gvDepthChains(dl) && xin::extOn("XR_KHR_composition_layer_depth"); if (dk && gvDepthChains(dl) && !lay) logf("depth layer: the runtime does not offer XR_KHR_composition_layer_depth -> off");
        for (int e = 0; e < 2 && lay; e++) lay = makeDepthChain(depSc[e], texW, texH);
        if (!lay) { killChain(depSc[0]); killChain(depSc[1]); }
        depthUse = lay; depthSame = lay && gvDepthSame(dl); S->hostDepthOk = lay ? 1 : 0;
        logf("depth layer: %s (xr_depth_layer %d, vr_afw %d); depth images for AFW: %s", !lay ? "off" : depthSame ? "enabled when both depths match displayed color (omitted after color-only late warp)" : "ON for AFW frames only (vr_afw implies it; xr_depth_layer=0 keeps it off for same-frame / alternate-eye images)",
             (int)(dl & 1), (int)((dl >> 1) & 1), dk ? "open" : "none"); }
}

// v8: the UI images (own size and generation; the game builds them once it knows its UI texture)
static void openUi() {
    LONG g = S->uiGen; if (texGen <= 0 || g <= 0 || g == uiGenOpen || g == uiGenFailed) return;
    S->uiOk = 0;
    // Wait only for commands that referenced the old HUD, not for the continuously
    // submitting eye queue. The frame loop ignores old HUD slots while this drains.
    if(ownFence && ownFence->GetCompletedValue()<uiRetireFence) return;
    killChain(uiSc); killChain(wrist::sc); killChain(wuiSc);
    uiGenOpen = 0;
    key::srvGen = -1; ++uiTexSerial; hud_menu_mips::detach();
    for (auto &t : uiTex) if (t) { t->Release(); t = nullptr; }
    bool good = true; wchar_t nm[96], sfx[32];
    for (int i = 0; i < GV_UITEX && good; i++) {
        _snwprintf(sfx, 32, L"_u%ld_ui%d", (long)g, i); sfx[31] = 0; gvName(nm, 96, g_pid, sfx); HANDLE h = nullptr;
        HRESULT hr = dev->OpenSharedHandleByName(nm, GENERIC_ALL, &h);
        if (SUCCEEDED(hr) && h) hr = dev->OpenSharedHandle(h, IID_PPV_ARGS(&uiTex[i]));
        if (FAILED(hr) || !uiTex[i]) { logf("open %ls failed 0x%08lx", nm, (unsigned long)hr); good = false; }
        if (h) CloseHandle(h);
    }
    const auto sourceFormat = (DXGI_FORMAT)S->uiFmt;
    std::vector<int64_t> offered;
    if (good) good = ok(xr_swapchain_formats::read([](u32 capacity,u32* count,int64_t* formats) {
        return xrEnumerateSwapchainFormats_(sess,capacity,count,formats);
    },offered),"xrEnumerateSwapchainFormats(HUD)");
    if (good) {
        good=false;
        for(auto target : hud_swapchain::candidates(sourceFormat,offered,eyeSc[0].fmt)) {
            const bool convert=typeless(sourceFormat)!=typeless(target);
            if(convert && !key::init(target)) continue;
            // hud_menu_mips (on unless 0). The recorder and the frame generator read our submitted images in
            // their own code, where a whole-image copy would fail on more than one level: keep one there.
            const u32 levels=obsCapturePresent || render_bridge::requested ? 1 :
                hud_menu_mips::plan(dev,target,S->uiW,S->uiH);
            if(levels>1){
                if(makeChain(uiSc,S->uiW,S->uiH,target,XR_SWAPCHAIN_USAGE_TRANSFER_SRC_BIT|XR_SWAPCHAIN_USAGE_SAMPLED_BIT,levels) &&
                   hud_menu_mips::attach(dev,uiSc.img,uiSc.n,uiSc.w,uiSc.h,levels,uiSc.fmt)){
                    good=true;break;
                }
                hud_menu_mips::reject("the headset runtime gave no usable multi-level image");
                killChain(uiSc);
            }
            if(makeChain(uiSc,S->uiW,S->uiH,target,XR_SWAPCHAIN_USAGE_TRANSFER_SRC_BIT)){
                good=true;break;
            }
            killChain(uiSc);
        }
    }
    if (!good) { logf("UI layer generation %ld unusable -> the game keeps the UI in the 3D image", g); for (auto &t : uiTex) if (t) { t->Release(); t = nullptr; } uiSc = Chain{}; uiGenFailed = g; return; }
    uiGenOpen = g; S->uiOk = 1; logf("UI layer: opened UI images gen %ld: %ux%u game format %u, headset format %d", g, S->uiW, S->uiH, S->uiFmt, (int)uiSc.fmt);
    if (wrist::on && !makeChain(wrist::sc, S->uiW, S->uiH, uiSc.fmt)) { logf("wrist HUD: no swapchain -> off"); killChain(wrist::sc); }
    if (!makeChain(wuiSc, S->uiW, S->uiH, uiSc.fmt)) { logf("world-space UI: no swapchain -> off"); killChain(wuiSc); }
}

// Acquire + wait. XR_TIMEOUT_EXPIRED is a success code, so loop on it; an image that was acquired but could
// not be waited must not be released (spec) -> the chain is marked broken (review #2).
// The depth cache requires uninterrupted successful swapchain use.
// A later successful wait does not hide a previous timeout this frame.
static thread_local bool cleanImageCalls=true;
static bool acquire(Chain &c, u32 &idx) {
    if (!c.sc || c.broken) return false;
    XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    const auto acquired=xrAcquireSwapchainImage_(c.sc,&ai,&idx);
    if(acquired!=XR_SUCCESS)cleanImageCalls=false;
    if(!ok(acquired,"xrAcquireSwapchainImage"))return false;
    XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO}; wi.timeout = 100000000;
    for (int i = 0; i < 20; i++) {
        XrResult r = xrWaitSwapchainImage_(c.sc, &wi);
        if (r == XR_SUCCESS) return true;
        cleanImageCalls=false;
        if (r != XR_TIMEOUT_EXPIRED) { ok(r, "xrWaitSwapchainImage"); break; }
    }
    logf("swapchain image wait failed -> chain disabled"); c.broken = true; return false;
}
static bool release(Chain &c) { XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO}; const auto released=xrReleaseSwapchainImage_(c.sc,&ri);
    if(released!=XR_SUCCESS)cleanImageCalls=false;
    if(!ok(released,"xrReleaseSwapchainImage"))return false; c.everReleased = true; return true; }

// A placeholder chain so a projection layer can be submitted before the game publishes images.
static Chain blank[2];

// Audit 22 Nov 2026 (owner: "make VRCapture a separate thing"). OFXR's flight log of the 14:53 run: its call into the next layer's
// xrEndFrame froze 20 - 100 ms 82 times in 76 s, the largest on an exact 10 s clock, in the menu as often as in play. The VRCapture
// recorder is an implicit layer below OFXR in every session, recording or not. vrcapture_layer (gotvr.ini, read only, default 0):
// 0 = the recorder's layer is kept out of THIS host process - its own "disable_environment" variable, read from its manifest, is set
// for this process only (no registry, file or recorder setting is changed); 1 = left in, for recording.
static bool manifestValue(const char *text, const char *lower, const char *key, char *out, size_t cap) {
    char k[64]; snprintf(k, sizeof k, "\"%s\"", key); const char *p = strstr(lower, k); if (!p) return false;
    p = strchr(p + strlen(k), ':'); if (!p) return false; p = strchr(p, '"'); if (!p) return false;
    const char *e = strchr(p + 1, '"'); if (!e || (size_t)(e - p - 1) >= cap) return false;
    const size_t at = (size_t)(p + 1 - lower), n = (size_t)(e - p - 1); memcpy(out, text + at, n); out[n] = 0; return n > 0;
}
static void recorderLayer() {
    wchar_t ini[MAX_PATH]; swprintf(ini, MAX_PATH, L"%ls\\gotvr.ini", g_dir);
    if (GetPrivateProfileIntW(L"gotvr", L"vrcapture_layer", 0, ini) != 0) { logf("VRCapture layer: left in this session (vrcapture_layer=1, for recording)"); return; }
    int seen = 0, off = 0; HKEY roots[] = {HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER};
    for (HKEY root : roots) {
        HKEY h; if (RegOpenKeyExW(root, L"SOFTWARE\\Khronos\\OpenXR\\1\\ApiLayers\\Implicit", 0, KEY_READ | KEY_WOW64_64KEY, &h) != ERROR_SUCCESS) continue;
        for (DWORD i = 0;; i++) {
            wchar_t name[512]; DWORD nl = 512, type, val = 0, vl = 4;
            if (RegEnumValueW(h, i, name, &nl, nullptr, &type, (BYTE *)&val, &vl) != ERROR_SUCCESS) break;
            if (val != 0) continue;
            HANDLE f = CreateFileW(name, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr); if (f == INVALID_HANDLE_VALUE) continue;
            static char text[16384], lower[16384]; DWORD got = 0; const BOOL rd = ReadFile(f, text, sizeof text - 1, &got, nullptr); CloseHandle(f); if (!rd || !got) continue;
            text[got] = 0; for (DWORD c = 0; c <= got; c++) lower[c] = (char)tolower((unsigned char)text[c]);
            char layer[128], env[128];
            if (!manifestValue(text, lower, "name", layer, sizeof layer)) continue;
            char layerLower[128]; { size_t c = 0; for (; layer[c]; c++) layerLower[c] = (char)tolower((unsigned char)layer[c]); layerLower[c] = 0; }
            if (!strstr(layerLower, "vrcapture")) continue;
            seen++;
            if (!manifestValue(text, lower, "disable_environment", env, sizeof env)) { logf("VRCapture layer: %s has no disable_environment in %ls - it stays in this session", layer, name); continue; }
            if (SetEnvironmentVariableA(env, "1")) { off++; logf("VRCapture layer: %s kept out of this session (%s set for this process only; vrcapture_layer=1 in gotvr.ini leaves it in for recording)", layer, env); }
            else logf("VRCapture layer: could not set %s (error %lu) - %s stays in this session", env, GetLastError(), layer);
        }
        RegCloseKey(h);
    }
    if (!seen) logf("VRCapture layer: no enabled implicit layer with that name is registered - nothing to keep out");
}

// An enabled manifest does not mean that OpenXR loaded this layer for the
// process that actually submits frames. Check once, after instance creation.
static int obsListed=-1;
// OBS Mirror v0.3.0-beta.15, shared/obs_mirror_ipc.h, frozen 64-byte
// prefix. The consumer increments the second uint32 even when the layer
// has no projection to show. A loaded DLL or saved preference is not a
// recording. Only observe the counter, never open the texture handles.
struct ObsConsumer {
    u32 frame=0;
    u64 changed=0,sampled=0;
    bool known=false;
    bool reading(u64 now,bool available,u32 value) {
        if(!available){*this={};return false;}
        if(!known || now<sampled || now-sampled>500){
            known=true;frame=value;changed=0;
        }else if(frame!=value){
            frame=value;changed=now;
        }
        sampled=now;
        return changed && now-changed<=250;
    }
};
struct ObsCounter {
    const volatile LONG *words=nullptr;
    u64 nextTry=0;
    ObsConsumer consumer{};
    void close(){
        if(words)UnmapViewOfFile(const_cast<const LONG*>(words));
        words=nullptr;consumer={};nextTry=0;
    }
    bool active(u64 now){
        if(!words && now>=nextTry){
            nextTry=now+500;
            HANDLE file=OpenFileMappingW(FILE_MAP_READ,FALSE,L"OpenXROBSMirrorSurface");
            if(file){
                words=static_cast<const volatile LONG*>(MapViewOfFile(file,FILE_MAP_READ,0,0,64));
                CloseHandle(file);
            }
        }
        // Naturally aligned read on Windows x64. The producer owns the counter.
        return consumer.reading(now,words!=nullptr,words?u32(words[1]):0u);
    }
};
static ObsCounter obsCounter;
// The plugin polls this option every 250 ms. Keep it read-only.
static bool obsNeedsPicture(u64 now){
    if(!obsCapturePresent)return false;
    if(!obsReadAt || now<obsReadAt || now-obsReadAt>=250){
        DWORD show=1,len=sizeof(show);
        const LONG status=RegGetValueW(HKEY_CURRENT_USER,L"Software\\OpenXR-OBSMirror",L"MirrorQuadLayers",
                                       RRF_RT_REG_DWORD,nullptr,&show,&len);
        const bool hidden=status==ERROR_SUCCESS && !show;
        if(!obsReadAt || obsHidden!=hidden)
            logf("OBS Mirror: UI layers %s",hidden?"hidden, waiting for a live source":"shown, normal theatre quad");
        obsHidden=hidden;obsReadAt=now;
    }
    return obsHidden && obsCounter.active(now);
}

// Read the recording options once when OBS latches them. The layer can be
// listed without being loaded. A list entry alone never changes a projection.
static void obsLensViews(XrView* views) {
    if(!obsView.eligible())return;
    const auto before=views[0].fov;
    const auto route=obs_view_guard::apply(obsView,views);
    const unsigned bit=1u<<unsigned(route);
    if(!(obsViewLogMask.load(std::memory_order_relaxed)&bit) &&
       !(obsViewLogMask.fetch_or(bit,std::memory_order_relaxed)&bit)){
        constexpr float deg=57.2957795f;
        const auto& after=views[0].fov;
        logf("OBS Mirror: %s, left raw %.2f/%.2f/%.2f/%.2f -> lens %.2f/%.2f/%.2f/%.2f deg (before game margin)",
            route==obs_view_guard::Result::AllEdges?"matched bilateral overscan, restored both eyes":
            route==obs_view_guard::Result::InnerEdges?"matched inward overscan, restored both eyes":
            "no verified expansion, retaining both reported views",
            -before.angleLeft*deg,before.angleRight*deg,before.angleUp*deg,-before.angleDown*deg,
            -after.angleLeft*deg,after.angleRight*deg,after.angleUp*deg,-after.angleDown*deg);
    }
}
static void noteObsMirror(const char* appName){
    const DWORD pid=GetCurrentProcessId();
    HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);
    const char* loaded="unknown";
    if(snap!=INVALID_HANDLE_VALUE){
        MODULEENTRY32W entry{};entry.dwSize=sizeof(entry);
        if(Module32FirstW(snap,&entry)){
            do{
                std::wstring name=entry.szModule;
                for(auto& c:name)c=(wchar_t)towlower(c);
                if(name.find(L"obsmirror")!=std::wstring::npos || name.find(L"obs_mirror")!=std::wstring::npos){
                    loaded="yes";break;
                }
            }while(Module32NextW(snap,&entry));
            if(loaded[0]=='u'&&GetLastError()==ERROR_NO_MORE_FILES)loaded="no";
        }
        CloseHandle(snap);
    }
    obsCapturePresent=loaded[0]=='y'||(loaded[0]=='u'&&obsListed==1);
    obsView.loaded=loaded[0]=='y';
    obsViewLogMask=0;
    if(obsView.loaded){
        const auto setting=[](const wchar_t* name,DWORD fallback){
            DWORD value=0,len=sizeof(value);
            return RegGetValueW(HKEY_CURRENT_USER,L"Software\\OpenXR-OBSMirror",name,
                RRF_RT_REG_DWORD,nullptr,&value,&len)==ERROR_SUCCESS ? value : fallback;
        };
        obsView.enabled=setting(L"RecordingOverscan",0)!=0;
        obsView.width=setting(L"OverscanHorizontalPercent",115);
        obsView.height=setting(L"OverscanVerticalPercent",108);
        logf("OBS Mirror: recording overscan %d, requested %u%% x %u%%, obs_keep_recording_overscan %d (read only)",
            int(obsView.enabled),obsView.width,obsView.height,int(obsView.keepWide));
    }
    obsReadAt=0;
    obsNeedsPicture(GetTickCount64());
    logf("OBS Mirror: OpenXR app=%s host PID=%lu layer listed=%s module loaded=%s (OBS source connection is separate)",
        appName,(unsigned long)pid,obsListed<0?"unknown":obsListed?"yes":"no",loaded);
}
static void layerCensus() {
    obsListed=0;
    unsigned count=0;
    const auto layer = ofxr_startup::census(xrEnumerateApiLayerProperties_,[&](const XrApiLayerProperties &p,u32 n){
        if (!count++) logf("OpenXR API layers available: %u",n);
        logf("   layer %s (%s)",p.layerName,p.description);
        if(!_stricmp(p.layerName,"XR_APILAYER_NOVENDOR_OBSMirror"))obsListed=1;
    });
    if(!count)logf("OpenXR API layers available: %s",layer==ofxr_startup::Status::unknown?"unknown":"0");
    if(render_bridge::requested && layer==ofxr_startup::Status::absent)
        render_bridge::withoutLayer("OpenXR cannot see the private OFXR layer. Check the installation and restart Steam without administrator privileges");
    const wchar_t *keys[] = {L"SOFTWARE\\Khronos\\OpenXR\\1\\ApiLayers\\Implicit"};
    HKEY roots[] = {HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER};
    for (HKEY root : roots) for (auto k : keys) {
        HKEY h; if (RegOpenKeyExW(root, k, 0, KEY_READ | KEY_WOW64_64KEY, &h) != ERROR_SUCCESS) continue;
        for (DWORD i = 0;; i++) {
            wchar_t name[512]; DWORD nl = 512, type, val = 0, vl = 4;
            if (RegEnumValueW(h, i, name, &nl, nullptr, &type, (BYTE *)&val, &vl) != ERROR_SUCCESS) break;
            logf("   implicit layer manifest (%s) %ls -> %s", root == HKEY_LOCAL_MACHINE ? "HKLM" : "HKCU", name, val == 0 ? "ENABLED" : "disabled");
        }
        RegCloseKey(h);
    }
}

// 0.16.5: xr_runtime_json in gotvr.ini picks the OpenXR runtime for THIS host process only (XR_RUNTIME_JSON, read by the
// Khronos loader when xrCreateInstance runs). Empty or missing (the default, never written) = the system's runtime
// (Virtual Desktop) exactly as before. Used for the OpenXR Simulator (desktop window, no headset): a path relative to the
// GoTVR folder, e.g. simulator\openxr_simulator.json. The simulator's exchange folder (screenshots, pose commands, its log)
// is put beside that manifest as <manifest folder>\data unless SIMXR_DATA_DIR is already set. A path that does not exist is
// logged and ignored (system runtime).
static float g_afwHistBlend = 0.0f;   // 0.18.5 afw_history_blend (xrafw.h resolve); 0.18.8 default 0
static float g_afwEdge = 0.0f;   // 0.18.7 afw_edge_dilate (xrafw.h splat; afwmath edgeDepth): 0 = off (0.18.8: off by default - it drew a dark rim round the hands, owner u1030b)
static double lateMoveMm = 0, lateMoveDeg = 0, lateMoveMmMax = 0, lateMoveDegMax = 0; static u64 lateMoveN = 0;
// 0.18.72 owner A (2026-11-06 08:16, "the image jumps every few frames in BOTH eyes as if a present went out from a different angle"): every present
// accounted per eye by its path, and whether the pose it was DECLARED with is the pose its content was made for (guide 4.2 "xr: exact-eye-pose"):
// a plain copy of a game image is that image's own published pose (imgPose); a warp is its destination. A copy of a REPEATED image declared with
// shown[]'s pose (last present's warp destination) is a miss - the compositor reprojects a raw image from a pose it was not rendered at.
// afw_copy_own_pose 1 (default) declares a copy with its own image's pose and frustum; 0 = before 0.18.72 (research, hostlive)
static int g_afwCopyOwn = 1; static int presDumpSeen = 0; static bool presDumpReq = false;
namespace pres {
enum { LateOk, LateFail, WarpFresh, WarpLate, WarpFail, NativeCopy, NoAfw, PairWarp, PairCopy, kPaths };
static const char *kName[kPaths] = {"late-warped", "late warp FAILED -> copy", "built at the fresh generation's pose", "built at the display pose (late)", "build FAILED -> copy", "native copy", "no AFW this present -> copy", "pair late-warped", "pair copy"};
static u64 n[2][kPaths], exact, late, miss, missBy[kPaths], refuse[5], fovMiss; static double missDeg, missMm, missDegMax, missMmMax, lateDeg, lateMm, lateDegMax, lateMmMax;
struct Rec { u64 frame, fa, fb; u32 imgFrame; uint8_t eye, path, afwA, ok; float decl[7], content[7], fresh[7]; };
static Rec pring[256]; static u32 head = 0; static u64 presFrame = 0, wouldMiss = 0;   /* wouldMiss: copies that 0.18.71 would have declared with another pose */
static void delta(const GvPose &a, const GvPose &b, double &deg, double &mm) { const double dx = a.p[0] - b.p[0], dy = a.p[1] - b.p[1], dz = a.p[2] - b.p[2]; mm = 1000.0 * sqrt(dx * dx + dy * dy + dz * dz);
    /* 0.18.73: the angle from the chord |a - b| (4 asin(|a-b| / 2)) - acos of a float dot product reads 0.03 deg for two identical quaternions */
    const double sg = ((double)a.q[0] * b.q[0] + (double)a.q[1] * b.q[1] + (double)a.q[2] * b.q[2] + (double)a.q[3] * b.q[3]) < 0.0 ? -1.0 : 1.0; double c2 = 0.0; for (int i = 0; i < 4; i++) { const double d = (double)a.q[i] - sg * b.q[i]; c2 += d * d; }
    const double h = 0.5 * sqrt(c2); deg = 4.0 * asin(h > 1.0 ? 1.0 : h) * 57.29578; }
static void put(float *o, const GvPose &p) { memcpy(o, p.q, 16); memcpy(o + 4, p.p, 12); }
// one present of eye e: decl = what goes to the runtime, content = what the image shows, fresh = the fresh generation's pose for this eye (guide 4.2)
static void note(int e, int path, int afwA, const GvPose &decl, const float *declFov, const GvPose &content, const float *contentFov, const GvPose &fresh, u64 fa, u64 fb, u32 imgFrame) {
    n[e][path]++; double dg, mm; delta(decl, content, dg, mm); const bool fm = memcmp(declFov, contentFov, 16) != 0; if (fm) fovMiss++;
    const bool ok = dg < 0.01 && mm < 0.1 && !fm;
    if (!ok) { miss++; missBy[path]++; missDeg += dg; missMm += mm; if (dg > missDegMax) missDegMax = dg; if (mm > missMmMax) missMmMax = mm; }
    else { double fd, fmm; delta(content, fresh, fd, fmm); if (fd < 0.01 && fmm < 0.1) exact++; else { late++; lateDeg += fd; lateMm += fmm; if (fd > lateDegMax) lateDegMax = fd; if (fmm > lateMmMax) lateMmMax = fmm; } }
    Rec &r = pring[head++ & 255u]; r.frame = presFrame; r.fa = fa; r.fb = fb; r.imgFrame = imgFrame; r.eye = (uint8_t)e; r.path = (uint8_t)path; r.afwA = (uint8_t)(afwA + 1); r.ok = ok; put(r.decl, decl); put(r.content, content); put(r.fresh, fresh); }
}

static u64 nHeroLayer = 0, nHeroMiss = 0;   // 0.18.43 nh: warps with the game's native hero layer / an image whose hero layer was not found   // 0.18.12 the late warp's move per 10 s
static int g_afwAttach = 1;   // 0.18.12 afw_trans_attach (docs/AFW_REVIEW_0_22_72.md 3, B-lite): a transparent riding a near thing (the burning blade) moves with it, from the other eye's image; 0 = all transparents from this eye's own last render
static int g_afwTrans = 1;   // 0.18.11 afw_trans_cover (docs/AFW_TRANSPARENCY_PLAN.md 3): where pass 56 drew (the game's cover in the depth's low bits) this eye's own last render, turned by rotation only; 0 = off
static int g_afwFill = 4;   // 0.18.22 afw_splat_fill: each texel of the source covers its quad on the same surface, at most this many pixels a side (0 = the 1 x 1 splat)
static int g_afwSpeck = 7;   // 0.18.14 afw_speck_isolation (xrafw.h resolve; afwmath crack8): 5 = the 0.18.6 rule, 7 / 8 = the rubric's isolated specks only
static float g_afwReject = 1.15f;   // 0.18.8 afw_edge_reject (xrafw.h resolve; afwmath fringe): 0 = off
// 0.18.21 (owner, headset with 0.18.20: "AFW looks awful. When I move my head there is a ton of smearing, and my hands are sort of weirdly transparent with
// all these black lines and ghosting"): until 0.18.20 the other eye's warp ran with the late warp's constants (the shared block), so in the owner's
// headset it never used its own rules - the transparency composite (afw_trans_cover: smoke, mist, sparks and whatever the cover marks taken from this
// eye's own last image turned by rotation only - it lags behind a head turn and shows the hands' older place through them) and the silhouette fringe
// rejection (afw_edge_reject: dark lines along the hands' edges where neither image had a sample). Those were tuned on the simulator only. afw_plain 1
// (default): the other eye's warp uses the rules the late warp uses - what he saw before, now with the right pose; 0 = the full set
static int g_afwTransSrc = 2; static float g_afwTransMin = 8.0f / 15.0f, g_afwTransMargin = 1.6f, g_afwTransLift = 0.12f, g_afwTransRing = 10.0f;   // 0.18.26 afw_trans_src (0 = this eye's older image as 0.18.24, 1 = A rotated only, 2 = A through the nearest surface round it), the gate (afwmath transGate)
static int g_afwFixedEye = 0;   // 0.18.26 afw_fixed_eye (the game reads the same key): 1 = the left eye rendered every tick, the right always warped
// AFW late pick (afw_late_pick_us, default 3000; 0 = off). The pick takes only eye images the GPU has finished at that instant, right after
// xrWaitFrame. An image finishing a little later was replaced by the next one before it was ever shown, and the other eye warped an old image
// for a frame (AFW/10s: "missed headset frames" = "the same eye twice in a row", on a GPU half idle). When the next image is DUE - its pose
// ticket as old as the last image's was when it was taken - and not finished, wait for it up to the budget: on its fence once the game has
// presented it, else in 250 us steps. Never for an image not yet due: that would take every image a frame younger, and the game's time from
// pose to pick would shrink by a whole frame (a first try waited for any new image: 7.2 missed frames a second instead of 3.6). The game's
// pose is already published, so only this frame's submit moves; an on-time frame never waits.
// Adapted from phoennx's PR #3. This is an advisory CPU wait only. The normal
// picker still has to validate the slot and borrow the actual GPU resource.
static u32 g_afwLatePickUs = 3000;
namespace latepick {
using namespace afw_late_pick;
static History history;
static TimerWake wake;
static u64 waits, adopted, waitUs, maxUs, onFence, overBudget, maxOverUs, futureSkipped;
static u64 tailWallUs;
static u32 waitForDue(Context context,u64 start,u32 limit,XrTime display,XrDuration period) {
    const u64 now=hostCpuUs(),deadline=start+limit;
    const u32 current=(u32)S->poseFrame;
    const u32 due=history.due(context,current,now);
    if (!due || now>=deadline) return 0;
    if(S->poseLeadCfgMs<0 && afw_pacing::futureWait(afwTicketPairs,context,due,current,display,period)){
        ++futureSkipped;
        return 0;
    }
    static const HANDLE timer=CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS);
    static const HANDLE ev=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    if (!timer || !ev) return 0;
    static u64 last=0;
    if (!last) last=now;
    if (now-last>=10000000) {
        if (waits) logf("AFW LATE PICK/10s: %llu waits, %llu due or newer images adopted, mean wait %.2f ms, max %.2f ms, cap %u us | %llu waited on a fence, %llu poll only, %llu exceeded budget by >250 us (max overrun %llu us), %llu future-ticket waits bypassed, final checks %.1f us wall per wait",
            (unsigned long long)waits,(unsigned long long)adopted,waitUs/1000.0/waits,maxUs/1000.0,g_afwLatePickUs,
            onFence,waits-onFence,overBudget,maxOverUs,futureSkipped,double(tailWallUs)/waits);
        last=now; waits=adopted=waitUs=maxUs=onFence=overBudget=maxOverUs=futureSkipped=tailWallUs=0;
    }
    const bool adaptive=!context.fixedEye && S->poseLeadCfgMs<0 && deadline-now>=1200;
    const u32 reserve=adaptive ? wake.reserve(context,period,deadline-now) : 0;
    u64 first=0,armed=0,tailStart=0;
    for (;;) {
        if (!S->afwOn || (u32)S->texGen!=context.generation || (u32)S->renderEpoch!=context.epoch ||
            (u32)S->hostRecenterSeq!=context.origin || S->content[2] ||
            ((S->afwDebug&16)!=0)!=context.fixedEye) break;
        const u64 done=gameFence->GetCompletedValue();
        if (done==UINT64_MAX) break;
        Scan scan;bool leftWorld=false;
        for (int e=0;e<(context.fixedEye?1:2);++e) for (int b=0;b<3;++b) {
            auto &slot=S->slot[e][b];
            Context candidate{}; u32 ix=GV_TEXCOUNT,ticket=0,flags=0; u64 f=0; bool valid=false;
            if (!gvRead(&slot.seq,[&] {
                candidate={slot.gen,S->slotEpoch[e][b],S->slotLocalOrigin[e][b],context.fixedEye};
                ix=slot.tex; ticket=slot.ticket; f=slot.fence;flags=slot.flags;
                valid=!(flags&(GV_SLOT_FLAT|GV_SLOT_THEATER)) && slot.dW && slot.dH && slot.dFrame==slot.frame;
            })) continue;
            if (ix>=GV_TEXCOUNT || !tex[ix]) continue;
            if (history.leftWorld(candidate,f,done,flags&GV_SLOT_FLAT,flags&GV_SLOT_THEATER)) leftWorld=true;
            scan.consider(context,candidate,due,ticket,f,done,valid && dtex[ix]);
        }
        const u64 t=hostCpuUs();
        if (leftWorld || scan.ready || t>=deadline) break;
        const u32 step=alarmDelay(u32(deadline-t),reserve,scan.pending!=0);
        if (!step) {
            // A timer can fire early or well after its requested time. In
            // the short remainder, let the producer run and check for its
            // signal without another timer or a tight fence/metadata loop.
            if (!first) first=t;
            if (!tailStart) tailStart=t;
            const u64 check=deadline-t>16 ? t+16 : deadline;
            SwitchToThread();
            do { YieldProcessor(); } while (hostCpuUs()<check);
            continue;
        }
        LARGE_INTEGER delay; delay.QuadPart=-10*(LONGLONG)step;
        if (!SetWaitableTimer(timer,&delay,0,nullptr,nullptr,FALSE)) break;
        if (scan.pending && armed!=scan.pending) {
            if (FAILED(gameFence->SetEventOnCompletion(scan.pending,ev))) break;
            armed=scan.pending;
        }
        if (!first) first=t;
        const HANDLE hs[]={timer,ev};
        const DWORD result=WaitForMultipleObjects(scan.pending?2:1,hs,FALSE,(DWORD)((step+999)/1000));
        const u64 woke=hostCpuUs();
        if (result==WAIT_OBJECT_0 && adaptive) wake.note(t+step,woke);
        if (result==WAIT_FAILED || woke>=deadline) break;
        // A signal from an earlier registration or an early millisecond
        // timeout can only trigger a fresh scan within the same QPC budget.
    }
    if (!first) return 0;
    const u64 finish=hostCpuUs(),waited=finish-first;
    const u64 over=finish>deadline ? finish-deadline : 0;
    if (tailStart) tailWallUs+=finish-tailStart;
    if (armed) ++onFence;
    if (over>250) ++overBudget;
    if (over>maxOverUs) maxOverUs=over;
    ++waits; waitUs+=waited; if (waited>maxUs) maxUs=waited;
    return due;
}
}
static int g_afwPlainFringe = 0;   // 0.18.25 afw_plain_fringe (xrafw.h resolve, afwmath fringePickNear): the other eye's plain warp - a silhouette's fringe texel shows the surface its destination point is on (no outline left one parallax step behind); 0 = 0.18.24
static int g_afwPlain = 1; static int g_afwPlainTrans = 1; static float g_afwPlainEdge = 1.2f;   // 0.18.23 afw_plain_edge_dilate: the other eye's plain warp moves a silhouette texel with the near thing beside it (no detached second outline)
static int g_srcOwn1 = 0;   /* 0.18.59 audit 2226 FIX 1: afw_src_own_record - resolve 1 also warps every source from the image's own record (pose / frame tag / flags) instead of the shown[] copy; default 0 (resolve 3 always does) */
#include "afw_live_policy.h"
static afw_live::Policy g_r3Policy;
static bool g_afwDepthPhase = true, g_afwImageSpace = true, g_afwMatchGrid = true;
#include "afw_preset.h"
static afw_preset::Choice g_afwPreset = afw_preset::Choice::Quality;
static bool g_afwMirrorNativeOnly = false;
static u32 afwMatchedGrids=0;
static u32 afwImageSpaceCount=0,afwImageSpaceReuse=0;
static u32 afwPhaseRead[3]{}; static float afwPhaseMax=0.0f;
static int g_afwRebaseH = 1; static int g_afwGrips = 1; static int g_hostLive = 0; static int g_afwR3Grid = 3;   /* 0.18.69 R3-8 step 4 afw_r3_grid: resolve 3's seed grid in px (2 = the guide's, 4); 0.18.70 default 4 (afwcap_40-44 worst +1.32 %, GPU 7.3 -> 5.4-5.5 ms, ticks +4 %) */ static float g_afwR3Early = 0.5f;   /* 0.18.67 R3-8 afw_r3_early_px: resolve 3's refinement stops within this many px (0 = the guide's 3 steps); 0.18.68 default 0.5 (afwcap_40-44 within 0.26 %, maps per pixel 7.9 -> 4.6, GPU -0.2..-0.3 ms) */ static float g_dispHzLog = 0.0f;   /* 0.18.66 the runtime's display rate at session start (FB ext; 0 = not reported) */ static int g_afwR3Bench = 0;   /* 0.18.65 afw_r3_bench (research, default 0): resolve 3's passes 16 x back to back once per 10 s */   /* 0.18.65 afw_live_keys (research, default 0) */   /* 0.18.61 afw_r3_grips (default 1, read only, not written): resolve 3 rule 2's rigid move by the grips (guide 4.7); 0 = edge band only as 0.18.60 */   /* 0.18.53 afw_anchor_rebase as the DLL reads it at start: resolve 3 needs it (the held world moves by the poses only - audit 1705 FIX 3) */ static int g_afwResolve = 3;   /* 0.18.49 N-AFW-2 afw_resolve: 1 = today's resolve, 2 = the gather resolve (xrafw.h ps2; afwref.h warpG) - research; 3 = resolve 3, THE AFW warp and the default since 0.18.64 (owner's order) */ static int g_afwNativeHands = 0;   /* 0.18.64 default 0 like the DLL (owner's order); 0.18.48: 1 */ static int g_afwHoleStill = 0; static float g_afwHandsOwnM = 0.0f;   /* 0.18.46: both OFF by default again (owner's headset: smudging and blocks round the hands with them) */   /* 0.18.45 afw_hands_own_m (0 = off) */   /* 0.18.45 afw_hole_own_still: a hole / the screen edge filled from this eye's own last image where it sees something nearer that is still (its motion vector), not the stretch / the blocky pyramid */ static float g_afwHeroTol = 0.05f; static int g_afwHeroSearch = 3;   /* 0.18.43 afw_native_hands (the game's hero layer used), afw_native_hands_tol (the colour's depth tolerance), afw_native_hands_search (texels) */
static float g_afwFringeNearM = 2.0f;   /* 0.18.42 afw_fringe_near_m: the fill fringe test only beside something within this (the hands, held things; 0 = anything nearer) - beside foliage it cost 3-8 % */ static int g_afwTSubTex = 1;   /* 0.18.42 afw_mv_subtexel: the temporal source sampled at the pixel's own spot minus its texel's displacement (sub-texel; rejected on the torn captures, -32 % all / -60 % hands on the clean ones) */ static int g_afwFringeFill = 1;   /* 0.18.42 afw_fringe_fill: the fringe test on the fill sources (this eye's own image, its hole fill, the temporal hole fill) - no anti-aliased silhouette texel of the older image (an old hand's outline) is ever used to fill */ static int g_afwTStaticOnly = 1; static float g_afwTStaticPx = 1.0f;   /* 0.18.41 afw_mv_far_static_only / afw_mv_static_px: beyond the hands the older image replaces the other eye's only where its texel moved less than this */ static float g_afwTMovePx = 2.5f;   /* 0.18.41 afw_mv_move_px: a texel of the temporal source moves by its vector from 0.25 px (was afw_mv_ignore_px 2.5: texels moving 1-2 px landed 1-2 px off) */ static int g_afwTSkipMoving = 1;   /* 0.18.41 afw_mv_skip_moving: what the game marks moving (depth bit 4) is kept out of the temporal source (PureDark: moving pixels kept out of the history splat) */ static int g_afwTransOcc = 1;   /* 0.18.41 afw_trans_occlusion: the composite never takes the other eye's colour where it sees an occluder in front of the point, nor a surface within afw_mv_object_range_m */ static int g_afwTransComp = 1;   /* 0.18.41 afw_trans_composite (default 0): the transparent composite (afw_trans_src) - in fog it marks everything transparent and pulled hands / sleeves out beside them as white ghost edges (clean walking capture afwcap_8: off is better; PureDark / ET have no such rule) */ static int g_afwTransGateOwn = 1;   /* 0.18.38 afw_trans_gate_own: the transparent composite's brightness test on what it brings in (A at the nearest surface round the pixel) - not the brighter of that and the plain warp: fog beside a dark trunk passed, the trunk pulled into the fog as dark stripes (afwscore AFW_TRFIX 1, the owner's captures) */ static int g_afwOwnStatic = 1;   /* 0.18.37 afw_own_static */ static int g_afwEdgeAA = 1;   /* 0.18.37 afw_edge_aa */ static int g_afwHolePyr = 0;   /* 0.18.36 afw_hole_pyramid: AFW holes from a background-only pyramid (xrafw.h afwpy) */ static float g_afwTOtherH = 1000.0f, g_afwTSplatH = 1000.0f, g_afwTFarRatioH = 0.0f;   /* 0.18.41: 0.18.39 / 0.18.40 kept, but beyond the hands only for STILL texels (afw_mv_far_static_only): the clean walking capture afwcap_8 had all +26 %, edge +47 % - the older image doubled what moves */   /* 0.18.40 afw_mv_far_depth_ratio (0 = any): beyond afw_mv_object_range_m the motion-vector source wins over the other eye's warp even where that is nearer (its silhouettes landed beside the trunks: the owner's captures all -5..-14 %, near unchanged) */   /* 0.18.39 afw_mv_other_range_m / afw_mv_splat_range_m: the motion-vector source replaces the other eye's warp everywhere it lands (the owner's captures: all -6..-7 %), this eye's own static image only within afw_mv_object_range_m */ static int g_afwTemporalH = 0; static float g_afwTNearH = 1.0f, g_afwTIgnH = 2.5f; static int g_afwTAb = 0;   /* 0.18.34 research afw_temporal_ab: the temporal source on / off in turn per 10 s window (one session's A/B of its GPU cost) */   // 0.18.32 W2 afw_temporal / afw_mv_object_range_m / afw_mv_ignore_px (xrafw.h)
static int g_layerLog = 0;   // 0.18.31 A5 (on: its gate passed) xr_layer_order_log: the submitted layer order logged once per change (P projection, Q quad, C cylinder, ? other)
// Explicit layer diagnostics only. Dynamic world UI can change layer count every
// frame; coalesce those changes instead of flushing a log on the XR critical path.
static void noteLayerOrder(const XrCompositionLayerBaseHeader*const* layers,u32 nLayers,bool theatre,u32 uiFlags){
    if(!g_layerLog)return;
    static char lastSig[32]="";static u64 changed=0,lastLog=0,latestHash=0;static bool pending=false,haveLog=false;
    char sig[32];const u32 n=nLayers<30?nLayers:30;
    for(u32 i=0;i<n;++i){const auto t=layers[i]->type;sig[i]=t==XR_TYPE_COMPOSITION_LAYER_PROJECTION?'P':t==XR_TYPE_COMPOSITION_LAYER_QUAD?'Q':t==XR_TYPE_COMPOSITION_LAYER_CYLINDER_KHR?'C':'?';}sig[n]=0;
    if(strcmp(sig,lastSig)){strcpy(lastSig,sig);++changed;pending=true;latestHash=14695981039346656037ull;
        for(u32 i=0;i<n;++i){latestHash^=(unsigned char)sig[i];latestHash*=1099511628211ull;}}
    const u64 now=GetTickCount64();
    if(!pending||(haveLog&&(now<lastLog||now-lastLog<1000)))return;
    const bool pAt0=n&&sig[0]=='P';bool pLater=false;for(u32 i=1;i<n;++i)if(sig[i]=='P')pLater=true;
    logf("LAYERS: %u submitted [%s] - %s%s (coalesced changes %llu, latest hash %016llx)",nLayers,sig,
        pAt0?"the projection layer first":pLater?"WRONG ORDER: a projection layer after another layer":"no projection layer (theatre / placeholder)",
        theatre?" (theatre)":(uiFlags&GV_UI_NOPANEL)?" (NOPANEL)":"",(unsigned long long)changed,(unsigned long long)latestHash);
    changed=0;pending=false;lastLog=now;haveLog=true;
}
// 0.18.33 S6 (docs/STEREO_MASTER_PLAN.md: under AER / same-frame a pair shown for a second headset frame, or after the head moved, is only turned by
// the runtime - rotation-only judder on head translation): pair_late_warp 1 = each eye of the pair reprojected through its own depth to THIS frame's
// display pose (the AFW late warp's "self" path, the other eye's image as its hole filler) when the pair is shown again or the head moved more than
// pair_late_min_mm / pair_late_min_deg since it was rendered. 0 = off (default until its gate)
static int g_symFov = 0;   /* 0.18.34 research xr_symmetric_fov: each eye's frustum made symmetric (the wider half both ways) for the game and the layer - the AER smoke / fog per-eye offset test (a projection-centre mismatch disappears with it) */ static int g_pairAb = 0; static int g_pairBench = 0; static int g_afwTBench = 0;   /* 0.18.35 research afw_temporal_bench: the W2 passes 16 x back to back against the map clear, once per 10 s */   /* 0.18.35 research pair_late_bench: the warp against the plain pass, 16 x back to back each, once per 10 s */   /* 0.18.34 research pair_late_ab: the cheap warp and the same pass without its march in turn per 10 s window */ static int g_pairTestMot = 0;   /* 0.18.34 research pair_late_test_motion: the warp's destination moved 4 mm / 0.23 deg on a slow sine (the simulator's head holds still) - the late warp's GPU time under head motion */ static int g_pairLateFill = 0;   /* 0.18.33 S6 attempt 2: pair_late_fill 0 = no hole filler from the other eye (the warp's cheaper path; a still or slowly moving head has no holes worth it) */ static int g_pairLate = 0; static float g_pairLateMm = 2.0f, g_pairLateDeg = 0.2f; static u64 pairWarps = 0, pairRepeatWarps = 0, pairSmall = 0, pairFail = 0, pairShown = 0; static double pairErrMm = 0, pairErrDeg = 0, pairErrMmMax = 0, pairErrDegMax = 0;
static int g_afwLate = 0;   // 0.18.8 afw_late_warp; 0.18.9 OFF (owner: "totally broke VR - no depth or 3D rendering, the FOV was all weird and it kept glitching")
static int g_menuProjectionNonNative = 0;
static bool g_menuNativeSameFrame = false;
static bool menuBackgroundEnabled(int setting,bool nativeSameFrame,bool afw) {
    // 2 is an explicit opt-out, including native same-frame. Other nonzero
    // legacy values keep their previous enabled behavior.
    return setting!=2 && (setting!=0 || (nativeSameFrame && !afw));
}
static xr_turbo::Pipeline turboPipeline;
static xr_turbo::TimingHealth turboHealth;
static bool turboRequested=false, turboEvenPacing=false;
static void sampleTurboFrame(xr_turbo::Ticket&, XrTime, void*);

// A registered but unused layer should not reserve timing. Only inspect DLLs
// actually loaded by this XR instance. An external Turbo can switch on live.
static const char* loadedPacingLayer() {
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,GetCurrentProcessId());
    if(snapshot==INVALID_HANDLE_VALUE)return "could not check OpenXR layers";
    MODULEENTRY32W entry{}; entry.dwSize=sizeof(entry);
    const char* reason=nullptr;
    if(!Module32FirstW(snapshot,&entry))reason="could not check OpenXR layers";
    else do {
        std::wstring name=entry.szModule;
        for(auto& c:name)c=(wchar_t)towlower(c);
        if(name.find(L"vectorxr")!=std::wstring::npos || name.find(L"pivotxr")!=std::wstring::npos)
            reason="VectorXR layer loaded";
        if(name.find(L"mbucchia_toolkit")!=std::wstring::npos || name.find(L"openxr-toolkit")!=std::wstring::npos)
            reason="OpenXR Toolkit layer loaded";
        if(reason)break;
    } while(Module32NextW(snapshot,&entry));
    if(!reason && GetLastError()!=ERROR_NO_MORE_FILES)reason="incomplete OpenXR layer check";
    CloseHandle(snapshot);
    return reason;
}
static void setupTurbo() {
    if(!turboRequested){logf("XR TURBO: off (xr_turbo=0)");return;}
    const char* reason=turboEvenPacing?"Even pacing selected":loadedPacingLayer();
    if(!reason && !turboPipeline.open(sampleTurboFrame))reason="wait worker unavailable";
    if(reason)logf("XR TURBO: requested, ordinary pacing (%s)",reason);
    else if(render_bridge::cfg.frameGen!=0)logf("XR TURBO: paused while OFXR frame generation is selected");
    else logf("XR TURBO: armed for focused gameplay without frame generation");
}
static void drainTurboFrame() {
    xr_turbo::Ticket next;
    if(!turboPipeline.take(next) || XR_FAILED(next.result))return;
    XrFrameBeginInfo begin{XR_TYPE_FRAME_BEGIN_INFO};
    if(!ok(xrBeginFrame_(sess,&begin),"xrBeginFrame (Turbo drain)"))return;
    if(xr_turbo::badPrediction(next))return; // ending the session discards this unusable begun frame
    XrFrameEndInfo end{XR_TYPE_FRAME_END_INFO};
    end.displayTime=next.state.predictedDisplayTime;
    end.environmentBlendMode=XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    ok(xrEndFrame_(sess,&end),"xrEndFrame (Turbo drain)");
}
static void pickRuntime() {
    wchar_t ini[MAX_PATH]; swprintf(ini, MAX_PATH, L"%ls\\gotvr.ini", g_dir);
    // Read once before the menu can prewarm the PSOs. Changes take effect next launch.
    g_afwPreset = afw_preset::readChoice(ini);
    obsView={};
    obsView.keepWide=GetPrivateProfileIntW(L"gotvr",L"obs_keep_recording_overscan",0,ini)!=0;
    turboRequested=GetPrivateProfileIntW(L"gotvr",L"xr_turbo",0,ini)!=0;
    turboEvenPacing=GetPrivateProfileIntW(L"gotvr",L"xr_even_pacing",0,ini)!=0;
    g_menuProjectionNonNative = (int)GetPrivateProfileIntW(L"gotvr", L"menu_projection_non_native", 2, ini);   // default 2: the owner's setting
    { wchar_t t[32]; GetPrivateProfileStringW(L"gotvr", L"index_grip_force_full", L"0.45", t, 32, ini); const float v = (float)_wtof(t); xin::gripForceFull = std::isfinite(v) && v >= 0.0f && v <= 1.0f ? v : 0.45f; }   // 0.22.250
    g_menuNativeSameFrame = GetPrivateProfileIntW(L"gotvr", L"vr_same_frame", 1, ini) != 0;
    logf("menu background projection: %s (menu_projection_non_native=%d)",
        g_menuProjectionNonNative==2 ? "disabled in all modes" : g_menuProjectionNonNative ? "enabled in all modes" : "native same-frame only",g_menuProjectionNonNative);
    { wchar_t t[32]; if (!GetPrivateProfileStringW(L"gotvr", L"afw_blend_v", L"", t, 32, ini)) { WritePrivateProfileStringW(L"gotvr", L"afw_history_blend", L"0", ini); WritePrivateProfileStringW(L"gotvr", L"afw_blend_v", L"2", ini);
          logf("AFW: afw_history_blend set to 0 once (0.18.8: its depth test passes at any distance, so far things were pulled 40 %% toward this eye's older, misregistered image - the owner's distant wobble; research: elliotttate's dibr_yoro notes)"); }
      GetPrivateProfileStringW(L"gotvr", L"afw_history_blend", L"0", t, 32, ini); const float hb = (float)_wtof(t); g_afwHistBlend = std::isfinite(hb) && hb >= 0.0f && hb <= 1.0f ? hb : 0.0f;
      logf("AFW: history blend %.2f (afw_history_blend: the other eye's picture pulled toward this eye's own last image where it sees the same surface and looks alike)", g_afwHistBlend); }
    { wchar_t t[32]; if (!GetPrivateProfileStringW(L"gotvr", L"afw_edge_v", L"", t, 32, ini)) { WritePrivateProfileStringW(L"gotvr", L"afw_edge_dilate", L"0", ini); WritePrivateProfileStringW(L"gotvr", L"afw_edge_v", L"2", ini); }   // 0.18.8 0.18.7's 1.15 drew a dark rim: off once
      GetPrivateProfileStringW(L"gotvr", L"afw_edge_dilate", L"0", t, 32, ini); const float ed = (float)_wtof(t); g_afwEdge = std::isfinite(ed) && ed >= 0.0f && ed <= 4.0f ? ed : 0.0f;
      if (!GetPrivateProfileStringW(L"gotvr", L"afw_edge_reject", L"", t, 32, ini)) WritePrivateProfileStringW(L"gotvr", L"afw_edge_reject", L"1.15", ini);
      GetPrivateProfileStringW(L"gotvr", L"afw_edge_reject", L"1.15", t, 32, ini); const float er = (float)_wtof(t); g_afwReject = std::isfinite(er) && er >= 0.0f && er <= 4.0f ? er : 1.15f;
      g_afwTrans = GetPrivateProfileIntW(L"gotvr", L"afw_trans_cover", 1, ini) != 0 ? 1 : 0;
      { wchar_t b2[8]; if (!GetPrivateProfileStringW(L"gotvr", L"afw_trans_attach", L"", b2, 8, ini)) WritePrivateProfileStringW(L"gotvr", L"afw_trans_attach", L"1", ini); }
      g_afwAttach = GetPrivateProfileIntW(L"gotvr", L"afw_trans_attach", 1, ini) != 0 ? 1 : 0;
      { wchar_t b2[8]; if (!GetPrivateProfileStringW(L"gotvr", L"afw_speck_isolation", L"", b2, 8, ini)) WritePrivateProfileStringW(L"gotvr", L"afw_speck_isolation", L"7", ini); }   // 0.18.14
      { const int si = GetPrivateProfileIntW(L"gotvr", L"afw_speck_isolation", 7, ini); g_afwSpeck = si == 0 || (si >= 5 && si <= 8) ? si : 7; }   /* 0.18.26 0 = off */
      { const int fi = GetPrivateProfileIntW(L"gotvr", L"afw_splat_fill", 4, ini); g_afwFill = fi >= 0 && fi <= 8 ? fi : 4;
        logf("AFW: surface fill %d (afw_splat_fill: each texel of the image the other eye is built from covers the pixels between it and its neighbours on the same surface, up to %d a side - no rows of background through a near hand; 0 = one pixel per texel, before 0.18.22)", g_afwFill, g_afwFill); }
      logf("AFW: speck rule %d (afw_speck_isolation: a covered texel well behind its neighbours takes the nearest of them when %s; the sky only when all 8 are nearer%s)", g_afwSpeck,
           g_afwSpeck <= 5 ? "5+ of its 8 are nearer (0.18.6)" : "isolated - that many of its 8 or all four of up / down / left / right are nearer", g_afwSpeck <= 5 ? " - here: also 5" : "");
      logf("AFW: near-depth attach %s (afw_trans_attach: a transparent texel twice as near as its 6-ring neighbourhood's nearest - the burning blade's fire - moves with that thing, from the other eye's newest image)", g_afwAttach ? "ON" : "off");
      logf("AFW: transparency composite %s (afw_trans_cover: where the game's transparent passes (45 .. 56) drew - smoke, mist, sparks, glows - this eye's own last render turned by rotation only, not the other eye's through the background's depth)", g_afwTrans ? "ON" : "off");
      if (!GetPrivateProfileStringW(L"gotvr", L"afw_late_v", L"", t, 32, ini)) { WritePrivateProfileStringW(L"gotvr", L"afw_late_warp", L"0", ini); WritePrivateProfileStringW(L"gotvr", L"afw_late_v", L"2", ini); }   // 0.18.9 off once
      g_srcOwn1 = GetPrivateProfileIntW(L"gotvr", L"afw_src_own_record", 0, ini) != 0 ? 1 : 0;   /* 0.18.59 */
      g_afwMirrorNativeOnly = GetPrivateProfileIntW(L"gotvr", L"desktop_mirror_single_eye", 0, ini) != 0;
      afwLens.requested = S->mode==4 && g_afwMirrorNativeOnly &&
          GetPrivateProfileIntW(L"gotvr",L"vr_afw",0,ini)!=0 &&
          GetPrivateProfileIntW(L"gotvr",L"afw_visibility_mask",1,ini)!=0;
      g_afwMatchGrid = GetPrivateProfileIntW(L"gotvr", L"afw_r3_match_grid", 1, ini) != 0;
      g_afwImageSpace = GetPrivateProfileIntW(L"gotvr", L"afw_r3_image_space", 1, ini) != 0;
      g_afwDepthPhase = GetPrivateProfileIntW(L"gotvr", L"afw_r3_depth_phase", 1, ini) != 0;
      g_afwLate = GetPrivateProfileIntW(L"gotvr", L"afw_late_warp", 0, ini) != 0 ? 1 : 0; g_hostLive = GetPrivateProfileIntW(L"gotvr", L"afw_live_keys", 0, ini) != 0 ? 1 : 0; auto afwSettings=[&](const auto& entries) {
          for(const auto& e:entries) {
              wchar_t key[64]; swprintf(key,64,L"%hs",e.key);
              g_r3Policy.set(e.key,GetPrivateProfileIntW(L"gotvr",key,e.defaultOn?1:0,ini));
          }
      };
      afwSettings(afw_live::entries);afwSettings(afw_live::ownershipEntries); { wchar_t to[32]; GetPrivateProfileStringW(L"gotvr", L"afw_layer_occlusion", L"1.18", to, 32, ini); const float r = (float)_wtof(to); g_layOcc = std::isfinite(r) && (r == 0.0f || (r > 1.0f && r < 10.0f)) ? r : 1.18f; }   /* 0.18.75 owner C */ g_afwCopyOwn = GetPrivateProfileIntW(L"gotvr", L"afw_copy_own_pose", 1, ini) != 0 ? 1 : 0; { const int gg = GetPrivateProfileIntW(L"gotvr", L"afw_r3_grid", 3, ini); g_afwR3Grid = gg == 2 || gg == 4 ? gg : 3; }   /* 0.18.76 owner B: default 3 (the mixed mesh - the hands at grid 2) */   /* 0.18.74: 3 = mixed (2 on the foreground, 4 elsewhere) */ { wchar_t eb[32]; GetPrivateProfileStringW(L"gotvr", L"afw_r3_early_px", L"0.5", eb, 32, ini); g_afwR3Early = (float)_wtof(eb); if (!(g_afwR3Early >= 0.0f && g_afwR3Early <= 4.0f)) g_afwR3Early = 0.5f; } g_afwR3Bench = GetPrivateProfileIntW(L"gotvr", L"afw_r3_bench", 0, ini) != 0 ? 1 : 0; g_layerLog = GetPrivateProfileIntW(L"gotvr", L"xr_layer_order_log", 0, ini) != 0 ? 1 : 0; g_pairLate = GetPrivateProfileIntW(L"gotvr", L"pair_late_warp", 0, ini) != 0 ? 1 : 0; g_pairLateFill = GetPrivateProfileIntW(L"gotvr", L"pair_late_fill", 0, ini) != 0 ? 1 : 0; g_pairTestMot = GetPrivateProfileIntW(L"gotvr", L"pair_late_test_motion", 0, ini) != 0 ? 1 : 0; g_pairAb = GetPrivateProfileIntW(L"gotvr", L"pair_late_ab", 0, ini) != 0 ? 1 : 0; g_pairBench = GetPrivateProfileIntW(L"gotvr", L"pair_late_bench", 0, ini) != 0 ? 1 : 0; g_afwTBench = GetPrivateProfileIntW(L"gotvr", L"afw_temporal_bench", 0, ini) != 0 ? 1 : 0; g_symFov = GetPrivateProfileIntW(L"gotvr", L"xr_symmetric_fov", 0, ini) != 0 ? 1 : 0; if (g_symFov) logf("VIEWS: xr_symmetric_fov 1 (research) - each eye's frustum made symmetric"); { wchar_t pb[32]; GetPrivateProfileStringW(L"gotvr", L"pair_late_min_mm", L"2", pb, 32, ini); const float a = (float)_wtof(pb); g_pairLateMm = a >= 0.0f && a < 100.0f ? a : 2.0f; GetPrivateProfileStringW(L"gotvr", L"pair_late_min_deg", L"0.2", pb, 32, ini); const float b = (float)_wtof(pb); g_pairLateDeg = b >= 0.0f && b < 30.0f ? b : 0.2f; }   /* 0.18.33 S6 */ g_afwTemporalH = GetPrivateProfileIntW(L"gotvr", L"afw_temporal", 1, ini) != 0 ? 1 : 0;   /* 0.18.37 default 1 inside AFW (W2 accepted 2026-11-04: near 15-19 -> 1.9-12.5 on the owner's captures, +0.06-0.13 ms) */ g_afwHolePyr = GetPrivateProfileIntW(L"gotvr", L"afw_hole_pyramid", 0, ini) != 0 ? 1 : 0   /* 0.18.47 N-AFW-1: default 0 (the 8-32 px tiles round the hands in the owner's 18:16 clip; captures: +0.0 .. +1.7 % near, edge -0.0 .. +1.8 %) */; g_afwEdgeAA = GetPrivateProfileIntW(L"gotvr", L"afw_edge_aa", 1, ini) != 0 ? 1 : 0; g_afwOwnStatic = GetPrivateProfileIntW(L"gotvr", L"afw_own_static", 1, ini) != 0 ? 1 : 0; g_afwTransGateOwn = GetPrivateProfileIntW(L"gotvr", L"afw_trans_gate_own", 1, ini) != 0 ? 1 : 0; g_afwTransComp = GetPrivateProfileIntW(L"gotvr", L"afw_trans_composite", 1, ini) != 0 ? 1 : 0; g_afwTransOcc = GetPrivateProfileIntW(L"gotvr", L"afw_trans_occlusion", 1, ini) != 0 ? 1 : 0; g_afwTSkipMoving = GetPrivateProfileIntW(L"gotvr", L"afw_mv_skip_moving", 1, ini) != 0 ? 1 : 0; g_afwFringeFill = GetPrivateProfileIntW(L"gotvr", L"afw_fringe_fill", 1, ini) != 0 ? 1 : 0; g_afwTSubTex = GetPrivateProfileIntW(L"gotvr", L"afw_mv_subtexel", 1, ini) != 0 ? 1 : 0; g_afwNativeHands = GetPrivateProfileIntW(L"gotvr", L"afw_native_hands", 0, ini) != 0 ? 1 : 0; { const int rv = GetPrivateProfileIntW(L"gotvr", L"afw_resolve", 3, ini); g_afwResolve = rv == 2 || rv == 3 ? rv : 1; } g_afwRebaseH = GetPrivateProfileIntW(L"gotvr", L"afw_anchor_rebase", 1, ini) != 0 ? 1 : 0; g_afwGrips = GetPrivateProfileIntW(L"gotvr", L"afw_r3_grips", 1, ini) != 0 ? 1 : 0; if (g_afwResolve == 3) logf("AFW: resolve 3 asked (afw_resolve 3: seed maps + the guide's ladder) - afw_anchor_rebase %d%s", g_afwRebaseH, g_afwRebaseH ? "" : " - REFUSED until it is 1: resolve 1 draws"); g_afwHoleStill = GetPrivateProfileIntW(L"gotvr", L"afw_hole_own_still", 0, ini) != 0 ? 1 : 0; { wchar_t hb2[32]; GetPrivateProfileStringW(L"gotvr", L"afw_hands_own_m", L"0", hb2, 32, ini); const float u = (float)_wtof(hb2); g_afwHandsOwnM = u >= 0.0f && u <= 3.0f ? u : 0.0f; } logf("AFW: hands from this eye's own render within %.2f m (afw_hands_own_m; 0 = warped from the other eye)", g_afwHandsOwnM); logf("AFW: holes from this eye's own still image %s (afw_hole_own_still)", g_afwHoleStill ? "ON" : "off"); { wchar_t hb[32]; GetPrivateProfileStringW(L"gotvr", L"afw_native_hands_tol", L"0.05", hb, 32, ini); const float u = (float)_wtof(hb); g_afwHeroTol = u > 0.0f && u < 1.0f ? u : 0.05f; const int sr = GetPrivateProfileIntW(L"gotvr", L"afw_native_hands_search", 3, ini); g_afwHeroSearch = sr >= 0 && sr <= 8 ? sr : 3; } logf("AFW: native hands %s (afw_native_hands; colour depth tolerance %.2f, search %d texels)", g_afwNativeHands ? "used when the game sends them" : "OFF", g_afwHeroTol, g_afwHeroSearch);   /* 0.18.43 */ { wchar_t fb3[32]; GetPrivateProfileStringW(L"gotvr", L"afw_fringe_near_m", L"2.0", fb3, 32, ini); const float u = (float)_wtof(fb3); g_afwFringeNearM = u >= 0.0f && u < 1000.0f ? u : 2.0f; } g_afwTStaticOnly = GetPrivateProfileIntW(L"gotvr", L"afw_mv_far_static_only", 1, ini) != 0 ? 1 : 0; { wchar_t fb2[32]; GetPrivateProfileStringW(L"gotvr", L"afw_mv_static_px", L"1.0", fb2, 32, ini); const float u = (float)_wtof(fb2); g_afwTStaticPx = u >= 0.0f && u < 100.0f ? u : 1.0f; } logf("AFW: transparent composite %s (afw_trans_composite; off: fire / smoke come from the other eye's newest image like everything else)", g_afwTransComp ? "ON" : "off"); logf("AFW: transparent gate on what is brought in %s (afw_trans_gate_own: fog beside a dark trunk no longer pulls the trunk in)", g_afwTransGateOwn ? "ON" : "off"); g_afwTAb = GetPrivateProfileIntW(L"gotvr", L"afw_temporal_ab", 0, ini) != 0 ? 1 : 0; { wchar_t fb[32]; GetPrivateProfileStringW(L"gotvr", L"afw_mv_object_range_m", L"1.0", fb, 32, ini); const float v = (float)_wtof(fb); g_afwTNearH = v > 0.05f && v < 50.0f ? v : 1.0f; GetPrivateProfileStringW(L"gotvr", L"afw_mv_other_range_m", L"1000", fb, 32, ini); { const float u = (float)_wtof(fb); g_afwTOtherH = u > 0.05f && u <= 100000.0f ? u : 1000.0f; } GetPrivateProfileStringW(L"gotvr", L"afw_mv_splat_range_m", L"1000", fb, 32, ini); { const float u = (float)_wtof(fb); g_afwTSplatH = u > 0.05f && u <= 100000.0f ? u : 1000.0f; } GetPrivateProfileStringW(L"gotvr", L"afw_mv_move_px", L"2.5", fb, 32, ini); { const float u = (float)_wtof(fb); g_afwTMovePx = u >= 0.0f && u < 100.0f ? u : 2.5f; } GetPrivateProfileStringW(L"gotvr", L"afw_mv_far_depth_ratio", L"0", fb, 32, ini); { const float u = (float)_wtof(fb); g_afwTFarRatioH = u >= 1.0f ? u : 0.0f; } if (g_afwTOtherH < g_afwTNearH) g_afwTOtherH = g_afwTNearH; logf("AFW: motion-vector source ranges - this eye's own image replaced within %.1f m (afw_mv_object_range_m), the other eye's warp within %.1f m (afw_mv_other_range_m), texels splatted when static within %.1f m (afw_mv_splat_range_m); beyond the first range it wins over a nearer warp %s (afw_mv_far_depth_ratio)", g_afwTNearH, g_afwTOtherH, g_afwTSplatH, g_afwTFarRatioH > 0.0f ? "up to that ratio" : "always"); GetPrivateProfileStringW(L"gotvr", L"afw_mv_ignore_px", L"2.5", fb, 32, ini); const float w = (float)_wtof(fb); g_afwTIgnH = w >= 0.0f && w < 100.0f ? w : 2.5f; }   /* 0.18.32 W2 */
      g_afwPlain = GetPrivateProfileIntW(L"gotvr", L"afw_plain", 1, ini) != 0 ? 1 : 0; logf("AFW: the other eye's warp %s (afw_plain)", g_afwPlain ? "PLAIN - the late warp's rules: no transparency composite from the eye's older image, no fringe rejection, no history blend or edge dilation" : "with the full rule set (transparency composite, fringe rejection, ...)");
      { wchar_t t[32]; GetPrivateProfileStringW(L"gotvr", L"afw_plain_edge_dilate", L"1.2", t, 32, ini); const float v = (float)_wtof(t); g_afwPlainEdge = std::isfinite(v) && (v == 0.0f || (v > 1.0f && v < 4.0f)) ? v : 1.2f;
        logf("AFW: the other eye's plain warp with edge dilation %.2f (afw_plain_edge_dilate: a silhouette texel of the source - a hand's anti-aliased edge, coloured like the hand but with the background's depth - moves with the near thing beside it when that is %.2f x nearer, so the edge never lands detached beside the hand: the double outline; 0 = off, 0.18.21-0.18.22)", g_afwPlainEdge, g_afwPlainEdge); }
      g_afwPlainTrans = GetPrivateProfileIntW(L"gotvr", L"afw_plain_trans", 1, ini) != 0 ? 1 : 0;
      { const int ts = GetPrivateProfileIntW(L"gotvr", L"afw_trans_src", 2, ini); g_afwTransSrc = ts >= 0 && ts <= 2 ? ts : 2;
        auto fl = [&](const wchar_t *k, float def, float lo, float hi) { wchar_t b[32]; GetPrivateProfileStringW(L"gotvr", k, L"", b, 32, ini); if (!b[0]) return def; const float v = (float)_wtof(b); return std::isfinite(v) && v >= lo && v <= hi ? v : def; };
        g_afwTransMin = fl(L"afw_trans_min", 8.0f / 15.0f, 0.0f, 1.0f); g_afwTransMargin = fl(L"afw_trans_margin", 1.6f, 1.0f, 50.0f); g_afwTransLift = fl(L"afw_trans_lift", 0.12f, 0.0f, 1.0f); g_afwTransRing = fl(L"afw_trans_ring_px", 10.0f, 2.0f, 64.0f);
        logf("AFW: transparents %s; the composite only where the cover is %.2f+ and the pixel %.2f x + %.2f brighter than the darkest of rings %.0f / %.0f px round it (afw_trans_src / _min / _margin / _lift / _ring_px); the speck rule %s (afw_speck_isolation %d)", g_afwTransSrc == 0 ? "from this eye's own older image (0.18.24)" : g_afwTransSrc == 1 ? "from the other eye's newest image, rotated only" : "from the other eye's newest image through the nearest surface round them", g_afwTransMin, g_afwTransMargin, g_afwTransLift, g_afwTransRing, 3.0f * g_afwTransRing, g_afwSpeck ? "on, not on silhouette texels" : "OFF", g_afwSpeck); }
      { wchar_t t[32]; GetPrivateProfileStringW(L"gotvr", L"afw_other_trans_exposure", L"1", t, 32, ini); const float v = (float)_wtof(t); g_layExposure = std::isfinite(v) && v > 0.0f && v <= 64.0f ? v : 1.0f; g_layOn = GetPrivateProfileIntW(L"gotvr", L"afw_layer_composite", 1, ini) != 0 ? 1 : 0; }   // 0.18.27
      { const UINT v = GetPrivateProfileIntW(L"gotvr", L"afw_late_pick_us", 3000, ini); g_afwLatePickUs = v > 8000 ? 8000 : v;
        logf("AFW: late pick %u us (afw_late_pick_us; 0 = off) - with no new eye image finished at the pick, wait for the one in flight up to this long after xrWaitFrame", g_afwLatePickUs); }
      g_afwFixedEye = GetPrivateProfileIntW(L"gotvr", L"afw_fixed_eye", 0, ini) != 0 ? 1 : 0; logf("AFW: %s (afw_fixed_eye %d)", g_afwFixedEye ? "FIXED EYE - the left eye is rendered every tick and shown native, the right eye is always warped from it" : "alternate eyes (each eye native every other frame)", g_afwFixedEye);
      g_afwPlainFringe = GetPrivateProfileIntW(L"gotvr", L"afw_plain_fringe", 0, ini) != 0 ? 1 : 0;   /* 0.18.26 default 0: the silhouette rule is not tuned further (docs/AFW_VIDEOS_20261102_1318.md 4) */ logf("AFW: the plain warp's fringe rule %s (afw_plain_fringe)", g_afwPlainFringe ? "on - a silhouette's edge texel goes with the surface it lands on" : "off");
      logf("AFW: the other eye's plain warp %s transparents from this eye's own image (afw_plain_trans %d: where the game's fire / sparks / glows - no depth of their own - were drawn, this eye's own last image turned by the head's rotation, not the other eye's moved through the background's depth: no second copy at the wrong distance; the game now marks only strong, bright ones - afw_trans_abs)", g_afwPlainTrans ? "takes" : "does NOT take", g_afwPlainTrans);
      logf("AFW: silhouette fringe rejection %.2f (afw_edge_reject: a background texel of the source beside a nearer one is not sampled - its colour is the near thing's edge); late warp %s (afw_late_warp: both eyes reprojected through their depth to this frame's pose)", g_afwReject, g_afwLate ? "ON" : "off");
      logf("AFW: edge dilation %.2f (afw_edge_dilate: a silhouette texel moves with the near thing beside it when that is %.2f x nearer; 0 = off)", g_afwEdge, g_afwEdge); }   // 0.18.7
    { wchar_t t[32]; g_uiFullShared = GetPrivateProfileIntW(L"gotvr", L"ui_full_shared", 1, ini) ? 1 : 0; GetPrivateProfileStringW(L"gotvr", L"ui_full_dist_m", L"2.0", t, 32, ini); const float dv = (float)_wtof(t); g_uiFullDist = std::isfinite(dv) && dv >= 0.3f && dv <= 20.0f ? dv : 2.0f;
      logf("full-view (cinematic) UI: %s (ui_full_shared %d, ui_full_dist_m %.1f)", g_uiFullShared ? "one quad both eyes share" : "a quad per eye on its own frustum (before 0.16.13)", g_uiFullShared, g_uiFullDist); }

}

static bool initXr() {
    pickRuntime();
    if (!render_bridge::runtime(g_dir)) { setState(GV_HOST_FAILED, "selected VR runtime unavailable"); return false; }
    render_bridge::setup(g_dir);
    wchar_t p[MAX_PATH]; swprintf(p, MAX_PATH, L"%ls\\openxr_loader.dll", g_dir);
    lib = LoadLibraryW(p); if (!lib) { setState(GV_HOST_FAILED, "openxr_loader.dll missing"); return false; }
    gipa = (PFN_xrGetInstanceProcAddr)GetProcAddress(lib, "xrGetInstanceProcAddr"); if (!gipa) return false;
    gipa(XR_NULL_HANDLE, "xrCreateInstance", (PFN_xrVoidFunction *)&xrCreateInstance_);
    gipa(XR_NULL_HANDLE, "xrEnumerateApiLayerProperties", (PFN_xrVoidFunction *)&xrEnumerateApiLayerProperties_);
    recorderLayer();   // before the loader first lists the layers
    layerCensus();
    bool hasVisibility=false;
    xin::pickExtensions(gipa,&hasVisibility);
    std::vector<const char *> ext{XR_KHR_D3D12_ENABLE_EXTENSION_NAME}; for (auto *e : xin::enabledExt) ext.push_back(e);
    afwLens.requested=afwLens.requested && hasVisibility && !render_bridge::requested &&
        !obsCapturePresent && !g_symFov && g_afwMatchGrid && g_afwCopyOwn && g_afwResolve==3;
    if(afwLens.requested)ext.push_back(XR_KHR_VISIBILITY_MASK_EXTENSION_NAME);
    XrInstanceCreateInfo ici{XR_TYPE_INSTANCE_CREATE_INFO};
    if (render_bridge::requested) { ici.enabledApiLayerCount = 1; ici.enabledApiLayerNames = &render_bridge::layerName; }
    strcpy(ici.applicationInfo.applicationName, "GoTVR"); ici.applicationInfo.applicationVersion = 6;
    strcpy(ici.applicationInfo.engineName, "GoTVRHost"); ici.applicationInfo.apiVersion = xin::api11;
    ici.enabledExtensionCount = (u32)ext.size(); ici.enabledExtensionNames = ext.data();
    for (int i = 0;; i++) {   // the runtime (Virtual Desktop / SteamVR) may be started after the game
        XrResult r = xin::createInstance(xrCreateInstance_,ici,&inst);
        if (XR_SUCCEEDED(r)) break;
        if(afwLens.requested && r!=XR_ERROR_API_LAYER_NOT_PRESENT){
            // Some layers filter optional extensions inconsistently.
            afwLens.requested=false;
            --ici.enabledExtensionCount;
            logf("AFW: optional lens mesh unavailable (%d), retrying standard extensions",(int)r);
            inst=XR_NULL_HANDLE;
            i=-1;
            continue;
        }
        if (ofxr_startup::dropOptional(r,ici)) {
            render_bridge::withoutLayer("xrCreateInstance returned XR_ERROR_API_LAYER_NOT_PRESENT (-36)");
            inst=XR_NULL_HANDLE;
            i=-1;
            continue;
        }
        if (r==XR_ERROR_API_LAYER_NOT_PRESENT) {
            setState(GV_HOST_FAILED,"OpenXR layer missing (-36) without private OFXR. Check other forced OpenXR layers.");
            return false;
        }
        if (i == 0) { ok(r, "xrCreateInstance"); setState(GV_HOST_NO_RUNTIME, "no OpenXR runtime yet: start Virtual Desktop (VDXR) or SteamVR; retrying every 3 s"); }
        if (!gameAlive()) return false;
        Sleep(3000);
    }
    afwLens.bind(inst,gipa);
    noteObsMirror(ici.applicationInfo.applicationName);
    render_bridge::bind(); render_bridge::control(false, false, true, false);
    LOADFN(xrDestroyInstance); LOADFN(xrGetSystem); LOADFN(xrGetSystemProperties); LOADFN(xrCreateSession); LOADFN(xrDestroySession); LOADFN(xrPollEvent);
    LOADFN(xrBeginSession); LOADFN(xrEndSession); LOADFN(xrWaitFrame); LOADFN(xrBeginFrame); LOADFN(xrEndFrame); LOADFN(xrCreateReferenceSpace);
    LOADFN(xrEnumerateSwapchainFormats); LOADFN(xrCreateSwapchain); LOADFN(xrEnumerateSwapchainImages); LOADFN(xrAcquireSwapchainImage);
    LOADFN(xrWaitSwapchainImage); LOADFN(xrReleaseSwapchainImage); LOADFN(xrLocateViews); LOADFN(xrEnumerateViewConfigurationViews);
    LOADFN(xrGetD3D12GraphicsRequirementsKHR); LOADFN(xrResultToString); LOADFN(xrGetInstanceProperties); LOADFN(xrLocateSpace);
    XrInstanceProperties ip{XR_TYPE_INSTANCE_PROPERTIES}; xrGetInstanceProperties_(inst, &ip);
    logf("runtime: %s %u.%u.%u", ip.runtimeName, XR_VERSION_MAJOR(ip.runtimeVersion), XR_VERSION_MINOR(ip.runtimeVersion), XR_VERSION_PATCH(ip.runtimeVersion));
    XrSystemGetInfo sgi{XR_TYPE_SYSTEM_GET_INFO}; sgi.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XrResult lastSystemResult=XR_SUCCESS;
    for (;;) {
        const XrResult r=xrGetSystem_(inst,&sgi,&sys);
        if (XR_SUCCEEDED(r)) break;
        if (r!=lastSystemResult) {
            ok(r,"xrGetSystem"); lastSystemResult=r;
            setState(GV_HOST_NO_RUNTIME,"waiting for headset (xrGetSystem)");
        }
        if (!gameAlive()) {logf("runtime: game exited while waiting for headset; last xrGetSystem result %d",int(r));return false;}
        Sleep(1000);
    }
    XrSystemProperties sp{XR_TYPE_SYSTEM_PROPERTIES}; xrGetSystemProperties_(inst, sys, &sp);
    obsMaxLayers=sp.graphicsProperties.maxLayerCount;
    if(sp.graphicsProperties.maxSwapchainImageWidth>=2)g_roomMaxWidth=sp.graphicsProperties.maxSwapchainImageWidth;
    if(sp.graphicsProperties.maxSwapchainImageHeight)g_roomMaxHeight=sp.graphicsProperties.maxSwapchainImageHeight;
    obsView.knownProfile=!_stricmp(ip.runtimeName,"VirtualDesktopXR") && !_stricmp(sp.systemName,"Meta Quest 3");
    if(obsView.loaded && obsView.enabled && !obsView.eligible())
        logf("OBS Mirror: keeping reported FOV; if the headset looks soft, disable Recording Overscan and restart");
    snprintf(xin::promptSystem,sizeof xin::promptSystem,"%s",sp.systemName); logf("system: %s (at most %u layers)", sp.systemName, sp.graphicsProperties.maxLayerCount); if (sp.graphicsProperties.maxLayerCount >= 4) g_maxLayers = sp.graphicsProperties.maxLayerCount < 24 ? sp.graphicsProperties.maxLayerCount : 24;
    XrGraphicsRequirementsD3D12KHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D12_KHR};
    if (!ok(xrGetD3D12GraphicsRequirementsKHR_(inst, sys, &req), "xrGetD3D12GraphicsRequirementsKHR")) return false;
    // own device on the runtime's adapter (no game hooks/interposers in this process)
    IDXGIFactory4 *f = nullptr; if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&f)))) return false;
    IDXGIAdapter1 *ad = nullptr; if (FAILED(f->EnumAdapterByLuid(req.adapterLuid, IID_PPV_ARGS(&ad)))) { setState(GV_HOST_FAILED, "runtime adapter not found"); return false; }
    DXGI_ADAPTER_DESC1 add{}; ad->GetDesc1(&add); logf("adapter %ls LUID %08lx:%08lx", add.Description, req.adapterLuid.HighPart, req.adapterLuid.LowPart);
    {   // 22 Nov: what the graphics card is doing, and for which program (gpu_load.h) - for the lag hunt
        wchar_t ini[MAX_PATH]; swprintf(ini, MAX_PATH, L"%ls\\gotvr.ini", g_dir); const size_t dl = wcslen(g_dir);
        const bool testProfile = dl >= 13 && !_wcsicmp(g_dir + dl - 13, L"GoTVR-vr-test");
        const int on = GetPrivateProfileIntW(L"gotvr", L"gpu_load_log", testProfile ? 1 : 0, ini);
        if (!on) logf("GPU LOAD: off (gpu_load_log 0)");
        else if (!gpu_load::selfTest()) logf("GPU LOAD: off - its own start-up check failed");
        else { g_gpuLoad.start(req.adapterLuid,add.VendorId==0x10de?add.Description:nullptr); logf("GPU LOAD: sampling Windows' per-program GPU counters and available GPU and PC link conditions once a second, one line every 5 s (gpu_load_log %d%s)", on, testProfile ? "; on by default in the test profile" : ""); }
        // 22 Nov, fifth run: what every program's processor and disk use was around each long xrEndFrame (stall_probe.h)
        const int probe = GetPrivateProfileIntW(L"gotvr", L"stall_probe_log", testProfile ? 1 : 0, ini);
        cadence_log::enabled=GetPrivateProfileIntW(L"gotvr",L"xr_cadence_log",0,ini)!=0;
        if (!probe) logf("STALL PROBE: off (stall_probe_log 0)");
        else if (!stall_probe::selfTest()) logf("STALL PROBE: off - its own start-up check failed");
        else { g_stallProbe.start(); logf("STALL PROBE: four snapshots a second of every program's processor time and disk traffic; one line at each xrEndFrame of 45 ms or more, at most one a second (stall_probe_log %d%s)", probe, testProfile ? "; on by default in the test profile" : ""); } }
    hostLuid = req.adapterLuid;
    if (FAILED(D3D12CreateDevice(ad, req.minFeatureLevel < D3D_FEATURE_LEVEL_11_0 ? D3D_FEATURE_LEVEL_11_0 : req.minFeatureLevel, IID_PPV_ARGS(&dev)))) { setState(GV_HOST_FAILED, "D3D12CreateDevice failed"); return false; }
    // 0.13.1 (BUG-66): the game keeps the GPU busy; the per-frame copies into the XR swapchains must not wait behind it, or
    // xrEndFrame is late, the runtime halves the rate and turning the head judders with black edges (playbook ch19)
    D3D12_COMMAND_QUEUE_DESC qd{}; qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT; qd.Priority = D3D12_COMMAND_QUEUE_PRIORITY_HIGH;
    if (FAILED(dev->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue)))) return false;
    for (auto &a : alloc) if (FAILED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a)))) return false;
    if (FAILED(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc[0], nullptr, IID_PPV_ARGS(&cl)))) return false; cl->Close();
    if (FAILED(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&ownFence)))) return false; ownEv = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    XrGraphicsBindingD3D12KHR gb{XR_TYPE_GRAPHICS_BINDING_D3D12_KHR}; gb.device = dev; gb.queue = queue;
    XrSessionCreateInfo sci{XR_TYPE_SESSION_CREATE_INFO}; sci.next = &gb; sci.systemId = sys;
    if (!ok(xrCreateSession_(inst, &sci, &sess), "xrCreateSession")) { setState(GV_HOST_FAILED, "xrCreateSession failed"); return false; }
    localOrigin.reset(sess,(u32)S->hostRecenterSeq,S->poseFrame!=0);
    afwTicketPairs={};afwLead={};afwDelivery={};
    XrReferenceSpaceCreateInfo rs{XR_TYPE_REFERENCE_SPACE_CREATE_INFO}; rs.poseInReferenceSpace.orientation.w = 1;
    rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL; if (!ok(xrCreateReferenceSpace_(sess, &rs, &local), "LOCAL space")) return false;
    // An identical LOCAL space announces real guide-history boundaries to OFXR Full FI
    // before it attempts interpolation. Neither tracking nor camera coordinates
    // change. Failure leaves the original recovery path available.
    fgHistorySpace = XR_NULL_HANDLE; render_bridge::historyRestart = {};
    if (render_bridge::requested && render_bridge::cfg.frameGen == 3) {
        if (!ok(xrCreateReferenceSpace_(sess, &rs, &fgHistorySpace), "OFXR history LOCAL space")) fgHistorySpace = XR_NULL_HANDLE;
    }
    rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW; if (!ok(xrCreateReferenceSpace_(sess, &rs, &viewSp), "VIEW space")) return false;
    u32 n = 0; for (auto &v : vcv) v = {XR_TYPE_VIEW_CONFIGURATION_VIEW};
    xrEnumerateViewConfigurationViews_(inst, sys, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &n, nullptr);
    if (n != 2 || !ok(xrEnumerateViewConfigurationViews_(inst, sys, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 2, &n, vcv), "views")) return false;
    logf("recommended eye %ux%u", vcv[0].recommendedImageRectWidth, vcv[0].recommendedImageRectHeight);
    // small placeholder chains (black / test pattern) so a projection layer exists from the first frame
    u32 bw = vcv[0].recommendedImageRectWidth / 2, bh = vcv[0].recommendedImageRectHeight / 2;
    for (int e = 0; e < 2; e++) if (!makeChain(blank[e], bw, bh, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB)) return false;
    if (!xin::init(ici.applicationInfo.apiVersion)) logf("controllers: unavailable this session (the game keeps keyboard / gamepad)");
    // 0.15.9 frame-pacing audit (research 2026-10-23: "57-58 stereo pairs a second on a 72 Hz headset"): the game renders each pair twice
    // (both eyes), so 58 pairs = 116 game frames a second, and the headset repeats (reprojects) about one frame in five. The refresh rates
    // the runtime offers are logged; xr_display_hz in gotvr.ini (0 = the runtime's own, default) asks for one of them - e.g. 60 when the game
    // holds 58-60 pairs, so every pair is shown once (no repeated frames), or 90 / 120 for a faster GPU
    if (xin::extOn("XR_FB_display_refresh_rate")) {
        PFN_xrEnumerateDisplayRefreshRatesFB en = nullptr; PFN_xrGetDisplayRefreshRateFB get = nullptr; PFN_xrRequestDisplayRefreshRateFB req = nullptr;
        gipa(inst, "xrEnumerateDisplayRefreshRatesFB", (PFN_xrVoidFunction *)&en); gipa(inst, "xrGetDisplayRefreshRateFB", (PFN_xrVoidFunction *)&get); gipa(inst, "xrRequestDisplayRefreshRateFB", (PFN_xrVoidFunction *)&req);
        float rates[32]; u32 nr = 0; float cur = 0.0f;
        if (en && XR_SUCCEEDED(en(sess, 32, &nr, rates))) { if (get) get(sess, &cur); g_dispHzLog = cur;
            char l[300]; int o = 0; l[0] = 0; for (u32 i = 0; i < nr && o < 280; i++) o += snprintf(l + o, sizeof l - (size_t)o, " %.1f", rates[i]); logf("display refresh rates offered:%s Hz (now %.1f Hz)", l, cur);
            wchar_t ini[MAX_PATH]; swprintf(ini, MAX_PATH, L"%ls\\gotvr.ini", g_dir); wchar_t b[16];
            if (!GetPrivateProfileStringW(L"gotvr", L"xr_display_hz", L"", b, 16, ini)) WritePrivateProfileStringW(L"gotvr", L"xr_display_hz", L"0", ini);
            const float want = (float)GetPrivateProfileIntW(L"gotvr", L"xr_display_hz", 0, ini); float pick = 0.0f;
            for (u32 i = 0; i < nr; i++) if (fabsf(rates[i] - want) < 0.6f) pick = rates[i];
            if (want > 0.0f) { const XrResult r = (pick > 0.0f && req) ? req(sess, pick) : XR_ERROR_VALIDATION_FAILURE; logf("display refresh rate: xr_display_hz %.0f -> %s", want, pick > 0.0f ? (XR_SUCCEEDED(r) ? "requested" : "refused by the runtime") : "not offered by this headset / runtime"); } }
        else logf("display refresh rates: the runtime gave none");
    }
    setState(GV_HOST_SESSION, "session created, waiting for READY");
    return true;
}

static bool running = false, quit = false, focused = false;
static afw_handoff::Pair<XrSpace,XrSwapchain> afwPrevious;
static void invalidatePose() {
    gvWriteBegin(&S->poseSeq);S->poseValid=0;S->bladeHistory.count=0;gvWriteEnd(&S->poseSeq);
}
static void forgetBladePath() {
    if(!S->bladeHistory.count)return;
    gvWriteBegin(&S->poseSeq);S->bladeHistory.count=0;gvWriteEnd(&S->poseSeq);
}
static void pollEvents() {
    XrEventDataBuffer ev{XR_TYPE_EVENT_DATA_BUFFER};
    while (xrPollEvent_(inst, &ev) == XR_SUCCESS) {
        if (ev.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
            auto *s = (XrEventDataSessionStateChanged *)&ev; logf("session state -> %d", (int)s->state);
            focused = s->state == XR_SESSION_STATE_FOCUSED; if (!focused && xin::ready) xin::neutral();
            if(!focused){afwPrevious.reset();forgetBladePath();}
            if (s->state == XR_SESSION_STATE_READY && !running && s->session==sess) {
                XrSessionBeginInfo bi{XR_TYPE_SESSION_BEGIN_INFO}; bi.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                if (ok(xrBeginSession_(sess, &bi), "xrBeginSession")) {
                    if(afwLens.get){
                        const bool left=afwLens.refresh(sess,0),right=afwLens.refresh(sess,1);
                        logf("AFW: runtime visible mesh left %d right %d",int(left),int(right));
                    }
                    turboPipeline.reset(); turboHealth={}; running = true; setState(GV_HOST_RUNNING, "session running");
                }
            } else if (s->state == XR_SESSION_STATE_STOPPING && running && s->session==sess) { drainTurboFrame(); ok(xrEndSession_(sess), "xrEndSession"); running = false; invalidatePose(); setState(GV_HOST_SESSION, "session stopped"); }
            else if (s->state == XR_SESSION_STATE_EXITING || s->state == XR_SESSION_STATE_LOSS_PENDING) { running = false; quit = true; invalidatePose(); }
        } else if(ev.type==XR_TYPE_EVENT_DATA_VISIBILITY_MASK_CHANGED_KHR){
            if(running)afwLens.changed(sess,*reinterpret_cast<const XrEventDataVisibilityMaskChangedKHR*>(&ev));
        } else if(ev.type==XR_TYPE_EVENT_DATA_DISPLAY_REFRESH_RATE_CHANGED_FB){
            const auto *rate=reinterpret_cast<const XrEventDataDisplayRefreshRateChangedFB*>(&ev);
            if(std::isfinite(rate->toDisplayRefreshRate)&&rate->toDisplayRefreshRate>=50.f&&rate->toDisplayRefreshRate<=160.f){
                g_dispHzLog=rate->toDisplayRefreshRate;
                logf("display refresh changed: %.1f Hz; producer target follows the actual runtime rate",double(g_dispHzLog));
            }
        } else if (ev.type == XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED) { xin::profDirty = true;forgetBladePath();
        } else if (ev.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) { running = false; quit = true; invalidatePose();
        } else if (ev.type == XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING) {   // 0.14.4: the runtime recentres (Meta button held)
            const auto *r = (const XrEventDataReferenceSpaceChangePending *)&ev;
            const auto result=localOrigin.add(*r);
            if(result==xr_local_origin::Add::added)logf("runtime LOCAL origin change queued at %lld",(long long)r->changeTime);
            else if(result==xr_local_origin::Add::resync)logf("late runtime LOCAL change: fresh origin pending at next valid display-time packet");
            else if(result==xr_local_origin::Add::refused)logf("runtime origin timeline refused: ambiguous history; restart the VR session");
        }
        ev = {XR_TYPE_EVENT_DATA_BUFFER};
    }
}

static void fillBlank(ID3D12GraphicsCommandList *c, Chain &ch, u32 idx, int e) {
    D3D12_CPU_DESCRIPTOR_HANDLE h = ch.rtv->GetCPUDescriptorHandleForHeapStart(); h.ptr += (SIZE_T)idx * ch.step;
    const float black[4] = {0, 0, 0, 1}, col[2][4] = {{0.6f, 0.05f, 0.05f, 1}, {0.05f, 0.05f, 0.6f, 1}}, white[4] = {1, 1, 1, 1};
    bool test = S->mode == GV_MODE_TEST;
    c->ClearRenderTargetView(h, test ? col[e] : black, 0, nullptr);
    if (test) { D3D12_RECT b{(LONG)ch.w / 2 - 20, (LONG)ch.h / 2 - 20, (LONG)ch.w / 2 + 20, (LONG)ch.h / 2 + 20}; c->ClearRenderTargetView(h, white, 1, &b); }
}

// ---------------- theatre screen (0.8.0, playbook ch04 HUD-002/HUD-003) ----------------
// Flat contexts (pre-rendered videos, menus without a 3D world, or forced with F10 in the game) are not stretched over
// the lens: the image goes on a world-locked, gravity-aligned 2D screen (quad layer) at its real aspect ratio, placed in
// front of where you look when it appears. F11 in the game re-places it.
static XrPosef qPose{}; static bool qPlaced = false; static LONG qRecentre = 0;
static void placeScreen(const XrPosef &head) {
    const XrQuaternionf &q = head.orientation;
    float fx = -2.0f * (q.x * q.z + q.w * q.y), fz = -(1.0f - 2.0f * (q.x * q.x + q.y * q.y));   // head forward (-Z) projected on the floor
    float l = sqrtf(fx * fx + fz * fz); if (l < 1e-3f) { fx = 0; fz = -1; l = 1; } fx /= l; fz /= l;
    const float yaw = atan2f(-fx, -fz), d = S->theaterDist > 0.3f ? S->theaterDist : 3.0f;
    qPose.orientation = {0, sinf(yaw * 0.5f), 0, cosf(yaw * 0.5f)};
    qPose.position = {head.position.x + fx * d, head.position.y + S->theaterHeight, head.position.z + fz * d};
    qPlaced = true;
    logf("theatre screen placed %.2f m ahead (yaw %.1f deg), width %.2f m", d, yaw * 57.29578f, S->theaterWidth);
}
static void screenPose(XrCompositionLayerQuad &quad,bool headValid,const XrPosef &head,LONG rc) {
    if(!headValid)qPlaced=false;
    else if(!qPlaced || rc!=qRecentre){qRecentre=rc;placeScreen(head);}
    if(headValid){quad.space=local;quad.pose=qPose;}
    else {
        // A flat image needs no world pose. Keep it visible in VIEW space
        // until tracking provides a valid position, then anchor it afresh.
        quad.space=viewSp;quad.pose.orientation={0,0,0,1};
        quad.pose.position={0,S->theaterHeight,-(S->theaterDist>.3f?S->theaterDist:3.f)};
    }
}
// v7 UI layer placement: head-locked HUD (VIEW space) or a world-locked, gravity-aligned panel (HUD-002) for the start screen
static XrPosef wPose{}; static bool wPlaced = false; static LONG wRecentre = 0;
static void placeWorldPanel(const XrPosef &head, float d) {
    const XrQuaternionf &q = head.orientation;
    float fx = -2.0f * (q.x * q.z + q.w * q.y), fz = -(1.0f - 2.0f * (q.x * q.x + q.y * q.y));
    float l = sqrtf(fx * fx + fz * fz); if (l < 1e-3f) { fx = 0; fz = -1; l = 1; } fx /= l; fz /= l;
    const float yaw = atan2f(-fx, -fz), down = d * tanf(S->hudDown / 57.29578f);
    wPose.orientation = {0, sinf(yaw * 0.5f), 0, cosf(yaw * 0.5f)};
    wPose.position = {head.position.x + fx * d, head.position.y - down, head.position.z + fz * d};
    wPlaced = true; logf("UI layer: world-locked panel placed %.2f m ahead (yaw %.1f deg)", d, yaw * 57.29578f);
}
static XrPosef worldPanelPose(const XrPosef &head, float distance, LONG recenter) {
    // A missed acquisition or slow frame does not mean the panel was dismissed.
    // Its explicit context and tracking transitions invalidate placement below.
    if (!wPlaced || recenter != wRecentre) {
        wRecentre = recenter; placeWorldPanel(head, distance);
    }
    return wPose;
}
static XrRect2Di screenRect(u32 w, u32 h, bool crop) {   // the part of the game image that is the picture
    XrRect2Di r{{0, 0}, {(int32_t)w, (int32_t)h}};
    { const int32_t *k = S->content; if (k[2] > 0 && k[3] > 0 && k[0]>=0 && k[1]>=0 && k[2]<=(int32_t)w-k[0] && k[3]<=(int32_t)h-k[1]) { r = {{k[0], k[1]}, {k[2], k[3]}}; w = (u32)k[2]; h = (u32)k[3]; } }
    if (crop && w && h) {
        if (w * 9 < h * 16) { int32_t hh = (int32_t)(w * 9 / 16); r.offset.y += ((int32_t)h - hh) / 2; r.extent.height = hh; }       // letterboxed (16:10 frame)
        else if (w * 9 > h * 16) { int32_t ww = (int32_t)(h * 16 / 9); r.offset.x += ((int32_t)w - ww) / 2; r.extent.width = ww; }  // pillarboxed (ultrawide)
    }
    return r;
}

// v11 (BUG-69) pose lead: every published pose is remembered with the time it was predicted for; when a new stereo pair is
// first shown, its pose is looked up and (this frame's display time - that time) is how late the pipeline delivered it. The
// lead integrates that lag, so the game renders for the moment its image is actually on the display (playbook ch09
// #runtime-owns-pacing / XR-005: one wait, one prediction, declare what you rendered; the declared pose stays the rendered one).
#include "xroverlay.h"
#include "xrgauge.h"   // v16 the wrist gauge (WRIST_HUD.md W2)
#include "xrfx.h"
#include "xrdisplay_v2.h"   // the optional blade, ranged and sight overlays (hud_katana_v2 / hud_ranged_v2 / hud_sight_v2)

#include "xrafw.h"     // 0.17.0 AFW - alternate frame warping
#include "xrworldsparks.h"
static bool warmWorldSparks=false;
// OBS Mirror's "hide UI" mode only reads projections. Do not set the
// compositor FOV to the bounds of the menu. A runtime can use projection
// zero as the render limits for *all* subsequent layers, including the quad.
// Use the actual views, a view-locked black backing and the original opaque
// room-locked screen, in that order. All three must be available together.
static bool obsTheatre(const XrCompositionLayerQuad& screen,const XrSwapchainSubImage &picture,
                       const XrView (&eyes)[2],XrSpace view,const Chain &back,bool ready,u32 limit,
                       XrCompositionLayerProjectionView (&out)[2],XrCompositionLayerQuad &matte){
    if(limit<4 || !ready || !view || !screen.space || !screen.subImage.swapchain || screen.layerFlags ||
       !(screen.size.width>0 && screen.size.height>0) || !back.sc || back.broken || !back.everReleased ||
       !back.w || !back.h || !picture.swapchain || picture.swapchain==screen.subImage.swapchain ||
       back.sc==picture.swapchain || back.sc==screen.subImage.swapchain ||
       picture.imageRect.extent.width<1 || picture.imageRect.extent.height<1)return false;
    XrCompositionLayerProjectionView pair[2]{};
    for(int e=0;e<2;++e){
        auto &p=pair[e];p.type=XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW;
        p.pose=eyes[e].pose;p.fov=eyes[e].fov;p.subImage=picture;
        const auto &q=p.pose.orientation;const auto &v=p.pose.position;const auto &f=p.fov;
        const float norm=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;
        if(!(norm>.999f && norm<1.001f) || !std::isfinite(v.x+v.y+v.z) ||
           !(f.angleLeft<f.angleRight && f.angleDown<f.angleUp &&
             f.angleLeft>-1.57f && f.angleRight<1.57f && f.angleDown>-1.57f && f.angleUp<1.57f))return false;
    }
    XrCompositionLayerQuad black{XR_TYPE_COMPOSITION_LAYER_QUAD};
    black.space=view;black.eyeVisibility=XR_EYE_VISIBILITY_BOTH;
    black.subImage={back.sc,{{0,0},{int32_t(back.w),int32_t(back.h)}},0};
    black.pose.orientation.w=1;black.pose.position.z=-1.f;
    black.size={20.f,20.f}; // same coverage as the normal full-view fade
    matte=black;out[0]=pair[0];out[1]=pair[1];return true;
}

struct ObsScreenCopy {
    LONG generation=0; u32 epoch=0,frame=0,texture=0;u64 fence=0;
    XrRect2Di rect{};
    bool matches(const Shown &s,LONG gen) const {
        return generation==gen && fence && fence==s.fence && frame==s.frame && epoch==s.epoch &&
               texture==s.tex && s.valid && (s.flags&(GV_SLOT_FLAT|GV_SLOT_THEATER))==(GV_SLOT_FLAT|GV_SLOT_THEATER);
    }
};
static ObsScreenCopy obsScreen;
static bool obsBlackReady=false;
static float theatreAspect(XrRect2Di r,u32 flags){
    const float da=S->dispAspect;
    return da>.5f && std::isfinite(da) && !(flags&GV_SLOT_CROP169) && (flags&GV_SLOT_FLAT) ?
           da : float(r.extent.width)/float(r.extent.height?r.extent.height:1);
}
static void prepareSparkProjection(DXGI_FORMAT format) {
    // Only called on a newly opened scene, after dropShared has checked all
    // old submissions' fences. Never reallocate in the middle of a burst.
    const auto target=obsCapturePresent?format:hud_swapchain::overlayFormat(format);
    if(world_sparks_host::projectionFormat!=target || world_sparks_host::directMode!=obsCapturePresent){
        world_sparks_host::stop();
        world_sparks_host::directMode=obsCapturePresent;
        if(obsCapturePresent)logf("OBS Mirror: composite sparks and blood droplets inside the scene projection (format %u)",unsigned(target));
        world_sparks_host::projectionFormat=target;
        world_sparks_host::tried=false;
        world_sparks_host::retryEyeCreation=false;
    }
    if(warmWorldSparks)world_sparks_host::init();
}
#include "contact_settings.h"
#include "first_steps_gpu.h"
#include "first_steps_panel.h"
#include "theatre_surface.h"
static host_pipeline_startup::Once firstPairPipelines;
namespace first_afw {
// Written once before launching the same exclusive startup worker as native
// pairs. Device lifetime is the host process. No XR or game pointers are used
// on the worker, including when the shared images change generation.
static ID3D12Device* device=nullptr;
static LONG depthFlags=0;
static bool pqSource=true;
static bool build(unsigned format,bool active) {
    const u64 start=GetTickCount64();
    const bool ok=afw::preparePipelines(device,(DXGI_FORMAT)format,active,depthFlags,true,pqSource);
    logf("AFW: menu pipeline preparation %s in %llu ms (target %u)",
         ok?"complete":"deferred",(unsigned long long)(GetTickCount64()-start),format);
    return ok;
}
}
static bool buildFirstPairPipelines(unsigned format,bool cheap) {
    const u64 start=GetTickCount64();
    const bool full=afw::init((DXGI_FORMAT)format);
    const bool pair=full && (!cheap || afw::afwp::init());
    logf("PAIRWARP: background pipelines prepared in %llu ms (full %d, pair %d)",
         (unsigned long long)(GetTickCount64()-start),(int)full,(int)pair);
    return pair;
}
static void invalidateAfwSharedViews() {
    afw::srvGen=-1; afw::lastKey[0].ok=afw::lastKey[1].ok=false;
    afw::emLast=afw::EmKey{};afw::outNTex=-1;
}
// Signed paper white is local to AFW. Positive means convert the
// HDR10 source for the headset. Negative keeps the 10-bit output
// unchanged while Resolve 3 compares colors in the same display space.
static float afwResolveSignal(int resolve) {
    if(g_eyeBlit)return eyeblit::paperWhite;
    if(resolve!=3 || !eyeblit::tenBit(texFmt))return 0.f;
    return -eyeblit::paperWhite;
}
#include "xrafwcap.h"  // 0.18.28 the AFW capture (docs/AFW_TEMPORAL.md Phase 0)
#include "spectator_host.h"
#include "host_afw_trace.inc"
#include "afw_submit_context.h"

// Full-screen UI belongs to the visible display, not the scene's overscan.
// Prefer the runtime view; a rendered view is only a tracking-loss fallback.
static bool fullUiView(const Shown &scene,const XrView &runtime,bool located,XrPosef &pose,float fov[4]) {
    if(located){pose=runtime.pose;fov[0]=runtime.fov.angleLeft;fov[1]=runtime.fov.angleRight;
        fov[2]=runtime.fov.angleUp;fov[3]=runtime.fov.angleDown;return true;}
    if(!scene.valid || (scene.flags&GV_SLOT_FLAT))return false;
    pose.orientation={scene.pose.q[0],scene.pose.q[1],scene.pose.q[2],scene.pose.q[3]};
    pose.position={scene.pose.p[0],scene.pose.p[1],scene.pose.p[2]};memcpy(fov,scene.fov,16);return true;
}
struct LeadRec { XrTime t; GvPose e0; };
static LeadRec leadRing[128]; static u32 leadPos = 0; static double leadNs = 0, lagEma = 0; static u64 lagN = 0; static u32 lastLeadFrame = 0xFFFFFFFFu;
static double leadLimitNs() { return 45e6; }
static void leadNote(XrTime now, const Shown &first) {   // a new pair is on the display this frame
    if (!first.valid || (first.flags & GV_SLOT_FLAT) || first.frame == lastLeadFrame) return;
    lastLeadFrame = first.frame;
    for (u32 k = 0; k < 128; k++) {
        const LeadRec &r = leadRing[(leadPos - 1 - k) & 127];
        if (r.t && !memcmp(&r.e0, &first.pose, sizeof(GvPose))) {
            const double lag = (double)(now - r.t); lagN++;
            lagEma = lagN == 1 ? lag : lagEma + (lag - lagEma) * 0.05;
            const float cfg = S->poseLeadCfgMs;
            if (cfg < 0) { leadNs += lag * 0.1; if (leadNs < 0) leadNs = 0; if (leadNs > leadLimitNs()) leadNs = leadLimitNs(); }
            else leadNs = (double)cfg * 1e6;
            S->poseLeadUs = (LONG)(leadNs / 1000.0); S->poseLagUs = (LONG)(lagEma / 1000.0);
            return;
        }
    }
}
// OFXR adds substantial synthesis work to the process formerly promoted for
// short headset submissions. Do not promote that entire workload over the
// separate recorder encoder. Keep the high-priority submission queue and
// restore the original process class outside native FG (including AER/AFW).
static void captureScheduling(bool nativeFg) {
    static const bool captureLoaded = GetModuleHandleW(L"VRCaptureLayer.dll") != nullptr;
    static const LONG original = S->hostGpuPrio;
    static bool previous = false;
    const bool share = nativeFg && captureLoaded && original >= 3;
    if (share == previous) return;
    previous = share; // a refused request is logged once, not retried every frame
    typedef LONG(APIENTRY * FnPrio)(HANDLE, int);
    HMODULE gd = GetModuleHandleW(L"gdi32.dll");
    FnPrio set = gd ? (FnPrio)GetProcAddress(gd, "D3DKMTSetProcessSchedulingPriorityClass") : nullptr;
    const int target = share ? 2 : original;
    const LONG status = set ? set(GetCurrentProcess(), target) : -1;
    if (status == 0) S->hostGpuPrio = target;
    logf("VRCapture + OFXR scheduling: process class %d %s (0x%08lX); headset submission queue remains HIGH",
        target, status == 0 ? "applied" : "unavailable", (unsigned long)status);
}

// Suppress only HUD chains that final theatre composition cannot submit.
// Preserve acquisitions while a previous stereo image can still be retained.
static bool theatreHudUnused(bool useGame, bool gameFresh, bool pickValid, u32 pickFlags, bool shownValid, u32 shownFlags) {
    return useGame && gameFresh && pickValid && (pickFlags & GV_SLOT_THEATER)
        && (!shownValid || (shownFlags & GV_SLOT_THEATER));
}
static void locateGamePose(const XrFrameState& fs, XrTime& target, u32& displayOrigin, bool& originTimeValid,
                           XrView (&v)[2], XrSpaceLocation& hl, bool& views, bool& headOk) {
    // publish the pose packet for the game: predicted for this display time + the pipeline lead (v11)
    if (S->poseLeadCfgMs == 0.0f) leadNs = 0; else if (S->poseLeadCfgMs > 0) leadNs = (double)S->poseLeadCfgMs * 1e6;
    target=fs.predictedDisplayTime;
    originTimeValid=localOrigin.select(fs.predictedDisplayTime,fs.predictedDisplayTime+(XrTime)leadNs,target,displayOrigin);
    XrViewLocateInfo li{XR_TYPE_VIEW_LOCATE_INFO}; li.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO; li.displayTime = target; li.space = local;
    XrViewState vs{XR_TYPE_VIEW_STATE}; u32 nv = 0;
    const XrResult viewResult=xrLocateViews_(sess, &li, &vs, 2, &nv, v);
    views = xr_pose_validity::views(viewResult,nv,vs);
    if(views)obsLensViews(v);
    const XrResult headResult=xrLocateSpace_(viewSp, local, target, &hl);
    headOk = xr_pose_validity::space(headResult,hl);
    if(!originTimeValid){views=false;headOk=false;}
    { static int was=-1;const int valid=views && headOk;
      if(valid!=was){was=valid;logf("tracking pose: %s (head result %d flags 0x%llx; views result %d count %u flags 0x%llx); invalid positions never published",valid?"valid":"unavailable",(int)headResult,(unsigned long long)hl.locationFlags,(int)viewResult,nv,(unsigned long long)vs.viewStateFlags);} }
}
static void symF(XrView *x) { for (int i = 0; i < 2; i++) { XrFovf &f = x[i].fov; const float h = fmaxf(-f.angleLeft, f.angleRight), w = fmaxf(f.angleUp, -f.angleDown); f.angleLeft = -h; f.angleRight = h; f.angleUp = w; f.angleDown = -w; } }   // 0.18.34 research

static afw_pose_signal::Writer afwPoseSignal;
static void publishGamePose(const XrFrameState& fs, XrTime target, u32 displayOrigin,
                            const XrView (&v)[2], const XrSpaceLocation& hl, bool views, bool headOk, bool newTicket) {
    // Locate controllers first, then publish views and input in one short
    // poseSeq transaction. No runtime call occurs while poseSeq is odd.
    if(views && headOk && (u32)S->hostRecenterSeq!=displayOrigin)xin::stillness={};
    if(focused&&views&&headOk){first_steps_host::rawHead=hl.pose;first_steps_host::origin=displayOrigin;}
    else first_steps_host::noFocus();
    const auto samples=S->inSamples;
    const u32 epoch=u32(S->renderEpoch),center=u32(S->theaterRecenter);
    xin::frame(target, focused && views && headOk, [&](auto publishInput) {
      if (views && headOk) {
        gvWriteBegin(&S->poseSeq);
        S->displayTime = target;S->hostRecenterSeq=(LONG)displayOrigin;
        auto put = [](GvPose &d, const XrPosef &p) { d.q[0] = p.orientation.x; d.q[1] = p.orientation.y; d.q[2] = p.orientation.z; d.q[3] = p.orientation.w; d.p[0] = p.position.x; d.p[1] = p.position.y; d.p[2] = p.position.z; };
        put(S->head, hl.pose);
        for (int e = 0; e < 2; e++) { put(S->eye[e], v[e].pose); S->fov[e][0] = v[e].fov.angleLeft; S->fov[e][1] = v[e].fov.angleRight; S->fov[e][2] = v[e].fov.angleUp; S->fov[e][3] = v[e].fov.angleDown; }
        S->poseValid = 1; if(newTicket) S->poseFrame++;   // 0.18.4 this headset frame's ticket
        publishInput();localOrigin.commit(fs.predictedDisplayTime);
        constexpr auto tracked=XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT|XR_SPACE_LOCATION_POSITION_TRACKED_BIT|
                               XR_SPACE_LOCATION_ORIENTATION_VALID_BIT|XR_SPACE_LOCATION_POSITION_VALID_BIT;
        gvPublishBladeSample(*S,focused && S->inSamples!=samples &&
                              (hl.locationFlags&tracked)==tracked,epoch,center);
        gvWriteEnd(&S->poseSeq);
        LeadRec &r = leadRing[leadPos++ & 127]; r.t = target; r.e0 = S->eye[0];
        if(S->afwOn)afwTicketPairs.publish((u32)S->poseFrame,displayOrigin,S->eye,S->fov,
            {fs.predictedDisplayTime,target,(u32)S->texGen,(u32)S->renderEpoch});
      } else { gvWriteBegin(&S->poseSeq);S->poseValid=0;S->bladeHistory.count=0;publishInput();gvWriteEnd(&S->poseSeq); }
    });
}
static void sampleTurboFrame(xr_turbo::Ticket& next, XrTime previous, void*) {
    XrFrameWaitInfo wait{XR_TYPE_FRAME_WAIT_INFO};
    next.result=xrWaitFrame_(sess,&wait,&next.state);
    if(!xr_turbo::usable(next,previous))return;
    XrView eyes[2]={{XR_TYPE_VIEW},{XR_TYPE_VIEW}};
    XrSpaceLocation head{XR_TYPE_SPACE_LOCATION};
    bool originValid{},views{},headOk{};
    locateGamePose(next.state,next.target,next.origin,originValid,eyes,head,views,headOk);
    if(!views || !headOk){forgetBladePath();return;}
    if(g_symFov)symF(eyes);
    publishGamePose(next.state,next.target,next.origin,eyes,head,true,true,true);
    if(S->afwOn)afwPoseSignal.notify(g_pid);
    next.publishedUs=hostCpuUs();
}

// A wake requests another poll. Never reset an allocator or begin an
// XR frame on the strength of an event, including a stale notification.
static void afwAllocatorRetry(u64 previous,u64 required) {
    if(previous && S->afwOn && previous==ownVal[ring]) {
        // One process-lifetime auto-reset event, separate from shutdown,
        // readbacks and the game fence. No duplicate arm on a timeout.
        static const HANDLE wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        static u64 armed=0;
        if(wake && (armed==required ||
                     SUCCEEDED(ownFence->SetEventOnCompletion(required,wake)))) {
            armed=required;
            if(WaitForSingleObject(wake,1)!=WAIT_FAILED)return;
        }
    }
    Sleep(1);
}
static u64 hostAllocatorDeferrals = 0;

static void frame() {
    // Old, unselected source copies can finish while xrEndFrame blocks. Return
    // their completed leases before the next runtime wait (and on allocator
    // stall retries), so the game is not held behind another display interval.
    // retire preserves selected repeat/history images and all unfinished reads;
    // begin must remain after xrWaitFrame because it clears this selection.
    borrowed_images::retire();
    if(ownFence && afwHudReaders.pending())afwHudReaders.retire(*S,ownFence->GetCompletedValue());
    // Do not reset an allocator still executing after a slow GPU frame. Check
    // before xrWaitFrame/acquiring any images so no OpenXR frame is left open.
    static u64 priorAfwSignal=0;
    const u64 lastHostDone=ownFence ? ownFence->GetCompletedValue() : 0;
    if(ownFence && lastHostDone<ownVal[(ring+1)%3]) {
        ++hostAllocatorDeferrals;
        S->hostBeat=(LONG64)GetTickCount64();
        afwAllocatorRetry(priorAfwSignal,ownVal[(ring+1)%3]);
        return;
    }
    priorAfwSignal=0;
    static bool depthContinuous=false;
    const bool previousDepth=depthContinuous;
    depthContinuous=false;
    cleanImageCalls=true;
    const u64 frameCpuStart = hostCpuUs();
    XrFrameState fs{XR_TYPE_FRAME_STATE}; XrFrameWaitInfo fw{XR_TYPE_FRAME_WAIT_INFO};
    xr_turbo::Ticket early;
    XrResult waitResult;
    const bool haveEarly=turboPipeline.take(early);
    if(haveEarly && xr_turbo::badPrediction(early)) {
        forgetBladePath();
        cleanImageCalls=false;
        // This successful wait still owns a begin. The following normal begin
        // discards this empty frame (OpenXR xrBeginFrame); never submit stale time.
        XrFrameBeginInfo discard{XR_TYPE_FRAME_BEGIN_INFO};
        if(!ok(xrBeginFrame_(sess,&discard),"xrBeginFrame (bad Turbo prediction)"))return;
    }
    if(haveEarly && !xr_turbo::badPrediction(early)) { fs=early.state; waitResult=early.result; }
    else waitResult=xrWaitFrame_(sess, &fw, &fs);
    if (!ok(waitResult, "xrWaitFrame")) { forgetBladePath();Sleep(5); return; }
    const u64 frameWaitDone = hostCpuUs();
    afwHudReaders.afterWait(*S,ownFence);
    // A doubled reported period can also occur with frame generation disabled.
    // Report what xrWaitFrame returned; do not infer generated frames from it.
    {   static double base = 0; static int was = 0, told = 0; const double p = (double)fs.predictedDisplayPeriod / 1e6;
        if (p >= 2.0 && p <= 100.0) { if (base <= 0 || p < base) base = p; const int m = (int)(p / base + 0.5);
            if (m != was && told < 40) { told++; logf("FRAME PERIOD: xrWaitFrame reports %.2f ms = %d x shortest observed %.2f ms (bridge %s, vr_frame_generation %d; period alone does not establish generation)", p, m, base,
                render_bridge::active ? "active" : "inactive", render_bridge::cfg.frameGen); was = m; }
            // This is an observation of the runtime's reported period. SteamVR
            // can change it without active spacewarp; it is not a delivered-FPS
            // or generated-frame measurement (playbook FAIL-PERF-012).
            { static int half = 0; static u64 halfSince = 0, halfTotalMs = 0; static u32 halfTimes = 0; const int h = m >= 2 ? 1 : 0;
              if (h != half) { const u64 tn = GetTickCount64(); half = h;
                  if (h) { halfSince = tn; ++halfTimes; if (halfTimes <= 30 || halfTimes % 20 == 0) logf("RUNTIME PERIOD MULTIPLE: reported period %d x shortest observed (occurrence %u; does not establish spacewarp or delivered frame rate)", m,halfTimes); }
                  else { halfTotalMs += tn - halfSince; if (halfTimes <= 30 || halfTimes % 20 == 0) logf("RUNTIME PERIOD MULTIPLE: over after %.1f s (%.1f s in all this session, %u times)", (double)(tn - halfSince) / 1000.0, (double)halfTotalMs / 1000.0, halfTimes); } } } } }
    XrTime target{}; u32 displayOrigin{};
    bool originTimeValid{},views{},headOk{};
    XrView v[2]={{XR_TYPE_VIEW},{XR_TYPE_VIEW}};
    XrSpaceLocation hl{XR_TYPE_SPACE_LOCATION};
    locateGamePose(fs,target,displayOrigin,originTimeValid,v,hl,views,headOk);
    // 0.18.12 (docs/AFW_REVIEW_0_22_72.md 2.1): the late warp runs right before this frame's submit - its destination is the pose at THIS frame's display
    // time, not the game's (display time + the render lead, ~30 ms ahead: every translation of that over-prediction became stereo error in 0.18.8)
    XrView uiDisplayViews[2]={v[0],v[1]}; // retain lens FOV before render-only symmetry/overscan
    if (views) {   // 0.18.100 the headset's own eye angles, logged once and whenever they change (what xr_symmetric_fov widens, and how much of the symmetric image the lens shows)
        static float lastF[8] = {0, 0, 0, 0, 0, 0, 0, 0}; const float cf[8] = {v[0].fov.angleLeft, v[0].fov.angleRight, v[0].fov.angleUp, v[0].fov.angleDown, v[1].fov.angleLeft, v[1].fov.angleRight, v[1].fov.angleUp, v[1].fov.angleDown};
        bool ch = false; for (int i = 0; i < 8; i++) if (fabsf(cf[i] - lastF[i]) > 0.003f) ch = true;
        if (ch) { memcpy(lastF, cf, sizeof lastF); const float d = 57.29578f; float share[2];
            for (int e = 0; e < 2; e++) { const float tl = tanf(-cf[e * 4]), tr = tanf(cf[e * 4 + 1]), tu = tanf(cf[e * 4 + 2]), td = tanf(-cf[e * 4 + 3]); const float hw = fmaxf(tl, tr), hh = fmaxf(tu, td); share[e] = hw > 0.0f && hh > 0.0f ? 100.0f * (tl + tr) * (tu + td) / (4.0f * hw * hh) : 0.0f; }
            logf("VIEWS: the headset's own eye angles in degrees - left eye: left %.1f right %.1f up %.1f down %.1f | right eye: left %.1f right %.1f up %.1f down %.1f | xr_symmetric_fov %d%s: of a symmetric image the lens shows %.0f %% (left eye) / %.0f %% (right eye)",
                 -cf[0] * d, cf[1] * d, cf[2] * d, -cf[3] * d, -cf[4] * d, cf[5] * d, cf[6] * d, -cf[7] * d, g_symFov, g_symFov ? " (each eye is rendered with the wider half both ways)" : " (each eye is rendered with these angles)", share[0], share[1]); } }
    if (views && g_symFov) symF(v);
    XrView vd[2] = {v[0], v[1]}; bool viewsD = views;
    if (views && target != fs.predictedDisplayTime) { XrViewLocateInfo ld{XR_TYPE_VIEW_LOCATE_INFO}; ld.viewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO; ld.space=local; ld.displayTime = fs.predictedDisplayTime; XrViewState vs2{XR_TYPE_VIEW_STATE}; u32 n2 = 0; XrView t2[2] = {{XR_TYPE_VIEW}, {XR_TYPE_VIEW}};
        const XrResult lateResult=xrLocateViews_(sess, &ld, &vs2, 2, &n2, t2);
        viewsD = xr_pose_validity::views(lateResult,n2,vs2); if (viewsD) { obsLensViews(t2); vd[0] = t2[0]; vd[1] = t2[1]; uiDisplayViews[0]=t2[0];uiDisplayViews[1]=t2[1]; } }
    if (viewsD && g_symFov) symF(vd);
    if(!xr_turbo::publicationCurrent(early,focused && (!xin::ready || (!xin::profDirty && S->inActive)),views && headOk,target,displayOrigin)) {
        publishGamePose(fs,target,displayOrigin,v,hl,views,headOk,!early.publishedUs);
        if(S->afwOn)afwPoseSignal.notify(g_pid);
    }
    const u64 sampleTick=GetTickCount64();
    S->hostBeat = (LONG64)sampleTick;

    const u64 afwBeginAt=S->afwOn ? hostCpuUs() : 0;
    XrFrameBeginInfo fb{XR_TYPE_FRAME_BEGIN_INFO}; const XrResult beginResult=xrBeginFrame_(sess, &fb);
    const u64 afwBeginUs=afwBeginAt ? hostCpuUs()-afwBeginAt : 0;
    if (!ok(beginResult, "xrBeginFrame")) { if(turboRequested)turboPipeline.suspend(); return; }
    // From here every path reaches xrEndFrame with one projection layer (playbook ch07: never zero layers).
    static u32 presentedOrigin=0;static bool originWasValid=true;
    if(originTimeValid!=originWasValid || (originTimeValid && presentedOrigin!=displayOrigin)) {
        qPlaced=wPlaced=false;memset(leadRing,0,sizeof leadRing);leadPos=0;lastLeadFrame=~0u;
        afw::lastKey[0].ok=afw::lastKey[1].ok=false;depShown[0]=depShown[1]=DepShown{};
        render_bridge::reset();InterlockedExchange64(&S->nativeFgAccepted,0);
        presentedOrigin=displayOrigin;originWasValid=originTimeValid;
    }
    openShared(); openUi();
    openDeferredLayers();
    // Check once for both eyes. Plain native frames keep their original pose
    // and go to the headset while the first pair pipelines are being built.
    bool warpResourcesAvailable=firstPairPipelines.available();
    bool gameFresh = (u64)GetTickCount64() - (u64)S->gameBeat < 1500;
    if (texGen > 0 && (eyeSc[0].broken || eyeSc[1].broken)) { logf("eye swapchain broken -> rebuilding"); if(dropShared()) { failedGen = 0; openShared(); } }
    bool useGame = texGen > 0 && eyeSc[0].sc && eyeSc[1].sc && !eyeSc[0].broken && !eyeSc[1].broken && S->mode != GV_MODE_TEST;
    Chain *ch[2]; u32 idx[2] = {0, 0}; bool acq[2] = {};
    for (int e = 0; e < 2; e++) ch[e] = useGame ? &eyeSc[e] : &blank[e];
    // Candidates per eye: completed history entries of this generation (CPU check: never GPU-wait on the game).
    borrowed_images::begin();
    presentation_transition::Record transition{};LONG imageEpoch=0;
    const bool transitionRead=gvRead(&S->presentationSeq,[&]{imageEpoch=S->renderEpoch;transition=S->presentationTransition;});
    if(!transitionRead)imageEpoch=S->renderEpoch;
    static LONG priorEpoch=0;
    if(priorEpoch!=imageEpoch){afw::lastKey[0].ok=afw::lastKey[1].ok=false;priorEpoch=imageEpoch;}
    const bool afwColorReady=!g_eyeBlit || (eyeblit::tenBit(texFmt) &&
        eyeSc[0].fmt==DXGI_FORMAT_R8G8B8A8_UNORM_SRGB && eyeSc[1].fmt==eyeSc[0].fmt &&
        eyeblit::paperWhite>=40 && eyeblit::paperWhite<=1000);
    const float afwWhite=g_eyeBlit ? eyeblit::paperWhite : 0.0f;
    const auto afwFormat=eyeblit::tenBit(texFmt) ? DXGI_FORMAT_R10G10B10A2_UNORM : texFmt;
    const bool lateAllowed=S->afwOn && g_afwLatePickUs && useGame && gameFresh && gameFence && views && headOk &&
        originTimeValid && fs.shouldRender && focused && beginResult==XR_SUCCESS && !haveEarly && warpResourcesAvailable &&
        dtex[0] && afwColorReady && !S->content[2] && transitionRead && !transition.phase;
    afw_late_pick::Context lateContext{(u32)texGen,(u32)imageEpoch,displayOrigin,(S->afwDebug&16)!=0};
    u32 waitedTicket=0;
    if (lateAllowed) {
        const u32 limit=afw_late_pick::budget(g_afwLatePickUs,fs.predictedDisplayPeriod,frameWaitDone-frameCpuStart);
        if (limit) waitedTicket=latepick::waitForDue(lateContext,frameWaitDone,limit,fs.predictedDisplayTime,fs.predictedDisplayPeriod);
    } else if (latepick::history.ticket) {latepick::history={};latepick::wake={};}
    Shown cand[2][3]; u64 done = gameFence ? gameFence->GetCompletedValue() : 0;
    // Inspect metadata without claiming GPU images in every rendering mode.
    // The chosen native pair or independent eye is borrowed and revalidated below.
    u32 observedFrame[2][3]{};
    wait_trace::Snapshot sampled{sampleTick,frameWaitDone,done,lastHostDone,0,u32(texGen),0};
    auto readCandidate = [&](int e,int b,Shown &o) {
        GvSlot sl{}; GvSlotX sx{}; u32 sourceEpoch=0,sourceOrigin=0; GvSlot &src = S->slot[e][b]; o = Shown{};
        u32 reservedTex=GV_TEXCOUNT;
        if(!gvRead(&src.seq,[&]{reservedTex=src.tex;}) || reservedTex>=GV_TEXCOUNT) return;
        u32 sourceSeq=0;
        bool got = gvRead(&src.seq, [&] { sourceSeq=(u32)src.seq; sl.tex = src.tex; sl.gen = src.gen; sl.fence = src.fence; sl.frame = src.frame; sl.pose = src.pose; memcpy(sl.fov, src.fov, 16); sl.flags = src.flags; sl.ticket = src.ticket; sl.dW = src.dW; sl.dH = src.dH; sl.dFrame = src.dFrame; sl.dNear = src.dNear; sx = S->slotX[e][b];if(sl.flags&GV_SLOT_CUT_VALID)o.surface=S->surface[e][b];sourceEpoch=S->slotEpoch[e][b];sourceOrigin=S->slotLocalOrigin[e][b]; });
        if (got && sl.tex==reservedTex && sl.fence && sl.fence <= done && (LONG)sl.gen == texGen && sl.tex < GV_TEXCOUNT && tex[sl.tex]) { o.source={u32(e),u32(b),sourceSeq,sl.gen,sourceEpoch,sl.frame,sl.tex,sl.fence,sourceOrigin};o.valid = true;o.epoch=sourceEpoch;o.localOrigin=sourceOrigin; o.tex = sl.tex; o.frame = sl.frame; o.fence = sl.fence; o.pose = sl.pose; memcpy(o.fov, sl.fov, 16); o.flags = sl.flags; o.ticket = sl.ticket; o.dW = sl.dW; o.dH = sl.dH; o.dFrame = sl.dFrame; o.dNear = sl.dNear; o.raw = sx.raw; memcpy(o.ancO, sx.ancO, 12); memcpy(o.ancL, sx.ancL, 36); o.ancOk = sx.ancOk; o.rebFrame = sx.rebFrame; o.imgPose = sl.pose; memcpy(o.imgFov, sl.fov, 16); o.imgFrame = sl.frame; o.imgFlags = sl.flags; o.imgTicket = sl.ticket; o.grip[0] = sx.grip[0]; o.grip[1] = sx.grip[1]; o.gripOk = sx.gripOk;o.handsStill=sx.gripPad!=0; o.mvW = sx.mvW; o.mvH = sx.mvH; o.mvFrame = sx.mvFrame; o.guideMs = sx.guideMs; memcpy(o.guideJitter,sx.guideJitter,sizeof o.guideJitter); o.guideJitterValid=sx.guideJitterValid!=0; o.guideCutSerial=sx.guideCutSerial; }
        o.valid=xr_local_origin::image(o.valid,(o.flags&GV_SLOT_FLAT)!=0,o.localOrigin,displayOrigin,originTimeValid);
        if(got&&sl.tex==reservedTex){
            observedFrame[e][b]=sl.frame;
            sampled.consider(sl.gen,sl.fence,sl.frame);
        }
    };
    for(int e=0;e<2;++e)for(int b=0;b<3;++b)readCandidate(e,b,cand[e][b]);
    // The host fence value is sampled on allocator entry before xrWaitFrame.
    // The eye-copy value is the later gameFence observation already used above.
    copyMonitor.sample(useGame && gameFresh && gameFence && ownFence && focused && fs.shouldRender &&
        headOk && beginResult==XR_SUCCESS && waitResult==XR_SUCCESS ? sampled : wait_trace::Snapshot{});
    for(int e=0;e<2;e++) shown[e].valid=xr_local_origin::image(shown[e].valid,(shown[e].flags&GV_SLOT_FLAT)!=0,shown[e].localOrigin,displayOrigin,originTimeValid);
    for(int e=0;e<2;e++) if(shown[e].valid) {
        // A seqlock read can miss during an anchor refresh. A continuously held
        // lease proves these pixels were not recycled; retain the known image.
        if(!borrowed_images::owns(shown[e].tex)) shown[e].valid=false;
    }
    // xr=4 synchronized stereo (0.7, BUG-25): both eyes of a pair carry the same frame tag; show only the newest
    // COMPLETE pair, never pair k+1's left eye with pair k's right eye (that mix is what AFR looks like).
    Shown pick[2] = {shown[0], shown[1]};
    // An A-only reconstruction has no native backing for this eye.
    for(auto& p:pick) if(p.afwSyntheticOnly) p=Shown{};
    for(auto &p:pick) if(p.valid && !borrowed_images::take(p.tex)) p.valid=false;
    for(auto &p:pick) if(p.valid) afw_source_view::restoreNative(p);
    // 0.17.0 AFW: each eye image is its own moment - every eye's newest; the newest of the two is shown in its eye and warped into the other
    GvPose afwImageDst{}; bool afwImageIssued=false;
    int afwA = -1; GvPose afwDst{}, afwDst3{};   /* 0.18.55 afwDst3: resolve 3's target from A's own published pose (pick[a].pose may be last frame's late-warp destination) */
    // 0.18.12 rubric 3.4: the warp maps the whole eye image; a letterboxed picture (content[2] != 0: bars inside the image) would be warped bars and
    // all into a wrong frustum - refused (each eye then shows its own newest image), logged on each change
    const bool letterbox = S->content[2] != 0; { static int lw = -1; if ((int)letterbox != lw && S->afwOn) { lw = (int)letterbox; if (letterbox) logf("AFW: the picture is letterboxed inside the eye image (%d,%d %dx%d) - no warp while it is (each eye shows its own newest image)", S->content[0], S->content[1], S->content[2], S->content[3]); else logf("AFW: the picture fills the eye image again - warp on"); } }
    afw::katanaHeld = S->swordHeldMs && (u32)((u32)GetTickCount64() - (u32)S->swordHeldMs) < 250u;   // 0.18.12 the katana's own fire may attach within 2 m
    // Selecting flat AFW images must not initialize the reconstruction pipelines.
    // While the AFW worker owns its PSOs, continue showing complete menu
    // or native pairs. Alternate phases share pair tags despite being from
    // different instants. Neither may replace just one eye of the menu.
    const bool afwPreparing=first_afw::device && !warpResourcesAvailable && S->mode==4;
    if(afwPreparing)for(auto& eye:cand)for(auto& image:eye)
        if(!(image.flags&(GV_SLOT_FLAT|GV_SLOT_THEATER|GV_SLOT_NATIVE)))image.valid=false;
    const bool afwWant = S->afwOn && useGame && views && dtex[0] && afwColorReady && !afwPreparing;
    if (afwWant && g_eyeBlit) {
        static bool told=false;
        if(!told) { told=true; logf("AFW: HDR10 resolve to linear Rec.709, paper white %.1f nits", afwWhite); }
    }
    // Independent native source selection: the same ownership checks as a
    // native pair, retaining each mode's existing freshness/anchor preference.
    if(afwWant || S->mode!=4)for(int e=0;e<2;++e) {
        native_candidate::selectIndependent(S,(u32)texGen,(u32)imageEpoch,cand[e],pick[e],
            [&](const Shown &candidate,const Shown &selected) {
                return afwWant ? afw_history::prefer(candidate,selected,(u32)imageEpoch) :
                    candidate.valid && (!selected.valid || candidate.fence>selected.fence);
            },borrowed_images::take,borrowed_images::owns,borrowed_images::dropUnread,
            [&](int b,const Shown &old,Shown &next) {
                // AFW rebases old eye poses just before publishing a new frame.
                // One such write between discovery and borrow must not lose a
                // completed frame. Read a full new snapshot, never patch the
                // sequence of stale metadata or reuse a failed image claim.
                if(!afwWant || !old.ancOk || !old.imgTicket || !(old.imgFlags&GV_SLOT_CUT_VALID) ||
                   (old.imgFlags&(GV_SLOT_NATIVE|GV_SLOT_FLAT|GV_SLOT_THEATER)) ||
                   !old.dW || !old.dH || old.dFrame!=old.imgFrame) return false;
                readCandidate(e,b,next);
                auto expected=old.source;
                expected.seq+=2; // Exactly one seqlock publication, including wrap.
                const u32 advance=next.rebFrame-old.rebFrame;
                return next.valid && native_candidate::same(expected,next.source) && next.ancOk &&
                    advance && advance<=4 && old.imgTicket==next.imgTicket && old.imgFlags==next.imgFlags &&
                    old.guideCutSerial==next.guideCutSerial && old.dFrame==next.dFrame &&
                    old.dW==next.dW && old.dH==next.dH && old.dNear==next.dNear;
            });
    }
    if (afwWant) {
        // A display record may describe a synthetic view. Source selection must
        // start with the native texture's identity, including repeated frames.
        // A completed image can acquire newer anchor metadata without a new
        // texture fence. Refresh equal-fence records under their slot seqlock.
        // 0.18.26 afw_fixed_eye 1 (docs/AFW_VIDEOS_20261102_1318.md 3.1): the game renders the LEFT eye every tick - it is always the source and always shown
        // native; the right eye is always the warp (its own images, if any, are old and never used: B's age limit drops them)
        // The producer publishes the live mode every tick. An INI value of
        // one must not override Ctrl+Alt+A when it restores alternating eyes.
        const bool fixedEye = (S->afwDebug & 16) != 0;
        if(fixedEye!=lateContext.fixedEye){lateContext.fixedEye=fixedEye;waitedTicket=0;}
        // 0.18.50 (tstat run afw3B 2026-11-05: fixed eye built the other eye 0 times all session, "the game made 0 new eye images"): the right eye's newest
        // image under the fixed eye is whatever it got last - the title screen's flat image - and its theatre / flat flags refused AFW for the whole session.
        // Under the fixed eye only the left eye's own image decides
        const int a=afw_input::source(pick,(u32)imageEpoch,fixedEye);
        if (a>=0) {
            const u32 t = pick[a].tex;
            if (warpResourcesAvailable && !letterbox && dtex[t] && pick[a].dFrame == pick[a].frame && pick[a].dW && pick[a].dH && afw::init(eyeSc[0].fmt,eyeblit::tenBit(texFmt))) { afwA = a; { const float qa[4] = {v[a].pose.orientation.x, v[a].pose.orientation.y, v[a].pose.orientation.z, v[a].pose.orientation.w}, pa[3] = {v[a].pose.position.x, v[a].pose.position.y, v[a].pose.position.z};
                  const float qb[4] = {v[1 - a].pose.orientation.x, v[1 - a].pose.orientation.y, v[1 - a].pose.orientation.z, v[1 - a].pose.orientation.w}, pb[3] = {v[1 - a].pose.position.x, v[1 - a].pose.position.y, v[1 - a].pose.position.z};
                  afwDst = afw::otherEye(pick[a].pose, qa, pa, qb, pb); afwDst3 = afw::otherEye(pick[a].imgPose, qa, pa, qb, pb);
                  // Only the source-time warp targets the original stereo pair.
                  // A late warp always targets the newest display-time views.
                  const Shown& src=pick[a];
                  if(!(g_afwLate && !(S->afwDebug&8) && viewsD)) {
                      const auto* pair=afwTicketPairs.find(src.imgTicket,src.localOrigin,a,src.raw,(const float*)&v[1-a].fov);
                      if(pair) {
                          const auto& from=pair->eye[a];const auto& to=pair->eye[1-a];
                          // Stabilize both source-pose conventions on repeats
                          // (phoennx, afw-warp-reuse). Keep the exact ticket
                          // and the projected drift bound for real IPD changes.
                          const bool own=g_afwResolve==3 || g_srcOwn1;
                          auto& targetPose=own ? afwDst3 : afwDst;
                          const auto& sourcePose=own ? src.imgPose : src.pose;
                          const auto issued=afw::otherEye(sourcePose,from.q,from.p,to.q,to.p);
                          if(afw_ticket_pair::subpixel(issued,targetPose,pair->fov[1-a],src.dNear,eyeSc[1-a].w,eyeSc[1-a].h)) {
                              targetPose=issued;
                              afwImageDst=to; afwImageIssued=true;
                          }
                      }
                  } }
            }
            else { afw::nSkips++; S->hostAfwSkips++; pres::refuse[letterbox ? 0 : !dtex[t] ? 1 : pick[a].dFrame != pick[a].frame ? 2 : 3]++; } } else pres::refuse[4]++; }   /* 0.18.72 A: why no eye is AFW's this present */
    // AFW advances one eye at a time. Pick the native ticket of A, never
    // the displayed left eye (which may be an older image or a synthetic view).
    static afw_late_pick::Context lastAfwContext{};
    static u64 lastAfwFence=0;
    static int lastAfwEye=-1;
    if(afwA<0 && latepick::history.ticket){latepick::history={};latepick::wake={};}
    if(afwA<0 || !lastAfwContext.same(lateContext)){
        lastAfwFence=0;lastAfwEye=-1;afw::tk.last=0;
        lastAfwContext=lateContext;
    }
    const bool afwFresh=afwA>=0 && pick[afwA].fence!=lastAfwFence;
    if(afwFresh){
        const Shown& src=pick[afwA];
        if(lateAllowed){
            if(waitedTicket && src.imgTicket && u32(src.imgTicket-waitedTicket)<0x80000000u)++latepick::adopted;
            latepick::history.note(lateContext,src.imgTicket,(u32)S->poseFrame,hostCpuUs(),src.fence);
        }
        ++afw::nNative;
        if(lastAfwEye==afwA)++afw::nRepeat;
        lastAfwFence=src.fence;lastAfwEye=afwA;
        afw::noteTicket(src.imgTicket,(u32)S->poseFrame);
    }
    if (afwWant) {} else if (S->mode == 4) {
      // Native stereo discovers metadata without monopolising all six destinations,
      // whether frame generation is enabled or not.
      // Try at most three complete candidates; keep the already owned displayed
      // pair if writers invalidate every snapshot.
      for(int admission=0;admission<3;++admission){
        int bl = -1, br = -1;
        for (int b = 0; b < 3; b++) for (int b2 = 0; b2 < 3; b2++)
            if (cand[0][b].valid && cand[1][b2].valid && cand[0][b].frame == cand[1][b2].frame && cand[0][b].epoch==cand[1][b2].epoch && cand[0][b].epoch==(u32)imageEpoch && (bl < 0 || (int)(cand[0][b].frame - cand[0][bl].frame) > 0)) { bl = b; br = b2; }
        // Prefer the earliest available native pair over skipping it for the newest.
        // DLSS motion is relative to that preceding game frame; dropping an
        // available pair forces the bridge to discard/prime history again.
        const u32 prevGuide = render_bridge::previousFrame[0];
        if (render_bridge::active && render_bridge::cfg.guided() && prevGuide && prevGuide == render_bridge::previousFrame[1] && bl >= 0 &&
            (cand[0][bl].flags & GV_SLOT_NATIVE) && !(cand[0][bl].flags & (GV_SLOT_FLAT | GV_SLOT_THEATER))) {
            for (int l=0;l<3;++l) for(int r=0;r<3;++r)
                if(cand[0][l].valid && cand[1][r].valid && cand[0][l].epoch==(u32)imageEpoch && cand[1][r].epoch==(u32)imageEpoch && cand[0][l].frame == cand[1][r].frame &&
                   render_policy::preferGuidedPair(cand[0][l].frame,cand[0][bl].frame,prevGuide,shown[0].valid?shown[0].frame:prevGuide) &&
                   (cand[0][l].flags & GV_SLOT_NATIVE) && (cand[1][r].flags & GV_SLOT_NATIVE)) { bl=l; br=r; }
        }
        if (bl >= 0 && (!shown[0].valid || !shown[1].valid || shown[0].frame != shown[1].frame || (int)(cand[0][bl].frame - shown[0].frame) >= 0)) {
            const native_candidate::Snapshot pair[2]={cand[0][bl].source,cand[1][br].source};
            if(!native_candidate::borrowPair(S,(u32)texGen,pair,
                    borrowed_images::take,borrowed_images::owns,borrowed_images::dropUnread)){
                cand[0][bl].valid=cand[1][br].valid=false;continue;
            }
            if (!shown[0].valid || cand[0][bl].frame != shown[0].frame || cand[1][br].frame != shown[1].frame) S->hostPairs++;
            pick[0] = cand[0][bl]; pick[1] = cand[1][br];
            leadNote(fs.predictedDisplayTime, pick[0]);
            // Acquire and revalidate both images before any diagnostic I/O.
            // A file flush between candidate discovery and borrow allowed the
            // producer to replace the very pair named by the old diagnostic.
            if(render_bridge::active && render_bridge::cfg.guided() && prevGuide &&
               (pick[0].flags&GV_SLOT_NATIVE) && int32_t(pick[0].frame-prevGuide)>2) {
                static u32 lastGap=0;static unsigned reported=0;
                if(lastGap!=pick[0].frame && reported<8){lastGap=pick[0].frame;++reported;
                    logf("OFXR pair selection gap: previous %u acquired %u GPU completed %llu shown %u/%u; slot frames L %u/%u/%u R %u/%u/%u",
                         prevGuide,lastGap,(unsigned long long)done,shown[0].frame,shown[1].frame,
                         observedFrame[0][0],observedFrame[0][1],observedFrame[0][2],
                         observedFrame[1][0],observedFrame[1][1],observedFrame[1][2]);
                }
            }
        }
        break;
      }
    }
    // AFW -> theatre. A synthetic eye has no native picture of this moment.
    // Reuse only an intact, previously submitted pair during the short gap
    // before a complete screen arrives. Fades and loss of focus take priority.
    const auto afwHandoffAllowed=[&](){
        return focused && fs.shouldRender && views && viewsD && headOk && originTimeValid &&
            beginResult==XR_SUCCESS && waitResult==XR_SUCCESS && useGame && gameFresh &&
            S->mode==4 && S->imagesOk && S->texGen==texGen && !render_bridge::active &&
            !first_steps_host::room.active && !fx::fade && fx::transition.request==(u32)S->sceneFadeRequest &&
            S->sceneFadeRequest==S->sceneFadeApplied;
    };
    const bool afwHold=afwA<0 && afwPrevious.display && afwPrevious.select(afwHandoffAllowed(),
        S->afwOn!=0,fs.predictedDisplayTime,(u32)texGen,(u32)imageEpoch,displayOrigin,
        local,eyeSc,shown,pick,borrowed_images::owns);
    if(afwHold && !afwPrevious.depthOk(depSc))depShown[0]=depShown[1]=DepShown{};
    // A world0-only cinematic bridge is presentation reuse, not a fresh render
    // from the new epoch. Keep the released image/pose and its owned lease; a
    // genuine new native pair always wins and all guide histories still retire.
    static presentation_transition::Host presentationState;
    const bool presentationHold=presentationState.select(transition,transitionRead,
        useGame && gameFresh && render_bridge::active && render_bridge::configuredMultiplier==2 && S->mode==4 && !S->afwOn,
        GetTickCount64(),(u32)imageEpoch,(u32)texGen,displayOrigin,originTimeValid,
        ch[0]->everReleased,ch[1]->everReleased,shown,pick,borrowed_images::owns,GV_SLOT_NATIVE,GV_SLOT_FLAT|GV_SLOT_THEATER) || afwHold;
    if(presentationHold && !afwHold) { static u32 last=0,told=0; if(last!=transition.serial) { last=transition.serial;
        if(told++<8)logf("OFXR scene bridge: reused native frame %u, epoch %u -> %u; fixed deadline %llu (no fresh color/guides)",
            shown[0].frame,transition.fromEpoch,transition.epoch,(unsigned long long)transition.deadlineMs); } }
    for(const auto &p:pick) if(p.valid) borrowed_images::use(p.tex,true);
    // Return prior unused GPU-complete images BEFORE UI acquisition/command
    // preparation. Every route borrowed only its selected source images.
    // Selected history and unfinished GPU reads retain their leases.
    borrowed_images::retire();
    // v7 UI layer: newest completed UI image of this generation, from (about) the frame the eyes show
    Shown uiPick{}; u32 uiFlags = 0;
    activity_ui::Canvas choice{};
    GvShared::WuiSpace choiceSpace{};u32 choiceOrigin=UINT32_MAX;
    const bool afwHudMode=S->afwOn!=0;
    afw_hud::Sample afwUi{};
    const bool hudOpen=!afwHold && useGame && S->uiGen==uiGenOpen && uiSc.sc && !uiSc.broken;
    if(hudOpen && afwHudMode && originTimeValid){
        const int a=afw_hud::source(pick,afwA,(u32)imageEpoch,displayOrigin);
        if(a>=0){
            const auto& scene=pick[a];
            afwUi=afwHudReaders.select(*S,uiTex,(u32)uiGenOpen,done,(u32)imageEpoch,displayOrigin,
                                       afw_frame::actual(scene.frame,scene.flags),scene.fence);
            if(afwUi.fence) {
                uiPick.valid=true;uiPick.tex=afwUi.tex;uiPick.frame=afwUi.frame;
                uiPick.fence=afwUi.fence;uiFlags=afwUi.flags;
                if(uiFlags&GV_UI_ACTIVITY){choice.pose=r3m::P(afwUi.pose);choice.width=afwUi.width;choice.height=afwUi.height;}
            }
        }
    }
    if (hudOpen && !afwHudMode) for (int b = 0; b < GV_UITEX; b++) {
        GvSlot sl{}; GvSlot &src = S->ui[b];
        bool got = gvRead(&src.seq, [&] { sl.tex = src.tex; sl.gen = src.gen; sl.fence = src.fence; sl.frame = src.frame; sl.flags = src.flags;
            if(sl.flags&GV_UI_ACTIVITY){sl.pose=src.pose;sl.fov[0]=src.fov[0];sl.fov[1]=src.fov[1];}
        });
        if (got && afw_hud::ordinary(src.uiAccess,(u32)uiGenOpen) && sl.fence && sl.fence <= done && (LONG)sl.gen == uiGenOpen && sl.tex < GV_UITEX && uiTex[sl.tex] && (!uiPick.valid || (int)(sl.frame - uiPick.frame) > 0)) { uiPick.valid = true; uiPick.tex = sl.tex; uiPick.frame = sl.frame; uiPick.fence = sl.fence; uiFlags = sl.flags;
            if(uiFlags&GV_UI_ACTIVITY){choice.pose=r3m::P(sl.pose);choice.width=sl.fov[0];choice.height=sl.fov[1];}
        }
    }
    if(!afwHudMode && uiPick.valid &&
       !afwHudReaders.holdLegacy(*S,(u32)uiGenOpen,uiPick.tex,uiPick.frame,uiPick.fence)){
        uiPick={};uiFlags=0;
    }
    // Read the map for the chosen image only. A torn map never inherits the
    // preceding texture's pose or an unrelated activity's room placement.
    if(uiFlags&GV_UI_ACTIVITY) {
        auto &ws=S->wui[uiPick.tex]; u32 fr=0;
        if(!gvRead(&ws.seq,[&]{fr=ws.frame;choiceSpace=S->wuiSpace[uiPick.tex];
                             choiceOrigin=S->wuiLocalOrigin[uiPick.tex];}) ||
           fr!=uiPick.frame || choiceSpace.frame!=fr || choiceSpace.epoch!=(u32)imageEpoch ||
           choiceOrigin!=displayOrigin || !originTimeValid || !activity_ui::usable(choice.pose) ||
           !(choice.width>0 && choice.height>0 && std::isfinite(choice.width+choice.height)))
            uiFlags=0;
    }
    static u32 fgFrame = 0; static u64 fgFrameAt = 0;
    const u64 fgNow = GetTickCount64();
    if (pick[0].valid && pick[0].frame != fgFrame) { fgFrame = pick[0].frame; fgFrameAt = fgNow; }
    bool fgGuides = true;
    if (render_bridge::cfg.guided()) for (int e = 0; e < 2; ++e) {
        const Shown &g = pick[e];
        fgGuides &= afw_history::current(g,(u32)imageEpoch) && g.tex < GV_TEXCOUNT && mtex[g.tex] && dtex[g.tex] && g.dW && g.dH &&
            g.guideJitterValid && render_policy::guidesMatch(g.frame, g.dFrame, g.mvFrame, g.mvW, g.mvH, g.guideMs);
    }
    const bool fgNative = pick[0].valid && pick[1].valid && (pick[0].flags & GV_SLOT_NATIVE) && (pick[1].flags & GV_SLOT_NATIVE) && pick[0].frame == pick[1].frame;
    const bool fgFlat = !pick[0].valid || (pick[0].flags & (GV_SLOT_FLAT | GV_SLOT_THEATER));
    const bool fgContext = render_policy::nativeFg(render_bridge::requested, fgNative, S->afwOn != 0, fgFlat, gameFresh && useGame);
    captureScheduling(fgContext);
    const auto unchangedEye = [&](int e) {
        return shown[e].valid && pick[e].valid && shown[e].epoch == (u32)imageEpoch &&
            pick[e].epoch == shown[e].epoch && pick[e].frame == shown[e].frame &&
            pick[e].fence == shown[e].fence && pick[e].tex == shown[e].tex &&
            pick[e].guideCutSerial == shown[e].guideCutSerial;
    };
    // Native color identity does not expire with motion guides. Until the
    // producer heartbeat expires, an unchanged pair remains the same endpoint;
    // recopying it after250ms would manufacture fresh OFXR captures during a stall.
    // v994's repeated-capture branch uses retained color with zero scene motion,
    // before new guided synthesis. Publication/retirement keep their250ms bound.
    const bool fgRepeat = presentationHold || render_policy::repeatNativeFg(render_bridge::cfg.frameGen, fgContext && render_bridge::active,
        fgGuides, fgNow - fgFrameAt < 250, ch[0]->everReleased, ch[1]->everReleased,
        unchangedEye(0), unchangedEye(1),
        render_bridge::previousFrame[0] == pick[0].frame && render_bridge::previousFrame[1] == pick[1].frame);
    // A repeat is not a new optical endpoint or a new guided frame. Re-submit
    // the prior released pair and its original pose without recapturing it.
    // The flat cinema panel references the last released eye-0 image in both
    // eyes. Resubmit its normal quad and overlays without dirtying an XR image
    // again when the entire previously released source pair is identical.
    // Hidden UI only needs a separate image while a consumer is present.
    // Starting recording on a static map must still acquire the spare eye.
    constexpr u32 menuBits=GV_SLOT_FLAT|GV_SLOT_THEATER;
    const bool obsMenu=useGame && gameFresh && obsMaxLayers>=4 && pick[0].valid &&
        (pick[0].flags&menuBits)==menuBits && obsNeedsPicture(GetTickCount64());
    const bool reuseTheatre=useGame&&gameFresh&&!presentationHold&&!render_bridge::active&&afwA<0&&
        (!obsMenu || obsScreen.matches(pick[0],texGen)) &&
        theatre_surface::reusable(shown,pick,(u32)imageEpoch,GV_SLOT_FLAT|GV_SLOT_THEATER,
            ch[0]==&eyeSc[0]&&ch[0]->everReleased&&!ch[0]->broken,
            ch[1]==&eyeSc[1]&&ch[1]->everReleased&&!ch[1]->broken);
    if(reuseTheatre)S->hostReused+=2;
    else if(!fgRepeat)for(int e=0;e<2;++e)acq[e]=acquire(*ch[e],idx[e]);
    const bool fgPublish = !presentationHold && fgContext && fgGuides && acq[0] && acq[1] && fgNow - fgFrameAt < 250;
    // New color with missing guides must not resolve to an old publication
    // still associated with the same recycled XR image.
    if ((presentationHold || render_policy::retireGuides(fgContext,fgNow-fgFrameAt<250,fgGuides,acq[0],acq[1])) &&
        (render_bridge::previousFrame[0] || render_bridge::previousFrame[1])) render_bridge::reset();

    const bool uiFresh = uiPick.valid && (afwHudMode || (pick[0].valid && (int)(uiPick.frame - pick[0].frame) >= -3)) &&
        (uiFlags & (GV_UI_HEAD | GV_UI_WORLD | GV_UI_FULL));
    const auto latePair = aer_pair_reprojection::policy(S->mode==4,S->afwOn!=0,fgContext,pick,
        (u32)imageEpoch,GV_SLOT_NATIVE,GV_SLOT_FLAT|GV_SLOT_THEATER);
    // Use the single-sample pair shader only for complete HDR pairs. The
    // full AFW resolve and cross-eye fill still expect SDR encoded color.
    const bool pairColorReady = !g_eyeBlit || (latePair.complete && !g_pairLateFill &&
        eyeblit::tenBit(texFmt) && eyeSc[0].fmt == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB &&
        eyeSc[1].fmt == eyeSc[0].fmt);
    if (warpResourcesAvailable && latePair.complete && gameFresh && useGame &&
        pairColorReady && g_pairLate && eyeSc[0].sc && eyeSc[0].fmt==eyeSc[1].fmt &&
        !afw::tried && firstPairPipelines.begin((unsigned)eyeSc[0].fmt,!g_pairLateFill,buildFirstPairPipelines)) {
        warpResourcesAvailable=false;
    }
    const bool skipTheatreHud = theatreHudUnused(useGame,gameFresh,pick[0].valid,pick[0].flags,shown[0].valid,shown[0].flags);

    const bool afwInteractive=afwHudMode && (afwA>=0 || afwUi.fence) && useGame && gameFresh &&
        originTimeValid && headOk && focused && !fgContext && !fgFlat && !presentationHold && !skipTheatreHud;
    wrist::decide(hl.pose,headOk,uiSc.w,uiSc.h,
        afwInteractive && !(uiFlags&(GV_UI_INTACT|GV_UI_FULL)),(u32)imageEpoch);
    // 29 Nov (owner: "Can you tell if subtitles are on screen and just not display the wrist health/cut it out from the hud??"): the game DLL marks
    // a HUD image that holds the game's subtitles (GV_UI_SUBS). For it the wrist rectangle is neither copied to the forearm nor cut out of the panel:
    // a long line that reaches it stays whole, on the panel
    const bool subsUp = (uiFlags & GV_UI_SUBS) != 0;
    const bool intactHud = (uiFlags & GV_UI_INTACT) != 0;
    // The host can be several frames behind the game. Use the selected slot,
    // even during subtitle gaps or while displaying a repeated scene frame.
    if (intactHud || (uiFlags & GV_UI_FULL)) { wrist::shownNow = wrist::cutNow = false; S->wristHostOn = 0; }
    const bool hideRoomPanel = wrist::panelAtHead && wrist::on && !wrist::headNow && !subsUp && !intactHud;
    { static bool was = false; static u64 at = 0; const u64 tn = GetTickCount64(); if (subsUp != was && tn - at > 5000) { at = tn; logf("wrist HUD: subtitles %s - the health %s", subsUp ? "are up" : "are gone", subsUp ? "stays on the HUD panel (not cut out, not on the wrist)" : "is back on the wrist"); } was = subsUp; }
    // With the room panel hidden, only extracted pieces can consume the atlas.
    // Require a positive empty record for this precise UI frame. Any racing
    // metadata, new generation or transition uses the ordinary composition path.
    const bool nativeRoom=fgNative && !fgContext && !render_bridge::active && !render_bridge::requested &&
        !S->afwOn && afwA<0 && useGame && gameFresh && headOk && S->mode==4 && !reuseTheatre &&
        acq[0] && acq[1] && !(pick[1].flags & (GV_SLOT_FLAT|GV_SLOT_THEATER)) &&
        !(uiFlags & GV_UI_NOPANEL) && !hideRoomPanel;
    bool emptyAtlas=false;
    if ((fgContext || nativeRoom) && uiFresh && !skipTheatreHud && !presentationHold && !fgFlat &&
        (uiFlags & GV_UI_WORLD) && !(uiFlags & (GV_UI_FULL|GV_UI_HEAD|GV_UI_SUBS|GV_UI_INTACT)) &&
        !wrist::shownNow &&
        shown[0].valid && shown[1].valid && !((shown[0].flags|shown[1].flags)&(GV_SLOT_THEATER|GV_SLOT_FLAT))) {
        auto &parts=S->wui[uiPick.tex]; u32 partFrame=0,partCount=0;
        emptyAtlas = !S->wuiOn || (gvRead(&parts.seq,[&]{partFrame=parts.frame;partCount=parts.n;}) &&
            partFrame==uiPick.frame && !partCount);
    }
    const u64 ovNow=GetTickCount64();
    const bool hiddenAtlas=emptyAtlas && (hideRoomPanel || (uiFlags & GV_UI_NOPANEL));
    // The runtime keeps the last released swapchain image. On a repeated eye
    // pair reuse its pixels only when the source and EVERY crop are unchanged.
    // This native/FG path still redraws subtitles and cinematics. Wrist and bar pixels
    // have a separate ownership check below. Their poses stay live.
    static render_policy::HudStamp priorHud;
    static XrSwapchain priorHudChain=XR_NULL_HANDLE;
    render_policy::HudStamp hudStamp{};
    if(emptyAtlas && !hiddenAtlas && uiSc.rtv && (render_bridge::active || nativeRoom)){
        hudStamp={uiPick.fence,(u32)uiGenOpen,(u32)imageEpoch,uiPick.frame,uiPick.tex,uiFlags,
                  fx::hurtNow(ovNow),wrist::cutNow && (!(wrist::mode&1) || (wrist::sc.sc&&!wrist::sc.broken))};
        if(hudStamp.cut)memcpy(hudStamp.wrist,wrist::px,sizeof hudStamp.wrist);
    }
    // A native repeat still needs both eye warps. Its separate room HUD
    // may reuse identical pixels if the mirror has no request outstanding.
    // A request arriving afterwards waits for the next coherent HUD+eyes.
    const bool nativeHudRepeat=nativeRoom && hudStamp.fence && unchangedEye(0) && unchangedEye(1) &&
        spectator_host::hudIdle();
    const bool reuseRoom=(fgRepeat || nativeHudRepeat) && uiSc.everReleased &&
        priorHudChain==uiSc.sc && hudStamp.matches(priorHud);

    // In combat, even a single enemy bar or a visible wrist used to force
    // a full-resolution HUD draw and all its copies on every repeated pair.
    // AFW changes the fresh scene eye every render, but its independent HUD
    // is sampled only on the left. Reuse the last successfully released XR
    // image for that exact atlas and cut list, even while the eyes advance.
    // AFW cinema uses the whole protected image (bars, fades, subtitles).
    // There are no wrist or world crops to read. The image stamp includes its
    // exact fence and flags. Projection, panel layout and pose stay per-submit.
    // A theatre-off AFW pause/title is another intact image. Keep the
    // exact flags in partsStamp so its opaque black never aliases gameplay.
    const u32 bareFlags=uiFlags&~(GV_UI_SUBS|GV_UI_AFW_PAUSE);
    // A complete Haiku or spring canvas also has no cutouts. uiFlags is
    // cleared above if this submit has no valid activity map. Only the
    // pixels survive a repeat. Scene matching and placement still run below.
    const u32 activityImage=uiFlags&~GV_UI_SUBS;
    const bool afwActivityPixels=activityImage==(GV_UI_WORLD|GV_UI_INTACT|GV_UI_HAIKU) ||
                                 activityImage==(GV_UI_WORLD|GV_UI_INTACT|GV_UI_SPRING);
    const bool afwCinemaPixels=afwHudMode && afwUi.fence &&
        (bareFlags==GV_UI_FULL || bareFlags==(GV_UI_WORLD|GV_UI_INTACT) ||
         bareFlags==(GV_UI_HEAD|GV_UI_INTACT) || afwActivityPixels) && !wrist::shownNow && !wrist::cutNow;
    const bool afwPanel=afwHudMode && afwUi.fence && afwA>=0 && !fgContext &&
        !render_bridge::active && useGame && gameFresh && headOk && S->mode==4 &&
        !reuseTheatre && acq[0] && acq[1] && !hideRoomPanel &&
        (afwCinemaPixels || (uiFlags&~GV_UI_NOPANEL)==GV_UI_WORLD || (uiFlags&~GV_UI_NOPANEL)==GV_UI_HEAD);
    static native_hud::Stamp<XrSwapchain> priorParts{};
    native_hud::Stamp<XrSwapchain> partsStamp{};
    native_hud::Pieces pieces{};
    bool cacheParts=false;
    if(((nativeRoom && !emptyAtlas && uiFlags==GV_UI_WORLD) || afwPanel) &&
       uiFresh && !skipTheatreHud && !presentationHold &&
       !fgFlat && !fgRepeat && uiSc.rtv && !uiSc.broken &&
       originTimeValid && fs.shouldRender && !first_steps_host::room.active &&
       shown[0].valid && shown[1].valid && !((shown[0].flags|shown[1].flags)&(GV_SLOT_THEATER|GV_SLOT_FLAT))){
        const bool split=!afwCinemaPixels && S->wuiOn!=0;
        const bool showWrist=wrist::shownNow && (wrist::mode&1);
        if((!split || pieces.read(*S,uiPick.tex,uiPick.frame,displayOrigin)) &&
           (!pieces.n || (wuiSc.sc && !wuiSc.broken)) &&
           (!showWrist || (wrist::sc.sc && !wrist::sc.broken))){
            render_policy::HudStamp pixels{uiPick.fence,(u32)uiGenOpen,(u32)imageEpoch,
                uiPick.frame,uiPick.tex,uiFlags,fx::hurtNow(ovNow),wrist::cutNow};
            if(showWrist || pixels.cut)memcpy(pixels.wrist,wrist::px,sizeof pixels.wrist);
            cacheParts=(!(uiFlags&GV_UI_NOPANEL) || pieces.n) &&
                partsStamp.prepare(pixels,pieces,split,displayOrigin,uiSc.sc,wuiSc.sc,
                showWrist?wrist::sc.sc:XR_NULL_HANDLE,uiSc.w,uiSc.h,afwPanel);
        }
    }
    bool mirrorRequest=false;
    const bool idleReuse=cacheParts && uiSc.everReleased && (afwPanel || (unchangedEye(0) && unchangedEye(1))) &&
        (!pieces.n || wuiSc.everReleased) && (!partsStamp.wrist || wrist::sc.everReleased) &&
        partsStamp.matches(priorParts) && spectator_host::hudIdle(afwPanel,&mirrorRequest);
    // A coherent recorder request reached hudIdle only after exact XR image,
    // crop, origin, generation and successful previous release checks. Update
    // the private atlas. Recompute layer poses and service desktop demand.
    const int* mirrorWrist=partsStamp.wrist ? partsStamp.image.wrist : nullptr;
    const auto privateAfwSource=[&](){return afwPanel && focused && cleanImageCalls &&
        uiFlags==GV_UI_WORLD && !render_bridge::requested && S->afwOn && S->uiGen==uiGenOpen &&
        !g_eyeBlit && texFmt==DXGI_FORMAT_R8G8B8A8_UNORM && S->texGen==texGen &&
        S->uiFmt==DXGI_FORMAT_R8G8B8A8_UNORM && uiSc.fmt==DXGI_FORMAT_R8G8B8A8_UNORM_SRGB &&
        key::ready && key::psoFmt==uiSc.fmt && key::srvGen==uiGenOpen &&
        (key::on || key::hurtOff);};
    const bool mirrorOnly=mirrorRequest && privateAfwSource() &&
        spectator_host::afwMirrorReady(uiSc,mirrorWrist);
    const bool reuseParts=idleReuse || mirrorOnly;
    priorParts={};
    const bool reuseHud=reuseRoom || reuseParts;
    priorHud={};priorHudChain=XR_NULL_HANDLE;
    u32 uiIdx = 0; const bool uiAcq = !presentationHold && !skipTheatreHud && !hiddenAtlas && !reuseHud && uiFresh && acquire(uiSc, uiIdx);
    u32 wrIdx = 0; const bool wrAcq = uiAcq && !subsUp && !(uiFlags & GV_UI_FULL) && wrist::shownNow && (wrist::mode & 1) && wrist::sc.sc && !wrist::sc.broken && acquire(wrist::sc, wrIdx);
    const bool wrCut = uiAcq && !subsUp && !(uiFlags & GV_UI_FULL) && wrist::cutNow && (!(wrist::mode & 1) || (wrist::sc.sc && !wrist::sc.broken && (!wrist::shownNow || wrAcq)));
    // v21 world-space UI: the elements that belong to the UI image shown this frame (written with it by the game DLL)
    GvShared::Wui wuiE[GV_WUI_N]; u32 wuiN = 0,wuiOrigin=UINT32_MAX; GvShared::WuiSpace wuiSpace{};
    if (uiAcq && S->wuiOn && !intactHud && !(uiFlags & GV_UI_FULL) && headOk && wuiSc.sc && !wuiSc.broken) { GvShared::WuiSet &ws = S->wui[uiPick.tex]; u32 fr = 0, n = 0;
        if (gvRead(&ws.seq, [&] { fr = ws.frame; n = ws.n < GV_WUI_N ? ws.n : GV_WUI_N; memcpy(wuiE, ws.e, sizeof(GvShared::Wui) * n); wuiSpace=S->wuiSpace[uiPick.tex];wuiOrigin=S->wuiLocalOrigin[uiPick.tex]; }) && fr == uiPick.frame && originTimeValid && wuiOrigin==displayOrigin) wuiN = n; }
    // 0.16.11 (owner: "can you fix the health bars"; u0249: the game DLL published 164 health-bar elements in 10 s after a standoff, this host showed none and
    // logged nothing): every frame the newest element set holds elements but none are shown, the first condition that stopped them is counted (WUI DROP/10s)
    static u64 wdr[11]; enum { WD_NOUI, WD_OFF, WD_FULL, WD_HEAD, WD_NOSC, WD_BROKEN, WD_FRAME, WD_ACQ, WD_REL, WD_THEATRE, WD_LAYER };
    if(reuseParts){
        // Only reuse pixels. Use this submit's own untransformed positions
        // and remap them below with the current image poses, as on a redraw.
        wuiN=pieces.n;wuiOrigin=pieces.origin;wuiSpace=pieces.space;
        memcpy(wuiE,pieces.e,wuiN*sizeof *wuiE);
    }else if(cacheParts && (pieces.n!=wuiN || partsStamp.split!=(!afwCinemaPixels && S->wuiOn!=0) ||
             (partsStamp.split && pieces.revision!=S->wui[uiPick.tex].seq))){
        cacheParts=false;
    }
    // Up to two scene and two HUD layers precede world UI. With less room
    // leave the scouting picture intact, before clearing the HUD texture.
    if (wuiN && g_maxLayers<6 && wuiLook(wuiE,wuiN)) wuiN=0;
    u32 wuiIdx = 0; const bool wuiAcq = !reuseParts && wuiN && acquire(wuiSc, wuiIdx);
    if (!wuiAcq && !reuseParts) { if (wuiN) wdr[WD_ACQ]++; wuiN = 0; }
    { static u32 lastSeq = 0; u32 anyN = 0, maxSeq = 0; for (int k = 0; k < GV_UITEX; k++) { const u32 sq = S->wui[k].seq; if (sq > maxSeq) { maxSeq = sq; anyN = S->wui[k].n; } } const bool fresh = maxSeq != lastSeq; lastSeq = maxSeq;
      if (anyN && fresh && !wuiN) { int w = !uiAcq ? WD_NOUI : !S->wuiOn ? WD_OFF : (uiFlags & GV_UI_FULL) ? WD_FULL : !headOk ? WD_HEAD : !wuiSc.sc ? WD_NOSC : wuiSc.broken ? WD_BROKEN : WD_FRAME; wdr[w]++; } }
    const bool practiceTitle=useGame&&gameFresh&&focused&&viewsD&&headOk&&fs.shouldRender&&shown[0].valid&&
        (shown[0].flags&GV_SLOT_PRACTICE_TITLE);
    auto practicePanel=first_steps_panel::prepare(practiceTitle);
    ov::St lessonWheel{};
    const bool teachingWheel=practiceTitle&&first_steps_host::room.active&&first_steps_host::room.lesson==first_steps::Lesson::Wheel;
    if(teachingWheel){const auto& lesson=first_steps_host::room;lessonWheel.wheelOpen=lesson.wheelOpen;lessonWheel.hand=lesson.wheelOwner;
        lessonWheel.n=lesson.wheelCount;lessonWheel.sel=lesson.wheelSelected;memcpy(lessonWheel.names,first_steps_host::wheelNames,sizeof lessonWheel.names);}
    const bool ovNeed=useGame && ov::wantDraw(ovNow,teachingWheel?&lessonWheel:nullptr,
        afwInteractive && !practiceTitle,(u32)imageEpoch,displayOrigin);
    u32 ovIdx = 0; const bool ovAcq = ovNeed && acquire(ov::sc, ovIdx);   // v13 overlay
    u32 gaIdx = 0; const bool gaAcq = !presentationHold && !skipTheatreHud && useGame && wrist::shownNow && (wrist::mode & 2) && gauge::want(ovNow, wrist::gcfg.low) && !gauge::sc.broken && acquire(gauge::sc, gaIdx);   // v16 W2: our own gauge
    const bool fxPlay = useGame && shown[0].valid && !(shown[0].flags & GV_SLOT_THEATER);
    u32 fxIdx = 0; const bool fxAcq = fx::want(ovNow, fxPlay) && !fx::sc.broken && acquire(fx::sc, fxIdx);   // v17
    u32 bgIdx[2]={}; bool bgAcq[2]={};
    const bool menuProjection = menuBackgroundEnabled(g_menuProjectionNonNative,g_menuNativeSameFrame,S->afwOn!=0);
    const bool wantMenuBackground=menuProjection && useGame && fgFlat && gameFresh;
    if(!useGame)obsBlackReady=false; // placeholder chains can also contain the eye test
    if(wantMenuBackground) {
        for(int e=0;e<2;++e) bgAcq[e]=acquire(blank[e],bgIdx[e]);
    } else if(obsMenu && !obsBlackReady) bgAcq[0]=acquire(blank[0],bgIdx[0]);
    auto *c = beginCl();
    for(int e=0;e<2;++e) if(bgAcq[e]) fillBlank(c,blank[e],bgIdx[e],e);
    const bool fxRecorded=fxAcq && fx::record(c, fx::sc.img[fxIdx], ring);
    first_steps_panel::record(practicePanel,c,ring);
    const bool ovWritten = ovAcq && ov::record(c, ov::sc.img[ovIdx], ring, ovNow);
    if (gaAcq) gauge::record(c, gauge::sc.img[gaIdx], ring, ovNow, wrist::gcfg.low);
    afw_hud::KeyRegion hudRegion{};
    // The faint corner of the game's quest backdrop ends at the monitor
    // border. A moving quad exposes this hard edge against the scene.
    // A letterboxed scene keeps the room panel and adds INTACT to
    // protect its artwork from world/wrist crops. Neither the backing
    // nor its physical edge should change halfway through the scene.
    // Full view, menus, Haiku and spring carry their own flags.
    const bool roomRim=afwHudMode && afwUi.fence && !reuseTheatre && !hideRoomPanel &&
        (uiFlags&~(GV_UI_SUBS|GV_UI_INTACT))==GV_UI_WORLD;
    bool deferMirror=(nativeHudRepeat && reuseRoom) || reuseParts;
    // Re-read the request at hudBegin time, exactly as on a normal update.
    // If it expired, changed incoherently or became busy, keep demand pending.
    bool pendingMirror=false,afwWristRequest=false;
    const bool mirrorDraw=mirrorOnly && !spectator_host::hudIdle(true,&pendingMirror) &&
        pendingMirror && spectator_host::afwMirrorReady(uiSc,mirrorWrist);
    if (uiAcq || mirrorDraw) {
        D3D12_TEXTURE_COPY_LOCATION src{uiTex[uiPick.tex], D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
        const bool convertHud=typeless((DXGI_FORMAT)S->uiFmt)!=typeless(uiSc.fmt);
        const auto hudTarget=mirrorDraw ? spectator_host::afwMirrorBegin(c) :
            spectator_host::hudBegin(c,uiSc,uiIdx,!fgContext&&!fgRepeat&&!render_bridge::active);
        deferMirror=hudTarget.deferred;
        if(afwPanel && (uiFlags&GV_UI_NOPANEL) && !fgFlat && !fgRepeat && !render_bridge::requested &&
           !hudTarget.captured && hudTarget.rtv.ptr && hudTarget.image==uiSc.img[uiIdx]){
            hudRegion=afw_hud::hiddenRegion(uiFlags,uiSc.w,uiSc.h,wuiE,wuiN,
                                           convertHud && wrAcq ? wrist::px : nullptr);
        }
        if (hudRegion.draw && (!hudTarget.rtv.ptr || !key::draw(c, uiTex, uiPick.tex, uiGenOpen, hudTarget.rtv, uiSc.w, uiSc.h, uiSc.fmt,
                fx::hurtNow(ovNow), (uiFlags & (GV_UI_FULL | GV_UI_AFW_PAUSE)) != 0,
                wuiLook(wuiE, wuiN), convertHud, hudRegion.scissor(), roomRim))) {
            hudRegion={}; // any fallback touches the full image
            // A deliberately unfiltered AFW image is still an exact copy.
            // Never cache a failed conversion or unexpected shader fallback.
            if(!afwPanel || convertHud || key::on || key::hurtOff || !hudTarget.rtv.ptr)cacheParts=false;
            if (convertHud) {
                // The shader was preflighted for this target. Never issue an
                // incompatible texture copy if its input becomes unavailable.
                const float transparent[4]={};
                if(hudTarget.rtv.ptr)c->ClearRenderTargetView(hudTarget.rtv,transparent,0,nullptr);
            } else {
                auto br=barrier(hudTarget.image,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_DEST);
                c->ResourceBarrier(1,&br);
                D3D12_TEXTURE_COPY_LOCATION dst{hudTarget.image,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};
                c->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
                br=barrier(hudTarget.image,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_RENDER_TARGET);
                c->ResourceBarrier(1,&br);
            }
        }
        if(mirrorDraw)spectator_host::afwMirrorEnd(c,uiPick,src,mirrorWrist);
        else spectator_host::hudEnd(c,hudTarget,uiSc.img[uiIdx],uiPick);
        const int *wp = wrist::px;
        // Clear only the unused border of each AFW subimage. These chains
        // already have an RTV. Batch *before* any copy or solid fill so that
        // adjacent and overlapping pieces keep every current pixel.
        const auto clearBorder=[&](const Chain& chain,u32 image,const int* single){
            if(!afwUi.fence || afwA<0 || !chain.rtv || !chain.step || image>=chain.n ||
               !chain.img[image] || chain.w!=uiSc.w || chain.h!=uiSc.h)return;
            auto h=chain.rtv->GetCPUDescriptorHandleForHeapStart();
            if(!h.ptr)return;
            h.ptr+=SIZE_T(image)*chain.step;
            D3D12_RECT rr[4*GV_WUI_N];u32 nr=0;
            if(single)nr=afw_hud::border(single,chain.w,chain.h,rr);
            else for(u32 i=0;i<wuiN && i<GV_WUI_N;++i){
                if(i && !memcmp(wuiE[i].px,wuiE[i-1].px,sizeof wuiE[i].px))continue;
                nr+=afw_hud::border(wuiE[i].px,chain.w,chain.h,rr+nr);
            }
            const float zero[4]={};
            // Issue #6. The affected driver fails above 32 strips per
            // call. Keep the entire outline, including clipped borders,
            // on the same command list before copying any atlas content.
            constexpr u32 clearLimit=32;
            for(u32 start=0;start<nr;start+=clearLimit){
                const u32 rest=nr-start;
                c->ClearRenderTargetView(h,zero,rest<clearLimit?rest:clearLimit,rr+start);
            }
        };
        if (wrAcq) {   // v16 the health / resolve rectangle into the wrist image (same place, same size as in the UI image)
            clearBorder(wrist::sc,wrIdx,wp);
            D3D12_RESOURCE_BARRIER b2 = barrier(wrist::sc.img[wrIdx], D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST); c->ResourceBarrier(1, &b2);
            D3D12_TEXTURE_COPY_LOCATION d2{wrist::sc.img[wrIdx], D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}; const D3D12_BOX box{(UINT)wp[0], (UINT)wp[1], 0, (UINT)(wp[0] + wp[2]), (UINT)(wp[1] + wp[3]), 1};
            auto wristSource=src;
            if(convertHud){
                wristSource.pResource=uiSc.img[uiIdx];
                const auto read=barrier(wristSource.pResource,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE);
                c->ResourceBarrier(1,&read);
            }
            if(hudTarget.captured && cacheParts && !convertHud && privateAfwSource()){
                // The headset receives the original rectangle directly even
                // when the private recording target cannot be created.
                c->CopyTextureRegion(&d2,box.left,box.top,0,&wristSource,&box);
                afwWristRequest=true;
                spectator_host::captureAfwWrist(c,uiPick,wristSource,box);
            }else if(!spectator_host::wristCopy(c,hudTarget,uiPick,box,wristSource,d2))
                c->CopyTextureRegion(&d2, (UINT)wp[0], (UINT)wp[1], 0, &wristSource, &box);
            if(convertHud){
                const auto restore=barrier(wristSource.pResource,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_RENDER_TARGET);
                c->ResourceBarrier(1,&restore);
            }
            b2 = barrier(wrist::sc.img[wrIdx], D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_RENDER_TARGET); c->ResourceBarrier(1, &b2);
        }
        if (wrCut && uiSc.rtv && hudRegion.world) {   // preserve wrist holes in overlapping world crops
            const D3D12_RECT r{wp[0], wp[1], wp[0] + wp[2], wp[1] + wp[3]}; const float z[4] = {0, 0, 0, 0};
            c->ClearRenderTargetView({uiSc.rtv->GetCPUDescriptorHandleForHeapStart().ptr + (SIZE_T)uiIdx * uiSc.step}, z, 1, &r);
        }
        if (wuiAcq) {   // v21 each element's rectangle into the world-UI image (same place), and cut out of the HUD panel - never shown twice
            clearBorder(wuiSc,wuiIdx,nullptr);
            if(hudRegion.world){
            D3D12_RESOURCE_BARRIER b3 = barrier(wuiSc.img[wuiIdx], D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST); c->ResourceBarrier(1, &b3);
            D3D12_TEXTURE_COPY_LOCATION d3{wuiSc.img[wuiIdx], D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
            /* 0.16.1 (owner, v59: "weird black transparent artifacts that moved when I moved my head"): the rectangles came from the RAW UI image -
               before the HUD key that makes its opaque dark backing plates see-through (key::draw) - so every world-placed prompt / bar carried a
               black box, on a quad turning with the head. Now they come from the keyed HUD image (same size, same format), as the HUD panel shows them */
            D3D12_TEXTURE_COPY_LOCATION ks{uiSc.img[uiIdx], D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
            D3D12_RESOURCE_BARRIER bk = barrier(uiSc.img[uiIdx], D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE); c->ResourceBarrier(1, &bk);
            for (u32 i = 0; i < wuiN; i++) { if (wuiE[i].kind >= 8 && wuiE[i].kind <= 10) continue; const int32_t *q = wuiE[i].px; const D3D12_BOX box{(UINT)q[0], (UINT)q[1], 0, (UINT)(q[0] + q[2]), (UINT)(q[1] + q[3]), 1}; c->CopyTextureRegion(&d3, (UINT)q[0], (UINT)q[1], 0, &ks, &box); }   // 0.18.17 kinds 8-10: solid squares (below)
            bk = barrier(uiSc.img[uiIdx], D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET); c->ResourceBarrier(1, &bk);
            b3 = barrier(wuiSc.img[wuiIdx], D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_RENDER_TARGET); c->ResourceBarrier(1, &b3);
            }
            static_assert(GV_WUI_N<=32,"Batch the single-rectangle cutouts before increasing the UI cap");
            if (uiSc.rtv && hudRegion.full()) { const float z[4] = {0, 0, 0, 0}; D3D12_RECT rr[GV_WUI_N]; u32 nr = 0; for (u32 i = 0; i < wuiN; i++) { if (wuiE[i].kind >= 8 && wuiE[i].kind <= 10) continue; const int32_t *q = wuiE[i].px; rr[nr++] = {q[0], q[1], q[0] + q[2], q[1] + q[3]}; }
                if (nr) c->ClearRenderTargetView({uiSc.rtv->GetCPUDescriptorHandleForHeapStart().ptr + (SIZE_T)uiIdx * uiSc.step}, z, nr, rr); }
            if (wuiSc.rtv) for (u32 i = 0; i < wuiN; i++) { const u32 k = wuiE[i].kind; if (k < 8 || k > 10) continue;   // 0.18.17 the ghost weapon's arc (game 0.22.80): 8 a dot, 9 where it lands, 10 landing on an enemy
                if(afwPanel && i && wuiE[i-1].kind==k && !memcmp(wuiE[i-1].px,wuiE[i].px,sizeof wuiE[i].px))continue;
                static const float col[3][4] = {{1.0f, 0.85f, 0.3f, 0.95f}, {0.35f, 1.0f, 0.4f, 0.9f}, {1.0f, 0.35f, 0.25f, 0.9f}}; const int32_t *q = wuiE[i].px; const D3D12_RECT r1{q[0], q[1], q[0] + q[2], q[1] + q[3]};
                c->ClearRenderTargetView({wuiSc.rtv->GetCPUDescriptorHandleForHeapStart().ptr + (SIZE_T)wuiIdx * wuiSc.step}, col[k - 8], 1, &r1); }
        }
    }
    bool mirrorTransparents[2]{};
    // hud_menu_mips (on unless 0). Every write to this HUD image (key, wrist and world cutouts) is on the list
    // above. A hidden panel needs no smaller levels: both reuse stamps hold its NOPANEL flag, so this
    // image cannot come back later as a visible panel.
    if(uiAcq && (!(uiFlags&GV_UI_NOPANEL) || (uiFlags&GV_UI_FULL)))
        hud_menu_mips::record(c,uiIdx,uiSc.img[uiIdx],S->uiPremul!=0);
    // The raw HUD image may only be read while this list holds it (afwHudReaders below). One answer, known only
    // now, decides both the ammo image's acquire and its draw: a frame that cannot draw it keeps the last picture.
    const bool rawHudRead=uiAcq && (!afwUi.fence || hudRegion.draw || wrAcq);
    display_hud::begin(ovNow,useGame && gameFresh && !presentationHold && uiSc.sc,rawHudRead,uiPick.tex,uiPick.fence,wuiE,wuiN);
    display_hud::record(c,rawHudRead,key::hurtOff && fx::hurtNow(ovNow));
    world_sparks_host::Depth sparkDepth[2]{};
    u32 dIdx[2] = {0, 0}; bool dAcq[2] = {false, false};   // v19 depth swapchain images acquired this frame
    // A repeated AFW source can retain each unchanged XR depth image. A
    // larger visible area may refresh B without changing the native A.
    // Submit both eyes' matching depth together. Color, anchors, HUD,
    // overlays and mirror still update normally.
    // OpenXR rendering.adoc, xrEndFrame and xrReleaseSwapchainImage.
    // https://github.com/KhronosGroup/OpenXR-Docs/blob/main/specification/sources/chapters/rendering.adoc#L469-L477
    static u64 depthRetained=0,nativeWithRebuild=0;
    bool retainedDepth[2]{},rebuiltDepth=false;
    const auto nativeDepthMatches=[&](const Shown& s){
        float uv[2]{};
        if(g_afwDepthPhase && (s.imgFlags&GV_SLOT_CUT_VALID))afw_source_view::phase(s,uv);
        return s.dFrame==s.imgFrame && s.dW && s.dH && afw::mapW==s.dW && afw::mapH==s.dH &&
            afw::outW==depSc[afwA].w && afw::outH==depSc[afwA].h &&
            afw::outW==eyeSc[afwA].w && afw::outH==eyeSc[afwA].h &&
            afw::outN && afw::outNTex==(int)s.tex && afw::outNFence==s.fence &&
            afw::outNUV[0]==uv[0] && afw::outNUV[1]==uv[1] &&
            afw::outNBarRows==afw_frame::barRows(s.imgFlags,s.dH);
    };
    const bool afwDepthEligible=afwA>=0 && !afwFresh && previousDepth && cleanImageCalls && depthUse &&
        !g_afwLate && g_afwResolve==3 && g_afwCopyOwn && !lateContext.fixedEye &&
        transitionRead && !transition.phase && afwHandoffAllowed() && !presentationHold &&
        S->afwOn && !(S->afwDebug&4) && acq[0] && acq[1] && !layOpen &&
        depShown[0].valid && depShown[1].valid && nativeDepthMatches(pick[afwA]) &&
        depShown[0].nearM==pick[afwA].dNear && depShown[1].nearM==pick[afwA].dNear &&
        afwPrevious.sameDepthPair(afwA,fs.predictedDisplayTime,fs.predictedDisplayPeriod,
            (u32)texGen,(u32)imageEpoch,displayOrigin,local,eyeSc,depSc,pick);
    aer_pair_reprojection::Motion lateMotion[2]{};
    GvPose lateDest[2]{};
    if (warpResourcesAvailable && useGame && gameFresh && pairColorReady && afwA < 0 && !fgContext && g_pairLate && viewsD) {
        const double testTime = g_pairTestMot ? (double)GetTickCount64()/1000.0 : 0;
        for (int e=0; e<2; ++e) {
            const auto& best=pick[e];
            if (!acq[e] || !afw_history::current(best,(u32)imageEpoch) || best.tex>=GV_TEXCOUNT ||
                !tex[best.tex] || !dtex[best.tex] || !best.dW || !best.dH || best.dFrame!=best.frame ||
                (best.flags & (GV_SLOT_FLAT | GV_SLOT_THEATER))) continue;
            GvPose& pairDst=lateDest[e];
            const XrPosef& pose=vd[e].pose;
            pairDst.q[0]=pose.orientation.x;pairDst.q[1]=pose.orientation.y;pairDst.q[2]=pose.orientation.z;pairDst.q[3]=pose.orientation.w;
            pairDst.p[0]=pose.position.x;pairDst.p[1]=pose.position.y;pairDst.p[2]=pose.position.z;
            if (g_pairTestMot) {
                pairDst.p[0]+=(float)(.004*sin(6.2831853*.7*testTime));
                const float ha=(float)(.002*sin(6.2831853*.5*testTime)),sy=sinf(ha),cy=cosf(ha);
                const float q0=pairDst.q[0],q1=pairDst.q[1],q2=pairDst.q[2],q3=pairDst.q[3];
                pairDst.q[0]=cy*q0+sy*q2;pairDst.q[1]=cy*q1+sy*q3;
                pairDst.q[2]=cy*q2-sy*q0;pairDst.q[3]=cy*q3-sy*q1;
            }
            const bool repeat=shown[e].valid && shown[e].fence==best.fence;
            auto& m=lateMotion[e];
            if (latePair.synchronized) m=aer_pair_reprojection::measure(best.pose,pairDst,repeat);
            else {
                // Independent eyes and AFW fallback retain their original thresholds.
                m.available=true;m.repeat=repeat;
                const double dx=pairDst.p[0]-best.pose.p[0],dy=pairDst.p[1]-best.pose.p[1],dz=pairDst.p[2]-best.pose.p[2];
                m.mm=1000*sqrt(dx*dx+dy*dy+dz*dz);
                const double qd=fabs((double)pairDst.q[0]*best.pose.q[0]+(double)pairDst.q[1]*best.pose.q[1]+
                                     (double)pairDst.q[2]*best.pose.q[2]+(double)pairDst.q[3]*best.pose.q[3]);
                m.degrees=2*acos(qd>1?1:qd)*57.29578;
                m.warp=repeat ? m.mm>.05 || m.degrees>.005 : m.mm>g_pairLateMm || m.degrees>g_pairLateDeg;
            }
        }
        const int32_t rect[4]={S->content[0],S->content[1],S->content[2],S->content[3]};
        if (!aer_pair_reprojection::compatible(rect,texW,texH,pick,lateMotion))
            lateMotion[0].warp=lateMotion[1].warp=false;
        else if (latePair.synchronized)
            aer_pair_reprojection::select(lateMotion,true,latePair.complete,g_pairLateMm,g_pairLateDeg);
    }
    const int order[2] = {afwA >= 0 ? 1 - afwA : 0, afwA >= 0 ? afwA : 1};   // 0.17.0 AFW: the warped eye first (its source image is still in COMMON)
    afw::trace[0]=afw::WarpTrace{};afw::trace[1]=afw::WarpTrace{};r3m::lastReason=-1;
    pres::presFrame++;   // 0.18.72 A
    for (int oi = 0; oi < 2; oi++) { const int e = order[oi];
        if (!acq[e]) { if (!fgRepeat) depShown[e].valid = false; continue; }
        Chain &h = *ch[e];
        if (useGame) {
            const bool reconstruct=afwA>=0 && e!=afwA;
            bool afwCameraJump=false;
            const bool afwNoPeer=reconstruct && !afw_input::history(pick[afwA],pick[e],
                lateContext.fixedEye,&afwCameraJump);
            if (afwCameraJump) ++afwCameraSkips;
            // Reject stale history before drawing. A alone can fill the eye
            // after a cut, even without a previous right-eye texture.
            Shown best = afwNoPeer ? pick[afwA] : pick[e];
            best.afwSyntheticOnly=afwNoPeer;
            if (best.valid && gameFresh && tex[best.tex]) {
                bool warped = false; int warpedFrom = -1; bool usedDst3 = false;   /* 0.18.55: resolve 3 warped to afwDst3 */   // 0.18.12 the other eye (A) this eye was built from
                const bool late = afwA >= 0 && g_afwLate && !(S->afwDebug & 8) && viewsD;   // 0.18.8 afw_late_warp (Ctrl+Alt+B in the game turns it off: afwDebug bit 3)
                GvPose lateDst{}; if (late) { const XrPosef &lp = vd[e].pose; lateDst.q[0] = lp.orientation.x; lateDst.q[1] = lp.orientation.y; lateDst.q[2] = lp.orientation.z; lateDst.q[3] = lp.orientation.w; lateDst.p[0] = lp.position.x; lateDst.p[1] = lp.position.y; lateDst.p[2] = lp.position.z; }   // 0.18.12 at the display time (vd)
                if (late && e == afwA) {   // 0.18.8 (owner, u1030b: "so much jitter and wobble"; his capture: near things jump against far ones from frame to frame; AFW images are first shown
                    // 2.5 headset frames after their pose and only ~55 a second arrive, and the runtime's own reprojection of them is rotation-only - the depth layer A / B changed nothing):
                    // the native eye too is reprojected through its depth to THIS frame's predicted pose (positional), its holes from the other eye's newest image
                    const Shown &sa = pick[afwA], &so = pick[1 - afwA]; afw::Src A, B;
                    const bool own = g_afwResolve == 3 || g_srcOwn1;   // 0.18.59 audit 2226 FIX 1b: the image's own record, not the shown[] copy (its pose is last frame's destination on a repeated frame)
                    A.tex = (int)sa.tex; A.fence = sa.fence; A.colour = tex[sa.tex]; A.depth = dtex[sa.tex]; afw_source_view::set(A.cam, sa, own); A.cam.nearM = sa.dNear; A.cam.dW = sa.dW; A.cam.dH = sa.dH; A.cam.moveBit = ((own ? sa.imgFlags : sa.flags) & GV_SLOT_MOVEBIT) != 0;
                    A.barRows=afw_frame::barRows(sa.imgFlags,A.cam.dH);
                    srcp::note(0, A.cam.pose, sa.imgPose);
                    if (afw_input::history(sa,so,lateContext.fixedEye) && dtex[so.tex]) {   /* 0.18.26 fixed eye: the right eye's images are old - not a filler */
                        B.tex = (int)so.tex; B.fence = so.fence; B.colour = tex[so.tex]; B.depth = dtex[so.tex]; afw_source_view::set(B.cam, so, own); B.cam.nearM = so.dNear; B.cam.dW = so.dW; B.cam.dH = so.dH; B.barRows=afw_frame::barRows(so.imgFlags,B.cam.dH); srcp::note(1, B.cam.pose, so.imgPose); }
                    afw::views(texGen, tex, dtex, afwFormat, mtex);
                    const float agree = S->afwAgree > 0.0f && S->afwAgree < 1.0f ? S->afwAgree : 0.03f;
                    if (afw::warp(c, ring, e, A, B, lateDst, own ? sa.imgFov : sa.fov, h.img[idx[e]], h.w, h.h, agree, (int)S->afwDebug, true, nullptr, afwWhite)) { warped = true; S->hostAfwWarps++; afw::nLateNative++;
                        // 0.18.12 how far the late warp moved the image (its destination against the pose it was rendered with) - the identity check reads only for a still head
                        const GvPose &lp0 = own ? sa.imgPose : sa.pose;   /* 0.18.60 audit 2317 note 5b: the move from the pose A was really rendered with */ const double dx = lateDst.p[0] - lp0.p[0], dy = lateDst.p[1] - lp0.p[1], dz = lateDst.p[2] - lp0.p[2], mm = 1000.0 * sqrt(dx * dx + dy * dy + dz * dz);
                        const double qd = fabs((double)lateDst.q[0] * lp0.q[0] + (double)lateDst.q[1] * lp0.q[1] + (double)lateDst.q[2] * lp0.q[2] + (double)lateDst.q[3] * lp0.q[3]); const double deg = 2.0 * acos(qd > 1.0 ? 1.0 : qd) * 57.29578;
                        lateMoveMm += mm; lateMoveDeg += deg; lateMoveN++; if (mm > lateMoveMmMax) lateMoveMmMax = mm; if (deg > lateMoveDegMax) lateMoveDegMax = deg; }
                    else { afw::nSkips++; S->hostAfwSkips++; } }
                if (afwA >= 0 && e == 1 - afwA) {   // 0.18.0 AFW: this eye built per pixel from the other eye's newest image (A) and its own last image (B), both reprojected to one pose
                    const Shown &sa = pick[afwA]; afw::Src A, B;
                    const bool own = g_afwResolve == 3 || g_srcOwn1;   // 0.18.59 audit 2226 FIX 1a: the images' own records (frame tag, flags, pose) - shown[e] carries A's frame / flags / the destination once this eye was warped
                    const u32 fB = own ? best.imgFrame : best.frame, flA = own ? sa.imgFlags : sa.flags, flB = own ? best.imgFlags : best.flags;
                    A.tex = (int)sa.tex; A.fence = sa.fence; A.colour = tex[sa.tex]; A.depth = dtex[sa.tex]; afw_source_view::set(A.cam, sa, own); A.cam.nearM = sa.dNear; A.cam.dW = sa.dW; A.cam.dH = sa.dH; A.cam.moveBit = (flA & GV_SLOT_MOVEBIT) != 0; A.cam.heroBit = (flA & GV_SLOT_HEROBIT) != 0; A.coverBit = (flA & GV_SLOT_COVERBIT) != 0; A.fineMotion=(flA&GV_SLOT_FINE_MOTION)!=0; A.sceneMotion=(flA&GV_SLOT_SCENE_MOTION)!=0;
                    A.barRows=afw_frame::barRows(flA,A.cam.dH);
                    const int age = afw_input::age(sa,pick[e]);   // pairs carry the left eye's tag: this eye's last image is 0 (same pair) or 2 ticks older
                    {   // 0.18.58 R3-5 (audit 2119 note 7a; 2226 FIX 1): which condition leaves this eye without its own previous image (the first that fails), every resolve
                        const Shown& peer=pick[e];
                        const int why = lateContext.fixedEye ? (g_afwFixedEye ? 0 : 1) : !peer.valid ? 9 :
                            !dtex[peer.tex] ? 2 : peer.dFrame != peer.imgFrame ? 3 : !(peer.dW && peer.dH) ? 4 :
                            age < 0 ? 5 : age > 4 ? 6 : !(peer.fence < sa.fence) ? 7 : afwNoPeer ? 9 : -1;
                        if (why >= 0) r3noB[why]++; else r3noB[8]++; }
                    if (!afwNoPeer && dtex[best.tex]) {   /* 0.18.26 fixed eye: no own image - holes stretched */
                        B.tex = (int)best.tex; B.fence = best.fence; B.colour = tex[best.tex]; B.depth = dtex[best.tex]; afw_source_view::set(B.cam, best, own); B.cam.nearM = best.dNear; B.cam.dW = best.dW; B.cam.dH = best.dH; B.cam.heroBit = (flB & GV_SLOT_HEROBIT) != 0; B.coverBit = (flB & GV_SLOT_COVERBIT) != 0; B.fineMotion=(flB&GV_SLOT_FINE_MOTION)!=0; B.sceneMotion=(flB&GV_SLOT_SCENE_MOTION)!=0; B.barRows=afw_frame::barRows(flB,B.cam.dH); B.cam.moveBit = (flB & GV_SLOT_MOVEBIT) != 0;
                        if (age > 0) B.tfwd = (float)age / (float)(S->mvSpan ? S->mvSpan : 1u); if (age > 0 && mtex[best.tex] && S->mvFrame[best.tex] == fB && S->mvW[best.tex] == best.dW && S->mvH[best.tex] == best.dH) B.mv = mtex[best.tex]; }   // 0.18.32 W2 its vectors (the same render's), forward by its age in ticks
                    afw::views(texGen, tex, dtex, afwFormat, mtex);
                    const float agree = S->afwAgree > 0.0f && S->afwAgree < 1.0f ? S->afwAgree : 0.03f;
                    afw::HSrc HS; const afw::HSrc *hsp = nullptr;   // 0.18.43 nh: the game's native hero layer for this eye with A's image (same fence)
                    const afw_layer_lease::Source layerSource{(u32)texGen,sa.epoch,sa.imgFrame,(u32)afwA,sa.fence,done};
                    if(g_afwNativeHands && layOpen) {
                        const auto hero=borrowAfwLayer(layerSource,GV_LAYER_HERO,false,[](const GvLayer&){return true;});
                        if(hero.index>=0) {
                            const auto& x=hero.layer;
                            HS.tex=ltex[x.tex];HS.cam.pose=x.poseB;memcpy(HS.cam.fov,x.fovB,16);
                            HS.cam.nearM=x.nearM;HS.cam.dW=x.w;HS.cam.dH=x.h;hsp=&HS;
                        }
                    }
                    if (hsp) nHeroLayer++; else if (g_afwNativeHands && (sa.flags & GV_SLOT_HEROBIT)) nHeroMiss++;
                    if (g_afwResolve==3 && B.tex>=0 && g_afwDepthPhase) {
                        const bool ja=(flA & GV_SLOT_CUT_VALID) && afw_source_view::phase(sa,A.rasterUV);
                        const bool jb=(flB & GV_SLOT_CUT_VALID) && afw_source_view::phase(best,B.rasterUV);
                        ++afwPhaseRead[int(ja)+int(jb)];
                        if (ja) afwPhaseMax=fmaxf(afwPhaseMax,fmaxf(fabsf(sa.guideJitter[0]),fabsf(sa.guideJitter[1])));
                    }
                    const bool r3m3 = g_afwResolve==3 && B.tex>=0;
                    usedDst3=own && !late;
                    afw::grips={};
                    GvPose inA{};
                    const bool anchored=r3m3 && r3m::choose(sa,best,late?lateDst:afwDst3,
                        g_afwRebaseH!=0,B.cam.pose,nullptr,true,&inA);
                    srcp::note(2, A.cam.pose, sa.imgPose); if (B.tex >= 0) srcp::note(3, B.cam.pose, best.imgPose);   // 0.18.59 audit 2226 FIX 1: the pose each source is warped from against the image's own   // 0.18.55 R3-2: the held world's model (matrix / XR) and its four checks; A and the target from A's own published pose
                    // Publishing a newer, unfinished frame can re-express BOTH
                    // old cameras in a new room. When the validated matrix
                    // model and original IPD agree, this changes only the
                    // coordinate system. Keep all three shader cameras and
                    // grips in A's image frame so the same pixels are reusable.
                    // The XR submission and auxiliary layers must still follow
                    // the latest published anchor below.
                    // When B is deliberately absent (fixed eye, cut), the
                    // validated original ticket completely describes A and
                    // its target. There is no held anchor to reconcile.
                    const bool oneCamera=afwNoPeer && g_afwResolve==3 && sa.ancOk && g_afwRebaseH;
                    const bool imageSpace=(anchored || oneCamera) && afwImageIssued && !late && !hsp && g_afwImageSpace;
                    if (imageSpace) { A.cam.pose=sa.raw; if(anchored) B.cam.pose=inA; ++afwImageSpaceCount; }
                    if (r3m3 && g_afwGrips) r3m::grips(sa,A.cam.pose,best,B.cam.pose,afw::grips);
                    afw::grips.anchored=anchored;
                    const auto& shaderDst=imageSpace ? afwImageDst : late ? lateDst : own ? afwDst3 : afwDst;
                    // Rebuild on the exact grid of this eye's own native frame.
                    // A unified pair has identical grids. A reflected pair uses B's
                    // optical center. Unpaired views and cuts retain the runtime FOV.
                    const auto *leftLens=(const float*)&v[0].fov,*rightLens=(const float*)&v[1].fov;
                    const bool pairedGrid=(flA&flB&GV_SLOT_AFW_VIEW_GRID)!=0;
                    const bool matched=r3m3 && g_afwMatchGrid && g_afwCopyOwn && !late && !hsp &&
                        h.w==texW && h.h==texH && views &&
                        (pairedGrid ? afw_grid::match(sa.imgFov,best.imgFov,e,leftLens,rightLens)
                                    : afw_source_view::matchedGrid(sa.imgFov,best.imgFov,leftLens,rightLens));
                    const auto *warpFov=matched ? best.imgFov : (const float *)&v[e].fov;
                    int nasal=0; afw::visibility::Bands bands{};
                    // The desktop pair compositor can see the full render grid.
                    // Limit the optimization to native-only mirror mode and
                    // independently reject guarded pairs at publish time.
                    if(matched && afw::psoR3Guard && afwHandoffAllowed() && g_afwMirrorNativeOnly &&
                       (!spectator_host::connection.view || spectator_host::req.single()) &&
                       viewsD && !g_symFov && !obsCapturePresent && !layOpen &&
                       !lateContext.fixedEye && !presentationHold && !(S->afwDebug&3u) &&
                       transitionRead && !transition.phase && headOk && originTimeValid){
                        // The XR layer declares the display anchor. shaderDst
                        // may instead be expressed in A's private image space.
                        afw::visibility::Frustum frusta[2]; int n=0;
                        const auto guardFor=[&](const XrView& view) {
                            const auto& x=view.pose;
                            const GvPose lens{{x.orientation.x,x.orientation.y,x.orientation.z,x.orientation.w},
                                              {x.position.x,x.position.y,x.position.z}};
                            const auto *angles=(const float*)&view.fov;
                            frusta[n++]={angles,lens};
                            return afw::nasalEdge(e,h.w,warpFov,angles,afwDst3,lens,sa.dNear);
                        };
                        nasal=guardFor(vd[e]);
                        // Protect both predictions so a repeated frame has
                        // room to turn through the game's known render lead.
                        if(nasal && target!=fs.predictedDisplayTime)
                            nasal=afw::nasalUnion(nasal,guardFor(v[e]));
                        if(nasal && afwLens.eye[e].valid)
                            bands=afw::visibility::fit(afwLens.eye[e],nasal,h.w,h.h,warpFov,afwDst3,sa.dNear,frusta,n);
                    }
                    if (afw::warp(c, ring, e, A, B, shaderDst, warpFov, h.img[idx[e]], h.w, h.h, agree, (int)S->afwDebug, false, hsp, afwResolveSignal(g_afwResolve),nasal,bands,!afwFresh)) {
                        warped=true; S->hostAfwWarps++; warpedFrom=afwA;
                        if (matched) ++afwMatchedGrids;
                        if (imageSpace) {
                            // Occlusion of world effects compares in published, not local, space.
                            afw::lastKey[e].displayDst=afwDst3;
                            if (afw::trace[e].reused) ++afwImageSpaceReuse;
                        }
                    }
                    afw::grips={};
                    if (warped && layOpen && g_layOn) {   // 0.18.27 the layer the game rendered for this eye with A's image (same fence): its transparents (and near texels) over the warp
                        afw_layer_view::Mapping layerView;
                        const auto layer=borrowAfwLayer(layerSource,GV_LAYER_TRANS|GV_LAYER_NEAR,false,[&](const GvLayer& x){
                            return ((x.flags&GV_LAYER_TRANS) || lztex[x.tex]) &&
                                afw_layer_view::build(x.poseB,sa.raw,sa.imgPose,late ? lateDst : own ? afwDst3 : afwDst,x.fovB,warpFov,layerView);
                        });
                        const auto& L=layer.layer;
                        const bool layerViewOk=layer.index>=0;
                        if (layerViewOk && (afw::afwl::occRatio = g_layOcc, true) && afw::afwl::composite(c, ring, e, L, ltex[L.tex], lztex[L.tex], texW, texH, h.img[idx[e]], h.w, h.h, g_layExposure, layerView, sa.dNear, (int)sa.tex)) {mirrorTransparents[e]=true;InterlockedIncrement64(&S->hostLayerDone);}
                        else if (layer.matched) { afw::afwl::nMiss++; InterlockedIncrement64(&S->hostLayerMiss); } else if (layer.any) { afw::afwl::nStale++; InterlockedIncrement64(&S->hostLayerStale); } else afw::afwl::nNoLayer++; }
                    if (!warped) { afw::nSkips++; S->hostAfwSkips++; } }
                bool pairWarped = false, pairCheap = false;
                const GvPose& pairDst=lateDest[e];
                const auto& motion=lateMotion[e];
                if (!warped && motion.available) {
                    const double mm=motion.mm, deg=motion.degrees;
                    const bool repeat=motion.repeat;
                    if (motion.warp && afw::init(eyeSc[0].fmt)) {
                        afw::Src A, B; A.tex = (int)best.tex; A.fence = best.fence; A.colour = tex[best.tex]; A.depth = dtex[best.tex]; A.cam.pose = best.pose; memcpy(A.cam.fov, best.fov, 16); A.cam.nearM = best.dNear; A.cam.dW = best.dW; A.cam.dH = best.dH; A.cam.moveBit = (best.flags & GV_SLOT_MOVEBIT) != 0;
                        const Shown &so = pick[1 - e]; if (g_pairLateFill && so.valid && dtex[so.tex] && so.dFrame == so.frame && so.dW && so.dH && so.tex != best.tex && !(so.flags & (GV_SLOT_FLAT | GV_SLOT_THEATER))) { B.tex = (int)so.tex; B.fence = so.fence; B.colour = tex[so.tex]; B.depth = dtex[so.tex]; B.cam.pose = so.pose; memcpy(B.cam.fov, so.fov, 16); B.cam.nearM = so.dNear; B.cam.dW = so.dW; B.cam.dH = so.dH; }
                        afw::views(texGen, tex, dtex, g_eyeBlit ? DXGI_FORMAT_R10G10B10A2_UNORM : texFmt, mtex); const float agree = S->afwAgree > 0.0f && S->afwAgree < 1.0f ? S->afwAgree : 0.03f;
                        const bool cheap = !g_pairLateFill && afw::afwp::warp(c, ring, e, A, pairDst, best.fov, h.img[idx[e]], h.w, h.h, g_eyeBlit ? eyeblit::paperWhite : 0.0f, repeat);   // 0.18.34 one pass, no kept result (pair_late_fill 1: the full warp with the other eye's filler, as 0.18.33)
                        if (cheap) pairCheap = true;
                        // Failure must take the ordinary HDR decode below, never a raw PQ copy.
                        if (cheap && g_eyeBlit) {
                            static bool logged=false;
                            if (!logged) { logged=true; logf("PAIRWARP: HDR10 depth correction active, paper white %.1f nits, output sRGB", eyeblit::paperWhite); }
                        }
                        if (cheap || (!g_eyeBlit && afw::warp(c, ring, e, A, B, pairDst, best.fov, h.img[idx[e]], h.w, h.h, agree, 0, true))) { warped = pairWarped = true; pairWarps++; if (repeat) pairRepeatWarps++;
                            lateMoveMm += mm; lateMoveDeg += deg; lateMoveN++; if (mm > lateMoveMmMax) lateMoveMmMax = mm; if (deg > lateMoveDegMax) lateMoveDegMax = deg; } else pairFail++; }
                    else pairSmall++;
                    const double em = pairWarped ? 0.0 : mm, ed = pairWarped ? 0.0 : deg; pairShown++; pairErrMm += em; pairErrDeg += ed; if (em > pairErrMmMax) pairErrMmMax = em; if (ed > pairErrDegMax) pairErrDegMax = ed; }   // the pose error of what is shown: 0 when warped to the display pose
                if (!warped) {
                    // Timestamp/readback work is an explicit benchmark, not
                    // a cost of enabling late warp. Native FG and theatre do
                    // not run that warp and cannot supply its baseline.
                    const bool pairCopyBenchmark = warpResourcesAvailable && g_pairBench && g_pairLate && afwA < 0 && !fgContext && !(best.flags & (GV_SLOT_FLAT | GV_SLOT_THEATER));
                    if (pairCopyBenchmark) afw::cpyt::begin(c, ring, e);
                    if (g_eyeBlit && &h == &eyeSc[e] && h.rtv) {   // 25 Nov: the 10-bit eye image into the 8-bit sRGB swapchain, drawn (a copy cannot change the format family)
                        eyeblit::draw(c, tex, best.tex, texGen, {h.rtv->GetCPUDescriptorHandleForHeapStart().ptr + (SIZE_T)idx[e] * h.step}, h.w, h.h);
                        if (pairCopyBenchmark) afw::cpyt::end(c, ring, e); }
                    else {
                    D3D12_RESOURCE_BARRIER br = barrier(h.img[idx[e]], D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST); c->ResourceBarrier(1, &br);
                    D3D12_TEXTURE_COPY_LOCATION dst{h.img[idx[e]], D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}, src{tex[best.tex], D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
                    c->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr); if (pairCopyBenchmark) afw::cpyt::end(c, ring, e);
                    br = barrier(h.img[idx[e]], D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_RENDER_TARGET); c->ResourceBarrier(1, &br); } }
                if (!warped && afwA < 0 && fgPublish && (best.flags & GV_SLOT_NATIVE))
                    render_bridge::guides(e, h.img[idx[e]], mtex[best.tex], dtex[best.tex], queue, c, texW, texH,
                        best.frame, best.dFrame, best.mvFrame, best.mvW, best.mvH, best.dW, best.dH, best.dNear, best.guideMs, best.guideJitter[0], best.guideJitter[1], best.guideCutSerial);
                if (best.fence != shown[e].fence || !shown[e].valid) S->hostCopied++; else S->hostReused++;
                shown[e] = best; if (warped) shown[e].pose = pairWarped ? pairDst : late ? lateDst : usedDst3 ? afwDst3 : afwDst;
                if (warpedFrom >= 0) { const Shown &sa = pick[warpedFrom]; memcpy(shown[e].fov, afw::trace[e].dfov, 16); shown[e].frame = sa.frame; shown[e].ticket = sa.ticket; shown[e].flags = sa.flags; }
                GvPose declOld;float declOldFov[4];
                if(g_hostLive){declOld=shown[e].pose;memcpy(declOldFov,shown[e].fov,16);}
                if (!warped && g_afwCopyOwn) { shown[e].pose = best.imgPose; memcpy(shown[e].fov, best.imgFov, 16); }   /* 0.18.72 owner A: a plain copy of a game image is declared with that image's own pose and frustum (was: shown[]'s - on a repeated image last present's warp destination) */
                if(g_hostLive) {   // Explicit forensic pose trace; actual image pose assignment above is unconditional.
                    using namespace pres; int path; GvPose fresh = best.imgPose; const GvPose content = warped ? shown[e].pose : best.imgPose; const float *cfov = warped ? shown[e].fov : best.imgFov;
                    if (afwA >= 0 && e == afwA) { path = warped ? LateOk : late ? LateFail : NativeCopy; fresh = pick[afwA].imgPose; }
                    else if (afwA >= 0) { path = warped ? (late ? WarpLate : WarpFresh) : WarpFail; fresh = afwDst3; }
                    else path = pairWarped ? PairWarp : S->afwOn ? NoAfw : PairCopy;
                    (void)declOld; (void)declOldFov;
                    note(e, path, afwA, shown[e].pose, shown[e].fov, content, cfov, fresh, afwA >= 0 ? pick[afwA].fence : best.fence, best.fence, best.imgFrame);
                    if (!warped && g_afwCopyOwn) { double dg, mm; delta(declOld, best.imgPose, dg, mm); if (dg >= 0.01 || mm >= 0.1 || memcmp(declOldFov, best.imgFov, 16)) wouldMiss++; } }   /* 0.18.52 audit 1520 FIX 1: A's flags, not this eye's last image's (a flat / theatre right image under the fixed eye declared the warp with v[e], no depth layer) */   // 0.18.12 rubric 3.6: declared with what it was built from - A's moment, this eye's frustum
                depShown[e].valid = false;   // v19 its depth, when the game sent depth for exactly this image
                if (afwA < 0 && pairWarped && !pairCheap && depthUse && acquire(depSc[e], dIdx[e])) { dAcq[e] = true; if (afw::depthOut(c, e, depSc[e].img[dIdx[e]])) { depShown[e].valid = true; depShown[e].nearM = best.dNear; } }   // 0.18.33 S6 the warp's own depth
                // The cheap late warp moves color only. Original depth belongs to
                // best.imgPose, not the new shown pose; attaching it would make a
                // depth-aware runtime reproject inconsistent geometry. A failed
                // full-warp depth acquisition must not fall back to it either.
                else if (!warped && afwA < 0 && depthSame && best.dW == texW && best.dH == texH && dtex[best.tex] && !(best.flags & (GV_SLOT_FLAT | GV_SLOT_THEATER)) && best.dFrame == best.frame && acquire(depSc[e], dIdx[e])) {
                    dAcq[e] = true; D3D12_RESOURCE_BARRIER db = barrier(depSc[e].img[dIdx[e]], D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_COPY_DEST); c->ResourceBarrier(1, &db);
                    c->CopyResource(depSc[e].img[dIdx[e]], dtex[best.tex]);
                    db = barrier(depSc[e].img[dIdx[e]], D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_DEPTH_WRITE); c->ResourceBarrier(1, &db);
                    depShown[e].valid = true; depShown[e].nearM = best.dNear; }
                else if (afwA >= 0 && depthUse) {
                    const auto& sa=pick[afwA];
                    const bool copied=e==afwA && !warped;
                    afw::Src N;
                    if(copied){
                        N.tex=(int)sa.tex;N.fence=sa.fence;N.depth=dtex[sa.tex];N.colour=tex[sa.tex];
                        N.cam.pose=g_afwCopyOwn ? sa.imgPose : sa.pose;
                        memcpy(N.cam.fov,g_afwCopyOwn ? sa.imgFov : sa.fov,16);
                        N.cam.nearM=sa.dNear;N.cam.dW=sa.dW;N.cam.dH=sa.dH;
                        N.barRows=afw_frame::barRows(sa.imgFlags,N.cam.dH);
                        if (g_afwResolve==3 && g_afwDepthPhase && (sa.imgFlags & GV_SLOT_CUT_VALID))
                            afw_source_view::phase(sa,N.rasterUV);
                    }
                    // B runs first. If it was rebuilt, require a fresh export
                    // and recheck A's key after any target changes in warp().
                    const bool resolved=warped && warpedFrom==afwA && afw::trace[e].success;
                    retainedDepth[e]=afwDepthEligible && (copied ?
                        retainedDepth[1-e] || (rebuiltDepth && cleanImageCalls && nativeDepthMatches(sa)) :
                        resolved && afw::trace[e].reused);
                    bool okd=retainedDepth[e];
                    if(!okd && acquire(depSc[e],dIdx[e])){
                        dAcq[e]=true;
                        okd=copied ? afw::nativeDepth(c,ring,N,depSc[e].img[dIdx[e]],h.w,h.h) :
                            warped && afw::depthOut(c,e,depSc[e].img[dIdx[e]]);
                        if(okd && resolved && afw::trace[e].actual==3 && !afw::trace[e].reused)
                            rebuiltDepth=true;
                    }
                    if(okd){depShown[e].valid=true;depShown[e].nearM=sa.dNear;}
                }
                // A synthesized eye lives in its fresh source's capture anchor.
                // Keep that mapping separately; never modify game/AFW metadata.
                world_sparks_host::mappings[e]=warpedFrom>=0?pick[warpedFrom]:best;
                auto &sparkMap=world_sparks_host::mappings[e];
                sparkMap.pose=shown[e].pose;memcpy(sparkMap.fov,shown[e].fov,16);
                sparkMap.epoch=shown[e].epoch;sparkMap.localOrigin=shown[e].localOrigin;
                sparkMap.flags=shown[e].flags;sparkMap.frame=shown[e].frame;sparkMap.fence=shown[e].fence;
                // Only depth belonging to THIS presented camera can occlude.
                // Do not sample a native source after a color-only late warp.
                if(warped && !(afwA<0&&pairCheap) && afw::lastKey[e].ok && afw::outD[e] &&
                   !memcmp(&afw::lastKey[e].displayDst,&shown[e].pose,sizeof(GvPose)))
                    sparkDepth[e]={afw::outD[e],D3D12_RESOURCE_STATE_COPY_SOURCE,h.w,h.h,
                                   afwA>=0?pick[afwA].dNear:best.dNear};
                else if(!warped && best.tex<GV_TEXCOUNT && borrowed_images::owns(best.tex) &&
                        best.dFrame==best.imgFrame && best.dW && best.dH &&
                        !memcmp(&shown[e].pose,&best.imgPose,sizeof(GvPose)) &&
                        !memcmp(shown[e].fov,best.imgFov,16) &&
                        !(S->content[2]>0&&(S->content[0]!=0||S->content[1]!=0||S->content[2]!=(int)h.w||S->content[3]!=(int)h.h)))
                    sparkDepth[e]={dtex[best.tex],D3D12_RESOURCE_STATE_COMMON,best.dW,best.dH,best.dNear};
            } else { fillBlank(c, h, idx[e], e); shown[e].valid = false; depShown[e].valid = false; }
        } else fillBlank(c, h, idx[e], e);
    }
    const bool captureMenu=obsMenu && shown[0].valid && (shown[0].flags&menuBits)==menuBits;
    // The menu uses only eye zero. Reuse the acquired, otherwise unpresented
    // partner for an aspect-correct recording. Never touch a 3D partner,
    // a held presentation, an unowned source or a previously released target.
    ObsScreenCopy recordedMenu{};
    if(acq[0] || acq[1] || !captureMenu)obsScreen={};
    if(captureMenu && !presentationHold && !fgRepeat && afwA<0 && acq[0] && acq[1] &&
       ch[0]==&eyeSc[0] && ch[1]==&eyeSc[1] && shown[1].valid &&
       (shown[0].flags&menuBits)==menuBits && (shown[1].flags&menuBits)==menuBits &&
       shown[0].epoch==shown[1].epoch && shown[0].frame==shown[1].frame &&
       shown[0].tex<GV_TEXCOUNT && borrowed_images::owns(shown[0].tex) &&
       eyeSc[1].rtv && idx[1]<eyeSc[1].n){
        auto &s=shown[0];auto &dest=eyeSc[1];
        const auto crop=screenRect(eyeSc[0].w,eyeSc[0].h,(s.flags&GV_SLOT_CROP169)!=0);
        // Crop from the source only. A movie's content rect is never a
        // second crop on the destination and cannot change the OBS extent.
        const XrRect2Di bounds{{0,0},{int32_t(dest.w),int32_t(dest.h)}};
        const auto rect=[](XrRect2Di r){return D3D12_RECT{r.offset.x,r.offset.y,
            r.offset.x+r.extent.width,r.offset.y+r.extent.height};};
        auto rt=dest.rtv->GetCPUDescriptorHandleForHeapStart();rt.ptr+=SIZE_T(idx[1])*dest.step;
        if(obsPicture.record(dev,c,ring,tex[s.tex],rect(crop),theatreAspect(crop,s.flags),
                            g_eyeBlit?eyeblit::paperWhite:0.f,dest.fmt,rt,rect(bounds)))
            recordedMenu={texGen,s.epoch,s.frame,s.tex,s.fence,bounds};
    }
    // Eye zero is the only source of ql below. Reused images already have
    // opaque alpha. Do not touch a released image, the HUD or either 3D eye.
    if(theatre_capture::needed(obsCapturePresent,useGame&&gameFresh,acq[0],ch[0]==&eyeSc[0],
                               shown[0].valid,(shown[0].flags&GV_SLOT_THEATER)!=0)){
        const auto &screen=eyeSc[0];
        if(screen.rtv&&idx[0]<screen.n){
            auto target=screen.rtv->GetCPUDescriptorHandleForHeapStart();
            target.ptr+=SIZE_T(idx[0])*screen.step;
            const bool recorded=theatreAlpha.record(c,screen.fmt,target,screen.w,screen.h);
            static LONG noted=0;
            if(recorded&&noted!=texGen){
                noted=texGen;
                logf("OBS Mirror: opaque theatre alpha recorded on menu source gen %ld",texGen);
            }
        }
    }
    for(int e=0;e<2;++e){
        auto &map=world_sparks_host::mappings[e];
        if(!shown[e].valid||map.epoch!=shown[e].epoch||map.localOrigin!=shown[e].localOrigin||
           map.fence!=shown[e].fence||map.frame!=shown[e].frame||memcmp(&map.pose,&shown[e].pose,sizeof(GvPose)))
            map.valid=false;
    }
    const auto practiceModels=first_steps_gpu::record(c,uiDisplayViews,practiceTitle&&first_steps_host::room.active,practicePanel.page.part,first_steps_panel::sceneCard(practicePanel));
    // Recovery is local to the optional blood/spark draw. Never rewrite the
    // published native camera or use a different AFW tick's anchor.
    const bool sparkEligible=useGame&&gameFresh&&headOk&&originTimeValid&&!presentationHold;
    bool sparkAnchorRestored=false;
    auto sparkFrame=[&]{
        auto &pair=world_sparks_host::mappings;
        const bool pending=S->worldSparkSeq||S->wipeDropletSeq||gvCombatBloodPending(S,ovNow);
        world_sparks_host::DirectEyes direct{};
        // Both eyes must be ours on this submission. Never write on a repeat,
        // a released image, a flat panel, or just one eye of an incomplete pair.
        if(obsCapturePresent && sparkEligible && !fgRepeat && !fgFlat && pending){
            direct.format=eyeSc[0].fmt;
            for(int e=0;e<2;++e){
                const auto &eye=eyeSc[e];
                if(!acq[e] || ch[e]!=&eye || eye.broken || !eye.rtv || idx[e]>=eye.n ||
                    !eye.img[idx[e]] || eye.fmt!=direct.format || !shown[e].valid)continue;
                const auto r=screenRect(eye.w,eye.h,false);
                direct.rect[e]={r.offset.x,r.offset.y,r.offset.x+r.extent.width,r.offset.y+r.extent.height};
                direct.rt[e]=eye.rtv->GetCPUDescriptorHandleForHeapStart();
                direct.rt[e].ptr+=SIZE_T(idx[e])*eye.step;
            }
        }
        const auto record=[&](const Shown (&views)[2]){
            world_sparks_host::SceneLight light{};
            // Read only the real source picked and fenced for this submission.
            // A cropped panel, stale slot or missing lease must stay untouched.
            if(sparkEligible && !fgFlat && S->texGen==texGen && gvCombatBloodPending(S,ovNow) &&
               (!S->content[2] || (!S->content[0] && !S->content[1] &&
                 S->content[2]==int(texW) && S->content[3]==int(texH)))){
                for(int j=0;j<(afwA>=0?1:2);++j){
                    const auto& src=pick[afwA>=0?afwA:j];
                    if(!src.valid || !src.imgFrame || !src.fence || src.epoch!=(u32)imageEpoch ||
                       src.localOrigin!=displayOrigin || src.tex>=GV_TEXCOUNT ||
                       !borrowed_images::owns(src.tex) || !borrowed_images::entries[src.tex].used ||
                       !borrowed_images::entries[src.tex].keep)continue;
                    if(light.bind(tex[src.tex],src,g_eyeBlit?eyeblit::paperWhite:0.f))break;
                }
            }
            return world_sparks_host::record(c,views,sparkDepth,sparkEligible,(u32)imageEpoch,displayOrigin,ovNow,ring,
                                             obsCapturePresent?&direct:nullptr,light.image?&light:nullptr);
        };
        if(pending && sparkEligible && S->mode==4 && !S->afwOn && afwA<0 &&
           bool(pair[0].ancOk)!=bool(pair[1].ancOk) &&
           !((pair[0].flags|pair[1].flags)&(GV_SLOT_FLAT|GV_SLOT_THEATER|GV_SLOT_NATIVE))){
            Shown restored[2]={pair[0],pair[1]};
            sparkAnchorRestored=world_spark_event::restoreFrozenAnchor(restored,true,(u32)imageEpoch,displayOrigin);
            if(sparkAnchorRestored)return record(restored);
        }
        return record(pair);
    }();
    const auto &mirrorSource=pick[afwA>=0?afwA:spectator::newestEye(0,pick[0].valid,pick[1].valid,pick[0].fence,pick[1].fence)];
    const bool mirrorFlat=mirrorSource.valid && (mirrorSource.flags&(GV_SLOT_FLAT|GV_SLOT_THEATER));
    if(!deferMirror) spectator_host::captureEyes(c,pick,acq,afwA,mirrorFlat,
        useGame&&gameFresh&&!presentationHold&&!fgRepeat&&!first_steps_host::room.active,displayOrigin);
    const int headsetSlot=ring;
    const bool afwListMarked=afwA>=0 && afw_trace::tailProbe.due(frameWaitDone) &&
        afw::trace[1-afwA].success && !afw::trace[1-afwA].reused &&
        afw_trace::tailProbe.mark(c,headsetSlot);
    const bool headsetListQueued=submitCl();                            // work is on the queue BEFORE release (review #1)
    // The warp key is recorded while building the list. If queueing
    // failed, neither eye's last writes can establish reusable coverage.
    if(!headsetListQueued && afwA>=0)afw::lastKey[0].ok=afw::lastKey[1].ok=false;
    if(uiAcq || mirrorDraw) uiRetireFence=ownVal[ring];
    // submitCl can fail after execution. Never free a sampled HUD texture on
    // failure alone, only after this queue's recorded fence actually advances.
    if(afwUi.fence) {
        // A solid-only hidden panel does not sample the shared texture.
        // Its unconverted wrist, when present, still takes the raw image.
        if(mirrorDraw || (uiAcq && (hudRegion.draw || wrAcq)))afwHudReaders.submitted(afwUi,ownVal[ring]);
        else afwHudReaders.retire(*S,0); // metadata-only claim, no new GPU use
    }else if(uiPick.valid){
        if(uiAcq)afwHudReaders.legacySubmitted(uiPick.tex,ownVal[ring]);
        else afwHudReaders.retire(*S,0);
    }
    spectator_host::captureSubmitted(ownVal[ring],headsetListQueued);
    first_steps_panel::release(practicePanel);
    if(practiceModels.acquired)release(first_steps_gpu::eyes);
    world_sparks_host::release(sparkFrame);
    // The source copies are queued and their leases survive until our GPU fence.
    // Do not make the producer wait through xrEndFrame's presentation interval.
    const u32 acceptedNative=render_bridge::previousFrame[0];
    const bool selectedAccepted=pick[0].valid && pick[1].valid &&
        pick[0].frame==acceptedNative && pick[1].frame==acceptedNative &&
        pick[0].epoch==(u32)imageEpoch && pick[1].epoch==(u32)imageEpoch;
    const u64 lastReceipt=selectedAccepted ? 0 : (u64)InterlockedCompareExchange64(&S->nativeFgAccepted,0,0);
    InterlockedExchange64(&S->nativeFgAccepted,(LONG64)render_policy::nativePairAcknowledged(
        fgContext && render_bridge::active && !presentationHold && fgNow-fgFrameAt<250,(u32)imageEpoch,
        acceptedNative,render_bridge::previousFrame[1],selectedAccepted,lastReceipt));
    bool eyeReleased[2]{};
    for (int e = 0; e < 2; e++) if (acq[e]) eyeReleased[e]=release(*ch[e]);
    if(headsetListQueued && eyeReleased[0] && eyeReleased[1] && recordedMenu.fence)
        obsScreen=recordedMenu;
    for (int e = 0; e < 2; e++) if (bgAcq[e]) {
        const bool released=release(blank[e]);
        if(e==0)obsBlackReady=headsetListQueued && released && S->mode!=GV_MODE_TEST;
    }
    for (int e = 0; e < 2; e++) if (dAcq[e]) {
        const bool released=release(depSc[e]);
        // everReleased may describe an older image. AFW depth must match
        // this submission's color, including on a subsequent menu hold.
        if (afwA>=0 && !(headsetListQueued && eyeReleased[e] && released)) depShown[e].valid=false;
    }
    const bool hudReleased=uiAcq && release(uiSc);
    const bool wrReleased=wrAcq && release(wrist::sc);
    const bool wuiReleased=wuiAcq && release(wuiSc);
    const bool haveWrist=wrReleased || (reuseParts && partsStamp.wrist);
    const bool haveWorld=wuiReleased || (reuseParts && wuiN);
    if (gaAcq) { release(gauge::sc); gauge::haveImage = true; }
    if (fxAcq) { release(fx::sc); fx::haveImage = fxRecorded; }
    if(ovAcq){
        ov::haveImage=release(ov::sc)&&ovWritten;
        if(ov::haveImage){ov::sigDrawn=ov::sigOf(ovNow);ov::stripImage=ov::cur.activity!=0;}
    }
    display_hud::finish(headsetListQueued,ovNow);
    if(retainedDepth[0] || retainedDepth[1]){
        // A failed B release may leave a stale image available in its
        // swapchain. Never pair it with a retained A, even on a menu hold.
        if(!headsetListQueued || !eyeReleased[0] || !eyeReleased[1] || !cleanImageCalls ||
           !depShown[0].valid || !depShown[1].valid || afwA<0 || !retainedDepth[afwA] ||
           !(retainedDepth[1-afwA] || (rebuiltDepth && dAcq[1-afwA])))
            depShown[0]=depShown[1]=DepShown{};
    }
    // A diagnostic capture may run its own reference warps. Keep only
    // completion and reuse from the actual headset commands for pacing.
    const bool afwBuilt=afwA>=0 && afw::trace[1-afwA].success;
    const bool afwCached=afwBuilt && afw::trace[1-afwA].reused;
    const u64 headsetFence=ownVal[headsetSlot];
    afw_trace::note(pick,afwA,imageEpoch,headsetFence,afwA<0 || g_hostLive!=0);
    afwcap::motionDemand(afwBuilt && headsetListQueued && eyeReleased[0] && eyeReleased[1] &&
                         afw::trace[1-afwA].actual==3,imageEpoch);
    const bool captureWarp=warpResourcesAvailable && views && afwcap::wanted();
    if (captureWarp) afwcap::take(v, eyeSc[0].fmt);   // 0.18.28 Ctrl+Alt+F9 / GoTVR\\afwcap.go: the AFW capture (Phase 0 metric)
    XrCompositionLayerProjectionView pv[2]; bool layerOk = true; XrCompositionLayerDepthInfoKHR di[2]; bool anyDepth = false;
    for (int e = 0; e < 2; e++) {
        pv[e] = {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
        Chain *use = ch[e];
        bool imageIsGame = useGame && acq[e] && shown[e].valid;
        if (!xr_local_origin::image(true,(shown[e].flags&GV_SLOT_FLAT)!=0,shown[e].localOrigin,displayOrigin,originTimeValid)) { use=&blank[e];imageIsGame=false; }
        if (!use->everReleased) { use = &blank[e]; imageIsGame = false; }        // never reference an unreleased chain (review #4)
        if (!use->everReleased) { layerOk = false; break; }
        if (!acq[e] && useGame && use == ch[e]) imageIsGame = shown[e].valid;   // last released game image is still what it shows
        if (imageIsGame && !(shown[e].flags & GV_SLOT_FLAT)) {
            const GvPose &p = shown[e].pose;   // declare exactly what the image was rendered with
            pv[e].pose.orientation = {p.q[0], p.q[1], p.q[2], p.q[3]}; pv[e].pose.position = {p.p[0], p.p[1], p.p[2]};
            pv[e].fov = {shown[e].fov[0], shown[e].fov[1], shown[e].fov[2], shown[e].fov[3]};
        } else if (views) { pv[e].pose = v[e].pose; pv[e].fov = v[e].fov; }
        else { pv[e].pose.orientation.w = 1; pv[e].fov = {-0.9f, 0.9f, 0.9f, -0.9f}; }
        pv[e].subImage.swapchain = use->sc; pv[e].subImage.imageRect = {{0, 0}, {(int32_t)use->w, (int32_t)use->h}};
        if (imageIsGame && use == &eyeSc[e]) {   // v8: only the picture, not the game's letterbox bars, spans the eye frustum
            const int32_t *k = presentationHold ? shown[e].presentationRect : S->content;
            if (k[2] > 0 && k[3] > 0 && k[0] >= 0 && k[1] >= 0 && k[0] + k[2] <= (int32_t)use->w && k[1] + k[3] <= (int32_t)use->h) pv[e].subImage.imageRect = {{k[0], k[1]}, {k[2], k[3]}};
            if(!presentationHold) {
                const auto &r=pv[e].subImage.imageRect;shown[e].presentationRect[0]=r.offset.x;shown[e].presentationRect[1]=r.offset.y;
                shown[e].presentationRect[2]=r.extent.width;shown[e].presentationRect[3]=r.extent.height;shown[e].presentationRectValid=true;
            }
            if (depShown[e].valid && (dAcq[e] || retainedDepth[e] || fgRepeat) && depSc[e].everReleased && !(shown[e].flags & (GV_SLOT_FLAT | GV_SLOT_THEATER)) && !(S->afwOn && (S->afwDebug & 4))) {   // v19 the depth of exactly this image; 0.18.7 not with afw_depth_layer 0 (afwDebug bit 2)
                di[e] = {XR_TYPE_COMPOSITION_LAYER_DEPTH_INFO_KHR}; di[e].subImage.swapchain = depSc[e].sc; di[e].subImage.imageRect = pv[e].subImage.imageRect;
                di[e].minDepth = 0.0f; di[e].maxDepth = 1.0f; di[e].nearZ = INFINITY; di[e].farZ = depShown[e].nearM;   // reversed-Z, infinite far: depth 0 = infinity, 1 = the near plane
                pv[e].next = &di[e]; anyDepth = true;
            }
        }
    }
    if (anyDepth && (!pv[0].next || !pv[1].next)) { pv[0].next = pv[1].next = nullptr; anyDepth = false; }   // both eyes or neither
    { static u64 lastL = 0; static FILETIME ftL{}; const u64 tl = GetTickCount64(); if (tl - lastL >= 1000) { lastL = tl;   // 0.18.65 research afw_live_keys (default 0): GoTVR\hostlive.txt read when it changes - one session, several configurations (audits 0120 / 0121 perf row)
        wchar_t lf[MAX_PATH]; swprintf(lf, MAX_PATH, L"%ls\\hostlive.txt", g_dir); WIN32_FILE_ATTRIBUTE_DATA fa; if (GetFileAttributesExW(lf, GetFileExInfoStandard, &fa) && CompareFileTime(&fa.ftLastWriteTime, &ftL) != 0) { ftL = fa.ftLastWriteTime;
            if (FILE *lfp = _wfopen(lf, L"r")) { char kk[64]; int vv; while (fscanf(lfp, "%63s %d", kk, &vv) == 2) {
                { const auto old=g_r3Policy; if(g_r3Policy.set(kk,vv)) { if(old.disabled!=g_r3Policy.disabled || old.ownership!=g_r3Policy.ownership)logf("HOSTLIVE: %s %d (session only; resolve cache invalidated by policy mask)",kk,vv);continue; } }
                if(!g_hostLive)continue; // existing research commands retain their original enable gate

                if (!strcmp(kk, "afw_resolve") && (vv == 1 || vv == 2 || vv == 3) && vv != g_afwResolve) { logf("HOSTLIVE: afw_resolve %d -> %d (hostlive.txt, not saved)", g_afwResolve, vv); g_afwResolve = vv; }
                else if (!strcmp(kk, "afw_late_warp") && (vv == 0 || vv == 1) && vv != g_afwLate) { logf("HOSTLIVE: afw_late_warp %d -> %d (hostlive.txt, not saved)", g_afwLate, vv); g_afwLate = vv; }
                else if (!strcmp(kk,"afw_r3_match_grid") && (vv==0 || vv==1) && g_afwMatchGrid!=(vv!=0)) {
                    g_afwMatchGrid=vv!=0; logf("HOSTLIVE: afw_r3_match_grid %d",int(g_afwMatchGrid)); }
                else if (!strcmp(kk,"afw_r3_image_space") && (vv==0 || vv==1) && g_afwImageSpace!=(vv!=0)) {
                    g_afwImageSpace=vv!=0; logf("HOSTLIVE: afw_r3_image_space %d",int(g_afwImageSpace)); }
                else if (!strcmp(kk,"afw_r3_depth_phase") && (vv==0 || vv==1) && g_afwDepthPhase!=(vv!=0)) {
                    g_afwDepthPhase=vv!=0; logf("HOSTLIVE: afw_r3_depth_phase %d",int(g_afwDepthPhase)); }
                else if (!strcmp(kk, "afw_r3_early_cpx") && vv >= 0 && vv <= 400 && fabsf(vv / 100.0f - g_afwR3Early) > 1e-4f) { logf("HOSTLIVE: afw_r3_early_px %.2f -> %.2f (hostlive.txt, in 1/100 px, not saved)", g_afwR3Early, vv / 100.0f); g_afwR3Early = vv / 100.0f; }
                else if (!strcmp(kk, "afw_r3_grid") && (vv == 2 || vv == 3 || vv == 4) && vv != g_afwR3Grid) { logf("HOSTLIVE: afw_r3_grid %d -> %d (hostlive.txt, not saved)", g_afwR3Grid, vv); g_afwR3Grid = vv; }
                else if (!strcmp(kk, "afw_r3_bench") && (vv == 0 || vv == 1) && vv != g_afwR3Bench) { logf("HOSTLIVE: afw_r3_bench %d -> %d (hostlive.txt, not saved)", g_afwR3Bench, vv); g_afwR3Bench = vv; }
                else if (!strcmp(kk, "afw_copy_own_pose") && (vv == 0 || vv == 1) && vv != g_afwCopyOwn) { logf("HOSTLIVE: afw_copy_own_pose %d -> %d (hostlive.txt, not saved)", g_afwCopyOwn, vv); g_afwCopyOwn = vv; }
                else if (!strcmp(kk, "afw_pres_dump") && vv > 0 && vv != presDumpSeen) { presDumpSeen = vv; presDumpReq = true; logf("HOSTLIVE: afw_pres_dump %d - the last 256 presents to presents_%d.txt", vv, vv); }
                else if (!strcmp(kk, "afw_r3_grips") && (vv == 0 || vv == 1) && vv != g_afwGrips) { logf("HOSTLIVE: afw_r3_grips %d -> %d (hostlive.txt, not saved)", g_afwGrips, vv); g_afwGrips = vv; } }
              fclose(lfp); } } } }
    if (presDumpReq) { afw_trace::dump(presDumpSeen); presDumpReq = false; using namespace pres;   // 0.18.72 owner A / R3-5: the last 256 presents (both eyes), oldest first
        wchar_t pf[MAX_PATH]; swprintf(pf, MAX_PATH, L"%ls\\presents_%d.txt", g_dir, presDumpSeen);
        if (FILE *f = _wfopen(pf, L"w")) { fprintf(f, "# %s\n# frame eye afwA path ok fenceA fenceB imgFrame | decl-content deg mm | content-fresh deg mm | decl q xyzw p xyz | content q p | fresh q p\n", HOST_VERSION);
            const u32 n0 = head > 256u ? head - 256u : 0u; for (u32 i = n0; i < head; i++) { const Rec &r = pring[i & 255u]; GvPose d, c, fr; memcpy(d.q, r.decl, 16); memcpy(d.p, r.decl + 4, 12); memcpy(c.q, r.content, 16); memcpy(c.p, r.content + 4, 12); memcpy(fr.q, r.fresh, 16); memcpy(fr.p, r.fresh + 4, 12);
                double a1, m1, a2, m2; delta(d, c, a1, m1); delta(c, fr, a2, m2);
                fprintf(f, "%llu %d %d %d %d %llu %llu %u | %.4f %.3f | %.4f %.3f | %.6f %.6f %.6f %.6f %.5f %.5f %.5f | %.6f %.6f %.6f %.6f %.5f %.5f %.5f | %.6f %.6f %.6f %.6f %.5f %.5f %.5f\n", (unsigned long long)r.frame, r.eye, (int)r.afwA - 1, r.path, r.ok, (unsigned long long)r.fa, (unsigned long long)r.fb, r.imgFrame, a1, m1, a2, m2,
                        d.q[0], d.q[1], d.q[2], d.q[3], d.p[0], d.p[1], d.p[2], c.q[0], c.q[1], c.q[2], c.q[3], c.p[0], c.p[1], c.p[2], fr.q[0], fr.q[1], fr.q[2], fr.q[3], fr.p[0], fr.p[1], fr.p[2]); }
            fclose(f); } }
    if(g_hostLive) {   // Explicit forensic pose report; compact timing/health reports remain independent.
        using namespace pres; static u64 t10 = 0, t60 = 0; static u64 a10[2][kPaths] = {}, a60[2][kPaths] = {}, x10[4] = {}, x60[4] = {}, r10[5] = {}, r60[5] = {}; const u64 tn = GetTickCount64();
        auto line = [&](const char *tag, u64 (&a)[2][kPaths], u64 (&x)[4], u64 (&r)[5]) { char b[1400]; int o = 0; u64 tot = 0;
            for (int k = 0; k < kPaths; k++) { const u64 l = n[0][k] - a[0][k], rr = n[1][k] - a[1][k]; tot += l + rr; if (l + rr) o += snprintf(b + o, sizeof b - o, "%s%s L %llu R %llu", o ? ", " : "", kName[k], (unsigned long long)l, (unsigned long long)rr); }
            const u64 ex = exact - x[0], lt = late - x[1], ms = miss - x[2], wm = wouldMiss - x[3];
            logf("PRESENTS/%s: %llu eye presents - %s | no AFW eye: letterboxed %llu, no depth %llu, depth of another frame %llu, no depth size %llu, flat / theatre / none %llu | exact-eye-pose: hits %llu (exact %llu + late-warped to the display pose %llu), MISSES %llu (copies that 0.18.71 would have declared with another pose: %llu; afw_copy_own_pose %d)",
                 tag, (unsigned long long)tot, o ? b : "none", (unsigned long long)(refuse[0] - r[0]), (unsigned long long)(refuse[1] - r[1]), (unsigned long long)(refuse[2] - r[2]), (unsigned long long)(refuse[3] - r[3]), (unsigned long long)(refuse[4] - r[4]),
                 (unsigned long long)(ex + lt), (unsigned long long)ex, (unsigned long long)lt, (unsigned long long)ms, (unsigned long long)wm, g_afwCopyOwn);
            memcpy(a, n, sizeof a); x[0] = exact; x[1] = late; x[2] = miss; x[3] = wouldMiss; memcpy(r, refuse, sizeof r); };
        if (!t10) { t10 = t60 = tn; memcpy(a10, n, sizeof a10); memcpy(a60, n, sizeof a60); }
        if (S->afwOn && tn - t10 >= 10000) { t10 = tn; line("10s", a10, x10, r10);
            if (miss || late) logf("PRESENTS (session): misses %.3f deg / %.2f mm mean, %.3f deg / %.2f mm max | late-warped presents moved from the fresh generation's pose %.3f deg / %.2f mm mean, %.3f deg / %.2f mm max",
                miss ? missDeg / (double)miss : 0.0, miss ? missMm / (double)miss : 0.0, missDegMax, missMmMax, late ? lateDeg / (double)late : 0.0, late ? lateMm / (double)late : 0.0, lateDegMax, lateMmMax); }
        if (S->afwOn && tn - t60 >= 60000) { t60 = tn; line("60s", a60, x60, r60); } }
    { static u64 lastA = 0, w0 = 0, k0 = 0, o0 = 0, r0 = 0, d0 = 0, n0 = 0, q0 = 0, p0[5] = {}, g0 = 0, gn0 = 0; const u64 tn = GetTickCount64(); if (warpResourcesAvailable && tn - lastA > 10000) { lastA = tn;
        const u64 pa = afw::pxCnt[0] - p0[0], pb = afw::pxCnt[1] - p0[1], pf = afw::pxCnt[2] - p0[2], pu = afw::pxCnt[3] - p0[3], ptr = afw::pxCnt[4] - p0[4], pt = pa + pb + pf + pu; const double gms = afw::gpuMsAvg(g0, gn0);
        if (afw::nWarps != w0 || afw::nSkips != k0 || S->afwOn) logf("AFW/10s: %s | the other eye built %llu times (GPU %.2f ms each, slowest %.2f), shown again unchanged %llu, with its own last image as a hole filler %llu, not built (no depth for the newest image / not ready) %llu"
            ", depth to the runtime %llu | new native images %llu (the same eye twice in a row %llu) | their pose tickets: next headset frame %llu, the same pose again %llu, skipped pose tickets %llu (in %llu jumps), none %llu; first selected %.2f frames after their pose's frame on average (max %u) | its pixels (1 in 256 sampled): the other eye's newest %.1f %%, this eye's own last image %.1f %% (holes / mode 2), stretched background %.1f %%, this eye's own last image unwarped (a hole beside something near / nothing found) %.1f %% | view %ld (bit 0 tint, bit 1 own image first), agree %.3f",
            S->afwOn ? "ON" : "off", (unsigned long long)(afw::nWarps - w0), gms, afw::gpuMsMax(), (unsigned long long)(afw::nReused - r0), (unsigned long long)(afw::nOwnSrc - o0), (unsigned long long)(afw::nSkips - k0), (unsigned long long)(afw::nDepthOut - d0), (unsigned long long)(afw::nNative - n0), (unsigned long long)(afw::nRepeat - q0),
            (unsigned long long)afw::tk.next, (unsigned long long)afw::tk.same, (unsigned long long)afw::tk.missed, (unsigned long long)afw::tk.jumps, (unsigned long long)afw::tk.none, afw::tk.ageN ? (double)afw::tk.ageSum / afw::tk.ageN : 0.0, afw::tk.ageMax,
            pt ? 100.0 * pa / pt : 0.0, pt ? 100.0 * pb / pt : 0.0, pt ? 100.0 * pf / pt : 0.0, pt ? 100.0 * pu / pt : 0.0, (long)S->afwDebug, (double)S->afwAgree);
        if (g_afwTBench && S->afwOn) { double cm = 0, tm = 0; if (afw::tBenchResult(cm, tm)) logf("AFW TBENCH: 16 x back to back - the temporal passes (W2 splat + index) %.3f ms, the map clear %.3f ms each: the temporal passes = %.1f map clears (afw_temporal_bench, research)", tm, cm, cm > 0 ? tm / cm : 0.0); afw::tBenchReq = true; }
        if (S->afwOn) { int nr = 0; const double mb = afw::vramMB(&nr); static u64 hf0 = 0, ht0 = 0; const u64 hfn = (u64)S->hostFrames, htn = GetTickCount64(); const double hfps = ht0 && htn > ht0 ? (hfn - hf0) * 1000.0 / (double)(htn - ht0) : 0.0; hf0 = hfn; ht0 = htn;
            logf("AFW/10s: VRAM - the warp's own targets %.1f MB (%d resources) | host frames %.1f per s, display rate %.1f Hz (the runtime's at start; 0 = not reported)", mb, nr, hfps, (double)g_dispHzLog); }
        if (g_afwR3Bench && S->afwOn) { double sa = 0, sb = 0, cm = 0; if (afw::r3BenchResult(sa, sb, cm)) logf("AFW R3BENCH: 16 x back to back - seed A %.3f ms, seed B %.3f ms, the compose %.3f ms each (sum %.3f; afw_r3_bench, research)", sa, sb, cm, sa + sb + cm); afw::r3BenchReq = true; }
        if (g_afwTAb && S->afwOn) { logf("AFW A/B: the window above ran with the temporal source %s; the next one %s (afw_temporal_ab, research)", g_afwTemporalH ? "ON" : "OFF", g_afwTemporalH ? "OFF" : "ON"); g_afwTemporalH ^= 1; }
        if (S->afwOn && (nHeroLayer || nHeroMiss || afw::nHeroWarps)) { logf("AFW/10s: native hands (afw_native_hands, game nhero.h) - warps with the game's hero layer %llu (splatted %llu), images with a hero bit but no layer found %llu, splat pipeline missing %llu", (unsigned long long)nHeroLayer, (unsigned long long)afw::nHeroWarps, (unsigned long long)nHeroMiss, (unsigned long long)afw::nHeroNoPso); nHeroLayer = nHeroMiss = 0; afw::nHeroWarps = afw::nHeroNoPso = 0; }   // 0.18.43
        { static u64 t0 = 0, n0 = 0; const u64 dt = afw::nTemporal - t0, dn = afw::nNoMv - n0; t0 = afw::nTemporal; n0 = afw::nNoMv; if (S->afwOn && afw::g_tOn) logf("AFW/10s: temporal source (afw_temporal, W2) in %llu warps, no MV %llu (near %.2f m, ignore %.1f px)", (unsigned long long)dt, (unsigned long long)dn, afw::g_tNearM, afw::g_tIgnPx); }   // 0.18.32
        if (S->afwOn && g_afwResolve == 3) {   // 0.18.53 resolve 3's beat line (guide 14.1): every warp drawn or refused with its reason, the ladder's classes (1 pixel in 256)
            logf("AFW/10s: stable image frame requests %u, reused %u, matched grids %u",afwImageSpaceCount,afwImageSpaceReuse,afwMatchedGrids);
            afwImageSpaceCount=afwImageSpaceReuse=afwMatchedGrids=0;
            afw::repeatReport();
            if(afw::guardDraws) {
                logf("AFW/10s: extra lens margin %llu draws, %.1f %% of output beyond guard",
                    (unsigned long long)afw::guardDraws,100.0*afw::guardColumns/afw::fullColumns);
                if(afw::maskDraws && afw::framePixels)
                    logf("AFW/10s: visible mesh %llu draws, additional %.2f %% guarded",
                         (unsigned long long)afw::maskDraws,100.0*afw::maskPixels/afw::framePixels);
                afw::maskDraws=afw::maskPixels=afw::framePixels=0;
                afw::guardDraws=afw::guardColumns=afw::fullColumns=0;
            }
            static u64 lastDefault=0,lastCommon=0;
            static u64 lastFastUpright=0,lastFastUprightStill=0,lastFastFree=0,lastFastNoBlade=0;
            static u64 lastUprightEmpty=0,lastUprightEmptyStill=0,lastDownBlade=0,lastDownMove=0;
            static u64 lastDownEmpty=0,lastDownEmptyStill=0;
            logf("AFW/10s: masked optimized shader draws %llu, depth raster phase %s, requests with both %u, one %u, none %u, peak fresh offset %.4f depth px, common %llu, SM6 selections upright %llu, still %llu, free %llu, noBlade %llu, uprightEmpty %llu, stillEmpty %llu, downBlade %llu, downMoving %llu, downEmpty %llu, downEmptyStill %llu",
                 (unsigned long long)(afw::r3::nDefault-lastDefault),
                 g_afwDepthPhase?"on":"off",afwPhaseRead[2],afwPhaseRead[1],afwPhaseRead[0],afwPhaseMax,(unsigned long long)(afw::r3::nCommon-lastCommon),
                 (unsigned long long)(afw::r3::nFastUpright-lastFastUpright),
                 (unsigned long long)(afw::r3::nFastUprightStill-lastFastUprightStill),
                 (unsigned long long)(afw::r3::nFastFree-lastFastFree),
                 (unsigned long long)(afw::r3::nFastNoBlade-lastFastNoBlade),
                 (unsigned long long)(afw::r3::nFastUprightEmpty-lastUprightEmpty),
                 (unsigned long long)(afw::r3::nFastUprightEmptyStill-lastUprightEmptyStill),
                 (unsigned long long)(afw::r3::nDownBlade-lastDownBlade),
                 (unsigned long long)(afw::r3::nDownMove-lastDownMove),
                 (unsigned long long)(afw::r3::nDownEmpty-lastDownEmpty),
                 (unsigned long long)(afw::r3::nDownEmptyStill-lastDownEmptyStill));
            lastDefault=afw::r3::nDefault;lastCommon=afw::r3::nCommon;
            lastFastUpright=afw::r3::nFastUpright;
            lastFastUprightStill=afw::r3::nFastUprightStill;
            lastFastFree=afw::r3::nFastFree;
            lastFastNoBlade=afw::r3::nFastNoBlade;
            lastUprightEmpty=afw::r3::nFastUprightEmpty;
            lastUprightEmptyStill=afw::r3::nFastUprightEmptyStill;
            lastDownBlade=afw::r3::nDownBlade;lastDownMove=afw::r3::nDownMove;
            lastDownEmpty=afw::r3::nDownEmpty;lastDownEmptyStill=afw::r3::nDownEmptyStill;
            afwPhaseRead[0]=afwPhaseRead[1]=afwPhaseRead[2]=0; afwPhaseMax=0.0f;
            static u64 d0 = 0, b0 = 0, r0 = 0, p0 = 0, t0 = 0, c0[8] = {}; using namespace afw; const u64 cs[8] = {r3::cls[0] - c0[0], r3::cls[1] - c0[1], r3::cls[2] - c0[2], r3::cls[3] - c0[3], r3::cls[4] - c0[4], r3::cls[5] - c0[5], r3::cls[6] - c0[6], r3::cls[7] - c0[7]}; u64 ct = 0; for (u64 v : cs) ct += v;
            const afw_pacing::HandSamples hands(cs[0],cs[4],r3::nStill,ct);
            logf("AFW/10s: RESOLVE3 drawn %llu | refused: no own previous image %llu, afw_anchor_rebase 0 %llu, pipelines missing %llu, seed maps failed %llu | pixels: F hands %.1f %%, H world %.1f %%, F world %.1f %%, H fallback %.1f %%, H hands unseen %.1f %%, fill %.1f %%, near-miss %.1f %%, last resort (no world seed on the row: the nearer miss) %.1f %% (of %llu sampled; the hero layer's pixels are resolve 1's and not counted) | F hands includes matched own-eye color",
                 (unsigned long long)(r3::nDraw - d0), (unsigned long long)(r3::nNoB - b0), (unsigned long long)(r3::nNoRebase - r0), (unsigned long long)(r3::nNoPso - p0), (unsigned long long)(r3::nNoTargets - t0),
                 hands.percent(hands.supported()), ct ? 100.0 * cs[1] / ct : 0.0, ct ? 100.0 * cs[2] / ct : 0.0, ct ? 100.0 * cs[3] / ct : 0.0, hands.percent(hands.unseen), ct ? 100.0 * cs[5] / ct : 0.0, ct ? 100.0 * cs[6] / ct : 0.0, ct ? 100.0 * cs[7] / ct : 0.0, (unsigned long long)ct);
            logf("AFW/10s: RESOLVE3 hand samples (16x16 stride) | fresh color %llu (%.2f %%), matched own-eye color %llu (%.2f %%), H hands unseen %llu (%.2f %%) | total classified %llu",
                (unsigned long long)hands.freshColor,hands.percent(hands.freshColor),
                (unsigned long long)hands.matchedOwn,hands.percent(hands.matchedOwn),
                (unsigned long long)hands.unseen,hands.percent(hands.unseen),(unsigned long long)hands.sampled);
            d0 = r3::nDraw; b0 = r3::nNoB; r0 = r3::nNoRebase; p0 = r3::nNoPso; t0 = r3::nNoTargets; for (int i = 0; i < 8; i++) c0[i] = r3::cls[i];
            { static u64 l0 = 0, f0 = 0, z0 = 0; const u64 lp = r3::layPx - l0, fo = r3::fgOut - f0, zn = r3::none - z0; l0 = r3::layPx; f0 = r3::fgOut; z0 = r3::none;   // 0.18.57 R3-3; 0.18.60 audit 2317 note 9: class 7 split
              logf("AFW/10s: RESOLVE3 class 7 (tinted black): no candidate at all %llu of the %llu sampled class-7 pixels, the rest the unbounded last resort", (unsigned long long)zn, (unsigned long long)cs[7]);
              logf("AFW/10s: RESOLVE3 foreground: the native hero layer's own texels %llu (resolve 1's answer there, %.1f %% of the sampled), hand texels of the fresh / held eye refused outside the layer %llu (would have been a second hand)", (unsigned long long)lp, (ct + lp) ? 100.0 * lp / (double)(ct + lp) : 0.0, (unsigned long long)fo); }
            { static u64 p0 = 0, ru0 = 0, dr0 = 0, mu0 = 0, rf0 = 0; using namespace afw; const u64 refNow = r3::nNoB + r3::nNoRebase + r3::nNoPso + r3::nNoTargets;   // 0.18.62 R3-5 (guide 14.1): every present accounted
              const u64 pw = nOtherWarps - p0, ru = nOtherReused - ru0, dr = r3::nDraw - dr0, mu = r3::nMaskUnknown - mu0, rfd = refNow - rf0; p0 = nOtherWarps; ru0 = nOtherReused; dr0 = r3::nDraw; mu0 = r3::nMaskUnknown; rf0 = refNow;
              { static u64 l0 = 0, e0 = 0; logf("AFW/10s: RESOLVE3 lean warps (no layer: resolve 1's edge mask, splat and temporal source not run) %llu, edge mask skipped %llu", (unsigned long long)(nR3Lean - l0), (unsigned long long)(nEmSkip - e0)); l0 = nR3Lean; e0 = nEmSkip; }
              logf("AFW/10s: RESOLVE3 presents of the warped eye %llu = drawn %llu + re-used (same inputs) %llu + refused to resolve 1 %llu%s | drawn with a source WITHOUT the drawn mask (0.6 m band) %llu", (unsigned long long)(pw + ru), (unsigned long long)dr, (unsigned long long)ru, (unsigned long long)rfd,
                   dr + rfd == pw ? "" : " - DOES NOT ADD UP (captures in this window?)", (unsigned long long)mu); }
            { static u64 w0[3] = {}, o0 = 0; const u64 wy[3] = {r3::why[0] - w0[0], r3::why[1] - w0[1], r3::why[2] - w0[2]}, ow = afw::nOtherWarps - o0; for (int i = 0; i < 3; i++) w0[i] = r3::why[i]; o0 = afw::nOtherWarps;   // 0.18.56 audit 2119 notes 7c / 8
              logf("AFW/10s: RESOLVE3 the other eye's warps %llu (late warps not counted) | a held WORLD candidate not taken by rule 3: none within tolerance %.1f %%, stale %.1f %%, the fresh one nearer %.1f %% (of the %llu sampled)",
                   (unsigned long long)ow, ct ? 100.0 * wy[0] / ct : 0.0, ct ? 100.0 * wy[1] / ct : 0.0, ct ? 100.0 * wy[2] / ct : 0.0, (unsigned long long)ct); }
            { using namespace r3m; logf("AFW/10s: RESOLVE3 grips (afw_r3_grips %d): warps with rule 2's rigid move %llu, without (an image without its grips) %llu | the held grip moved %.1f mm on average to the fresh one, at most %.1f mm", g_afwGrips, (unsigned long long)afw::nGripWarps, (unsigned long long)nNoGrip, gripMoveN ? 1000.0 * gripMoveSum / gripMoveN : 0.0, 1000.0 * gripMoveMax);
              logf("AFW/10s: still-weapon own-eye samples %llu (legacy label includes moving matches)",(unsigned long long)hands.matchedOwn);afw::r3::nStill=0;
            logf("AFW/10s: surface lighting %llu samples, one test point per 16x16 pixels",
                 (unsigned long long)afw::r3::nMaterial); afw::r3::nMaterial=0;
              afw::nGripWarps = 0; nNoGrip = 0; nGrip = 0; gripMoveSum = 0.0; gripMoveN = 0; gripMoveMax = 0.0f; }
            {   // 0.18.55 R3-2: the held world's model per warp - matrix (the anchors, walking in) or the XR fallback, each refusal by reason with the worst value
                namespace M = r3m; const u64 tot = M::n[0] + M::n[1] + M::n[2] + M::n[3] + M::n[4] + M::n[5];
                logf("AFW/10s: RESOLVE3 motion: matrix %llu of %llu | XR fallback: no anchor %llu, basis %llu, turn %llu, eye %llu, camera %llu | worst: basis %.1f deg (limit 75), turn %.2f deg (limit 5 + 2 x yaw), eye (the DLL's re-base of B against the host's) %.3f deg / %.2f mm (limit 0.5 / 5), camera %.3f m (limit 1.5) | the walk the matrix model adds per present %.1f cm mean, %.1f max | A already re-based into a newer image %llu, the eye check skipped (A and B re-based into different images while read) %llu",
                     (unsigned long long)M::n[0], (unsigned long long)tot, (unsigned long long)M::n[1], (unsigned long long)M::n[2], (unsigned long long)M::n[3], (unsigned long long)M::n[4], (unsigned long long)M::n[5],
                     M::worst[0], M::worst[1], M::worst[2], M::worst[3], M::worst[4], M::walkN ? 100.0 * M::walkSum / M::walkN : 0.0, 100.0 * M::walkMax, (unsigned long long)M::nRebasedA, (unsigned long long)M::nPairSkip);
                for (auto &x : M::n) x = 0; for (auto &x : M::worst) x = 0.0f; M::walkMax = 0.0f; M::walkSum = 0.0; M::walkN = 0; M::nRebasedA = 0; M::nPairSkip = 0; } }
        if (S->afwOn) {   // 0.18.59 audit 2226 FIX 1 (prediction, written before the run: head still - B missing 0 and the other eye's warps = new native images; sweep - 0 mm / 0 deg under resolve 3)
            using namespace srcp; const char *nm[4] = {"late warp A", "late warp B", "other eye A", "other eye B"}; char b[640]; int o = 0;
            for (int k = 0; k < 4 && o < (int)sizeof b; k++) o += snprintf(b + o, sizeof b - o, "%s%s %llu: %.2f mm / %.3f deg mean, %.2f mm / %.3f deg max", k ? " | " : "", nm[k], (unsigned long long)n[k], n[k] ? sMm[k] / n[k] : 0.0, n[k] ? sDeg[k] / n[k] : 0.0, (double)mMm[k], (double)mDeg[k]);
            logf("AFW/10s: the pose each source was warped from against its image's own (%s): %s", (g_afwResolve == 3 || g_srcOwn1) ? "own records - 0 by construction, not evidence" : "resolve 1's shown[] copy - afw_src_own_record 0", b);
            for (int k = 0; k < 4; k++) { sMm[k] = sDeg[k] = 0; mMm[k] = mDeg[k] = 0; n[k] = 0; }
            if (afwCameraSkips) {
                logf("AFW/10s: same-serial camera discontinuities, A-only %llu",(unsigned long long)afwCameraSkips);
                afwCameraSkips=0;
            }
            static u64 nb0[10] = {}; u64 nb[10]; for (int i = 0; i < 10; i++) { nb[i] = r3noB[i] - nb0[i]; nb0[i] = r3noB[i]; }
            logf("AFW/10s: this eye's own previous image (the other eye's warp): present %llu | missing because: its depth of another frame %llu, older than 4 ticks %llu, not older than A %llu, no depth %llu, no size %llu, age < 0 %llu, fixed eye %llu, Ctrl+Alt+A %llu, cut or unverified history %llu",
                 (unsigned long long)nb[8], (unsigned long long)nb[3], (unsigned long long)nb[6], (unsigned long long)nb[7], (unsigned long long)nb[2], (unsigned long long)nb[4], (unsigned long long)nb[5], (unsigned long long)nb[0], (unsigned long long)nb[1], (unsigned long long)nb[9]); }
        { static u64 er0 = 0; const u64 er = afw::nEmReuse - er0; er0 = afw::nEmReuse; if (S->afwOn) logf("AFW/10s: edge mask reused %llu times (the late warp and the other eye's warp from the same newest image share one)", (unsigned long long)er); }
        { double ph[3][7]; const u64 nF = afw::phN[2], nL = afw::phN[1]; afw::phaseMs(0, ph[0]); afw::phaseMs(1, ph[1]); afw::phaseMs(2, ph[2]);   // 0.18.14 the Phase 3 gate (< 0.5 ms): where the time goes; 0.18.34 + the temporal source (W2)
          logf("AFW/10s: GPU per warp - the other eye: clear %.3f, edge mask %.3f, splat %.3f, temporal %.3f, seeds (resolve 3) %.3f, resolve %.3f, rest %.3f ms, WHOLE %.3f | the late warp: clear %.3f, edge mask %.3f, splat %.3f, temporal %.3f, resolve %.3f, identity check + rest %.3f ms",
               ph[0][0], ph[0][1], ph[0][2], ph[0][3], ph[0][4], ph[0][5], ph[0][6], ph[0][0] + ph[0][1] + ph[0][2] + ph[0][3] + ph[0][4] + ph[0][5] + ph[0][6], ph[1][0], ph[1][1], ph[1][2], ph[1][3], ph[1][4] + ph[1][5], ph[1][6]);   /* 0.18.54 R3-1: the seed bucket; the late warp's phases 4-5 summed (it has no seeds) */
          logf("AFW/10s: the late warp on a NEW image (%llu - right after it arrived, as the other eye's warp): clear %.3f, edge mask %.3f, splat %.3f, temporal %.3f, resolve %.3f, rest %.3f ms | on a repeated image (%llu - while the game renders the next): the line above",
               (unsigned long long)nF, ph[2][0], ph[2][1], ph[2][2], ph[2][3], ph[2][4] + ph[2][5], ph[2][6], (unsigned long long)nL); }
        { static u64 s0 = 0; const u64 sN = afw::nSpeck - s0; s0 = afw::nSpeck; const u64 wN = afw::nWarps - w0;   // 0.18.14 rubric C1 / J1: the speck replacements per 10 s
          { static u64 d0 = 0, m0 = 0, s0 = 0, n0 = 0; if (S->afwOn && (layOpen || S->layerOn) && !(g_afwNativeHands && afw::afwl::nDone == d0 && afw::afwl::nMiss == m0)) logf("AFW/10s: the other eye's layer (afw_other_trans) - composited %llu, found but not composited %llu, none for this image (stale) %llu, none at all %llu (layer images %s; afw_layer_composite %d, exposure %.2f; with the occlusion check %llu, afw_layer_occlusion %.2f; resolve %d)", (unsigned long long)(afw::afwl::nDone - d0), (unsigned long long)(afw::afwl::nMiss - m0), (unsigned long long)(afw::afwl::nStale - s0), (unsigned long long)(afw::afwl::nNoLayer - n0), layOpen ? "open" : "NOT open", g_layOn, g_layExposure, (unsigned long long)afw::afwl::nOcc, afw::afwl::occRatio, g_afwResolve); afw::afwl::nOcc = 0;
            d0 = afw::afwl::nDone; m0 = afw::afwl::nMiss; s0 = afw::afwl::nStale; n0 = afw::afwl::nNoLayer; }   // 0.18.27
          if (S->afwOn) logf("AFW/10s: specks replaced %llu (%.0f per warp; afw_speck_isolation %d - a covered texel behind its neighbours that took the nearest of them)", (unsigned long long)sN, wN ? (double)sN / wN : 0.0, g_afwSpeck); }
        if (g_pairLate) { static u64 w0 = 0, r0 = 0, s0 = 0, f0 = 0, n0 = 0, gt0 = 0, gn0 = 0, ct0 = 0, cn0 = 0; const u64 dn = pairShown - n0; const double gms = afw::gpuMsAvg(gt0, gn0), cms = afw::cpyt::msAvg(ct0, cn0);   // 0.18.33 S6; 0.18.34 + the plain copy it replaces
            logf("PAIRWARP/10s: the plain copy (a pair shown without the warp) %.3f ms on the same GPU - the warp costs the difference", cms);
            if (g_pairBench) { double w = 0, st = 0, pl = 0; if (afw::afwp::benchResult(w, st, pl)) logf("PAIRWARP BENCH: %d x back to back - the cheap warp %.3f ms, the same without the depth pyramid (0.18.34) %.3f ms, the plain full-screen pass %.3f ms each: the warp = %.1f plain passes, without the pyramid %.1f (pair_late_bench, research)", (int)afw::afwp::kBench, w, st, pl, pl > 0 ? w / pl : 0.0, pl > 0 ? st / pl : 0.0); afw::afwp::benchReq = true; }
            if (g_pairAb) { const int d = afw::afwp::dbg; logf("PAIRWARP A/B: the window below ran %s (pair_late_ab, research; phases in the AFW/10s late-warp line: clear = barriers, edge mask = depth tiles, splat = the draw)", d == 90 ? "[90] the plain full-screen pass WITHOUT the march" : d == 91 ? "[91] one fixed-point step for every pixel (the fast path)" : d == 92 ? "[92] the fixed point and the pyramid test, no march" : "[0] the cheap warp"); afw::afwp::dbg = d == 0 ? 90 : d == 90 ? 91 : d == 91 ? 92 : 0; }   // 0.18.35 four windows: which stage costs what
            logf("PAIRWARP/10s: %llu shown eye images: late-warped %llu (%llu of them repeats), under the threshold %llu, failed %llu | GPU %.3f ms per warp | pose error of what is shown: mean %.3f mm / %.4f deg, max %.2f mm / %.3f deg (pair_late_min_mm %.1f, _deg %.2f)",
                 (unsigned long long)dn, (unsigned long long)(pairWarps - w0), (unsigned long long)(pairRepeatWarps - r0), (unsigned long long)(pairSmall - s0), (unsigned long long)(pairFail - f0), gms, dn ? pairErrMm / dn : 0.0, dn ? pairErrDeg / dn : 0.0, pairErrMmMax, pairErrDegMax, g_pairLateMm, g_pairLateDeg);
            w0 = pairWarps; r0 = pairRepeatWarps; s0 = pairSmall; f0 = pairFail; n0 = pairShown; pairErrMm = pairErrDeg = pairErrMmMax = pairErrDegMax = 0; }
        { static u64 i0 = 0, k0i = 0; const u64 iN = afw::idN - i0, iK = afw::idOk - k0i; i0 = afw::idN; k0i = afw::idOk;
          if ((S->afwOn || g_pairLate) && lateMoveN) logf("AFW/10s: late-warp identity %.2f %% of %llu sampled pixels within 1/255 of the native image (needs a still head: the late warp moved the image %.2f mm / %.3f deg on average, at most %.2f mm / %.3f deg, over %llu warps)",
              iN ? 100.0 * iK / iN : 0.0, (unsigned long long)iN, lateMoveMm / lateMoveN, lateMoveDeg / lateMoveN, lateMoveMmMax, lateMoveDegMax, (unsigned long long)lateMoveN);
          lateMoveMm = lateMoveDeg = lateMoveMmMax = lateMoveDegMax = 0; lateMoveN = 0; }
        { static u64 l0 = 0; if (S->afwOn) logf("AFW/10s: late warp %s - the native eye reprojected to its frame's pose %llu times (afw_late_warp %d; Ctrl+Alt+B in the game turns it off: view bit 3) | fringe rejection %.2f, edge dilation %.2f, history blend %.2f | transparents (passes 45 .. 56) composited from %s: %.1f %% of the pixels (afw_trans_cover %d)",
              g_afwLate && !(S->afwDebug & 8) ? "ON" : "off", (unsigned long long)(afw::nLateNative - l0), g_afwLate, g_afwReject, g_afwEdge, g_afwHistBlend, g_afwTransSrc == 0 ? "this eye's own older image" : "the other eye's newest image (fire / sparks only; target < 2 %)", pt ? 100.0 * ptr / pt : 0.0, g_afwTrans); l0 = afw::nLateNative; }
        {   // 0.18.11 (docs/AFW_TRANSPARENCY_PLAN.md 5.11): AFW only pays off when the game renders at the headset's rate - warn when it misses more than 10 %
            // A jump still delivers its endpoint. A missing pose ticket by
            // itself cannot distinguish a slow producer from a skipped pick.
            const u64 advances=afw::tk.next+afw::tk.jumps,missed=afw::tk.missed;
            if(S->afwOn && advances+missed>100 && missed*10>advances+missed)
                logf("AFW WARNING: %llu source pose advances, %llu missing tickets in 10 s (%.0f %% gaps). See AFW DELIVERY for actual submitted repeats.",
                     advances,missed,100.*missed/(advances+missed)); }
        S->hostAfwPxOther += (LONG64)pa; S->hostAfwPxOwn += (LONG64)pb; S->hostAfwPxFill += (LONG64)pf;
        w0 = afw::nWarps; k0 = afw::nSkips; o0 = afw::nOwnSrc; r0 = afw::nReused; d0 = afw::nDepthOut; n0 = afw::nNative; q0 = afw::nRepeat; { const uint32_t tl = afw::tk.last; afw::tk = afw::TicketStats{}; afw::tk.last = tl; } for (int i = 0; i < 5; i++) p0[i] = afw::pxCnt[i]; } }
    if (anyDepth) S->hostDepth++;
    XrCompositionLayerProjection pl{XR_TYPE_COMPOSITION_LAYER_PROJECTION}; pl.space = local; pl.viewCount = 2; pl.views = pv;
    const XrCompositionLayerBaseHeader *layers[24] = {(XrCompositionLayerBaseHeader *)&pl}; u32 nLayers = layerOk ? 1 : 0;
    // theatre: the left image of a flat-context pair goes on the screen; the projection layer is dropped (black room)
    // unless theaterBackdrop = 1. The eye-0 chain holds exactly that image (copied above this frame, or still shown).
    XrCompositionLayerQuad ql{XR_TYPE_COMPOSITION_LAYER_QUAD},obsMatte{XR_TYPE_COMPOSITION_LAYER_QUAD};
    const bool theatre = useGame && gameFresh && shown[0].valid && (shown[0].flags & GV_SLOT_THEATER) && eyeSc[0].everReleased;
    // Visibility, not elapsed wall time, owns placement. A loading stall must
    // not move an already world-locked panel to the user's new head position.
    if (!theatre) qPlaced = false;
    if (theatre) {
        const LONG rc = S->theaterRecenter;
        XrRect2Di r = screenRect(eyeSc[0].w, eyeSc[0].h, (shown[0].flags & GV_SLOT_CROP169) != 0);
        const float wm = S->theaterWidth > 0.2f ? S->theaterWidth : 3.2f;
        ql.layerFlags = 0; ql.space = local; ql.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
        ql.subImage.swapchain = eyeSc[0].sc; ql.subImage.imageRect = r; ql.subImage.imageArrayIndex = 0;
        // v10 (BUG-64): a flat frame of the square render is anamorphic (the game drew it for dispAspect) -> shown at that aspect
        screenPose(ql,headOk,hl.pose,rc);
        ql.size = {wm,wm/theatreAspect(r,shown[0].flags)};
        const bool fitted=obsScreen.matches(shown[0],texGen) && eyeSc[1].everReleased && !eyeSc[1].broken;
        const XrSwapchainSubImage picture{eyeSc[1].sc,obsScreen.rect,0};
        if (S->theaterBackdrop && layerOk && !(shown[0].flags & GV_SLOT_FLAT) && !(shown[1].flags & GV_SLOT_FLAT)) {   // a flat frame has no eye pose: never a projection
            layers[1] = (XrCompositionLayerBaseHeader *)&ql; nLayers = 2; }
        else if(captureMenu && fitted && views && headOk && ql.space==local && !eyeSc[0].broken &&
                obsTheatre(ql,picture,uiDisplayViews,viewSp,blank[0],obsBlackReady,obsMaxLayers,pv,obsMatte)){
            layers[0]=(XrCompositionLayerBaseHeader *)&pl;
            layers[1]=(XrCompositionLayerBaseHeader *)&obsMatte;
            layers[2]=(XrCompositionLayerBaseHeader *)&ql;nLayers=3;
            static LONG recordedGen=0;
            if(recordedGen!=texGen){recordedGen=texGen;
                logf("OBS Mirror: live consumer, native FOV, opaque backing, independent %dx%d recording gen %ld",
                     picture.imageRect.extent.width,picture.imageRect.extent.height,texGen);}
        }
        else if(menuProjection && blank[0].everReleased && blank[1].everReleased && views) {
            for(int e=0;e<2;++e) { pv[e]={XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};pv[e].pose=v[e].pose;pv[e].fov=v[e].fov;
                pv[e].subImage.swapchain=blank[e].sc;pv[e].subImage.imageRect={{0,0},{(int32_t)blank[e].w,(int32_t)blank[e].h}}; }
            layers[0]=(XrCompositionLayerBaseHeader *)&pl;layers[1]=(XrCompositionLayerBaseHeader *)&ql;nLayers=2;
        } else { layers[0] = (XrCompositionLayerBaseHeader *)&ql; nLayers = 1; }
        S->hostTheater++;
    }
    const u32 worldLayerCount = nLayers;
    XrCompositionLayerProjection sparkLayer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    XrCompositionLayerQuad uq{XR_TYPE_COMPOSITION_LAYER_QUAD}, uq2{XR_TYPE_COMPOSITION_LAYER_QUAD};
    if (!headOk || theatre || (uiPick.valid && (!(uiFlags & GV_UI_WORLD) || (uiFlags & (GV_UI_FULL | GV_UI_NOPANEL))))
        || hideRoomPanel) wPlaced=false;
    static afw_hud::Panel afwPanelPose;
    bool roomLocated=false,roomQueried=false;
    float roomChangeMm=0;
    const bool afwRoomVisible=afwHudMode && afwUi.fence && originTimeValid &&
        headOk && !theatre && !presentationHold && !hideRoomPanel && (hudReleased || reuseHud) &&
        uiSc.everReleased && layerOk && (uiFlags&GV_UI_WORLD) &&
        !(uiFlags&(GV_UI_FULL|GV_UI_NOPANEL|GV_UI_ACTIVITY)) &&
        ((views && viewsD) || afwPanelPose.sameRoom((u32)uiGenOpen,(u32)imageEpoch,displayOrigin,S->theaterRecenter));
    if(!afwRoomVisible)afwPanelPose={};
    if (!theatre && (hudReleased || reuseHud) && uiSc.everReleased && layerOk && headOk) {   // the HUD at the UI's own resolution (sharp: sampled once, by the runtime)
        const float d = S->hudDist > 0.3f ? S->hudDist : 1.6f;
        const float deg=afwUi.layout.angle(S->hudDeg>5 ? S->hudDeg : 55.f);
        const float da = afwUi.layout.display(S->dispAspect), uiInvA = da > 0.5f ? 1.0f / da : (float)uiSc.h / (float)(uiSc.w ? uiSc.w : 1);   // v10: anamorphic UI image
        float w = 2.0f * d * tanf(deg * 0.5f / 57.29578f), h = w * uiInvA;
        uq.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT | (S->uiPremul ? 0 : XR_COMPOSITION_LAYER_UNPREMULTIPLIED_ALPHA_BIT);
        uq.eyeVisibility = XR_EYE_VISIBILITY_BOTH; uq.subImage.swapchain = uiSc.sc; uq.subImage.imageRect = {{0, 0}, {(int32_t)uiSc.w, (int32_t)uiSc.h}}; uq.size = {w, h};
        const char *how = "head-locked";
        if (uiFlags & GV_UI_FULL) {
            // Cinematic UI covers the visible lens frustum, without the scene's
            // off-screen render margins. Shared stereo fusion and fade coverage remain.
            how = "FULL VIEW (cinematic)"; bool ok2 = true; XrCompositionLayerQuad *qq[2] = {&uq, &uq2};
            if (g_uiFullShared) {   // 0.16.13 one quad both eyes share (uiquad.h): no per-eye stretch, so nothing in it doubles
                float q4[4], qr[4], pe[2][3], fv[2][4]; bool have = true;
                for (int e = 0; e < 2 && have; e++) {
                    XrPosef ep{};have=fullUiView(shown[e],uiDisplayViews[e],views,ep,fv[e]);
                    if(have){
                        auto* q=e?qr:q4;
                        q[0]=ep.orientation.x;q[1]=ep.orientation.y;q[2]=ep.orientation.z;q[3]=ep.orientation.w;
                        pe[e][0]=ep.position.x;pe[e][1]=ep.position.y;pe[e][2]=ep.position.z;}
                }
                float pos[3], qw = 0, qh = 0;
                const bool canted=have && afwHudMode && afwUi.fence && views &&
                    uiq::cantedFull(q4,qr,pe,fv,g_uiFullDist,1.04f,pos,qw,qh);
                if (have && (canted || uiq::sharedFull(q4, pe, fv, g_uiFullDist, 1.04f, pos, qw, qh))) { how = "FULL VIEW (cinematic, one quad for both eyes)";
                    uq.space = local; uq.eyeVisibility = XR_EYE_VISIBILITY_BOTH; uq.pose.orientation = {q4[0], q4[1], q4[2], q4[3]}; uq.pose.position = {pos[0], pos[1], pos[2]}; uq.size = {qw, qh}; w = qw; h = qh;
                    layers[nLayers++] = (XrCompositionLayerBaseHeader *)&uq; S->hostUi++; ok2 = false; }   // done - the per-eye pair below is skipped
                else ok2 = true; }
            if (!g_uiFullShared || ok2) for (int e = 0; e < 2 && ok2; e++) {
                XrPosef ep{};float a[4];
                if(!fullUiView(shown[e],uiDisplayViews[e],views,ep,a)){ok2=false;break;}
                const float tl = tanf(a[0]), tr = tanf(a[1]), tu = tanf(a[2]), td = tanf(a[3]), dd = 1.0f;
                const float cx = 0.5f * (tl + tr) * dd, cy = 0.5f * (tu + td) * dd;   // centre of the frustum rectangle at 1 m, eye space
                const XrQuaternionf &q = ep.orientation;   // eye-space offset -> LOCAL: q * (cx, cy, -dd)
                const float vx = cx, vy = cy, vz = -dd, tx = 2 * (q.y * vz - q.z * vy), ty = 2 * (q.z * vx - q.x * vz), tz = 2 * (q.x * vy - q.y * vx);
                XrCompositionLayerQuad &o = *qq[e]; o = uq;
                o.space = local; o.eyeVisibility = e == 0 ? XR_EYE_VISIBILITY_LEFT : XR_EYE_VISIBILITY_RIGHT;
                o.pose.orientation = q;
                o.pose.position = {ep.position.x + vx + q.w * tx + (q.y * tz - q.z * ty), ep.position.y + vy + q.w * ty + (q.z * tx - q.x * tz), ep.position.z + vz + q.w * tz + (q.x * ty - q.y * tx)};
                o.size = {(tr - tl) * dd, (tu - td) * dd};
                if (e == 0) { w = o.size.width; h = o.size.height; }
            }
            if (ok2 && !(g_uiFullShared && uq.eyeVisibility == XR_EYE_VISIBILITY_BOTH)) { layers[nLayers++] = (XrCompositionLayerBaseHeader *)&uq; layers[nLayers++] = (XrCompositionLayerBaseHeader *)&uq2; S->hostUi++; }
        } else {
            if (uiFlags & GV_UI_ACTIVITY) {
                // One two-eyed OpenXR LOCAL quad. Do not re-center on a head
                // update, fall through to the ordinary panel or draw a wrist.
                wPlaced=false;
                const Shown &scene=shown[afwA>=0?afwA:0];
                const bool match=scene.valid && scene.epoch==choiceSpace.epoch &&
                    scene.localOrigin==choiceOrigin && !(scene.flags&(GV_SLOT_FLAT|GV_SLOT_THEATER)) &&
                    activity_ui::current(uiPick.frame,scene.frame);
                afwm::Pose plane=choice.pose;
                bool placed=match;
                if(match && (uiFlags&GV_UI_HAIKU) && choiceSpace.valid && scene.ancOk){
                    afwm::Anc source{};source.ok=true;
                    memcpy(source.o,choiceSpace.origin,12);memcpy(source.L,choiceSpace.basis,36);
                    const auto target=r3m::An(scene);
                    // One AFW pair can straddle a camera cut. A matching frame
                    // number alone would then send the previous shot's chart
                    // through the new camera. Wait for its own chart instead.
                    const bool oldShot=afwA>=0 && afw_anchor_point::cameraJump(
                        source.o,source.L,target.o,target.L,scene.raw.p);
                    placed=!oldShot && activity_ui::toScene(choice,source,target,r3m::P(scene.raw),
                                                            r3m::P(scene.imgPose),plane);
                }
                if(placed) {
                    how=(uiFlags&GV_UI_HAIKU)?"WORLD haiku":"WORLD hot spring";
                    uq.space=local;
                    uq.pose.position={plane.p[0],plane.p[1],plane.p[2]};
                    uq.pose.orientation={plane.q[0],plane.q[1],plane.q[2],plane.q[3]};
                    w=choice.width;h=choice.height;uq.size={w,h};
                } else {how="activity waiting for matching scene";uiFlags|=GV_UI_NOPANEL;}
            } else if (uiFlags & GV_UI_WORLD) {
                float pp[3] = {0, 0, 0}, yaw = 0, pw = 0; u32 pok = 0,pOrigin=UINT32_MAX;
                uint8_t serial=0,reach=0;int16_t rate=0;
                bool panelRead=gvRead(&S->uiPoseSeq, [&] { pp[0] = S->uiPos[0]; pp[1] = S->uiPos[1]; pp[2] = S->uiPos[2]; yaw = S->uiYaw; pw = S->uiWidth; pok = S->uiPoseOk;pOrigin=S->uiPanelLocalOrigin;serial=S->uiPanelSerial;reach=S->uiFollowLimit;rate=S->uiFollowRate32; });
                if(afwRoomVisible){
                    // Locate the VIEW centre once on this display's clock. Inferring it
                    // from lead-time head + display eyes - lead eyes mixes independent
                    // runtime predictions, even at an identical timestamp. The room
                    // remains gravity-aligned in LOCAL, including on a reused image.
                    auto centre=hl.pose.position;
                    roomLocated=target==fs.predictedDisplayTime;
                    if(!roomLocated){
                        XrSpaceLocation here{XR_TYPE_SPACE_LOCATION};
                        roomQueried=true;
                        const auto result=xrLocateSpace_(viewSp,local,fs.predictedDisplayTime,&here);
                        const auto& pt=here.pose.position;
                        if(xr_pose_validity::space(result,here) && std::isfinite(pt.x) &&
                           std::isfinite(pt.y) && std::isfinite(pt.z)){
                            centre=pt;roomLocated=true;
                            if(views && viewsD){
                                const auto& a=v[0].pose.position;const auto& b=v[1].pose.position;
                                const auto& c=uiDisplayViews[0].pose.position;const auto& e=uiDisplayViews[1].pose.position;
                                const auto& h=hl.pose.position;
                                const float x=pt.x-h.x-.5f*((c.x-a.x)+(e.x-b.x));
                                const float y=pt.y-h.y-.5f*((c.y-a.y)+(e.y-b.y));
                                const float z=pt.z-h.z-.5f*((c.z-a.z)+(e.z-b.z));
                                roomChangeMm=1000.f*sqrtf(x*x+y*y+z*z);
                            }
                        }
                    }
                    // If the late locate failed, retain the validated eye delta,
                    // or the valid predicted head when the eyes were unavailable.
                    panelRead=afwPanelPose.place(panelRead,pok,pOrigin,(u32)uiGenOpen,(u32)imageEpoch,
                        displayOrigin,S->theaterRecenter,centre,v,uiDisplayViews,d,S->hudDown,yaw,pw,pp,
                        serial,reach,rate,fs.predictedDisplayTime,!roomLocated && views && viewsD,&afwUi);
                    if(panelRead){
                        pok=1;pOrigin=displayOrigin;
                        // The pose can be newer than the image after an F9 size change.
                        if(afwUi.layout.sized())pw=w;
                    }
                }
                if (panelRead && pok && pw > 0.05f && originTimeValid && pOrigin==displayOrigin) {   // v9: the game's room-fixed lazy-follow panel (HUD-002)
                    wPlaced=false; // A later fallback is a new placement context.
                    how = "ROOM-FIXED (lazy follow)"; uq.space = local; uq.pose.orientation = {0, sinf(yaw * 0.5f), 0, cosf(yaw * 0.5f)}; uq.pose.position = {pp[0], pp[1], pp[2]};
                    w = pw; h = w * uiInvA; uq.size = {w, h};
                } else {
                    how = "WORLD-LOCKED"; uq.space = local;
                    uq.pose = worldPanelPose(hl.pose,d,S->theaterRecenter);
                }
            } else { uq.space = viewSp; uq.pose.orientation.w = 1; uq.pose.position = {0, -d * tanf(S->hudDown / 57.29578f), -d}; }
            if (!hideRoomPanel && !(uiFlags & GV_UI_NOPANEL)) {   /* 29 Nov: with wrist_hud_panel_at_head_only the panel still comes up for subtitles - they are on it */ layers[nLayers++] = (XrCompositionLayerBaseHeader *)&uq; S->hostUi++; }   // 0.16.8 NOPANEL: the pieces only
        }
        static u32 wasUi = 0; static float wasDa = -1; if ((uiFlags & ~GV_UI_SUBS) != wasUi || da != wasDa) { logf("UI layer: %s quad %.2f x %.2f m (%ux%u%s)", how, w, h, uiSc.w, uiSc.h, da > 0.5f ? ", anamorphic: shown at the game's layout aspect" : ""); wasUi = uiFlags & ~GV_UI_SUBS; wasDa = da; }
    }
    // v21 the world-space UI quads: at their anchors in the room, facing your head, the size they have on the HUD panel
    XrCompositionLayerQuad wq2[GV_WUI_N]; u32 nWq = 0;
    if (wuiAcq && !(wuiSc.everReleased && !theatre && layerOk)) wdr[!wuiSc.everReleased ? WD_REL : theatre ? WD_THEATRE : WD_LAYER]++;
    { static u64 lastD = 0; const u64 tn = GetTickCount64(); if (tn - lastD > 10000) { lastD = tn; u64 sum = 0; for (u64 v : wdr) sum += v;
        if (sum) logf("WUI DROP/10s: frames with published world-space UI elements not shown - no UI image %llu, world UI off %llu, UI full-view %llu, head not tracked %llu, no swapchain %llu, swapchain broken %llu, element set for another UI frame %llu, acquire failed %llu, never released %llu, theatre %llu, layers %llu",
            (unsigned long long)wdr[0], (unsigned long long)wdr[1], (unsigned long long)wdr[2], (unsigned long long)wdr[3], (unsigned long long)wdr[4], (unsigned long long)wdr[5], (unsigned long long)wdr[6], (unsigned long long)wdr[7], (unsigned long long)wdr[8], (unsigned long long)wdr[9], (unsigned long long)wdr[10]);
        for (auto &v : wdr) v = 0; } }
    if (haveWorld && wuiSc.everReleased && !theatre && layerOk) {
        static u64 mappedWorld=0,mappedHands=0,unmappedFrames=0;
        // UI may be older/newer than the selected scene. Its original room
        // coordinates cannot be submitted unchanged after walking/anchor rebasing.
        const Shown &scene=shown[afwA>=0?afwA:0];
        if(wuiSpace.valid && wuiSpace.frame==uiPick.frame && wuiSpace.epoch==scene.epoch
           && scene.valid && scene.ancOk && !(scene.flags&(GV_SLOT_FLAT|GV_SLOT_THEATER))) {
            afwm::Anc source{};source.ok=true;memcpy(source.o,wuiSpace.origin,12);memcpy(source.L,wuiSpace.basis,36);
            // In AFW a camera jump may leave the old world crops paired with
            // a new eye, even with identical frame tags. Exclude only those
            // crops from this submit. Hand crops and cached pixels stay live.
            const bool oldShot=afwA>=0 && wuiSpace.worldMask && afw_anchor_point::cameraJump(
                source.o,source.L,scene.ancO,scene.ancL,scene.raw.p);
            for(u32 i=0;i<wuiN;i++) {
                if(oldShot && (wuiSpace.worldMask&(1u<<i))) {
                    wuiE[i].size[0]=0; // gvWuiPick ignores empty pieces
                    continue;
                }
                float mapped[3];
                // world-attached: through both world anchors; hand-attached (bow, throw arc): the room point, the scene's own transform only
                if(wuiSpace.worldMask&(1u<<i) ? world_ui_frame::point(wuiE[i].pos,source,r3m::An(scene),r3m::P(scene.raw),r3m::P(scene.imgPose),mapped)
                                              : world_ui_frame::handPoint(wuiE[i].pos,r3m::P(scene.raw),r3m::P(scene.imgPose),mapped))
                { memcpy(wuiE[i].pos,mapped,12);
                  if(wuiSpace.worldMask&(1u<<i))++mappedWorld;else ++mappedHands; }
            }
        } else ++unmappedFrames;
        const float eye[3] = {hl.pose.position.x, hl.pose.position.y, hl.pose.position.z};
        const bool cursor=afwHudMode && afwUi.fence && afw_hud::activePiece(wuiE,wuiN);
        const u32 avail=wuiBudget(g_maxLayers,nLayers,cursor || wuiLook(wuiE,wuiN));
        u32 pk[GV_WUI_N],cut=0;
        const u32 np=gvWuiPick(wuiE,wuiN,eye,avail,pk,&cut,cursor);
        wuiCut+=cut;
        for (u32 j = 0; j < np && nWq < GV_WUI_N; j++) { const GvShared::Wui &e = wuiE[pk[j]];
            float z[3] = {eye[0] - e.pos[0], eye[1] - e.pos[1], eye[2] - e.pos[2]}; float l = sqrtf(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]); if (l < 1e-3f) continue; for (auto &v : z) v /= l;
            float x[3] = {z[2], 0, -z[0]}; l = sqrtf(x[0] * x[0] + x[2] * x[2]); if (l < 1e-4f) { x[0] = 1; x[2] = 0; l = 1; } x[0] /= l; x[2] /= l;   // up x z (right)
            const float y[3] = {z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0]};
            XrCompositionLayerQuad &q = wq2[nWq]; q = XrCompositionLayerQuad{XR_TYPE_COMPOSITION_LAYER_QUAD};
            q.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT | (S->uiPremul ? 0 : XR_COMPOSITION_LAYER_UNPREMULTIPLIED_ALPHA_BIT); q.space = local; q.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
            q.subImage.swapchain = wuiSc.sc; q.subImage.imageRect = {{e.px[0], e.px[1]}, {e.px[2], e.px[3]}};
            q.pose.orientation = ov::faceTo(e.pos, eye);
            q.pose.position = {e.pos[0] + x[0] * e.off[0] + y[0] * e.off[1], e.pos[1] + x[1] * e.off[0] + y[1] * e.off[1], e.pos[2] + x[2] * e.off[0] + y[2] * e.off[1]};
            q.size = {e.size[0], e.size[1]}; layers[nLayers++] = (XrCompositionLayerBaseHeader *)&q; nWq++; }
        wuiShown += nWq; wuiFrames++; S->hostWui += nWq;
        static u64 lastLog = 0; const u64 tn = GetTickCount64(); if (tn - lastLog > 10000 && wuiFrames) { lastLog = tn; logf("world-space UI: %llu elements shown over %llu frames in the last 10 s (at most %u layers; %llu left out for want of layers, the farthest bars first); aligned world %llu hand %llu, no matching space %llu", (unsigned long long)wuiShown, (unsigned long long)wuiFrames, g_maxLayers, (unsigned long long)wuiCut,(unsigned long long)mappedWorld,(unsigned long long)mappedHands,(unsigned long long)unmappedFrames); wuiShown = wuiFrames = wuiCut = 0; mappedWorld=mappedHands=unmappedFrames=0; } }
    XrCompositionLayerQuad gaq{XR_TYPE_COMPOSITION_LAYER_QUAD}; float gaH = 0.0f;
    if (!presentationHold && wrist::shownNow && (wrist::mode & 2) && gauge::ok && gauge::haveImage && gauge::sc.everReleased && !theatre && layerOk && nLayers + 1 < g_maxLayers) {   // v16 W2 our gauge on your left forearm
        gaH = wrist::widthM * (float)gauge::H / (float)gauge::W;
        gaq.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT; gaq.space = local; gaq.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
        gaq.subImage.swapchain = gauge::sc.sc; gaq.subImage.imageRect = {{0, 0}, {(int32_t)gauge::W, (int32_t)gauge::H}}; gaq.pose = wrist::pose; gaq.size = {wrist::widthM, gaH};
        layers[nLayers++] = (XrCompositionLayerBaseHeader *)&gaq;
    }
    XrCompositionLayerQuad wrq{XR_TYPE_COMPOSITION_LAYER_QUAD};
    if (haveWrist && wrist::sc.everReleased && !theatre && layerOk && nLayers + 1 < g_maxLayers) {   // v16 the wrist HUD quad on your left forearm
        const float da = afwUi.layout.display(S->dispAspect), pw = (float)wrist::px[2], ph = (float)wrist::px[3];
        const float hM = da > 0.5f ? wrist::widthM * (ph / (float)uiSc.h) / (pw / (float)uiSc.w) / da : wrist::widthM * ph / pw;   // anamorphic UI (v10): physical aspect
        wrq.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT | (S->uiPremul ? 0 : XR_COMPOSITION_LAYER_UNPREMULTIPLIED_ALPHA_BIT);
        wrq.space = local; wrq.eyeVisibility = XR_EYE_VISIBILITY_BOTH; wrq.subImage.swapchain = wrist::sc.sc; wrq.subImage.imageRect = {{wrist::px[0], wrist::px[1]}, {wrist::px[2], wrist::px[3]}};
        wrq.pose = wrist::pose; wrq.size = {wrist::widthM, hM};
        if (gaH > 0.0f) { const float up[3] = {0.0f, 0.5f * (gaH + hM) + 0.004f, 0.0f}; float o[3]; wrist::rot(wrist::pose.orientation, up, o); wrq.pose.position = {wrist::pose.position.x + o[0], wrist::pose.position.y + o[1], wrist::pose.position.z + o[2]}; }   // mode 3: the game's art above our gauge
        layers[nLayers++] = (XrCompositionLayerBaseHeader *)&wrq;
    }
    // v13 overlay: the item wheel above the hand that holds it open, the head-gesture indicator low in the view (both premultiplied)
    XrCompositionLayerQuad wq{XR_TYPE_COMPOSITION_LAYER_QUAD}, gq{XR_TYPE_COMPOSITION_LAYER_QUAD};
    auto handWheel=[&](const GvHand& hd){
        const float pos[3]={hd.grip.p[0],hd.grip.p[1]+.13f,hd.grip.p[2]},eye[3]={hl.pose.position.x,hl.pose.position.y,hl.pose.position.z};
        wq.layerFlags=XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;wq.space=local;wq.eyeVisibility=XR_EYE_VISIBILITY_BOTH;
        wq.subImage.swapchain=ov::sc.sc;wq.subImage.imageRect={{0,0},{(int32_t)ov::HALF,(int32_t)ov::H}};
        wq.pose.position={pos[0],pos[1],pos[2]};wq.pose.orientation=ov::faceTo(pos,eye);wq.size={.26f,.26f};
    };
    if (!theatre && useGame && ov::haveImage && ov::sc.everReleased && headOk && layerOk && nLayers + 3 <= g_maxLayers) {
        if (ov::cur.wheelOpen && !ov::stripImage) {
            GvHand hd{}; u32 act = 0; gvRead(&S->inSeq, [&] { hd = S->hand[ov::cur.hand & 1]; act = S->inActive; });
            if (act && (hd.poseValid & 1)) {
                handWheel(hd);
                layers[nLayers++] = (XrCompositionLayerBaseHeader *)&wq;
            }
        }
        // This strip shares the wheel's unused half. Never show a cached
        // wheel as a hint (or vice versa) if the image acquisition failed.
        if(ov::cur.activity&&ov::stripImage&&!ov::cur.wheelOpen&&!presentationHold&&!practiceTitle&&
           ov::sigDrawn==ov::sigOf(ovNow)){
            wq.layerFlags=XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;wq.space=viewSp;
            wq.eyeVisibility=XR_EYE_VISIBILITY_BOTH;wq.subImage.swapchain=ov::sc.sc;
            wq.subImage.imageRect={{0,210},{512,92}};
            wq.pose.orientation.w=1;wq.pose.position={0.f,-.26f,-1.15f};
            wq.size={.38f,.38f*92.f/512.f};
            layers[nLayers++]=(XrCompositionLayerBaseHeader*)&wq;
        }
        if (ov::cur.dbg && (ov::cur.atHead || ovNow < ov::flashUntil[0] || ovNow < ov::flashUntil[1])) {   // only while a hand is at the head or a gesture just fired
            gq.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT; gq.space = viewSp; gq.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
            gq.subImage.swapchain = ov::sc.sc; gq.subImage.imageRect = {{(int32_t)ov::HALF, 0}, {(int32_t)ov::HALF, (int32_t)ov::H}};
            gq.pose.orientation.w = 1; gq.pose.position = {0.0f, -0.24f, -0.8f}; gq.size = XrExtent2Df{0.22f,0.22f};
            layers[nLayers++] = (XrCompositionLayerBaseHeader *)&gq;
        }
    }
    bool fadeSubmitted=false;
    XrCompositionLayerQuad fq{XR_TYPE_COMPOSITION_LAYER_QUAD};
    // A transition must not wait for a black layer dropped by the HUD budget.
    // Keep the projection first; at capacity replace the last overlay only.
    if(fx::fade>0 && fx::active && fx::haveImage && fx::sc.everReleased && layerOk
       && nLayers>=g_maxLayers && nLayers>1
       && layers[nLayers-1]->type!=XR_TYPE_COMPOSITION_LAYER_PROJECTION) --nLayers;
    if (fx::active && fx::haveImage && fx::sc.everReleased && (!theatre || fx::fade>0) && layerOk && nLayers < g_maxLayers) {   // v17 the vignette / flash, in front of the eyes, on top
        fq.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT; fq.space = viewSp; fq.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
        fq.subImage.swapchain = fx::sc.sc; fq.subImage.imageRect = {{0, 0}, {(int32_t)fx::W, (int32_t)fx::H}};
        fq.pose.orientation.w = 1; fq.pose.position = {0.0f, 0.0f, -fx::dist}; fq.size = { (fx::fade>0?20.f:fx::sizeM)*fx::dist,(fx::fade>0?20.f:fx::sizeM)*fx::dist};
        fadeSubmitted=fx::blackReceipt();
        layers[nLayers++] = (XrCompositionLayerBaseHeader *)&fq;
    }
    {   static bool was = false; static u32 wasFlags = 0;
        static int previousPath=-1;
        const int path=!theatre ? -1 : (nLayers>=3 && layers[1]==(XrCompositionLayerBaseHeader *)&obsMatte) ? 2 :
                       (nLayers>=2 && layers[0]==(XrCompositionLayerBaseHeader *)&pl) ? 1 : 0;
        if(path>=0 && path!=previousPath)
            logf("theatre route: %s (OBS loaded %d, UI hidden %d, active capture request %d)",
                 path==2?"recording + black backing + panel":path==1?"background + panel":"panel only",
                 int(obsCapturePresent),int(obsHidden),int(obsMenu));
        previousPath=path;
        if (theatre != was || (theatre && (shown[0].flags & ~GV_SLOT_MOVEBIT) != wasFlags)) {
            if (theatre) logf("theatre: ON (%s%s, image %dx%d at %d,%d of %ux%u, %u layer(s), display aspect %.3f)", (shown[0].flags & GV_SLOT_CROP169) ? "video, cropped to 16:9" : "full frame", (shown[0].flags & GV_SLOT_FLAT) ? ", flat-rendered" : ", stereo image",
                              ql.subImage.imageRect.extent.width, ql.subImage.imageRect.extent.height, ql.subImage.imageRect.offset.x, ql.subImage.imageRect.offset.y, eyeSc[0].w, eyeSc[0].h, nLayers, ql.size.width / (ql.size.height > 1e-4f ? ql.size.height : 1.0f));
            else logf("theatre: off (stereo projection)");
            was = theatre; wasFlags = shown[0].flags & ~GV_SLOT_MOVEBIT;
        }
    }
    // Preserve the HUD and transition layers on runtimes with small budgets.
    // A spare layer sits just above the world and below the existing overlays.
    bool sparkAttached=false;
    if (sparkFrame.recorded && sparkFrame.inScene) {
        sparkAttached=headsetListQueued && !theatre && layerOk && eyeReleased[0] && eyeReleased[1];
    } else if (sparkFrame.recorded && headsetListQueued && !theatre && layerOk) {
        sparkLayer.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
        sparkLayer.space = local;
        sparkLayer.viewCount = 2;
        sparkLayer.views = sparkFrame.views;
        sparkAttached=world_spark_event::placeBelowOverlays(layers,nLayers,g_maxLayers,worldLayerCount,
            reinterpret_cast<const XrCompositionLayerBaseHeader *>(&sparkLayer));
    }
    XrFrameEndInfo fe{XR_TYPE_FRAME_END_INFO}; fe.displayTime = fs.predictedDisplayTime; fe.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    XrCompositionLayerProjection practiceScene{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    XrCompositionLayerQuad practiceCard{XR_TYPE_COMPOSITION_LAYER_QUAD};
    const bool practiceDrawn=first_steps_panel::compose(practicePanel,practiceTitle,hl.pose,theatre?&ql:nullptr,
        practiceModels,layers,nLayers,g_maxLayers,practiceCard,practiceScene);
    if(practiceDrawn&&teachingWheel&&lessonWheel.wheelOpen&&ov::haveImage&&!ov::stripImage&&ov::sc.everReleased&&nLayers<g_maxLayers){
        const GvHand& hand=first_steps_host::tracked[lessonWheel.hand&1];
        if(hand.poseValid&1u){handWheel(hand);layers[nLayers++]=(const XrCompositionLayerBaseHeader*)&wq;}
    }
    first_steps_host::titleAllowed=practiceTitle;
    if(first_steps_host::room.active && !practiceDrawn){
        // Never capture game input behind a black or unavailable lesson surface.
        first_steps_host::room.close();
        if(first_steps_gpu::tried&&!first_steps_gpu::ready)first_steps_host::renderFailed=true;
    }
    first_steps_host::panelVisible=practiceDrawn;
    {   // The optional overlays come last: every layer above is decided, and they only use what is left.
        display_hud::Submit extra;extra.now=ovNow;extra.space=local;extra.head=hl.pose;extra.eyes=shown;extra.native=afwA;
        extra.allowed=useGame && gameFresh && !theatre && layerOk && headOk && originTimeValid && !presentationHold &&
            !practiceTitle && !first_steps_host::room.active && worldLayerCount;
        extra.uiPicked=uiPick.valid;extra.uiFlags=uiFlags;extra.uiFence=uiPick.fence;
        extra.pieces=wuiE;extra.count=haveWorld?wuiN:0;
        display_hud::compose(layers,nLayers,worldLayerCount,extra);
    }
    fe.layerCount = nLayers; fe.layers = layers;   // 0 only if not even a placeholder was ever released (first-frame failure)
    bool fgProjection = false;
    for (u32 i=0;i<nLayers;++i) if (layers[i] == (XrCompositionLayerBaseHeader*)&pl) fgProjection = true;
    const auto fgHistoryPlan = render_bridge::historyRestart.plan(
        fgHistorySpace && fgProjection && !theatre && render_bridge::active && render_bridge::cfg.frameGen == 3 &&
        fgNative && !fgFlat && !S->afwOn && shown[0].valid && shown[1].valid,
        shown[0].frame, shown[1].frame);
    if (fgHistoryPlan.enabled) pl.space = fgHistoryPlan.space ? fgHistorySpace : local;
    noteLayerOrder(layers,nLayers,theatre,uiFlags);
    // Releases/layer preparation can finish an older, unselected GPU read
    // after submitCl's retirement check. Return that completed slot before
    // the provider's presentation wait; selected and unfinished reads stay held.
    spectator_host::Ui mirrorUi{};
    mirrorUi.layers=layers;mirrorUi.n=nLayers;mirrorUi.panel=&uq;mirrorUi.secondPanel=&uq2;mirrorUi.wrist=&wrq;mirrorUi.gaugeQuad=&gaq;
    mirrorUi.pieces=wuiE;mirrorUi.count=wuiN;mirrorUi.flags=uiFlags;mirrorUi.cutting=wuiAcq;mirrorUi.cutWrist=reuseHud ? hudStamp.cut : wrCut;
    if(mirrorDraw){
        mirrorUi.cutting=wuiN!=0;
        mirrorUi.cutWrist=partsStamp.image.cut;
    }
    if((mirrorDraw || afwWristRequest) && !headsetListQueued)deferMirror=true;
    mirrorUi.flat=theatre||mirrorFlat;
    mirrorUi.afw=afwHudMode && afwUi.fence;
    // A flat copy usually already contains the game's HUD. A gameplay layer
    // from the preceding frame must not be painted on top of the new scene.
    mirrorUi.haveUi=uiFresh && (mirrorUi.flat ? uiPick.frame==mirrorSource.frame :
        (int)(uiPick.frame-mirrorSource.frame)<=3 && (int)(mirrorSource.frame-uiPick.frame)<=3);
    mirrorUi.localSpace=local;mirrorUi.image=&uiPick;
    mirrorUi.hurt=fx::hurtNow(ovNow);mirrorUi.looking=wuiLook(wuiE,wuiN);

    // Only a reconstructed, released projection is a prediction sample.
    // Finish updating lead before Turbo can locate/publish the next ticket.
    const bool afwProjection=afwA>=0 && gameFresh && useGame && layerOk && fgProjection && !theatre &&
        fs.shouldRender && headsetListQueued && eyeReleased[0] && eyeReleased[1] && afwBuilt;
    if(afwProjection && afwFresh && focused && headOk && beginResult==XR_SUCCESS && waitResult==XR_SUCCESS){
        const auto& src=pick[afwA];
        const auto* stamp=afwTicketPairs.timing(src.imgTicket,src.localOrigin,afwA,src.raw);
        double next=leadNs,error=0;
        if(afwLead.update(lateContext,src.imgTicket,(u32)S->poseFrame,stamp,fs.predictedDisplayTime,
                          fs.predictedDisplayPeriod,leadLimitNs(),next,error)){
            const float cfg=S->poseLeadCfgMs;
            leadNs=cfg<0 ? next : double(cfg)*1e6;
            lagEma=++lagN==1 ? error : lagEma+(error-lagEma)*.05;
            S->poseLeadUs=(LONG)(leadNs/1000.);S->poseLagUs=(LONG)(lagEma/1000.);
        }
    }
    // The compositor and desktop consume released XR images or private
    // snapshots. Return completed game HUD reads before xrEndFrame blocks.
    if(ownFence && afwHudReaders.pending())afwHudReaders.retire(*S,ownFence->GetCompletedValue());
    borrowed_images::retire();
    const u64 frameBeforeEndTick = GetTickCount64();
    const u64 frameBeforeEnd = hostCpuUs();
    const bool turboStarted=turboRequested && turboPipeline.start(beginResult==XR_SUCCESS && waitResult==XR_SUCCESS &&
        xr_turbo::gameplay(focused,fs.shouldRender!=0,fgProjection && useGame && gameFresh && !theatre &&
            shown[0].valid && shown[1].valid && !((shown[0].flags|shown[1].flags)&(GV_SLOT_FLAT|GV_SLOT_THEATER)),render_bridge::cfg.frameGen!=0 || render_bridge::active),fs.predictedDisplayTime);
    // Keep the old Turbo observation window unchanged. Attribute AFW runtime
    // stalls to the call itself, excluding worker setup and the receipt logger.
    const bool measureSubmit=afwA>=0;
    const u64 pubBeforeSubmit=measureSubmit ? u64(S->gamePublished) : 0;
    const u64 submitTick=measureSubmit ? GetTickCount64() : frameBeforeEndTick;
    const u64 submitBegin=measureSubmit ? hostCpuUs() : frameBeforeEnd;
    const XrResult endResult=xrEndFrame_(sess,&fe);
    const u64 submitReturned=measureSubmit ? hostCpuUs() : 0;
    const bool submitStalled=measureSubmit && submitReturned-submitBegin>=45000;
    static afw_pacing::SubmitWindow afwSubmits;
    static afw_submit::Window submitParts;
    const bool sampleSubmit=afwProjection && endResult==XR_SUCCESS && !captureWarp;
    if(sampleSubmit && focused && headOk && waitResult==XR_SUCCESS && beginResult==XR_SUCCESS)
        priorAfwSignal=headsetFence;
    const bool sampleTail=submitStalled ||
        (sampleSubmit && afw_pacing::SubmitWindow::late(submitReturned-submitBegin,fs.predictedDisplayPeriod));
    const u64 pubAfterStall=sampleTail ? u64(S->gamePublished) : 0;
    const u64 fenceAfterStall=sampleTail && ownFence ? ownFence->GetCompletedValue() : 0;
    const u64 expectedFence=sampleTail && headsetListQueued && ownFence ? headsetFence : 0;
    if(sampleSubmit)afwSubmits.note(fs.predictedDisplayPeriod,frameWaitDone-frameCpuStart,afwBeginUs,
        submitReturned-submitBegin,afwCached,haveEarly,fenceAfterStall,expectedFence,pubAfterStall>pubBeforeSubmit);
    // Inspect the final submitted list after the call. A tentative UI layer
    // can disappear to make room for a higher-priority effect.
    afw_submit::Parts submitted{};
    if(afwProjection && (sampleSubmit || submitStalled)){
        submitted.layers=nLayers;
        submitted.depthMask=unsigned(pv[0].next==&di[0]) | (unsigned(pv[1].next==&di[1])<<1);
        submitted.retainedMask=unsigned(retainedDepth[0]) | (unsigned(retainedDepth[1])<<1);
        submitted.cached=afwCached;
        submitted.redrawn=!reuseParts && headsetListQueued && hudReleased && hudRegion.draw;
        for(u32 i=0;i<nLayers;++i){
            const auto *p=layers[i];
            if(p && p->type==XR_TYPE_COMPOSITION_LAYER_QUAD){
                const auto *q=reinterpret_cast<const XrCompositionLayerQuad*>(p);
                submitted.worldQuads+=wuiSc.sc && q->subImage.swapchain==wuiSc.sc;
                submitted.wrist|=q==&wrq || q==&gaq;
                submitted.room|=q==&uq || q==&uq2;
            }
        }
        if(sampleSubmit)submitParts.note(submitted,fs.predictedDisplayPeriod,submitReturned-submitBegin);
    }
    // One receipt per wipe, after the final list reached the runtime. A CPU
    // publication or an empty transparent layer is not proof of visible draws.
    static u64 lastWipeOffered=0,lastWipeShown=0;
    if(sparkFrame.wipeId){
        const bool visible=sparkFrame.dropDraws[0]&&sparkFrame.dropDraws[1]&&sparkAttached&&
            XR_SUCCEEDED(endResult) && std::find(layers,layers+nLayers,
            reinterpret_cast<const XrCompositionLayerBaseHeader*>(sparkFrame.inScene?&pl:&sparkLayer))!=layers+nLayers;
        if((visible&&lastWipeShown!=sparkFrame.wipeId)||(!visible&&lastWipeOffered!=sparkFrame.wipeId)){
            lastWipeOffered=sparkFrame.wipeId;if(visible)lastWipeShown=sparkFrame.wipeId;
            logf("BLADE SPRAY XR: wipe %llu, drawn batches %u/%u, eye anchors %u/%u, paired anchor recovered %d, GPU queued %d, effect layer %d, xrEndFrame %d",
                (unsigned long long)sparkFrame.wipeId,sparkFrame.dropDraws[0],sparkFrame.dropDraws[1],
                world_sparks_host::mappings[0].ancOk,world_sparks_host::mappings[1].ancOk,
                int(sparkAnchorRestored),int(headsetListQueued),int(sparkAttached),int(endResult));
        }
    }
    // Correlate the shield mailbox ID with actual draw batches and the
    // final runtime submission. Depth may still hide individual pixels.
    static u64 shieldOffered=0,shieldSubmitted=0;
    static unsigned shieldSeen=0;
    if(const auto& s=sparkFrame.shield;s.id && shieldSubmitted!=s.id){
        const bool layer=sparkAttached && XR_SUCCEEDED(endResult) &&
            std::find(layers,layers+nLayers,reinterpret_cast<const XrCompositionLayerBaseHeader*>(
                sparkFrame.inScene?&pl:&sparkLayer))!=layers+nLayers;
        // A valid stereo layer can have geometry inside just one eye's
        // frustum. Record changes in coverage until both see it together.
        const unsigned mask=layer?(unsigned(s.draws[0]!=0)|(unsigned(s.draws[1]!=0)<<1)):0;
        const bool first=shieldOffered!=s.id;
        if(first || mask==3 || (mask&~shieldSeen)){
            if(first)shieldSeen=0;
            shieldSeen|=mask;
            shieldOffered=s.id;
            if(mask==3)shieldSubmitted=s.id;
            logf("SHIELD XR: spark %llu batches %u/%u, anchors %u/%u paired %d, depth %d/%d, queued %d, layer %d, submitted %d, eye mask %u, xrEndFrame %d",
                 (unsigned long long)s.id,s.draws[0],s.draws[1],
                 world_sparks_host::mappings[0].ancOk,world_sparks_host::mappings[1].ancOk,
                 int(sparkAnchorRestored),int(bool(sparkDepth[0].image)),int(bool(sparkDepth[1].image)),
                 int(headsetListQueued),int(layer),int(mask!=0),mask,int(endResult));
        }
    }
    // A submitted draw is still subject to per-pixel depth. Keep this
    // separate from the native emitter and wipe receipts.
    static u64 combatOffered[GV_COMBAT_BLOOD]{},combatSubmitted[GV_COMBAT_BLOOD]{};
    for(unsigned i=0;i<GV_COMBAT_BLOOD;++i){
        const auto& b=sparkFrame.blood[i];
        if(!b.id || combatSubmitted[i]==b.id)continue;
        const bool sent=b.draws[0]&&b.draws[1]&&sparkAttached&&XR_SUCCEEDED(endResult)&&
            std::find(layers,layers+nLayers,reinterpret_cast<const XrCompositionLayerBaseHeader*>(
                sparkFrame.inScene?&pl:&sparkLayer))!=layers+nLayers;
        if(!sent && combatOffered[i]==b.id)continue;
        combatOffered[i]=b.id;
        if(sent)combatSubmitted[i]=b.id;
        logf("COMBAT BLOOD XR: %s %llu batches %u/%u, anchors %u/%u paired %d, depth %d/%d, queued %d, submitted %d, xrEndFrame %d, scene sample %d",
             b.cut?"cut":"wound",(unsigned long long)b.id,b.draws[0],b.draws[1],
             world_sparks_host::mappings[0].ancOk,world_sparks_host::mappings[1].ancOk,
             int(sparkAnchorRestored),int(bool(sparkDepth[0].image)),int(bool(sparkDepth[1].image)),
             int(headsetListQueued),int(sent),int(endResult),int(b.sceneSample));
    }
    const u64 frameAfterEnd = hostCpuUs();
    const u64 submitEnd=measureSubmit ? submitReturned : frameAfterEnd;
    static u64 turboAttempts=0,turboEarly=0,turboHeadstartUs=0,turboJoinUs=0;
    if(turboStarted){
        turboPipeline.join();
        const auto& next=turboPipeline.pending();
        const u64 joined=hostCpuUs();
        ++turboAttempts; turboJoinUs+=joined-frameAfterEnd;
        if(next.publishedUs && next.publishedUs<frameAfterEnd){++turboEarly;turboHeadstartUs+=frameAfterEnd-next.publishedUs;}
        // A slow compositor submission alone is not a failed handoff when
        // the game already received its next pose promptly.
        const u64 workerUs=(next.publishedUs?next.publishedUs:joined)-frameBeforeEnd;
        const char* reason=xr_turbo::failed(next,endResult,fs.predictedDisplayTime,workerUs) ?
            "runtime timing or submission fault" : turboHealth.observe(next,frameBeforeEnd,frameAfterEnd,joined);
        if(reason && turboPipeline.suspend())
            logf("XR TURBO: ordinary pacing for the rest of this session (%s; wait %d, end %d, overlap window %.2f ms)",
                 reason,(int)next.result,(int)endResult,double(joined-frameBeforeEnd)/1000.);
    }
    ok(endResult,"xrEndFrame");
    if(afwPrevious.display || afwProjection){
        const bool kept=afwHold && !acq[0] && !acq[1] && !dAcq[0] && !dAcq[1];
        afwPrevious.finish(endResult==XR_SUCCESS && layerOk && fgProjection && pl.space==local &&
            !theatre && afwHandoffAllowed(),afwProjection,kept,fs.predictedDisplayTime,
            fs.predictedDisplayPeriod,(u32)texGen,(u32)imageEpoch,displayOrigin,local,eyeSc,depSc,anyDepth,shown);
    }
    depthContinuous=afwProjection && endResult==XR_SUCCESS && !captureWarp && anyDepth &&
        !g_afwLate && !presentationHold && cleanImageCalls && transitionRead && !transition.phase &&
        afwHandoffAllowed() && afwPrevious.display==fs.predictedDisplayTime;
    if(depthContinuous){
        const unsigned n=unsigned(retainedDepth[0])+unsigned(retainedDepth[1]);
        depthRetained+=n;afw::nDepthOut+=n;
        if(n==1 && rebuiltDepth)++nativeWithRebuild;
    }
    if(afwProjection && endResult==XR_SUCCESS){
        const auto& src=pick[afwA];
        afwDelivery.note(lateContext,src.fence,src.imgFrame,src.imgFlags,src.guideCutSerial,afwCached);
    }else afwDelivery.interrupt();
    if(cacheParts && (!mirrorOnly || headsetListQueued) && endResult==XR_SUCCESS &&
       fs.shouldRender && !theatre && layerOk && headOk &&
       (reuseParts || (headsetListQueued && partsStamp.released(hudReleased,wuiReleased,wrReleased,wrCut))))
        priorParts=partsStamp;
    if(endResult==XR_SUCCESS && fs.shouldRender && !theatre && layerOk && headOk &&
       (reuseRoom || (headsetListQueued && hudReleased && !wuiAcq && !wrAcq && wrCut==hudStamp.cut))){
        priorHud=hudStamp;priorHudChain=uiSc.sc;
    }
    if (fgHistoryPlan.valid && XR_SUCCEEDED(endResult) && fgHistoryPlan.space != render_bridge::historyRestart.space) {
        static u64 reseeds=0; ++reseeds;
        if (reseeds<=8 || reseeds%100==0) logf("OFXR early history reset: native pair %u, identity LOCAL space %u; %llu total (guides retain reset)",fgHistoryPlan.frame,fgHistoryPlan.space,reseeds);
    }
    render_bridge::historyRestart.submitted(fgHistoryPlan, XR_SUCCEEDED(endResult));
    // The wrist policy can hide a head-locked panel without setting NOPANEL.
    // Mirror the submitted pieces in that case, as for a panel hidden by aiming.
    if(afwProjection && mirrorUi.afw && !mirrorUi.flat && hideRoomPanel &&
       (uiFlags&GV_UI_HEAD) && !(uiFlags&GV_UI_FULL))mirrorUi.flags|=GV_UI_NOPANEL;
    // Private snapshots and the desktop draw use the same ordered queue.
    if(XR_SUCCEEDED(endResult)&&ownFence&&!deferMirror)
        spectator_host::publish(pick,afwA,mirrorTransparents,mirrorUi.flat,useGame&&gameFresh&&!presentationHold&&!first_steps_host::room.active,displayOrigin,mirrorUi,afwProjection);
    if(XR_SUCCEEDED(endResult)&&fadeSubmitted)InterlockedExchange(&S->sceneFadeBlack,(LONG)fx::transition.request);
    // Reconfigure only between XR frames, after all acquired images are released.
    // A missing guide or repeated image skips publication, not the entire session mode.
    const bool warmTheatre = theatre && !fgProjection && S->mode==4 && !presentationHold &&
        (shown[0].flags & GV_SLOT_FLAT) && XR_SUCCEEDED(endResult) && fs.shouldRender;
    render_bridge::control(fgNative, S->afwOn != 0, fgFlat, gameFresh && useGame, warmTheatre);
    // Only after an actual VR menu pair was released and displayed. The
    // persistent vr_afw request survives theatre, unlike afwOn. Keep startup
    // synchronous for a direct world launch or any unsupported configuration.
    if(!first_afw::device && warmTheatre && warpResourcesAvailable && !afw::tried &&
       S && S->mode==4 && (S->depthLayer&2L) && S->depthOn && S->imagesOk && S->texGen==texGen &&
       focused && beginResult==XR_SUCCESS && waitResult==XR_SUCCESS && endResult==XR_SUCCESS &&
       useGame && gameFresh && !render_bridge::active && !render_bridge::requested &&
       headsetListQueued && eyeReleased[0] && eyeReleased[1] && shown[0].valid && shown[1].valid &&
       shown[0].source.gen==(u32)texGen && shown[1].source.gen==(u32)texGen &&
       shown[0].epoch==shown[1].epoch && shown[0].epoch==(u32)imageEpoch && shown[0].frame==shown[1].frame &&
       (shown[1].flags&GV_SLOT_FLAT) && (shown[1].flags&GV_SLOT_THEATER) &&
       dev && queue && gameFence && dtex[0] && afwColorReady && eyeSc[0].fmt==eyeSc[1].fmt &&
       afw::prewarmTarget(eyeSc[0].fmt,eyeblit::tenBit(texFmt))) {
        first_afw::device=dev;
        first_afw::depthFlags=S->depthLayer;
        first_afw::pqSource=eyeblit::tenBit(texFmt);
        firstPairPipelines.begin((unsigned)eyeSc[0].fmt,S->afwOn!=0,first_afw::build);
    }
    // 1 means optical active but the configured factor is unknown. It still
    // needs paired destination admission, but must not acquire a guessed 2x cap.
    InterlockedExchange(&S->opticalFgMultiplier,render_bridge::active&&render_bridge::cfg.frameGen==1?(render_bridge::configuredMultiplier?render_bridge::configuredMultiplier:1):0);
    InterlockedExchange(&S->displayRefreshMilliHz,std::isfinite(g_dispHzLog)&&g_dispHzLog>=50.f&&g_dispHzLog<=160.f?LONG(g_dispHzLog*1000.f+.5f):0);
    InterlockedExchange(&S->nativeFgPace, render_policy::guidedPaceMode(render_bridge::active, render_bridge::cfg.guided(), render_bridge::configuredMultiplier!=2));
    if(XR_FAILED(endResult)||!render_bridge::active)InterlockedExchange64(&S->nativeFgAccepted,0);
    const u64 frameAfterControl = hostCpuUs();
    {   // Bounded attribution includes ordinary missed refresh intervals, not only >500 ms stalls.
        static u64 at=0,n=0,total[4]={},peak[4]={},deferAt=0,theatreN=0,gameAt=0;
        if(!at){at=frameCpuStart;deferAt=hostAllocatorDeferrals;gameAt=(u64)S->gamePublished;}
        const u64 us[4]={frameWaitDone-frameCpuStart,submitBegin-frameWaitDone,submitEnd-submitBegin,frameAfterControl-submitEnd};
        cadence_log::update({frameAfterControl,(u64)S->gamePublished,(u32)us[0],(u32)us[1],(u32)us[2],(u32)us[3],
            (u32)(fs.predictedDisplayPeriod/1000),(u32)shown[0].frame,(u32)shown[1].frame,
            (theatre?1u:0u)|(fgContext?2u:0u)|(fgRepeat?4u:0u)|(turboRequested?8u:0u)},
            fs.shouldRender&&XR_SUCCEEDED(endResult));
        ++n;if(theatre)++theatreN;
        static u64 partN=0,hiddenN=0,repeatN=0,stereoN=0,submitHitches=0,peakSubmitAt=0;
        // Count submitted native source identities. A later head pose, a
        // warp, or a generated image cannot manufacture a new game pair.
        static render_policy::PairTally nativeStats;
        if(endResult==XR_SUCCESS && fs.shouldRender && gameFresh && useGame &&
           layerOk && fgProjection && !theatre && !presentationHold && !S->afwOn &&
           shown[0].valid && shown[1].valid && (shown[0].flags & shown[1].flags & GV_SLOT_NATIVE) &&
           !((shown[0].flags|shown[1].flags)&(GV_SLOT_FLAT|GV_SLOT_THEATER)) &&
           shown[0].epoch==shown[1].epoch && shown[0].frame==shown[1].frame) {
            nativeStats.observe(shown[0].epoch,texGen,shown[0].frame,shown[0].fence,shown[1].fence);
        }
        static u64 hudAfwFrames=0,hudAfwUnavailable=0,hudAfwHidden=0,hudAfwRedrawn=0,hudAfwReused=0,hudAfwPoseHeld=0;
        static u64 hudAfwClipped=0,hudAfwSkipped=0;
        static u64 afwMirrorUpdates=0,afwReusedChains=0;
        static u64 roomQueries=0,roomFallbacks=0,roomCorrected=0;
        static float roomMaxMm=0;
        static afw_hud::SceneGap sceneGap;
        if(afwRoomVisible && afwProjection && views && viewsD && endResult==XR_SUCCESS)
            sceneGap.note(pv,uiDisplayViews,afwFresh,fs.predictedDisplayTime,fs.predictedDisplayPeriod,
                          (u32)imageEpoch,displayOrigin,pick[afwA].guideCutSerial);
        else sceneGap.last=0;
        if(afwHudMode && afwA>=0 && hudOpen && fs.shouldRender && endResult==XR_SUCCESS &&
           !theatre && !presentationHold && headOk && layerOk && gameFresh){
            ++hudAfwFrames;
            if(mirrorDraw && headsetListQueued){
                ++afwMirrorUpdates;
                afwReusedChains+=1+unsigned(partsStamp.wrist!=XR_NULL_HANDLE)+unsigned(wuiN!=0);
            }
            if(!afwUi.fence)++hudAfwUnavailable;
            else if(!uiFresh)++hudAfwHidden;
            else if(reuseParts)++hudAfwReused;
            else if(headsetListQueued && hudReleased){
                if(!hudRegion.draw)++hudAfwSkipped;
                else {++hudAfwRedrawn;if(hudRegion.clipped)++hudAfwClipped;}
            }
            if(afwRoomVisible && afwPanelPose.misses)++hudAfwPoseHeld;
            if(roomQueried){
                ++roomQueries;if(!roomLocated)++roomFallbacks;
                if(roomChangeMm>.5f)++roomCorrected;
                roomMaxMm=fmaxf(roomMaxMm,roomChangeMm);
            }
        }
        if(hiddenAtlas || reuseHud)++hiddenN;
        if(reuseParts && (partsStamp.world || partsStamp.wrist))++partN;
        if(fgContext && !presentationHold){++stereoN;if(fgRepeat)++repeatN;}
        if(us[2]>=45000)++submitHitches;
        if(us[2]>peak[2])peakSubmitAt=submitTick;
        {   // 22 Nov, fifth run: a long xrEndFrame asks the stall probe what the PC was doing around it (stall_probe.h)
            if(us[2]>=45000)g_stallProbe.stall(submitTick,(us[2]+999)/1000);
            if(submitStalled){
                static u64 lastStallLog=0;
                if(!lastStallLog || submitBegin-lastStallLog>=1000000) {
                    lastStallLog=submitBegin;
                    logf("AFW STALL: xrEndFrame %.3f ms, entry tick %llu, GPU fence at return %llu (required %llu), game publications %llu -> %llu, latest native eye %d, fresh %d | layers %u depth mask %u retained %u world %u wrist %d panel %d cached %d redraw %d",
                         us[2]/1000.,submitTick,fenceAfterStall,expectedFence,pubBeforeSubmit,pubAfterStall,afwA,int(afwFresh),
                         submitted.layers,submitted.depthMask,submitted.retainedMask,submitted.worldQuads,
                         int(submitted.wrist),int(submitted.room),int(submitted.cached),int(submitted.redrawn));
                    const bool invalidRing=captureWarp || ownVal[headsetSlot]!=headsetFence;
                    afw_trace::reportStall({frameWaitDone,submitBegin,submitReturned,fenceAfterStall,
                                            expectedFence,afwBuilt,afwCached,invalidRing},headsetSlot,afwListMarked);
                }
            }
            if(g_stallProbe.state.load(std::memory_order_relaxed)==1){
                char stallLine[760];while(g_stallProbe.pop(stallLine,sizeof stallLine))logf("%s",stallLine);
            }
            static bool toldProbe=false;if(g_stallProbe.state.load()<0&&!toldProbe){toldProbe=true;logf("STALL PROBE: not available - %s",g_stallProbe.why);}
        }
        for(int i=0;i<4;++i){total[i]+=us[i];if(us[i]>peak[i])peak[i]=us[i];}
        if(frameAfterControl-at>=5000000){
            drainCopyHistory();
            if(turboRequested){
                logf("XR TURBO/5s: %llu waits, %llu game poses before previous submit returned; mean head start %.2f ms per attempt, mean wait after submit %.2f ms",
                     turboAttempts,turboEarly,turboAttempts?double(turboHeadstartUs)/turboAttempts/1000.:0.,
                     turboAttempts?double(turboJoinUs)/turboAttempts/1000.:0.);
                turboAttempts=turboEarly=turboHeadstartUs=turboJoinUs=0;
            }
            const u64 gameNow=(u64)S->gamePublished;
            logf("XR TIMING/5s: %llu frames over %llu ms (%llu theatre); mean wait/build/end/control %.2f/%.2f/%.2f/%.2f ms; max %.2f/%.2f/%.2f/%.2f ms; allocator deferrals %llu (QPC); game publications %.1f/s",
                n,(frameAfterControl-at)/1000,theatreN,double(total[0])/n/1000.0,double(total[1])/n/1000.0,double(total[2])/n/1000.0,double(total[3])/n/1000.0,
                peak[0]/1000.0,peak[1]/1000.0,peak[2]/1000.0,peak[3]/1000.0,hostAllocatorDeferrals-deferAt,
                gameNow>=gameAt?1e6*double(gameNow-gameAt)/double(frameAfterControl-at):0.);
            if(nativeStats.submissions) {
                const double hz=1e6/double(frameAfterControl-at);
                logf("NATIVE STEREO/5s: %.1f fresh pairs/s, %.1f pair submissions/s, %.1f%% reused (%llu fresh / %llu total, excludes cinema, counts sources before synthesis)",
                    hz*nativeStats.fresh,hz*nativeStats.submissions,
                    100.*double(nativeStats.submissions-nativeStats.fresh)/nativeStats.submissions,
                    (unsigned long long)nativeStats.fresh,(unsigned long long)nativeStats.submissions);
            }
            nativeStats.resetWindow();
            if(afwDelivery.fresh || afwDelivery.repeats || afwLead.measured){
                logf("AFW DELIVERY/5s: submitted %llu fresh sources, %llu repeats (%llu rebuilt), %llu gaps in render IDs | prediction samples %llu, same ticket %llu, missing %llu, timing jumps %llu, mean absolute error %.2f ms, lead %.2f ms",
                    afwDelivery.fresh,afwDelivery.repeats,afwDelivery.rebuilt,afwDelivery.renderGaps,
                    afwLead.measured,afwLead.same,afwLead.unmatched,afwLead.discontinuous,
                    afwLead.measured?afwLead.absErrorNs/afwLead.measured/1e6:0.,leadNs/1e6);
            }
            afwDelivery.resetWindow();afwLead.resetWindow();
            if(depthRetained){
                logf("AFW DEPTH/5s: %llu released depth images reused (exact repeat, no copy), %llu native with rebuilt peer",depthRetained,nativeWithRebuild);
                depthRetained=nativeWithRebuild=0;
            }
            if(afwSubmits.samples && afwSubmits.slow){
                const auto &w=afwSubmits;
                char all[176],half[176],stall[176];
                submitParts.all.format(all);submitParts.slow.format(half);submitParts.stall.format(stall);
                logf("AFW SUBMIT/5s: %llu projections (Turbo tickets %llu), Begin mean/max %.3f/%.3f ms, End total %.1f ms | End >=half period %llu (%.1f ms, %llu cached), >=period %llu, half to <45ms %llu (%.1f ms) | half+ with short Wait %llu, game advanced %llu, headset fence complete at return %llu/%llu"
                     " | composition n layers1/2/3-4/5+ depth2/1/held world/wrist/panel cached/redraw | all %s | half+ %s | 45ms+ %s",
                     w.samples,w.turbo,w.beginUs/1000./w.samples,w.peakBeginUs/1000.,w.endUs/1000.,
                     w.slow,w.slowUs/1000.,w.slowCached,w.over,w.shortHitches,w.shortUs/1000.,
                     w.tinyWait,w.advanced,w.ready,w.observed,all,half,stall);
            }
            afwSubmits={};submitParts={};
            if(hudAfwFrames){
                logf("AFW HUD/5s: %llu submissions, %llu redraws, %llu reused, %llu hidden, %llu without eligible image, %llu transient panel reads bridged, %llu clipped redraws, %llu panel draws skipped | mirror %llu fresh private draws, %llu XR images reused",
                    hudAfwFrames,hudAfwRedrawn,hudAfwReused,hudAfwHidden,hudAfwUnavailable,hudAfwPoseHeld,hudAfwClipped,hudAfwSkipped,afwMirrorUpdates,afwReusedChains);
                if(roomQueries)logf("AFW room panel/5s: %llu display head queries, %llu fallbacks, %llu corrections over 0.5 mm, max %.3f mm",
                    roomQueries,roomFallbacks,roomCorrected,roomMaxMm);
                if(sceneGap.samples)logf("AFW room scene/5s: %llu projections, %llu repeats, pre-compositor lens-centre gap %.3f mm mean %.3f max, step %.3f mm mean %.3f max, %llu over 2 mm, %llu reversals",
                    sceneGap.samples,sceneGap.repeats,sceneGap.sum/sceneGap.samples,sceneGap.peak,
                    sceneGap.steps ? sceneGap.sumStep/sceneGap.steps : 0.,sceneGap.peakStep,
                    sceneGap.over2,sceneGap.reversals);
                sceneGap={};
                roomQueries=roomFallbacks=roomCorrected=0;roomMaxMm=0;
                afwMirrorUpdates=afwReusedChains=0;
                hudAfwClipped=hudAfwSkipped=0;
                hudAfwFrames=hudAfwRedrawn=hudAfwReused=hudAfwHidden=hudAfwUnavailable=hudAfwPoseHeld=0;
            }
            if(stereoN || submitHitches || hiddenN)
                logf("XR DELIVERY/5s: native FG submissions %llu, unchanged pairs %llu, HUD passes saved %llu, end-frame waits >=45ms %llu, longest began %llu, including %llu world/wrist repeats",
                    stereoN,repeatN,hiddenN,submitHitches,peakSubmitAt,partN);
            partN=hiddenN=repeatN=stereoN=submitHitches=peakSubmitAt=0;
            gameAt=gameNow;
            {   // 22 Nov: the graphics card's load in the same 5 s (gpu_load.h)
                static bool toldGpu=false;
                if(g_gpuLoad.state.load()<0){if(!toldGpu){toldGpu=true;logf("GPU LOAD: not available - %s",g_gpuLoad.why);}}
                else cadence_log::scheduleGpu();
            }
            at=frameAfterControl;n=theatreN=0;deferAt=hostAllocatorDeferrals;
            for(int i=0;i<4;++i)total[i]=peak[i]=0;
        }
    }
    if (frameAfterControl-frameCpuStart > 500000) logf("slow XR frame: wait %.2f ms build/copy %.2f ms end %.2f ms OFXR-control %.2f ms; native %d flat %d guides %d",
        (frameWaitDone-frameCpuStart)/1000.0, (submitBegin-frameWaitDone)/1000.0, (submitEnd-submitBegin)/1000.0, (frameAfterControl-submitEnd)/1000.0,
        fgNative, fgFlat, fgPublish);
    u64 nf = ++S->hostFrames;
    {   // 0.18.12 (docs/AFW_REVIEW_0_22_72.md 1, rubric A2): the game must make the display rate - a one-line warning every 5 s when the new eye
        // images reaching the host are under 90 % of what the headset shows (AFW: one image a frame; pairs: two), stereo game frames only
        // The producer switches AFW off in the theatre. Sampling that flag
        // just at the end used to score five seconds of AFW against two eyes.
        static u64 t0=0,fr=0,c0=0,afwFrames=0,afwSelected=0;
        const u64 tn=GetTickCount64();
        const bool stereoGame=useGame && gameFresh && shown[0].valid && !(shown[0].flags&(GV_SLOT_FLAT|GV_SLOT_THEATER));
        if(stereoGame){
            if(afwA>=0 || S->afwOn){ ++afwFrames; if(afwFresh)++afwSelected; }
            else ++fr;
        }
        if(!t0){t0=tn;c0=(u64)S->hostCopied;}
        if(tn-t0>=5000){
            if(afwFrames){
                if(afw::rateLow(afwSelected,double(afwFrames),afwFrames))
                    logf("RATE WARNING (5 s): AFW selected %llu fresh images across %llu stereo frames - %.0f %% of the display rate requested by the host. See AFW DELIVERY for submitted repeats.",
                         afwSelected,afwFrames,100.*afwSelected/afwFrames);
            }else if(!S->afwOn){
                const double sec=(tn-t0)/1000.,need=2.*fr;
                const u64 img=(u64)S->hostCopied-c0;
                if(afw::rateLow(img,need,fr)) logf("RATE WARNING (5 s): the game made %.0f new eye images a second for %.0f headset frames a second (pairs, two eyes a frame: %.0f needed) - %.0f %% of the display rate; lower render_size or xr_display_hz",
                    img/sec,fr/sec,need/sec,100.*img/need);
            }
            t0=tn;fr=afwFrames=afwSelected=0;c0=(u64)S->hostCopied;
        }
    }
    if (nf % 900 == 1) logf("frame %llu: shouldRender=%d useGame=%d gameFresh=%d copied=%lld reused=%lld published=%lld mismatch=%lld eyeFrames=%u/%u | pose lead %.1f ms (new pairs reach the display %.1f ms after their prediction, %llu measured)",
                            (unsigned long long)nf, (int)fs.shouldRender, (int)useGame, (int)gameFresh, (long long)S->hostCopied, (long long)S->hostReused,
                            (long long)S->gamePublished, (long long)S->gameMismatch, shown[0].frame, shown[1].frame, leadNs / 1e6, lagEma / 1e6, (unsigned long long)lagN);
}

// The game is gone (owner: "a crash reporter that pops up when the game crashes ... a button to generate a zip so they can just put it on
// github"): crash_watch.h decides from the exit code and the end of gotvr.log whether it ended badly, leaves crash-session.json beside the
// logs and starts the GoTVR launcher on its Report page (a message naming the log folder when no launcher is known on this PC).
// A normal end removes an old note. crash_report 0 (gotvr.ini) = the note only, no window.
static void gameEnded() { crash_watch::ended(g_dir, g_game, g_gameCode, HOST_VERSION, [](const char *m) { logf("%s", m); }, true); }

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR cmd, int) {
    int argc = 0; wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    GetModuleFileNameW(nullptr, g_dir, MAX_PATH); if (wchar_t *s = wcsrchr(g_dir, L'\\')) *s = 0;
    wchar_t lp[MAX_PATH], pp[MAX_PATH]; swprintf(lp, MAX_PATH, L"%ls\\host.log", g_dir); swprintf(pp, MAX_PATH, L"%ls\\host.prev.log", g_dir);
    MoveFileExW(lp, pp, MOVEFILE_REPLACE_EXISTING); g_log = _wfopen(lp, L"w");
    logf("%s built %s %s", HOST_VERSION, __DATE__, __TIME__); (void)cmd;
    // Opening VR must not rewrite historical captures or launch bulk disk I/O.
    // Legacy capture conversion remains an explicit offline harness operation.
    if (argc < 2) {
        logf("usage: GoTVRHost.exe <gamePid> (started by the game)");
        MessageBoxW(nullptr, L"GoTVRHost.exe is started automatically by the GoTVR mod.\n\n"
                             L"Put it in the game's GoTVR folder (next to openxr_loader.dll), set xr= in GoTVR\\gotvr.ini, "
                             L"start Virtual Desktop (VDXR) or SteamVR, then start the game normally from Steam.",
                    L"GoTVR", MB_OK | MB_ICONINFORMATION);
        return 1;
    }
    g_pid = (u32)wcstoul(argv[1], nullptr, 10);
    g_game = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, g_pid); g_gameCode = g_game != nullptr;   // the exit code tells a crash from a quit (crash_watch.h)
    if (!g_game) g_game = OpenProcess(SYNCHRONIZE, FALSE, g_pid); if (!g_game) { logf("game pid %u not found", g_pid); return 1; }
    wchar_t nm[96]; gvName(nm, 96, g_pid, nullptr);
    HANDLE m = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, nm); if (!m) { logf("shared block %ls missing", nm); return 1; }
    S = (GvShared *)MapViewOfFile(m, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(GvShared));
    if (!S || S->magic != GV_MAGIC || S->version != GV_VERSION) { logf("shared block version mismatch (game DLL and host must be the same build)"); return 1; }
    InterlockedExchange(&S->motionRequest,GV_MOTION_DEMAND);
    S->hostPid = GetCurrentProcessId(); logf("attached to game pid %u, mode %u", g_pid, S->mode);
    wrist::load(g_dir); fx::load(g_dir); key::load(g_dir);
    hud_menu_mips::load(g_dir);
    display_hud::load(g_dir,m);
    { wchar_t hi[MAX_PATH]; swprintf(hi, MAX_PATH, L"%ls\\gotvr.ini", g_dir); g_hdrEye8 = GetPrivateProfileIntW(L"gotvr", L"vr_hdr_eye_8bit", 1, hi) != 0; }   // 25 Nov (xreyeblit.h)   // v16 the wrist HUD settings (gotvr.ini, next to this exe)
    {   // v11 (BUG-69): the host's copies and the runtime's submission must not queue behind a GPU-bound game (playbook ch19
        // host starvation). WDDM GPU scheduling class: HIGH (4), else ABOVE_NORMAL (3).
        typedef LONG(APIENTRY * FnPrio)(HANDLE, int); S->hostGpuPrio = -1;
        if (FnPrio f = (FnPrio)GetProcAddress(GetModuleHandleW(L"gdi32.dll") ? GetModuleHandleW(L"gdi32.dll") : LoadLibraryW(L"gdi32.dll"), "D3DKMTSetProcessSchedulingPriorityClass")) {
            LONG st = f(GetCurrentProcess(), 4); if (st == 0) S->hostGpuPrio = 4; else { LONG st2 = f(GetCurrentProcess(), 3); if (st2 == 0) S->hostGpuPrio = 3; logf("GPU priority HIGH refused (0x%08lX)", (unsigned long)st); }
        }
        logf("host GPU scheduling priority: %s", S->hostGpuPrio == 4 ? "HIGH" : S->hostGpuPrio == 3 ? "ABOVE NORMAL" : "unchanged (not available)");
        logf("pose prediction lead: %s", S->poseLeadCfgMs < 0 ? "automatic (measured pipeline lag)" : S->poseLeadCfgMs == 0 ? "off" : "fixed");
    }
    if (!initXr()) { if (S->hostState != GV_HOST_NO_RUNTIME && S->hostState != GV_HOST_FAILED) setState(GV_HOST_FAILED, "init failed"); logf("exit: init failed (%s)", S->hostMsg); return 2; }
    {
        wchar_t ini[MAX_PATH];
        swprintf(ini, MAX_PATH, L"%ls\\gotvr.ini", g_dir);
        warmWorldSparks=contact_settings::environment(ini);
    }
    setupTurbo();
    while (!quit && gameAlive()) {
        pollEvents();
        if (!running) { Sleep(20); S->hostBeat = (LONG64)GetTickCount64(); continue; }
        frame();
    }
    if(running)drainTurboFrame();
    turboPipeline.close();
    localOrigin.reset(XR_NULL_HANDLE);
    logf("exit (game alive=%d): orderly OpenXR teardown", (int)gameAlive());
    invalidatePose(); S->hostState = GV_HOST_EXITED;
    // BUG-12: returning from main with the session alive let Virtual Desktop's compositor thread run while its
    // DLLs unloaded (CFG fail-fast in d3d11 at every game exit). Request exit, wait for STOPPING, end, destroy.
    if (sess) {
        PFN_xrRequestExitSession reqExit = nullptr; gipa(inst, "xrRequestExitSession", (PFN_xrVoidFunction *)&reqExit);
        copyMonitor.finish();drainCopyHistory();
        if (running && reqExit && XR_SUCCEEDED(reqExit(sess))) {
            for (int i = 0; i < 100 && running; i++) {   // up to ~2 s; keep the frame loop alive so the runtime can transition
                pollEvents(); if (!running) break;
                XrFrameState fs{XR_TYPE_FRAME_STATE}; XrFrameWaitInfo fw{XR_TYPE_FRAME_WAIT_INFO}; XrFrameBeginInfo fb{XR_TYPE_FRAME_BEGIN_INFO};
                if (XR_SUCCEEDED(xrWaitFrame_(sess, &fw, &fs)) && XR_SUCCEEDED(xrBeginFrame_(sess, &fb))) {
                    XrFrameEndInfo fe{XR_TYPE_FRAME_END_INFO}; fe.displayTime = fs.predictedDisplayTime; fe.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
                    xrEndFrame_(sess, &fe);
                } else Sleep(20);
            }
        }
        render_bridge::off();   // 22 Nov: never leave the generator on through the hold when the host closes
        // Only STOPPING permits xrEndSession. If the compositor never
        // acknowledged the exit request, destroy the session below directly.
        if (running) { logf("exit: runtime did not enter STOPPING before teardown"); running=false; }
        if (queue && ownFence) { u64 v = ownNext++; queue->Signal(ownFence, v); if (ownFence->GetCompletedValue() < v) { ownFence->SetEventOnCompletion(v, ownEv); WaitForSingleObject(ownEv, 1000); } }
        first_steps_panel::stop();first_steps_gpu::stop();
        display_hud::stop();
        world_sparks_host::stop();
        destroyChains();
        PFN_xrDestroySwapchain dsc = nullptr; gipa(inst, "xrDestroySwapchain", (PFN_xrVoidFunction *)&dsc);
        for (auto &c : blank) if (c.sc && dsc) { dsc(c.sc); c.sc = XR_NULL_HANDLE; }
        PFN_xrDestroySpace dsp = nullptr; gipa(inst, "xrDestroySpace", (PFN_xrVoidFunction *)&dsp);
        if (dsp) { if (local) dsp(local); if (viewSp) dsp(viewSp); }
        xrDestroySession_(sess); sess = XR_NULL_HANDLE;
    }
    obsCounter.close();obsBlackReady=false;obsScreen={};
    if (inst) { xrDestroyInstance_(inst); inst = XR_NULL_HANDLE; }
    spectator_host::warmAfwPq.finishOnExit();
    spectator_host::warm.finishOnExit();
    spectator_host::captureAllocator.finishOnExit();
    firstPairPipelines.finishOnExit();
    logf("teardown complete");
    if (!gameAlive()) gameEnded();   // a crash or a freeze: the note and the launcher's Report page (crash_watch.h)
    TerminateProcess(GetCurrentProcess(), 0);   // skip DLL-detach ordering of third-party runtime modules
    return 0;
}
